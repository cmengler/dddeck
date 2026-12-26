#include "bambuddy/service.h"
#include "bambuddy/model.h"
#include "bambuddy/api.h"
#include "bambuddy/poller.h"
#include "bambuddy/print_queue.h"
#include "bambuddy/job_edit.h"
#include "platform/settings.h"
#include "bambuddy/http_client_esp32.h"
#include "platform/version.h"
#include "bambuddy/command_rules.h"
#include "bambuddy/spools.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <utility>

static const uint32_t POLL_MS = 4000;
static const uint32_t HEALTH_LOG_MS = 60000;
static const uint32_t SETTLE_MS = 400; // give the printer a moment after a command before re-reading

static Snapshot shared;
static SemaphoreHandle_t lock;
static QueueHandle_t commands;
static Poller poller;
static Snapshot local; // worked on by the background task, then published in one go
struct QueuedCommand {
  Job job;
  CommandTarget expected;
  uint32_t request, queuedAt;
};
// The spool list: the one the task reads into, and the one the screen reads rows from (under
// `lock`). They trade places when a list has been read.
static SpoolStore taskSpools, sharedSpools;
// The whole queue, the same way.
static QueueStore taskQueue, sharedQueue;
static uint32_t serverNow = 0; // the clock on Bambuddy's last answer; the panel has none of its own

// The job on the edit screens, the same way, and what is to be saved of it.
static JobStore taskJob, sharedJob;
static struct {
  JobDraft draft;
  uint32_t identity = 0;
} changes;

static void publish_queue()
{
  xSemaphoreTake(lock, portMAX_DELAY);
  if (!queue_copy(taskQueue, sharedQueue)) {
    sharedQueue.info = taskQueue.info;
    sharedQueue.info.state = QueueState::Failed;
    sharedQueue.info.code = ERR_NO_MEMORY;
  }
  xSemaphoreGive(lock);
}


static bool begin_request(HTTPClient &http, WiFiClient &client, const char *path)
{
  String url = settings.url + path;
  if (!http.begin(client, url)) return false;
  http.useHTTP10(true); // no chunked encoding, so the body can be parsed straight off the socket
  http.setConnectTimeout(3000);
  http.setTimeout(5000);
  http.setUserAgent(FW_USER_AGENT); // so Bambuddy's log says which firmware asked
  http.addHeader("X-API-Key", settings.key);
  http.addHeader("Accept", "application/json");
  return true;
}

static int precheck()
{
  if (WiFi.status() != WL_CONNECTED) return ERR_NO_WIFI;
  if (settings.url.startsWith("https://")) return ERR_HTTPS;
  return 0;
}

static void publish_toast()
{
  xSemaphoreTake(lock, portMAX_DELAY);
  memcpy(shared.toast, local.toast, sizeof(shared.toast));
  shared.toastBad = local.toastBad;
  shared.toastSeq = local.toastSeq;
  shared.answeredRequest = local.answeredRequest;
  xSemaphoreGive(lock);
}

static int send_request(const Job &job, const Request &r, const char *body, CommandReply &reply)
{
  if (int err = precheck()) return err;
  ResponseClient client;
  HTTPClient http;
  if (!begin_request(http, client, r.path)) return ERR_BAD_URL;
  if (body[0]) http.addHeader("Content-Type", "application/json");
  int code = http.sendRequest(r.method, (uint8_t *)body, strlen(body));
  if (client.exceeded()) code = ERR_BAD_JSON;
  if ((code == 409 && (job.cmd == Command::StartNext || job.cmd == Command::QueueStart)) ||
      (code == 200 && (job.cmd == Command::AssignSpool || job.cmd == Command::ResumeQueue)) ||
      (code == 201 && job.cmd == Command::AssignSpool)) {
    JsonDocument filter;
    filter["detail"]["code"] = true;
    for (const char *key : {"pending_config", "restored", "acknowledged"}) filter[key] = true;
    ResponseDocument doc;
    if (read_json(http, doc, filter) == 200) {
      snprintf(reply.conflict, sizeof(reply.conflict), "%s", doc["detail"]["code"] | "");
      reply.configurationPending = doc["pending_config"] | false;
      reply.noQueueChanges = (doc["restored"] | -1) == 0 && (doc["acknowledged"] | -1) == 0;
    }
  }
  http.end();
  return code;
}

template <typename Read>
static int get(const char *path, Read read)
{
  if (int err = precheck()) return err;
  ResponseClient client;
  HTTPClient http;
  if (!begin_request(http, client, path)) return ERR_BAD_URL;
  static const char *wanted[] = {"Date"};
  http.collectHeaders(wanted, 1);
  int code = http.GET();
  if (uint32_t now = parse_http_date(http.header("Date").c_str())) serverNow = now;
  if (client.exceeded()) code = ERR_BAD_JSON;
  if (code == 200) code = read(http);
  http.end();
  return code;
}

static int fetch(const char *path, JsonDocument &doc, const JsonDocument &filter, void *)
{
  return get(path, [&](HTTPClient &http) { return read_json(http, doc, filter); });
}

static int fetch_list(const char *path, const JsonDocument &filter, EachFn each, void *eachCtx, void *)
{
  return get(path, [&](HTTPClient &http) { return read_list(http, filter, each, eachCtx); });
}

static void read_spools()
{
  poll_spools(taskSpools, fetch_list, nullptr);
  Serial.printf("[bambuddy] spools -> %d, %d of %d kept\n", taskSpools.code, taskSpools.count, taskSpools.total);
  xSemaphoreTake(lock, portMAX_DELAY);
  std::swap(taskSpools, sharedSpools);
  xSemaphoreGive(lock);
}

static void process_command(const QueuedCommand &command)
{
  const Job &job = command.job;
  // Read the relevant records again before acting. Only this task owns the HTTP client.
  if (job.cmd == Command::PerformTask) poller.tasksStale = true;
  if (job.cmd == Command::AssignSpool || job.cmd == Command::UnassignSpool) poller.assignedStale = true;
  if (job.cmd == Command::ClearPlate || job.cmd == Command::StartNext) poller.settingsStale = true;
  poll_once(poller, local, fetch, nullptr);
  Request r;
  CommandReply reply;
  int code = command_stale(job, local, command.expected, millis() - command.queuedAt);
  // The printer the button was pressed for, not whichever one is selected by the time this runs.
  if (!code && !command_request(job, command.expected.printer, r)) code = ERR_STALE;
  if (!code) {
    code = send_request(job, r, r.body, reply);
    Serial.printf("[bambuddy] %s %s -> %d\n", r.method, r.path, code);
  } else {
    Serial.printf("[bambuddy] command %d not sent: %d\n", int(job.cmd), code);
  }
  local.toastBad = !command_result(job, code, local.toast, sizeof(local.toast), reply);
  local.answeredRequest = command.request;
  ++local.toastSeq;
  publish_toast();
  poller_after_command(poller, job, code);
  vTaskDelay(pdMS_TO_TICKS(SETTLE_MS));
}

// Reads what the edit screens asked for.
static void process_job_read(const Job &job)
{
  if (job.cmd == Command::LoadJob) {
    load_job(taskJob, job.arg, fetch, nullptr);
    taskJob.now = serverNow;
  } else load_job_trays(taskJob.trays, job.arg, fetch, nullptr);
  taskJob.seq++;
  xSemaphoreTake(lock, portMAX_DELAY);
  sharedJob = taskJob;
  xSemaphoreGive(lock);
}

// Saves the changes to a job, when it is still as it was on the screen.
static int send_changes(const Job &job, const Request &r, char *body, size_t size, CommandReply &reply)
{
  static JobDraft draft;
  xSemaphoreTake(lock, portMAX_DELAY);
  draft = changes.draft;
  const uint32_t identity = changes.identity;
  xSemaphoreGive(lock);
  if (taskJob.job.id != job.arg || taskJob.job.identity != identity) return ERR_STALE;
  int code = check_job(job.arg, identity, fetch, nullptr);
  if (code != 200) return code;
  if (!draft_body(draft, taskJob.job, serverNow, body, size)) return ERR_STALE;
  if (strcmp(body, "{}") != 0) code = send_request(job, r, body, reply);
  if (code < 200 || code >= 300 || draft.when != JobWhen::Top) return code;
  Request move;
  const Job top = {Command::QueueMove, job.arg, -1};
  command_request(top, 0, move);
  int moved = queue_top_body(taskQueue, job.arg, body, size) ? send_request(top, move, body, reply) : ERR_STALE;
  reply.notMoved = moved < 200 || moved >= 300;
  return code;
}

// A command from the Queue screen. It has nothing to do with the printer being managed, so it is
// handled whatever the task is polling at the time.
static void process_queue_command(const QueuedCommand &command)
{
  static char body[JOB_BODY_SIZE > QUEUE_BODY_SIZE ? JOB_BODY_SIZE : QUEUE_BODY_SIZE];
  const Job &job = command.job;
  poll_queue(taskQueue, fetch, nullptr, serverNow);
  Request r;
  CommandReply reply;
  body[0] = 0;
  int code = queue_command_stale(job, taskQueue, command.expected, millis() - command.queuedAt);
  if (!code && !command_request(job, 0, r)) code = ERR_STALE;
  if (!code && job.cmd == Command::QueueMove && !queue_move_body(taskQueue, job.arg, job.arg2, body, sizeof(body))) code = ERR_STALE;
  if (!code) {
    code = job.cmd == Command::QueueEdit ? send_changes(job, r, body, sizeof(body), reply) : send_request(job, r, body, reply);
    Serial.printf("[bambuddy] %s %s -> %d\n", r.method, r.path, code);
  } else {
    Serial.printf("[bambuddy] command %d not sent: %d\n", int(job.cmd), code);
  }
  local.toastBad = !command_result(job, code, local.toast, sizeof(local.toast), reply);
  local.answeredRequest = command.request;
  ++local.toastSeq;
  publish_toast();
  vTaskDelay(pdMS_TO_TICKS(SETTLE_MS));
  poll_queue(taskQueue, fetch, nullptr, serverNow);
  publish_queue();
  local.settledRequest = command.request;
  // At once, not after the round of printers that may follow.
  xSemaphoreTake(lock, portMAX_DELAY);
  shared.settledRequest = local.settledRequest;
  xSemaphoreGive(lock);
}

// What the screen asked for between polls. The task is the only one that changes `poller`.
static TaskHandle_t worker = nullptr;
static Roster localRoster, sharedRoster;
struct Wish {
  uint32_t seq = 0;
  bool fleet = false;
  bool queue = false;
  int printerId = 0;
};
static Wish wish, applied;
static bool discover = true;
static bool fleet = false;
static bool wholeQueue = true; // with the fleet; Home, the first screen, counts the jobs
static uint32_t namesAt = 0;

static void wish_for(bool toFleet, bool queue, int printerId)
{
  if (!lock) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  wish.fleet = toFleet;
  wish.queue = queue;
  wish.printerId = printerId;
  wish.seq++;
  xSemaphoreGive(lock);
  if (worker) xTaskNotifyGive(worker);
}

// The previous printer's job must not flash under the new one's name.
static void reset_printer(int id)
{
  uint32_t toastSeq = local.toastSeq;
  local = Snapshot();
  local.toastSeq = toastSeq;
  local.printerId = id;
  local.seq = 0;
  poller.printerId = id;
  poller.tasksStale = poller.settingsStale = poller.assignedStale = true;
  poller.tasksPolledAt = poller.settingsPolledAt = poller.assignedPolledAt = 0;
  poller.misses = 0;
  poller.workedOnId = 0;
  poller.answeredAt = 0;
  poller.refusedArchive = poller.refusedRun = 0;
}

static void apply_wish()
{
  Wish w;
  xSemaphoreTake(lock, portMAX_DELAY);
  w = wish;
  xSemaphoreGive(lock);
  if (w.seq == applied.seq) return;
  applied = w;
  discover = false;
  fleet = w.fleet;
  wholeQueue = w.queue;
  if (w.fleet || w.printerId <= 0) return;
  if (w.printerId != poller.printerId) reset_printer(w.printerId);
  else poller.printerId = w.printerId;
}

// A command queued for the printer we just left is not sent on to the next one.
static void reject_queued(const QueuedCommand &command)
{
  snprintf(local.toast, sizeof(local.toast), "Status changed. Check the screen.");
  local.toastBad = true;
  local.answeredRequest = command.request;
  local.settledRequest = command.request;
  local.toastSeq++;
}

static void read_roster(bool withStatus)
{
  bool first = !localRoster.attempted;
  bool ok = poll_roster(localRoster, fetch, nullptr, withStatus);
  if (ok || first) {
    localRoster.attempted = true;
    localRoster.seq++;
  }
  // A failed refresh waits out the minute too, or a silent server would be asked on every pass.
  if (ok || !withStatus) namesAt = millis();
}

static void task(void *)
{
  worker = xTaskGetCurrentTaskHandle();
  uint32_t healthAt = 0;
  for (;;) {
    uint32_t wait = (local.seq || localRoster.attempted) ? POLL_MS : 0;
    ulTaskNotifyTake(pdTRUE, wait ? pdMS_TO_TICKS(wait) : 0);

    QueuedCommand command;
    bool received = xQueueReceive(commands, &command, 0) == pdTRUE;

    if (received && is_queue_command(command.job.cmd)) {
      process_queue_command(command);
      received = false;
    } else if (received && (command.job.cmd == Command::LoadJob || command.job.cmd == Command::LoadTrays)) {
      process_job_read(command.job);
      received = false;
    } else if (received && command.job.cmd == Command::LoadSpools) {
      read_spools();
      received = false;
    }

    // The first pass lists printers before any wish, so a wake at startup cannot skip it.
    bool listed = false;
    if (discover) {
      read_roster(true);
      listed = true;
      discover = false;
      // Home keeps reading the fleet until a printer is opened.
      fleet = true;
    } else {
      apply_wish();
    }

    if (fleet) {
      if (received) reject_queued(command);
      if (wholeQueue) {
        poll_queue(taskQueue, fetch, nullptr, serverNow);
        publish_queue();
      }
      if (!listed) read_roster(true);
    } else {
      if (received) process_command(command);
      poll_once(poller, local, fetch, nullptr);
      if (received) local.settledRequest = command.request;
      if (millis() - namesAt >= ROSTER_NAMES_MS) read_roster(false);
    }

    xSemaphoreTake(lock, portMAX_DELAY);
    shared = local;
    sharedRoster = localRoster;
    xSemaphoreGive(lock);

    if (millis() - healthAt >= HEALTH_LOG_MS) {
      healthAt = millis();
      Serial.printf("[health] fw %s, stack left %u B, heap free %u B, lowest %u B, biggest block %u B\n",
                    FW_VERSION, (unsigned)uxTaskGetStackHighWaterMark(nullptr), (unsigned)ESP.getFreeHeap(),
                    (unsigned)ESP.getMinFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    }
  }
}

bool bambuddy_begin()
{
  poller.printerId = settings.printerId;
  local.printerId = settings.printerId; // so the list can outline it before a status has arrived
  lock = xSemaphoreCreateMutex();
  commands = xQueueCreate(4, sizeof(QueuedCommand));
  // 12 KB: the HTTP client and the JSON reader sit on this stack. The roster itself does not.
  if (lock && commands && xTaskCreatePinnedToCore(task, "bambuddy", 12288, nullptr, 1, nullptr, 0) == pdPASS)
    return true;
  if (commands) vQueueDelete(commands);
  if (lock) vSemaphoreDelete(lock);
  commands = nullptr;
  lock = nullptr;
  return false;
}

bool bambuddy_send(Command c, int arg, int arg2, CommandTarget target, uint32_t request)
{
  QueuedCommand queued = {{c, arg, arg2}, target, request, millis()};
  if (!commands || xQueueSend(commands, &queued, 0) != pdTRUE) return false;
  if (c == Command::LoadSpools) { // the old list is not what was asked for
    xSemaphoreTake(lock, portMAX_DELAY);
    sharedSpools.state = SpoolState::Loading;
    xSemaphoreGive(lock);
  }
  if (worker) xTaskNotifyGive(worker); // the task waits on a notification, not on the queue
  return true;
}

void bambuddy_roster(Roster &out)
{
  if (!lock) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  out = sharedRoster;
  xSemaphoreGive(lock);
}

void bambuddy_watch_fleet(bool queue) { wish_for(true, queue, 0); }

void bambuddy_select(int printerId) { wish_for(false, false, printerId); }

int bambuddy_spools(const char *material, int colour, int offset, Spool *out, int max, int &total, SpoolState &state)
{
  total = 0;
  state = SpoolState::None;
  if (!lock) return 0;
  xSemaphoreTake(lock, portMAX_DELAY);
  state = sharedSpools.state;
  int n = spools_page(sharedSpools, material, colour, offset, out, max, total);
  xSemaphoreGive(lock);
  return n;
}

int bambuddy_spools_numbered(int number, int offset, Spool *out, int max, int &total)
{
  total = 0;
  if (!lock) return 0;
  xSemaphoreTake(lock, portMAX_DELAY);
  int n = sharedSpools.state == SpoolState::Ready ? spools_numbered(sharedSpools, number, offset, out, max, total) : 0;
  xSemaphoreGive(lock);
  return n;
}

SpoolState bambuddy_spool_state()
{
  if (!lock) return SpoolState::None;
  xSemaphoreTake(lock, portMAX_DELAY);
  SpoolState state = sharedSpools.state;
  xSemaphoreGive(lock);
  return state;
}

int bambuddy_spool_colours(const char *material, int out[SPOOL_COLOURS])
{
  for (int i = 0; i < SPOOL_COLOURS; i++) out[i] = 0;
  if (!lock) return 0;
  xSemaphoreTake(lock, portMAX_DELAY);
  int n = spools_count_colours(sharedSpools, material, out);
  xSemaphoreGive(lock);
  return n;
}

int bambuddy_spool_materials(SpoolMaterial *out, int max)
{
  if (!lock) return 0;
  xSemaphoreTake(lock, portMAX_DELAY);
  int n = spools_materials(sharedSpools, out, max);
  xSemaphoreGive(lock);
  return n;
}

void bambuddy_queue_info(QueueInfo &out)
{
  if (!lock) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  out = sharedQueue.info;
  xSemaphoreGive(lock);
}

int bambuddy_queue(int offset, QueueItem *out, int max)
{
  if (!lock) return 0;
  xSemaphoreTake(lock, portMAX_DELAY);
  int n = queue_page(sharedQueue, offset, out, max);
  xSemaphoreGive(lock);
  return n;
}

bool bambuddy_queue_job(int id, QueueView &out)
{
  if (!lock) return false;
  xSemaphoreTake(lock, portMAX_DELAY);
  bool found = queue_view(sharedQueue, id, out);
  xSemaphoreGive(lock);
  return found;
}

bool bambuddy_spool(int id, Spool &out)
{
  if (!lock) return false;
  xSemaphoreTake(lock, portMAX_DELAY);
  bool found = sharedSpools.state == SpoolState::Ready && spools_find(sharedSpools, id, out);
  xSemaphoreGive(lock);
  return found;
}

uint32_t bambuddy_job_seq()
{
  if (!lock) return 0;
  xSemaphoreTake(lock, portMAX_DELAY);
  uint32_t seq = sharedJob.seq;
  xSemaphoreGive(lock);
  return seq;
}

void bambuddy_job(JobStore &out)
{
  if (!lock) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  out = sharedJob;
  xSemaphoreGive(lock);
}

void bambuddy_job_changes(const JobDraft &draft, uint32_t identity)
{
  if (!lock) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  changes.draft = draft;
  changes.identity = identity;
  xSemaphoreGive(lock);
}

void bambuddy_snapshot(Snapshot &out)
{
  if (!lock) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  out = shared;
  xSemaphoreGive(lock);
}

#include "sim/fake_bambuddy.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "bambuddy/api.h"
#include "bambuddy/parse.h"
#include "bambuddy/poller.h"
#include "bambuddy/job_edit.h"
#include "bambuddy/spools.h"
#include "bambuddy/service.h"
#include "bambuddy/response_json.h"
#include "sim/state.h"
#include "sim/live_bambuddy.h"

void toast(const char *text, bool bad)
{
  snprintf(cur.toast, sizeof(cur.toast), "%s", text);
  cur.toastBad = bad;
  cur.toastSeq++;
}

static void start_next()
{
  snprintf(cur.state, sizeof(cur.state), "RUNNING");
  snprintf(cur.job, sizeof(cur.job), "%s", cur.nextName);
  cur.progress = 0;
  cur.layer = 0;
  cur.remainingMin = cur.nextSeconds / 60;
  cur.nextId = 0;
  cur.queued = cur.queued > 0 ? cur.queued - 1 : 0;
}

// ---------------------------------------------------------------- spools

static SpoolStore inventory;
static int spoolsReadyAfterMs = 700; // how long the pretend Bambuddy takes over the list
static uint32_t spoolsAskedAt = 0;
bool moreMaterials = false;
bool spoolsFail = false;      // for the picture of a list that didn't come

static void make_inventory()
{
  static const struct {
    const char *material, *brand;
  } kinds[] = {{"PLA", "Bambu Lab"}, {"PLA", "Prusament"}, {"PLA", "eSun"},      {"PETG", "Prusament"},
               {"PETG", "Bambu Lab"}, {"ABS", "Bambu Lab"}, {"TPU", "Polymaker"}, {"PA6-CF", "Polymaker"},
               {"PLA Flexible", "ELEGOO"}, {"PLA Flexible", "SUNLU"}, {"PLA Flexible", "eSun"}, {"PLA Flexible", "Bambu Lab"}};
  static const struct {
    const char *name;
    uint32_t rgb;
  } colours[] = {{"Jade White", 0xF5F5F0}, {"Galaxy Black", 0x101010}, {"Fire Engine Red", 0xC12E1F},
                 {"Azure Blue", 0x2F6FDB}, {"Grass Green", 0x1F8A3B},  {"Signal Yellow with a long name", 0xF2C037}};
  inventory.count = inventory.total = 0;
  int id = 1;
  for (const auto &k : kinds)
    for (const auto &c : colours) {
      if ((id * 7) % 5 == 0) { // not every brand has every colour
        id++;
        continue;
      }
      JsonDocument o;
      char rgba[12];
      snprintf(rgba, sizeof(rgba), "%06XFF", (unsigned)c.rgb);
      o["id"] = id++;
      o["material"] = k.material;
      o["brand"] = k.brand;
      o["color_name"] = c.name;
      o["rgba"] = rgba;
      if (id % 9 != 0) {
        o["label_weight"] = 1000;
        o["weight_used"] = id % 11 == 0 ? 1000 : 1000 - (id * 137) % 1000;
      }
      spools_add(inventory, o.as<JsonObjectConst>());
    }
  static const char *const more[] = {"ASA", "PC", "PVA", "HIPS", "PP", "PET-CF", "PLA-CF", "PETG-CF"};
  for (const char *m : more) {
    if (!moreMaterials) break;
    JsonDocument o;
    o["id"] = id++;
    o["material"] = m;
    spools_add(inventory, o.as<JsonObjectConst>());
  }
}

int bambuddy_spools(const char *material, int colour, int offset, Spool *out, int max, int &total, SpoolState &state)
{
  state = inventory.state;
  if (state != SpoolState::Ready) {
    total = 0;
    return 0;
  }
  return spools_page(inventory, material, colour, offset, out, max, total);
}

int bambuddy_spools_numbered(int number, int offset, Spool *out, int max, int &total)
{
  total = 0;
  return inventory.state == SpoolState::Ready ? spools_numbered(inventory, number, offset, out, max, total) : 0;
}

SpoolState bambuddy_spool_state() { return inventory.state; }

int bambuddy_spool_materials(SpoolMaterial *out, int max)
{
  return inventory.state == SpoolState::Ready ? spools_materials(inventory, out, max) : 0;
}

int bambuddy_spool_colours(const char *material, int out[SPOOL_COLOURS])
{
  return spools_count_colours(inventory, material, out);
}

bool bambuddy_spool(int id, Spool &out)
{
  return inventory.state == SpoolState::Ready && spools_find(inventory, id, out);
}

// ---------------------------------------------------------------- the print queue

std::vector<MockJob> mockQueue;
QueueStore queueStore; // live mode's too
static const char *const MOCK_NOW = "2026-12-24T18:18:00Z";
int mockQueueCode = 200; // for the pictures of a queue that can't be read

void make_queue()
{
  mockQueue = {
      {101, "Articulated_dragon_plate_1", 1, "dundeez01", "P1S", 192, "#2F5BD6", true, false, nullptr},
      {102, "Hugo Turns 2", 1, "dundeez01", "P1S", 83, "#F5C518,#101010", false, false, nullptr},
      {103, "Phone_stand_v3", 0, nullptr, "P1S", 48, "#2F5BD6,#F5C518,#D83A3A", false, false, nullptr},
      {104, "Cable_clip_x12", 4, "dundeez04", "P1S", 65, "#FFFFFF", false, true, nullptr},
      {105, "Benchy_x4", 0, nullptr, "P1S", 130, "#D83A3A", false, false, "2026-12-24T21:30:00Z"},
      {106, "Fidget_gears_plate_2", 5, "dundeez06", "P1S", 100, "#2F5BD6,#F5C518,#D83A3A,#101010,#FFFFFF", false, false, nullptr},
      {107, "Vase_spiral", 0, nullptr, "P1S", 242, "", false, false, nullptr},
  };
}

static int fetch_mock_queue(const char *, JsonDocument &doc, const JsonDocument &filter, void *)
{
  if (mockQueueCode != 200) return mockQueueCode;
  JsonDocument all;
  JsonArray list = all.to<JsonArray>();
  int position = 0;
  for (const MockJob &m : mockQueue) {
    JsonObject o = list.add<JsonObject>();
    o["id"] = m.id;
    o["position"] = ++position;
    o["status"] = m.printing ? "printing" : "pending";
    if (m.printerId) {
      o["printer_id"] = m.printerId;
      o["printer_name"] = m.printer;
    } else o["target_model"] = m.model;
    o["sliced_for_model"] = m.model;
    o["manual_start"] = m.staged;
    if (m.scheduled) o["scheduled_time"] = m.scheduled;
    o["library_file_name"] = std::string(m.name) + ".gcode.3mf";
    o["print_time_seconds"] = m.minutes * 60;
    o["filament_color"] = m.colours;
  }
  std::string body;
  serializeJson(all, body);
  return deserializeJson(doc, body, DeserializationOption::Filter(filter)) ? ERR_BAD_JSON : 200;
}

void read_mock_queue() { poll_queue(queueStore, fetch_mock_queue, nullptr, parse_iso_time(MOCK_NOW)); }
void bambuddy_queue_info(QueueInfo &out) { out = queueStore.info; }
int bambuddy_queue(int offset, QueueItem *out, int max) { return queue_page(queueStore, offset, out, max); }
bool bambuddy_queue_job(int id, QueueView &out) { return queue_view(queueStore, id, out); }

// ---------------------------------------------------------------- one job, for editing

// What the edit screens read, as Bambuddy words it, so the panel's own reading runs on it.
static JobStore jobStore;

static struct {
  JobDraft draft;
  uint32_t identity = 0;
} jobChanges;

bool mockTraysFail = false;
static uint32_t jobReadyAt = 0;
static Job jobAsked;

static int fetch_mock_job(const char *path, JsonDocument &doc, const JsonDocument &filter, void *)
{
  static const char *const colours[] = {"#2F5BD6", "#F5C518", "#D83A3A", "#101010", "#FFFFFF"};
  const std::string p = path;
  std::string body;
  int id = 0;
  if (sscanf(path, "/api/v1/queue/%d", &id) == 1) {
    for (const MockJob &m : mockQueue) {
      if (m.id != id) continue;
      JsonDocument o;
      o["id"] = id;
      o["status"] = m.printing ? "printing" : "pending";
      if (m.printerId) o["printer_id"] = m.printerId;
      else o["target_model"] = m.model;
      o["sliced_for_model"] = m.model;
      o["manual_start"] = m.staged;
      if (m.scheduled) o["scheduled_time"] = m.scheduled;
      o["library_file_name"] = std::string(m.name) + ".gcode.3mf";
      if (id != 107) o["library_file_id"] = id;
      o["estimated_cost"] = 0.74;
      if (id == 102) {
        o["ams_mapping"][0] = 1;
        o["ams_mapping"][1] = 0;
      }
      serializeJson(o, body);
    }
  } else if (sscanf(path, "/api/v1/library/files/%d/filament-requirements", &id) == 1) {
    JsonDocument o;
    const int n = id == 102 ? 2 : id == 103 ? 3 : id == 106 ? 5 : 1;
    for (int i = 0; i < n; i++) {
      JsonObject f = o["filaments"].add<JsonObject>();
      f["slot_id"] = i + 1;
      f["type"] = i == 2 ? "PETG" : "PLA";
      f["color"] = id == 102 ? colours[i ? 3 : 1] : colours[i];
      f["used_grams"] = 13.5 + 12 * i;
    }
    serializeJson(o, body);
  } else if (p.find("/status") != std::string::npos) {
    if (mockTraysFail) return 503;
    const bool on = p != "/api/v1/printers/5/status";
    body = std::string("{\"connected\":") + (on ? "true" : "false") + R"(,"ams":[{"id":0,"tray":[
      {"id":0,"tray_type":"PLA","tray_color":"111111FF","exists":true},{"id":1,"tray_type":"PLA","tray_color":"F5C518FF","exists":true},
      {"id":2,"tray_type":"PETG","tray_color":"D83A3AFF","exists":true},{"id":3,"tray_type":"PLA","tray_color":"8FD3F4FF","exists":true}]},
      {"id":1,"tray":[{"id":0,"tray_type":"PLA","tray_color":"2F5BD6FF","exists":true},{"id":1,"tray_type":"","exists":false}]}],
      "vt_tray":[{"id":254,"tray_type":"TPU","tray_color":"FFFFFFFF"}]})";
  } else if (p.find("/assignments") != std::string::npos) {
    int printer = 0;
    sscanf(strstr(path, "printer_id="), "printer_id=%d", &printer);
    JsonDocument o;
    const char *names[] = {"Black", "Yellow", "Red", "Ice Blue"};
    for (int i = 0; i < 4; i++) {
      JsonObject a = o.add<JsonObject>();
      a["printer_id"] = printer;
      a["ams_id"] = 0;
      a["tray_id"] = i;
      a["spool_id"] = i + 1;
      a["spool"]["brand"] = i == 2 ? "Bambu Lab" : "eSUN";
      a["spool"]["color_name"] = names[i];
      a["spool"]["label_weight"] = 1000;
      a["spool"]["weight_used"] = i == 1 ? 990 : 180 + i * 200;
    }
    serializeJson(o, body);
  } else if (p.find("/settings") != std::string::npos) body = R"({"currency":"USD"})";
  if (body.empty()) return 404;
  return deserializeJson(doc, body, DeserializationOption::Filter(filter)) ? ERR_BAD_JSON : 200;
}

static void read_job_asked()
{
  FetchFn from = live ? fetch : fetch_mock_job;
  if (jobAsked.cmd == Command::LoadJob) {
    load_job(jobStore, jobAsked.arg, from, nullptr);
    jobStore.now = live ? (uint32_t)time(nullptr) : parse_iso_time(MOCK_NOW);
  } else load_job_trays(jobStore.trays, jobAsked.arg, from, nullptr);
  jobStore.seq++;
  jobReadyAt = 0;
}

uint32_t bambuddy_job_seq() { return jobStore.seq; }
void bambuddy_job(JobStore &out) { out = jobStore; }

void bambuddy_job_changes(const JobDraft &draft, uint32_t identity)
{
  jobChanges.draft = draft;
  jobChanges.identity = identity;
}

static void apply_changes(const Job &job)
{
  for (size_t i = 0; i < mockQueue.size(); i++) {
    if (mockQueue[i].id != job.arg) continue;
    MockJob m = mockQueue[i];
    const JobDraft &d = jobChanges.draft;
    m.printerId = d.any ? 0 : d.printerId;
    m.printer = m.printerId == 1 ? "dundeez01" : m.printerId == 4 ? "dundeez04" : "dundeez06";
    static std::string at;
    char text[24];
    format_iso_time(text, sizeof(text), parse_iso_time(MOCK_NOW) + (uint32_t)draft_delay(d));
    if (d.when != JobWhen::Later) m.scheduled = nullptr;
    else if (d.timeSet) m.scheduled = (at = text).c_str();
    if (d.when == JobWhen::Top) m.staged = false;
    mockQueue.erase(mockQueue.begin() + (long)i);
    mockQueue.insert(mockQueue.begin() + (d.when == JobWhen::Top ? 1 : (long)i), m);
    break;
  }
  read_mock_queue();
}

static void apply_to_queue(const Job &job)
{
  for (size_t i = 0; i < mockQueue.size(); i++) {
    if (mockQueue[i].id != job.arg) continue;
    size_t other = job.arg2 < 0 ? i - 1 : i + 1; // wraps past the end when there is none
    if (job.cmd == Command::QueueStart) mockQueue[i].staged = false;
    else if (job.cmd == Command::QueueRemove) mockQueue.erase(mockQueue.begin() + (long)i);
    else if (other < mockQueue.size()) std::swap(mockQueue[i], mockQueue[other]);
    break;
  }
  read_mock_queue();
}

// Pretends to be Bambuddy: applies the command to the made-up state.
static void apply(const Job &job)
{
  switch (job.cmd) {
  case Command::Pause:  snprintf(cur.state, sizeof(cur.state), "PAUSE"); break;
  case Command::Resume: snprintf(cur.state, sizeof(cur.state), "RUNNING"); break;
  case Command::Stop:
    snprintf(cur.state, sizeof(cur.state), "FAILED");
    cur.awaitingPlateClear = true; // Bambuddy raises the gate after any print that ends
    break;
  case Command::ClearPlate:
    cur.awaitingPlateClear = false;
    if (cur.nextId != 0 && !cur.nextManual) start_next();
    else snprintf(cur.state, sizeof(cur.state), "IDLE");
    break;
  case Command::ClearErrors:   cur.errorCount = 0; break;
  case Command::ResumeQueue:   cur.queued += cur.held; cur.held = 0; break;
  case Command::StartNext:     start_next(); break;
  case Command::VerdictGood:
  case Command::VerdictReject: cur.verdictPending = false; break;
  case Command::AssignSpool:
  case Command::UnassignSpool: {
    int ams = slot_ams(job.arg2), tray = slot_tray(job.arg2), n = 0;
    for (int i = 0; i < cur.assignedCount; i++) // out of this slot, and (a move) out of any other
      if (!(cur.assigned[i].ams == ams && cur.assigned[i].tray == tray) && cur.assigned[i].spoolId != job.arg)
        cur.assigned[n++] = cur.assigned[i];
    cur.assignedCount = n;
    if (job.cmd == Command::AssignSpool && n < MAX_SLOTS) {
      Assignment &a = cur.assigned[cur.assignedCount++];
      a = Assignment();
      a.ams = (uint8_t)ams;
      a.tray = (uint8_t)tray;
      a.spoolId = job.arg;
      for (int i = 0; i < inventory.count; i++)
        if (inventory.items[i].id == job.arg) {
          snprintf(a.name, sizeof(a.name), "%s", inventory.items[i].name);
          a.remainG = inventory.items[i].remainG;
        }
    }
    break;
  }
  case Command::LoadSpools: // handled where they are sent
  case Command::LoadJob:
  case Command::LoadTrays: break;
  case Command::QueueEdit: apply_changes(job); break;
  case Command::QueueStart:
  case Command::QueueRemove:
  case Command::QueueMove: apply_to_queue(job); break;
  case Command::PerformTask:
    cur.tasksDue = cur.tasksWarn = 0;
    for (int i = 0; i < cur.taskCount; i++) {
      Task &t = cur.tasks[i];
      if (t.id == job.arg) {
        t.level = 0;
        t.left = t.interval;
        t.since = 0;
        t.performed = true;
        t.lastPerformed++;
      }
      if (t.level == 2) cur.tasksDue++;
      if (t.level == 1) cur.tasksWarn++;
    }
    std::stable_sort(cur.tasks, cur.tasks + cur.taskCount, more_urgent);
    break;
  }
}

// ---------------------------------------------------------------- commands

std::string lastEdit; // the last PATCH that would have been sent for a job
unsigned mockCommands = 0;
int answerAfterMs = 500;
bool commandsFail = false; // with a server error
static const int SETTLE_MS = 400;
SentCommand sent;

bool bambuddy_send(Command c, int arg, int arg2, CommandTarget, uint32_t request)
{
  if (c == Command::LoadSpools) { // nothing is sent: the list is read again
    inventory.state = SpoolState::Loading;
    spoolsAskedAt = millis();
    return true;
  }
  if (c == Command::LoadJob || c == Command::LoadTrays) {
    if (jobReadyAt) return false;
    jobAsked = {c, arg, arg2};
    jobReadyAt = millis() + 400;
    return true;
  }
  if (sent.waiting) return false;
  ++mockCommands;
  sent.job = {c, arg, arg2};
  sent.request = request;
  sent.waiting = true;
  sent.at = millis();
  return true;
}

void bambuddy_tick()
{
  if (inventory.state == SpoolState::Loading && millis() - spoolsAskedAt >= (uint32_t)spoolsReadyAfterMs) {
    if (live) poll_spools(inventory, fetch_list, nullptr);
    else if (spoolsFail) inventory.state = SpoolState::Failed;
    else {
      make_inventory();
      inventory.state = SpoolState::Ready;
    }
  }
  if (jobReadyAt && (int32_t)(millis() - jobReadyAt) >= 0) read_job_asked();
  if (sent.waiting && millis() - sent.at >= (uint32_t)answerAfterMs) {
    sent.waiting = false;
    cur.answeredRequest = sent.request;
    Request r;
    bool any = command_request(sent.job, live ? session.poller.printerId : 1, r);
    static char places[QUEUE_BODY_SIZE];
    const char *body = r.body;
    if (sent.job.cmd == Command::QueueMove && queue_move_body(queueStore, sent.job.arg, sent.job.arg2, places, sizeof(places))) body = places;
    static char edit[JOB_BODY_SIZE];
    if (sent.job.cmd == Command::QueueEdit && draft_body(jobChanges.draft, jobStore.job, jobStore.now, edit, sizeof(edit))) {
      body = edit;
      lastEdit = edit;
    }
    printf("[sim] would send: %s %s %s\n", any ? r.method : "(nothing)", r.path, body);
    if (live) {
      cur.settledRequest = sent.request;
      toast("Simulator: not sent", true);
    } else {
      char text[sizeof(cur.toast)];
      bool ok = command_result(sent.job, commandsFail ? 500 : any ? 200 : 0, text, sizeof(text));
      toast(text, !ok);
      sent.settling = any;
      if (commandsFail) sent.job.cmd = Command::LoadSpools; // nothing changes
      sent.at = millis();
    }
  }
  if (sent.settling && millis() - sent.at >= SETTLE_MS) {
    sent.settling = false;
    cur.settledRequest = sent.request;
    apply(sent.job);
    cur.seq++;
  }
}

// Desktop simulator: runs the panel's real UI code in a window the size of a panel's screen.
//
//   program                 interactive, made-up states (Left/Right to switch, Q to quit)
//   program --live          interactive, read-only status from a real Bambuddy
//                           (BAMBUDDY_URL and BAMBUDDY_KEY; the printer list chooses which
//                           one, and BAMBUDDY_PRINTER is optional)
//   program --shots <dir>   no window; writes a .bmp of every screen the panel can show, the
//                           same with the touch targets framed (targets/), and checks.txt
//   program --web <dir>     writes the settings web page as the panel would serve it, in each
//                           of its states, as .html files
//   program --demo <dir>    no window; plays a scripted tour of the panel and writes it as raw
//                           video frames
//
// Buttons work with the mouse. Commands change the made-up state and print the request the
// panel would send; nothing is ever sent anywhere, in live mode either.
//
// What is the panel's own code here: app/, features/ and ui/, the parsing, the request building and the polling
// round (poller.cpp). What is stood in for: the display and touch drivers, the background task
// and HTTP (curl, in this thread), the LED, and Bambuddy itself in made-up mode.
#include <SDL2/SDL.h>
#include <lvgl.h>

#include <algorithm>
#include <curl/curl.h>
#include <climits>

#include <chrono>
#include <cctype>
#include <sys/stat.h>
#include <sstream>
#include <string>
#include <vector>

#include "bambuddy/api.h"
#include "bambuddy/parse.h"
#include "sim/checks.h"
#include "platform/display.h"
#include "ui/icons.h"
#include "features/setup/fw_check.h"
#include "features/setup/messages.h"
#include "platform/nfc.h"
#include "bambuddy/poller.h"
#include "bambuddy/print_queue.h"
#include "bambuddy/job_edit.h"
#include "ui/backlight.h"
#include "sim/scenarios.h"
#include "features/setup/setup_page.h"
#include "bambuddy/spools.h"
#include "app/ui_app.h"
#include "ui/message_screen.h"
#include "ui/panel.h"
#include "features/queue/job_edit_screen.h"
#include "bambuddy/command_rules.h"
#include "bambuddy/service.h"
#include "features/maintenance/maintenance_text.h"
#include "ui/command.h"
#include "ui/navigator.h"

static Snapshot cur;
static const int screenW = 480, screenH = 272;
static bool live = false;
static bool ledR, ledG, ledB;
static Poller poller;
// Live mode, mirroring the panel's background task: list printers first, and while the list is
// on screen keep reading the fleet instead of one printer's queue.
static Roster liveRoster;
static bool liveFleet = false;
static bool liveQueue = true; // and the whole queue, for Home and the Queue screen
static bool liveDiscover = true;
static bool livePollSoon = false;
static uint32_t liveNamesAt = 0;
static int savedPrinterId = 0; // BAMBUDDY_PRINTER, when it was set

// ---------------------------------------------------------------- what the panel code calls

// For the picture of a dimmed panel: when set, the clock jumps a minute ahead once that many
// milliseconds have passed without a touch, so the screenshots needn't wait it out.
static int restAfterMs = 0;
static uint32_t skipped = 0, quietSince = 0;
static bool fingerDown = false; // a pretend finger, for screenshots of pressed buttons

// The demo runs on a clock of its own, so it takes the same frames every time and needn't
// wait for its minute to pass.
static bool virtualClock = false;
static uint32_t virtualMs = 0;
static void demo_frames_until_now();

uint32_t millis()
{
  if (virtualClock) return virtualMs;
  using namespace std::chrono;
  static const auto start = steady_clock::now();
  uint32_t real = (uint32_t)duration_cast<milliseconds>(steady_clock::now() - start).count();
  if (fingerDown || !restAfterMs) quietSince = real;
  else if (real - quietSince > (uint32_t)restAfterMs) {
    skipped += 61000;
    quietSince = real;
  }
  return real + skipped;
}

void display_led(bool r, bool g, bool b)
{
  ledR = r;
  ledG = g;
  ledB = b;
}

static int backlight = 100;
void display_brightness(uint8_t percent) { backlight = percent; }

static int settingsAsked = 0;
void panel_restart(bool intoSettings)
{
  settingsAsked += intoSettings;
  printf("[sim] the panel would restart%s\n", intoSettings ? " into its settings screen" : "");
}

// The previous printer's job must not flash under the new one's name.
static void reset_live_printer(int id)
{
  uint32_t toastSeq = cur.toastSeq;
  cur = Snapshot();
  cur.toastSeq = toastSeq;
  cur.printerId = id;
  poller.printerId = id;
  poller.tasksStale = poller.settingsStale = poller.assignedStale = true;
  poller.tasksPolledAt = poller.settingsPolledAt = poller.assignedPolledAt = 0;
  poller.misses = 0;
  poller.workedOnId = 0;
  poller.answeredAt = 0;
  poller.refusedArchive = poller.refusedRun = 0;
}

void panel_select_printer(int id)
{
  if (!live) {
    cur.printerId = id; // the screenshot tour checks the tap landed on this printer
    return;
  }
  bool wasFleet = liveFleet;
  liveFleet = false;
  if (id <= 0) return;
  if (id != poller.printerId) {
    reset_live_printer(id);
    livePollSoon = true; // the list stays up until this printer's first status
  } else {
    poller.printerId = id;
    cur.printerId = id;
    if (wasFleet) livePollSoon = true;
  }
}

static void watch_fleet(bool queue)
{
  if (!live) return;
  liveFleet = true;
  liveQueue = queue;
  livePollSoon = true;
}

void panel_show_printers() { watch_fleet(false); }
void panel_show_queue() { watch_fleet(true); }

static void toast(const char *text, bool bad)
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

// ---------------------------------------------------------------- made-up inventory

static SpoolStore inventory;
static int spoolsReadyAfterMs = 700; // how long the pretend Bambuddy takes over the list
static uint32_t spoolsAskedAt = 0;
static bool spoolsFail = false;      // for the picture of a list that didn't come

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

// ---------------------------------------------------------------- made-up print queue

// Kept as Bambuddy keeps it and read through the panel's own parser.
struct MockJob {
  int id;
  const char *name;
  int printerId; // 0: any printer of `model`
  const char *printer, *model;
  int minutes;
  const char *colours;
  bool printing, staged;
  const char *scheduled;
};
static std::vector<MockJob> mockQueue;
static QueueStore queueStore; // live mode's too
static const char *const MOCK_NOW = "2026-12-24T18:18:00Z";
static int mockQueueCode = 200; // for the pictures of a queue that can't be read

static void make_queue()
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

static void read_mock_queue() { poll_queue(queueStore, fetch_mock_queue, nullptr, parse_iso_time(MOCK_NOW)); }

void bambuddy_queue_info(QueueInfo &out) { out = queueStore.info; }
int bambuddy_queue(int offset, QueueItem *out, int max) { return queue_page(queueStore, offset, out, max); }
bool bambuddy_queue_job(int id, QueueView &out) { return queue_view(queueStore, id, out); }

// ---------------------------------------------------------------- made-up job details

// What the edit screens read, as Bambuddy words it, so the panel's own reading runs on it.
static JobStore jobStore;
static struct {
  JobDraft draft;
  uint32_t identity = 0;
} jobChanges;
static bool mockTraysFail = false;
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

static int fetch(const char *path, JsonDocument &doc, const JsonDocument &filter, void *);
static int fetch_list(const char *path, const JsonDocument &filter, EachFn each, void *eachCtx, void *);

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

static std::string lastEdit; // the last PATCH that would have been sent for a job

// A command takes Bambuddy a moment, as it does on the panel: the answer comes after
// `answerAfterMs`, and the made-up state is "read again" a little after that.
static unsigned mockCommands = 0;
static int answerAfterMs = 500;
static bool commandsFail = false; // with a server error
static const int SETTLE_MS = 400;
static struct {
  bool waiting = false, settling = false;
  Job job;
  uint32_t request;
  uint32_t at = 0;
} sent;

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

// Call often: answers the command that was sent, when its time has come.
static void bambuddy_tick()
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
    bool any = command_request(sent.job, live ? poller.printerId : 1, r);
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

// ---------------------------------------------------------------- live mode (read-only)

static std::string env(const char *name) { const char *v = getenv(name); return v ? v : ""; }

// Live mode accepts a plain HTTP address and a positive printer id.
static bool safe_url(const std::string &s)
{
  for (char c : s)
    if (!isalnum((unsigned char)c) && !strchr(":/._-[]", c)) return false;
  return s.rfind("http://", 0) == 0;
}

static bool digits(const std::string &s)
{
  if (s.empty()) return false;
  for (char c : s)
    if (!isdigit((unsigned char)c)) return false;
  return true;
}

struct StreamReader {
  std::istream &in;
  int read() { return in.get(); }
};

static size_t receive_body(char *data, size_t size, size_t count, void *ctx)
{
  auto &body = *static_cast<std::string *>(ctx);
  const size_t bytes = size * count;
  if (bytes > 2 * 1024 * 1024 - body.size()) return 0;
  body.append(data, bytes);
  return bytes;
}

static int get(const char *path, std::string &body)
{
  CURL *curl = curl_easy_init();
  if (!curl) return ERR_NO_MEMORY;
  std::string key = "X-API-Key: " + env("BAMBUDDY_KEY");
  curl_slist *headers = curl_slist_append(nullptr, key.c_str());
  if (!headers) { curl_easy_cleanup(curl); return ERR_NO_MEMORY; }
  std::string url = env("BAMBUDDY_URL") + path;
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
  curl_easy_setopt(curl, CURLOPT_NOPROXY, "*");
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 4L);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receive_body);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
  CURLcode result = curl_easy_perform(curl);
  long code = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
  curl_easy_cleanup(curl);
  curl_slist_free_all(headers);
  if (result != CURLE_OK) return result == CURLE_WRITE_ERROR ? ERR_BAD_JSON : -1;
  return static_cast<int>(code);
}

static int fetch(const char *path, JsonDocument &doc, const JsonDocument &filter, void *)
{
  std::string body;
  const int code = get(path, body);
  return code == 200 && deserializeJson(doc, body, DeserializationOption::Filter(filter)) ? ERR_BAD_JSON : code;
}

static int fetch_list(const char *path, const JsonDocument &filter, EachFn each, void *eachCtx, void *)
{
  std::string body;
  const int code = get(path, body);
  std::istringstream in(body);
  auto reader = StreamReader{in};
  return code == 200 && !read_each(reader, filter, each, eachCtx) ? ERR_BAD_JSON : code;
}

// ---------------------------------------------------------------- screenshots

// As on the panel: LVGL draws a tenth of the screen at a time, and each strip is "sent" to
// the frame, so strip rendering gets exercised too. Both hold 16-bit pixels.
static std::vector<uint16_t> frame, strip;

static void flush_strip(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
  int w = lv_area_get_width(a);
  for (int y = a->y1; y <= a->y2; y++)
    memcpy(&frame[y * screenW + a->x1], px + (y - a->y1) * w * 2, w * 2);
  lv_display_flush_ready(d);
}

static bool write_bmp(const std::string &path)
{
  FILE *f = fopen(path.c_str(), "wb");
  if (!f) return false;
  const uint32_t row = (screenW * 3 + 3) & ~3u, size = 54 + row * screenH; // rows pad to 4 bytes
  uint8_t h[54] = {'B', 'M'};
  auto put = [&](int at, uint32_t v) { memcpy(h + at, &v, 4); };
  put(2, size);
  put(10, 54);
  put(14, 40);
  put(18, screenW);
  put(22, screenH);
  h[26] = 1;
  h[28] = 24;
  put(34, row * screenH);
  fwrite(h, 1, 54, f);

  const uint8_t pad[3] = {0, 0, 0};
  for (int y = screenH - 1; y >= 0; y--) {
    for (int x = 0; x < screenW; x++) {
      uint16_t p = frame[y * screenW + x];
      uint8_t r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
      uint8_t bgr[3] = {(uint8_t)(b << 3 | b >> 2), (uint8_t)(g << 2 | g >> 4), (uint8_t)(r << 3 | r >> 2)};
      fwrite(bgr, 1, 3, f);
    }
    fwrite(pad, 1, row - screenW * 3, f);
  }
  fclose(f);
  return true;
}

static int fingerX = 0, fingerY = 0; // where the pretend finger is

static const int NOTICE_WAIT_MS = 6200; // a notice is gone after this, a failure's too

static lv_display_t *shotDisplay;

// The screenshot, then the same screen with its touch targets framed (targets/), and the
// checks on what it shows (checks.cpp).
static bool save(const std::string &dir, const char *name)
{
  std::string path = dir + "/" + name + ".bmp";
  if (!write_bmp(path)) {
    fprintf(stderr, "can't write %s\n", path.c_str());
    return false;
  }
  checks_run(name);
  checks_overlay_show();
  lv_refr_now(shotDisplay);
  bool ok = write_bmp(dir + "/targets/" + name + ".bmp");
  checks_overlay_hide();
  lv_refr_now(shotDisplay);
  if (!ok) {
    fprintf(stderr, "can't write into %s/targets\n", dir.c_str());
    return false;
  }
  lv_mem_monitor_t m;
  lv_mem_monitor(&m);
  printf("%s  led=%c%c%c  backlight %d%%  lvgl mem %u now, peak %u of %u\n", path.c_str(), ledR ? 'R' : '-',
         ledG ? 'G' : '-', ledB ? 'B' : '-', backlight, (unsigned)(m.total_size - m.free_size), (unsigned)m.max_used,
         (unsigned)m.total_size);
  fflush(stdout);
  return true;
}

static void spin(int ms)
{
  for (uint32_t t = millis(); millis() - t < (uint32_t)ms;) {
    bambuddy_tick();
    ui_update(cur);
    lv_timer_handler();
    if (virtualClock) {
      virtualMs += 5;
      demo_frames_until_now();
    } else SDL_Delay(5);
  }
}

// Holds the finger at a point for a while, as LVGL would see a real press.
static void press(lv_display_t *disp, int x, int y, int ms)
{
  fingerX = x;
  fingerY = y;
  fingerDown = true;
  spin(ms);
  lv_refr_now(disp);
}

static void release()
{
  fingerDown = false;
  spin(400); // let the release animation finish
}

// A quick tap, then a redraw as the panel's loop would do it.
static void tap(lv_display_t *disp, lv_point_t at)
{
  press(disp, at.x, at.y, 120);
  fingerDown = false;
  spin(400); // until the button has faded back, so the picture doesn't depend on timing
  ui_update(cur);
  lv_refr_now(disp);
}

// The first button on show under `o` whose label has `text` in it; with no text, the first
// that holds an icon. Buttons are looked up by what they say, not where they are, so the
// screenshots work on a screen of any size.
static lv_obj_t *find_button(lv_obj_t *o, const char *text)
{
  if (lv_obj_check_type(o, &lv_button_class) && lv_obj_is_visible(o)) {
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
      lv_obj_t *c = lv_obj_get_child(o, i);
      if (text ? lv_obj_check_type(c, &lv_label_class) && strstr(lv_label_get_text(c), text) != nullptr
               : lv_obj_check_type(c, &lv_image_class))
        return o;
    }
  }
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
    if (lv_obj_t *found = find_button(lv_obj_get_child(o, i), text)) return found;
  return nullptr;
}

// The `nth` button on show under `o` that holds an icon, counting from 0, in the order they
// were made: in the status screen's header the spool, then the wrench.
static lv_obj_t *find_icon_button(lv_obj_t *o, int &nth)
{
  if (lv_obj_check_type(o, &lv_button_class) && lv_obj_is_visible(o))
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
      if (lv_obj_check_type(lv_obj_get_child(o, i), &lv_image_class) && nth-- == 0) return o;
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
    if (lv_obj_t *found = find_icon_button(lv_obj_get_child(o, i), nth)) return found;
  return nullptr;
}

static lv_point_t icon_button(int nth, const char *what)
{
  lv_obj_update_layout(lv_screen_active());
  lv_obj_t *b = find_icon_button(lv_screen_active(), nth);
  if (!b) {
    fprintf(stderr, "no %s on the screen\n", what);
    exit(1);
  }
  lv_area_t a;
  lv_obj_get_coords(b, &a);
  return {(a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2};
}

// The spool and the wrench, by their pictures. Counting icon buttons would tap the wrong one.
static lv_obj_t *find_icon_src(lv_obj_t *o, const lv_image_dsc_t *icon)
{
  if (lv_obj_check_type(o, &lv_image_class) && lv_obj_is_visible(o)) {
    const void *src = lv_image_get_src(o);
    if (src == icon) {
      for (lv_obj_t *p = o; p; p = lv_obj_get_parent(p))
        if (lv_obj_check_type(p, &lv_button_class)) return p;
      return o;
    }
  }
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
    if (lv_obj_t *found = find_icon_src(lv_obj_get_child(o, i), icon)) return found;
  return nullptr;
}

static lv_point_t icon_src(const lv_image_dsc_t *icon, const char *what)
{
  lv_obj_update_layout(lv_screen_active());
  lv_obj_t *o = find_icon_src(lv_screen_active(), icon);
  if (!o) {
    fprintf(stderr, "no %s on the screen\n", what);
    exit(1);
  }
  lv_area_t area;
  lv_obj_get_coords(o, &area);
  return {(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2};
}
#define SPOOL icon_src(&icon_spool, "spool")
#define WRENCH icon_src(&icon_wrench, "wrench")

// The middle of that button. Stops the run when the screen has no such button: the
// screenshots would be of something else than their names say.
// The clickable ancestor of a label, so a printer row can be tapped by the name it shows.
static lv_obj_t *find_label_text(lv_obj_t *o, const char *text)
{
  if (lv_obj_check_type(o, &lv_label_class) && lv_obj_is_visible(o) &&
      strcmp(lv_label_get_text(o), text) == 0)
    return o;
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
    if (lv_obj_t *found = find_label_text(lv_obj_get_child(o, i), text)) return found;
  return nullptr;
}

// Tags for the N and S keys, and for the pictures.
extern bool simNfc;

static void scan_printer()
{
  NfcScan scan;
  scan.kind = NfcKind::Printer;
  scan.id = 1;
  nfc_inject(scan);
}

static void scan_spool()
{
  NfcScan scan;
  scan.kind = NfcKind::Spool;
  scan.id = 3;
  nfc_inject(scan);
}

static lv_point_t label_target(const char *text)
{
  lv_obj_update_layout(lv_screen_active());
  lv_obj_t *label = find_label_text(lv_screen_active(), text);
  lv_obj_t *hit = label;
  while (hit && !lv_obj_has_flag(hit, LV_OBJ_FLAG_CLICKABLE)) hit = lv_obj_get_parent(hit);
  if (!hit) {
    fprintf(stderr, "no row \"%s\" on the screen\n", text);
    exit(1);
  }
  lv_area_t a;
  lv_obj_get_coords(hit, &a);
  return {(a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2};
}

static lv_point_t button(const char *text)
{
  lv_obj_update_layout(lv_screen_active());
  lv_obj_t *b = find_button(lv_screen_active(), text);
  if (!b) {
    fprintf(stderr, "no button \"%s\" on the screen\n", text ? text : "(icon)");
    exit(1);
  }
  lv_area_t a;
  lv_obj_get_coords(b, &a);
  return {(a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2};
}

static uint32_t nextSeq()
{
  // Above anything the scenario loop used, and in steps: a command counts the made-up state's
  // number up by one, which must not land on the next number handed out here.
  static uint32_t seq = 100000;
  return seq += 100;
}

static Snapshot scenario_named(const char *name)
{
  for (int i = 0; i < scenarioCount; i++)
    if (!strcmp(scenarios[i].name, name)) return scenarios[i].make();
  fprintf(stderr, "no scenario \"%s\"\n", name);
  exit(1);
}

// A file name from a notice's words: "WiFi is down" -> "wifi-is-down".
static std::string slug(const std::string &text)
{
  std::string s;
  for (char c : text) {
    if (isalnum((unsigned char)c)) s += (char)tolower((unsigned char)c);
    else if (!s.empty() && s.back() != '-') s += '-';
  }
  while (!s.empty() && s.back() == '-') s.pop_back();
  return s;
}

static bool shows(const char *text)
{
  lv_obj_update_layout(lv_screen_active());
  return find_label_text(lv_screen_active(), text) != nullptr;
}

static bool expect(bool ok, const char *what)
{
  if (!ok) fprintf(stderr, "check failed: %s\n", what);
  return ok;
}

// Editing a job: every step, both ways through, and what would be sent.
static bool edit_shots(const std::string &dir)
{
  lv_display_t *disp = shotDisplay;
  auto shot = [&](const char *name) {
    lv_refr_now(disp);
    return save(dir, name);
  };
  auto hold = [&](const char *what) {
    lv_point_t at = button(what);
    press(disp, at.x, at.y, 1700);
    release();
  };
  Roster r;
  r.attempted = r.known = true;
  r.seq = 950;
  static const char *const models[] = {"P1S", "A1", "A1", "P1S", "P1S", "X1C", "P1S"};
  for (int i = 0; i < 7; i++) {
    PrinterCard &p = r.printers[r.count++];
    p.id = i + 1;
    snprintf(p.name, sizeof(p.name), "dundeez%02d", i + 1);
    snprintf(p.model, sizeof(p.model), "%s", models[i]);
    p.pill = i == 0 ? PrinterPill::Printing : i == 4 ? PrinterPill::Offline : PrinterPill::Idle;
  }
  ui_set_roster(r);
  make_queue();
  read_mock_queue();
  nav_open(ScreenId::Home);
  spin(50);
  tap(disp, label_target("Queue"));

  // From any P1S to one printer, another slot, a time, and an option.
  tap(disp, label_target("Phone_stand_v3"));
  if (!shot("edit-from-job")) return false;
  press(disp, button("Edit").x, button("Edit").y, 60);
  fingerDown = false;
  spin(100);
  if (!shot("edit-reading")) return false;
  // A touch and the next look at the screen can fall in the same millisecond, as they do in the
  // window and on the panel: that is not a screen left alone. Both an even and an odd one.
  for (int i = 0; i < 2; i++, virtualMs++) {
    ui_touched();
    ui_update(cur);
    if (!expect(jobedit_showing(), "a touch closed the edit screens")) return false;
  }
  spin(600);
  if (!shot("edit-target")) return false;
  tap(disp, button("Next"));
  if (!shot("edit-filament-any")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, label_target("Specific printer"));
  if (!shot("edit-target-specific")) return false;
  tap(disp, button("Next"));
  if (!shot("edit-printer-none")) return false;
  tap(disp, button("Next"));
  tap(disp, label_target("dundeez04"));
  if (!shot("edit-printer")) return false;
  tap(disp, button(LV_SYMBOL_DOWN));
  if (!shot("edit-printer-page-2")) return false;
  tap(disp, button("Next"));
  spin(600);
  if (!shot("edit-filament")) return false;
  tap(disp, label_target("PLA"));
  if (!shot("edit-slot")) return false;
  tap(disp, button(LV_SYMBOL_LEFT)); // the page before
  spin(50);
  if (!shot("edit-slot-back")) return false;
  tap(disp, button(LV_SYMBOL_RIGHT));
  tap(disp, label_target("Force colour match"));
  if (!shot("edit-slot-exact")) return false;
  tap(disp, button("Use B1"));
  if (!shot("edit-filament-exact")) return false;
  tap(disp, button("Next"));
  if (!shot("edit-when")) return false;
  tap(disp, label_target("Schedule"));
  tap(disp, button("Next"));
  if (!shot("edit-schedule")) return false;
  tap(disp, button(LV_SYMBOL_UP));
  if (!shot("edit-schedule-day")) return false;
  tap(disp, button("Next"));
  tap(disp, label_target("Ask for outcome"));
  if (!shot("edit-review")) return false;
  unsigned before = mockCommands;
  tap(disp, button("Save changes"));
  if (!expect(mockCommands == before, "a tap saved a job")) return false;
  hold("Save changes");
  if (!shot("edit-saving")) return false;
  spin(1500);
  if (!shot("edit-saved")) return false;
  const std::string want = "{\"printer_id\":4,\"target_model\":null,\"target_location\":null,\"ams_mapping\":[4,1,2],"
                           "\"filament_overrides\":[{\"slot_id\":1,\"type\":\"PLA\",\"color\":\"#2F5BD6\",\"force_color_match\":true}],"
                           "\"scheduled_time\":\"2026-12-25T19:18:00Z\",\"confirm_outcome\":true}";
  if (!expect(mockCommands == before + 1 && lastEdit == want, lastEdit.c_str())) return false;
  tap(disp, button("Done"));
  spin(50);
  if (!shot("edit-back-at-job")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));

  // A job on one printer: nothing changed, then a mismatched slot, and to the top.
  tap(disp, label_target("Hugo Turns 2"));
  tap(disp, button("Edit"));
  spin(600);
  tap(disp, button("Next"));
  tap(disp, button("Next"));
  if (!shot("edit-one-filament")) return false;
  tap(disp, button("Next"));
  tap(disp, button("Next"));
  if (!shot("edit-nothing-changed")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, label_target("PLA"));
  tap(disp, label_target("A4"));
  if (!shot("edit-slot-other-colour")) return false;
  tap(disp, button("Use A4"));
  if (!shot("edit-mismatch")) return false;
  mockTraysFail = true;
  tap(disp, icon_src(&icon_reread, "read again"));
  if (!shot("edit-reread")) return false;
  spin(600);
  if (!shot("edit-slots-unread")) return false;
  mockTraysFail = false;
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, button(LV_SYMBOL_CLOSE));
  if (!shot("edit-closed")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));

  // Five filaments on two pages; a job whose filaments nobody knows.
  tap(disp, button(LV_SYMBOL_DOWN));
  tap(disp, label_target("Fidget_gears_plate_2"));
  tap(disp, button("Edit"));
  spin(600);
  tap(disp, button("Next"));
  tap(disp, button("Next"));
  spin(600);
  if (!shot("edit-filament-many")) return false;
  tap(disp, button(LV_SYMBOL_DOWN));
  if (!shot("edit-filament-many-2")) return false;
  tap(disp, button("Next"));
  tap(disp, label_target("ASAP"));
  if (!shot("edit-when-asap")) return false;
  tap(disp, button("Next"));
  hold("Save changes");
  spin(2500);
  if (!shot("edit-saved-top")) return false;
  if (!expect(mockQueue[1].id == 106, "ASAP didn't move the job to the top")) return false;
  tap(disp, button("Done"));
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, label_target("Vase_spiral"));
  tap(disp, button("Edit"));
  spin(600);
  tap(disp, button("Next"));
  if (!shot("edit-filament-unknown")) return false;
  // It starts while it is being edited.
  mockQueue.back().printing = true;
  read_mock_queue();
  spin(50);
  if (!shot("edit-job-started")) return false;
  spin(NOTICE_WAIT_MS);
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, button(LV_SYMBOL_LEFT));
  nav_open(ScreenId::Status);
  return true;
}

// The Queue screen, from Home and back: the list, a job of every kind, a move, a start and a
// removal, and what it shows when there is nothing to list.
static bool queue_shots(const std::string &dir)
{
  lv_display_t *disp = shotDisplay;
  auto shot = [&](const char *name) {
    lv_refr_now(disp);
    return save(dir, name);
  };
  auto id_at = [](size_t i) { return i < mockQueue.size() ? mockQueue[i].id : 0; };
  Roster r;
  r.attempted = r.known = true;
  r.seq = 900;
  r.count = r.connected = 2;
  r.printing = 1;
  r.printers[0].id = 1;
  r.printers[0].progress = 42;
  r.printers[0].pill = PrinterPill::Printing;
  r.printers[1].id = 4;
  ui_set_roster(r);
  cur = scenarios[0].make();
  cur.seq = nextSeq();
  spin(NOTICE_WAIT_MS);
  answerAfterMs = 1200;
  make_queue();
  read_mock_queue();
  nav_open(ScreenId::Home);
  spin(50);

  tap(disp, label_target("Queue"));
  if (!shot("queue")) return false;
  tap(disp, button(LV_SYMBOL_DOWN));
  if (!shot("queue-page-2")) return false;
  tap(disp, button(LV_SYMBOL_UP));

  tap(disp, label_target("Articulated_dragon_plate_1"));
  if (!shot("queue-job-printing")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, label_target("Hugo Turns 2"));
  if (!shot("queue-job-next")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, label_target("Phone_stand_v3"));
  if (!shot("queue-job")) return false;

  unsigned before = mockCommands;
  tap(disp, button("Move down"));
  if (!shot("queue-job-moving")) return false;
  spin(2000);
  if (!shot("queue-job-moved")) return false;
  if (!expect(mockCommands == before + 1 && id_at(3) == 103, "Move down didn't swap the two jobs")) return false;
  tap(disp, button("Move up"));
  spin(2000);
  if (!expect(id_at(2) == 103, "Move up didn't move the job back")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));

  tap(disp, label_target("Cable_clip_x12"));
  if (!shot("queue-job-staged")) return false;
  before = mockCommands;
  lv_point_t at = button("Start now");
  tap(disp, at);
  if (!expect(mockCommands == before, "a tap started a staged job")) return false;
  press(disp, at.x, at.y, 800);
  if (!shot("queue-job-start-hold")) return false;
  release();
  press(disp, at.x, at.y, 1700);
  release();
  if (!shot("queue-job-starting")) return false;
  spin(1500);
  if (!shot("queue-job-started")) return false;
  if (!expect(mockCommands == before + 1, "holding Start now didn't send one command")) return false;
  spin(NOTICE_WAIT_MS);

  // The finger stays down through the question and long after: nothing may be removed.
  before = mockCommands;
  at = button("Remove");
  press(disp, at.x, at.y, 9000);
  release();
  if (!shot("queue-remove")) return false;
  if (!expect(mockCommands == before, "one long hold removed a job")) return false;
  tap(disp, button("Cancel"));
  if (!expect(id_at(3) == 104, "Cancel removed the job")) return false;
  at = button("Remove");
  press(disp, at.x, at.y, 1700);
  release();
  at = button("Remove");
  press(disp, at.x, at.y, 800);
  if (!shot("queue-remove-hold")) return false;
  release();
  press(disp, at.x, at.y, 1700);
  release();
  if (!shot("queue-removing")) return false;
  spin(1500);
  if (!shot("queue-removed")) return false;
  if (!expect(mockCommands == before + 1 && id_at(3) == 105, "Remove didn't take the job out")) return false;
  spin(NOTICE_WAIT_MS);

  // A scheduled job, which then leaves the queue by itself.
  tap(disp, label_target("Benchy_x4"));
  if (!shot("queue-job-scheduled")) return false;
  mockQueue.erase(mockQueue.begin() + 3);
  read_mock_queue();
  spin(50);
  if (!shot("queue-job-gone")) return false;
  spin(NOTICE_WAIT_MS);

  // Left alone: the job gives way to the list.
  tap(disp, label_target("Hugo Turns 2"));
  restAfterMs = 300;
  spin(65000);
  restAfterMs = 0;
  if (!shot("queue-dimmed")) return false;
  tap(disp, label_target("Hugo Turns 2")); // wakes the panel and opens the job
  if (!shot("queue-woken")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));

  for (int i = 0; i < 50; i++)
    mockQueue.push_back({200 + i, "A_rather_long_file_name_that_goes_on_past_the_edge_of_its_row_v12", 0, nullptr, "X1 Carbon", 1500, "#2F5BD6", false, i % 2 == 0, nullptr});
  read_mock_queue();
  spin(50);
  if (!shot("queue-long")) return false;
  tap(disp, button(LV_SYMBOL_DOWN));
  if (!shot("queue-long-page-2")) return false;
  tap(disp, {screenW / 3, screenH / 2}); // by place: the name on the row is cut short
  if (!shot("queue-job-long")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));

  mockQueue.clear();
  read_mock_queue();
  spin(50);
  if (!shot("queue-empty")) return false;
  mockQueueCode = 403;
  read_mock_queue();
  spin(50);
  if (!shot("queue-refused")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  if (!shot("home-queue-refused")) return false;
  mockQueueCode = 200;
  read_mock_queue();
  spin(50);
  if (!shot("home-queue-empty")) return false;
  nav_open(ScreenId::Status);
  return edit_shots(dir);
}

static int spool_in(int ams, int tray)
{
  Slot slot;
  slot.ams = (uint8_t)ams;
  slot.tray = (uint8_t)tray;
  const Assignment *a = assignment_of(cur, slot);
  return a ? a->spoolId : 0;
}

// Filament: the slots, then the Assign screen opened for one of them. Its spool taken out,
// another put in, another printer picked there, and what is shown while there are no slots.
static bool filament_shots(const std::string &dir, const Roster &printers)
{
  lv_display_t *disp = shotDisplay;
  auto shot = [&](const char *name) {
    lv_refr_now(disp);
    return save(dir, name);
  };
  auto hold = [&](const char *text, int ms) {
    lv_point_t at = button(text);
    press(disp, at.x, at.y, ms);
  };
  cur = scenarios[0].make();
  cur.seq = nextSeq();
  ui_set_roster(printers);
  spin(50);
  tap(disp, SPOOL);
  if (!shot("filament")) return false;
  tap(disp, button(LV_SYMBOL_DOWN));
  if (!shot("filament-page-2") || !expect(shows("Ext") && !shows("A1"), "the second page of slots")) return false;

  // From the second page, and back to it.
  tap(disp, label_target("Ext"));
  spin(800); // the inventory
  if (!shot("filament-assign-page-2") || !expect(shows("SLOT Ext") && !shows("SLOT A1"), "opens on the slot's page")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  if (!expect(shows("Filament") && shows("Ext"), "Back goes to the same page of slots")) return false;
  tap(disp, button(LV_SYMBOL_UP));

  // A slot with a spool: Remove is a hold, and leaves the slot chosen.
  tap(disp, label_target("A1"));
  spin(800);
  if (!shot("filament-assign-remove")) return false;
  unsigned before = mockCommands;
  answerAfterMs = 1200;
  hold("Remove", 800);
  if (!shot("filament-remove-hold")) return false;
  release();
  if (!expect(mockCommands == before, "a short hold removes nothing")) return false;
  commandsFail = true;
  hold("Remove", 1700);
  release();
  spin(2200);
  commandsFail = false;
  if (!shot("filament-remove-failed") || !expect(spool_in(0, 0) == 12, "a failed remove leaves the spool")) return false;
  hold("Remove", 1700);
  if (!shot("filament-remove-fired")) return false;
  release();
  tap(disp, label_target("Spool")); // nothing else can be done meanwhile
  if (!shot("filament-removing") || !expect(shows("Assign spool"), "a remove under way blocks the cards")) return false;
  spin(900); // answered, and not read back yet
  if (!expect(shows("Spool removed from slot A1") && !find_button(lv_screen_active(), "Remov"), "removed at once")) return false;
  spin(1200);
  if (!shot("filament-removed") || !expect(!spool_in(0, 0) && !shows("Assigned to slot A1"), "removed, not assigned")) return false;
  answerAfterMs = 500;
  scan_spool();
  spin(200);
  if (!shot("filament-assign-spool") || !expect(shows("Assign to slot A1"), "the slot stays for the spool")) return false;
  tap(disp, label_target("Assign to slot A1"));
  spin(1200);
  if (!shot("filament-assign-done") || !expect(shows("Assigned to slot A1") && spool_in(0, 0) == 3, "assigned to A1")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  if (!shot("filament-changed")) return false;

  // An answer that comes after Back, while the next slot is open, is not that slot's.
  answerAfterMs = 1500;
  tap(disp, label_target("A1"));
  hold("Remove", 1700);
  release();
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, label_target("A3"));
  spin(1500);
  if (!shot("filament-assign-late-answer") || !expect(!shows("Spool removed from slot A3") && !shows("Assigned to slot A3"), "a late answer")) return false;
  answerAfterMs = 500;
  spin(NOTICE_WAIT_MS);

  // Another printer: the slot was not that one's. Back is to the first printer all the same.
  scan_spool();
  spin(200);
  if (!expect(shows("Assign to slot A3"), "a slot without a spool")) return false;
  tap(disp, label_target("X1C"));
  tap(disp, label_target("Printer 2"));
  if (!shot("filament-assign-other-printer") || !expect(shows("Pick a slot") && cur.printerId == 2, "another printer clears the slot")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  if (!expect(cur.printerId == 1 && shows("A1"), "Back goes to the first printer's slots")) return false;

  // Not read yet: the other printer's status is still there, or none.
  Snapshot known = cur;
  cur.printerId = 2;
  cur.seq = nextSeq();
  spin(50);
  if (!shot("filament-reading")) return false;
  cur = Snapshot();
  cur.printerId = 1;
  cur.toastSeq = known.toastSeq; // or the last answer would be told again
  ui_redraw_soon();
  spin(50);
  if (!expect(shows("Reading slots..."), "nothing read at all")) return false;
  cur = known;
  cur.assignedKnown = false;
  cur.assignedCount = 0;
  cur.seq = nextSeq();
  spin(50);
  if (!shot("filament-unknown") || !expect(shows("A1") && !shows("No spool assigned"), "unknown is not empty")) return false;
  tap(disp, {200, 80});
  if (!expect(shows("Filament"), "nothing to change before it is known")) return false;
  cur.slotCount = 0;
  cur.assignedKnown = true;
  cur.seq = nextSeq();
  spin(50);
  if (!shot("filament-none")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));

  cur = scenario_named("slots-many");
  cur.seq = nextSeq();
  spin(50);
  tap(disp, SPOOL);
  if (!shot("filament-many")) return false;
  tap(disp, button(LV_SYMBOL_DOWN));
  tap(disp, button(LV_SYMBOL_DOWN));
  if (!shot("filament-many-3")) return false;
  virtualMs += 61000; // left alone
  spin(50);
  return expect(!shows("Filament"), "closes by itself");
}

// An answer that comes while the other screen is open is not that screen's: a spool taken out while a
// maintenance task is open, and a task marked done while the slots are.
static bool crossed_answers()
{
  lv_display_t *disp = shotDisplay;
  auto hold = [&](const char *text) {
    lv_point_t at = button(text);
    press(disp, at.x, at.y, 1700);
    release();
  };
  cur = scenarios[0].make();
  cur.seq = nextSeq();
  spin(NOTICE_WAIT_MS);
  tap(disp, {screenW / 2, 20}); // wakes the panel
  answerAfterMs = 3000;
  tap(disp, SPOOL);
  tap(disp, label_target("A1"));
  hold("Remove");
  tap(disp, button(LV_SYMBOL_LEFT)); // the slots
  tap(disp, button(LV_SYMBOL_LEFT)); // the status screen
  tap(disp, WRENCH);
  tap(disp, label_target("Clean Build Plate"));
  if (!expect(sent.waiting && shows("Hold to mark done"), "a remove under way shows on a maintenance task")) return false;
  while (sent.waiting) spin(50);
  spin(100);
  if (!expect(shows("Hold to mark done") && !shows("Marked done"), "a remove's answer marked a task done")) return false;
  spin(NOTICE_WAIT_MS);
  if (!expect(!spool_in(0, 0), "the spool is still in its slot")) return false;
  hold("Hold to mark done");
  tap(disp, button(LV_SYMBOL_LEFT)); // the tasks
  tap(disp, button(LV_SYMBOL_LEFT)); // the status screen
  tap(disp, SPOOL);
  if (!expect(sent.waiting && shows("Filament"), "the slots don't open while a task is saved")) return false;
  while (sent.waiting) spin(50);
  spin(NOTICE_WAIT_MS);
  answerAfterMs = 500;
  if (!expect(shows("Filament") && !spool_in(0, 0) && cur.tasksDue == 0, "a task's answer changed the slots, or was lost")) return false;
  tap(disp, label_target("A1"));
  if (!expect(shows("Assign spool") && !shows("Assigned to slot A1"), "a task's answer shows on the Assign screen")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, button(LV_SYMBOL_LEFT));
  return true;
}

static int run_shots(const std::string &dir)
{
  virtualClock = true;
  virtualMs = 1000;
  frame.resize(screenW * screenH);
  strip.resize(screenW * (screenH / 10));
  lv_display_t *disp = shotDisplay = lv_display_create(screenW, screenH);
  mkdir((dir + "/targets").c_str(), 0755);
  checks_begin(screenW, screenH);
  lv_display_set_flush_cb(disp, flush_strip);
  lv_display_set_buffers(disp, strip.data(), nullptr, strip.size() * 2, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_indev_t *indev = lv_indev_create(); // the UI asks whether a finger is down
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, [](lv_indev_t *, lv_indev_data_t *d) {
    d->point.x = fingerX;
    d->point.y = fingerY;
    d->state = fingerDown ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
  });

  ui_begin();
  // The model under the name on the wide printing layout. Not an "attempted" list, so the
  // printer list still opens later when the six-printer roster arrives.
  Roster one;
  one.known = true;
  one.seq = 1;
  one.count = one.connected = one.printing = 1;
  one.printers[0].id = 1;
  snprintf(one.printers[0].name, sizeof(one.printers[0].name), "X1C");
  snprintf(one.printers[0].model, sizeof(one.printers[0].model), "Bambu Lab X1 Carbon");
  ui_set_roster(one);
  // Home is the first screen on this UI. Capture it, then leave it so the status tour
  // still photographs the printer page.
  Roster homeRoster;
  homeRoster.attempted = homeRoster.known = true;
  homeRoster.seq = 2;
  homeRoster.count = 8;
  homeRoster.connected = 8;
  homeRoster.printing = 2;
  for (int i = 0; i < homeRoster.count; i++) {
    homeRoster.printers[i].id = i + 1;
    snprintf(homeRoster.printers[i].name, sizeof(homeRoster.printers[i].name), "Printer %d", i + 1);
    homeRoster.printers[i].pill = i < 2 ? PrinterPill::Printing : PrinterPill::Idle;
  }
  ui_set_roster(homeRoster);
  cur = scenarios[0].make();
  cur.seq = 1;
  spin(20); // millis | 1 can sit one tick ahead of the shot clock and dim the panel at once
  ui_update(cur);
  lv_timer_handler();
  lv_refr_now(disp);
  if (!save(dir, "home-queue-unread")) return 1;
  make_queue();
  read_mock_queue();
  tap(disp, {screenW / 2, 20}); // nothing there
  if (!save(dir, "home")) return 1;
  tap(disp, label_target("Printers"));
  if (!save(dir, "home-printers")) return 1;
  tap(disp, button(LV_SYMBOL_LEFT));
  if (!save(dir, "home-again")) return 1;

  // Reset Device: a tap or a short hold does nothing, a whole one asks for the settings. Also with
  // no printers, and when Bambuddy doesn't answer, whatever changes under the finger.
  auto hold_reset = [&](int ms) {
    lv_point_t at = label_target("Reset Device");
    press(disp, at.x, at.y, ms);
  };
  tap(disp, label_target("Reset Device"));
  hold_reset(800);
  if (!save(dir, "home-reset-hold")) return 1;
  release();
  lv_refr_now(disp);
  if (!save(dir, "home-reset-let-go")) return 1;
  if (!expect(settingsAsked == 0 && nav_showing(ScreenId::Home), "a tap or a short hold on Reset Device did something")) return 1;
  hold_reset(1700);
  if (!save(dir, "home-reset-fired")) return 1;
  release();
  if (!expect(settingsAsked == 1, "holding Reset Device didn't ask for the settings")) return 1;
  Roster none = homeRoster;
  none.count = none.connected = none.printing = 0;
  none.seq = 3;
  ui_set_roster(none);
  spin(50);
  hold_reset(1700);
  release();
  if (!expect(settingsAsked == 2, "Reset Device doesn't work without printers")) return 1;
  none.known = false;
  none.seq = 4;
  ui_set_roster(none);
  queueStore.info.state = QueueState::Failed;
  queueStore.info.seq++;
  spin(50);
  lv_refr_now(disp);
  if (!save(dir, "home-unreachable")) return 1;
  hold_reset(500);
  cur.httpCode = -1;
  cur.reachable = false;
  cur.seq++;
  press(disp, fingerX, fingerY, 1200);
  release();
  if (!expect(settingsAsked == 3, "Reset Device doesn't work when Bambuddy stops answering")) return 1;
  cur = scenarios[0].make();
  cur.seq = 5;
  homeRoster.seq = 6;
  ui_set_roster(homeRoster);
  read_mock_queue();
  spin(50);

  // Assign spool: nothing, printer, spool, both, a picked slot, assigned, then page 2.
  Roster assignRoster = homeRoster;
  snprintf(assignRoster.printers[0].name, sizeof(assignRoster.printers[0].name), "X1C");
  snprintf(assignRoster.printers[0].model, sizeof(assignRoster.printers[0].model), "Bambu Lab X1 Carbon");
  assignRoster.seq++;
  ui_set_roster(assignRoster);
  cur.printerId = 1;
  cur.reachable = cur.everReachable = cur.connected = true;
  cur.httpCode = 200;
  cur.assignedKnown = true;
  cur.slotCount = 6;
  const char *slotType[] = {"PLA", "PLA", "", "PETG", "ABS", "TPU"};
  uint32_t slotRgb[] = {0xF5F5F0, 0x202020, 0, 0xC12E1F, 0x2F6FDB, 0x1F8A3B};
  for (int i = 0; i < 6; i++) {
    cur.slots[i] = Slot();
    cur.slots[i].ams = 0;
    cur.slots[i].tray = (uint8_t)i;
    snprintf(cur.slots[i].type, sizeof(cur.slots[i].type), "%s", slotType[i]);
    cur.slots[i].rgb = slotRgb[i];
    cur.slots[i].empty = !slotType[i][0];
  }
  const char *slotName[] = {"White", "Black", "", "Red", "Blue", "Green"};
  cur.assignedCount = 0;
  for (int i = 0; i < 6; i++) {
    if (!slotName[i][0]) continue;
    Assignment &a = cur.assigned[cur.assignedCount++];
    a = Assignment();
    a.ams = 0;
    a.tray = (uint8_t)i;
    a.spoolId = 10 + i;
    snprintf(a.name, sizeof(a.name), "%s", slotName[i]);
  }
  cur.seq++;
  ui_redraw_soon();
  tap(disp, label_target("Assign"));
  spin(800); // the inventory list the spool lookup waits for
  if (!save(dir, "assign-nothing")) return 1;
  // Everything by tapping: the printer, then a spool, narrowed down.
  tap(disp, label_target("Printer"));
  if (!save(dir, "assign-pick-printer")) return 1;
  tap(disp, button(LV_SYMBOL_DOWN));
  if (!save(dir, "assign-pick-printer-2")) return 1;
  tap(disp, button(LV_SYMBOL_UP));
  tap(disp, label_target("X1C"));
  spin(200);
  if (!save(dir, "assign-printer")) return 1;
  tap(disp, label_target("Spool"));
  if (!save(dir, "assign-pick-spool")) return 1;
  tap(disp, label_target("MATERIAL"));
  if (!save(dir, "assign-pick-material")) return 1;
  tap(disp, label_target("PLA"));
  tap(disp, label_target("COLOUR"));
  if (!save(dir, "assign-pick-colour")) return 1;
  tap(disp, label_target("Blue"));
  if (!save(dir, "assign-pick-filtered")) return 1;
  // By number instead. Back forgets what was typed; the X brings the two filters back.
  const lv_point_t keypad = {448, 28};
  tap(disp, keypad);
  if (!save(dir, "assign-number")) return 1;
  tap(disp, label_target("0")); // no number starts with it
  tap(disp, label_target("9"));
  tap(disp, label_target("9"));
  if (!save(dir, "assign-number-none")) return 1;
  tap(disp, button(LV_SYMBOL_LEFT));
  if (!save(dir, "assign-number-back")) return 1;
  tap(disp, keypad);
  tap(disp, label_target("5"));
  if (!save(dir, "assign-number-partial")) return 1;
  tap(disp, label_target("1"));
  if (!save(dir, "assign-number-exact")) return 1;
  tap(disp, label_target("Clear"));
  tap(disp, label_target("1"));
  tap(disp, {108, 240}); // Show
  if (!save(dir, "assign-number-list")) return 1;
  tap(disp, label_target("SPOOL NUMBER"));
  if (!save(dir, "assign-number-edit")) return 1;
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, keypad); // the X is in the same place
  if (!save(dir, "assign-number-cleared")) return 1;
  tap(disp, {200, 80}); // the first row
  if (!save(dir, "assign-both")) return 1;
  tap(disp, label_target("SLOT 1")); // it has a spool, which can be taken out here too
  if (!save(dir, "assign-slot-with-spool")) return 1;
  tap(disp, label_target("SLOT 3"));
  if (!save(dir, "assign-slot")) return 1;
  tap(disp, label_target("Assign to slot 3"));
  spin(1200);
  if (!save(dir, "assign-assigned")) return 1;
  tap(disp, button(LV_SYMBOL_RIGHT));
  if (!save(dir, "assign-page-2")) return 1;
  // A tag read while a list is up fills its card and closes the list.
  tap(disp, label_target("Spool"));
  scan_spool();
  spin(200);
  if (!save(dir, "assign-scanned")) return 1;
  tap(disp, button(LV_SYMBOL_LEFT));
  // The board without a reader, a spool chosen first, and a list that didn't come.
  simNfc = false;
  tap(disp, label_target("Assign"));
  spin(800);
  if (!save(dir, "assign-no-reader")) return 1;
  tap(disp, label_target("Spool"));
  tap(disp, {200, 80});
  if (!save(dir, "assign-spool")) return 1;
  tap(disp, button(LV_SYMBOL_LEFT));
  spoolsFail = true;
  tap(disp, label_target("Assign"));
  spin(800);
  tap(disp, label_target("Spool"));
  spin(800);
  if (!save(dir, "assign-pick-failed")) return 1;
  spoolsFail = false;
  simNfc = true;
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, button(LV_SYMBOL_LEFT));
  nav_open(ScreenId::Status);
  panel_select_printer(1);
  ui_set_roster(one);
  ui_redraw_soon();
  for (int i = 0; i < scenarioCount; i++) {
    cur = scenarios[i].make();
    cur.seq = i + 1;
    ui_update(cur);
    lv_timer_handler(); // as the panel's loop does: a screen that was taken away is freed here
    lv_refr_now(disp);
    if (!save(dir, scenarios[i].name)) return 1;
  }

  // Let the last scenario's notice time out so it isn't in the pictures below.
  spin(NOTICE_WAIT_MS);

  // Maintenance: open it with the wrench, turn the page, go back.
  cur = scenarios[0].make();
  cur.seq = nextSeq();
  ui_update(cur);
  tap(disp, WRENCH);
  if (!save(dir, "maintenance")) return 1;
  const lv_point_t up = button(LV_SYMBOL_UP), down = button(LV_SYMBOL_DOWN);
  tap(disp, up); // no way round from the first page to the last
  if (!expect(shows("1/2"), "the up arrow left the first page")) return 1;
  tap(disp, down);
  if (!save(dir, "maintenance-page-2")) return 1;
  tap(disp, down);
  if (!expect(shows("2/2"), "the down arrow left the last page")) return 1;
  tap(disp, button(LV_SYMBOL_LEFT));
  if (!save(dir, "maintenance-closed")) return 1;

  // One task: a tap and a short hold do nothing, a whole one marks it done (Bambuddy has it, has
  // answered, and the list is read again), and the screen stays with that task.
  auto same = [&](const char *name, const char *printer) { return shows(name) && shows(printer); };
  answerAfterMs = 1200;
  tap(disp, WRENCH);
  tap(disp, label_target("Clean Build Plate"));
  if (!save(dir, "task-overdue")) return 1;
  if (!expect(same("Clean Build Plate", "X1C") && shows("Overdue by 3 print hours") && shows("53 print hours ago") && shows("50 print hours"), "the task's own screen is wrong")) return 1;
  const lv_point_t done = button("Hold to mark done");
  const unsigned sentBefore = mockCommands;
  tap(disp, done);
  press(disp, done.x, done.y, 800);
  if (!save(dir, "task-hold")) return 1;
  release();
  lv_refr_now(disp);
  if (!save(dir, "task-hold-let-go")) return 1;
  if (!expect(mockCommands == sentBefore, "a tap or a short hold marked a task done")) return 1;
  press(disp, done.x, done.y, 1700);
  if (!save(dir, "task-saving")) return 1;
  if (!expect(shows("Saving..."), "a held button doesn't say it is saving")) return 1;
  release();
  spin(800);
  lv_refr_now(disp);
  if (!save(dir, "task-marked-done")) return 1;
  if (!expect(shows("Marked done"), "the answer isn't shown")) return 1;
  spin(1000);
  lv_refr_now(disp);
  if (!save(dir, "task-refreshed")) return 1;
  if (!expect(mockCommands == sentBefore + 1 && same("Clean Build Plate", "X1C") && shows("Just now") && shows("Due in 50 print hours") && shows("Hold to mark done"),
              "the task marked done isn't still on its screen, with its new values")) return 1;
  tap(disp, button(LV_SYMBOL_LEFT));
  if (!save(dir, "maintenance-resorted")) return 1;
  if (!expect(shows("1/2") && label_target("Clean Build Plate").y > label_target("Clean Carbon Rods").y, "Back didn't lead to the sorted list")) return 1;

  // From the second page, and back to it.
  tap(disp, down);
  const std::string name = cur.tasks[4].name;
  tap(disp, label_target(name.c_str()));
  if (!expect(same(name.c_str(), "X1C") && shows("Hold to mark done"), "a row on the second page opened another task")) return 1;
  tap(disp, button(LV_SYMBOL_LEFT));
  if (!save(dir, "maintenance-back-page-2")) return 1;
  if (!expect(shows("2/2") && shows(name.c_str()), "Back didn't return to the same page")) return 1;

  // An open task stays through a new order and a failed read, and closes when it is gone.
  tap(disp, label_target(name.c_str()));
  std::swap(cur.tasks[0], cur.tasks[4]);
  cur.seq = nextSeq();
  spin(50);
  if (!expect(same(name.c_str(), "X1C"), "a new order swapped the open task")) return 1;
  const Snapshot known = cur;
  cur.tasksKnown = false;
  cur.taskCount = 0;
  cur.seq = nextSeq();
  spin(50);
  lv_refr_now(disp);
  if (!save(dir, "task-list-unread")) return 1;
  const unsigned sentUnread = mockCommands;
  press(disp, done.x, done.y, 1700);
  release();
  if (!expect(same(name.c_str(), "X1C") && mockCommands == sentUnread, "a failed read closed the task, or left its button on")) return 1;
  cur = known;
  cur.tasks[0] = cur.tasks[1];
  cur.taskCount = 1;
  cur.seq = nextSeq();
  spin(50);
  if (!expect(!shows(name.c_str()) && shows("1/1") && shows(cur.tasks[0].name), "a task that is gone didn't lead back to the list")) return 1;

  // A failure is said in the band, and the button comes back.
  tap(disp, label_target(cur.tasks[0].name));
  press(disp, done.x, done.y, 1700);
  release();
  sent.waiting = false;
  cur.answeredRequest = cur.settledRequest = sent.request;
  toast("Access denied (Manage Maintenance)", true);
  cur.seq = nextSeq();
  spin(100);
  lv_refr_now(disp);
  if (!save(dir, "task-failed")) return 1;
  if (!expect(shows("Hold to mark done"), "a failure didn't give the button back")) return 1;
  spin(NOTICE_WAIT_MS);

  // Bambuddy missed one answer: the task can be read, not marked.
  cur.httpCode = -11;
  cur.seq = nextSeq();
  spin(50);
  lv_refr_now(disp);
  if (!save(dir, "task-read-only")) return 1;
  const unsigned sentReadOnly = mockCommands;
  press(disp, done.x, done.y, 1700);
  release();
  if (!expect(mockCommands == sentReadOnly, "a task was marked done without Bambuddy")) return 1;

  // Left alone, it gives way to the status screen.
  cur = scenarios[0].make();
  cur.seq = nextSeq();
  spin(50);
  virtualMs += 61000;
  spin(100);
  if (!expect(!nav_showing(ScreenId::Maintenance) && !shows("Hold to mark done"), "an idle task screen stayed")) return 1;
  tap(disp, {screenW / 2, 20}); // wakes the panel

  // Every other kind of task.
  static const struct {
    const char *list, *task, *file;
  } kinds[] = {{"tasks-full", "Check Belt Tension", "task-due-soon"},
               {"idle", "Clean Build Plate", "task-fine"},
               {"tasks-full", "Clean Build Plate", "task-prints"},
               {"tasks-full", "Clean Nozzle/Hotend", "task-grams"},
               {"tasks-full", "Lubricate the linear rails and check the belts", "task-long-name"},
               {"task-states", "Dry the filament path", "task-long-due"},
               {"task-states", "Never done", "task-never-done"},
               {"task-states", "No interval", "task-no-interval"},
               {"task-states", "Unknown unit", "task-unknown-unit"}};
  for (const auto &k : kinds) {
    cur = scenario_named(k.list);
    cur.seq = nextSeq();
    ui_update(cur);
    tap(disp, WRENCH);
    int row = 0; // by its place, not its name: a label cut short with dots no longer says it
    while (row < cur.taskCount && strcmp(cur.tasks[row].name, k.task) != 0) row++;
    if (!expect(row < cur.taskCount, "no such task in the made-up list")) return 1;
    for (int page = 0; page < row / 4; page++) tap(disp, down);
    tap(disp, {200, 78 + row % 4 * 53});
    if (!save(dir, k.file)) return 1;
    char due[48];
    format_due(due, sizeof(due), cur.tasks[row]);
    if (!expect(shows(due) && shows("Last done"), "the wrong task opened")) return 1;
    tap(disp, button(LV_SYMBOL_LEFT));
    tap(disp, button(LV_SYMBOL_LEFT));
  }

  // On the last page: a shorter list leaves no empty page.
  cur = scenarios[0].make();
  cur.seq = nextSeq();
  ui_update(cur);
  tap(disp, WRENCH);
  tap(disp, down);
  cur.taskCount = 3;
  cur.seq = nextSeq();
  spin(50);
  if (!expect(shows("1/1") && shows(cur.tasks[0].name), "a shorter list left an empty page")) return 1;
  tap(disp, button(LV_SYMBOL_LEFT));

  // The other lists: every page of each.
  for (const char *name : {"tasks-none", "tasks-unknown", "tasks-one", "tasks-full", "idle"}) {
    cur = scenario_named(name);
    cur.seq = nextSeq();
    ui_update(cur);
    tap(disp, WRENCH);
    for (int page = 1, pages = (cur.taskCount + 3) / 4; page <= (pages ? pages : 1); page++) {
      char file[48];
      snprintf(file, sizeof(file), "maintenance-%s-%d", strcmp(name, "idle") == 0 ? "nothing-due" : name, page);
      if (!save(dir, file)) return 1;
      if (page < pages) tap(disp, button(LV_SYMBOL_DOWN));
    }
    tap(disp, button(LV_SYMBOL_LEFT));
  }

  if (!filament_shots(dir, assignRoster) || !crossed_answers()) return 1;
  ui_set_roster(one);

  // Pressed buttons: a tap, and a hold part of the way, all the way, and answered.
  cur = scenarios[0].make();
  cur.seq = nextSeq();
  ui_update(cur);
  lv_refr_now(disp);
  lv_point_t at = button("Pause");
  press(disp, at.x, at.y, 300);
  if (!save(dir, "pressed-tap")) return 1;
  release(); // the tap is sent now; Bambuddy has it for a moment
  lv_refr_now(disp);
  if (!save(dir, "pressed-tap-under-way")) return 1;
  spin(2000 + NOTICE_WAIT_MS);
  cur = scenarios[0].make(); // the tap paused the made-up print; start over
  cur.seq = nextSeq();
  spin(50);
  at = button("Stop");
  press(disp, at.x, at.y, 800);
  if (!save(dir, "pressed-hold")) return 1;
  release();
  lv_refr_now(disp);
  if (!save(dir, "pressed-hold-let-go")) return 1;
  press(disp, at.x, at.y, 1700);
  if (!save(dir, "pressed-hold-fired")) return 1;
  release();
  spin(1000);
  lv_refr_now(disp);
  if (!save(dir, "pressed-hold-answered")) return 1;
  spin(NOTICE_WAIT_MS);
  answerAfterMs = 500;

  // Several errors: a tap on the box shows the next.
  cur = scenario_named("error-many");
  cur.seq = nextSeq();
  spin(50);
  lv_obj_update_layout(lv_screen_active());
  tap(disp, {screenW / 2, screenH * 100 / 240});
  if (!save(dir, "error-many-second")) return 1;

  // "Skip" on the outcome question: the plate-clear screen comes up for that print.
  cur = scenario_named("verdict");
  cur.seq = nextSeq();
  spin(50);
  tap(disp, button("Skip"));
  spin(50);
  lv_refr_now(disp);
  if (!save(dir, "verdict-skipped")) return 1;

  // A dimmed panel: a minute untouched while nothing wants anyone, and the touch that wakes it.
  cur = scenarios[0].make();
  cur.seq = nextSeq();
  spin(50);
  restAfterMs = 300;
  spin(600);
  lv_refr_now(disp);
  if (!save(dir, "dimmed")) return 1;
  at = button("Pause");
  tap(disp, at); // only brightens: nothing is sent
  if (!save(dir, "dimmed-woken")) return 1;
  restAfterMs = 0;

  // Every notice the panel can show: each command with each kind of answer, each wording once.
  struct Notice {
    std::string text;
    bool bad;
  };
  std::vector<Notice> notices = {{"Busy, try again", true}}; // command.cpp's own, when the queue is full
  for (Command c : {Command::Pause, Command::Resume, Command::Stop, Command::ClearPlate, Command::ClearErrors,
                    Command::ResumeQueue, Command::StartNext, Command::VerdictGood, Command::VerdictReject,
                    Command::PerformTask, Command::QueueStart, Command::QueueRemove, Command::QueueMove, Command::QueueEdit})
    for (int code : {200, 0, 401, 403, 404, 409, 400, 503, ERR_NO_WIFI, -1, 418}) {
      char text[sizeof(cur.toast)];
      bool ok = command_result({c, 1, 0}, code, text, sizeof(text));
      bool seen = false;
      for (const Notice &n : notices) seen = seen || n.text == text;
      if (!seen) notices.push_back({text, !ok});
    }
  cur = scenario_named("paused");
  for (size_t i = 0; i < notices.size(); i++) {
    snprintf(cur.toast, sizeof(cur.toast), "%s", notices[i].text.c_str());
    cur.toastBad = notices[i].bad;
    cur.toastSeq = 5000 + i;
    cur.seq = nextSeq();
    ui_update(cur);
    lv_refr_now(disp);
    if (!save(dir, ("notice-" + slug(notices[i].text)).c_str())) return 1;
  }
  spin(NOTICE_WAIT_MS);

  // The start-up and setup screens, in the order a new panel shows them, with the panel's own
  // words (messages.h) and made-up values where it fills some in.
  char wifiQr[96], webQr[96], calNone[120], calGiveUp[120];
  snprintf(wifiQr, sizeof(wifiQr), MSG_WIFI_QR, "DDDeck-Setup", "k3mw-9xbq-7hfe");
  snprintf(webQr, sizeof(webQr), MSG_WEB_QR, "192.168.178.123", "abcd-efgh");
  snprintf(calNone, sizeof(calNone), MSG_CAL_NO_TOUCH, MSG_CAL_KEEP_STANDARD);
  snprintf(calGiveUp, sizeof(calGiveUp), MSG_CAL_GIVING_UP, MSG_CAL_KEEP_SAVED);
  CodeScreen wifi, web;
  wifi.title = MSG_WIFI_SETUP_TITLE;
  wifi.qr = wifiQr;
  wifi.label1 = MSG_WIFI_LABEL_NAME;
  wifi.value1 = "DDDeck-Setup";
  wifi.label2 = MSG_WIFI_LABEL_PASSWORD;
  wifi.value2 = "k3mw-9xbq-7hfe";
  wifi.note = MSG_WIFI_NOTE;
  web.title = MSG_WEB_FIRST_TITLE;
  web.qr = webQr;
  web.label1 = MSG_WEB_LABEL_ADDRESS;
  web.value1 = "192.168.178.123";
  web.label2 = MSG_WEB_LABEL_CODE;
  web.value2 = "abcd-efgh";

  ui_message(MSG_STARTING_TITLE, MSG_STARTING_BODY);
  if (!save(dir, "msg-01-starting")) return 1;
  ui_message(MSG_SETUP_TITLE, MSG_SETUP_HOLD_BODY);
  if (!save(dir, "msg-02-setup-hold")) return 1;
  ui_code(wifi);
  if (!save(dir, "msg-03-wifi-setup")) return 1;
  ui_message(MSG_CONNECTING_TITLE, MSG_CONNECTING_WIFI, true);
  if (!save(dir, "msg-04-joining-wifi")) return 1;
  ui_code(web); // a new panel: nothing to cancel back to
  if (!save(dir, "msg-05-web-first")) return 1;
  web.title = MSG_WEB_LATER_TITLE;
  ui_code(web);
  ui_message_buttons(MSG_WEB_CANCEL, MSG_WEB_CALIBRATE);
  if (!save(dir, "msg-06-web-later")) return 1;
  ui_message_buttons(MSG_WEB_CANCEL); // a panel with capacitive touch has nothing to calibrate
  if (!save(dir, "msg-06-web-later-capacitive")) return 1;
  ui_message(MSG_CONNECTING_TITLE, MSG_CONNECTING_BAMBUDDY, true);
  if (!save(dir, "msg-07-asking-bambuddy")) return 1;
  const struct {
    const char *file, *title, *body;
  } messages[] = {
      {"msg-08-no-wifi-saved", MSG_SETUP_TITLE, MSG_SETUP_NO_WIFI_SAVED},
      {"msg-09-not-on-wifi", MSG_SETUP_TITLE, MSG_SETUP_NOT_ON_WIFI},
      {"msg-10-wifi-forgotten", MSG_SETUP_TITLE, MSG_SETUP_WIFI_FORGOTTEN},
      {"msg-11-updating", MSG_UPDATING_TITLE, MSG_UPDATING_BODY},
      {"msg-12-cal-saved", MSG_CAL_TITLE, MSG_CAL_SAVED},
      {"msg-13-cal-retry", MSG_CAL_TITLE, MSG_CAL_RETRY},
      {"msg-14-cal-no-touch", MSG_CAL_TITLE, calNone},
      {"msg-15-cal-giving-up", MSG_CAL_TITLE, calGiveUp},
  };
  for (const auto &m : messages) {
    ui_message(m.title, m.body);
    if (!save(dir, m.file)) return 1;
  }

  // Bambuddy saying no, and Bambuddy silent for too long, with every reason the panel gives.
  for (int code : {401, 403, 404, ERR_HTTPS, ERR_BAD_URL, ERR_NO_WIFI, ERR_BAD_JSON, -11, -1, -5, 502, 302}) {
    char file[32];
    snprintf(file, sizeof(file), code < 0 ? "offline-err%d" : "offline-http-%d", code < 0 ? -code : code);
    cur = Snapshot();
    cur.printerId = 12;
    cur.httpCode = code;
    cur.seq = nextSeq();
    ui_update(cur);
    lv_timer_handler();
    lv_refr_now(disp);
    if (!save(dir, file)) return 1;
  }

  // Touch calibration: the four crosses, placed as calibrate_esp32.cpp places them.
  const int inset = screenH / 12;
  const int cross[4][2] = {{inset, inset}, {screenW - 1 - inset, inset}, {screenW - 1 - inset, screenH - 1 - inset},
                           {inset, screenH - 1 - inset}};
  for (int i = 0; i < 4; i++) {
    ui_calibrate(i + 1, 4, cross[i][0], cross[i][1]);
    char file[24];
    snprintf(file, sizeof(file), i == 1 ? "calibrate" : "calibrate-%d", i + 1); // "calibrate" is in the README
    if (!save(dir, file)) return 1;
  }

  // A finger held through the acknowledgement must still send just one command.
  cur = scenarios[0].make();
  cur.seq = nextSeq();
  ui_update(cur);
  tap(disp, WRENCH);
  tap(disp, label_target(cur.tasks[0].name));
  at = button("Hold to mark done");
  unsigned before = mockCommands;
  press(disp, at.x, at.y, 6000);
  release();
  if (mockCommands != before + 1) { fprintf(stderr, "Expected one command from a sustained hold\n"); return 1; }
  at = button("Hold to mark done");
  press(disp, at.x, at.y, 500);
  cur.httpCode = -11;
  cur.seq++;
  spin(2000);
  release();
  if (mockCommands != before + 1) { fprintf(stderr, "Command sent after status became stale\n"); return 1; }

  // The printer list, with the six stand-in printers. A one-printer roster never reaches this
  // screen, so the status shots above are unchanged.
  cur = scenarios[0].make();
  cur.seq = nextSeq();
  ui_update(cur);
  Roster printers;
  printers.attempted = printers.known = true;
  printers.seq = 1;
  auto card = [&](int id, const char *name, const char *model, float progress, int minutes, PrinterPill pill) {
    PrinterCard &c = printers.printers[printers.count++];
    c.id = id;
    snprintf(c.name, sizeof(c.name), "%s", name);
    snprintf(c.model, sizeof(c.model), "%s", model);
    c.progress = progress;
    c.remainingMin = minutes;
    c.pill = pill;
    if (pill != PrinterPill::Offline) printers.connected++;
    if (pill == PrinterPill::Printing) printers.printing++;
    if (pill == PrinterPill::Error) printers.errors++;
  };
  card(1, "X1C", "Bambu Lab X1 Carbon", 42, 83, PrinterPill::Printing);
  card(2, "P1S", "Bambu Lab P1S", 87, 12, PrinterPill::Printing);
  card(3, "A1 Mini", "Bambu Lab A1 mini", 0, 0, PrinterPill::Idle);
  card(4, "Ender 3", "Creality Ender-3 V2", 64, 0, PrinterPill::Paused);
  card(5, "P1P", "Bambu Lab P1P", 0, 0, PrinterPill::Error);
  card(6, "A1", "Bambu Lab A1", 0, 0, PrinterPill::Idle);
  ui_set_roster(printers);
  nav_open(ScreenId::Printers);
  ui_update(cur);
  lv_timer_handler();
  lv_refr_now(disp);
  if (!save(dir, "printers")) return 1;
  tap(disp, button(LV_SYMBOL_DOWN));
  if (!save(dir, "printers-page-2")) return 1;
  tap(disp, button(LV_SYMBOL_UP));
  tap(disp, label_target("X1C"));
  if (cur.printerId != 1) {
    fprintf(stderr, "tapping X1C managed printer %d\n", cur.printerId);
    return 1;
  }
  if (!save(dir, "printers-opened")) return 1;

  if (!queue_shots(dir)) return 1;

  if (!checks_write(dir + "/checks.txt")) return 1;
  printf("%d problems found by the checks, see %s/checks.txt\n", checks_problems(), dir.c_str());
  return 0;
}

// ---------------------------------------------------------------- the demo

// A tour of the panel, as a film: the screen, a finger where it touches, the LED on the back
// and a line saying what is going on. Written as raw RGB frames.
static const int DEMO_FPS = 20;
static const int DEMO_MARGIN = 12; // around the screen, so its edge shows
static const int DEMO_CAPTION_H = 52; // three lines of the caption

static lv_display_t *captionDisplay;
static std::vector<uint16_t> captionFrame;
static lv_obj_t *captionLabel, *ledDot;
static FILE *demoOut;
static int demoFrames = 0;
static uint32_t demoNextFrame = 0, fingerUpAt = 0;
static bool fingerWasDown = false;
static std::vector<uint8_t> canvas;
static int canvasW, canvasH;

static void put(int x, int y, uint16_t p)
{
  uint8_t r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
  uint8_t *o = &canvas[(y * canvasW + x) * 3];
  o[0] = (uint8_t)(r << 3 | r >> 2);
  o[1] = (uint8_t)(g << 2 | g >> 4);
  o[2] = (uint8_t)(b << 3 | b >> 2);
}

// The finger: a light disc with a ring, for as long as it is down and a moment after, so a
// tap shows in more than two frames.
static void draw_finger(int alpha)
{
  const int cx = DEMO_MARGIN + fingerX, cy = DEMO_MARGIN + fingerY, R = 11;
  for (int y = cy - R; y <= cy + R; y++)
    for (int x = cx - R; x <= cx + R; x++) {
      if (x < 0 || y < 0 || x >= canvasW || y >= canvasH) continue;
      int d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
      if (d2 > R * R) continue;
      int a = d2 >= (R - 2) * (R - 2) ? alpha : alpha * 2 / 5; // the ring, then the disc
      uint8_t *o = &canvas[(y * canvasW + x) * 3];
      for (int c = 0; c < 3; c++) o[c] = (uint8_t)(o[c] + (255 - o[c]) * a / 255);
    }
}

static void demo_write_frame()
{
  lv_obj_set_style_bg_color(ledDot, lv_color_make(ledR ? 255 : 40, ledG ? 220 : 44, ledB ? 255 : 50), 0);
  lv_refr_now(shotDisplay);
  lv_refr_now(captionDisplay);
  for (int y = 0; y < screenH; y++)
    for (int x = 0; x < screenW; x++) put(DEMO_MARGIN + x, DEMO_MARGIN + y, frame[y * screenW + x]);
  for (int y = 0; y < DEMO_CAPTION_H; y++)
    for (int x = 0; x < canvasW; x++) put(x, DEMO_MARGIN + screenH + y, captionFrame[y * canvasW + x]);
  if (fingerDown) draw_finger(210);
  else if (virtualMs - fingerUpAt < 250 && demoFrames > 0) draw_finger(210 - (int)(virtualMs - fingerUpAt) * 210 / 250);
  fwrite(canvas.data(), 1, canvas.size(), demoOut);
  demoFrames++;
}

static void demo_frames_until_now()
{
  if (!demoOut) return;
  if (fingerWasDown && !fingerDown) fingerUpAt = virtualMs;
  fingerWasDown = fingerDown;
  while (virtualMs >= demoNextFrame) {
    demo_write_frame();
    demoNextFrame += 1000 / DEMO_FPS;
  }
}

// The middle of the `nth` button on show that says `text`, counting from 0 in the order they
// were made: the rows of a list from the top.
static void caption(const char *text) { lv_label_set_text(captionLabel, text); }

// Another made-up state, keeping what counts on from one state to the next.
static void become(Snapshot s)
{
  s.seq = cur.seq + 1;
  s.toastSeq = cur.toastSeq;
  snprintf(s.toast, sizeof(s.toast), "%s", cur.toast);
  s.toastBad = cur.toastBad;
  cur = s;
}

static void demo_tap(lv_point_t at)
{
  press(shotDisplay, at.x, at.y, 250);
  fingerDown = false;
  spin(500);
}

static void demo_hold(lv_point_t at)
{
  press(shotDisplay, at.x, at.y, 1750);
  fingerDown = false;
  spin(500);
}

// The print moving on: progress, layer and time left, read again twice a second.
static void demo_print(int ms, float from, float to, int totalMin)
{
  for (int t = 0; t <= ms; t += 500) {
    cur.progress = from + (to - from) * t / ms;
    cur.layer = (int)(cur.totalLayers * cur.progress / 100);
    cur.remainingMin = (int)(totalMin * (100 - cur.progress) / 100);
    cur.seq++;
    spin(500);
  }
}

static int run_demo(const std::string &dir)
{
  virtualClock = true;
  virtualMs = 1000; // not 0: a time of 0 means "never" in places
  canvasW = screenW + 2 * DEMO_MARGIN;
  canvasH = DEMO_MARGIN + screenH + DEMO_CAPTION_H;
  canvas.assign(canvasW * canvasH * 3, 0);
  const lv_color_t surround = lv_color_hex(0x23272e);
  for (int y = 0; y < canvasH; y++)
    for (int x = 0; x < canvasW; x++) put(x, y, lv_color_to_u16(surround));

  frame.resize(screenW * screenH);
  strip.resize(screenW * (screenH / 10));
  lv_display_t *disp = shotDisplay = lv_display_create(screenW, screenH);
  lv_display_set_flush_cb(disp, flush_strip);
  lv_display_set_buffers(disp, strip.data(), nullptr, strip.size() * 2, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, [](lv_indev_t *, lv_indev_data_t *d) {
    d->point.x = fingerX;
    d->point.y = fingerY;
    d->state = fingerDown ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
  });

  // The line under the screen is a display of its own, so the panel's code never sees it.
  static std::vector<uint16_t> captionBuf;
  captionFrame.resize(canvasW * DEMO_CAPTION_H);
  captionBuf.resize(canvasW * DEMO_CAPTION_H);
  captionDisplay = lv_display_create(canvasW, DEMO_CAPTION_H);
  lv_display_set_flush_cb(captionDisplay, [](lv_display_t *d, const lv_area_t *a, uint8_t *px) {
    int w = lv_area_get_width(a);
    for (int y = a->y1; y <= a->y2; y++)
      memcpy(&captionFrame[y * canvasW + a->x1], px + (y - a->y1) * w * 2, w * 2);
    lv_display_flush_ready(d);
  });
  lv_display_set_buffers(captionDisplay, captionBuf.data(), nullptr, captionBuf.size() * 2,
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_default(disp);
  lv_obj_t *strip2 = lv_display_get_screen_active(captionDisplay);
  lv_obj_set_style_bg_color(strip2, surround, 0);
  lv_obj_set_style_bg_opa(strip2, LV_OPA_COVER, 0);
  lv_obj_remove_flag(strip2, LV_OBJ_FLAG_SCROLLABLE);
  captionLabel = lv_label_create(strip2);
  lv_obj_set_style_text_font(captionLabel, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(captionLabel, lv_color_hex(0xe8eaed), 0);
  lv_obj_set_style_text_line_space(captionLabel, 2, 0);
  lv_label_set_long_mode(captionLabel, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(captionLabel, canvasW - 2 * DEMO_MARGIN - 50);
  lv_obj_align(captionLabel, LV_ALIGN_LEFT_MID, DEMO_MARGIN, 0);
  lv_label_set_text(captionLabel, "");
  ledDot = lv_obj_create(strip2);
  lv_obj_remove_style_all(ledDot);
  lv_obj_set_size(ledDot, 12, 12);
  lv_obj_set_style_radius(ledDot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(ledDot, LV_OPA_COVER, 0);
  lv_obj_align(ledDot, LV_ALIGN_RIGHT_MID, -DEMO_MARGIN, 7);
  lv_obj_t *ledLabel = lv_label_create(strip2);
  lv_obj_set_style_text_font(ledLabel, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(ledLabel, lv_color_hex(0x8b929c), 0);
  lv_label_set_text(ledLabel, "LED");
  lv_obj_align(ledLabel, LV_ALIGN_RIGHT_MID, -DEMO_MARGIN + 6, -9);

  std::string path = dir + "/frames.rgb";
  demoOut = fopen(path.c_str(), "wb");
  if (!demoOut) {
    fprintf(stderr, "can't write %s\n", path.c_str());
    return 1;
  }
  demoNextFrame = virtualMs;
  answerAfterMs = 700;
  const char *first = "Articulated_dragon_plate_1", *second = "Fidget_gears_plate_2";

  ui_begin();

  // A job waits for its start.
  cur = scenario_named("ready");
  cur.seq = 1;
  cur.queued = 2;
  cur.moreCount = 1;
  snprintf(cur.more[0].name, sizeof(cur.more[0].name), "%s", second);
  cur.more[0].seconds = 2 * 3600 + 5 * 60;
  caption("One panel per printer. A job waits in Bambuddy's queue.");
  spin(2400);
  caption("Hold Start. A stray touch can't start or stop a print.");
  spin(900);
  demo_hold(button("Start"));
  spin(1200);

  // The printer takes it up; then the print, in fast motion.
  Snapshot s = scenario_named("preparing");
  snprintf(s.job, sizeof(s.job), "%s", first);
  s.remainingMin = 192;
  s.queued = 1;
  s.nextId = 43;
  s.nextAssigned = true;
  snprintf(s.nextName, sizeof(s.nextName), "%s", second);
  s.nextSeconds = 2 * 3600 + 5 * 60;
  become(s);
  caption("The screen follows the printer: what it is doing...");
  spin(2200);
  s = scenario_named("printing");
  snprintf(s.job, sizeof(s.job), "%s", first);
  s.queued = 1;
  s.moreCount = 0;
  s.nextId = 43;
  snprintf(s.nextName, sizeof(s.nextName), "%s", second);
  s.nextSeconds = 2 * 3600 + 5 * 60;
  s.progress = 1;
  become(s);
  caption("...progress, time left, layer, temperatures, what is next.");
  demo_print(3500, 1, 38, 192);

  caption("Pause and resume are one tap.");
  spin(800);
  demo_tap(button("Pause"));
  spin(1800);
  demo_tap(button("Resume"));
  spin(1200);
  caption("(some hours later)");
  demo_print(2500, 38, 100, 192);

  // Finished: the outcome question, then the plate.
  s = scenario_named("verdict");
  snprintf(s.job, sizeof(s.job), "%s", first);
  s.queued = 1;
  s.moreCount = 0;
  s.nextId = 43;
  snprintf(s.nextName, sizeof(s.nextName), "%s", second);
  s.nextSeconds = 2 * 3600 + 5 * 60;
  become(s);
  caption("Done. Bambuddy's \"Ask for outcome\", answered at the printer.");
  spin(2500);
  demo_tap(icon_button(2, "thumbs up"));
  spin(1200);
  caption("Hold Clear plate after removing the print. Bambuddy can then schedule another job.");
  spin(1800);
  demo_hold(button("Clear plate"));
  spin(1000);
  cur.totalLayers = 203;
  cur.nozzle = 220;
  cur.bed = 60;
  cur.chamber = 36;
  demo_print(1500, 1, 6, 125);

  // Filament. (The made-up spools already in slots get numbers the made-up inventory doesn't
  // use, or assigning its spool 3 would count as moving it out of the slot it was "in".)
  for (int i = 0; i < cur.assignedCount; i++) cur.assigned[i].spoolId += 9000;
  cur.seq++;
  caption("The spool: each slot, and Bambuddy's inventory spool in it.");
  spin(600);
  demo_tap(SPOOL);
  spin(2200);
  caption("Tap a slot, then scan the spool's tag or pick it from a list.");
  demo_tap(label_target("A3"));
  spin(1500);
  scan_spool(); // the red one, for the slot with red in it
  spin(1500);
  demo_tap(label_target("Assign to slot A3"));
  spin(2000);
  demo_tap(button(LV_SYMBOL_LEFT));
  spin(1500);
  demo_tap(button(LV_SYMBOL_LEFT));

  // Maintenance.
  caption("The wrench is amber when maintenance is due.");
  spin(800);
  demo_tap(WRENCH);
  spin(2200);
  caption("Tap a task to see it, and hold to mark it done in Bambuddy.");
  demo_tap(label_target(cur.tasks[0].name));
  spin(1500);
  demo_hold(button("Hold to mark done"));
  spin(1800);
  demo_tap(button(LV_SYMBOL_LEFT));
  spin(800);
  demo_tap(button(LV_SYMBOL_LEFT));

  // Something is wrong.
  cur.progress = 31; // some time on
  cur.layer = 63;
  cur.remainingMin = 86;
  snprintf(cur.state, sizeof(cur.state), "PAUSE");
  cur.errorCount = 1;
  snprintf(cur.errors[0], sizeof(cur.errors[0]), "AMS1 slot 2 filament has run out. Please insert a new filament.");
  cur.seq++;
  caption("A problem: the error in words. The LED on the back blinks.");
  spin(3800);
  caption("After replacing the filament, tap Resume.");
  cur.errorCount = 0;
  cur.seq++;
  spin(1500);
  demo_tap(button("Resume"));
  spin(1200);

  // Bambuddy doesn't answer.
  Snapshot before = cur;
  cur.reachable = false;
  cur.httpCode = -11;
  cur.lostSec = 12;
  cur.seq++;
  caption("Bambuddy is unreachable. Printer controls are disabled.");
  for (int i = 0; i < 3; i++) {
    spin(1000);
    cur.lostSec += 4;
    cur.seq++;
  }
  before.seq = cur.seq + 1;
  before.toastSeq = cur.toastSeq;
  cur = before;
  caption("Talks only to your Bambuddy. No cloud, no link to the printer.");
  demo_print(3000, 31, 34, 125);

  fclose(demoOut);
  demoOut = nullptr;
  printf("%d frames %dx%d at %d fps in %s\n", demoFrames, canvasW, canvasH, DEMO_FPS, path.c_str());
  return 0;
}

// ---------------------------------------------------------------- the settings web page

struct StdPage : PageText {
  std::string s;
  using PageText::operator+=;
  PageText &operator+=(const char *text) override
  {
    s += text;
    return *this;
  }
};

// The page in each state setup_web_esp32.cpp serves it in. The messages are that file's own words,
// copied: it needs the panel's web server, so it can't be built in here.
static int run_web(const std::string &dir)
{
  static const PageChoice printers[] = {{1, "X1C"}, {2, "Workshop H2D left bench"}, {7, "A1 mini <kitchen>"}};
  struct {
    const char *file;
    PageData d;
  } pages[6];
  pages[0].file = "1-first-run";
  pages[1].file = "2-wrong-code";
  pages[1].d.msg = "That code doesn't match the one on the panel's screen.";
  pages[1].d.locked = true;
  pages[2].file = "3-server-unreachable";
  pages[2].d.msg = "Nothing answered at that address. Your previous settings are still saved.";
  pages[2].d.ticket = 42;
  pages[2].d.kind = "e";
  pages[2].d.typedCode = "abcd-efgh";
  pages[2].d.url = "http://192.168.1.50:3700";
  pages[2].d.keySaved = true;
  pages[2].d.printerId = 2;
  pages[2].d.finishAnyway = true;
  pages[3].file = "4-saved";
  pages[3].d.msg = "Saved, and Bambuddy answered. The panel is starting; you can close this page.";
  pages[3].d.kind = "ok";
  pages[3].d.done = true;
  pages[4].file = "5-settings-later";
  // A firmware file for another board, refused: fw_check.cpp's own words.
  static char refused[320];
  FwCheck other;
  snprintf(other.board, sizeof(other.board), "jc4827w543c");
  fw_refusal(refused, sizeof(refused), FwVerdict::OtherBoard, other, "jc4827w543r");
  snprintf(refused + strlen(refused), sizeof(refused) - strlen(refused), " The panel keeps running the firmware it had.");
  pages[5].file = "6-update-refused";
  pages[5].d.msg = refused;
  pages[5].d.kind = "e";
  pages[5].d.typedCode = "abcd-efgh";
  for (int i : {4, 5}) {
    pages[i].d.version = "0.1.0";
    pages[i].d.board = "jc4827w543r";
  }
  for (int i : {3, 4, 5}) {
    pages[i].d.url = "http://192.168.1.50:3700";
    pages[i].d.keySaved = true;
    pages[i].d.printerId = 2;
    pages[i].d.choices = printers;
    pages[i].d.choiceCount = 3;
    pages[i].d.printerName = printers[1].name;
  }
  for (const auto &page : pages) {
    StdPage out;
    setup_page(out, page.d);
    std::string path = dir + "/" + page.file + ".html";
    FILE *f = fopen(path.c_str(), "w");
    if (!f || fwrite(out.s.data(), 1, out.s.size(), f) != out.s.size()) {
      fprintf(stderr, "can't write %s\n", path.c_str());
      return 1;
    }
    fclose(f);
    printf("%s  %u bytes\n", path.c_str(), (unsigned)out.s.size());
  }
  return 0;
}

// ---------------------------------------------------------------- interactive window

static int scenario = 0;

static void load_scenario(int i)
{
  scenario = (i + scenarioCount) % scenarioCount;
  uint32_t seq = cur.seq, toasts = cur.toastSeq;
  cur = scenarios[scenario].make();
  cur.seq = seq + 1;
  if (cur.toastSeq == 0) cur.toastSeq = toasts; // no new toast
  else cur.toastSeq = toasts + 1;
}

static bool pressed(SDL_Scancode key)
{
  static bool was[SDL_NUM_SCANCODES];
  bool now = SDL_GetKeyboardState(nullptr)[key];
  bool edge = now && !was[key];
  was[key] = now;
  return edge;
}

static void update_title(lv_display_t *disp)
{
  static std::string shown;
  std::string led = ledG && ledB ? "cyan" : ledR && ledG ? "yellow" : ledR && ledB ? "purple" : ledR ? "red" : ledG ? "green" : ledB ? "blue" : "off";
  std::string title = std::string("DDDeck - ") + (live ? "live" : scenarios[scenario].name) + " - LED " + led;
  if (title == shown) return;
  shown = title;
  lv_sdl_window_set_title(disp, title.c_str());
}

// A roster attempt. A failed first list is not shown: the screen would treat it as "no
// printers" and never open the list when the next attempt works.
static void live_read_roster(bool withStatus)
{
  bool first = !liveRoster.attempted;
  bool ok = poll_roster(liveRoster, fetch, nullptr, withStatus);
  if (ok || first) {
    liveRoster.attempted = true;
    liveRoster.seq++;
  }
  if (ok || !withStatus) liveNamesAt = millis();
  if (ok) ui_set_roster(liveRoster);
}

static void live_poll()
{
  bool listed = false;
  if (liveDiscover) {
    live_read_roster(true);
    if (!liveRoster.known && savedPrinterId <= 0) return; // ask again on the next poll
    listed = liveRoster.known;
    liveDiscover = false;
    liveFleet = true; // Home keeps the fleet counts until a printer is opened
  }

  if (liveFleet) {
    if (liveQueue) {
      poll_queue(queueStore, fetch, nullptr, (uint32_t)time(nullptr)); // the panel goes by the server's clock
      printf("[sim] queue: %d, %d jobs\n", queueStore.info.code, queueStore.info.total);
    }
    if (!listed) live_read_roster(true);
  } else if (poller.printerId > 0) {
    poll_once(poller, cur, fetch, nullptr);
    if (millis() - liveNamesAt >= ROSTER_NAMES_MS) live_read_roster(false);
  }
}

static int run_window()
{
  lv_display_t *disp = lv_sdl_window_create(screenW, screenH);
  lv_sdl_window_set_zoom(disp, screenW <= 480 ? 2 : 1); // small panels are shown at 2x
  lv_sdl_mouse_create();
  ui_begin();

  if (live) ui_message("Connecting", "Asking Bambuddy...");
  else load_scenario(0);
  if (!live) {
    make_queue();
    read_mock_queue();
    Roster home;
    home.attempted = home.known = true;
    home.seq = 1;
    home.count = 8;
    home.connected = 8;
    home.printing = 2;
    for (int i = 0; i < home.count; i++) {
      home.printers[i].id = i + 1;
      snprintf(home.printers[i].name, sizeof(home.printers[i].name), "Printer %d", i + 1);
      home.printers[i].pill = i < 2 ? PrinterPill::Printing : PrinterPill::Idle;
    }
    ui_set_roster(home);
  }

  uint32_t lastPoll = 0;
  for (;;) {
    if (!live) {
      if (pressed(SDL_SCANCODE_RIGHT)) load_scenario(scenario + 1);
      if (pressed(SDL_SCANCODE_LEFT)) load_scenario(scenario - 1);
    }
    if (pressed(SDL_SCANCODE_N)) scan_printer();
    if (pressed(SDL_SCANCODE_S)) scan_spool();
    if (pressed(SDL_SCANCODE_Q)) return 0;

    // Input before the poll. A live poll blocks, and a tap that starts and ends during it
    // would otherwise never reach the screen.
    bambuddy_tick();
    lv_timer_handler();
    ui_update(cur);
    if (live && (lastPoll == 0 || livePollSoon || millis() - lastPoll >= 4000)) {
      livePollSoon = false;
      live_poll(); // blocks the window for a moment; the panel polls in the background
      lastPoll = millis() | 1;
      ui_update(cur); // the printer asked for has been read: leave "Opening"
    }
    update_title(disp);
    SDL_Delay(5);
  }
}

int main(int argc, char **argv)
{
  std::string shots, web, demo;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--live") live = true;
    else if (a == "--shots" && i + 1 < argc) shots = argv[++i];
    else if (a == "--web" && i + 1 < argc) web = argv[++i];
    else if (a == "--demo" && i + 1 < argc) demo = argv[++i];
    else {
      fprintf(stderr, "usage: %s [--live | --shots <dir> | --web <dir> | --demo <dir>]\n", argv[0]);
      return 2;
    }
  }
  if (live) {
    if (env("BAMBUDDY_URL").empty() || env("BAMBUDDY_KEY").empty()) {
      fprintf(stderr, "--live needs BAMBUDDY_URL and BAMBUDDY_KEY in the environment\n");
      return 2;
    }
    char url[256];
    if (env("BAMBUDDY_URL").size() + 7 >= sizeof(url)) return 2;
    snprintf(url, sizeof(url), "%s", env("BAMBUDDY_URL").c_str());
    normalize_url(url, sizeof(url));
    setenv("BAMBUDDY_URL", url, 1);
    if (!safe_url(url)) {
      fprintf(stderr, "BAMBUDDY_URL must be an http:// address\n");
      return 2;
    }
    if (env("BAMBUDDY_KEY").find_first_of("\r\n") != std::string::npos) {
      fprintf(stderr, "can't pass the API key to curl\n");
      return 2;
    }
    if (!env("BAMBUDDY_PRINTER").empty()) {
      if (!digits(env("BAMBUDDY_PRINTER"))) {
        fprintf(stderr, "BAMBUDDY_PRINTER must be a number\n");
        return 2;
      }
      errno = 0;
      long id = strtol(env("BAMBUDDY_PRINTER").c_str(), nullptr, 10);
      if (errno || id <= 0 || id > INT_MAX) return 2;
      savedPrinterId = (int)id;
      poller.printerId = savedPrinterId;
      cur.printerId = savedPrinterId; // outlined on the list before its status has arrived
    }
  }

  if (!web.empty()) return run_web(web);

  lv_init();
  lv_tick_set_cb(millis);
  if (!demo.empty()) return run_demo(demo);
  return shots.empty() ? run_window() : run_shots(shots);
}

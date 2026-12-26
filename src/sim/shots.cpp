#include "sim/shots.h"

#include <lvgl.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <vector>

#include "bambuddy/api.h"
#include "sim/checks.h"
#include "features/setup/messages.h"
#include "sim/scenarios.h"
#include "app/ui_app.h"
#include "ui/message_screen.h"
#include "ui/panel.h"
#include "features/maintenance/maintenance_text.h"
#include "ui/command.h"
#include "ui/navigator.h"
#include "bambuddy/response_json.h"
#include "sim/state.h"
#include "sim/fake_bambuddy.h"
#include "sim/screen.h"
#include "sim/finger.h"
#include "sim/shots_queue.h"
#include "sim/shots_filament.h"

uint32_t nextSeq()
{
  // Above anything the scenario loop used, and in steps: a command counts the made-up state's
  // number up by one, which must not land on the next number handed out here.
  static uint32_t seq = 100000;
  return seq += 100;
}

Snapshot scenario_named(const char *name)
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

bool expect(bool ok, const char *what)
{
  if (!ok) fprintf(stderr, "check failed: %s\n", what);
  return ok;
}

int run_shots(const std::string &dir)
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
  if (!expect(!shows(name.c_str()) && !shows("1/1") && shows(cur.tasks[0].name), "a task that is gone didn't lead back to the list")) return 1;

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
  if (!expect(!shows("1/1") && shows(cur.tasks[0].name), "a shorter list left an empty page")) return 1;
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
  snprintf(wifiQr, sizeof(wifiQr), MSG_WIFI_QR, "Deckbuddy-Setup", "k3mw-9xbq-7hfe");
  snprintf(webQr, sizeof(webQr), MSG_WEB_QR, "192.168.178.123", "abcd-efgh");
  snprintf(calNone, sizeof(calNone), MSG_CAL_NO_TOUCH, MSG_CAL_KEEP_STANDARD);
  snprintf(calGiveUp, sizeof(calGiveUp), MSG_CAL_GIVING_UP, MSG_CAL_KEEP_SAVED);
  CodeScreen wifi, web;
  wifi.title = MSG_WIFI_SETUP_TITLE;
  wifi.qr = wifiQr;
  wifi.label1 = MSG_WIFI_LABEL_NAME;
  wifi.value1 = "Deckbuddy-Setup";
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

  // One page of everything that can have more, then more materials than fit on one.
  printers.count = 3;
  printers.seq++;
  ui_set_roster(printers);
  nav_open(ScreenId::Printers);
  spin(50);
  if (!save(dir, "printers-one-page")) return 1;
  tap(disp, label_target("X1C"));
  cur = scenarios[0].make();
  cur.slotCount = 4;
  cur.seq = nextSeq();
  spin(50);
  tap(disp, SPOOL);
  if (!save(dir, "filament-one-page")) return 1;
  moreMaterials = true;
  tap(disp, label_target("A2"));
  if (!save(dir, "assign-one-page")) return 1;
  tap(disp, label_target("Spool"));
  spin(1000);
  tap(disp, label_target("MATERIAL"));
  if (!save(dir, "assign-pick-material-many")) return 1;
  tap(disp, button(LV_SYMBOL_DOWN));
  if (!save(dir, "assign-pick-material-many-2")) return 1;

  if (!checks_write(dir + "/checks.txt")) return 1;
  printf("%d problems found by the checks, see %s/checks.txt\n", checks_problems(), dir.c_str());
  return 0;
}

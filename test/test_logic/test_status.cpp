// What the status screen shows and offers.
#include "support.h"
#include "tests.h"

#include <cstring>

#include "bambuddy/api.h"
#include "features/status/status_view.h"
#include "bambuddy/command_rules.h"
#include "ui/button_kind.h"
#include "ui/format.h"

static void test_view_for_each_state()
{
  ViewOptions o;
  Snapshot s;
  TEST_ASSERT_EQUAL(PanelView::Offline, resolveView(s, o));
  s = idle_printer();
  TEST_ASSERT_EQUAL(PanelView::Idle, resolveView(s, o));
  strcpy(s.state, "RUNNING");
  TEST_ASSERT_EQUAL(PanelView::Printing, resolveView(s, o));
  for (const char *st : {"PREPARE", "SLICING"}) {
    strcpy(s.state, st);
    TEST_ASSERT_EQUAL(PanelView::Heating, resolveView(s, o));
  }
  strcpy(s.state, "PAUSE");
  TEST_ASSERT_EQUAL(PanelView::Paused, resolveView(s, o));
  s = idle_printer();
  s.connected = false;
  TEST_ASSERT_EQUAL(PanelView::PrinterOffline, resolveView(s, o));
  s = idle_printer();
  s.errorCount = 1;
  TEST_ASSERT_EQUAL(PanelView::Error, resolveView(s, o));
  s = idle_printer();
  s.held = 2;
  TEST_ASSERT_EQUAL(PanelView::QueueHeld, resolveView(s, o));
}

static void test_resolve_view_priority()
{
  ViewOptions o;
  Snapshot s;
  TEST_ASSERT_EQUAL(PanelView::Offline, resolveView(s, o));

  s.everReachable = true;
  s.reachable = false;
  s.httpCode = 401;
  TEST_ASSERT_EQUAL(PanelView::CheckSettings, resolveView(s, o));

  s = idle_printer();
  strcpy(s.state, "PREPARE");
  TEST_ASSERT_EQUAL(PanelView::Heating, resolveView(s, o));
  strcpy(s.state, "SLICING");
  TEST_ASSERT_EQUAL(PanelView::Heating, resolveView(s, o));
  strcpy(s.state, "RUNNING");
  TEST_ASSERT_EQUAL(PanelView::Printing, resolveView(s, o));
  s.errorCount = 1;
  TEST_ASSERT_EQUAL(PanelView::PrintingError, resolveView(s, o));

  s = idle_printer();
  strcpy(s.state, "PAUSE");
  TEST_ASSERT_EQUAL(PanelView::Paused, resolveView(s, o));
  s.everReachable = true;
  s.reachable = false;
  s.lostSec = 42;
  s.httpCode = -11;
  TEST_ASSERT_TRUE(link_lost(s));
  TEST_ASSERT_EQUAL(PanelView::PausedNoAnswer, resolveView(s, o));
  TEST_ASSERT_TRUE(panel_buttons_locked(s));

  s = idle_printer();
  s.sending = true;
  TEST_ASSERT_EQUAL(PanelView::Starting, resolveView(s, o));

  s = idle_printer();
  strcpy(s.state, "FINISH");
  s.awaitingPlateClear = true;
  s.verdictPending = true;
  s.archiveId = 15;
  s.runId = 26;
  TEST_ASSERT_EQUAL(PanelView::Verdict, resolveView(s, o));
  o.skippedArchive = 15;
  o.skippedRun = 26;
  TEST_ASSERT_EQUAL(PanelView::PlateFinished, resolveView(s, o));

  o = ViewOptions();
  s = idle_printer();
  strcpy(s.state, "FAILED");
  s.awaitingPlateClear = true;
  TEST_ASSERT_EQUAL(PanelView::PlateFailed, resolveView(s, o));
  s.connected = false; // Auto Power Off: plate clear still wins
  TEST_ASSERT_EQUAL(PanelView::PlateFailed, resolveView(s, o));

  s = idle_printer();
  s.connected = false;
  TEST_ASSERT_EQUAL(PanelView::PrinterOffline, resolveView(s, o));
  s.errorCount = 1; // printer offline beats a leftover error
  TEST_ASSERT_EQUAL(PanelView::PrinterOffline, resolveView(s, o));

  s = idle_printer();
  s.errorCount = 1;
  TEST_ASSERT_EQUAL(PanelView::Error, resolveView(s, o));

  s = idle_printer();
  s.nextId = 42;
  s.nextManual = true;
  s.nextAssigned = false;
  TEST_ASSERT_EQUAL(PanelView::Idle, resolveView(s, o));
  s.nextAssigned = true;
  TEST_ASSERT_EQUAL(PanelView::Ready, resolveView(s, o));

  s = idle_printer();
  s.held = 2;
  TEST_ASSERT_EQUAL(PanelView::QueueHeld, resolveView(s, o));
  TEST_ASSERT_EQUAL(PanelView::Idle, resolveView(idle_printer(), o));
}

static void test_resolve_view_silence_keeps_the_last_status()
{
  ViewOptions o;
  Snapshot s = idle_printer();
  s.everReachable = true;
  strcpy(s.state, "RUNNING");
  s.reachable = false;
  s.httpCode = -11;
  s.lostSec = 40;
  TEST_ASSERT_EQUAL(PanelView::Printing, resolveView(s, o));
  TEST_ASSERT_TRUE(panel_buttons_locked(s));

  s.lostSec = LINK_LOST_GIVE_UP_S;
  TEST_ASSERT_EQUAL(PanelView::Offline, resolveView(s, o));
  TEST_ASSERT_FALSE(panel_buttons_locked(s));

  s.lostSec = 5;
  s.httpCode = 401;
  TEST_ASSERT_EQUAL(PanelView::CheckSettings, resolveView(s, o));
}

static void test_panel_face_and_actions()
{
  Snapshot s = idle_printer();
  strcpy(s.job, "Fidget_gears_plate_2");
  s.remainingMin = 100;
  Face f;
  pick_panel_face(PanelView::Heating, s, f);
  TEST_ASSERT_EQUAL_STRING("Heating bed", f.headline);
  TEST_ASSERT_EQUAL_STRING("Fidget_gears_plate_2", f.sub);
  char est[32];
  format_estimated(est, sizeof(est), s);
  TEST_ASSERT_EQUAL_STRING("1h 40m estimated", est);

  pick_panel_face(PanelView::Idle, s, f);
  TEST_ASSERT_EQUAL_STRING("Nothing queued", f.headline);

  s.nextId = 7;
  s.nextAssigned = false;
  pick_panel_face(PanelView::Idle, s, f);
  TEST_ASSERT_EQUAL_STRING("Waiting", f.headline);
  TEST_ASSERT_EQUAL_STRING("For any printer of this model: Bambuddy picks one", f.sub);

  Action a[MAX_ACTIONS];
  TEST_ASSERT_EQUAL_INT(2, pick_panel_actions(PanelView::Heating, s, a));
  TEST_ASSERT_EQUAL_STRING("Pause", a[0].text);
  TEST_ASSERT_EQUAL_STRING("Stop", a[1].text);
  TEST_ASSERT_TRUE(a[1].hold);
  TEST_ASSERT_EQUAL_INT(2, pick_panel_actions(PanelView::Printing, s, a));
  TEST_ASSERT_EQUAL_STRING("Stop", a[1].text);
  TEST_ASSERT_TRUE(a[1].hold);
  TEST_ASSERT_EQUAL_INT(0, pick_panel_actions(PanelView::Starting, s, a));
  TEST_ASSERT_EQUAL_INT(1, pick_panel_actions(PanelView::PlateFinished, s, a));
  TEST_ASSERT_EQUAL_STRING("Clear plate", a[0].text);
  TEST_ASSERT_TRUE(a[0].hold);
  TEST_ASSERT_EQUAL_INT(1, pick_panel_actions(PanelView::Ready, s, a));
  TEST_ASSERT_EQUAL_STRING("Start", a[0].text);

  char off[80];
  describe_panel_offline(401, 1, off, sizeof(off));
  TEST_ASSERT_EQUAL_STRING("Bambuddy refused the API key. Check it in settings.", off);
  describe_panel_offline(-11, 1, off, sizeof(off));
  TEST_ASSERT_EQUAL_STRING("Can't connect to Bambuddy (timed out). Retrying...", off);
}

// Bambuddy going quiet keeps the last status up; Bambuddy saying no does not.
static void test_silence_keeps_the_last_status_for_a_while()
{
  ViewOptions o;
  Snapshot s = idle_printer();
  s.everReachable = true;
  strcpy(s.state, "RUNNING");
  s.reachable = false;
  s.httpCode = -11;
  s.lostSec = 40;
  TEST_ASSERT_TRUE(link_lost(s));
  TEST_ASSERT_EQUAL(PanelView::Printing, resolveView(s, o));
  char out[48];
  format_lost(out, sizeof(out), s);
  TEST_ASSERT_EQUAL_STRING("No answer from Bambuddy for 40 s", out);
  s.lostSec = 200;
  format_lost(out, sizeof(out), s);
  TEST_ASSERT_EQUAL_STRING("No answer from Bambuddy for 3 min", out);

  s.lostSec = LINK_LOST_GIVE_UP_S;
  TEST_ASSERT_FALSE(link_lost(s));
  TEST_ASSERT_EQUAL(PanelView::Offline, resolveView(s, o));

  s.lostSec = 5;
  for (int code : {401, 403, 404, ERR_HTTPS, ERR_BAD_URL}) {
    s.httpCode = code;
    TEST_ASSERT_FALSE(link_lost(s));
    TEST_ASSERT_EQUAL(PanelView::CheckSettings, resolveView(s, o));
  }
  s.httpCode = -1;
  s.everReachable = false; // never answered: there is no status to keep up
  TEST_ASSERT_EQUAL(PanelView::Offline, resolveView(s, o));
}

static void test_plate_gate_follows_bambuddy_setting()
{
  ViewOptions o;
  Snapshot s = idle_printer();
  strcpy(s.state, "FINISH");
  s.awaitingPlateClear = true;
  TEST_ASSERT_EQUAL(PanelView::PlateFinished, resolveView(s, o));
  s.requirePlateClear = false; // Bambuddy's default: the gate is raised but nobody needs it
  TEST_ASSERT_EQUAL(PanelView::Idle, resolveView(s, o));
}

static void test_plate_gate_shown_with_printer_switched_off()
{
  ViewOptions o;
  Snapshot s = idle_printer();
  s.connected = false; // Auto Power Off
  s.awaitingPlateClear = true;
  TEST_ASSERT_EQUAL(PanelView::PlateFinished, resolveView(s, o));
  Action a[MAX_ACTIONS];
  int n = pick_panel_actions(PanelView::PlateFinished, s, a);
  TEST_ASSERT_EQUAL_INT(1, n);
  TEST_ASSERT_EQUAL(Command::ClearPlate, a[0].cmd);
  TEST_ASSERT_TRUE(a[0].hold);
}

static void test_outcome_before_plate_and_skip_passes_it()
{
  Snapshot s = idle_printer();
  strcpy(s.state, "FINISH");
  s.awaitingPlateClear = true;
  s.verdictPending = true;
  s.archiveId = 15;
  s.runId = 26;
  ViewOptions o;
  TEST_ASSERT_EQUAL(PanelView::Verdict, resolveView(s, o));
  o.skippedArchive = 15;
  o.skippedRun = 26;
  TEST_ASSERT_EQUAL(PanelView::PlateFinished, resolveView(s, o));
  s.runId = 27; // the next print asks again
  TEST_ASSERT_EQUAL(PanelView::Verdict, resolveView(s, o));
}

static void test_start_only_for_jobs_assigned_here()
{
  ViewOptions o;
  Snapshot s = idle_printer();
  s.nextId = 42;
  s.nextManual = true;
  s.nextAssigned = false; // "any X1C": starting it could send it to another printer
  TEST_ASSERT_EQUAL(PanelView::Idle, resolveView(s, o));
  s.nextAssigned = true;
  TEST_ASSERT_EQUAL(PanelView::Ready, resolveView(s, o));
  Action a[MAX_ACTIONS];
  int n = pick_panel_actions(PanelView::Ready, s, a);
  TEST_ASSERT_EQUAL_INT(1, n);
  TEST_ASSERT_EQUAL(Command::StartNext, a[0].cmd);
  TEST_ASSERT_EQUAL_INT(42, a[0].arg); // the item shown, not whatever is first when it runs
  TEST_ASSERT_TRUE(a[0].hold);
}

static void test_resume_queue_only_when_held()
{
  Snapshot s = idle_printer();
  s.errorCount = 1;
  Action a[MAX_ACTIONS];
  int n = pick_panel_actions(PanelView::Error, s, a);
  TEST_ASSERT_EQUAL_INT(1, n);
  TEST_ASSERT_EQUAL(Command::ClearErrors, a[0].cmd);
  s.held = 2;
  n = pick_panel_actions(PanelView::Error, s, a);
  TEST_ASSERT_EQUAL_INT(2, n);
  TEST_ASSERT_EQUAL(Command::ResumeQueue, a[1].cmd);
  TEST_ASSERT_EQUAL(Kind::Quiet, a[1].kind); // beside another button it is the quiet one
  s.errorCount = 0;
  n = pick_panel_actions(PanelView::QueueHeld, s, a);
  TEST_ASSERT_EQUAL_INT(1, n);
  TEST_ASSERT_EQUAL(Command::ResumeQueue, a[0].cmd);
  TEST_ASSERT_EQUAL_INT(0, pick_panel_actions(PanelView::Idle, s, a)); // nothing to do: no button
}

// Anything that starts a print or can't be undone takes a hold; the rest is a tap.
static void test_costly_actions_are_held()
{
  Snapshot s = idle_printer();
  s.nextId = 1;
  s.held = 1;
  Action a[MAX_ACTIONS];
  for (PanelView v : {PanelView::Printing, PanelView::Paused, PanelView::PlateFinished, PanelView::Error,
                      PanelView::Ready, PanelView::QueueHeld, PanelView::Idle}) {
    int n = pick_panel_actions(v, s, a);
    for (int i = 0; i < n; i++) {
      bool costly = a[i].cmd == Command::Stop || a[i].cmd == Command::ClearPlate || a[i].cmd == Command::StartNext ||
                    a[i].cmd == Command::ResumeQueue;
      TEST_ASSERT_EQUAL(costly, a[i].hold);
      TEST_ASSERT_NOT_NULL(a[i].pending); // every command says what is under way
    }
  }
}

// The plate button is the same whether or not the next job starts by itself.
static void test_plate_button_says_when_it_starts_a_print()
{
  Snapshot s = idle_printer();
  s.awaitingPlateClear = true;
  Action a[MAX_ACTIONS];
  pick_panel_actions(PanelView::PlateFinished, s, a);
  TEST_ASSERT_EQUAL_STRING("Clear plate", a[0].text);
  s.nextId = 42;
  s.nextAssigned = true;
  pick_panel_actions(PanelView::PlateFinished, s, a);
  TEST_ASSERT_EQUAL_STRING("Clear plate", a[0].text);
  s.nextManual = true;
  pick_panel_actions(PanelView::PlateFinished, s, a);
  TEST_ASSERT_EQUAL_STRING("Clear plate", a[0].text);
}

static void test_words_of_each_view()
{
  Face f;
  Snapshot s = idle_printer();
  strcpy(s.state, "PREPARE");
  strcpy(s.job, "Auto bed leveling");
  pick_panel_face(PanelView::Heating, s, f);
  TEST_ASSERT_EQUAL_STRING("Heating bed", f.headline);
  TEST_ASSERT_EQUAL_STRING("Auto bed leveling", f.sub);

  strcpy(s.state, "PAUSE");
  pick_panel_face(PanelView::Paused, s, f);
  TEST_ASSERT_EQUAL_STRING("Paused", f.headline);

  s = idle_printer();
  strcpy(s.state, "FAILED");
  s.progress = 37;
  pick_panel_face(PanelView::PlateFailed, s, f);
  TEST_ASSERT_EQUAL_STRING("Failed at 37%", f.headline);
  TEST_ASSERT_EQUAL_STRING("Nothing else queued", f.sub);
  s.nextId = 4;
  pick_panel_face(PanelView::PlateFailed, s, f);
  TEST_ASSERT_EQUAL_STRING("Waiting for the plate:", f.sub);

  s = idle_printer();
  s.nextId = 4;
  s.nextManual = s.nextAssigned = true;
  pick_panel_face(PanelView::Ready, s, f);
  TEST_ASSERT_EQUAL_STRING("Ready", f.headline);

  s = idle_printer();
  strcpy(s.state, "FAILED");
  strcpy(s.job, "Gears");
  s.held = 1;
  pick_panel_face(PanelView::QueueHeld, s, f);
  TEST_ASSERT_EQUAL_STRING("1 job held", f.headline);
  TEST_ASSERT_EQUAL_STRING("after Gears failed", f.sub);
}

// An idle printer with a job waiting says what the job is waiting for.
static void test_idle_says_what_the_next_job_waits_for()
{
  Face f;
  Snapshot s = idle_printer();
  pick_panel_face(PanelView::Idle, s, f);
  TEST_ASSERT_EQUAL_STRING("Nothing queued", f.headline);
  s.nextId = 4;
  s.nextAssigned = true;
  pick_panel_face(PanelView::Idle, s, f);
  TEST_ASSERT_EQUAL_STRING("Waiting", f.headline);
  strcpy(s.nextWhy, "Waiting for filament: PETG black");
  pick_panel_face(PanelView::Idle, s, f);
  TEST_ASSERT_EQUAL_STRING("Waiting", f.headline);
  TEST_ASSERT_EQUAL_STRING("Waiting for filament: PETG black", f.sub);
  s.nextWhy[0] = 0;
  s.nextAssigned = false;
  pick_panel_face(PanelView::Idle, s, f);
  TEST_ASSERT_NOT_NULL(strstr(f.sub, "Bambuddy picks"));
}

static void test_progress_never_reads_done_early()
{
  Snapshot s;
  s.progress = 99.6f;
  TEST_ASSERT_EQUAL_INT(99, progress_percent(s));
  s.remainingMin = 83;
  char out[40];
  format_left(out, sizeof(out), s);
  TEST_ASSERT_EQUAL_STRING("1h 23m left", out);
  s.remainingMin = 26 * 60 + 5;
  format_left(out, sizeof(out), s);
  TEST_ASSERT_EQUAL_STRING("26h 05m left", out); // always "left": a bare time could be time spent
}

static void test_durations()
{
  char out[16];
  format_duration(out, sizeof(out), 45);
  TEST_ASSERT_EQUAL_STRING("45m", out);
  format_duration(out, sizeof(out), 65);
  TEST_ASSERT_EQUAL_STRING("1h 05m", out);
  format_duration(out, sizeof(out), -3);
  TEST_ASSERT_EQUAL_STRING("0m", out);
}

void run_status_tests()
{
  RUN_TEST(test_view_for_each_state);
  RUN_TEST(test_resolve_view_priority);
  RUN_TEST(test_resolve_view_silence_keeps_the_last_status);
  RUN_TEST(test_panel_face_and_actions);
  RUN_TEST(test_silence_keeps_the_last_status_for_a_while);
  RUN_TEST(test_plate_gate_follows_bambuddy_setting);
  RUN_TEST(test_plate_gate_shown_with_printer_switched_off);
  RUN_TEST(test_outcome_before_plate_and_skip_passes_it);
  RUN_TEST(test_start_only_for_jobs_assigned_here);
  RUN_TEST(test_resume_queue_only_when_held);
  RUN_TEST(test_costly_actions_are_held);
  RUN_TEST(test_plate_button_says_when_it_starts_a_print);
  RUN_TEST(test_words_of_each_view);
  RUN_TEST(test_idle_says_what_the_next_job_waits_for);
  RUN_TEST(test_progress_never_reads_done_early);
  RUN_TEST(test_durations);
}

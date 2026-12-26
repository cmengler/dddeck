// The round of requests that keeps the status fresh.
#include "support.h"
#include "tests.h"

#include <cstring>
#include <string>

#include "bambuddy/api.h"
#include "bambuddy/poller.h"
#include "features/status/status_view.h"

static void test_poll_round_asks_in_order()
{
  FakeBambuddy b;
  Poller p;
  p.printerId = 1;
  Snapshot s;
  poll_once(p, s, fake_fetch, &b);
  const char *expected[] = {"/api/v1/printers/1/status", "/api/v1/queue/?status=pending,skipped,printing&printer_id=1",
                            "/api/v1/print-log/?printer_id=1&limit=1", "/api/v1/maintenance/printers/1",
                            "/api/v1/settings/", "/api/v1/inventory/assignments?printer_id=1"};
  TEST_ASSERT_EQUAL_size_t(6, b.asked.size()); // this printer has an AMS, so its spools are asked for
  for (int i = 0; i < 6; i++) TEST_ASSERT_EQUAL_STRING(expected[i], b.asked[i].c_str());
  TEST_ASSERT_EQUAL_UINT32(1, s.seq);
  TEST_ASSERT_EQUAL_INT(1, s.printerId);
  TEST_ASSERT_FALSE(s.requirePlateClear);
  TEST_ASSERT_TRUE(s.verdictPending);

  // Within the minute, maintenance, settings and the spool assignments aren't read again.
  b.asked.clear();
  now = 30000;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_EQUAL_size_t(3, b.asked.size());
  now = 61000;
  b.asked.clear();
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_EQUAL_size_t(6, b.asked.size());
}

static void test_poll_round_stops_when_bambuddy_is_away()
{
  FakeBambuddy b;
  b.statusCode = 401;
  Poller p;
  p.printerId = 1;
  Snapshot s;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_EQUAL_size_t(1, b.asked.size());
  TEST_ASSERT_FALSE(s.reachable);
  TEST_ASSERT_EQUAL_INT(401, s.httpCode);
}

static void test_one_missed_answer_is_not_offline()
{
  FakeBambuddy b;
  Poller p;
  p.printerId = 1;
  Snapshot s;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_TRUE(s.reachable);

  b.statusCode = -11; // a timeout: the last status stays up
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_TRUE(s.reachable);
  TEST_ASSERT_EQUAL_STRING("FINISH", s.state);
  TEST_ASSERT_EQUAL_UINT32(2, s.seq);
  poll_once(p, s, fake_fetch, &b); // the second in a row
  TEST_ASSERT_FALSE(s.reachable);
  TEST_ASSERT_EQUAL_INT(-11, s.httpCode);

  b.statusCode = 200; // an answer in between starts the count again
  poll_once(p, s, fake_fetch, &b);
  b.statusCode = -1;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_TRUE(s.reachable);
  b.statusCode = 200;
  poll_once(p, s, fake_fetch, &b);
  b.statusCode = -1;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_TRUE(s.reachable);

  b.statusCode = 401; // Bambuddy answered, and said no: shown at once
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_FALSE(s.reachable);
}

static int count_asked(const FakeBambuddy &b, const char *part)
{
  int n = 0;
  for (auto &a : b.asked) n += a.find(part) != std::string::npos;
  return n;
}

// Status answers but another request doesn't: the screen keeps what it last knew.
static void test_failed_side_requests_clear_action_targets()
{
  FakeBambuddy b;
  b.queue = R"([{"id": 9, "position": 1, "status": "pending", "printer_id": 1, "manual_start": true,
                 "library_file_name": "Next.3mf", "print_time_seconds": 600}])";
  Poller p;
  p.printerId = 1;
  Snapshot s;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_EQUAL_INT(9, s.nextId);
  TEST_ASSERT_TRUE(s.verdictPending);
  TEST_ASSERT_TRUE(s.tasksKnown);

  b.fail = {{"/queue/", 500}, {"/print-log/", -11}};
  now = 4000;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_TRUE(s.reachable);
  TEST_ASSERT_EQUAL_INT(0, s.nextId);
  TEST_ASSERT_EQUAL_STRING("", s.nextName);
  TEST_ASSERT_FALSE(s.verdictPending);
  TEST_ASSERT_EQUAL_UINT32(2, s.seq);
}

// A failed maintenance or settings request is tried again after its minute, not on every poll.
static void test_failed_slow_requests_wait_their_minute()
{
  FakeBambuddy b;
  b.fail = {{"/maintenance/", 403}, {"/settings/", 500}};
  Poller p;
  p.printerId = 1;
  Snapshot s;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_FALSE(s.tasksKnown);
  TEST_ASSERT_FALSE(s.settingsKnown);
  TEST_ASSERT_FALSE(s.requirePlateClear);
  now = 4000;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_EQUAL_INT(1, count_asked(b, "/maintenance/"));
  TEST_ASSERT_EQUAL_INT(1, count_asked(b, "/settings/"));

  b.fail.clear();
  now = 61000;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_EQUAL_INT(2, count_asked(b, "/maintenance/"));
  TEST_ASSERT_TRUE(s.tasksKnown);
  TEST_ASSERT_FALSE(s.requirePlateClear);
}

// millis() starts again from 0 after 49.7 days; the slow requests must neither stop nor flood.
static void test_slow_requests_survive_the_clock_wrapping()
{
  FakeBambuddy b;
  Poller p;
  p.printerId = 1;
  Snapshot s;
  now = 0xFFFFFF00u;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_EQUAL_INT(1, count_asked(b, "/maintenance/"));
  now = 0x00001000u; // wrapped, about 4 s later
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_EQUAL_INT(1, count_asked(b, "/maintenance/"));
  now = 0x00001000u + 60000;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_EQUAL_INT(2, count_asked(b, "/maintenance/"));
  TEST_ASSERT_EQUAL_INT(2, count_asked(b, "/settings/"));
}

static void test_unreadable_status_is_offline_with_its_cause()
{
  FakeBambuddy b;
  b.statusCode = ERR_BAD_JSON;
  Poller p;
  p.printerId = 1;
  Snapshot s;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_FALSE(s.reachable);
  TEST_ASSERT_EQUAL_INT(ERR_BAD_JSON, s.httpCode);
  TEST_ASSERT_EQUAL_UINT32(1, s.seq); // the screen still hears about it
  char out[160];
  describe_offline(s.httpCode, 1, out, sizeof(out));
  TEST_ASSERT_NOT_NULL(strstr(out, "cut off"));
}

static void test_no_outcome_question_while_a_print_is_under_way()
{
  for (const char *state : {"RUNNING", "PAUSE", "PREPARE", "SLICING"}) {
    FakeBambuddy b;
    b.status = std::string(R"({"connected": true, "state": ")") + state + R"("})";
    Poller p;
    p.printerId = 1;
    Snapshot s;
    s.verdictPending = true; // left over from the print before
    poll_once(p, s, fake_fetch, &b);
    TEST_ASSERT_FALSE_MESSAGE(s.verdictPending, state);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, count_asked(b, "/print-log/"), state);
  }
}

// Only a refused answer for this very print stops the question.
static void test_question_stays_unless_this_print_was_refused()
{
  struct {
    Job job;
    int code;
    bool stillAsked;
  } cases[] = {
      {{Command::VerdictGood, 15, 26}, 401, false},  // the key is refused altogether
      {{Command::VerdictReject, 15, 26}, 403, false},
      {{Command::VerdictGood, 15, 26}, 200, true},   // answered: Bambuddy will say so itself
      {{Command::VerdictGood, 15, 26}, 500, true},   // worth another try
      {{Command::VerdictGood, 15, 99}, 403, true},   // another run of the same file
      {{Command::VerdictGood, 14, 26}, 403, true},   // another print
      {{Command::ClearPlate, 15, 26}, 403, true},    // not an answer at all
  };
  for (auto &c : cases) {
    FakeBambuddy b;
    Poller p;
    p.printerId = 1;
    Snapshot s;
    poller_after_command(p, c.job, c.code);
    poll_once(p, s, fake_fetch, &b);
    TEST_ASSERT_EQUAL_MESSAGE(c.stillAsked, s.verdictPending, "see the case's comment");
  }
}

static void test_poll_round_skips_outcome_while_printing()
{
  FakeBambuddy b;
  b.status = R"({"connected": true, "state": "RUNNING"})";
  Poller p;
  p.printerId = 1;
  Snapshot s;
  s.verdictPending = true;
  poll_once(p, s, fake_fetch, &b);
  for (auto &a : b.asked) TEST_ASSERT_EQUAL(std::string::npos, a.find("/print-log/"));
  TEST_ASSERT_FALSE(s.verdictPending);
}

static void test_refused_answer_stops_the_question()
{
  FakeBambuddy b;
  Poller p;
  p.printerId = 1;
  Snapshot s;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_TRUE(s.verdictPending);
  poller_after_command(p, {Command::VerdictGood, 15, 26}, 403);
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_FALSE(s.verdictPending); // the key may not answer: don't keep asking
}

static void test_task_done_reads_the_list_again()
{
  FakeBambuddy b;
  Poller p;
  p.printerId = 1;
  Snapshot s;
  poll_once(p, s, fake_fetch, &b);
  now = 5000;
  poller_after_command(p, {Command::PerformTask, 4, 0}, 200);
  b.asked.clear();
  poll_once(p, s, fake_fetch, &b);
  bool readTasks = false;
  for (auto &a : b.asked) readTasks |= a.find("/maintenance/") != std::string::npos;
  TEST_ASSERT_TRUE(readTasks);
}

static void test_poll_round_counts_the_silence()
{
  FakeBambuddy b;
  Poller p;
  p.printerId = 1;
  Snapshot s;
  now = 1000;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_TRUE(s.everReachable);
  TEST_ASSERT_EQUAL_INT(0, s.lostSec);
  b.statusCode = -1;
  now = 9000;
  poll_once(p, s, fake_fetch, &b);
  now = 43000;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_FALSE(s.reachable);
  TEST_ASSERT_EQUAL_INT(42, s.lostSec);
  TEST_ASSERT_EQUAL_STRING("FINISH", s.state); // the last status is still there to show
  b.statusCode = 200;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_EQUAL_INT(0, s.lostSec);
  now = 0;
}

// From idle straight to heating: between Bambuddy sending a job and the printer
// taking it up, the panel must not say "Nothing queued".
static void test_a_sent_job_shows_until_the_printer_takes_it_up()
{
  FakeBambuddy b;
  b.status = R"({"name": "X1C", "connected": true, "state": "FINISH", "subtask_name": "Old_job"})"; // the last print
  b.lastRun = R"({"items": [], "total": 0, "deleted_archive_ids": []})";
  b.queue = R"([{"id": 9, "position": 1, "status": "pending", "printer_id": 1, "library_file_name": "Dragon.3mf"}])";
  Poller p;
  p.printerId = 1;
  Snapshot s;
  ViewOptions o;
  Face f;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_EQUAL(PanelView::Idle, resolveView(s, o));
  pick_panel_face(PanelView::Idle, s, f);
  TEST_ASSERT_EQUAL_STRING("Waiting", f.headline);

  // Sent: the queue says "printing", the printer still says what it said before.
  b.queue = R"([{"id": 9, "position": 1, "status": "printing", "printer_id": 1, "library_file_name": "Dragon.3mf"},
               {"id": 4, "position": 0, "status": "printing", "printer_id": 2, "library_file_name": "Elsewhere.3mf"}])";
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_TRUE(s.sending);
  TEST_ASSERT_EQUAL(PanelView::Starting, resolveView(s, o));
  pick_panel_face(PanelView::Starting, s, f);
  TEST_ASSERT_EQUAL_STRING("Starting", f.headline);
  TEST_ASSERT_EQUAL_STRING("Dragon", f.sub); // this printer's job, not the other printer's
  Action a[MAX_ACTIONS];
  TEST_ASSERT_EQUAL_INT(0, pick_panel_actions(PanelView::Starting, s, a));

  b.status = R"({"name": "X1C", "connected": true, "state": "PREPARE", "subtask_name": "Dragon"})";
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_FALSE(s.sending);
  TEST_ASSERT_EQUAL(PanelView::Heating, resolveView(s, o));

  // The print ends before Bambuddy has closed the queue item: that is not a start.
  b.status = R"({"name": "X1C", "connected": true, "state": "FINISH", "subtask_name": "Dragon"})";
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_FALSE(s.sending);
  TEST_ASSERT_EQUAL(PanelView::Idle, resolveView(s, o));

  // The next job is sent: a start again.
  b.queue = R"([{"id": 10, "position": 1, "status": "printing", "printer_id": 1, "library_file_name": "Next.3mf"}])";
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_TRUE(s.sending);

  // A printer Bambuddy can't reach is offline, whatever the queue says.
  b.status = R"({"name": "X1C", "connected": false, "state": ""})";
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_FALSE(s.sending);
  TEST_ASSERT_EQUAL(PanelView::PrinterOffline, resolveView(s, o));
}

// The spool list is read when asked for, once; assignments once a minute and after a change,
// and only for a printer with slots.
static void test_poll_round_reads_filament_when_it_should()
{
  FakeBambuddy b;
  b.status = R"({"name": "X1C", "connected": true, "state": "IDLE",
                 "ams": [{"id": 0, "tray": [{"id": 0, "tray_type": "PLA", "tray_color": "FFFFFFFF"}]}]})";
  Poller p;
  p.printerId = 1;
  Snapshot s;
  now = 1000;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_EQUAL_INT(1, count_asked(b, "/inventory/assignments?printer_id=1"));
  TEST_ASSERT_EQUAL_INT(0, count_asked(b, "/inventory/spools"));
  b.asked.clear();
  now = 5000;
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_EQUAL_INT(0, count_asked(b, "/inventory/"));

  poller_after_command(p, {Command::AssignSpool, 1, 0}, 200);
  poll_once(p, s, fake_fetch, &b);
  TEST_ASSERT_EQUAL_INT(1, count_asked(b, "/inventory/assignments")); // read again after the change

  now = 0;
}

void run_poller_tests()
{
  RUN_TEST(test_poll_round_asks_in_order);
  RUN_TEST(test_poll_round_stops_when_bambuddy_is_away);
  RUN_TEST(test_one_missed_answer_is_not_offline);
  RUN_TEST(test_failed_side_requests_clear_action_targets);
  RUN_TEST(test_failed_slow_requests_wait_their_minute);
  RUN_TEST(test_slow_requests_survive_the_clock_wrapping);
  RUN_TEST(test_unreadable_status_is_offline_with_its_cause);
  RUN_TEST(test_no_outcome_question_while_a_print_is_under_way);
  RUN_TEST(test_question_stays_unless_this_print_was_refused);
  RUN_TEST(test_poll_round_skips_outcome_while_printing);
  RUN_TEST(test_refused_answer_stops_the_question);
  RUN_TEST(test_task_done_reads_the_list_again);
  RUN_TEST(test_poll_round_counts_the_silence);
  RUN_TEST(test_a_sent_job_shows_until_the_printer_takes_it_up);
  RUN_TEST(test_poll_round_reads_filament_when_it_should);
}

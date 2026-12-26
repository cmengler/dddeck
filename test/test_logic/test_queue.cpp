// The whole print queue.
#include "support.h"
#include "tests.h"

#include <cstring>
#include <string>

#include "bambuddy/api.h"
#include "bambuddy/poller.h"
#include "bambuddy/print_queue.h"
#include "features/queue/queue_text.h"
#include "bambuddy/command_rules.h"
#include "features/home/home_text.h"

static void test_whole_queue_is_sorted_and_counted()
{
  QueueStore st = whole_queue();
  const int ids[] = {10, 11, 12, 13, 14};
  const QueueKind kinds[] = {QueueKind::Printing, QueueKind::Scheduled, QueueKind::Next, QueueKind::Staged, QueueKind::Waiting};
  TEST_ASSERT_EQUAL_INT(5, st.count);
  for (int i = 0; i < 5; i++) {
    TEST_ASSERT_EQUAL_INT(ids[i], st.items[i].id);
    TEST_ASSERT_EQUAL_INT((int)kinds[i], (int)st.items[i].kind);
  }
  TEST_ASSERT_EQUAL_INT(5, st.info.total);
  TEST_ASSERT_EQUAL_INT(4, st.info.pending);
  TEST_ASSERT_EQUAL_INT(1, st.info.staged);
  TEST_ASSERT_EQUAL_INT(1, st.info.scheduled);
  TEST_ASSERT_EQUAL_INT(3 * 3600 + 12 * 60, st.items[1].startsIn);
  TEST_ASSERT_EQUAL_STRING("Phone_stand_v3", st.items[2].name);
  TEST_ASSERT_EQUAL_INT(3, st.items[2].colours);
  TEST_ASSERT_EQUAL_HEX32(0xF5C518, st.items[2].rgb[1]);
  TEST_ASSERT_TRUE(st.items[2].anyModel);
  TEST_ASSERT_FALSE(st.items[3].anyModel);

  // A schedule whose time has come is an ordinary job; without a clock it is still scheduled.
  st = whole_queue(WHOLE_QUEUE, QUEUE_NOW + 86400);
  TEST_ASSERT_EQUAL_INT((int)QueueKind::Next, (int)st.items[1].kind);
  st = whole_queue(WHOLE_QUEUE, 0);
  TEST_ASSERT_EQUAL_INT(-1, st.items[1].startsIn);
}

static void test_whole_queue_keeps_the_first_jobs_of_too_many()
{
  std::string json = "[";
  for (int i = 70; i > 0; i--)
    json += (i < 70 ? "," : "") + std::string("{\"status\":\"pending\",\"id\":") + std::to_string(i) + ",\"position\":" + std::to_string(i) + "}";
  QueueStore st = whole_queue((json + "]").c_str());
  TEST_ASSERT_EQUAL_INT(MAX_QUEUE, st.count);
  TEST_ASSERT_EQUAL_INT(70, st.info.total);
  for (int i = 0; i < MAX_QUEUE; i++) TEST_ASSERT_EQUAL_INT(i + 1, st.items[i].id);
  // Places can't be renumbered with some jobs unknown.
  QueueView v;
  char body[QUEUE_BODY_SIZE];
  TEST_ASSERT_TRUE(queue_view(st, 5, v));
  TEST_ASSERT_EQUAL_INT(0, v.above);
  TEST_ASSERT_FALSE(queue_move_body(st, 5, -1, body, sizeof(body)));
}

static void test_queue_times()
{
  TEST_ASSERT_EQUAL_UINT32(QUEUE_NOW, parse_iso_time("2026-12-24T18:18:00"));
  TEST_ASSERT_EQUAL_UINT32(QUEUE_NOW, parse_iso_time("2026-12-24T18:18:00.123456Z"));
  TEST_ASSERT_EQUAL_UINT32(QUEUE_NOW, parse_http_date("Thu, 24 Dec 2026 18:18:00 GMT"));
  TEST_ASSERT_EQUAL_UINT32(951782400, parse_iso_time("2000-02-29T00:00:00Z"));
  for (const char *bad : {"", "soon", "2026-13-01T00:00:00Z"}) TEST_ASSERT_EQUAL_UINT32(0, parse_iso_time(bad));
  for (const char *bad : {"", "Thu, 24 anF 2026 18:18:00 GMT"}) TEST_ASSERT_EQUAL_UINT32(0, parse_http_date(bad));
  TEST_ASSERT_EQUAL_UINT32(0, parse_iso_time(nullptr));
}

static void test_queue_move_renumbers_the_pending_jobs()
{
  QueueStore st = whole_queue();
  char body[QUEUE_BODY_SIZE];
  TEST_ASSERT_TRUE(queue_move_body(st, 12, 1, body, sizeof(body)));
  TEST_ASSERT_EQUAL_STRING("{\"items\":[{\"id\":11,\"position\":1},{\"id\":13,\"position\":2},{\"id\":12,\"position\":3},{\"id\":14,\"position\":4}]}", body);
  TEST_ASSERT_FALSE(queue_move_body(st, 11, -1, body, sizeof(body))); // above it is a print
  TEST_ASSERT_FALSE(queue_move_body(st, 14, 1, body, sizeof(body)));
  TEST_ASSERT_FALSE(queue_move_body(st, 10, 1, body, sizeof(body)));
  TEST_ASSERT_FALSE(queue_move_body(st, 12, 1, body, 40));
}

static void test_queue_commands_need_the_job_as_shown()
{
  QueueStore st = whole_queue();
  QueueView staged, waiting, printing;
  TEST_ASSERT_TRUE(queue_view(st, 13, staged));
  TEST_ASSERT_TRUE(queue_view(st, 12, waiting));
  TEST_ASSERT_TRUE(queue_view(st, 10, printing));
  const Job start = {Command::QueueStart, 13, 0}, removal = {Command::QueueRemove, 13, 0}, move = {Command::QueueMove, 13, -1};
  TEST_ASSERT_EQUAL_INT(13, queue_target(start, staged).item);
  TEST_ASSERT_EQUAL_INT(0, queue_target({Command::QueueStart, 12, 0}, waiting).item); // starts by itself
  TEST_ASSERT_EQUAL_INT(0, queue_target({Command::QueueRemove, 10, 0}, printing).item);
  TEST_ASSERT_EQUAL_INT(0, queue_target({Command::QueueMove, 10, 1}, printing).item);
  TEST_ASSERT_EQUAL_INT(0, queue_target(start, waiting).item); // another job's screen

  CommandTarget starting = queue_target(start, staged), moving = queue_target(move, staged), removing = queue_target(removal, staged);
  TEST_ASSERT_EQUAL_INT(0, queue_command_stale(start, st, starting, 0));
  TEST_ASSERT_EQUAL_INT(ERR_STALE_LATE, queue_command_stale(start, st, starting, COMMAND_MAX_WAIT_MS));

  // Started elsewhere meanwhile: no second start, but it can still be removed.
  std::string later = WHOLE_QUEUE;
  later.replace(later.find("\"manual_start\": true"), 20, "\"manual_start\":false");
  st = whole_queue(later.c_str());
  TEST_ASSERT_EQUAL_INT(ERR_STALE, queue_command_stale(start, st, starting, 0));
  TEST_ASSERT_EQUAL_INT(0, queue_command_stale(removal, st, removing, 0));
  // Another job beside it now: the move is not what the screen showed.
  later = WHOLE_QUEUE;
  later.replace(later.find("\"id\": 12"), 8, "\"id\": 77");
  st = whole_queue(later.c_str());
  TEST_ASSERT_EQUAL_INT(ERR_STALE, queue_command_stale(move, st, moving, 0));
  // Gone, or not read.
  st = whole_queue("[]");
  TEST_ASSERT_EQUAL_INT(ERR_STALE, queue_command_stale(removal, st, removing, 0));
  st = whole_queue();
  st.info.code = -11;
  TEST_ASSERT_EQUAL_INT(ERR_STALE_UNREAD, queue_command_stale(removal, st, removing, 0));
}

static void test_queue_requests()
{
  Request r;
  TEST_ASSERT_TRUE(command_request({Command::QueueStart, 13, 0}, 0, r));
  TEST_ASSERT_EQUAL_STRING("POST", r.method);
  TEST_ASSERT_EQUAL_STRING("/api/v1/queue/13/start", r.path);
  TEST_ASSERT_TRUE(command_request({Command::QueueRemove, 13, 0}, 0, r));
  TEST_ASSERT_EQUAL_STRING("DELETE", r.method);
  TEST_ASSERT_EQUAL_STRING("/api/v1/queue/13", r.path);
  TEST_ASSERT_TRUE(command_request({Command::QueueMove, 13, 1}, 0, r));
  TEST_ASSERT_EQUAL_STRING("POST", r.method);
  TEST_ASSERT_EQUAL_STRING("/api/v1/queue/reorder", r.path);
  TEST_ASSERT_FALSE(command_request({Command::QueueRemove, 0, 0}, 1, r));
}

static void test_queue_read_forgives_a_miss()
{
  FakeBambuddy b;
  b.queue = WHOLE_QUEUE;
  QueueStore st;
  poll_queue(st, fake_fetch, &b, QUEUE_NOW);
  TEST_ASSERT_EQUAL_STRING("/api/v1/queue/?status=pending,printing", b.asked[0].c_str());
  TEST_ASSERT_EQUAL_INT((int)QueueState::Ready, (int)st.info.state);
  TEST_ASSERT_EQUAL_INT(5, st.count);
  b.fail["/queue/"] = -11;
  poll_queue(st, fake_fetch, &b, QUEUE_NOW);
  TEST_ASSERT_EQUAL_INT((int)QueueState::Ready, (int)st.info.state);
  TEST_ASSERT_EQUAL_INT(-11, st.info.code);
  for (int i = 0; i < 5; i++) poll_queue(st, fake_fetch, &b, QUEUE_NOW);
  TEST_ASSERT_EQUAL_INT((int)QueueState::Failed, (int)st.info.state);
  b.fail.clear();
  poll_queue(st, fake_fetch, &b, QUEUE_NOW);
  TEST_ASSERT_EQUAL_INT((int)QueueState::Ready, (int)st.info.state);
  b.fail["/queue/"] = 403; // a refusal is an answer: said at once
  poll_queue(st, fake_fetch, &b, QUEUE_NOW);
  TEST_ASSERT_EQUAL_INT((int)QueueState::Failed, (int)st.info.state);
  TEST_ASSERT_EQUAL_UINT32(9, st.info.seq);
  free(st.items);
}

static void test_queue_words()
{
  QueueStore st = whole_queue();
  Roster r;
  r.count = 1;
  r.printers[0].id = 1;
  r.printers[0].progress = 42.7f;
  r.printers[0].pill = PrinterPill::Printing;
  const char *pills[] = {"Printing 42%", "In 3h 12m", "Next", "Staged", "Waiting"};
  const char *notes[] = {"Printing now. Stop it from the printer's own page.", "Scheduled to start in 3h 12m.",
                         "Waiting for any P1S to be idle.", "Staged jobs wait until you start them.", "Waiting for dundeez01 to be idle."};
  char text[96];
  for (int i = 0; i < 5; i++) {
    queue_pill(text, sizeof(text), st.items[i], r);
    TEST_ASSERT_EQUAL_STRING(pills[i], text);
    queue_note(text, sizeof(text), st.items[i]);
    TEST_ASSERT_EQUAL_STRING(notes[i], text);
  }
  r.printers[0].pill = PrinterPill::Idle; // not taken up yet: the progress is the last print's
  queue_pill(text, sizeof(text), st.items[0], r);
  TEST_ASSERT_EQUAL_STRING("Printing", text);
  queue_row_line(text, sizeof(text), st.items[2]);
  TEST_ASSERT_EQUAL_STRING("Any P1S \xC2\xB7 48m", text);
  queue_row_line(text, sizeof(text), st.items[4]); // no print time known
  TEST_ASSERT_EQUAL_STRING("dundeez01", text);
  queue_where(text, sizeof(text), st.items[3], true);
  TEST_ASSERT_EQUAL_STRING("dundeez04 \xC2\xB7 P1S", text);
  queue_counts(text, sizeof(text), st.info);
  TEST_ASSERT_EQUAL_STRING("5 jobs \xC2\xB7 1 staged \xC2\xB7 1 scheduled", text);
  queue_hint(text, sizeof(text), st.info);
  TEST_ASSERT_EQUAL_STRING("4 jobs waiting", text);

  QueueInfo none;
  none.state = QueueState::Ready;
  queue_counts(text, sizeof(text), none);
  TEST_ASSERT_EQUAL_STRING("Nothing waiting", text);
  queue_hint(text, sizeof(text), none);
  TEST_ASSERT_EQUAL_STRING("Empty", text);
  none.state = QueueState::Failed;
  none.code = 403;
  queue_problem(text, sizeof(text), none);
  TEST_ASSERT_EQUAL_STRING("The API key may not read the queue.", text);
}

void run_queue_tests()
{
  RUN_TEST(test_whole_queue_is_sorted_and_counted);
  RUN_TEST(test_whole_queue_keeps_the_first_jobs_of_too_many);
  RUN_TEST(test_queue_times);
  RUN_TEST(test_queue_move_renumbers_the_pending_jobs);
  RUN_TEST(test_queue_commands_need_the_job_as_shown);
  RUN_TEST(test_queue_requests);
  RUN_TEST(test_queue_read_forgives_a_miss);
  RUN_TEST(test_queue_words);
}

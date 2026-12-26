// What is read in each round: the fleet, or one printer.
#include "support.h"
#include "tests.h"

#include <string>
#include <vector>

#include "bambuddy/poll_session.h"

static std::vector<std::string> steps; // the requests, and "(queue read)" when that was reported
static bool listFails = false;

static int session_fetch(const char *path, JsonDocument &doc, const JsonDocument &filter, void *)
{
  steps.push_back(path);
  const std::string p = path;
  if (p == "/api/v1/printers/") {
    if (listFails) return 503;
    deserializeJson(doc, R"([{"id": 4, "name": "A1", "model": "A1"}])", DeserializationOption::Filter(filter));
    return 200;
  }
  if (p.find("/queue/") != std::string::npos) {
    deserializeJson(doc, "[]", DeserializationOption::Filter(filter));
    return 200;
  }
  deserializeJson(doc, STATUS_FINISHED, DeserializationOption::Filter(filter));
  return 200;
}

static void queue_read() { steps.push_back("(queue read)"); }

static void round_of(PollSession &p, Snapshot &s, bool listed = false)
{
  static QueueStore q;
  steps.clear();
  session_poll(p, s, q, session_fetch, nullptr, QUEUE_NOW, queue_read, listed);
}

static void expect_steps(std::vector<std::string> expected)
{
  TEST_ASSERT_EQUAL_size_t(expected.size(), steps.size());
  for (size_t i = 0; i < expected.size(); i++) TEST_ASSERT_EQUAL_STRING(expected[i].c_str(), steps[i].c_str());
}

static void test_session_fleet_reads_the_queue_then_the_printers()
{
  PollSession p;
  Snapshot s;
  listFails = false;
  session_watch_fleet(p, true);
  round_of(p, s);
  TEST_ASSERT_EQUAL_size_t(4, steps.size());
  TEST_ASSERT_TRUE(steps[0].find("/api/v1/queue/") == 0);
  TEST_ASSERT_EQUAL_STRING("(queue read)", steps[1].c_str()); // shown before the printers are asked
  TEST_ASSERT_EQUAL_STRING("/api/v1/printers/", steps[2].c_str());
  TEST_ASSERT_EQUAL_STRING("/api/v1/printers/4/status", steps[3].c_str());
  TEST_ASSERT_EQUAL_UINT32(0, s.seq); // no printer is being read

  round_of(p, s, true); // the list has just been read
  TEST_ASSERT_EQUAL_size_t(2, steps.size());

  session_watch_fleet(p, false); // the printer list and Assign don't show the queue
  round_of(p, s);
  expect_steps({"/api/v1/printers/", "/api/v1/printers/4/status"});
}

static void test_session_another_printer_starts_empty()
{
  PollSession p;
  Snapshot s;
  p.poller.printerId = s.printerId = 1;
  p.poller.tasksStale = p.poller.settingsStale = p.poller.assignedStale = false;
  p.poller.tasksPolledAt = p.poller.settingsPolledAt = p.poller.assignedPolledAt = 500;
  p.poller.misses = 1;
  p.poller.workedOnId = 7;
  p.poller.answeredAt = 900;
  p.poller.refusedArchive = p.poller.refusedRun = 3;
  s.seq = 40;
  s.toastSeq = 5;
  snprintf(s.job, sizeof(s.job), "Benchy");
  session_watch_fleet(p, true);

  TEST_ASSERT_TRUE(session_select(p, s, 4));
  TEST_ASSERT_FALSE(p.fleet);
  TEST_ASSERT_EQUAL_INT(4, p.poller.printerId);
  TEST_ASSERT_EQUAL_INT(4, s.printerId);
  TEST_ASSERT_EQUAL_STRING("", s.job);
  TEST_ASSERT_EQUAL_UINT32(0, s.seq);      // "not read yet"
  TEST_ASSERT_EQUAL_UINT32(5, s.toastSeq); // or an old result would be said again
  TEST_ASSERT_TRUE(p.poller.tasksStale && p.poller.settingsStale && p.poller.assignedStale);
  TEST_ASSERT_EQUAL_UINT32(0, p.poller.tasksPolledAt + p.poller.settingsPolledAt + p.poller.assignedPolledAt);
  TEST_ASSERT_EQUAL_UINT32(0, p.poller.answeredAt);
  TEST_ASSERT_EQUAL_INT(0, p.poller.misses + p.poller.workedOnId + p.poller.refusedArchive + p.poller.refusedRun);
}

static void test_session_same_printer_keeps_its_status()
{
  PollSession p;
  Snapshot s;
  p.poller.printerId = s.printerId = 4;
  p.poller.refusedArchive = 3;
  s.seq = 40;
  session_watch_fleet(p, true);
  TEST_ASSERT_FALSE(session_select(p, s, 4));
  TEST_ASSERT_FALSE(p.fleet);
  TEST_ASSERT_EQUAL_UINT32(40, s.seq);
  TEST_ASSERT_EQUAL_INT(3, p.poller.refusedArchive);

  session_watch_fleet(p, true);
  TEST_ASSERT_FALSE(session_select(p, s, 0)); // no printer: only the fleet is left
  TEST_ASSERT_FALSE(p.fleet);
  TEST_ASSERT_EQUAL_INT(4, p.poller.printerId);
  TEST_ASSERT_EQUAL_UINT32(40, s.seq);
}

static void test_session_one_printer_reads_the_names_once_a_minute()
{
  PollSession p;
  Snapshot s;
  listFails = false;
  now = 1000;
  session_read_roster(p, session_fetch, nullptr, true);
  session_select(p, s, 4);
  round_of(p, s);
  TEST_ASSERT_EQUAL_UINT32(1, s.seq);
  TEST_ASSERT_TRUE(steps.back() != "/api/v1/printers/");
  now = 1000 + ROSTER_NAMES_MS;
  round_of(p, s);
  TEST_ASSERT_EQUAL_STRING("/api/v1/printers/", steps.back().c_str()); // names only: no status of each
  round_of(p, s);
  TEST_ASSERT_TRUE(steps.back() != "/api/v1/printers/");

  // One that fails waits out the minute too.
  listFails = true;
  now += ROSTER_NAMES_MS;
  round_of(p, s);
  TEST_ASSERT_EQUAL_STRING("/api/v1/printers/", steps.back().c_str());
  round_of(p, s);
  TEST_ASSERT_TRUE(steps.back() != "/api/v1/printers/");
}

static void test_session_first_failed_list_counts_as_an_attempt()
{
  PollSession p;
  listFails = true;
  session_read_roster(p, session_fetch, nullptr, true);
  TEST_ASSERT_TRUE(p.roster.attempted);
  TEST_ASSERT_FALSE(p.roster.known);
  TEST_ASSERT_EQUAL_UINT32(1, p.roster.seq);
  session_read_roster(p, session_fetch, nullptr, true);
  TEST_ASSERT_EQUAL_UINT32(1, p.roster.seq); // nothing new to show
  listFails = false;
  session_read_roster(p, session_fetch, nullptr, true);
  TEST_ASSERT_TRUE(p.roster.known);
  TEST_ASSERT_EQUAL_UINT32(2, p.roster.seq);
  TEST_ASSERT_EQUAL_INT(1, p.roster.count);
}

void run_poll_session_tests()
{
  RUN_TEST(test_session_fleet_reads_the_queue_then_the_printers);
  RUN_TEST(test_session_another_printer_starts_empty);
  RUN_TEST(test_session_same_printer_keeps_its_status);
  RUN_TEST(test_session_one_printer_reads_the_names_once_a_minute);
  RUN_TEST(test_session_first_failed_list_counts_as_an_attempt);
}

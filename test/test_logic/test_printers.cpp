// The printer list.
#include "support.h"
#include "tests.h"

#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "bambuddy/parse.h"
#include "bambuddy/poller.h"
#include "ui/format.h"

static PrinterCard card_from(const char *json)
{
  PrinterCard card;
  snprintf(card.name, sizeof(card.name), "Kept");
  read(json, card_filter, [&](JsonDocument &d) { parse_printer_card(d, card); });
  return card;
}

static void test_printer_card_pills()
{
  PrinterCard c = card_from(R"({"connected": false, "state": "RUNNING", "subtask_name": "Ghost.3mf", "progress": 10})");
  TEST_ASSERT_EQUAL(int(PrinterPill::Offline), int(c.pill));
  TEST_ASSERT_EQUAL_STRING("Kept", c.name); // the status named nobody, so the list's name stays

  c = card_from(R"({"name": "X1C", "connected": true, "state": "RUNNING", "subtask_name": "Fidget_gears_plate_2.gcode.3mf", "progress": 42.9, "remaining_time": 83})");
  TEST_ASSERT_EQUAL(int(PrinterPill::Printing), int(c.pill));
  TEST_ASSERT_EQUAL_STRING("X1C", c.name);
  TEST_ASSERT_EQUAL_STRING("Fidget_gears_plate_2", c.job);
  TEST_ASSERT_EQUAL_INT(42, (int)c.progress);
  TEST_ASSERT_EQUAL_INT(83, c.remainingMin);

  c = card_from(R"({"connected": true, "state": "PREPARE", "subtask_name": "Heating"})");
  TEST_ASSERT_EQUAL(int(PrinterPill::Printing), int(c.pill));
  c = card_from(R"({"connected": true, "state": "SLICING", "current_print": "Soon.3mf"})");
  TEST_ASSERT_EQUAL(int(PrinterPill::Printing), int(c.pill));
  TEST_ASSERT_EQUAL_STRING("Soon", c.job);

  // Paused wins over an HMS error: the list has one pill, and the printer page stays on Paused too.
  c = card_from(R"({"connected": true, "state": "PAUSE", "progress": 64, "hms_errors": [
    {"full_code": "0700200000020001", "severity": 2, "description": "Nozzle clog"}]})");
  TEST_ASSERT_EQUAL(int(PrinterPill::Paused), int(c.pill));

  c = card_from(R"({"connected": true, "state": "FAILED", "subtask_name": "Bracket.3mf"})");
  TEST_ASSERT_EQUAL(int(PrinterPill::Error), int(c.pill));
  c = card_from(R"({"connected": true, "state": "IDLE", "hms_errors": [
    {"full_code": "0700200000020001", "severity": 2, "description": "Nozzle clog"}]})");
  TEST_ASSERT_EQUAL(int(PrinterPill::Error), int(c.pill));
  // A notice the printer page ignores is not an error here either.
  c = card_from(R"({"connected": true, "state": "IDLE", "hms_errors": [
    {"full_code": "0300960000030001", "severity": 3, "description": "The top cover is open.", "actions": []}]})");
  TEST_ASSERT_EQUAL(int(PrinterPill::Idle), int(c.pill));
  TEST_ASSERT_EQUAL_STRING("", c.job);
}

struct RosterFake {
  std::vector<std::string> asked;
  std::string list;
  std::map<int, std::string> status;
  std::map<int, int> fail;
};

static int roster_fetch(const char *path, JsonDocument &doc, const JsonDocument &filter, void *ctx)
{
  RosterFake &b = *(RosterFake *)ctx;
  b.asked.push_back(path);
  std::string p = path;
  const char *json = "[]";
  if (p.find("/status") != std::string::npos) {
    int id = 0;
    sscanf(p.c_str(), "/api/v1/printers/%d/status", &id);
    if (b.fail.count(id)) return b.fail[id];
    json = b.status.count(id) ? b.status[id].c_str() : R"({"connected": false})";
  } else {
    json = b.list.c_str();
  }
  deserializeJson(doc, json, DeserializationOption::Filter(filter));
  return 200;
}

static void test_roster_reads_each_printer_and_stops_at_sixteen()
{
  RosterFake b;
  b.list = "[";
  for (int i = 1; i <= 17; i++) {
    if (i > 1) b.list += ",";
    b.list += "{\"id\":" + std::to_string(i) + ",\"name\":\"P" + std::to_string(i) + "\"}";
    b.status[i] = i == 1 ? R"({"name":"P1","connected":true,"state":"RUNNING","subtask_name":"A.3mf","progress":10,"remaining_time":5})"
                : i == 2 ? R"({"connected":true,"state":"PAUSE","progress":20})"
                : i == 3 ? R"({"connected":true,"state":"IDLE","hms_errors":[{"full_code":"0700200000020001","severity":2,"description":"Clog"}]})"
                         : R"({"connected":true,"state":"IDLE"})";
  }
  b.list += "]";
  b.fail[4] = 500;
  Roster r;
  TEST_ASSERT_TRUE(poll_roster(r, roster_fetch, &b, true));
  TEST_ASSERT_EQUAL_INT(16, r.count); // the 17th is past the cap and is not asked about
  TEST_ASSERT_EQUAL_INT(1, r.printers[0].id);
  TEST_ASSERT_EQUAL_STRING("P1", r.printers[0].name);
  TEST_ASSERT_EQUAL(int(PrinterPill::Printing), int(r.printers[0].pill));
  TEST_ASSERT_EQUAL(int(PrinterPill::Paused), int(r.printers[1].pill));
  TEST_ASSERT_EQUAL(int(PrinterPill::Error), int(r.printers[2].pill));
  TEST_ASSERT_EQUAL(int(PrinterPill::Offline), int(r.printers[3].pill)); // its status failed
  TEST_ASSERT_EQUAL_STRING("P4", r.printers[3].name);
  TEST_ASSERT_EQUAL_INT(1, r.printing);
  TEST_ASSERT_EQUAL_INT(1, r.errors);
  TEST_ASSERT_EQUAL_INT(15, r.connected); // everyone but the one whose status failed
  int statuses = 0;
  for (auto &a : b.asked) statuses += a.find("/status") != std::string::npos;
  TEST_ASSERT_EQUAL_INT(16, statuses);
  TEST_ASSERT_EQUAL_STRING("/api/v1/printers/", b.asked[0].c_str());

  // A later look at who exists does not read status again, and keeps the progress it had.
  b.asked.clear();
  b.status[1] = R"({"connected":true,"state":"IDLE"})";
  TEST_ASSERT_TRUE(poll_roster(r, roster_fetch, &b, false));
  TEST_ASSERT_EQUAL_size_t(1, b.asked.size());
  TEST_ASSERT_EQUAL(int(PrinterPill::Printing), int(r.printers[0].pill));
  TEST_ASSERT_EQUAL_INT(10, (int)r.printers[0].progress);
}

static int fail_list(const char *, JsonDocument &, const JsonDocument &, void *) { return 503; }

static void test_roster_keeps_what_it_had_when_the_list_fails()
{
  Roster r;
  r.known = true;
  r.count = 1;
  r.printers[0].id = 7;
  r.printers[0].pill = PrinterPill::Printing;
  TEST_ASSERT_FALSE(poll_roster(r, fail_list, nullptr, true));
  TEST_ASSERT_TRUE(r.known);
  TEST_ASSERT_EQUAL_INT(1, r.count);
  TEST_ASSERT_EQUAL_INT(7, r.printers[0].id);
  TEST_ASSERT_EQUAL(int(PrinterPill::Printing), int(r.printers[0].pill));
}

static void test_roster_keeps_the_model()
{
  RosterFake b;
  b.list = R"([{"id":1,"name":"X1C","model":"Bambu Lab X1 Carbon"},{"id":2,"name":"A1","model":null},{"id":3,"name":"P1S"}])";
  b.status[1] = R"({"connected":true,"state":"RUNNING","progress":42})";
  b.status[2] = R"({"connected":true,"state":"IDLE"})";
  b.status[3] = R"({"connected":true,"state":"IDLE"})";
  Roster r;
  TEST_ASSERT_TRUE(poll_roster(r, roster_fetch, &b, true));
  TEST_ASSERT_EQUAL_STRING("Bambu Lab X1 Carbon", r.printers[0].model);
  TEST_ASSERT_EQUAL_STRING("", r.printers[1].model); // null
  TEST_ASSERT_EQUAL_STRING("", r.printers[2].model); // absent

  b.list = R"([{"id":1,"name":"X1C","model":"Bambu Lab X1C"},{"id":2,"name":"A1","model":"Bambu Lab A1"},{"id":3,"name":"P1S"}])";
  TEST_ASSERT_TRUE(poll_roster(r, roster_fetch, &b, false));
  TEST_ASSERT_EQUAL_STRING("Bambu Lab X1C", r.printers[0].model);
  TEST_ASSERT_EQUAL(int(PrinterPill::Printing), int(r.printers[0].pill)); // status was not read again
  TEST_ASSERT_EQUAL_INT(42, (int)r.printers[0].progress);
  TEST_ASSERT_EQUAL_STRING("Bambu Lab A1", r.printers[1].model);
  TEST_ASSERT_EQUAL_STRING("", r.printers[2].model);
}

static void test_printer_list_pages()
{
  PrinterWindow none = printer_window(0, 0);
  TEST_ASSERT_EQUAL_INT(1, none.pages);
  TEST_ASSERT_EQUAL_INT(0, none.count);
  TEST_ASSERT_FALSE(none.up);
  TEST_ASSERT_FALSE(none.down);

  PrinterWindow one = printer_window(4, 3); // a page past the end clamps, and there is nowhere to go
  TEST_ASSERT_EQUAL_INT(0, one.page);
  TEST_ASSERT_EQUAL_INT(1, one.pages);
  TEST_ASSERT_EQUAL_INT(4, one.count);
  TEST_ASSERT_FALSE(one.up);
  TEST_ASSERT_FALSE(one.down);

  PrinterWindow first = printer_window(6, 0);
  TEST_ASSERT_EQUAL_INT(2, first.pages);
  TEST_ASSERT_EQUAL_INT(0, first.first);
  TEST_ASSERT_EQUAL_INT(4, first.count);
  TEST_ASSERT_FALSE(first.up);
  TEST_ASSERT_TRUE(first.down);

  PrinterWindow second = printer_window(6, 1);
  TEST_ASSERT_EQUAL_INT(1, second.page);
  TEST_ASSERT_EQUAL_INT(4, second.first);
  TEST_ASSERT_EQUAL_INT(2, second.count);
  TEST_ASSERT_TRUE(second.up);
  TEST_ASSERT_FALSE(second.down);
}

void run_printers_tests()
{
  RUN_TEST(test_printer_card_pills);
  RUN_TEST(test_roster_reads_each_printer_and_stops_at_sixteen);
  RUN_TEST(test_roster_keeps_what_it_had_when_the_list_fails);
  RUN_TEST(test_roster_keeps_the_model);
  RUN_TEST(test_printer_list_pages);
}

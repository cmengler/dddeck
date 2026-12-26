// What the panel asks of Bambuddy, and what it makes of the reply.
#include "support.h"
#include "tests.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "bambuddy/api.h"
#include "bambuddy/command_rules.h"

static void test_requests_match_bambuddy_api()
{
  expect_request({Command::Pause, 0, 0}, "POST", "/api/v1/printers/3/print/pause", "");
  expect_request({Command::Resume, 0, 0}, "POST", "/api/v1/printers/3/print/resume", "");
  expect_request({Command::Stop, 0, 0}, "POST", "/api/v1/printers/3/print/stop", "");
  expect_request({Command::ClearPlate, 0, 0}, "POST", "/api/v1/printers/3/clear-plate", "");
  expect_request({Command::ClearErrors, 0, 0}, "POST", "/api/v1/printers/3/hms/clear", "");
  expect_request({Command::ResumeQueue, 0, 0}, "POST", "/api/v1/queue/printer/3/resume", "");
  expect_request({Command::StartNext, 42, 0}, "POST", "/api/v1/queue/42/start", "");
  expect_request({Command::VerdictGood, 15, 26}, "PATCH", "/api/v1/archives/15",
                 R"({"user_verdict":"good","user_verdict_source":"api","run_id":26})");
  expect_request({Command::VerdictReject, 15, 26}, "PATCH", "/api/v1/archives/15",
                 R"({"user_verdict":"reject","user_verdict_source":"api","run_id":26})");
  expect_request({Command::PerformTask, 7, 0}, "POST", "/api/v1/maintenance/items/7/perform", "{}");
}

static void test_requests_need_an_id()
{
  Request r;
  TEST_ASSERT_FALSE(command_request({Command::VerdictReject, 15, 0}, 3, r));
  TEST_ASSERT_FALSE(command_request({Command::StartNext, 0, 0}, 3, r));
  TEST_ASSERT_FALSE(command_request({Command::VerdictGood, 0, 26}, 3, r));
  TEST_ASSERT_FALSE(command_request({Command::PerformTask, 0, 0}, 3, r));
}

static void test_command_results_are_plain()
{
  char out[40];
  TEST_ASSERT_TRUE(command_result({Command::StartNext, 42, 0}, 200, out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING("Start requested", out);
  TEST_ASSERT_FALSE(command_result({Command::StartNext, 42, 0}, 409, out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING("Start refused; check Bambuddy", out);
  command_result({Command::Pause, 0, 0}, 409, out, sizeof(out));
  TEST_ASSERT_EQUAL_STRING("The printer isn't ready for that", out); // no bare status codes
  TEST_ASSERT_FALSE(command_result({Command::Pause, 0, 0}, ERR_NO_WIFI, out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING("WiFi is down", out);
  command_result({Command::Pause, 0, 0}, -11, out, sizeof(out));
  TEST_ASSERT_EQUAL_STRING("No answer from Bambuddy", out);
  TEST_ASSERT_TRUE(command_result({Command::PerformTask, 7, 0}, 204, out, sizeof(out)));
}

// "Not allowed" names the permission to tick in Bambuddy, for every command.
static void test_refused_command_names_the_permission()
{
  char out[40];
  const struct {
    Command cmd;
    const char *text;
  } cases[] = {
      {Command::Pause, "Access denied (Control Printer)"},      {Command::Stop, "Access denied (Control Printer)"},
      {Command::ClearPlate, "Access denied (Control Printer)"}, {Command::ClearErrors, "Access denied (Control Printer)"},
      {Command::StartNext, "Access denied (Manage Queue)"},     {Command::ResumeQueue, "Access denied (Manage Queue)"},
      {Command::VerdictGood, "Access denied (Manage Archives)"}, {Command::PerformTask, "Access denied (Manage Maintenance)"},
  };
  for (const auto &c : cases) {
    command_result({c.cmd, 1, 0}, 403, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING(c.text, out);
    TEST_ASSERT_TRUE(strlen(out) < sizeof(Snapshot().toast)); // fits the Snapshot's field whole
  }
}

static void test_offline_text_names_the_cause()
{
  char out[160];
  describe_offline(404, 7, out, sizeof(out));
  TEST_ASSERT_NOT_NULL(strstr(out, "printer with id 7"));
  TEST_ASSERT_NOT_NULL(strstr(out, "limited")); // Bambuddy says 404 for a printer outside the key's list
  describe_offline(403, 7, out, sizeof(out));
  TEST_ASSERT_NOT_NULL(strstr(out, "Read Status"));
  TEST_ASSERT_TRUE(strlen(out) < sizeof(out) - 1);
  describe_offline(ERR_HTTPS, 7, out, sizeof(out));
  TEST_ASSERT_NOT_NULL(strstr(out, "http://"));
  describe_offline(-1, 7, out, sizeof(out));
  TEST_ASSERT_NULL(strstr(out, "-1")); // no bare error numbers for the common cases
}

static void test_urls_are_cleaned_up()
{
  struct {
    const char *in, *out;
  } cases[] = {
      {"  http://10.0.0.5:3700/  ", "http://10.0.0.5:3700"},
      {"10.0.0.5:3700", "http://10.0.0.5:3700"},
      {"http://host:3700/api/v1/", "http://host:3700"},
      {"https://host", "https://host"},
      {"Http://Host:3700", "http://Host:3700"}, // a phone capitalises the first letter
      {"HTTPS://host/", "https://host"},
      {"", ""},
  };
  for (auto &c : cases) {
    char url[128];
    snprintf(url, sizeof(url), "%s", c.in);
    normalize_url(url, sizeof(url));
    TEST_ASSERT_EQUAL_STRING(c.out, url);
  }
}

static void test_command_requires_fresh_matching_records()
{
  Snapshot s = idle_printer();
  s.nextId = 42;
  s.nextAssigned = s.nextManual = true;
  Job start = {Command::StartNext, 42, 0};
  TEST_ASSERT_EQUAL_INT(1, command_target(start, s).printer);
  s.httpCode = -11;
  TEST_ASSERT_EQUAL_INT(0, command_target(start, s).printer);
  s.httpCode = 200;
  s.nextId++;
  TEST_ASSERT_EQUAL_INT(0, command_target(start, s).printer);
  strcpy(s.state, "RUNNING");
  Job stop = {Command::Stop, 0, 0};
  s.currentArchive = 8;
  CommandTarget first = command_target(stop, s);
  ++s.currentArchive;
  TEST_ASSERT_FALSE(first == command_target(stop, s));
  strcpy(s.state, "FINISH");
  s.awaitingPlateClear = true;
  Job clear = {Command::ClearPlate, 0, 0};
  first = command_target(clear, s);
  ++s.nextId;
  TEST_ASSERT_FALSE(first == command_target(clear, s));
  s.queueKnown = false;
  TEST_ASSERT_EQUAL_INT(0, command_target(clear, s).printer);
  s.requirePlateClear = s.settingsKnown = false;
  s.nextId = start.arg;
  TEST_ASSERT_EQUAL_INT(0, command_target(start, s).printer);
}

static void test_response_budget_is_reusable()
{
  ResponseDocument response;
  std::string large(50000, 'x');
  response["value"] = large;
  TEST_ASSERT_TRUE(response.overflowed());
  response.clear();
  TEST_ASSERT_FALSE(deserializeJson(response, "{\"connected\":true}"));
  TEST_ASSERT_TRUE(response["connected"].as<bool>());
}

static void test_command_reply_details()
{
  char out[48];
  CommandReply reply;
  strcpy(reply.conflict, "unmatched_filament");
  command_result({Command::StartNext, 2, 0}, 409, out, sizeof(out), reply);
  TEST_ASSERT_EQUAL_STRING("No matching filament loaded", out);
  reply.configurationPending = true;
  command_result({Command::AssignSpool, 1, 0}, 201, out, sizeof(out), reply);
  TEST_ASSERT_EQUAL_STRING("Assigned; tray setup pending", out);
  reply.noQueueChanges = true;
  command_result({Command::ResumeQueue, 0, 0}, 200, out, sizeof(out), reply);
  TEST_ASSERT_EQUAL_STRING("No held jobs to restore", out);
}

void run_requests_tests()
{
  RUN_TEST(test_requests_match_bambuddy_api);
  RUN_TEST(test_requests_need_an_id);
  RUN_TEST(test_command_results_are_plain);
  RUN_TEST(test_refused_command_names_the_permission);
  RUN_TEST(test_offline_text_names_the_cause);
  RUN_TEST(test_urls_are_cleaned_up);
  RUN_TEST(test_command_requires_fresh_matching_records);
  RUN_TEST(test_command_reply_details);
  RUN_TEST(test_response_budget_is_reusable);
}

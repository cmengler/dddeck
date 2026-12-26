// Bambuddy's answers, read into what the panel keeps.
#include "support.h"
#include "tests.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "bambuddy/parse.h"
#include "bambuddy/text.h"

static void test_status_finished()
{
  Snapshot s;
  read(STATUS_FINISHED, status_filter, [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_TRUE(s.connected);
  TEST_ASSERT_EQUAL_STRING("X1C", s.name);
  TEST_ASSERT_EQUAL_STRING("FINISH", s.state);
  TEST_ASSERT_EQUAL_STRING("Spool_plate_1", s.job); // extension dropped
  TEST_ASSERT_EQUAL_INT(203, s.totalLayers);
  TEST_ASSERT_EQUAL_FLOAT(30.4f, s.nozzle);
  TEST_ASSERT_TRUE(s.awaitingPlateClear);
  TEST_ASSERT_EQUAL_INT(0, s.errorCount);
  TEST_ASSERT_EQUAL_STRING("", s.stage); // null becomes empty, not a crash
}

static void test_status_error_and_fallbacks()
{
  const char *json = R"({
    "name": "P1S", "connected": true, "state": "PAUSE", "subtask_name": null,
    "current_print": "Gears.3mf", "progress": 42.4, "remaining_time": 83,
    "hms_errors": [{"code": "0x700", "full_code": "0700200000020001", "severity": 1, "description": null,
                    "actions": ["retry"]},
                   {"code": "0x701", "full_code": "0701200000020001", "severity": 2, "description": "Second"}]
  })";
  Snapshot s;
  read(json, status_filter, [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_STRING("Gears", s.job);                // falls back to current_print
  TEST_ASSERT_EQUAL_INT(83, s.remainingMin);
  TEST_ASSERT_EQUAL_INT(2, s.errorCount);
  TEST_ASSERT_EQUAL_STRING("0700200000020001", s.errors[0]); // no description: show the code
  TEST_ASSERT_EQUAL_STRING("Second", s.errors[1]);           // the next one can be read too
  TEST_ASSERT_FALSE(s.awaitingPlateClear);
}

// Bambuddy's own printer card leaves these out (filterKnownHMSErrors); so must the panel, or it
// shows "Error" on a printer that has none.
static void test_notices_and_unknown_codes_are_not_errors()
{
  const char *json = R"({"connected": true, "state": "RUNNING", "hms_errors": [
    {"full_code": "0300960000030001", "severity": 3, "description": "The top cover is open.", "actions": []},
    {"full_code": "0C00001B", "severity": 3, "description": null},
    {"full_code": "0500400000020001", "severity": 0, "description": "Invalid level"}
  ]})";
  Snapshot s;
  read(json, status_filter, [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_INT(0, s.errorCount);
  TEST_ASSERT_EQUAL_STRING("", s.errors[0]);

  // A prompt from print_error (8 characters) at the same level counts, and is the one shown
  // although a notice comes first. So does a fault from a Bambuddy that sends no severity.
  json = R"({"connected": true, "state": "PAUSE", "hms_errors": [
    {"full_code": "0300960000030001", "severity": 3, "description": "The top cover is open."},
    {"full_code": "0C008001", "severity": 3, "description": "Unable to start drying."},
    {"full_code": "0700200000020001", "description": "Old server"}
  ]})";
  read(json, status_filter, [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_INT(2, s.errorCount);
  TEST_ASSERT_EQUAL_STRING("Unable to start drying.", s.errors[0]);
}

static void test_long_file_names_lose_the_extension_first()
{
  // Short enough to fit without its extension, too long to fit with it: nothing of
  // ".gcode.3mf" may be left at the end.
  std::string base(58, 'a');
  std::string doc = R"({"connected": true, "state": "RUNNING", "subtask_name": ")" + base + R"(.gcode.3mf"})";
  const char *json = doc.c_str();
  Snapshot s;
  read(json, status_filter, [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_STRING(base.c_str(), s.job);
  json = R"({"connected": true, "state": "RUNNING", "subtask_name": "Grüße.gcode"})";
  read(json, status_filter, [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_STRING("Grusse", s.job);
}

static void test_long_names_are_cut_not_overrun()
{
  const char *json = R"({"name": "A printer with a very long name indeed", "connected": true, "state": "IDLE",
    "subtask_name": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"})";
  Snapshot s;
  read(json, status_filter, [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_size_t(sizeof(s.name) - 1, strlen(s.name));
  TEST_ASSERT_EQUAL_size_t(sizeof(s.job) - 1, strlen(s.job));
}

static void test_status_odd_numbers_are_tamed()
{
  // A float where an integer is expected, values out of range, and strings where numbers go.
  const char *json = R"({"connected": true, "state": "RUNNING", "progress": 150, "remaining_time": 83.7,
    "layer_num": "12", "total_layers": -5, "temperatures": {"nozzle": 1e30, "bed": null}})";
  Snapshot s;
  read(json, status_filter, [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_FLOAT(100, s.progress);
  TEST_ASSERT_EQUAL_INT(83, s.remainingMin);
  TEST_ASSERT_EQUAL_INT(0, s.layer);
  TEST_ASSERT_EQUAL_INT(0, s.totalLayers);
  TEST_ASSERT_EQUAL_FLOAT(1000, s.nozzle);
  TEST_ASSERT_EQUAL_FLOAT(0, s.bed);
}

// One number for the screen. The shape of `temperatures` says which rule applies:
// a lone nozzle (a single tool, or an H3C whose mounted hotend Bambuddy already
// stored there), a dual-nozzle Bambu (left in `nozzle`, right in `nozzle_2`), or
// a Printbuddy tool index once `nozzle_3` or `nozzle_4` is present.
static void test_the_shown_nozzle_is_the_one_in_use()
{
  Snapshot s;
  read(R"({"connected": true, "active_extruder": 0, "temperatures": {"nozzle": 31.7}})", status_filter,
       [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_FLOAT(31.7f, s.nozzle);

  read(R"({"connected": true, "active_extruder": 0, "temperatures": {"nozzle": 240, "nozzle_2": 210}})",
       status_filter, [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_FLOAT(210, s.nozzle);
  read(R"({"connected": true, "active_extruder": 1, "temperatures": {"nozzle": 240, "nozzle_2": 210}})",
       status_filter, [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_FLOAT(240, s.nozzle);
  read(R"({"connected": true, "temperatures": {"nozzle": 240, "nozzle_2": 210}})", status_filter,
       [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_FLOAT(210, s.nozzle);

  const char *four = R"({"connected": true, "active_extruder": %d,
    "temperatures": {"nozzle": 71, "nozzle_2": 120, "nozzle_3": 97, "nozzle_4": 220}})";
  char json[192];
  snprintf(json, sizeof(json), four, 3);
  read(json, status_filter, [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_FLOAT(220, s.nozzle);
  snprintf(json, sizeof(json), four, 0);
  read(json, status_filter, [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_FLOAT(71, s.nozzle);
  snprintf(json, sizeof(json), four, -1);
  read(json, status_filter, [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_FLOAT(71, s.nozzle);
}

static void test_text_becomes_ascii()
{
  char out[64];
  copy_ascii(out, sizeof(out), "Drachen f\xC3\xBCr J\xC3\xBCrgen \xC3\x98\x34\x30 Stra\xC3\x9F" "e");
  TEST_ASSERT_EQUAL_STRING("Drachen fur Jurgen O40 Strasse", out);
  copy_ascii(out, sizeof(out), "\xE6\x89\x93\xE5\x8D\xB0 \xE2\x80\x9Cok\xE2\x80\x9D \xE2\x80\x93 x"); // CJK, quotes, dash
  TEST_ASSERT_EQUAL_STRING("?? \"ok\" - x", out);
  copy_ascii(out, sizeof(out), "tab\there\xC3"); // a control character, and a cut-off sequence
  TEST_ASSERT_EQUAL_STRING("tab here?", out);
  copy_ascii(out, sizeof(out), nullptr);
  TEST_ASSERT_EQUAL_STRING("", out);
}

static void test_text_is_cut_on_whole_characters()
{
  char out[6];
  copy_ascii(out, sizeof(out), "abcd\xC3\x9F"); // the sharp s becomes "ss", which doesn't fit whole
  TEST_ASSERT_EQUAL_STRING("abcd", out);
  copy_ascii(out, sizeof(out), "abcdefgh");
  TEST_ASSERT_EQUAL_STRING("abcde", out);
}

static void test_queue_picks_lowest_position()
{
  const char *json = R"([
    {"id": 7, "position": 3, "status": "pending", "printer_id": 1, "manual_start": false, "library_file_name": "Later.gcode.3mf", "print_time_seconds": 600},
    {"id": 9, "position": 1, "status": "pending", "printer_id": 1, "manual_start": true, "library_file_name": null, "archive_name": "First", "print_time_seconds": 11520},
    {"id": 8, "position": 2, "status": "pending", "printer_id": 1, "manual_start": false, "library_file_name": "Middle.3mf"}
  ])";
  Snapshot s;
  read(json, queue_filter, [&](JsonDocument &d) { parse_queue(d, 1, s); });
  TEST_ASSERT_EQUAL_INT(3, s.queued);
  TEST_ASSERT_EQUAL_INT(9, s.nextId);
  TEST_ASSERT_TRUE(s.nextManual);
  TEST_ASSERT_TRUE(s.nextAssigned);
  TEST_ASSERT_EQUAL_STRING("First", s.nextName); // falls back to the archive name
  TEST_ASSERT_EQUAL_INT(11520, s.nextSeconds);
}

static void test_queue_lists_what_comes_after_and_why_it_waits()
{
  const char *json = R"([
    {"id": 5, "position": 9, "status": "pending", "printer_id": 1, "library_file_name": "Fourth.3mf", "print_time_seconds": 60},
    {"id": 7, "position": 3, "status": "pending", "printer_id": 1, "library_file_name": "Third.gcode.3mf", "print_time_seconds": 600},
    {"id": 9, "position": 1, "status": "pending", "printer_id": 1, "library_file_name": "First.3mf", "print_time_seconds": 120,
     "waiting_reason": "Waiting for filament: PETG black", "filament_short": true, "created_by_username": "anna"},
    {"id": 8, "position": 2, "status": "pending", "printer_id": 1, "library_file_name": "Second.3mf", "print_time_seconds": 300},
    {"id": 3, "position": 0, "status": "printing", "printer_id": 1, "library_file_name": "Now.3mf", "created_by_username": "J\u00fcrgen"},
    {"id": 2, "position": 0, "status": "printing", "printer_id": 4, "library_file_name": "Elsewhere.3mf", "created_by_username": "bob"}
  ])";
  Snapshot s;
  read(json, queue_filter, [&](JsonDocument &d) { parse_queue(d, 1, s); });
  TEST_ASSERT_EQUAL_INT(4, s.queued); // the one printing is not waiting
  TEST_ASSERT_EQUAL_INT(9, s.nextId);
  TEST_ASSERT_EQUAL_STRING("Waiting for filament: PETG black", s.nextWhy);
  TEST_ASSERT_EQUAL_STRING("anna", s.nextBy);
  TEST_ASSERT_EQUAL_INT(2, s.moreCount);
  TEST_ASSERT_EQUAL_STRING("Second", s.more[0].name);
  TEST_ASSERT_EQUAL_INT(300, s.more[0].seconds);
  TEST_ASSERT_EQUAL_STRING("Third", s.more[1].name);
  TEST_ASSERT_EQUAL_STRING("Jurgen", s.jobBy); // this printer's print, not the other printer's
}

static void test_queue_says_filament_is_short_when_bambuddy_gives_no_words()
{
  const char *json = R"([{"id": 9, "position": 1, "status": "pending", "printer_id": 1, "library_file_name": "A.3mf",
                          "waiting_reason": null, "filament_short": true}])";
  Snapshot s;
  read(json, queue_filter, [&](JsonDocument &d) { parse_queue(d, 1, s); });
  TEST_ASSERT_EQUAL_STRING("Not enough filament loaded", s.nextWhy);
  TEST_ASSERT_EQUAL_STRING("", s.nextBy);
  TEST_ASSERT_EQUAL_INT(0, s.moreCount);
}

static void test_queue_empty_clears_previous()
{
  Snapshot s;
  s.nextId = 5;
  s.queued = 2;
  s.held = 3;
  strcpy(s.nextName, "old");
  strcpy(s.nextWhy, "old");
  strcpy(s.jobBy, "old");
  s.moreCount = 2;
  read("[]", queue_filter, [&](JsonDocument &d) { parse_queue(d, 1, s); });
  TEST_ASSERT_EQUAL_INT(0, s.queued);
  TEST_ASSERT_EQUAL_INT(0, s.held);
  TEST_ASSERT_EQUAL_INT(0, s.nextId);
  TEST_ASSERT_EQUAL_STRING("", s.nextName);
  TEST_ASSERT_EQUAL_STRING("", s.nextWhy);
  TEST_ASSERT_EQUAL_STRING("", s.jobBy);
  TEST_ASSERT_EQUAL_INT(0, s.moreCount);
}

static void test_queue_counts_held_and_any_model_items()
{
  const char *json = R"([
    {"id": 1, "position": 1, "status": "skipped", "printer_id": 1, "error_message": "Previous print failed or was aborted"},
    {"id": 2, "position": 2, "status": "skipped", "printer_id": 1, "error_message": "Filament mismatch"},
    {"id": 3, "position": 3, "status": "skipped", "printer_id": 1, "error_message": "Previous print failed or was aborted"},
    {"id": 4, "position": 4, "status": "pending", "printer_id": null, "manual_start": true, "archive_name": "Any X1C job"}
  ])";
  Snapshot s;
  read(json, queue_filter, [&](JsonDocument &d) { parse_queue(d, 1, s); });
  TEST_ASSERT_EQUAL_INT(2, s.held);    // only what "resume queue" puts back
  TEST_ASSERT_EQUAL_INT(1, s.queued);  // skipped items aren't queued
  TEST_ASSERT_EQUAL_INT(4, s.nextId);
  TEST_ASSERT_FALSE(s.nextAssigned);   // "any X1C": the panel must not start it on this printer
}

// One run of printer 1, with only what the panel reads.
static std::string last_run(const std::string &fields, const char *deleted = "[]")
{
  return R"({"items": [{"id": 26, "printer_id": 1, )" + fields + R"(}], "total": 1, "deleted_archive_ids": )" + deleted + "}";
}

static Snapshot last_print(const std::string &json, int printerId = 1)
{
  Snapshot s;
  read(json.c_str(), last_print_filter, [&](JsonDocument &d) { parse_last_print(d, printerId, s); });
  return s;
}

static void test_verdict_pending_only_when_asked_and_unanswered()
{
  Snapshot s = last_print(LAST_RUN);
  TEST_ASSERT_TRUE(s.lastPrintKnown);
  TEST_ASSERT_TRUE(s.verdictPending);
  TEST_ASSERT_EQUAL_INT(15, s.archiveId);
  TEST_ASSERT_EQUAL_INT(26, s.runId);

  s = last_print(last_run(R"("archive_id": 15, "status": "completed", "confirm_requested": true, "user_verdict": "good")"));
  TEST_ASSERT_FALSE(s.verdictPending);    // already answered
  TEST_ASSERT_EQUAL_INT(15, s.archiveId); // still the last print, for the plate
  TEST_ASSERT_EQUAL_INT(26, s.runId);

  s = last_print(last_run(R"("archive_id": 15, "status": "completed", "confirm_requested": false, "user_verdict": null)"));
  TEST_ASSERT_FALSE(s.verdictPending); // never asked

  // A run from before runs said whether they ask: Bambuddy falls back to the archive, the panel stays quiet.
  s = last_print(last_run(R"("archive_id": 15, "status": "completed", "confirm_requested": null, "user_verdict": null)"));
  TEST_ASSERT_FALSE(s.verdictPending);

  s = last_print(R"({"items": [], "total": 0, "deleted_archive_ids": []})");
  TEST_ASSERT_TRUE(s.lastPrintKnown); // the printer has not printed yet: known, and nothing to ask
  TEST_ASSERT_FALSE(s.verdictPending);
  TEST_ASSERT_EQUAL_INT(0, s.archiveId);
  TEST_ASSERT_EQUAL_INT(0, s.runId);
}

static void test_verdict_not_asked_for_failed_or_stopped_prints()
{
  // Bambuddy only asks about completed prints.
  for (const char *status : {"failed", "aborted", "cancelled", "stopped", "skipped", "printing"}) {
    std::string fields = R"("archive_id": 15, "confirm_requested": true, "user_verdict": null, "status": ")";
    TEST_ASSERT_FALSE_MESSAGE(last_print(last_run(fields + status + "\"")).verdictPending, status);
  }
}

// The answer goes to the archive (PATCH /archives/{id} with the run): without one there is no question.
static void test_verdict_not_asked_without_an_archive_to_answer_to()
{
  const std::string asked = R"("status": "completed", "confirm_requested": true, "user_verdict": null)";
  Snapshot s = last_print(last_run(R"("archive_id": null, )" + asked));
  TEST_ASSERT_TRUE(s.lastPrintKnown);
  TEST_ASSERT_FALSE(s.verdictPending);
  TEST_ASSERT_EQUAL_INT(0, s.archiveId);
  TEST_ASSERT_EQUAL_INT(26, s.runId);

  // Deleted archives keep their runs in the log; Bambuddy names them beside the list.
  s = last_print(last_run(R"("archive_id": 15, )" + asked, "[3, 15]"));
  TEST_ASSERT_FALSE(s.verdictPending);
  TEST_ASSERT_EQUAL_INT(0, s.archiveId);

  s = last_print(last_run(R"("archive_id": 15, )" + asked, "[3]"));
  TEST_ASSERT_TRUE(s.verdictPending);
}

// A Bambuddy that did not filter by printer must not have this panel ask about another printer's print.
static void test_verdict_not_asked_for_another_printers_run()
{
  Snapshot s = last_print(LAST_RUN, 2);
  TEST_ASSERT_TRUE(s.lastPrintKnown);
  TEST_ASSERT_FALSE(s.verdictPending);
  TEST_ASSERT_EQUAL_INT(0, s.archiveId);
  TEST_ASSERT_EQUAL_INT(0, s.runId);
}

// What the panel read until Bambuddy began retiring the archive's copies of a run's fields
// (GET /archives/last-per-printer), and an error body: neither is a last print.
static void test_last_print_unknown_from_anything_but_a_run_list()
{
  Snapshot s = last_print(R"([{"id": 15, "printer_id": 1, "run_id": 26, "status": "completed", "confirm_requested": true, "user_verdict": null}])");
  TEST_ASSERT_FALSE(s.lastPrintKnown);
  TEST_ASSERT_FALSE(s.verdictPending);
  s = last_print(R"({"detail": "Not Found"})");
  TEST_ASSERT_FALSE(s.lastPrintKnown);
  TEST_ASSERT_FALSE(s.verdictPending);
}

static void test_plate_clear_setting()
{
  Snapshot s;
  TEST_ASSERT_FALSE(s.requirePlateClear); // first read has not completed
  read(R"({"require_plate_clear": false, "currency": "EUR"})", settings_filter, [&](JsonDocument &d) { parse_settings(d, s); });
  TEST_ASSERT_FALSE(s.requirePlateClear);
  read(R"({"require_plate_clear": true})", settings_filter, [&](JsonDocument &d) { parse_settings(d, s); });
  TEST_ASSERT_TRUE(s.requirePlateClear);
  read(R"({"require_plate_clear": "true"})", settings_filter, [&](JsonDocument &d) { parse_settings(d, s); });
  TEST_ASSERT_TRUE(s.requirePlateClear);
  read(R"({})", settings_filter, [&](JsonDocument &d) { parse_settings(d, s); });
  TEST_ASSERT_FALSE(s.requirePlateClear); // Bambuddy's default
}

void run_parse_tests()
{
  RUN_TEST(test_status_finished);
  RUN_TEST(test_status_error_and_fallbacks);
  RUN_TEST(test_notices_and_unknown_codes_are_not_errors);
  RUN_TEST(test_long_file_names_lose_the_extension_first);
  RUN_TEST(test_long_names_are_cut_not_overrun);
  RUN_TEST(test_status_odd_numbers_are_tamed);
  RUN_TEST(test_the_shown_nozzle_is_the_one_in_use);
  RUN_TEST(test_text_becomes_ascii);
  RUN_TEST(test_text_is_cut_on_whole_characters);
  RUN_TEST(test_queue_picks_lowest_position);
  RUN_TEST(test_queue_lists_what_comes_after_and_why_it_waits);
  RUN_TEST(test_queue_says_filament_is_short_when_bambuddy_gives_no_words);
  RUN_TEST(test_queue_empty_clears_previous);
  RUN_TEST(test_queue_counts_held_and_any_model_items);
  RUN_TEST(test_verdict_pending_only_when_asked_and_unanswered);
  RUN_TEST(test_verdict_not_asked_for_failed_or_stopped_prints);
  RUN_TEST(test_verdict_not_asked_without_an_archive_to_answer_to);
  RUN_TEST(test_verdict_not_asked_for_another_printers_run);
  RUN_TEST(test_last_print_unknown_from_anything_but_a_run_list);
  RUN_TEST(test_plate_clear_setting);
}

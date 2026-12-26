// Editing a queued job.
#include "support.h"
#include "tests.h"

#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "bambuddy/api.h"
#include "bambuddy/print_queue.h"
#include "bambuddy/job_edit.h"
#include "features/queue/job_edit_steps.h"

// Answers from a table; an address not in it is a 404.
typedef std::map<std::string, std::string> Pages;

static int page_fetch(const char *path, JsonDocument &doc, const JsonDocument &filter, void *ctx)
{
  Pages &pages = *(Pages *)ctx;
  auto it = pages.find(path);
  if (it == pages.end()) return 404;
  return deserializeJson(doc, it->second, DeserializationOption::Filter(filter)) ? ERR_BAD_JSON : 200;
}

static Pages job_pages()
{
  return {
      {"/api/v1/queue/7", R"({"id":7,"status":"pending","printer_id":4,"target_model":null,"sliced_for_model":"P1S","archive_id":55,
        "library_file_id":9,"plate_id":2,"library_file_name":"Gears.gcode.3mf","ams_mapping":[-1,1,4],"manual_start":true,
        "estimated_cost":0.744,"require_previous_success":true,"filament_overrides":[
        {"slot_id":3,"type":"PLA","color":"#FF0000","color_name":"Red","tray_info_idx":"GFA01","force_color_match":true}]})"},
      {"/api/v1/archives/55/filament-requirements?plate_id=2", R"({"filaments":[
        {"slot_id":2,"type":"PLA","color":"#101010","used_grams":10.5,"tray_info_idx":"GFA00"},
        {"slot_id":3,"type":"PLA","color":"#00FF00","used_grams":3,"tray_info_idx":"GFA00"}]})"},
      {"/api/v1/settings/", R"({"currency":"AUD"})"},
      {"/api/v1/printers/4/status", R"({"connected":true,"ams":[{"id":0,"tray":[{"id":0,"tray_type":"PLA","tray_color":"FF0000FF","tray_info_idx":"GFA06"},
        {"id":1,"tray_type":"PLA","tray_color":"000000FF"},{"id":2,"tray_type":"PETG","tray_color":"FF0000FF"},{"id":3,"tray_type":"PLA","tray_color":"FF0000FF","exists":false}]},
        {"id":1,"tray":[{"id":0,"tray_type":"PLA","tray_color":"FF0000FF","tray_info_idx":"GFA01"}]},{"id":128,"tray":[{"id":0,"tray_type":"PLA","tray_color":"FFFFFFFF"}]}],
        "vt_tray":[{"id":254,"tray_type":"TPU"}]})"},
      {"/api/v1/inventory/assignments?printer_id=4", R"([{"printer_id":4,"ams_id":1,"tray_id":0,"spool_id":3,"spool":{"brand":"eSUN","color_name":"Red","label_weight":1000,"weight_used":400}}])"},
  };
}

static JobStore read_edit_job(Pages &pages)
{
  JobStore st;
  load_job(st, 7, page_fetch, &pages);
  return st;
}

static std::string body_of(const JobDraft &d, const JobDetail &j)
{
  static char body[JOB_BODY_SIZE];
  TEST_ASSERT_TRUE(draft_body(d, j, QUEUE_NOW, body, sizeof(body)));
  return body;
}

static void test_job_read_for_editing()
{
  Pages pages = job_pages();
  JobStore st = read_edit_job(pages);
  TEST_ASSERT_EQUAL_INT((int)QueueState::Ready, (int)st.state);
  const JobDetail &j = st.job;
  TEST_ASSERT_EQUAL_STRING("Gears", j.name);
  TEST_ASSERT_TRUE(j.filamentsKnown);
  TEST_ASSERT_EQUAL_INT(2, j.filamentCount);
  TEST_ASSERT_EQUAL_INT(1, j.filaments[0].tray);
  TEST_ASSERT_EQUAL_UINT32(0xFF0000, j.filaments[1].rgb); // as the job asks, not as sliced
  TEST_ASSERT_TRUE(j.filaments[1].exact && j.filaments[1].swapped && j.filaments[1].pinned);
  // Empty slots are left out; the numbering runs across the units.
  TEST_ASSERT_EQUAL_INT(6, st.trays.count);
  TEST_ASSERT_EQUAL_INT(4, st.trays.trays[3].id);
  TEST_ASSERT_EQUAL_INT(600, st.trays.trays[3].remainG);
  TEST_ASSERT_EQUAL_INT(128, st.trays.trays[4].id);
  TEST_ASSERT_EQUAL_INT(254, st.trays.trays[5].id);
  TEST_ASSERT_TRUE(st.trays.connected);
  // A printer that is off still has the slots Bambuddy last saw.
  std::string &status = pages["/api/v1/printers/4/status"];
  status.replace(status.find("true"), 4, "false");
  JobStore off = read_edit_job(pages);
  TEST_ASSERT_FALSE(off.trays.connected);
  TEST_ASSERT_EQUAL_INT(6, off.trays.count);
  char text[64];
  job_amount(text, sizeof(text), j);
  TEST_ASSERT_EQUAL_STRING("2 filaments \xC2\xB7 14 g \xC2\xB7 $0.74", text);
}

static void test_job_filaments_left_to_bambuddy()
{
  Pages pages = job_pages();
  pages["/api/v1/archives/55/filament-requirements?plate_id=2"] = R"({"filaments":[{"slot_id":1,"type":"PLA","color":"#101010","nozzle_id":1}]})";
  JobStore st = read_edit_job(pages); // a filament tied to one of two nozzles
  TEST_ASSERT_FALSE(st.job.filamentsKnown);
  JobDraft d;
  draft_begin(d, st.job, QUEUE_NOW);
  TEST_ASSERT_FALSE(draft_changed(d, st.job));
  d.printerId = 5;
  TEST_ASSERT_EQUAL_STRING(R"({"printer_id":5})", body_of(d, st.job).c_str());
}

static void test_job_unchanged_sends_nothing()
{
  Pages pages = job_pages();
  JobStore st = read_edit_job(pages);
  JobDraft d;
  draft_begin(d, st.job, QUEUE_NOW);
  draft_trays(d, st.job, st.trays);
  TEST_ASSERT_EQUAL_INT(4, d.tray[1]); // the saved slots
  TEST_ASSERT_FALSE(draft_changed(d, st.job));
  TEST_ASSERT_EQUAL_STRING("{}", body_of(d, st.job).c_str());
}

static void test_job_changed_elsewhere_is_not_overwritten()
{
  Pages pages = job_pages();
  JobStore st = read_edit_job(pages);
  TEST_ASSERT_EQUAL_INT(200, check_job(7, st.job.identity, page_fetch, &pages));
  std::string &job = pages["/api/v1/queue/7"];
  job.replace(job.find("[-1,1,4]"), 8, "[-1,0,4]");
  TEST_ASSERT_EQUAL_INT(ERR_STALE, check_job(7, st.job.identity, page_fetch, &pages));
  pages = job_pages();
  std::string &started = pages["/api/v1/queue/7"];
  started.replace(started.find("pending"), 7, "printing");
  TEST_ASSERT_EQUAL_INT(ERR_STALE, check_job(7, st.job.identity, page_fetch, &pages));
  pages.clear();
  TEST_ASSERT_EQUAL_INT(ERR_STALE, check_job(7, st.job.identity, page_fetch, &pages));
}

static void test_job_moves_between_printer_and_model()
{
  Pages pages = job_pages();
  JobStore st = read_edit_job(pages);
  JobDraft d;
  draft_begin(d, st.job, QUEUE_NOW);
  d.any = true;
  TEST_ASSERT_EQUAL_STRING(R"({"printer_id":null,"target_model":"P1S"})", body_of(d, st.job).c_str());

  // Another printer: its own slots are matched, never the old printer's numbers.
  d.any = false;
  d.printerId = 5;
  st.trays.printerId = 5;
  draft_trays(d, st.job, st.trays);
  TEST_ASSERT_EQUAL_STRING(R"({"printer_id":5,"ams_mapping":[-1,1,4]})", body_of(d, st.job).c_str());
  st.trays.count = 0;
  draft_trays(d, st.job, st.trays);
  TEST_ASSERT_EQUAL_STRING(R"({"printer_id":5,"ams_mapping":null})", body_of(d, st.job).c_str());

  st.job.printerId = 0;
  snprintf(st.job.target, sizeof(st.job.target), "P1S");
  TEST_ASSERT_EQUAL_STRING(R"({"printer_id":5,"target_model":null,"target_location":null,"ams_mapping":null})", body_of(d, st.job).c_str());
}

static void test_job_slots_that_fit()
{
  Pages pages = job_pages();
  JobStore st = read_edit_job(pages);
  const JobFilament &red = st.job.filaments[1];
  const JobTrays &t = st.trays;
  TEST_ASSERT_TRUE(tray_fits(red, *tray_by_id(t, 0), false));
  TEST_ASSERT_FALSE(tray_fits(red, *tray_by_id(t, 0), true)); // the colour, but another product
  TEST_ASSERT_TRUE(tray_fits(red, *tray_by_id(t, 4), true));
  TEST_ASSERT_FALSE(tray_fits(red, *tray_by_id(t, 2), false)); // PETG
  TEST_ASSERT_FALSE(tray_matches(red, *tray_by_id(t, 128)));
  JobDraft d;
  draft_begin(d, st.job, QUEUE_NOW);
  TEST_ASSERT_EQUAL_INT((int)SlotTrouble::None, (int)slot_trouble(d, st.job, t));
  d.tray[0] = 128;
  TEST_ASSERT_EQUAL_INT((int)SlotTrouble::Colour, (int)slot_trouble(d, st.job, t));
  d.tray[0] = 0;
  d.tray[1] = 0;
  TEST_ASSERT_EQUAL_INT((int)SlotTrouble::Colour, (int)slot_trouble(d, st.job, t));
  d.tray[1] = 3; // emptied
  TEST_ASSERT_EQUAL_INT((int)SlotTrouble::Missing, (int)slot_trouble(d, st.job, t));
  d.picked = true;
  draft_trays(d, st.job, t);
  TEST_ASSERT_EQUAL_INT(0, d.tray[0]);
  TEST_ASSERT_EQUAL_INT(-1, d.tray[1]);
}

static void test_job_exact_colour_keeps_the_other_overrides()
{
  Pages pages = job_pages();
  JobStore st = read_edit_job(pages);
  JobDraft d;
  draft_begin(d, st.job, QUEUE_NOW);
  d.exact[0] = true;
  TEST_ASSERT_EQUAL_STRING(R"({"filament_overrides":[{"slot_id":2,"type":"PLA","color":"#101010","force_color_match":true},)"
                           R"({"slot_id":3,"type":"PLA","color":"#FF0000","color_name":"Red","tray_info_idx":"GFA01","force_color_match":true}]})",
                           body_of(d, st.job).c_str());
  st.job.filaments[1].swapped = false;
  d.exact[0] = d.exact[1] = false;
  TEST_ASSERT_EQUAL_STRING(R"({"filament_overrides":null})", body_of(d, st.job).c_str());
}

static void test_job_when()
{
  Pages pages = job_pages();
  JobStore st = read_edit_job(pages);
  JobDraft d;
  draft_begin(d, st.job, QUEUE_NOW);
  d.when = JobWhen::Top; // staged: it is released, too
  TEST_ASSERT_TRUE(draft_changed(d, st.job));
  TEST_ASSERT_EQUAL_STRING(R"({"manual_start":false})", body_of(d, st.job).c_str());
  d.when = JobWhen::Later;
  draft_step(d, Stepper::Hours, 1);
  draft_step(d, Stepper::Minutes, -1);
  TEST_ASSERT_EQUAL_STRING(R"({"scheduled_time":"2026-12-24T21:13:00Z"})", body_of(d, st.job).c_str());
  char body[64];
  TEST_ASSERT_FALSE(draft_body(d, st.job, 0, body, sizeof(body))); // no clock to count from
  d.hours = d.minutes = 0;
  TEST_ASSERT_FALSE(job_can_go_on(JobStep::Schedule, d, st.trays));

  // A time already set stays to the second, unless the steppers are used.
  st.job.startsAt = QUEUE_NOW + 3 * 86400 + 61;
  draft_begin(d, st.job, QUEUE_NOW);
  TEST_ASSERT_EQUAL_INT((int)JobWhen::Later, (int)d.when);
  TEST_ASSERT_EQUAL_INT(3, d.days);
  TEST_ASSERT_EQUAL_INT(5, d.minutes);
  TEST_ASSERT_FALSE(draft_changed(d, st.job));
  d.when = JobWhen::Place;
  TEST_ASSERT_EQUAL_STRING(R"({"scheduled_time":null})", body_of(d, st.job).c_str());
}

static void test_job_models_that_can_run_it()
{
  JobDetail j;
  snprintf(j.sliced, sizeof(j.sliced), "P1S");
  TEST_ASSERT_TRUE(job_model_fits(j, "P1S"));
  TEST_ASSERT_TRUE(job_model_fits(j, "X1C"));
  TEST_ASSERT_TRUE(job_model_fits(j, ""));
  TEST_ASSERT_FALSE(job_model_fits(j, "A1"));
  TEST_ASSERT_FALSE(job_model_fits(j, "Snapmaker U1"));
  snprintf(j.sliced, sizeof(j.sliced), "A1");
  TEST_ASSERT_TRUE(job_model_fits(j, "A1"));
  TEST_ASSERT_FALSE(job_model_fits(j, "A1 mini"));
}

static void test_job_steps()
{
  JobDraft d;
  auto walk = [&](std::vector<JobStep> way) {
    for (size_t i = 0; i + 1 < way.size(); i++) {
      TEST_ASSERT_EQUAL_INT((int)way[i + 1], (int)job_next(way[i], d));
      TEST_ASSERT_EQUAL_INT((int)way[i], (int)job_prev(way[i + 1], d));
    }
  };
  walk({JobStep::Target, JobStep::Printer, JobStep::Filament, JobStep::When, JobStep::Review});
  d.any = true;
  d.when = JobWhen::Later;
  walk({JobStep::Target, JobStep::Filament, JobStep::When, JobStep::Schedule, JobStep::Review});
  d.any = false;
  JobTrays t;
  TEST_ASSERT_FALSE(job_can_go_on(JobStep::Printer, d, t));
  d.printerId = 4;
  TEST_ASSERT_FALSE(job_can_go_on(JobStep::Filament, d, t));
  t.printerId = 4;
  t.state = QueueState::Failed;
  TEST_ASSERT_TRUE(job_can_go_on(JobStep::Filament, d, t));
}

static void test_job_to_the_top()
{
  QueueStore st = whole_queue();
  char body[QUEUE_BODY_SIZE];
  TEST_ASSERT_TRUE(queue_top_body(st, 13, body, sizeof(body)));
  TEST_ASSERT_EQUAL_STRING("{\"items\":[{\"id\":13,\"position\":1},{\"id\":11,\"position\":2},{\"id\":12,\"position\":3},{\"id\":14,\"position\":4}]}", body);
  TEST_ASSERT_FALSE(queue_top_body(st, 10, body, sizeof(body))); // printing
  char at[24];
  for (const char *text : {"2026-12-24T18:18:00Z", "2028-02-29T23:59:59Z", "2027-01-01T00:00:00Z"}) {
    format_iso_time(at, sizeof(at), parse_iso_time(text));
    TEST_ASSERT_EQUAL_STRING(text, at);
  }
  Request r;
  TEST_ASSERT_TRUE(command_request({Command::QueueEdit, 7, 0}, 0, r));
  TEST_ASSERT_EQUAL_STRING("PATCH", r.method);
  TEST_ASSERT_EQUAL_STRING("/api/v1/queue/7", r.path);
}

void run_job_edit_tests()
{
  RUN_TEST(test_job_read_for_editing);
  RUN_TEST(test_job_filaments_left_to_bambuddy);
  RUN_TEST(test_job_unchanged_sends_nothing);
  RUN_TEST(test_job_changed_elsewhere_is_not_overwritten);
  RUN_TEST(test_job_moves_between_printer_and_model);
  RUN_TEST(test_job_slots_that_fit);
  RUN_TEST(test_job_exact_colour_keeps_the_other_overrides);
  RUN_TEST(test_job_when);
  RUN_TEST(test_job_models_that_can_run_it);
  RUN_TEST(test_job_steps);
  RUN_TEST(test_job_to_the_top);
}

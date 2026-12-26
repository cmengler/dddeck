#include "support.h"
#include <cstring>
#include "bambuddy/api.h"
#include "bambuddy/print_queue.h"

uint32_t now = 0;

uint32_t millis() { return now; }

void setUp() { now = 0; }

void tearDown() {}

const char *STATUS_FINISHED = R"({
  "id": 1, "name": "X1C", "connected": true, "state": "FINISH",
  "current_print": "Spool_plate_1", "subtask_name": "Spool_plate_1.gcode.3mf",
  "progress": 100.0, "remaining_time": 0, "layer_num": 203, "total_layers": 203,
  "temperatures": {"bed": 27.0, "bed_target": 0.0, "nozzle": 30.4, "nozzle_target": 0.0, "chamber": 29.0},
  "hms_errors": [], "chamber_light": true, "awaiting_plate_clear": true, "stg_cur_name": null,
  "ams": [{"id": 0, "tray": [{"id": 0, "tray_type": "PETG"}]}], "wifi_signal": -60
})";

const char *LAST_RUN = R"({"items": [
  {"id": 26, "archive_id": 15, "print_name": "Benchy", "plate_id": 1, "printer_name": "X1C", "printer_id": 1,
   "status": "completed", "started_at": "2026-11-20T08:00:00", "completed_at": "2026-11-20T09:10:00",
   "duration_seconds": 4200, "filament_type": "PLA", "filament_color": "#FFFFFF", "filament_used_grams": 14.2,
   "cost": 0.31, "energy_kwh": null, "energy_cost": null, "wear_cost": null, "failure_reason": null,
   "user_verdict": null, "user_verdict_source": null, "confirm_requested": true, "duration_unmeasured": false,
   "quantity": 1, "notes": null, "photos": null, "timelapse_path": null, "estimate_seconds": null,
   "estimate_grams": null, "thumbnail_path": "archives/15/thumb.png", "created_by_id": 1,
   "created_by_username": "sam", "created_at": "2026-11-20T08:00:00"}
], "total": 212, "deleted_archive_ids": []})";

void expect_request(Job job, const char *method, const char *path, const char *body)
{
  Request r;
  TEST_ASSERT_TRUE(command_request(job, 3, r));
  TEST_ASSERT_EQUAL_STRING(method, r.method);
  TEST_ASSERT_EQUAL_STRING(path, r.path);
  TEST_ASSERT_EQUAL_STRING(body, r.body);
}

int fake_fetch(const char *path, JsonDocument &doc, const JsonDocument &filter, void *ctx)
{
  FakeBambuddy &b = *(FakeBambuddy *)ctx;
  b.asked.push_back(path);
  std::string p = path;
  for (auto &f : b.fail)
    if (p.find(f.first) != std::string::npos) return f.second;
  const char *json = "{}";
  if (p.find("/status") != std::string::npos) {
    if (b.statusCode != 200) return b.statusCode;
    json = b.status.c_str();
  } else if (p.find("/queue/") == 0 || p.find("/api/v1/queue/") == 0) {
    json = b.queue.c_str();
  } else if (p.find("/print-log/") != std::string::npos) {
    json = b.lastRun.c_str();
  } else if (p.find("/inventory/assignments") != std::string::npos) {
    json = "[]";
  } else if (p.find("/maintenance/") != std::string::npos) {
    json = R"({"maintenance_items": []})";
  } else if (p.find("/settings/") != std::string::npos) {
    json = R"({"require_plate_clear": false})";
  }
  deserializeJson(doc, json, DeserializationOption::Filter(filter));
  return 200;
}

Snapshot idle_printer()
{
  Snapshot s;
  s.reachable = s.settingsKnown = s.queueKnown = s.lastPrintKnown = s.requirePlateClear = true;
  s.printerId = 1;
  s.httpCode = 200;
  s.connected = true;
  strcpy(s.state, "IDLE");
  return s;
}

const char *WHOLE_QUEUE = R"([
  {"id": 12, "position": 3, "status": "pending", "target_model": "P1S", "library_file_name": "Phone_stand_v3.gcode.3mf",
   "print_time_seconds": 2880, "filament_color": "#2F5BD6, #F5C518,#D83A3A"},
  {"id": 13, "position": 4, "status": "pending", "printer_id": 4, "printer_name": "dundeez04", "sliced_for_model": "P1S",
   "manual_start": true, "archive_name": "Cable_clip_x12", "print_time_seconds": 3900},
  {"id": 11, "position": 1, "status": "pending", "target_model": "P1S", "archive_name": "Benchy_x4",
   "scheduled_time": "2026-12-24T21:30:00Z"},
  {"id": 10, "position": 9, "status": "printing", "printer_id": 1, "printer_name": "dundeez01", "archive_name": "Dragon"},
  {"id": 14, "position": 5, "status": "pending", "printer_id": 1, "printer_name": "dundeez01", "archive_name": "Vase"},
  {"id": 9, "position": 1, "status": "completed", "archive_name": "Old"}
])";

QueueStore whole_queue(const char *json, uint32_t at)
{
  static QueueStore st; // keeps its memory between tests
  st.misses = 0;
  st.info = QueueInfo();
  read(json, print_queue_filter, [&](JsonDocument &doc) { TEST_ASSERT_TRUE(parse_print_queue(doc, at, st)); });
  st.info.state = QueueState::Ready;
  st.info.code = 200;
  return st;
}

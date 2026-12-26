#include "sim/shots_queue.h"

#include <lvgl.h>
#include <cstdio>

#include "ui/backlight.h"
#include "sim/scenarios.h"
#include "app/ui_app.h"
#include "features/queue/job_edit_screen.h"
#include "ui/navigator.h"
#include "bambuddy/model.h"
#include "sim/state.h"
#include "sim/fake_bambuddy.h"
#include "sim/screen.h"
#include "sim/finger.h"
#include "sim/shots.h"

// Editing a job: every step, both ways through, and what would be sent.
static bool edit_shots(const std::string &dir)
{
  lv_display_t *disp = shotDisplay;
  auto shot = [&](const char *name) {
    lv_refr_now(disp);
    return save(dir, name);
  };
  auto hold = [&](const char *what) {
    lv_point_t at = button(what);
    press(disp, at.x, at.y, 1700);
    release();
  };
  Roster r;
  r.attempted = r.known = true;
  r.seq = 950;
  static const char *const models[] = {"P1S", "A1", "A1", "P1S", "P1S", "X1C", "P1S"};
  for (int i = 0; i < 7; i++) {
    PrinterCard &p = r.printers[r.count++];
    p.id = i + 1;
    snprintf(p.name, sizeof(p.name), "dundeez%02d", i + 1);
    snprintf(p.model, sizeof(p.model), "%s", models[i]);
    p.pill = i == 0 ? PrinterPill::Printing : i == 4 ? PrinterPill::Offline : PrinterPill::Idle;
  }
  ui_set_roster(r);
  make_queue();
  read_mock_queue();
  nav_open(ScreenId::Home);
  spin(50);
  tap(disp, label_target("Queue"));

  // From any P1S to one printer, another slot, a time, and an option.
  tap(disp, label_target("Phone_stand_v3"));
  if (!shot("edit-from-job")) return false;
  press(disp, button("Edit").x, button("Edit").y, 60);
  fingerDown = false;
  spin(100);
  if (!shot("edit-reading")) return false;
  // A touch and the next look at the screen can fall in the same millisecond, as they do in the
  // window and on the panel: that is not a screen left alone. Both an even and an odd one.
  for (int i = 0; i < 2; i++, virtualMs++) {
    ui_touched();
    ui_update(cur);
    if (!expect(jobedit_showing(), "a touch closed the edit screens")) return false;
  }
  spin(600);
  if (!shot("edit-target")) return false;
  tap(disp, button("Next"));
  if (!shot("edit-filament-any")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, label_target("Specific printer"));
  if (!shot("edit-target-specific")) return false;
  tap(disp, button("Next"));
  if (!shot("edit-printer-none")) return false;
  tap(disp, button("Next"));
  tap(disp, label_target("dundeez04"));
  if (!shot("edit-printer")) return false;
  tap(disp, button(LV_SYMBOL_DOWN));
  if (!shot("edit-printer-page-2")) return false;
  tap(disp, button("Next"));
  spin(600);
  if (!shot("edit-filament")) return false;
  tap(disp, label_target("PLA"));
  if (!shot("edit-slot")) return false;
  tap(disp, button(LV_SYMBOL_LEFT)); // the page before
  spin(50);
  if (!shot("edit-slot-back")) return false;
  tap(disp, button(LV_SYMBOL_RIGHT));
  tap(disp, label_target("Force colour match"));
  if (!shot("edit-slot-exact")) return false;
  tap(disp, button("Use B1"));
  if (!shot("edit-filament-exact")) return false;
  tap(disp, button("Next"));
  if (!shot("edit-when")) return false;
  tap(disp, label_target("Schedule"));
  tap(disp, button("Next"));
  if (!shot("edit-schedule")) return false;
  tap(disp, button(LV_SYMBOL_UP));
  if (!shot("edit-schedule-day")) return false;
  tap(disp, button("Next"));
  tap(disp, label_target("Ask for outcome"));
  if (!shot("edit-review")) return false;
  unsigned before = mockCommands;
  tap(disp, button("Save changes"));
  if (!expect(mockCommands == before, "a tap saved a job")) return false;
  hold("Save changes");
  if (!shot("edit-saving")) return false;
  spin(1500);
  if (!shot("edit-saved")) return false;
  const std::string want = "{\"printer_id\":4,\"target_model\":null,\"target_location\":null,\"ams_mapping\":[4,1,2],"
                           "\"filament_overrides\":[{\"slot_id\":1,\"type\":\"PLA\",\"color\":\"#2F5BD6\",\"force_color_match\":true}],"
                           "\"scheduled_time\":\"2026-12-25T19:18:00Z\",\"confirm_outcome\":true}";
  if (!expect(mockCommands == before + 1 && lastEdit == want, lastEdit.c_str())) return false;
  tap(disp, button("Done"));
  spin(50);
  if (!shot("edit-back-at-job")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));

  // A job on one printer: nothing changed, then a mismatched slot, and to the top.
  tap(disp, label_target("Hugo Turns 2"));
  tap(disp, button("Edit"));
  spin(600);
  tap(disp, button("Next"));
  tap(disp, button("Next"));
  if (!shot("edit-one-filament")) return false;
  tap(disp, button("Next"));
  tap(disp, button("Next"));
  if (!shot("edit-nothing-changed")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, label_target("PLA"));
  tap(disp, label_target("A4"));
  if (!shot("edit-slot-other-colour")) return false;
  tap(disp, button("Use A4"));
  if (!shot("edit-mismatch")) return false;
  mockTraysFail = true;
  tap(disp, icon_src(&icon_reread, "read again"));
  if (!shot("edit-reread")) return false;
  spin(600);
  if (!shot("edit-slots-unread")) return false;
  mockTraysFail = false;
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, button(LV_SYMBOL_CLOSE));
  if (!shot("edit-closed")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));

  // Five filaments on two pages; a job whose filaments nobody knows.
  tap(disp, button(LV_SYMBOL_DOWN));
  tap(disp, label_target("Fidget_gears_plate_2"));
  tap(disp, button("Edit"));
  spin(600);
  tap(disp, button("Next"));
  tap(disp, button("Next"));
  spin(600);
  if (!shot("edit-filament-many")) return false;
  tap(disp, button(LV_SYMBOL_DOWN));
  if (!shot("edit-filament-many-2")) return false;
  tap(disp, button("Next"));
  tap(disp, label_target("ASAP"));
  if (!shot("edit-when-asap")) return false;
  tap(disp, button("Next"));
  hold("Save changes");
  spin(2500);
  if (!shot("edit-saved-top")) return false;
  if (!expect(mockQueue[1].id == 106, "ASAP didn't move the job to the top")) return false;
  tap(disp, button("Done"));
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, label_target("Vase_spiral"));
  tap(disp, button("Edit"));
  spin(600);
  tap(disp, button("Next"));
  if (!shot("edit-filament-unknown")) return false;
  // It starts while it is being edited.
  mockQueue.back().printing = true;
  read_mock_queue();
  spin(50);
  if (!shot("edit-job-started")) return false;
  spin(NOTICE_WAIT_MS);
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, button(LV_SYMBOL_LEFT));
  nav_open(ScreenId::Status);
  return true;
}

bool queue_shots(const std::string &dir)
{
  lv_display_t *disp = shotDisplay;
  auto shot = [&](const char *name) {
    lv_refr_now(disp);
    return save(dir, name);
  };
  auto id_at = [](size_t i) { return i < mockQueue.size() ? mockQueue[i].id : 0; };
  Roster r;
  r.attempted = r.known = true;
  r.seq = 900;
  r.count = r.connected = 2;
  r.printing = 1;
  r.printers[0].id = 1;
  r.printers[0].progress = 42;
  r.printers[0].pill = PrinterPill::Printing;
  r.printers[1].id = 4;
  ui_set_roster(r);
  cur = scenarios[0].make();
  cur.seq = nextSeq();
  spin(NOTICE_WAIT_MS);
  answerAfterMs = 1200;
  make_queue();
  read_mock_queue();
  nav_open(ScreenId::Home);
  spin(50);

  tap(disp, label_target("Queue"));
  if (!shot("queue")) return false;
  tap(disp, button(LV_SYMBOL_DOWN));
  if (!shot("queue-page-2")) return false;
  tap(disp, button(LV_SYMBOL_UP));

  tap(disp, label_target("Articulated_dragon_plate_1"));
  if (!shot("queue-job-printing")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, label_target("Hugo Turns 2"));
  if (!shot("queue-job-next")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, label_target("Phone_stand_v3"));
  if (!shot("queue-job")) return false;

  unsigned before = mockCommands;
  tap(disp, button("Move down"));
  if (!shot("queue-job-moving")) return false;
  spin(2000);
  if (!shot("queue-job-moved")) return false;
  if (!expect(mockCommands == before + 1 && id_at(3) == 103, "Move down didn't swap the two jobs")) return false;
  tap(disp, button("Move up"));
  spin(2000);
  if (!expect(id_at(2) == 103, "Move up didn't move the job back")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));

  tap(disp, label_target("Cable_clip_x12"));
  if (!shot("queue-job-staged")) return false;
  before = mockCommands;
  lv_point_t at = button("Start now");
  tap(disp, at);
  if (!expect(mockCommands == before, "a tap started a staged job")) return false;
  press(disp, at.x, at.y, 800);
  if (!shot("queue-job-start-hold")) return false;
  release();
  press(disp, at.x, at.y, 1700);
  release();
  if (!shot("queue-job-starting")) return false;
  spin(1500);
  if (!shot("queue-job-started")) return false;
  if (!expect(mockCommands == before + 1, "holding Start now didn't send one command")) return false;
  spin(NOTICE_WAIT_MS);

  // The finger stays down through the question and long after: nothing may be removed.
  before = mockCommands;
  at = button("Remove");
  press(disp, at.x, at.y, 9000);
  release();
  if (!shot("queue-remove")) return false;
  if (!expect(mockCommands == before, "one long hold removed a job")) return false;
  tap(disp, button("Cancel"));
  if (!expect(id_at(3) == 104, "Cancel removed the job")) return false;
  at = button("Remove");
  press(disp, at.x, at.y, 1700);
  release();
  at = button("Remove");
  press(disp, at.x, at.y, 800);
  if (!shot("queue-remove-hold")) return false;
  release();
  press(disp, at.x, at.y, 1700);
  release();
  if (!shot("queue-removing")) return false;
  spin(1500);
  if (!shot("queue-removed")) return false;
  if (!expect(mockCommands == before + 1 && id_at(3) == 105, "Remove didn't take the job out")) return false;
  spin(NOTICE_WAIT_MS);

  // A scheduled job, which then leaves the queue by itself.
  tap(disp, label_target("Benchy_x4"));
  if (!shot("queue-job-scheduled")) return false;
  mockQueue.erase(mockQueue.begin() + 3);
  read_mock_queue();
  spin(50);
  if (!shot("queue-job-gone")) return false;
  spin(NOTICE_WAIT_MS);

  // Left alone: the job gives way to the list.
  tap(disp, label_target("Hugo Turns 2"));
  restAfterMs = 300;
  spin(65000);
  restAfterMs = 0;
  if (!shot("queue-dimmed")) return false;
  tap(disp, label_target("Hugo Turns 2")); // wakes the panel and opens the job
  if (!shot("queue-woken")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));

  for (int i = 0; i < 50; i++)
    mockQueue.push_back({200 + i, "A_rather_long_file_name_that_goes_on_past_the_edge_of_its_row_v12", 0, nullptr, "X1 Carbon", 1500, "#2F5BD6", false, i % 2 == 0, nullptr});
  read_mock_queue();
  spin(50);
  if (!shot("queue-long")) return false;
  tap(disp, button(LV_SYMBOL_DOWN));
  if (!shot("queue-long-page-2")) return false;
  tap(disp, {screenW / 3, screenH / 2}); // by place: the name on the row is cut short
  if (!shot("queue-job-long")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));

  mockQueue.resize(3);
  read_mock_queue();
  spin(50);
  if (!shot("queue-one-page")) return false;
  mockQueue.clear();
  read_mock_queue();
  spin(50);
  if (!shot("queue-empty")) return false;
  mockQueueCode = 403;
  read_mock_queue();
  spin(50);
  if (!shot("queue-refused")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  if (!shot("home-queue-refused")) return false;
  mockQueueCode = 200;
  read_mock_queue();
  spin(50);
  if (!shot("home-queue-empty")) return false;
  nav_open(ScreenId::Status);
  return edit_shots(dir);
}

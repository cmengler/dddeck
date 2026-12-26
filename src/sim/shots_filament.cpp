#include "sim/shots_filament.h"

#include <lvgl.h>

#include "sim/scenarios.h"
#include "app/ui_app.h"
#include "bambuddy/command_rules.h"
#include "ui/command.h"
#include "sim/state.h"
#include "sim/fake_bambuddy.h"
#include "sim/screen.h"
#include "sim/finger.h"
#include "sim/shots.h"

static int spool_in(int ams, int tray)
{
  Slot slot;
  slot.ams = (uint8_t)ams;
  slot.tray = (uint8_t)tray;
  const Assignment *a = assignment_of(cur, slot);
  return a ? a->spoolId : 0;
}

bool filament_shots(const std::string &dir, const Roster &printers)
{
  lv_display_t *disp = shotDisplay;
  auto shot = [&](const char *name) {
    lv_refr_now(disp);
    return save(dir, name);
  };
  auto hold = [&](const char *text, int ms) {
    lv_point_t at = button(text);
    press(disp, at.x, at.y, ms);
  };
  cur = scenarios[0].make();
  cur.seq = nextSeq();
  ui_set_roster(printers);
  spin(50);
  tap(disp, SPOOL);
  if (!shot("filament")) return false;
  tap(disp, button(LV_SYMBOL_DOWN));
  if (!shot("filament-page-2") || !expect(shows("Ext") && !shows("A1"), "the second page of slots")) return false;

  // From the second page, and back to it.
  tap(disp, label_target("Ext"));
  spin(800); // the inventory
  if (!shot("filament-assign-page-2") || !expect(shows("SLOT Ext") && !shows("SLOT A1"), "opens on the slot's page")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  if (!expect(shows("Filament") && shows("Ext"), "Back goes to the same page of slots")) return false;
  tap(disp, button(LV_SYMBOL_UP));

  // A slot with a spool: Remove is a hold, and leaves the slot chosen.
  tap(disp, label_target("A1"));
  spin(800);
  if (!shot("filament-assign-remove")) return false;
  unsigned before = mockCommands;
  answerAfterMs = 1200;
  hold("Remove", 800);
  if (!shot("filament-remove-hold")) return false;
  release();
  if (!expect(mockCommands == before, "a short hold removes nothing")) return false;
  commandsFail = true;
  hold("Remove", 1700);
  release();
  spin(2200);
  commandsFail = false;
  if (!shot("filament-remove-failed") || !expect(spool_in(0, 0) == 12, "a failed remove leaves the spool")) return false;
  hold("Remove", 1700);
  if (!shot("filament-remove-fired")) return false;
  release();
  tap(disp, label_target("Spool")); // nothing else can be done meanwhile
  if (!shot("filament-removing") || !expect(shows("Assign spool"), "a remove under way blocks the cards")) return false;
  spin(900); // answered, and not read back yet
  if (!expect(shows("Spool removed from slot A1") && !find_button(lv_screen_active(), "Remov"), "removed at once")) return false;
  spin(1200);
  if (!shot("filament-removed") || !expect(!spool_in(0, 0) && !shows("Assigned to slot A1"), "removed, not assigned")) return false;
  answerAfterMs = 500;
  scan_spool();
  spin(200);
  if (!shot("filament-assign-spool") || !expect(shows("Assign to slot A1"), "the slot stays for the spool")) return false;
  tap(disp, label_target("Assign to slot A1"));
  spin(1200);
  if (!shot("filament-assign-done") || !expect(shows("Assigned to slot A1") && spool_in(0, 0) == 3, "assigned to A1")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  if (!shot("filament-changed")) return false;

  // An answer that comes after Back, while the next slot is open, is not that slot's.
  answerAfterMs = 1500;
  tap(disp, label_target("A1"));
  hold("Remove", 1700);
  release();
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, label_target("A3"));
  spin(1500);
  if (!shot("filament-assign-late-answer") || !expect(!shows("Spool removed from slot A3") && !shows("Assigned to slot A3"), "a late answer")) return false;
  answerAfterMs = 500;
  spin(NOTICE_WAIT_MS);

  // Another printer: the slot was not that one's. Back is to the first printer all the same.
  scan_spool();
  spin(200);
  if (!expect(shows("Assign to slot A3"), "a slot without a spool")) return false;
  tap(disp, label_target("X1C"));
  tap(disp, label_target("Printer 2"));
  if (!shot("filament-assign-other-printer") || !expect(shows("Pick a slot") && cur.printerId == 2, "another printer clears the slot")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  if (!expect(cur.printerId == 1 && shows("A1"), "Back goes to the first printer's slots")) return false;

  // Not read yet: the other printer's status is still there, or none.
  Snapshot known = cur;
  cur.printerId = 2;
  cur.seq = nextSeq();
  spin(50);
  if (!shot("filament-reading")) return false;
  cur = Snapshot();
  cur.printerId = 1;
  cur.toastSeq = known.toastSeq; // or the last answer would be told again
  ui_redraw_soon();
  spin(50);
  if (!expect(shows("Reading slots..."), "nothing read at all")) return false;
  cur = known;
  cur.assignedKnown = false;
  cur.assignedCount = 0;
  cur.seq = nextSeq();
  spin(50);
  if (!shot("filament-unknown") || !expect(shows("A1") && !shows("No spool assigned"), "unknown is not empty")) return false;
  tap(disp, {200, 80});
  if (!expect(shows("Filament"), "nothing to change before it is known")) return false;
  cur.slotCount = 0;
  cur.assignedKnown = true;
  cur.seq = nextSeq();
  spin(50);
  if (!shot("filament-none")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));

  cur = scenario_named("slots-many");
  cur.seq = nextSeq();
  spin(50);
  tap(disp, SPOOL);
  if (!shot("filament-many")) return false;
  tap(disp, button(LV_SYMBOL_DOWN));
  tap(disp, button(LV_SYMBOL_DOWN));
  if (!shot("filament-many-3")) return false;
  virtualMs += 61000; // left alone
  spin(50);
  return expect(!shows("Filament"), "closes by itself");
}

bool crossed_answers()
{
  lv_display_t *disp = shotDisplay;
  auto hold = [&](const char *text) {
    lv_point_t at = button(text);
    press(disp, at.x, at.y, 1700);
    release();
  };
  cur = scenarios[0].make();
  cur.seq = nextSeq();
  spin(NOTICE_WAIT_MS);
  tap(disp, {screenW / 2, 20}); // wakes the panel
  answerAfterMs = 3000;
  tap(disp, SPOOL);
  tap(disp, label_target("A1"));
  hold("Remove");
  tap(disp, button(LV_SYMBOL_LEFT)); // the slots
  tap(disp, button(LV_SYMBOL_LEFT)); // the status screen
  tap(disp, WRENCH);
  tap(disp, label_target("Clean Build Plate"));
  if (!expect(sent.waiting && shows("Hold to mark done"), "a remove under way shows on a maintenance task")) return false;
  while (sent.waiting) spin(50);
  spin(100);
  if (!expect(shows("Hold to mark done") && !shows("Marked done"), "a remove's answer marked a task done")) return false;
  spin(NOTICE_WAIT_MS);
  if (!expect(!spool_in(0, 0), "the spool is still in its slot")) return false;
  hold("Hold to mark done");
  tap(disp, button(LV_SYMBOL_LEFT)); // the tasks
  tap(disp, button(LV_SYMBOL_LEFT)); // the status screen
  tap(disp, SPOOL);
  if (!expect(sent.waiting && shows("Filament"), "the slots don't open while a task is saved")) return false;
  while (sent.waiting) spin(50);
  spin(NOTICE_WAIT_MS);
  answerAfterMs = 500;
  if (!expect(shows("Filament") && !spool_in(0, 0) && cur.tasksDue == 0, "a task's answer changed the slots, or was lost")) return false;
  tap(disp, label_target("A1"));
  if (!expect(shows("Assign spool") && !shows("Assigned to slot A1"), "a task's answer shows on the Assign screen")) return false;
  tap(disp, button(LV_SYMBOL_LEFT));
  tap(disp, button(LV_SYMBOL_LEFT));
  return true;
}

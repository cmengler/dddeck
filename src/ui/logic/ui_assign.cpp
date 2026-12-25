#include "ui_assign.h"
#include "ui_logic.h"

#include <cstdio>
#include <cstring>
#include <strings.h>

static void copy(char *dst, size_t n, const char *src) { snprintf(dst, n, "%s", src ? src : ""); }

void assign_spool_line(char *out, size_t size, const Spool &sp)
{
  snprintf(out, size, sp.material[0] ? "#%d \xC2\xB7 %s" : "#%d", sp.id, sp.material);
}

const char *assign_material(const SpoolMaterial *list, int n, bool chosen, const char *last)
{
  if (chosen && !last[0]) return "";
  for (int i = 0; chosen && i < n; i++)
    if (strcasecmp(list[i].name, last) == 0) return list[i].name;
  return n > 0 ? list[0].name : "";
}

int pad_press(int number, int key)
{
  if (key == PAD_CLEAR) return 0;
  if (key == PAD_DELETE) return number / 10;
  return number < 1000 ? number * 10 + key : number; // four digits, and none starts with a 0
}

void resolve_number_pad(int number, int total, const Spool &first, NumberPadOut &out)
{
  out = NumberPadOut();
  out.go = number > 0 && total > 0;
  out.exact = out.go && first.id == number;
  out.missing = number > 0 && total == 0;
  if (!number) {
    snprintf(out.number, sizeof(out.number), "#");
    snprintf(out.sub, sizeof(out.sub), "Searches all spools");
    snprintf(out.button, sizeof(out.button), "Enter a number");
    return;
  }
  snprintf(out.number, sizeof(out.number), "#%d", number);
  if (out.missing) {
    snprintf(out.sub, sizeof(out.sub), "No spool with this number");
    snprintf(out.button, sizeof(out.button), "No match");
    return;
  }
  snprintf(out.button, sizeof(out.button), total == 1 ? "Show %d spool" : "Show %d spools", total);
  if (!out.exact) {
    snprintf(out.sub, sizeof(out.sub), "Numbers starting with %d", number);
    return;
  }
  char left[20];
  format_remaining(left, sizeof(left), first.remainG);
  snprintf(out.name, sizeof(out.name), "%s", first.name);
  snprintf(out.sub, sizeof(out.sub), "%s%s%s", first.material, first.material[0] && left[0] ? " \xC2\xB7 " : "", left);
}

void resolveAssign(const AssignIn &in, AssignOut &out)
{
  out = AssignOut();
  out.printerFilled = in.printer;
  out.spoolFilled = in.spool && !in.justAssigned;

  int slots = in.slotCount;
  if (slots < 0) slots = 0;
  if (slots > MAX_SLOTS) slots = MAX_SLOTS;
  out.pages = slots > 0 ? (slots + ASSIGN_PAGE - 1) / ASSIGN_PAGE : 1;
  out.page = in.page;
  if (out.page < 0) out.page = 0;
  if (out.page >= out.pages) out.page = out.pages - 1;

  out.showSlots = in.printer && in.slotsReady && slots > 0;
  out.showPageLabel = in.printer && in.slotsReady && slots > 0;
  if (out.showPageLabel) {
    int first = out.page * ASSIGN_PAGE + 1;
    int last = first + ASSIGN_PAGE - 1;
    if (last > slots) last = slots;
    snprintf(out.pageLabel, sizeof(out.pageLabel), "Slots %d-%d of %d", first, last, slots);
  }
  if (!in.slotsReady) copy(out.printerKicker, sizeof(out.printerKicker), "PRINTER");
  else snprintf(out.printerKicker, sizeof(out.printerKicker), "PRINTER \xC2\xB7 %d SLOTS", slots);

  if (!in.printer) {
    copy(out.slotPlaceholder, sizeof(out.slotPlaceholder),
         in.spool ? "Pick a printer to see its slots" : "Slots appear once a printer is picked");
  } else if (in.unread) {
    copy(out.slotPlaceholder, sizeof(out.slotPlaceholder), "Bambuddy didn't answer for this printer");
  } else if (!in.slotsReady) {
    copy(out.slotPlaceholder, sizeof(out.slotPlaceholder), "Reading slots...");
  } else if (slots == 0) {
    copy(out.slotPlaceholder, sizeof(out.slotPlaceholder), "This printer reports no filament slots");
  }

  out.prevOn = out.showSlots && out.page > 0;
  out.nextOn = out.showSlots && out.page + 1 < out.pages;
  out.tilesLive = in.printer && in.spool && !in.justAssigned && !in.inFlight && out.showSlots;

  if (out.showSlots) {
    int first = out.page * ASSIGN_PAGE;
    for (int i = 0; i < ASSIGN_PAGE; i++) {
      int at = first + i;
      if (at >= slots) break;
      AssignTile &t = out.tiles[out.tileCount++];
      const AssignSlotIn &s = in.slots[at];
      t.shown = true;
      t.number = at + 1;
      t.assigned = in.justAssigned && t.number == in.assignedSlot;
      copy(t.type, sizeof(t.type), s.empty || !s.type[0] ? "Empty" : s.type);
      copy(t.color, sizeof(t.color), t.assigned ? "Assigned" : s.color);
      t.rgb = s.rgb;
      t.empty = s.empty || !s.type[0];
      t.selected = in.selected == at && !in.justAssigned;
    }
  }

  const bool both = in.printer && in.spool && !in.justAssigned;
  const bool picked = both && in.selected >= 0 && in.selected < slots;

  // What is still missing, in the words for this board.
  char need[40];
  const char *how = in.reader ? "Scan or pick" : "Pick";
  if (in.printer) snprintf(need, sizeof(need), "%s a spool", how);
  else if (in.spool) snprintf(need, sizeof(need), "%s a printer", how);
  else snprintf(need, sizeof(need), "%s a printer and a spool", how);

  if (in.error[0]) {
    copy(out.hint, sizeof(out.hint), in.error);
    out.hintTone = AssignHintTone::Fail;
  } else if (in.justAssigned) {
    snprintf(out.hint, sizeof(out.hint), "Spool assigned to slot %d", in.assignedSlot);
    out.hintTone = AssignHintTone::Ok;
  } else if (both) {
    copy(out.hint, sizeof(out.hint), "Pick a slot, then assign");
    out.hintTone = AssignHintTone::Teal;
  } else {
    copy(out.hint, sizeof(out.hint), need);
  }

  if (in.justAssigned) {
    snprintf(out.button, sizeof(out.button), "Assigned to slot %d", in.assignedSlot);
    out.btn = AssignBtnStyle::Assigned;
    out.btnEnabled = false;
  } else if (picked && !in.inFlight && !in.error[0]) {
    snprintf(out.button, sizeof(out.button), "Assign to slot %d", in.selected + 1);
    out.btn = AssignBtnStyle::Enabled;
    out.btnEnabled = true;
  } else if (picked && in.inFlight) {
    snprintf(out.button, sizeof(out.button), "Assign to slot %d", in.selected + 1);
    out.btn = AssignBtnStyle::Disabled;
    out.btnEnabled = false;
  } else if (both) {
    copy(out.button, sizeof(out.button), "Pick a slot");
    out.btn = AssignBtnStyle::Disabled;
  } else {
    copy(out.button, sizeof(out.button), need);
    out.btn = AssignBtnStyle::Disabled;
  }
}

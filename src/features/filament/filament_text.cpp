#include "features/filament/filament_text.h"
#include "bambuddy/command_rules.h"
#include "ui/format.h"

#include <cstdio>

void resolve_slot_row(const Snapshot &s, const Slot &slot, SlotRow &out)
{
  out = SlotRow();
  format_slot(out.slot, sizeof(out.slot), slot);
  out.live = s.assignedKnown;
  out.swatch = slot.type[0] != 0;
  out.rgb = slot.rgb;
  if (const Assignment *a = assignment_of(s, slot)) {
    out.assigned = true;
    if (a->name[0]) snprintf(out.line1, sizeof(out.line1), "%s", a->name);
    else snprintf(out.line1, sizeof(out.line1), "Spool %d", a->spoolId);
    char left[20];
    format_remaining(left, sizeof(left), a->remainG);
    const char *dot = " \xC2\xB7 ";
    snprintf(out.line2, sizeof(out.line2), "#%d%s%s%s%s", a->spoolId, slot.type[0] ? dot : "", slot.type, left[0] ? dot : "", left);
    return;
  }
  out.dim = !slot.type[0];
  snprintf(out.line1, sizeof(out.line1), "%s", slot.type[0] ? slot.type : slot.empty ? "Empty" : "Unknown");
  if (s.assignedKnown) snprintf(out.line2, sizeof(out.line2), "No spool assigned");
}

void filament_subtitle(char *out, size_t size, const Snapshot &s)
{
  if (!s.assignedKnown || !s.slotCount) {
    snprintf(out, size, "%s", s.name);
    return;
  }
  int n = 0;
  for (int i = 0; i < s.slotCount; i++) n += assignment_of(s, s.slots[i]) != nullptr;
  snprintf(out, size, "%s \xC2\xB7 %d of %d slot%s assigned", s.name, n, s.slotCount, s.slotCount == 1 ? "" : "s");
}

bool filament_unread(const Snapshot &s, int printerId) { return s.seq == 0 || s.printerId != printerId; }

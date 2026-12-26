// What the Filament screen's rows say: a printer's slots, and the inventory spool Bambuddy has
// in each. No LVGL in here, so the unit tests cover it; filament_screen.cpp only draws it.
#pragma once
#include <cstddef>
#include "bambuddy/model.h"

struct SlotRow {
  char slot[12] = "";   // "A1"
  char line1[36] = "";  // the spool, the material when there is no spool, or "Empty"
  char line2[64] = "";  // "#12 · PETG · 640 g left"
  bool dim = false;     // line1 is not about any filament
  bool swatch = false;  // the colour is known
  uint32_t rgb = 0;
  bool assigned = false; // there is a spool to change, not only a place for one
  bool live = false;     // it can be changed now, as far as the slot goes
};
void resolve_slot_row(const Snapshot &s, const Slot &slot, SlotRow &out);

// "X1C · 3 of 6 slots assigned"; only the name while that is not known.
void filament_subtitle(char *out, size_t size, const Snapshot &s);

// The screen is open for `printerId`, and `s` is another printer's, or nothing has been read yet.
bool filament_unread(const Snapshot &s, int printerId);

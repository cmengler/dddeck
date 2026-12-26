// Words and pages that more than one screen shows. No LVGL in here, so the unit tests cover it.
#pragma once
#include <cstddef>
#include "bambuddy/model.h"

void format_duration(char *out, size_t size, int minutes);  // "1h 05m", "45m"
void format_slot(char *out, size_t size, const Slot &slot);     // "A2", "HT-A", "Ext"
// "640 g left", "Empty"; nothing when Bambuddy doesn't know.
void format_remaining(char *out, size_t size, int grams);

// The printer list shows this many rows, and its buttons move a whole page.
static const int PRINTER_PAGE = 4;

struct PrinterWindow {
  int page = 0;   // clamped into range
  int pages = 1;  // at least one, so an empty list still has a track
  int first = 0;  // index of the first row on this page
  int count = 0;  // rows on this page
  bool up = false, down = false; // the page buttons have somewhere to go
};
PrinterWindow printer_window(int total, int page);

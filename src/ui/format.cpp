#include "ui/format.h"

#include <cstdio>

void format_duration(char *out, size_t size, int minutes)
{
  if (minutes < 0) minutes = 0;
  if (minutes >= 60) snprintf(out, size, "%dh %02dm", minutes / 60, minutes % 60);
  else snprintf(out, size, "%dm", minutes);
}

PrinterWindow printer_window(int total, int page)
{
  PrinterWindow w;
  if (total < 0) total = 0;
  w.pages = total > 0 ? (total + PRINTER_PAGE - 1) / PRINTER_PAGE : 1;
  if (page < 0) page = 0;
  if (page >= w.pages) page = w.pages - 1;
  w.page = page;
  w.first = page * PRINTER_PAGE;
  int rest = total - w.first;
  w.count = rest > PRINTER_PAGE ? PRINTER_PAGE : rest < 0 ? 0 : rest;
  w.up = page > 0;
  w.down = page + 1 < w.pages;
  return w;
}

// As Bambuddy and the printer's own screen name them: AMS A to D with trays 1 to 4, an AMS HT
// by its letter, and the external holder or holders.
void format_slot(char *out, size_t size, const Slot &slot)
{
  if (slot.ams == EXTERNAL_AMS) snprintf(out, size, slot.tray == 0 ? "Ext" : "Ext %d", slot.tray + 1);
  else if (slot.ams >= 128) snprintf(out, size, "HT-%c", 'A' + (slot.ams - 128) % 26);
  else snprintf(out, size, "%c%d", 'A' + slot.ams % 26, slot.tray + 1);
}

void format_remaining(char *out, size_t size, int grams)
{
  if (grams < 0) out[0] = 0;
  else if (grams == 0) snprintf(out, size, "Empty");
  else snprintf(out, size, "%d g left", grams);
}

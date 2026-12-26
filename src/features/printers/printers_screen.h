// 480x272 printer list, and the back arrow in the status screen's header that opens it.
#pragma once
#include <lvgl.h>
#include "bambuddy/model.h"
#include "ui/navigator.h"

extern const Screen printers_screen;

void printers_create(lv_obj_t *header); // the back arrow in the status header
void printers_note(int printerId);      // the printer on screen, outlined when the list returns
void printers_set_back(bool on);        // the status header's arrow, when there is a list to return to
void printers_set(const Roster &r);
// A tap chose a printer. True once, and the list should close. `printerId` is that printer.
bool printers_claim(int &printerId);

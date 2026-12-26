// 480x272 Assign screen: a printer and a spool, scanned or picked, and the slot it goes in.
#pragma once
#include "bambuddy/model.h"
#include "ui/navigator.h"

extern const Screen assign_screen; // opened by name: from Home

// From the Filament screen, for one of that printer's slots: its slot_code() and place in the list.
void assign_open_slot(int printer, int slot, int index);
void assign_on_result(Command cmd, bool ok, const char *toast);

// 480x272 Assign screen: a printer and a spool, scanned or picked, and the slot it goes in.
#pragma once
#include "bambuddy/model.h"

void assign_open(); // from Home
// From the Filament screen, for one of that printer's slots: its slot_code() and place in the list.
void assign_open_slot(int printer, int slot, int index);
void assign_close();
bool assign_showing();
bool assign_tick(const Snapshot &s, const Roster &r); // call often; true when it should be drawn again
void assign_draw(const Snapshot &s, const Roster &r);
void assign_on_result(Command cmd, bool ok, const char *toast);

// ---- the lists to pick from (assign_pick_screen.cpp), in front of it. Picking closes them.
void pick_printer(int current); // `current` stands out: the printer, or the spool, there is now
void pick_spool(int current);
void pick_close();              // the screen goes on the next draw
bool pick_showing();
bool pick_tick();
void pick_draw(const Roster &r);
void pick_drop();               // takes it away: safe from ui_update, not from its own buttons
// What was picked.
void assign_take_printer(int id);
void assign_take_spool(const Spool &sp);

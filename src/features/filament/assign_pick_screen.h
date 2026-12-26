// The lists the Assign screen picks from, in front of it. Picking closes them.
#pragma once
#include "bambuddy/model.h"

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

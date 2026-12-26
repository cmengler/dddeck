// Screenshots of the Filament and Assign screens.
#pragma once
#include <string>
#include "bambuddy/model.h"

// Filament: the slots, then the Assign screen opened for one of them. Its spool taken out,
// another put in, another printer picked there, and what is shown while there are no slots.
bool filament_shots(const std::string &dir, const Roster &printers);

// An answer that comes while the other screen is open is not that screen's: a spool taken out while a
// maintenance task is open, and a task marked done while the slots are.
bool crossed_answers();

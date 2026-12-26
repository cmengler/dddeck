// What a printer is doing, from the state word Bambuddy sends.
#pragma once
#include <cstring>
#include "bambuddy/model.h"

inline bool printer_is(const Snapshot &s, const char *state) { return strcmp(s.state, state) == 0; }
// It has a job in hand: printing, getting ready for it, or paused in it.
inline bool printer_active(const Snapshot &s)
{
  return printer_is(s, "RUNNING") || printer_is(s, "PREPARE") || printer_is(s, "SLICING") || printer_is(s, "PAUSE");
}
// A print is being got ready (heating, levelling), not printing yet.
inline bool preparing(const Snapshot &s) { return printer_is(s, "PREPARE") || printer_is(s, "SLICING"); }
inline bool printer_idle(const Snapshot &s) { return printer_is(s, "IDLE") || printer_is(s, "FINISH") || printer_is(s, "FAILED"); }

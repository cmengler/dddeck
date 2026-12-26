// Whether Bambuddy can be asked for something now: is it answering, and is what the screen
// showed still so. No LVGL and no network code here, so the unit tests cover it.
#pragma once
#include "bambuddy/model.h"

// While Bambuddy is silent the last status stays on screen this long before the panel gives
// up on it and says it is offline.
static const int LINK_LOST_GIVE_UP_S = 300;

// Bambuddy has gone quiet but the last status is still being shown: nothing can be pressed.
bool link_lost(const Snapshot &s);

// An empty target means the last reads do not authorize this action.
CommandTarget command_target(const Job &job, const Snapshot &s);

// Whether a command may still go out, with `now` read again just before sending it: 0 when
// it may, else why not (ERR_STALE, ERR_STALE_UNREAD or ERR_STALE_LATE). `expected` is the
// target the screen showed; `waitedMs` how long the command has been queued.
static const uint32_t COMMAND_MAX_WAIT_MS = 20000;
int command_stale(const Job &job, const Snapshot &now, const CommandTarget &expected, uint32_t waitedMs);

int slot_index(const Snapshot &s, int code);                    // where slot_code() `code` is in s.slots, or -1

// The inventory spool Bambuddy has in a slot, or nullptr.
const Assignment *assignment_of(const Snapshot &s, const Slot &slot);

// An answer that says no, or an address that can't work. Asking again changes nothing.
bool settings_are_wrong(int code);

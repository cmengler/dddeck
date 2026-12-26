// What the status screen shows and offers, worked out from a Snapshot. No LVGL in here, so the
// unit tests cover it; the 480x272 UI only draws what these functions decide.
#pragma once
#include <cstddef>
#include "bambuddy/model.h"

// Choices made on this panel that the Snapshot doesn't carry.
struct ViewOptions {
  // The outcome question the person skipped; it stays away for that print.
  int skippedArchive = 0, skippedRun = 0;
};

// While Bambuddy is silent the last status stays on screen this long before the panel gives
// up on it and says it is offline.
static const int LINK_LOST_GIVE_UP_S = 300;

// 480x272 status screens. Heating and Starting are split out, and Printing-with-error /
// Paused-with-no-answer are their own layouts. No LVGL.
enum class PanelView : uint8_t {
  Offline,
  CheckSettings,
  PrinterOffline,
  Heating,
  Starting,
  Printing,
  PrintingError,
  Paused,
  PausedNoAnswer,
  Verdict,
  PlateFinished,
  PlateFailed,
  Error,
  Ready,
  QueueHeld,
  Idle,
};

PanelView resolveView(const Snapshot &s, const ViewOptions &o);
// The last status is still on screen, but Bambuddy is silent: buttons stay disabled.
bool panel_buttons_locked(const Snapshot &s);
// Bambuddy has gone quiet but the last status is still being shown: nothing can be pressed.
bool link_lost(const Snapshot &s);
// A print is being got ready (heating, levelling), not printing yet.
bool preparing(const Snapshot &s);
// Clearing the plate will start the next job without anyone asking again.
bool next_starts_by_itself(const Snapshot &s);

// An empty target means the last reads do not authorize this action.
CommandTarget command_target(const Job &job, const Snapshot &s);

// Whether a command may still go out, with `now` read again just before sending it: 0 when
// it may, else why not (ERR_STALE, ERR_STALE_UNREAD or ERR_STALE_LATE). `expected` is the
// target the screen showed; `waitedMs` how long the command has been queued.
static const uint32_t COMMAND_MAX_WAIT_MS = 20000;
int command_stale(const Job &job, const Snapshot &now, const CommandTarget &expected, uint32_t waitedMs);

// The words of a view. Empty strings are not drawn.
struct Face {
  char headline[72] = "";
  char sub[96] = "";
};

enum class Kind : uint8_t { Go, Neutral, Stop, Quiet };
enum class Icon : uint8_t { None, Pause, Play, Stop };

struct Action {
  const char *text;
  const char *pending; // while Bambuddy has the command and hasn't answered
  Command cmd;
  bool hold;           // must be held: it starts a print or can't be undone
  Kind kind;
  Icon icon;
  int arg, arg2;       // the ids as shown, sent with the command
};

static const int MAX_ACTIONS = 2;

int pick_panel_actions(PanelView v, const Snapshot &s, Action out[MAX_ACTIONS]);
void pick_panel_face(PanelView v, const Snapshot &s, Face &out);
void format_estimated(char *out, size_t size, const Snapshot &s); // "1h 40m estimated"
void describe_panel_offline(int code, int printerId, char *out, size_t size);

void format_duration(char *out, size_t size, int minutes);  // "1h 05m", "45m"
void format_left(char *out, size_t size, const Snapshot &s); // "1h 23m left"
void format_due(char *out, size_t size, const Task &t);       // "Due in 8 print hours", "Overdue by 3 days"
void format_last_done(char *out, size_t size, const Task &t); // "53 print hours ago", "Just now", "Not recorded"
void format_interval(char *out, size_t size, const Task &t);  // "90 days", "Not set"
int task_progress(const Task &t); // how much of its interval has gone, 0 to 100; -1 when that can't be told
// Brings `t` up to date from `s`, by its id. False when Bambuddy no longer has it; a list that
// could not be read leaves it as it was.
bool task_refresh(Task &t, const Snapshot &s);
void format_task_counts(char *out, size_t size, const Snapshot &s); // "X1C · 1 due · 2 due soon"
void format_lost(char *out, size_t size, const Snapshot &s);   // "No answer from Bambuddy for 40 s"

void format_slot(char *out, size_t size, const Slot &slot);     // "A2", "HT-A", "Ext"
// "640 g left", "Empty"; nothing when Bambuddy doesn't know.
void format_remaining(char *out, size_t size, int grams);
int slot_index(const Snapshot &s, int code);                    // where slot_code() `code` is in s.slots, or -1
// The inventory spool Bambuddy has in a slot, or nullptr.
const Assignment *assignment_of(const Snapshot &s, const Slot &slot);

// The progress bar and percentage: whole percent, rounded down, so 99.6 never reads as done.
int progress_percent(const Snapshot &s);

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

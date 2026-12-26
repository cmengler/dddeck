// What the status screen shows and offers, worked out from a Snapshot. No LVGL in here, so the
// unit tests cover it; the 480x272 UI only draws what these functions decide.
#pragma once
#include <cstddef>
#include "bambuddy/model.h"
#include "ui/button_kind.h"

// Choices made on this panel that the Snapshot doesn't carry.
struct ViewOptions {
  // The outcome question the person skipped; it stays away for that print.
  int skippedArchive = 0, skippedRun = 0;
};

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
// Clearing the plate will start the next job without anyone asking again.
bool next_starts_by_itself(const Snapshot &s);

// The words of a view. Empty strings are not drawn.
struct Face {
  char headline[72] = "";
  char sub[96] = "";
};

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

void format_left(char *out, size_t size, const Snapshot &s); // "1h 23m left"
void format_lost(char *out, size_t size, const Snapshot &s);   // "No answer from Bambuddy for 40 s"

// The progress bar and percentage: whole percent, rounded down, so 99.6 never reads as done.
int progress_percent(const Snapshot &s);

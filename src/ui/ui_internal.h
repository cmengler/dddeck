// Shared between the 480x272 screens. Not for use outside the UI.
#pragma once
#include <lvgl.h>
#include "bambuddy/model.h"
#include "ui/theme.h"
#include "ui/metrics.h"
#include "ui/session.h"
#include "ui/widgets.h"
#include "ui/components/button.h"
#include "ui/command.h"
#include "ui/notice.h"
#include "ui/backlight.h"

// ---- filament screen (filament_screen.cpp)
void filament_create(lv_obj_t *header); // the spool in `header`; the screen is made when opened
void filament_reopen(int selected);     // back from the Assign screen, where printer `selected` was chosen
bool filament_waiting(const Snapshot &s); // open, and `s` is not its printer's yet
bool filament_showing();
void filament_close(); // and takes the screen away
void filament_drop();  // the same, at once: safe from ui_update, not from one of its buttons
bool filament_idle_timeout(); // closes the screen after a while untouched; true when it did
void filament_draw(const Snapshot &s, const Roster &r);
void filament_draw_badge(const Snapshot &s);

// ---- printer list (printers_screen.cpp)
void printers_create(lv_obj_t *header); // the back arrow in the status header
void printers_note(int printerId);      // the printer on screen, outlined when the list returns
void printers_set_back(bool on);        // the status header's arrow, when there is a list to return to
void printers_set(const Roster &r);
void printers_open();
void printers_close();
bool printers_showing();
// A tap chose a printer. True once, and the list should close. `printerId` is that printer.
bool printers_claim(int &printerId);
void printers_draw();

// ---- the whole queue (queue_screen.cpp)
void queue_open();
void queue_close();
bool queue_showing();
bool queue_tick(); // call often; true when the screen should be drawn again
void queue_draw(const Roster &r);

// ---- editing a queued job (job_edit_screen.cpp), in front of the Queue screen
void jobedit_open(const QueueView &v);
void jobedit_close();
bool jobedit_showing();
bool jobedit_tick(); // call often; true when the screen should be drawn again
void jobedit_draw(const Roster &r);

// ---- maintenance screens (maintenance_screen.cpp; one task: task_screen.h)
void tasks_create(lv_obj_t *screen, lv_obj_t *header); // the wrench in `header`; the screen is made when opened
bool tasks_showing();
void tasks_close(); // and takes the screen away
void tasks_drop();  // the same, at once: safe from ui_update, not from one of its buttons
bool tasks_idle_timeout(); // closes the screen after a while untouched; true when it did
void tasks_draw(const Snapshot &s);
void tasks_draw_badge(const Snapshot &s);

// Shared between the 480x272 screens. Not for use outside the UI.
#pragma once
#include <lvgl.h>
#include "bambuddy/model.h"
#include "features/status/status_view.h"
#include "ui/theme.h"
#include "ui/session.h"
#include "ui/widgets.h"
#include "ui/button.h"
#include "ui/command.h"
#include "ui/notice.h"
#include "ui/backlight.h"

static const int TARGET = 46;         // the least height of anything to press
// Header icons take touches from REACH around them.
static const int HEADER_ICON_REACH = 6;

// ---- sizes (metrics.cpp)
//
// Some leftover widgets are still laid out in units from the 320x240 grid. print_px()
// turns 480x272 mockup pixels into this screen's pixels, scaled by height.
struct UiMetrics {
  int w, h;   // the screen in pixels
  int uw, uh; // the screen in units: 320 x 240 or more
  int scale;  // pixels per unit, times 256
  // Text of 12, 14, 20 and 28 units: the nearest size that is built in (see [lvgl] in platformio.ini).
  const lv_font_t *tiny, *small, *medium, *large;
};
extern UiMetrics ui;

void ui_layout_begin(int w, int h); // once, before anything is drawn
int px(int units);
int print_px(int mockPx); // 480x272 mockup pixels, scaled by this screen's height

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
void filament_print_chrome(); // 40px outlined spool

// ---- printer list (printers_screen.cpp)
void printers_create(lv_obj_t *header); // the back arrow in the status header
void printers_note(int printerId);      // the printer on screen, outlined when the list returns
void printers_set_back(bool on);        // the status header's arrow, when there is a list to return to
void printers_print_chrome();           // 44x40 outlined back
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

// ---- buttons as the mockups draw them (panel_screen.cpp). ui_button_set and ui_button_enable
// paint the plain look again, so these come after them.
void ui_outline_button(UiButton &b, uint32_t border, uint32_t text, const lv_font_t *font);
void ui_fill_button(UiButton &b, uint32_t fill, uint32_t text, const lv_font_t *font);
void ui_place_icon(UiButton &b, lv_obj_t *icon, const lv_image_dsc_t *glyph, uint32_t color); // beside the words

// ---- maintenance screens (maintenance_screen.cpp; one task: task_screen.h)
void tasks_create(lv_obj_t *screen, lv_obj_t *header); // the wrench in `header`; the screen is made when opened
bool tasks_showing();
void tasks_close(); // and takes the screen away
void tasks_drop();  // the same, at once: safe from ui_update, not from one of its buttons
bool tasks_idle_timeout(); // closes the screen after a while untouched; true when it did
void tasks_draw(const Snapshot &s);
void tasks_draw_badge(const Snapshot &s);
void tasks_print_chrome(); // 40px amber wrench and count

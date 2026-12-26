// The screen's size in pixels, and the two units things are laid out in.
#pragma once
#include <lvgl.h>

static const int TARGET = 46;         // the least height of anything to press
// Header icons take touches from REACH around them.
static const int HEADER_ICON_REACH = 6;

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

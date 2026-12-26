// A pretend finger, and finding what it should press by the words or the icon on it.
#pragma once
#include <lvgl.h>
#include "ui/icons.h"

extern int fingerX, fingerY; // where the pretend finger is
static const int NOTICE_WAIT_MS = 6200; // a notice is gone after this, a failure's too
void spin(int ms);

// Holds the finger at a point for a while, as LVGL would see a real press.
void press(lv_display_t *disp, int x, int y, int ms);

void release();

// A quick tap, then a redraw as the panel's loop would do it.
void tap(lv_display_t *disp, lv_point_t at);

// The first button on show under `o` whose label has `text` in it; with no text, the first
// that holds an icon. Buttons are looked up by what they say, not where they are, so the
// screenshots work on a screen of any size.
lv_obj_t *find_button(lv_obj_t *o, const char *text);

lv_point_t icon_button(int nth, const char *what);
lv_point_t icon_src(const lv_image_dsc_t *icon, const char *what);
#define SPOOL icon_src(&icon_spool, "spool")
#define WRENCH icon_src(&icon_wrench, "wrench")

// Tags for the N and S keys, and for the pictures.
extern bool simNfc;

void scan_printer();
void scan_spool();
lv_point_t label_target(const char *text);
lv_point_t button(const char *text);
bool shows(const char *text);

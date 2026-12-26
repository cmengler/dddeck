// The looks a button can have. How it behaves is in ui/button.h.
#pragma once
#include "ui/button.h"
#include "ui/icons.h"
#include "ui/theme.h"

struct IconButton {
  UiButton b;
  lv_obj_t *icon = nullptr;
};

// ui_button_set and ui_button_enable paint the plain look again, so these come after them.
void ui_outline_button(UiButton &b, uint32_t border, uint32_t ink, Text style);
void ui_fill_button(UiButton &b, uint32_t fill, uint32_t ink, Text style);
void ui_place_icon(UiButton &b, lv_obj_t *icon, const lv_image_dsc_t *glyph, uint32_t color); // beside the words
void quiet_look(UiButton &b, uint32_t ink); // dark with a thin border: Back, the page arrows, the moves

void place_button(UiButton &b, int x, int y, int w, int h); // in mockup pixels
void make_button(IconButton &k, lv_obj_t *parent, void (*fire)(UiButton &), int tag, int x, int y, int w, int h);
// Tap buttons are quiet, hold buttons outlined in their own colour. `id` is the job it is for.
void draw_button(IconButton &k, const char *text, const lv_image_dsc_t *glyph, Kind kind, bool on, int id);

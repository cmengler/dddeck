// A dark square button with a symbol or an icon instead of words: Back, the page arrows, and
// what stands at the right of a header.
#pragma once
#include "ui/components/button.h"

void make_symbol(UiButton &b, lv_obj_t *parent, const char *symbol, void (*fire)(UiButton &), int tag, int x, int y, int w, int h);
// One in the status screen's header, which lays its parts out in a row. Hidden until it is
// shown. Small, so it takes taps from a little around it too. Returns the icon.
lv_obj_t *make_header_icon(UiButton &b, lv_obj_t *header, const lv_image_dsc_t *icon, void (*fire)(UiButton &));
void header_button_look(UiButton &b);

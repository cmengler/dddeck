// 480x272 status screen: one printer, and what can be done to it now. The header and buttons are
// here; what is between them is in printing_screen.cpp and panel_screen.cpp.
#pragma once
#include <lvgl.h>
#include "bambuddy/model.h"
#include "features/status/status_view.h"

// `left` and `right` add the header's own buttons, which open other screens.
void status_create(void (*left)(lv_obj_t *header), void (*right)(lv_obj_t *header));
PanelView status_view(const Snapshot &s); // the layout to draw for `s`
void status_draw(PanelView v, const Snapshot &s, const char *model);
void status_hide();
void status_drop_print(); // frees the print's cards, before a screen that needs the memory
bool status_showing();

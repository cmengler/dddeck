// A print under way: a progress card and the temperatures. The other states of a printer are in
// panel_screen.cpp.
#pragma once
#include <lvgl.h>
#include "bambuddy/model.h"

void printing_draw(lv_obj_t *body, const Snapshot &s);
// Taken away whenever this layout is not on screen: the filament and maintenance screens need
// the memory, and both stay up with the status screen.
void printing_drop();

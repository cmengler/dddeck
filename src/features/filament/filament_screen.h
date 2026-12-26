// 480x272 Filament screen, and the spool in the status screen's header that opens it.
#pragma once
#include <lvgl.h>
#include "bambuddy/model.h"
#include "ui/navigator.h"

extern const Screen filament_screen;

void filament_create(lv_obj_t *header); // the spool in `header`; the screen is made when opened
void filament_reopen(int selected);     // back from the Assign screen, where printer `selected` was chosen
bool filament_waiting(const Snapshot &s); // open, and `s` is not its printer's yet
void filament_draw_badge(const Snapshot &s);

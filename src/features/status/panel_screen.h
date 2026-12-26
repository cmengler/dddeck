// Remaining 480x272 status screens. Printing itself stays in printing_screen.cpp.
#pragma once
#include <lvgl.h>
#include "bambuddy/model.h"
#include "features/status/status_view.h"

void panel_create(lv_obj_t *mainBox);
void panel_hide();
void panel_set_options(ViewOptions *o);
void panel_draw(PanelView v, const Snapshot &s);

#ifdef PANEL_STATUS_CYCLE
const Snapshot &panel_cycle_snapshot();
void panel_cycle_tap();
#endif

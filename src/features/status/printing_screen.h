// A print under way: a progress card and the temperatures. The other states of a printer are in
// panel_screen.cpp.
#pragma once
#include <lvgl.h>
#include "bambuddy/model.h"

void printing_draw(lv_obj_t *body, const Snapshot &s);
// Taken away whenever this layout is not on screen: the filament and maintenance screens need
// the memory, and both stay up with the status screen.
void printing_drop();

// Its card, which the paused screens show too: what the print is doing and the percent, the job,
// the bar, and the time and layers left.
struct ProgressCard {
  lv_obj_t *top = nullptr, *state, *percent, *job, *bar, *foot, *left, *layers;
};

void make_progress_card(ProgressCard &c, lv_obj_t *card);
void draw_progress_card(ProgressCard &c, const Snapshot &s, bool paused);
void show_progress_card(ProgressCard &c, bool on);

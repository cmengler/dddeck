#pragma once
#include <cstdint>
#include <lvgl.h>

lv_obj_t *progress_bar(lv_obj_t *parent); // as wide as its parent
void progress_look(lv_obj_t *bar, int percent, uint32_t colour);

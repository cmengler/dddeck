// 480x272 maintenance list, and the wrench in the status screen's header that opens it.
#pragma once
#include <lvgl.h>
#include "bambuddy/model.h"
#include "ui/navigator.h"

extern const Screen maintenance_screen;

void tasks_create(lv_obj_t *header); // the wrench in `header`; the screen is made when opened
void tasks_draw_badge(const Snapshot &s);
void tasks_touched(); // puts off the idle timeout, and redraws

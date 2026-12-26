// The nozzle, the bed and the chamber side by side, on every status screen that has them.
#pragma once
#include <lvgl.h>
#include "bambuddy/model.h"

struct TemperatureRow {
  lv_obj_t *box = nullptr, *value[3] = {};
};

void make_temperatures(TemperatureRow &r, lv_obj_t *parent); // as wide as its parent
void draw_temperatures(TemperatureRow &r, const Snapshot &s);

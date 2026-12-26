// A filament's colour: a spool with its hole, or a plain dot.
#pragma once
#include "ui/parts.h"

lv_obj_t *spool_swatch(lv_obj_t *parent, uint32_t rgb);
lv_obj_t *swatch_dot(lv_obj_t *parent, int size, uint32_t rgb);
// With a thinner, lighter ring, which keeps black visible on the dark cards.
lv_obj_t *colour_dot(lv_obj_t *parent, int size, uint32_t rgb);

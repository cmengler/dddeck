// An icon in a ring, and the same over a headline and a line of text: an empty list, a question,
// or what has just been done.
#pragma once
#include "ui/icons.h"
#include "ui/parts.h"

struct RingLook {
  const lv_image_dsc_t *icon;
  uint32_t ground, ring, ink;
};

struct IconRing {
  lv_obj_t *circle = nullptr, *icon = nullptr;
};

IconRing icon_ring(lv_obj_t *parent, int size, const RingLook &look);
void ring_look(const IconRing &r, const RingLook &look);
// The words are added to what it returns, `gap` apart.
lv_obj_t *build_statement(lv_obj_t *parent, int h, const RingLook &look, int gap);

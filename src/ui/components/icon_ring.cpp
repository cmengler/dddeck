#include "ui/components/icon_ring.h"

IconRing icon_ring(lv_obj_t *parent, int size, const RingLook &look)
{
  IconRing r;
  r.circle = part(parent, 0, 0, size, size);
  paint(r.circle, look.ground, look.ring, size / 2);
  r.icon = ui_icon(r.circle, look.icon, look.ink);
  lv_obj_center(r.icon);
  return r;
}

void ring_look(const IconRing &r, const RingLook &look)
{
  lv_obj_set_style_border_color(r.circle, lv_color_hex(look.ring), 0);
  lv_obj_set_style_bg_color(r.circle, lv_color_hex(look.ground), 0);
  lv_image_set_src(r.icon, look.icon);
  lv_obj_set_style_image_recolor(r.icon, lv_color_hex(look.ink), 0);
}

lv_obj_t *build_statement(lv_obj_t *parent, int h, const RingLook &look, int gap)
{
  lv_obj_t *o = part(parent, 0, 0, INNER_W, h);
  lv_obj_set_flex_flow(o, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(o, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(o, print_px(gap), 0);
  icon_ring(o, 52, look);
  return o;
}

#include "ui/components/swatch.h"

lv_obj_t *swatch_dot(lv_obj_t *parent, int size, uint32_t rgb)
{
  lv_obj_t *o = part(parent, 0, 0, size, size);
  paint(o, rgb, C_CARET_OFF, size / 2);
  return o;
}

lv_obj_t *spool_swatch(lv_obj_t *parent, uint32_t rgb)
{
  lv_obj_t *swatch = swatch_dot(parent, 28, rgb);
  lv_obj_t *hole = part(swatch, 0, 0, 8, 8);
  paint(hole, C_PRINT_CARD, C_PRINT_CARD, 4);
  lv_obj_center(hole);
  return swatch;
}

lv_obj_t *colour_dot(lv_obj_t *parent, int size, uint32_t rgb)
{
  lv_obj_t *o = part(parent, 0, 0, size, size);
  paint(o, rgb, C_PRINT_OFF, size / 2);
  lv_obj_set_style_border_width(o, 1, 0);
  return o;
}

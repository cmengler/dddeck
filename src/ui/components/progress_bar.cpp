#include "ui/components/progress_bar.h"
#include "ui/metrics.h"
#include "ui/theme.h"

lv_obj_t *progress_bar(lv_obj_t *parent)
{
  lv_obj_t *bar = lv_bar_create(parent);
  lv_obj_set_size(bar, lv_pct(100), print_px(BAR_H));
  lv_bar_set_range(bar, 0, 100);
  lv_obj_set_style_bg_color(bar, lv_color_hex(C_PRINT_TRACK), LV_PART_MAIN);
  lv_obj_set_style_radius(bar, print_px(4), LV_PART_MAIN);
  lv_obj_set_style_radius(bar, print_px(4), LV_PART_INDICATOR);
  lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE);
  return bar;
}

void progress_look(lv_obj_t *bar, int percent, uint32_t colour)
{
  lv_bar_set_value(bar, percent, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(bar, lv_color_hex(colour), LV_PART_INDICATOR);
}

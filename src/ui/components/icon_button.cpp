#include "ui/components/icon_button.h"
#include "ui/metrics.h"
#include "ui/widgets.h"

void make_symbol(UiButton &b, lv_obj_t *parent, const char *symbol, void (*fire)(UiButton &), int tag, int x, int y, int w, int h)
{
  b = UiButton();
  ui_button_create(b, parent, fire, tag);
  place_button(b, x, y, w, h);
  ui_button_set(b, symbol, Kind::Quiet, false);
  quiet_look(b, C_TEXT);
}

lv_obj_t *make_header_icon(UiButton &b, lv_obj_t *header, const lv_image_dsc_t *icon, void (*fire)(UiButton &))
{
  ui_button_create(b, header, fire);
  lv_obj_set_size(b.btn, print_px(HEAD_H), print_px(HEAD_H));
  lv_obj_set_ext_click_area(b.btn, px(HEADER_ICON_REACH));
  lv_obj_add_flag(b.label, LV_OBJ_FLAG_HIDDEN); // an icon instead of words
  lv_obj_t *img = ui_icon(b.btn, icon, C_TEXT);
  lv_obj_center(img);
  ui_show(b.btn, false);
  header_button_look(b);
  return img;
}

void header_button_look(UiButton &b) { quiet_look(b, C_TEXT); }

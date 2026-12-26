#include "ui/components/header.h"
#include "ui/parts.h"

HeaderProps header_props(const char *title, void (*back)(UiButton &))
{
  HeaderProps p;
  p.title = title;
  p.back = back;
  return p;
}

Header make_header(lv_obj_t *screen, UiButton &back, const HeaderProps &p)
{
  Header h;
  h.box = part(screen, PAD, PAD, INNER_W, HEAD_H);
  make_symbol(back, h.box, p.symbol, p.back, 0, 0, 0, BACK_W, HEAD_H);
  lv_obj_t *names = part(h.box, BACK_W + PAD, 2, INNER_W - BACK_W - PAD - p.right, HEAD_H - 2);
  lv_obj_set_flex_flow(names, LV_FLEX_FLOW_COLUMN);
  h.title = text(names, Text::Title, C_TEXT, p.title, true);
  h.sub = text(names, Text::Caption, p.subColour, p.sub, true);
  return h;
}

lv_obj_t *make_screen()
{
  lv_obj_t *o = ui_box(lv_screen_active());
  lv_obj_set_style_bg_color(o, lv_color_hex(C_PRINT_BG), 0);
  return o;
}

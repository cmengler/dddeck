#include "ui/components/pager.h"
#include "ui/parts.h"

#include <cstdio>

void page_arrow_look(UiButton &b, bool on)
{
  ui_button_enable(b, on);
  quiet_look(b, on ? C_TEXT : C_CARET_OFF);
}

void page_arrow(UiButton &b, lv_obj_t *parent, const char *symbol, void (*fire)(UiButton &), int tag, int x, int y, int w, int h, bool on)
{
  make_symbol(b, parent, symbol, fire, tag, x, y, w, h);
  page_arrow_look(b, on);
}

void make_pager(Pager &p, lv_obj_t *parent, void (*fire)(UiButton &))
{
  p = Pager();
  lv_obj_t *rail = part(parent, INNER_W - RAIL_W, 0, RAIL_W, BODY_H);
  make_symbol(p.back, rail, LV_SYMBOL_UP, fire, -1, 0, 0, RAIL_W, ARROW_H);
  make_symbol(p.on, rail, LV_SYMBOL_DOWN, fire, 1, 0, BODY_H - ARROW_H, RAIL_W, ARROW_H);
  p.label = text(rail, Text::LabelSmall, C_PRINT_DIM, "");
  lv_obj_center(p.label);
}

void draw_pager(Pager &p, int page, int pages)
{
  page_arrow_look(p.back, page > 0);
  page_arrow_look(p.on, page + 1 < pages);
  char line[16];
  snprintf(line, sizeof(line), "%d/%d", page + 1, pages);
  say(p.label, line);
}

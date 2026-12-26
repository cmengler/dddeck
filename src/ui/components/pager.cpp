#include "ui/components/pager.h"
#include "ui/parts.h"

#include <cstdio>

int list_width(int pages) { return pages > 1 ? LIST_W : INNER_W; }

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

void page_mark(char *out, size_t size, int page, int pages) { snprintf(out, size, "%d/%d", page + 1, pages); }

void make_pager(Pager &p, lv_obj_t *parent, void (*fire)(UiButton &), int h, int arrowH)
{
  p = Pager();
  lv_obj_t *rail = p.rail = part(parent, INNER_W - RAIL_W, 0, RAIL_W, h);
  make_symbol(p.back, rail, LV_SYMBOL_UP, fire, -1, 0, 0, RAIL_W, arrowH);
  make_symbol(p.on, rail, LV_SYMBOL_DOWN, fire, 1, 0, h - arrowH, RAIL_W, arrowH);
  p.label = text(rail, Text::LabelSmall, C_PRINT_DIM, "");
  lv_obj_center(p.label);
}

void draw_pager(Pager &p, int page, int pages)
{
  ui_show(p.rail, pages > 1);
  page_arrow_look(p.back, page > 0);
  page_arrow_look(p.on, page + 1 < pages);
  char line[16];
  page_mark(line, sizeof(line), page, pages);
  say(p.label, line);
}

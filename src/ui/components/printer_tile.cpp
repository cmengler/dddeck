#include "ui/components/printer_tile.h"
#include "ui/components/card.h"
#include "ui/components/pager.h"
#include "ui/components/pill.h"
#include "ui/components/progress_bar.h"

#include <cstdio>

static const int TILE_H = (BODY_H - TILE_GAP) / 2;

PrinterTile make_printer_tile(lv_obj_t *parent, int i)
{
  PrinterTile t;
  t.box = card(parent, 0, i / 2 * (TILE_H + TILE_GAP), 0, TILE_H, false);
  lv_obj_set_style_pad_hor(t.box, print_px(12), 0);
  lv_obj_set_flex_flow(t.box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(t.box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(t.box, print_px(3), 0);
  t.name = text(t.box, Text::Title, C_TEXT, "", true);
  t.model = text(t.box, Text::Caption, C_PRINT_DIM, "", true);
  lv_obj_t *line = ui_plain(t.box);
  lv_obj_set_size(line, lv_pct(100), LV_SIZE_CONTENT);
  in_a_row(line, 6);
  lv_obj_set_flex_align(line, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  t.pill = make_pill(line, t.state);
  t.percent = text(line, Text::Title, C_TEXT, "");
  t.bar = progress_bar(t.box);
  return t;
}

void draw_printer_tile(PrinterTile &t, int i, int pages, const PrinterCard &p, bool picked, bool progress)
{
  const int w = (list_width(pages) - TILE_GAP) / 2;
  lv_obj_set_x(t.box, print_px(i % 2 * (w + TILE_GAP)));
  lv_obj_set_width(t.box, print_px(w));
  card_look(t.box, picked);
  say(t.name, p.name[0] ? p.name : "Printer");
  say(t.model, p.model);
  ui_show(t.model, p.model[0] != 0);
  printer_pill_look(t.pill, t.state, p.pill);

  const bool paused = p.pill == PrinterPill::Paused;
  const bool under = progress && (paused || p.pill == PrinterPill::Printing);
  ui_show(t.percent, under);
  ui_show(t.bar, under);
  if (!under) return;
  const int percent = p.progress < 0 ? 0 : p.progress > 100 ? 100 : (int)p.progress;
  char line[8];
  snprintf(line, sizeof(line), "%d%%", percent);
  say(t.percent, line);
  progress_look(t.bar, percent, paused ? C_PRINT_PAUSE_TEXT : C_PRINT_BLUE);
}

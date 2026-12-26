#include "ui/components/temperature_row.h"
#include "ui/parts.h"

#include <cstdio>

static int rounded_deg(float f) { return (int)(f < 0 ? f - 0.5f : f + 0.5f); }

void make_temperatures(TemperatureRow &r, lv_obj_t *parent)
{
  static const char *const names[3] = {"Nozzle", "Bed", "Chamber"};
  r.box = ui_plain(parent);
  lv_obj_set_size(r.box, lv_pct(100), print_px(36));
  lv_obj_set_flex_flow(r.box, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(r.box, print_px(6), 0);
  for (int i = 0; i < 3; i++) {
    lv_obj_t *o = ui_plain(r.box);
    lv_obj_set_flex_grow(o, 1);
    lv_obj_set_height(o, lv_pct(100));
    lv_obj_set_flex_flow(o, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(o, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(o, print_px(10), 0);
    paint(o, C_PRINT_CARD, C_PRINT_LINE, ROW_R);
    text(o, Text::Caption, C_PRINT_DIM, names[i]);
    r.value[i] = text(o, Text::RowTitle, C_TEXT, "");
    lv_label_set_long_mode(r.value[i], LV_LABEL_LONG_CLIP);
  }
}

void draw_temperatures(TemperatureRow &r, const Snapshot &s)
{
  const float degrees[3] = {s.nozzle, s.bed, s.chamber};
  char line[8];
  for (int i = 0; i < 3; i++) {
    snprintf(line, sizeof(line), "%d\xC2\xB0", rounded_deg(degrees[i]));
    say(r.value[i], line);
  }
}

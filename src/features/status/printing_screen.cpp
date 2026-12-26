#include "features/status/printing_screen.h"
#include "features/status/status_view.h"
#include "ui/components/progress_bar.h"
#include "ui/components/temperature_row.h"
#include "ui/fonts.h"
#include "ui/parts.h"

#include <cstdio>
#include <initializer_list>

// Two things at the ends of a line, on one baseline.
static lv_obj_t *ends(lv_obj_t *parent)
{
  lv_obj_t *o = ui_plain(parent);
  lv_obj_set_size(o, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(o, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(o, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  return o;
}

static lv_obj_t *clipped(lv_obj_t *label) // all of it, however wide
{
  lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
  return label;
}

void make_progress_card(ProgressCard &c, lv_obj_t *card)
{
  c.top = ends(card);
  c.state = text(c.top, Text::Headline, C_PRINT_BLUE, "");
  lv_obj_t *percent = ui_plain(c.top);
  lv_obj_set_size(percent, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(percent, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(percent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  c.percent = clipped(text(percent, Text::Headline, C_TEXT, ""));
  lv_obj_t *sign = text(percent, Text::LabelTiny, C_PRINT_DIM, "%");
  // Flex lines up the label boxes; the glyphs sit on different baselines inside those boxes.
  lv_obj_set_style_translate_y(sign, font_of(Text::LabelTiny)->base_line - font_of(Text::Headline)->base_line, 0);

  c.job = text(card, Text::Caption, C_PRINT_DIM, "", true);
  c.bar = progress_bar(card);
  c.foot = ends(card);
  c.left = clipped(text(c.foot, Text::Value, C_TEXT, ""));
  c.layers = text(c.foot, Text::Caption, C_PRINT_DIM, "");
}

void draw_progress_card(ProgressCard &c, const Snapshot &s, bool paused)
{
  char line[40];
  say(c.state, paused ? "Paused" : "Printing");
  lv_obj_set_style_text_color(c.state, lv_color_hex(paused ? C_PRINT_PAUSE_TEXT : C_PRINT_BLUE), 0);
  snprintf(line, sizeof(line), "%d", progress_percent(s));
  say(c.percent, line);
  // A missed answer greys the percent.
  lv_obj_set_style_text_color(c.percent, lv_color_hex(s.httpCode == 200 ? C_TEXT : C_GREY), 0);
  ui_show(c.job, s.job[0] != 0);
  if (s.job[0]) ui_set_text(c.job, s.job);
  progress_look(c.bar, progress_percent(s), paused ? C_PRINT_AMBER : C_PRINT_BLUE);
  format_left(line, sizeof(line), s);
  say(c.left, line);
  line[0] = 0;
  if (s.totalLayers > 0) snprintf(line, sizeof(line), "Layer %d/%d", s.layer, s.totalLayers);
  say(c.layers, line);
  ui_show(c.layers, line[0] != 0);
}

void show_progress_card(ProgressCard &c, bool on)
{
  for (lv_obj_t *o : {c.top, c.job, c.bar, c.foot}) ui_show(o, on);
}

static lv_obj_t *stack;
static ProgressCard progress;
static TemperatureRow temps;

static void build(lv_obj_t *body)
{
  stack = ui_plain(body);
  lv_obj_set_width(stack, lv_pct(100));
  lv_obj_set_flex_grow(stack, 1);
  lv_obj_set_flex_flow(stack, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(stack, print_px(6), 0);

  lv_obj_t *card = ui_plain(stack);
  lv_obj_set_width(card, lv_pct(100));
  lv_obj_set_flex_grow(card, 1);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_hor(card, print_px(12), 0);
  lv_obj_set_style_pad_ver(card, print_px(10), 0);
  paint(card, C_PRINT_CARD, C_PRINT_LINE, CARD_R);
  make_progress_card(progress, card);
  make_temperatures(temps, stack);
}

void printing_draw(lv_obj_t *body, const Snapshot &s)
{
  if (!stack) build(body);
  draw_progress_card(progress, s, false);
  draw_temperatures(temps, s);
}

void printing_drop()
{
  if (!stack) return;
  lv_obj_delete(stack);
  stack = nullptr;
}

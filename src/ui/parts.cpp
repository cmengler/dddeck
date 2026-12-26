// The pieces the Queue and the job editing screens are made of, as their mockup draws them.
#include "ui/parts.h"
#include "ui/fonts.h"
#include "ui/icons.h"
#include "ui/button_kind.h"

#include <cstdio>
#include <cstring>

void let_go()
{
  // Only when it is down. After a tap it is up already, and waiting would lose the next tap.
  lv_indev_t *finger = lv_indev_get_next(nullptr);
  if (lv_indev_get_state(finger) == LV_INDEV_STATE_PRESSED) lv_indev_wait_release(finger);
}

void say(lv_obj_t *label, const char *text)
{
  if (strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

lv_obj_t *words(lv_obj_t *parent, int weight, int size, uint32_t color)
{
  return ui_label(parent, sora_font(weight, size), color, 0, 0, 0);
}

lv_obj_t *part(lv_obj_t *parent, int x, int y, int w, int h)
{
  lv_obj_t *o = ui_plain(parent);
  lv_obj_set_pos(o, print_px(x), print_px(y));
  lv_obj_set_size(o, print_px(w), print_px(h));
  return o;
}

void paint(lv_obj_t *o, uint32_t bg, uint32_t border, int radius)
{
  lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, print_px(radius), 0);
  lv_obj_set_style_border_width(o, print_px(2), 0);
  lv_obj_set_style_border_color(o, lv_color_hex(border), 0);
}

void in_a_row(lv_obj_t *o, int gap)
{
  lv_obj_set_flex_flow(o, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(o, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(o, print_px(gap), 0);
}

lv_obj_t *make_pill(lv_obj_t *parent, lv_obj_t *&label)
{
  lv_obj_t *o = ui_plain(parent);
  lv_obj_set_size(o, LV_SIZE_CONTENT, print_px(20));
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, print_px(10), 0);
  lv_obj_set_style_pad_hor(o, print_px(8), 0);
  label = words(o, 700, 11, C_TEXT);
  lv_obj_set_width(label, LV_SIZE_CONTENT);
  lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
  lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);
  return o;
}

// A dark button with a thin border: Back, the page arrows, Edit and the moves.
void quiet_look(UiButton &b, uint32_t text)
{
  lv_obj_set_style_radius(b.btn, print_px(10), 0);
  lv_obj_set_style_bg_opa(b.btn, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(b.btn, lv_color_hex(C_PRINT_CARD), 0);
  lv_obj_set_style_border_width(b.btn, print_px(2), 0);
  lv_obj_set_style_border_color(b.btn, lv_color_hex(C_PRINT_LINE), 0);
  lv_obj_set_style_text_color(b.label, lv_color_hex(text), 0);
}

void make_symbol(UiButton &b, lv_obj_t *parent, const char *symbol, void (*fire)(UiButton &), int tag, int x, int y, int w, int h)
{
  b = UiButton();
  ui_button_create(b, parent, fire, tag);
  lv_obj_set_pos(b.btn, print_px(x), print_px(y));
  lv_obj_set_size(b.btn, print_px(w), print_px(h));
  ui_button_set(b, symbol, Kind::Quiet, false);
  quiet_look(b, C_TEXT);
}

void make_button(IconButton &k, lv_obj_t *parent, void (*fire)(UiButton &), int tag, int x, int y, int w, int h)
{
  k = IconButton();
  ui_button_create(k.b, parent, fire, tag);
  lv_obj_set_pos(k.b.btn, print_px(x), print_px(y));
  lv_obj_set_size(k.b.btn, print_px(w), print_px(h));
  k.icon = ui_icon(k.b.btn, &icon_hold, C_TEXT);
  lv_obj_add_flag(k.icon, LV_OBJ_FLAG_IGNORE_LAYOUT);
}

// Tap buttons are filled, hold buttons outlined in their own colour. `id` is the job it is for.
void draw_button(IconButton &k, const char *text, const lv_image_dsc_t *glyph, Kind kind, bool on, int id)
{
  const bool hold = kind != Kind::Quiet;
  ui_button_set(k.b, text, kind, hold, Icon::None, (uint64_t)(uint32_t)id);
  ui_button_enable(k.b, on);
  uint32_t color = C_TEXT;
  if (hold) {
    uint32_t border = !on ? C_PRINT_TRACK : kind == Kind::Stop ? C_PRINT_STOP : C_PRINT_PAUSE;
    color = !on ? C_PRINT_OFF : kind == Kind::Stop ? C_PRINT_STOP_TEXT : C_PRINT_BTN_TEXT;
    ui_outline_button(k.b, border, color, sora_font(600, kind == Kind::Stop ? 16 : 15));
  } else {
    if (!on) color = C_PRINT_OFF;
    quiet_look(k.b, color);
    lv_obj_set_style_text_font(k.b.label, sora_font(600, 15), 0);
  }
  ui_place_icon(k.b, k.icon, glyph, color);
}

lv_obj_t *middle(lv_obj_t *label)
{
  lv_obj_set_width(label, lv_pct(100));
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  return label;
}

// An icon in a ring over a headline and a line of text: the empty list and the remove question.
lv_obj_t *build_statement(lv_obj_t *parent, int h, const lv_image_dsc_t *glyph, uint32_t bg, uint32_t ring, uint32_t ink, int gap)
{
  lv_obj_t *o = part(parent, 0, 0, INNER_W, h);
  lv_obj_set_flex_flow(o, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(o, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(o, print_px(gap), 0);
  lv_obj_t *circle = part(o, 0, 0, 52, 52);
  paint(circle, bg, ring, 26);
  lv_obj_center(ui_icon(circle, glyph, ink));
  return o;
}

// Anything that is not a button but can be tapped: cards, tiles, rows, switches.
static void tapped(lv_event_t *e)
{
  static bool swallowed = false;
  if (lv_event_get_code(e) == LV_EVENT_PRESSED) swallowed = ui_touch_wakes();
  else if (lv_event_get_code(e) == LV_EVENT_CLICKED && !swallowed)
    ((TapFn)lv_event_get_user_data(e))((int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target_obj(e)));
}

void on_tap(lv_obj_t *o, TapFn fn, int index)
{
  lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_user_data(o, (void *)(intptr_t)index);
  lv_obj_add_event_cb(o, tapped, LV_EVENT_PRESSED, (void *)fn);
  lv_obj_add_event_cb(o, tapped, LV_EVENT_CLICKED, (void *)fn);
}

lv_obj_t *text(lv_obj_t *parent, int weight, int size, uint32_t color, const char *s, bool wide)
{
  lv_obj_t *l = words(parent, weight, size, color);
  lv_label_set_text(l, s);
  lv_obj_set_width(l, wide ? lv_pct(100) : LV_SIZE_CONTENT);
  return l;
}

lv_obj_t *column(lv_obj_t *parent, int gap) // takes what width its row leaves
{
  lv_obj_t *o = ui_plain(parent);
  lv_obj_set_size(o, 0, LV_SIZE_CONTENT);
  lv_obj_set_flex_grow(o, 1);
  lv_obj_set_flex_flow(o, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(o, print_px(gap), 0);
  return o;
}

lv_obj_t *card(lv_obj_t *parent, int x, int y, int w, int h, bool picked)
{
  lv_obj_t *o = part(parent, x, y, w, h);
  paint(o, picked ? C_PICKED : C_PRINT_CARD, picked ? C_PRINT_TEAL : C_PRINT_LINE, 12);
  return o;
}

void page_arrow(UiButton &b, lv_obj_t *parent, const char *symbol, void (*fire)(UiButton &), int tag, int x, int y, int w, int h, bool on)
{
  make_symbol(b, parent, symbol, fire, tag, x, y, w, h);
  ui_button_enable(b, on);
  quiet_look(b, on ? C_TEXT : C_CARET_OFF);
}

void page_rail(UiButton (&b)[2], lv_obj_t *parent, void (*fire)(UiButton &), int page, int pages)
{
  const int x = INNER_W - RAIL_W;
  page_arrow(b[0], parent, LV_SYMBOL_UP, fire, -1, x, 0, RAIL_W, ARROW_H, page > 0);
  page_arrow(b[1], parent, LV_SYMBOL_DOWN, fire, 1, x, BODY_H - ARROW_H, RAIL_W, ARROW_H, page + 1 < pages);
  char line[16];
  snprintf(line, sizeof(line), "%d/%d", page + 1, pages);
  lv_obj_t *middle = part(parent, x, ARROW_H, RAIL_W, BODY_H - 2 * ARROW_H);
  lv_obj_center(text(middle, 600, 12, C_PRINT_DIM, line));
}

lv_obj_t *spool_swatch(lv_obj_t *parent, uint32_t rgb)
{
  lv_obj_t *swatch = part(parent, 0, 0, 28, 28);
  paint(swatch, rgb, C_CARET_OFF, 14);
  lv_obj_t *hole = part(swatch, 0, 0, 8, 8);
  paint(hole, C_PRINT_CARD, C_PRINT_CARD, 4);
  lv_obj_center(hole);
  return swatch;
}

void list_note(lv_obj_t *parent, int w, const char *line)
{
  lv_obj_t *o = part(parent, 0, 0, w, BODY_H);
  paint(o, C_PRINT_BG, C_PRINT_TRACK, 12);
  lv_obj_t *l = middle(words(o, 400, 12, C_PRINT_DIM));
  lv_label_set_text(l, line);
  lv_obj_center(l);
}

void printer_pill(lv_obj_t *parent, PrinterPill pill)
{
  static const struct {
    const char *text;
    uint32_t bg, ink;
  } state[] = {{"Printing", 0x0F1D33, 0x4C9AFF}, {"Paused", C_PRINT_LOST_BG, C_PRINT_PAUSE_TEXT}, {"Error", C_PRINT_ERR_BG, C_PRINT_STOP_TEXT},
               {"Idle", 0x102418, C_PRINT_OK}, {"Offline", C_PRINT_LOST_BG, C_PRINT_PAUSE_TEXT}}; // in the order of PrinterPill
  lv_obj_t *label, *o = make_pill(parent, label);
  lv_label_set_text(label, state[(int)pill].text);
  lv_obj_set_style_bg_color(o, lv_color_hex(state[(int)pill].bg), 0);
  lv_obj_set_style_text_color(label, lv_color_hex(state[(int)pill].ink), 0);
}

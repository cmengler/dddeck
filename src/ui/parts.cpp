#include "ui/parts.h"
#include "ui/fonts.h"
#include "ui/backlight.h"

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

lv_obj_t *words(lv_obj_t *parent, Text style, uint32_t color)
{
  return ui_label(parent, font_of(style), color, 0, 0, 0);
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
  lv_obj_set_style_border_width(o, print_px(BORDER), 0);
  lv_obj_set_style_border_color(o, lv_color_hex(border), 0);
}

void in_a_row(lv_obj_t *o, int gap)
{
  lv_obj_set_flex_flow(o, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(o, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(o, print_px(gap), 0);
}

lv_obj_t *middle(lv_obj_t *label)
{
  lv_obj_set_width(label, lv_pct(100));
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  return label;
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

lv_obj_t *text(lv_obj_t *parent, Text style, uint32_t color, const char *s, bool wide)
{
  lv_obj_t *l = words(parent, style, color);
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

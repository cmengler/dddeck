#include "ui/components/button.h"
#include "ui/fonts.h"
#include "ui/metrics.h"
#include "ui/widgets.h"

static void shape(UiButton &b, uint32_t border, uint32_t ink)
{
  lv_obj_set_style_border_width(b.btn, print_px(BORDER), 0);
  lv_obj_set_style_border_color(b.btn, lv_color_hex(border), 0);
  lv_obj_set_style_text_color(b.label, lv_color_hex(ink), 0);
  lv_obj_set_style_radius(b.btn, print_px(ROW_R), 0);
}

static void words_of(UiButton &b, Text style)
{
  lv_obj_set_style_text_font(b.label, font_of(style), 0);
  if (b.fill) lv_obj_set_style_radius(b.fill, print_px(ROW_R), 0);
}

void ui_outline_button(UiButton &b, uint32_t border, uint32_t ink, Text style)
{
  lv_obj_set_style_bg_opa(b.btn, LV_OPA_TRANSP, 0);
  shape(b, border, ink);
  words_of(b, style);
}

void ui_fill_button(UiButton &b, uint32_t fill, uint32_t ink, Text style)
{
  lv_obj_set_style_bg_opa(b.btn, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(b.btn, lv_color_hex(fill), 0);
  shape(b, fill, ink);
  words_of(b, style);
}

void quiet_look(UiButton &b, uint32_t ink)
{
  lv_obj_set_style_bg_opa(b.btn, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(b.btn, lv_color_hex(C_PRINT_CARD), 0);
  shape(b, C_PRINT_LINE, ink);
}

void ui_place_icon(UiButton &b, lv_obj_t *icon, const lv_image_dsc_t *glyph, uint32_t color)
{
  if (!glyph) {
    ui_show(icon, false);
    lv_obj_center(b.label);
    return;
  }
  lv_image_set_src(icon, glyph);
  lv_obj_set_style_image_recolor(icon, lv_color_hex(color), 0);
  ui_show(icon, true);
  lv_obj_update_layout(b.btn);
  int gap = print_px(8);
  int total = lv_obj_get_width(icon) + gap + lv_obj_get_width(b.label);
  int x = (lv_obj_get_width(b.btn) - total) / 2;
  if (x < print_px(8)) x = print_px(8);
  lv_obj_align(icon, LV_ALIGN_LEFT_MID, x, 0);
  lv_obj_align(b.label, LV_ALIGN_LEFT_MID, x + lv_obj_get_width(icon) + gap, 0);
}

void place_button(UiButton &b, int x, int y, int w, int h)
{
  lv_obj_set_pos(b.btn, print_px(x), print_px(y));
  lv_obj_set_size(b.btn, print_px(w), print_px(h));
}

void make_button(IconButton &k, lv_obj_t *parent, void (*fire)(UiButton &), int tag, int x, int y, int w, int h)
{
  k = IconButton();
  ui_button_create(k.b, parent, fire, tag);
  place_button(k.b, x, y, w, h);
  k.icon = ui_icon(k.b.btn, &icon_hold, C_TEXT);
  lv_obj_add_flag(k.icon, LV_OBJ_FLAG_IGNORE_LAYOUT);
}

void draw_button(IconButton &k, const char *text, const lv_image_dsc_t *glyph, Kind kind, bool on, int id)
{
  const bool hold = kind != Kind::Quiet;
  ui_button_set(k.b, text, kind, hold, Icon::None, (uint64_t)(uint32_t)id);
  ui_button_enable(k.b, on);
  uint32_t color = C_TEXT;
  if (hold) {
    uint32_t border = !on ? C_PRINT_TRACK : kind == Kind::Stop ? C_PRINT_STOP : C_PRINT_PAUSE;
    color = !on ? C_PRINT_OFF : kind == Kind::Stop ? C_PRINT_STOP_TEXT : C_PRINT_BTN_TEXT;
    ui_outline_button(k.b, border, color, kind == Kind::Stop ? Text::ButtonMedium : Text::ButtonSmall);
  } else {
    if (!on) color = C_PRINT_OFF;
    quiet_look(k.b, color);
    lv_obj_set_style_text_font(k.b.label, font_of(Text::ButtonSmall), 0);
  }
  ui_place_icon(k.b, k.icon, glyph, color);
}

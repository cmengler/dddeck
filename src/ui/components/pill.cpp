#include "ui/components/pill.h"

lv_obj_t *make_pill(lv_obj_t *parent, lv_obj_t *&label)
{
  lv_obj_t *o = ui_plain(parent);
  lv_obj_set_size(o, LV_SIZE_CONTENT, print_px(20));
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, print_px(10), 0);
  lv_obj_set_style_pad_hor(o, print_px(8), 0);
  label = words(o, Text::Pill, C_TEXT);
  lv_obj_set_width(label, LV_SIZE_CONTENT);
  lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
  lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);
  return o;
}

void pill_look(lv_obj_t *pill, lv_obj_t *label, uint32_t bg, uint32_t ink)
{
  lv_obj_set_style_bg_color(pill, lv_color_hex(bg), 0);
  lv_obj_set_style_text_color(label, lv_color_hex(ink), 0);
}

void printer_pill_look(lv_obj_t *pill, lv_obj_t *label, PrinterPill state)
{
  static const struct {
    const char *text;
    uint32_t bg, ink;
  } look[] = {{"Printing", C_INFO_BG, C_INFO_TEXT}, {"Paused", C_PRINT_LOST_BG, C_PRINT_PAUSE_TEXT}, {"Error", C_PRINT_ERR_BG, C_PRINT_STOP_TEXT},
              {"Idle", C_GOOD_BG, C_PRINT_OK}, {"Offline", C_PRINT_LOST_BG, C_PRINT_PAUSE_TEXT}}; // in the order of PrinterPill
  say(label, look[(int)state].text);
  pill_look(pill, label, look[(int)state].bg, look[(int)state].ink);
}

void printer_pill(lv_obj_t *parent, PrinterPill pill)
{
  lv_obj_t *label, *o = make_pill(parent, label);
  printer_pill_look(o, label, pill);
}

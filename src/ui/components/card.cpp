#include "ui/components/card.h"

lv_obj_t *card(lv_obj_t *parent, int x, int y, int w, int h, bool picked)
{
  lv_obj_t *o = part(parent, x, y, w, h);
  card_look(o, picked);
  return o;
}

void card_look(lv_obj_t *box, bool picked)
{
  paint(box, picked ? C_PICKED : C_PRINT_CARD, picked ? C_PRINT_TEAL : C_PRINT_LINE, CARD_R);
}

lv_obj_t *list_row(lv_obj_t *parent, int x, int y, int w, int h, int pad, int gap, bool picked)
{
  lv_obj_t *o = card(parent, x, y, w, h, picked);
  lv_obj_set_style_radius(o, print_px(ROW_R), 0);
  lv_obj_set_style_pad_hor(o, print_px(pad), 0);
  in_a_row(o, gap);
  return o;
}

lv_obj_t *list_note(lv_obj_t *parent, const char *line, int h)
{
  lv_obj_t *o = part(parent, 0, 0, INNER_W, h);
  paint(o, C_PRINT_BG, C_PRINT_TRACK, CARD_R);
  lv_obj_set_style_pad_hor(o, print_px(12), 0);
  lv_obj_t *l = middle(words(o, Text::Hint, C_PRINT_DIM));
  lv_label_set_text(l, line);
  lv_obj_center(l);
  return o;
}

void note_say(lv_obj_t *note, const char *line) { say(lv_obj_get_child(note, 0), line); }

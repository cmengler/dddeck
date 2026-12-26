// The boxes things stand in: a card, a row of a list, and a box with a line instead of rows.
#pragma once
#include "ui/parts.h"

lv_obj_t *card(lv_obj_t *parent, int x, int y, int w, int h, bool picked);
void card_look(lv_obj_t *box, bool picked);
// With the smaller corners. Its parts stand side by side, `gap` apart, `pad` from its ends.
lv_obj_t *list_row(lv_obj_t *parent, int x, int y, int w, int h, int pad, int gap, bool picked = false);
void list_note(lv_obj_t *parent, int w, const char *line);

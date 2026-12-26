// Up and down through a list's pages, with the page between them: "2/5".
#pragma once
#include "ui/components/icon_button.h"

struct Pager {
  UiButton back, on; // tags -1 and 1
  lv_obj_t *label = nullptr;
};

void page_arrow_look(UiButton &b, bool on);
void page_arrow(UiButton &b, lv_obj_t *parent, const char *symbol, void (*fire)(UiButton &), int tag, int x, int y, int w, int h, bool on);
void make_pager(Pager &p, lv_obj_t *parent, void (*fire)(UiButton &)); // at the right of a list's body
void draw_pager(Pager &p, int page, int pages);

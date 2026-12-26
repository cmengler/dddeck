// Up and down through a list's pages, with the page between them: "2/5". With only one page there
// is nothing here, and the rows take the whole width.
#pragma once
#include <cstddef>
#include "ui/components/icon_button.h"

struct Pager {
  UiButton back, on; // tags -1 and 1
  lv_obj_t *rail = nullptr, *label = nullptr;
};

int list_width(int pages); // of the rows beside it
void page_arrow_look(UiButton &b, bool on);
void page_arrow(UiButton &b, lv_obj_t *parent, const char *symbol, void (*fire)(UiButton &), int tag, int x, int y, int w, int h, bool on);
void page_mark(char *out, size_t size, int page, int pages); // "2/5", on every screen with pages
// At the right of a list that is `h` high.
void make_pager(Pager &p, lv_obj_t *parent, void (*fire)(UiButton &), int h = BODY_H, int arrowH = ARROW_H);
void draw_pager(Pager &p, int page, int pages);

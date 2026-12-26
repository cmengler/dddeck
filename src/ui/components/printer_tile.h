// A printer in a list of them: its name, model and state, and how far its print is.
#pragma once
#include "bambuddy/model.h"
#include "ui/parts.h"

static const int TILE_GAP = 6; // between tiles, four to a page in two columns

struct PrinterTile {
  lv_obj_t *box = nullptr, *name, *model, *pill, *state, *percent, *bar;
};

// Tile `i` of the page. draw_printer_tile() gives it its width.
PrinterTile make_printer_tile(lv_obj_t *parent, int i);
void draw_printer_tile(PrinterTile &t, int i, int pages, const PrinterCard &p, bool picked, bool progress);

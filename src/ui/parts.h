// The pieces the Queue and the job editing screens are made of. All sizes are mockup pixels.
#pragma once
#include "ui/ui_internal.h"
#include "ui/button_kind.h"

static const uint32_t C_PICKED = 0x12262A; // behind what is chosen, with a teal border
static const int PAD = 8, HEAD_H = 40, TOP = 54, BODY_H = 210, INNER_W = 464;
// A list of rows or cards, with the page buttons on its right.
static const int RAIL_W = 48, ARROW_H = 56, LIST_W = INNER_W - RAIL_W - 8;

struct IconButton {
  UiButton b;
  lv_obj_t *icon = nullptr;
};

// Before the screen changes under a finger: one still down must not go on to press what comes next.
void let_go();
void say(lv_obj_t *label, const char *text); // sets it, when it says something else
lv_obj_t *words(lv_obj_t *parent, int weight, int size, uint32_t color);
lv_obj_t *part(lv_obj_t *parent, int x, int y, int w, int h);
void paint(lv_obj_t *o, uint32_t bg, uint32_t border, int radius);
void in_a_row(lv_obj_t *o, int gap);
lv_obj_t *middle(lv_obj_t *label); // centred, over the parent's width
lv_obj_t *make_pill(lv_obj_t *parent, lv_obj_t *&label);
void quiet_look(UiButton &b, uint32_t text);
void make_symbol(UiButton &b, lv_obj_t *parent, const char *symbol, void (*fire)(UiButton &), int tag, int x, int y, int w, int h);
void make_button(IconButton &k, lv_obj_t *parent, void (*fire)(UiButton &), int tag, int x, int y, int w, int h);
void draw_button(IconButton &k, const char *text, const lv_image_dsc_t *glyph, Kind kind, bool on, int id);
lv_obj_t *build_statement(lv_obj_t *parent, int h, const lv_image_dsc_t *glyph, uint32_t bg, uint32_t ring, uint32_t ink, int gap);

// For screens that are made again for every draw. ui_update never draws under a finger, so no
// press is lost to it.
typedef void (*TapFn)(int);
void on_tap(lv_obj_t *o, TapFn fn, int index); // cards, tiles, rows: what is not a button but can be tapped
lv_obj_t *text(lv_obj_t *parent, int weight, int size, uint32_t color, const char *s, bool wide = false);
lv_obj_t *column(lv_obj_t *parent, int gap); // takes what width its row leaves
lv_obj_t *card(lv_obj_t *parent, int x, int y, int w, int h, bool picked);
void page_arrow(UiButton &b, lv_obj_t *parent, const char *symbol, void (*fire)(UiButton &), int tag, int x, int y, int w, int h, bool on);
void page_rail(UiButton (&b)[2], lv_obj_t *parent, void (*fire)(UiButton &), int page, int pages); // tag: -1 back, 1 on
lv_obj_t *spool_swatch(lv_obj_t *parent, uint32_t rgb);
void list_note(lv_obj_t *parent, int w, const char *line); // a box instead of the rows
void printer_pill(lv_obj_t *parent, PrinterPill pill);

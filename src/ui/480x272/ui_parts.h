// The pieces the Queue and the job editing screens are made of. All sizes are mockup pixels.
#pragma once
#include "ui/480x272/ui_internal.h"

static const int PAD = 8, HEAD_H = 40, TOP = 54, BODY_H = 210, INNER_W = 464;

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

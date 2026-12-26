// The small steps screens and components are built with. All sizes are mockup pixels.
#pragma once
#include "ui/metrics.h"
#include "ui/theme.h"
#include "ui/widgets.h"

// Before the screen changes under a finger: one still down must not go on to press what comes next.
void let_go();
void say(lv_obj_t *label, const char *text); // sets it, when it says something else
lv_obj_t *words(lv_obj_t *parent, Text style, uint32_t color);
lv_obj_t *text(lv_obj_t *parent, Text style, uint32_t color, const char *s, bool wide = false);
lv_obj_t *middle(lv_obj_t *label); // centred, over the parent's width
lv_obj_t *part(lv_obj_t *parent, int x, int y, int w, int h);
void paint(lv_obj_t *o, uint32_t bg, uint32_t border, int radius);
void in_a_row(lv_obj_t *o, int gap);
lv_obj_t *column(lv_obj_t *parent, int gap); // takes what width its row leaves

// For what is not a button but can be tapped: cards, tiles, rows.
typedef void (*TapFn)(int);
void on_tap(lv_obj_t *o, TapFn fn, int index);

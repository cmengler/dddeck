// A word on a rounded ground of its own colour.
#pragma once
#include "bambuddy/model.h"
#include "ui/parts.h"

lv_obj_t *make_pill(lv_obj_t *parent, lv_obj_t *&label);
void pill_look(lv_obj_t *pill, lv_obj_t *label, uint32_t bg, uint32_t ink);
void printer_pill(lv_obj_t *parent, PrinterPill pill);
void printer_pill_look(lv_obj_t *pill, lv_obj_t *label, PrinterPill state);

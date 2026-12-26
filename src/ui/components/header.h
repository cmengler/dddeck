// The top of a screen: Back or Close, the title and a smaller line under it.
#pragma once
#include "ui/components/icon_button.h"

struct HeaderProps {
  const char *title = "", *sub = "";
  uint32_t subColour = C_PRINT_DIM;
  const char *symbol = LV_SYMBOL_LEFT;
  void (*back)(UiButton &) = nullptr;
  int right = 0; // what is kept free at the right, for something else there
};

struct Header {
  lv_obj_t *box = nullptr, *title = nullptr, *sub = nullptr;
};

HeaderProps header_props(const char *title, void (*back)(UiButton &));
Header make_header(lv_obj_t *screen, UiButton &back, const HeaderProps &p);
lv_obj_t *make_screen(); // a whole screen in the ground colour all of them share

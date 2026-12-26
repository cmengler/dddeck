// The screen as pixels in memory, saved as pictures.
#pragma once
#include <lvgl.h>
#include <string>
#include <vector>

// As on the panel: LVGL draws a tenth of the screen at a time, and each strip is "sent" to
// the frame, so strip rendering gets exercised too. Both hold 16-bit pixels.
extern std::vector<uint16_t> frame, strip;

void flush_strip(lv_display_t *d, const lv_area_t *a, uint8_t *px);
extern lv_display_t *shotDisplay;

// The screenshot, then the same screen with its touch targets framed (targets/), and the
// checks on what it shows (checks.cpp).
bool save(const std::string &dir, const char *name);

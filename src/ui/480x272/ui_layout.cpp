// 480x272 layout. Shared behaviour stays in ui/core and ui/logic.
// Sizes for this screen: the unit grid still used by filament, maintenance, printers,
// messages and calibration, and the Montserrat sizes those screens pick.
#include "ui/480x272/ui_internal.h"

UiMetrics ui;

static const int BASE_W = 320, BASE_H = 240; // the screen the layout was drawn for: 1 unit = 1 px

int px(int units)
{
  int v = units * ui.scale;
  return v >= 0 ? (v + 128) / 256 : -((-v + 128) / 256);
}

int print_px(int mockPx)
{
  int v = mockPx * ui.h;
  return v >= 0 ? (v + 136) / 272 : -((-v + 136) / 272);
}

// The Montserrat sizes built into this firmware (LV_FONT_MONTSERRAT_nn in the build flags),
// smallest first.
static const struct {
  int size;
  const lv_font_t *font;
} built[] = {
    {14, &lv_font_montserrat_14},
    {16, &lv_font_montserrat_16},
    {22, &lv_font_montserrat_22},
    {32, &lv_font_montserrat_32},
};

// The biggest built-in size that is no taller than `units`; the smallest there is when none fits.
static const lv_font_t *font_for(int units)
{
  const int want = px(units), count = sizeof(built) / sizeof(built[0]);
  const lv_font_t *best = built[0].font;
  for (int i = 1; i < count; i++)
    if (built[i].size <= want) best = built[i].font;
  return best;
}

void ui_layout_begin(int w, int h)
{
  ui.w = w;
  ui.h = h;
  // As many pixels per unit as fit both ways, so the 320x240 layout always fits on the screen;
  // what is left over is extra units of width or height, which the screens stretch into.
  int sx = w * 256 / BASE_W, sy = h * 256 / BASE_H;
  ui.scale = sx < sy ? sx : sy;
  ui.uw = w * 256 / ui.scale;
  ui.uh = h * 256 / ui.scale;
  ui.tiny = font_for(12);
  ui.small = font_for(14);
  ui.medium = font_for(20);
  ui.large = font_for(28);
}

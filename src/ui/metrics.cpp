// Sizes for this screen: the unit grid still used by filament, maintenance, printers,
// messages and calibration, and the Montserrat sizes those screens pick.
#include "ui/metrics.h"
#include "ui/fonts.h"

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
  ui.tiny = plain_font(12);
  ui.small = plain_font(14);
  ui.medium = plain_font(20);
  ui.large = plain_font(28);
}

#include "ui/backlight.h"
#include "ui/session.h"
#include "platform/display.h"

static const uint8_t BRIGHT = 100, DIM = 35; // backlight, percent

void ui_set_dimmed(bool on)
{
  if (on == ui_session.dimmed) return;
  ui_session.dimmed = on;
  display_brightness(on ? DIM : BRIGHT);
}

void ui_touched() { ui_session.activeAt = millis() | 1; }

uint32_t ui_idle_ms()
{
  // `activeAt` is made odd, so just after a touch it can lie a millisecond ahead of the clock.
  const uint32_t idle = millis() - ui_session.activeAt;
  return idle < 0x80000000u ? idle : 0;
}

bool ui_touch_wakes()
{
  ui_touched();
  if (!ui_session.dimmed) return false;
  ui_set_dimmed(false);
  return true;
}

// Resistive touch: XPT2046 with a chip select (TOUCH_CS) and an interrupt line (TOUCH_IRQ)
// on its own SPI bus (TOUCH_CLK, TOUCH_MISO, TOUCH_MOSI). Gives raw readings, so the panel
// needs calibrating.
#include "platform/board.h"
#if TOUCH_XPT2046

#include <SPI.h>
#include <XPT2046_Touchscreen.h>

#include "platform/drivers/drivers.h"

#ifndef TOUCH_ROTATION
#define TOUCH_ROTATION 1
#endif

// Arduino_ESP32QSPI claims SPI2 (Arduino's FSPI on the S3). Touch takes SPI3 (HSPI).
static SPIClass touchSpi(HSPI);

static XPT2046_Touchscreen touch(TOUCH_CS, TOUCH_IRQ);

void touch_begin()
{
  touchSpi.begin(TOUCH_CLK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS);
  touch.begin(touchSpi);
  touch.setRotation(TOUCH_ROTATION);
}

bool touch_read(int &x, int &y)
{
  if (!touch.tirqTouched() || !touch.touched()) return false;
  TS_Point p = touch.getPoint();
  x = p.x;
  y = p.y;
  return true;
}

#endif

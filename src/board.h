// The JC4827W543 board, as boards/jc4827w543.ini describes it with -D flags. This header
// checks that the description is complete; it holds no pins itself.
// Firmware only: the UI, the simulator and the tests take the screen size at run time.
#pragma once

#if !defined(SCREEN_W) || !defined(SCREEN_H)
#error "No board: SCREEN_W and SCREEN_H come from boards/jc4827w543.ini"
#endif

// Board profile inherited by custom build environments.
#ifndef BOARD_ENV
#error "No BOARD_ENV: set the physical board profile in boards/jc4827w543.ini"
#endif

#ifndef PANEL_NV3041A
#define PANEL_NV3041A 0
#endif
#if PANEL_NV3041A != 1
#error "The board's file must pull in the NV3041A panel driver"
#endif

#ifndef TOUCH_XPT2046
#define TOUCH_XPT2046 0
#endif
#ifndef TOUCH_GT911
#define TOUCH_GT911 0
#endif
#if TOUCH_XPT2046 + TOUCH_GT911 != 1
#error "The board's file must pull in GT911 or XPT2046 touch"
#endif

// Resistive touch reports raw controller readings, which calibration maps to the screen.
// A capacitive controller reports pixels on its own grid and needs none.
#define TOUCH_NEEDS_CALIBRATION TOUCH_XPT2046

// How a capacitive controller's grid lies on the screen: first X and Y change places, then
// each can run the other way.
#ifndef TOUCH_SWAP_XY
#define TOUCH_SWAP_XY 0
#endif
#ifndef TOUCH_MIRROR_X
#define TOUCH_MIRROR_X 0
#endif
#ifndef TOUCH_MIRROR_Y
#define TOUCH_MIRROR_Y 0
#endif
#if !TOUCH_NEEDS_CALIBRATION && !(defined(TOUCH_SDA) && defined(TOUCH_SCL))
#error "I2C touch needs TOUCH_SDA and TOUCH_SCL"
#endif

#if TOUCH_NEEDS_CALIBRATION && \
    !(defined(TOUCH_CAL_X0) && defined(TOUCH_CAL_X1) && defined(TOUCH_CAL_Y0) && defined(TOUCH_CAL_Y1))
#error "Resistive touch needs TOUCH_CAL_X0/X1/Y0/Y1: typical raw readings at the left, right, top and bottom edge"
#endif

// Rows LVGL draws at a time; the draw buffer is this many rows of the screen, in static RAM.
#ifndef DRAW_BUF_ROWS
#define DRAW_BUF_ROWS (SCREEN_H / 10)
#endif

// 1: one full frame in PSRAM, flushed in one go. A strip at a time leaves a seam on the NV3041A.
#ifndef DRAW_BUF_IN_PSRAM
#define DRAW_BUF_IN_PSRAM 0
#endif

// Backlight on a PWM pin. Leave BACKLIGHT_PIN out when the panel driver switches the light.
#ifdef BACKLIGHT_PIN
#ifndef BACKLIGHT_CHANNEL
#define BACKLIGHT_CHANNEL 0
#endif
#endif

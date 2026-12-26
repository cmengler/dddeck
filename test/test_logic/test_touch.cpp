// Touch calibration.
#include "support.h"
#include "tests.h"

#include "platform/touch_cal.h"

static const int INSET = 20;

static int screenW = 480, screenH = 272; // the maths takes the screen's size; the tests try several

// A pretend touch panel: what it reports for a screen point, with optional mirrored or swapped axes.
static void raw_of(int sx, int sy, bool flipX, bool flipY, bool swap, long &rx, long &ry)
{
  long x = (flipX ? 3700 : 200) + (long)sx * (flipX ? -3500 : 3500) / (screenW - 1);
  long y = (flipY ? 3800 : 240) + (long)sy * (flipY ? -3560 : 3560) / (screenH - 1);
  rx = swap ? y : x;
  ry = swap ? x : y;
}

static void four_taps(bool flipX, bool flipY, bool swap, long rx[4], long ry[4])
{
  const int target[4][2] = {{INSET, INSET},
                            {screenW - 1 - INSET, INSET},
                            {screenW - 1 - INSET, screenH - 1 - INSET},
                            {INSET, screenH - 1 - INSET}};
  for (int i = 0; i < 4; i++) raw_of(target[i][0], target[i][1], flipX, flipY, swap, rx[i], ry[i]);
}

static void every_orientation()
{
  for (int mode = 0; mode < 8; mode++) {
    bool flipX = mode & 1, flipY = mode & 2, swap = mode & 4;
    long rx[4], ry[4];
    four_taps(flipX, flipY, swap, rx, ry);
    TouchCal cal;
    TEST_ASSERT_TRUE(touch_cal_solve(rx, ry, INSET, screenW, screenH, cal));
    TEST_ASSERT_EQUAL(swap, cal.swap);

    // Every point on the screen must land within 2 px of where the finger is.
    for (int sx = 0; sx < screenW; sx += 29)
      for (int sy = 0; sy < screenH; sy += 23) {
        long x, y;
        raw_of(sx, sy, flipX, flipY, swap, x, y);
        int px, py;
        touch_cal_apply(cal, screenW, screenH, (int)x, (int)y, px, py);
        TEST_ASSERT_INT_WITHIN(2, sx, px);
        TEST_ASSERT_INT_WITHIN(2, sy, py);
      }
  }
}

static void test_calibration_every_orientation()
{
  static const int sizes[][2] = {{480, 272}, {320, 240}, {480, 320}, {800, 480}, {240, 320}};
  for (auto &size : sizes) {
    screenW = size[0];
    screenH = size[1];
    every_orientation();
  }
  screenW = 480;
  screenH = 272;
}

static void test_calibration_refuses_nonsense()
{
  TouchCal cal;
  long sameX[4] = {2000, 2010, 1990, 2005}, sameY[4] = {2000, 1995, 2005, 2000};
  TEST_ASSERT_FALSE(touch_cal_solve(sameX, sameY, INSET, screenW, screenH, cal)); // one spot tapped four times

  long rx[4], ry[4];
  four_taps(false, false, false, rx, ry);
  rx[2] -= 1200;
  TEST_ASSERT_FALSE(touch_cal_solve(rx, ry, INSET, screenW, screenH, cal)); // one corner far off
}

static void test_touch_is_clamped_to_the_screen()
{
  TouchCal cal = {200, 3700, 240, 3800, false};
  int x, y;
  touch_cal_apply(cal, screenW, screenH, 0, 4095, x, y);
  TEST_ASSERT_EQUAL_INT(0, x);
  TEST_ASSERT_EQUAL_INT(screenH - 1, y);
}

// Capacitive touch: a controller that reports the panel's own portrait grid (240 wide, 320
// tall), on a screen shown in landscape.
static void test_touch_grid_is_turned_to_the_screen()
{
  int x, y;
  // Turned a quarter one way: the portrait grid's top-right corner is the screen's top-left.
  x = 239, y = 0;
  touch_orient(320, 240, true, false, true, x, y);
  TEST_ASSERT_EQUAL_INT(0, x);
  TEST_ASSERT_EQUAL_INT(0, y);
  x = 0, y = 319; // portrait bottom-left = screen bottom-right
  touch_orient(320, 240, true, false, true, x, y);
  TEST_ASSERT_EQUAL_INT(319, x);
  TEST_ASSERT_EQUAL_INT(239, y);
  // Turned the other way: the portrait grid's bottom-left corner is the screen's top-left.
  x = 0, y = 319;
  touch_orient(320, 240, true, true, false, x, y);
  TEST_ASSERT_EQUAL_INT(0, x);
  TEST_ASSERT_EQUAL_INT(0, y);
  // Not turned at all: untouched, but never off the screen.
  x = 100, y = 50;
  touch_orient(320, 240, false, false, false, x, y);
  TEST_ASSERT_EQUAL_INT(100, x);
  TEST_ASSERT_EQUAL_INT(50, y);
  x = 400, y = -3;
  touch_orient(320, 240, false, false, false, x, y);
  TEST_ASSERT_EQUAL_INT(319, x);
  TEST_ASSERT_EQUAL_INT(0, y);
}

void run_touch_tests()
{
  RUN_TEST(test_calibration_every_orientation);
  RUN_TEST(test_calibration_refuses_nonsense);
  RUN_TEST(test_touch_is_clamped_to_the_screen);
  RUN_TEST(test_touch_grid_is_turned_to_the_screen);
}

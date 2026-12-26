#include "sim/state.h"

#include <chrono>
#include <cstdio>

#include "platform/display.h"
#include "ui/panel.h"

Snapshot cur;
bool live = false;
bool ledR, ledG, ledB;
int restAfterMs = 0;
static uint32_t skipped = 0, quietSince = 0;
bool fingerDown = false; // a pretend finger, for screenshots of pressed buttons
bool virtualClock = false;
uint32_t virtualMs = 0;

uint32_t millis()
{
  if (virtualClock) return virtualMs;
  using namespace std::chrono;
  static const auto start = steady_clock::now();
  uint32_t real = (uint32_t)duration_cast<milliseconds>(steady_clock::now() - start).count();
  if (fingerDown || !restAfterMs) quietSince = real;
  else if (real - quietSince > (uint32_t)restAfterMs) {
    skipped += 61000;
    quietSince = real;
  }
  return real + skipped;
}

void display_led(bool r, bool g, bool b)
{
  ledR = r;
  ledG = g;
  ledB = b;
}

int backlight = 100;
void display_brightness(uint8_t percent) { backlight = percent; }
int settingsAsked = 0;

void panel_restart(bool intoSettings)
{
  settingsAsked += intoSettings;
  printf("[sim] the panel would restart%s\n", intoSettings ? " into its settings screen" : "");
}

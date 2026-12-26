// How a button looks, by what it does. Apart from button.h, so the code that decides what a
// screen offers needs no LVGL.
#pragma once
#include <cstdint>

enum class Kind : uint8_t { Go, Neutral, Stop, Quiet };
enum class Icon : uint8_t { None, Pause, Play, Stop };

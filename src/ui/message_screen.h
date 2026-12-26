// Screens that only say something: start-up and setup messages, a code to scan, and the crosses
// of the touch calibration. One at a time, in front of everything but the notice.
#pragma once
#include <lvgl.h>

// A full-screen message; draws at once. `waiting` adds a spinner, which only turns while
// display_loop() is being called.
void ui_message(const char *title, const char *body, bool waiting = false);

// A message screen for something to join or open from a phone: a QR code, and beside it the
// same thing as text to type, in two labelled lines. Draws at once.
struct CodeScreen {
  const char *title = "";
  const char *qr = "";     // what the QR code holds
  const char *label1 = "", *value1 = "";
  const char *label2 = "", *value2 = "";
  const char *note = "";   // a last small line
};
void ui_code(const CodeScreen &c);

// Buttons along the bottom of the message or code screen now showing; nullptr for none. They
// only work while display_loop() is being called.
void ui_message_buttons(const char *a, const char *b = nullptr);
int ui_message_pressed(); // 1 or 2, once, after that button was tapped; else 0

void ui_calibrate(int step, int total, int x, int y); // a cross to tap at x,y; draws at once

// `cover` takes away what is on screen when one of these comes in front of it.
void ui_message_begin(void (*cover)());
bool ui_message_showing(); // not the calibration
void ui_message_drop();    // takes a message and the calibration away

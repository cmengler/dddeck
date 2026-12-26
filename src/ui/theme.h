// How everything looks: colours, text styles, sizes and spacing, by role. Screens and components
// take them from here, so a change is made once. Not for use outside the UI.
#pragma once
#include <stdint.h>

// Colours, by role. Every fill keeps C_TEXT at a contrast of 4.5:1 or more.
static const uint32_t C_BG = 0x101418, C_TEXT = 0xECEFF1, C_DIM = 0x90A4AE;
// Disabled page and scroll carets. Darker than C_DIM so an unavailable arrow recedes.
static const uint32_t C_CARET_OFF = 0x3A4658;
// The wide printing screen, from its 480x272 mockup.
static const uint32_t C_PRINT_BG = 0x0B0F14, C_PRINT_CARD = 0x121820, C_PRINT_LINE = 0x1C2430;
static const uint32_t C_PRINT_DIM = 0x8B98A9, C_PRINT_BLUE = 0x2F8CFF, C_PRINT_AMBER = 0xE08A1E;
static const uint32_t C_PRINT_PAUSE = 0x1E5FC0, C_PRINT_TRACK = 0x243040, C_PRINT_WRENCH = 0x8A4B05;
static const uint32_t C_PRINT_STOP = 0xB3261E, C_PRINT_STOP_TEXT = 0xFF9A92;
static const uint32_t C_PRINT_TEAL = 0x4FD1C5, C_PRINT_PAUSE_TEXT = 0xFFB454, C_PRINT_OK = 0x7DDC9A;
static const uint32_t C_PRINT_FAIL = 0xFF9A92, C_PRINT_WAIT = 0xA9B5C5, C_PRINT_JOB_DIM = 0x7D8A9C;
static const uint32_t C_PRINT_ERR_BG = 0x2A1311, C_PRINT_ERR_TITLE = 0xFFB4AB;
static const uint32_t C_PRINT_LOST_BG = 0x3A2606, C_PRINT_QUEUE = 0x1A2230;
static const uint32_t C_PRINT_QUIET = 0x2A3441, C_PRINT_QUIET_TEXT = 0xD3DCE8;
static const uint32_t C_PRINT_BTN_TEXT = 0x8FB4F0;
static const uint32_t C_PRINT_OFF = 0x6B7A8D; // the words on a button that can't be pressed now
static const uint32_t C_BLUE = 0x1A62C2, C_AMBER = 0x9C5700, C_GREEN = 0x2A722E, C_RED = 0xC62828, C_GREY = 0x455A64;
static const uint32_t C_OK_TEXT = 0x81C784, C_BAD_TEXT = 0xFF8A80, C_WARN_TEXT = 0xFFB74D;
static const uint32_t C_CHIP = 0x263238, C_ROW = 0x1B2228, C_LIT = 0xF2C037, C_BAR = 0x2196F3;
// What a held button fills with, per kind: a lighter shade of its own colour.
static const uint32_t C_FILL_GO = 0x43A047, C_FILL_NEUTRAL = 0x3B82E0, C_FILL_QUIET = 0x607D8B;

// Grounds, borders and words of one meaning, for pills, rings, tiles and rows.
static const uint32_t C_PICKED = 0x12262A; // behind what is chosen, with a teal border
static const uint32_t C_INFO_BG = 0x0F1D33, C_INFO_LINE = 0x1E4A8A, C_INFO_TEXT = 0x4C9AFF;     // printing now
static const uint32_t C_GOOD_BG = 0x102418, C_GOOD_LINE = 0x2A6F3E, C_GOOD_TEXT = 0x8FE0A8;     // done, ready
static const uint32_t C_TEAL_BG = 0x0E2523, C_TEAL_LINE = 0x1F5C58, C_TEAL_FILL = 0x1F5F5A;     // the filament is there
static const uint32_t C_TEAL_PASSED = 0x2A6F6B; // a step already taken
static const uint32_t C_WARM_BG = 0x251D0A, C_WARM_LINE = 0x5A4A1A;                             // the queue, on Home
static const uint32_t C_MISS_BG = 0x2A1D08, C_MISS_TEXT = 0xFFD9A0;                             // no slot, or a wrong one
static const uint32_t C_STAGED_BG = 0x1C1733, C_STAGED_TEXT = 0xB39DFF;                         // waits to be started by hand
static const uint32_t C_NEXT_OFF = 0x17233A; // a filled button that can't be pressed now
static const uint32_t C_ROW_ON = 0x1B324E;   // C_ROW with the blue accent laid over it
static const uint32_t C_BRIGHT = 0xF2F5F9, C_WHITE = 0xFFFFFF;

// ---- text, by role, the headings in order of size. ui/fonts.h gives the font of each.
enum class Text : uint8_t {
  Number,      // one that is typed in, on its own
  Statement,   // the headline of a screen that says one thing
  Question,    // and of one that asks or confirms
  Headline,    // a status card's state; a large value
  Title,       // a screen's name; the name on a card
  RowTitle,    // the first line of a row
  CellTitle,   // the name in a narrow cell
  Mark,        // a slot's name, a place in the queue
  Pill,
  Button,      // the words on a button
  Value,       // a time or an amount
  Label, LabelSmall, LabelTiny, // short words beside or under something
  Caps,        // a kicker in capitals
  Body, BodySmall, Hint, Caption, // running words, from large to small
};

// ---- sizes and spacing, in pixels of the 480x272 mockups
static const int PAD = 8;       // around a screen
static const int HEAD_H = 40;   // the header, and the buttons in it
static const int BACK_W = 44;
static const int TOP = 54;      // where the body starts
static const int BODY_H = 210, INNER_W = 464;
static const int BUTTON_H = 48; // a main button along the bottom
// A list of rows or cards, with the page buttons on its right.
static const int RAIL_W = 48, ARROW_H = 56, LIST_W = INNER_W - RAIL_W - 8;
static const int CARD_R = 12, ROW_R = 10; // corners: cards; rows, tiles and buttons
static const int BORDER = 2;
static const int BAR_H = 7;

static const uint32_t HOLD_MS = 1500; // for anything that starts a print or can't be undone

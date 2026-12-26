#include "ui/message_screen.h"
#include "ui/button.h"
#include "ui/components/button.h"
#include "ui/components/header.h"
#include "ui/fonts.h"
#include "ui/metrics.h"
#include "ui/notice.h"
#include "ui/parts.h"
#include "ui/session.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>

static const int HEADER = 40; // units
static const int BUTTONS_Y = 272 - PAD - BUTTON_H;

static lv_obj_t *msgBox, *calBox;
static lv_obj_t *lblMsgTitle, *msgMid, *spinner, *lblMsgBody, *codeBox, *qrFrame, *qr, *lblCode[5], *msgBtnRow;
static UiButton btnMsg[2];
static int msgPressed = 0;
static lv_obj_t *lblCal, *crossH, *crossV;
static void nothing() {}
static void (*cover)() = nothing;

// The calibration cross: odd sizes in pixels, so it has a centre pixel.
#define CROSS_LEN (px(33) | 1)
#define CROSS_THICK (px(3) | 1)

// A row of buttons side by side, sharing the width.
static lv_obj_t *button_row(lv_obj_t *parent, int y)
{
  lv_obj_t *row = part(parent, PAD, y, INNER_W, BUTTON_H);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(row, print_px(8), 0);
  return row;
}

// The largest style the words fit in, from `from` down.
static const lv_font_t *fit(const char *words, int width, int lines, Text from)
{
  for (Text style : {Text::Statement, Text::Headline, Text::Title}) {
    if (style < from) continue; // they are in order of size
    int widest;
    if (ui_text_lines(words, font_of(style), width, &widest) <= lines && widest <= width) return font_of(style);
  }
  return font_of(Text::Body);
}

static void message_fire(UiButton &b) { msgPressed = b.tag; }

// The message and code screens, and the calibration screen below, are made when they are shown
// and taken away when the status screen comes back: LVGL's memory is small, and only one of
// them and the status screen is ever needed at a time.
static void build_message()
{
  if (msgBox) return;
  const int W = ui.uw, H = ui.uh;
  msgBox = make_screen();
  for (UiButton &b : btnMsg) b = UiButton();
  lblMsgTitle = text(msgBox, Text::Title, C_TEXT, "");
  lv_obj_set_pos(lblMsgTitle, print_px(PAD + 4), print_px(PAD + 8));

  // A plain message: its words in the middle, under a spinner when the panel is waiting.
  msgMid = ui_plain(msgBox);
  lv_obj_set_pos(msgMid, px(10), px(HEADER));
  lv_obj_set_width(msgMid, px(W - 20));
  lv_obj_set_flex_flow(msgMid, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(msgMid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(msgMid, px(12), 0);
#if LV_USE_SPINNER
  spinner = lv_spinner_create(msgMid);
  lv_spinner_set_anim_params(spinner, 1200, 240);
  lv_obj_set_size(spinner, px(34), px(34));
  lv_obj_set_style_arc_width(spinner, px(4), LV_PART_MAIN);
  lv_obj_set_style_arc_width(spinner, px(4), LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(spinner, lv_color_hex(C_PRINT_TRACK), LV_PART_MAIN);
  lv_obj_set_style_arc_color(spinner, lv_color_hex(C_PRINT_BLUE), LV_PART_INDICATOR);
  lv_obj_remove_flag(spinner, LV_OBJ_FLAG_CLICKABLE);
#else
  spinner = ui_plain(msgMid);
#endif
  lblMsgBody = lv_label_create(msgMid);
  lv_obj_set_width(lblMsgBody, lv_pct(100));
  lv_obj_set_style_text_color(lblMsgBody, lv_color_hex(C_TEXT), 0);
  lv_obj_set_style_text_align(lblMsgBody, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(lblMsgBody, LV_LABEL_LONG_WRAP);

  // Something to join or open: a QR code, and beside it the same as text, large enough to type from.
  codeBox = ui_plain(msgBox);
  lv_obj_set_pos(codeBox, px(10), px(HEADER + 4));
  lv_obj_set_size(codeBox, px(W - 20), px(H - HEADER - 4));
  const int QR = 92, COL = QR + 12 + 8;
  qrFrame = ui_plain(codeBox); // the white margin a QR code needs around it
  lv_obj_set_size(qrFrame, px(QR + 12), px(QR + 12));
  lv_obj_set_style_bg_color(qrFrame, lv_color_white(), 0);
  lv_obj_set_style_bg_opa(qrFrame, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(qrFrame, px(4), 0);
#if LV_USE_QRCODE
  qr = lv_qrcode_create(qrFrame);
  lv_qrcode_set_size(qr, px(QR));
  lv_qrcode_set_dark_color(qr, lv_color_black());
  lv_qrcode_set_light_color(qr, lv_color_white());
  lv_obj_center(qr);
#endif
  const int y[5] = {0, 16, 44, 60, 94};
  for (int i = 0; i < 5; i++) lblCode[i] = ui_label(codeBox, font_of(Text::Body), i == 1 || i == 3 ? C_TEXT : C_PRINT_DIM, COL, y[i], W - 20 - COL);

  msgBtnRow = button_row(msgBox, BUTTONS_Y);
  for (int i = 0; i < 2; i++) {
    ui_button_create(btnMsg[i], msgBtnRow, message_fire, i + 1);
    lv_obj_set_height(btnMsg[i].btn, lv_pct(100));
    lv_obj_set_flex_grow(btnMsg[i].btn, 1);
  }
  ui_show(msgBtnRow, false);
}

static void drop_message()
{
  if (!msgBox) return;
  lv_obj_delete(msgBox); // never reached from one of its own buttons, so it can go at once
  msgBox = nullptr;
  msgPressed = 0;
}

static void build_calibration()
{
  if (calBox) return;
  const int W = ui.uw;
  const int wide = W - 20;       // the full width, inside a margin of 10
  const int mid = 0;
  calBox = make_screen();
  lv_obj_t *calTitle = ui_label(calBox, font_of(Text::Headline), C_TEXT, 10, mid + 84, wide);
  lv_obj_set_style_text_align(calTitle, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(calTitle, "Touch calibration");
  lblCal = lv_label_create(calBox);
  lv_obj_set_style_text_font(lblCal, font_of(Text::Body), 0);
  lv_obj_set_style_text_color(lblCal, lv_color_hex(C_PRINT_DIM), 0);
  lv_obj_set_pos(lblCal, px(10), px(mid + 114));
  lv_obj_set_width(lblCal, px(wide));
  lv_label_set_long_mode(lblCal, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(lblCal, LV_TEXT_ALIGN_CENTER, 0);
  for (lv_obj_t **line : {&crossH, &crossV}) {
    *line = ui_plain(calBox);
    lv_obj_set_style_bg_color(*line, lv_color_hex(C_LIT), 0);
    lv_obj_set_style_bg_opa(*line, LV_OPA_COVER, 0);
  }
  lv_obj_set_size(crossH, CROSS_LEN, CROSS_THICK);
  lv_obj_set_size(crossV, CROSS_THICK, CROSS_LEN);
}

static void drop_calibration()
{
  if (!calBox) return;
  lv_obj_delete(calBox);
  calBox = nullptr;
}

static void show_message_screen(const char *title, bool code)
{
  build_message();
  drop_calibration();
  lv_label_set_text(lblMsgTitle, title);
  ui_show(msgMid, !code);
  ui_show(codeBox, code);
  ui_show(msgBtnRow, false);
  msgPressed = 0;
  cover();
  ui_session.shownSeq = UINT32_MAX; // the status screen redraws when it comes back
}

// The middle of a plain message: as tall as the room above the buttons, when there are any.
static void size_message(bool buttons)
{
  lv_obj_set_height(msgMid, print_px(buttons ? BUTTONS_Y - 8 : 272 - PAD) - px(HEADER));
}

void ui_message(const char *title, const char *body, bool waiting)
{
  show_message_screen(title, false);
  ui_show(spinner, waiting);
  // A short message is worth reading from a step away; a long one has to fit.
  lv_obj_set_style_text_font(lblMsgBody, fit(body, px(ui.uw - 20), 3, Text::Headline), 0);
  lv_label_set_text(lblMsgBody, body);
  size_message(false);
  lv_refr_now(nullptr);
}

void ui_code(const CodeScreen &c)
{
  show_message_screen(c.title, true);
#if LV_USE_QRCODE
  lv_qrcode_update(qr, c.qr, strlen(c.qr));
#endif
  const char *text[5] = {c.label1, c.value1, c.label2, c.value2, c.note};
  lv_obj_update_layout(codeBox);
  for (int i = 0; i < 5; i++) {
    // The two values are what gets typed: as large as fits beside the code.
    if (i == 1 || i == 3) {
      const lv_font_t *f = fit(text[i], lv_obj_get_width(lblCode[i]), 1, i == 3 ? Text::Statement : Text::Headline);
      lv_obj_set_style_text_font(lblCode[i], f, 0);
      lv_obj_set_height(lblCode[i], lv_font_get_line_height(f));
    }
    lv_label_set_text(lblCode[i], text[i]);
  }
  lv_refr_now(nullptr);
}

void ui_message_buttons(const char *a, const char *b)
{
  if (!msgBox) return; // no message screen is showing
  const char *text[2] = {a, b};
  ui_show(msgBtnRow, a || b);
  for (int i = 0; i < 2; i++) ui_show(btnMsg[i].btn, text[i] != nullptr);
  lv_obj_update_layout(msgBtnRow);
  for (int i = 0; i < 2; i++)
    if (text[i]) {
      ui_button_set(btnMsg[i], text[i], Kind::Quiet, false);
      ui_outline_button(btnMsg[i], C_PRINT_QUIET, C_PRINT_QUIET_TEXT, Text::Button);
    }
  size_message(a || b);
  msgPressed = 0;
  lv_refr_now(nullptr);
}

int ui_message_pressed()
{
  int p = msgPressed;
  msgPressed = 0;
  return p;
}

// x and y are in pixels: the calibration works on the panel's own grid.
void ui_calibrate(int step, int total, int x, int y)
{
  char buf[80];
  snprintf(buf, sizeof(buf), "Tap the centre of the cross (%d of %d).\nA fingernail or stylus works best.", step, total);
  build_calibration();
  drop_message();
  lv_label_set_text(lblCal, buf);
  lv_obj_set_pos(crossH, x - CROSS_LEN / 2, y - CROSS_THICK / 2);
  lv_obj_set_pos(crossV, x - CROSS_THICK / 2, y - CROSS_LEN / 2);
  cover();
  ui_notice_hide(); // nothing may cover the cross or the text
  ui_session.shownSeq = UINT32_MAX;
  lv_refr_now(nullptr);
}

void ui_message_begin(void (*coverUp)()) { cover = coverUp; }

bool ui_message_showing() { return msgBox != nullptr; }

void ui_message_drop()
{
  drop_message();
  drop_calibration();
}

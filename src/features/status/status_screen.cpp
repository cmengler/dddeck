#include "features/status/status_screen.h"
#include "features/status/panel_screen.h"
#include "features/status/printing_screen.h"
#include "bambuddy/command_rules.h"
#include "ui/button.h"
#include "ui/button_kind.h"
#include "ui/command.h"
#include "ui/fonts.h"
#include "ui/icons.h"
#include "ui/metrics.h"
#include "ui/session.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <Arduino.h>

static lv_obj_t *mainBox, *header, *nameCol, *lblName, *lblModel, *body, *btnRow;
static UiButton btn[MAX_ACTIONS];
static Action actions[MAX_ACTIONS];
static int actionCount = 0;
static ViewOptions options;

// ---------------------------------------------------------------- the buttons

static uint64_t action_id(const Action &a) { return (uint64_t(a.cmd) << 32) | uint32_t(a.arg); }

static void draw_buttons()
{
  for (int i = 0; i < MAX_ACTIONS; i++) {
    ui_show(btn[i].btn, i < actionCount);
    if (i >= actionCount) continue;
    const Action &a = actions[i];
    // Beside a main button a quiet one is narrower; two of equal weight share the row.
    lv_obj_set_flex_grow(btn[i].btn, a.kind == Kind::Quiet && actionCount > 1 ? 2 : 3);
  }
  lv_obj_update_layout(btnRow);
  for (int i = 0; i < actionCount; i++) {
    const Action &a = actions[i];
    bool under_way = ui_pending(a.cmd, a.arg);
    ui_button_set(btn[i], under_way ? a.pending : a.text, a.kind, a.hold, under_way ? Icon::None : a.icon, action_id(a));
    // Nothing can be pressed while a command is under way, or while Bambuddy isn't answering.
    ui_button_enable(btn[i], ui_can_write() && command_target({a.cmd, a.arg, a.arg2}, ui_session.rendered).printer);
  }
}

static void action_fire(UiButton &b)
{
  if (b.tag >= actionCount) return;
  const Action a = actions[b.tag];
  ui_send(a.cmd, a.arg, a.arg2);
  draw_buttons(); // at once: the finger may still be down, which holds back the full redraw
}

static lv_obj_t *btnSym[MAX_ACTIONS];
static lv_obj_t *btnHold[MAX_ACTIONS];

static void style_print_buttons()
{
  for (int i = 0; i < actionCount; i++) {
    UiButton &b = btn[i];
    const Action &a = actions[i];
    bool under_way = ui_pending(a.cmd, a.arg);
    lv_obj_set_style_radius(b.btn, print_px(ROW_R), 0);
    if (b.fill) lv_obj_set_style_radius(b.fill, print_px(ROW_R), 0);
    // Sora has no pause/play glyphs, so those stay in Montserrat. Stop uses the mockup hold hand.
    if (!btnSym[i]) {
      btnSym[i] = lv_label_create(b.btn);
      lv_obj_set_style_text_font(btnSym[i], ui.medium, 0);
    }
    if (!btnHold[i]) {
      btnHold[i] = b.lit[1] = ui_icon(b.btn, &icon_hold, C_PRINT_STOP_TEXT);
      lv_obj_add_flag(btnHold[i], LV_OBJ_FLAG_IGNORE_LAYOUT);
    }
    const char *symbol = under_way ? ""
                         : a.icon == Icon::Pause ? LV_SYMBOL_PAUSE
                         : a.icon == Icon::Play  ? LV_SYMBOL_PLAY
                                                 : "";
    bool holdIcon = !under_way && a.kind == Kind::Stop;
    lv_label_set_text(btnSym[i], symbol);
    lv_label_set_text(b.label, under_way ? a.pending : a.text);
    lv_obj_set_style_text_font(btnSym[i], ui.small, 0);
    if (b.kind == Kind::Stop) {
      lv_obj_set_style_bg_opa(b.btn, LV_OPA_TRANSP, 0);
      lv_obj_set_style_border_width(b.btn, print_px(2), 0);
      lv_obj_set_style_border_color(b.btn, lv_color_hex(b.enabled ? C_PRINT_STOP : C_GREY), 0);
      lv_obj_set_style_text_color(b.label, lv_color_hex(b.enabled ? C_PRINT_STOP_TEXT : C_DIM), 0);
      lv_obj_set_style_text_color(btnSym[i], lv_color_hex(b.enabled ? C_PRINT_STOP_TEXT : C_DIM), 0);
      lv_obj_set_style_image_recolor(btnHold[i], lv_color_hex(b.enabled ? C_PRINT_STOP_TEXT : C_DIM), 0);
      lv_obj_set_style_text_font(b.label, font_of(Text::Button), 0);
    } else {
      lv_obj_set_style_bg_opa(b.btn, LV_OPA_COVER, 0);
      lv_obj_set_style_bg_color(b.btn, lv_color_hex(b.enabled ? C_PRINT_PAUSE : C_GREY), 0);
      lv_obj_set_style_border_width(b.btn, print_px(2), 0);
      lv_obj_set_style_border_color(b.btn, lv_color_hex(b.enabled ? C_PRINT_PAUSE : C_GREY), 0);
      lv_obj_set_style_text_color(b.label, lv_color_hex(C_TEXT), 0);
      lv_obj_set_style_text_color(btnSym[i], lv_color_hex(C_TEXT), 0);
      lv_obj_set_style_text_font(b.label, font_of(Text::Button), 0);
    }
    lv_obj_update_layout(b.btn);
    int gap = print_px(8);
    lv_obj_t *mark = holdIcon ? btnHold[i] : btnSym[i];
    bool marked = holdIcon || *symbol;
    int markW = marked ? lv_obj_get_width(mark) : 0;
    int total = markW + (marked ? gap : 0) + lv_obj_get_width(b.label);
    int x = (lv_obj_get_width(b.btn) - total) / 2;
    lv_obj_align(mark, LV_ALIGN_LEFT_MID, x, 0);
    lv_obj_align(b.label, LV_ALIGN_LEFT_MID, x + markW + (marked ? gap : 0), 0);
    ui_show(btnSym[i], !holdIcon && *symbol != 0);
    ui_show(btnHold[i], holdIcon);
  }
}

// ---------------------------------------------------------------- the screen

static lv_obj_t *row_of(lv_obj_t *parent, int gap)
{
  lv_obj_t *r = ui_plain(parent);
  lv_obj_set_width(r, lv_pct(100));
  lv_obj_set_height(r, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(r, px(gap), 0);
  return r;
}

void status_create(void (*left)(lv_obj_t *header), void (*right)(lv_obj_t *header))
{
  mainBox = ui_box(lv_screen_active());
  lv_obj_set_style_bg_color(mainBox, lv_color_hex(C_PRINT_BG), 0);

  // Header: the printer's name takes what the buttons on both sides leave.
  header = row_of(mainBox, 8);
  lv_obj_set_size(header, ui.w, print_px(40));
  lv_obj_set_style_pad_hor(header, print_px(8), 0);
  lv_obj_set_style_pad_column(header, print_px(8), 0);
  lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  left(header);
  nameCol = ui_plain(header);
  lv_obj_set_height(nameCol, LV_SIZE_CONTENT);
  lv_obj_set_flex_grow(nameCol, 1);
  lv_obj_set_style_min_width(nameCol, 0, 0);
  lv_obj_set_flex_flow(nameCol, LV_FLEX_FLOW_COLUMN);
  lblName = ui_label(nameCol, font_of(Text::Title), C_TEXT, 0, 0, 0);
  lv_obj_set_width(lblName, lv_pct(100));
  lblModel = ui_label(nameCol, font_of(Text::Caption), C_PRINT_DIM, 0, 0, 0);
  lv_obj_set_width(lblModel, lv_pct(100));
  ui_show(lblModel, false);
  right(header);

  body = ui_plain(mainBox);
  lv_obj_set_pos(body, print_px(8), print_px(8) + print_px(40) + print_px(6));
  lv_obj_set_width(body, ui.w - 2 * print_px(8));
  lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(body, print_px(6), 0);
  // The printing cards are made when that layout is shown, and removed again when it is
  // not: the filament and maintenance screens need the memory, and both stay up with this one.

  btnRow = ui_plain(mainBox); // placed when it is drawn
  lv_obj_set_flex_flow(btnRow, LV_FLEX_FLOW_ROW);
  for (int i = 0; i < MAX_ACTIONS; i++) {
    ui_button_create(btn[i], btnRow, action_fire, i);
    lv_obj_set_height(btn[i].btn, lv_pct(100));
    lv_obj_set_flex_grow(btn[i].btn, 1);
    ui_show(btn[i].btn, false);
  }
  panel_create(mainBox);
  panel_set_options(&options);
  ui_show(mainBox, false);
}

static void hide_printing()
{
  printing_drop();
  ui_show(body, false);
  ui_show(btnRow, false);
  for (lv_obj_t *sym : btnSym) if (sym) ui_show(sym, false);
  for (lv_obj_t *hold : btnHold) if (hold) ui_show(hold, false);
}

PanelView status_view(const Snapshot &s) { return resolveView(s, options); }

void status_hide()
{
  panel_hide();
  ui_show(mainBox, false);
}

void status_drop_print() { printing_drop(); }

bool status_showing() { return !lv_obj_has_flag(mainBox, LV_OBJ_FLAG_HIDDEN); }

void status_draw(PanelView view, const Snapshot &s, const char *model)
{
  if (view == PanelView::Offline || view == PanelView::CheckSettings) { // the whole screen says so
    printing_drop();
    ui_show(mainBox, false);
    panel_draw(view, s);
    return;
  }
  ui_show(mainBox, true);
  ui_show(body, true);

  int headerH = print_px(40);
  int pad = print_px(8);
  lv_obj_set_size(header, ui.w, headerH);
  lv_obj_set_y(header, print_px(8));
  lv_obj_set_pos(body, pad, print_px(8) + headerH + print_px(6));
  lv_obj_set_width(body, ui.w - 2 * pad);
  lv_obj_set_style_pad_row(body, print_px(6), 0);
  int buttons = print_px(48);
  lv_obj_set_height(body, ui.h - (print_px(8) + headerH + print_px(6)) - print_px(6) - buttons - print_px(8));
  lv_obj_set_pos(btnRow, pad, ui.h - print_px(8) - buttons);
  lv_obj_set_size(btnRow, ui.w - 2 * pad, buttons);
  lv_obj_set_style_pad_column(btnRow, print_px(8), 0);

  ui_show(lblModel, model[0] != 0);
  if (model[0]) ui_set_text(lblModel, model);
  lv_obj_update_layout(lblName);
  lv_obj_set_style_text_font(lblName, font_of(Text::Title), 0);
  ui_set_text(lblName, s.name);

  if (view == PanelView::Printing) {
    panel_hide();
    ui_show(body, true);
    actionCount = pick_panel_actions(PanelView::Printing, s, actions);
    printing_draw(body, s);
    ui_show(btnRow, actionCount > 0);
    draw_buttons();
    style_print_buttons();
    return;
  }

  hide_printing();
  panel_draw(view, s);
}

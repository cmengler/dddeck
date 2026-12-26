// The status screen, and which screen is up. What the status screen shows is decided in
// status_view.cpp and drawn in printing_screen.cpp and panel_screen.cpp.
#include "app/ui_app.h"
#include "bambuddy/api.h"
#include "platform/display.h"
#include "ui/fonts.h"
#include "ui/icons.h"
#include "ui/message_screen.h"
#include "ui/panel.h"
#include "ui/ui_internal.h"
#include "features/status/status_view.h"
#include "features/filament/assign_screen.h"
#include "features/home/home_screen.h"
#include "features/status/panel_screen.h"
#include "features/status/printing_screen.h"
#include "bambuddy/command_rules.h"
#include "ui/button_kind.h"

#include <initializer_list>

static const uint32_t PRESS_FREEZE_MS = 5000; // a finger this long is not mid-hold any more
static const uint32_t PENDING_NOTICE_MS = 12000; // longer than any request can take
static const uint32_t DIM_AFTER_MS = 60000;
static const int NOTICE_H = 40; // units

static lv_obj_t *mainBox;
// status screen
static lv_obj_t *header, *nameCol, *lblName, *lblModel, *body;
static lv_obj_t *btnRow;
static UiButton btn[MAX_ACTIONS];
static Action actions[MAX_ACTIONS];
static int actionCount = 0;
static uint32_t shownToast = 0, pressedSince = 0;
static PanelView panelView = PanelView::Offline;
static ViewOptions options;
static Roster latestRoster;
static bool bootDecided = false;
static uint32_t shownRoster = UINT32_MAX;
static int waitPrinter = 0; // the list has closed and this printer's first status has not arrived

// ---------------------------------------------------------------- shared helpers

static lv_obj_t *row_of(lv_obj_t *parent, int gap)
{
  lv_obj_t *r = ui_plain(parent);
  lv_obj_set_width(r, lv_pct(100));
  lv_obj_set_height(r, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(r, px(gap), 0);
  return r;
}

// ---------------------------------------------------------------- status screen buttons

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

// ---------------------------------------------------------------- building the screens

static void build_status(lv_obj_t *scr)
{
  mainBox = ui_box(scr);
  lv_obj_set_style_bg_color(mainBox, lv_color_hex(C_PRINT_BG), 0);

  // Header: the printer's name takes what the back arrow, spool and wrench leave.
  header = row_of(mainBox, 8);
  lv_obj_set_size(header, ui.w, print_px(40));
  lv_obj_set_style_pad_hor(header, print_px(8), 0);
  lv_obj_set_style_pad_column(header, print_px(8), 0);
  lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  printers_create(header); // the back arrow; hidden until more than one printer is known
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
  filament_create(header);
  tasks_create(scr, header);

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
}

// A message comes in front of whatever is up.
static void cover()
{
  ui_show(mainBox, false);
  panel_hide();
  tasks_close();
  filament_close();
}

void ui_begin()
{
  lv_obj_t *scr = lv_screen_active();
  ui_message_begin(cover);
  ui_layout_begin(lv_display_get_horizontal_resolution(nullptr), lv_display_get_vertical_resolution(nullptr));
  lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG), 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  build_status(scr); // and, through tasks_create, the wrench that opens the maintenance screen
  panel_create(mainBox);
  panel_set_options(&options);

  // The notice: a band over the whole header, above everything. It covers the header on
  // purpose and entirely, the part of the screen that can best be missed for a moment.
  ui_notice_build(px(NOTICE_H), px(TARGET - NOTICE_H));

  ui_show(mainBox, false);
#ifndef PANEL_STATUS_CYCLE
  home_open();
  panel_show_queue();
#endif
  ui_session.activeAt = millis() | 1;
}

// ---------------------------------------------------------------- drawing the status screen

static const char *model_of(const Snapshot &s)
{
  if (!latestRoster.known) return "";
  for (int i = 0; i < latestRoster.count; i++)
    if (latestRoster.printers[i].id == s.printerId) return latestRoster.printers[i].model;
  return "";
}

static lv_obj_t *btnSym[MAX_ACTIONS];
static lv_obj_t *btnHold[MAX_ACTIONS];

static void style_print_buttons()
{
  for (int i = 0; i < actionCount; i++) {
    UiButton &b = btn[i];
    const Action &a = actions[i];
    bool under_way = ui_pending(a.cmd, a.arg);
    lv_obj_set_style_radius(b.btn, print_px(10), 0);
    if (b.fill) lv_obj_set_style_radius(b.fill, print_px(10), 0);
    // Sora has no pause/play glyphs, so those stay in Montserrat. Stop uses the mockup hold hand.
    if (!btnSym[i]) {
      btnSym[i] = lv_label_create(b.btn);
      lv_obj_set_style_text_font(btnSym[i], ui.medium, 0);
    }
    if (!btnHold[i]) {
      btnHold[i] = ui_icon(b.btn, &icon_hold, C_PRINT_STOP_TEXT);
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
      lv_obj_set_style_text_font(b.label, font_of(Text::ButtonSmall), 0);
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

static void hide_printing()
{
  printing_drop();
  ui_show(body, false);
  ui_show(btnRow, false);
  for (lv_obj_t *sym : btnSym) if (sym) ui_show(sym, false);
  for (lv_obj_t *hold : btnHold) if (hold) ui_show(hold, false);
}

static void draw(const Snapshot &s)
{
  if (panelView == PanelView::Offline || panelView == PanelView::CheckSettings) {
    printing_drop();
    ui_notice_hide();
    ui_message_drop();
    tasks_close();
    filament_close();
    ui_show(mainBox, false);
    panel_draw(panelView, s);
    return;
  }
  ui_message_drop();
  if (tasks_showing()) {
    printing_drop();
    panel_hide();
    filament_close();
    ui_show(mainBox, false);
    tasks_draw(s);
    return;
  }
  tasks_close();
  if (filament_showing()) {
    printing_drop();
    panel_hide();
    ui_show(mainBox, false);
    filament_draw(s, latestRoster);
    return;
  }
  filament_close();
  ui_show(mainBox, true);
  ui_show(body, true);

  const bool printing = panelView == PanelView::Printing;
  tasks_draw_badge(s);
  filament_draw_badge(s);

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

  const char *model = model_of(s);
  ui_show(lblModel, model[0] != 0);
  if (model[0]) ui_set_text(lblModel, model);
  lv_obj_update_layout(lblName);
  lv_obj_set_style_text_font(lblName, font_of(Text::Title), 0);
  ui_set_text(lblName, s.name);

  if (printing) {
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
  panel_draw(panelView, s);
}

// Solid colour while all is well; blinking when someone needs to come over.
static void update_led(const Snapshot &s)
{
  bool on = (millis() / 500) % 2 == 0;
  if (link_lost(s)) return display_led(on, false, on);
  switch (panelView) {
  case PanelView::Heating:
  case PanelView::Printing:
  case PanelView::PrintingError:
  case PanelView::Starting:     display_led(false, false, true); break;
  case PanelView::Paused:
  case PanelView::PausedNoAnswer:
  case PanelView::QueueHeld:    display_led(on, on, false); break;
  case PanelView::Verdict:      display_led(false, on, on); break;
  case PanelView::PlateFinished:
  case PanelView::PlateFailed:  display_led(false, on, false); break;
  case PanelView::Error:        display_led(on, false, false); break;
  case PanelView::Offline:
  case PanelView::CheckSettings: display_led(on, false, on); break;
  default:                      display_led(false, false, false); break;
  }
}

// Views that want someone to come over keep the screen bright by themselves.
static bool wants_someone()
{
  switch (panelView) {
  case PanelView::Heating:
  case PanelView::Printing:
  case PanelView::PrintingError:
  case PanelView::Starting:
  case PanelView::Idle:
  case PanelView::PrinterOffline: return false;
  default:                        return true;
  }
}

void ui_set_roster(const Roster &r)
{
  latestRoster = r;
  printers_set(r);
  if ((home_showing() || printers_showing() || queue_showing() || assign_showing()) && r.seq != shownRoster) ui_redraw_soon();
}

void ui_update(const Snapshot &incoming)
{
#ifdef PANEL_STATUS_CYCLE
  static Snapshot cycleHold;
  cycleHold = panel_cycle_snapshot();
  const Snapshot &s = cycleHold;
  (void)incoming;
#else
  const Snapshot &s = incoming;
#endif
  ui_session.latest = &s;
  if (assign_tick(s, latestRoster)) ui_session.shownSeq = UINT32_MAX;
  // The maintenance screen gives way to the status screen when left alone.
  if (tasks_idle_timeout()) ui_session.shownSeq = UINT32_MAX;
  if (home_tick() || queue_tick()) ui_session.shownSeq = UINT32_MAX;
  if (filament_idle_timeout()) ui_session.shownSeq = UINT32_MAX;

  // Don't change the screen under a finger that is in the middle of a hold. A "finger" that
  // stays far longer than any hold is a stuck or noisy touch, and must not freeze the screen.
  bool pressed = lv_indev_get_state(lv_indev_get_next(nullptr)) == LV_INDEV_STATE_PRESSED;
  if (!pressed) pressedSince = 0;
  else if (!pressedSince) pressedSince = millis();
  bool holding = pressed && millis() - pressedSince < PRESS_FREEZE_MS;

  // Not on Home: the hold there doesn't act on the printer.
  if (holding && !home_showing() && (s.reachable != ui_session.rendered.reachable || s.httpCode != ui_session.rendered.httpCode || strcmp(s.state, ui_session.rendered.state) ||
                  s.runningId != ui_session.rendered.runningId || s.fileIdentity != ui_session.rendered.fileIdentity ||
                  s.currentArchive != ui_session.rendered.currentArchive || s.nextId != ui_session.rendered.nextId ||
                  s.runId != ui_session.rendered.runId || s.archiveId != ui_session.rendered.archiveId)) {
    lv_indev_wait_release(lv_indev_get_next(nullptr));
    holding = false;
  }

  // A command's answer: say it, and let go of "under way" once Bambuddy has been read again
  // (or at once when it failed: nothing is going to change).
  if (s.toastSeq != shownToast) {
    shownToast = s.toastSeq;
    // A task marked done, or a job moved, says so where it was pressed (task_screen.cpp, queue_screen.cpp): a band there
    // would lie over Back and the page buttons. A failure is said in the band wherever it happens.
    bool inRow = !s.toastBad && ui_session.pend.active &&
                 ((ui_session.pend.cmd == Command::PerformTask && tasks_showing()) ||
                  (ui_session.pend.cmd == Command::QueueEdit && jobedit_showing() && !strstr(s.toast, "but")) ||
                  (ui_session.pend.cmd == Command::QueueMove && queue_showing())); // the new position says it
    // Only the answer to what that screen is waiting for: one it was left with can come after it was opened again.
    bool assignResult = assign_showing() && ui_session.pend.active && s.answeredRequest == ui_session.pend.request &&
                        (ui_session.pend.cmd == Command::AssignSpool || ui_session.pend.cmd == Command::UnassignSpool);
    if (assignResult) assign_on_result(ui_session.pend.cmd, !s.toastBad, s.toast);
    else if (s.toast[0] && !inRow) ui_notice(s.toast, s.toastBad);
    if (ui_session.pend.active && s.answeredRequest == ui_session.pend.request) {
      ui_session.pend.answered = !s.toastBad;
      ui_redraw_soon();
    }
  }
  if (ui_session.pend.active && !ui_session.pend.delayed && millis() - ui_session.pend.since > PENDING_NOTICE_MS) {
    ui_session.pend.delayed = true;
    ui_notice("Waiting for a fresh status", true);
  }
  if (ui_session.pend.active && s.settledRequest == ui_session.pend.request) {
    ui_session.pend.active = false;
    ui_redraw_soon();
  }

  // Bambuddy not answering: a band says so and for how long, over the last status. A
  // command's result has the band while it shows.
  bool lost = s.seq != 0 && link_lost(s);
  if (ui_session.noticeUntil && (int32_t)(millis() - ui_session.noticeUntil) > 0) ui_notice_hide();
  if (lost && !ui_session.noticeUntil) {
    char buf[64];
    format_lost(buf, sizeof(buf), s);
    if (!ui_session.lostShown) ui_redraw_soon(); // the buttons go quiet
    // Paused already has the mockup side box for this; other states keep the band.
    if (!(s.connected && strcmp(s.state, "PAUSE") == 0)) ui_notice_draw(buf, true);
    ui_session.lostShown = true;
  } else if (!lost && ui_session.lostShown) {
    ui_notice_hide();
    ui_redraw_soon();
  }

  if (s.printerId > 0 && !waitPrinter) printers_note(s.printerId);
  if (!bootDecided && latestRoster.attempted) {
    bootDecided = true;
#ifdef PANEL_STATUS_CYCLE
    if (latestRoster.known && latestRoster.count > 1) printers_open();
    else if (latestRoster.known && latestRoster.count == 1 && latestRoster.printers[0].id > 0)
      panel_select_printer(latestRoster.printers[0].id);
#endif
  }
  if (latestRoster.attempted) printers_set_back(true);
  // The list closes on the tap. The printer page waits until that printer has been read, so the
  // previous one's job does not flash, and a printer that has not answered is not "Offline" yet.
  int opened = 0;
  if (!holding && printers_claim(opened)) {
    const char *name = "Printer";
    for (int i = 0; i < latestRoster.count; i++)
      if (latestRoster.printers[i].id == opened && latestRoster.printers[i].name[0])
        name = latestRoster.printers[i].name;
    printers_close();
    ui_session.shownSeq = UINT32_MAX;
    if (s.printerId == opened && s.seq != 0) printers_note(opened);
    else {
      waitPrinter = opened;
      ui_message("Opening", name, true);
    }
  }
  if (waitPrinter && !holding && s.printerId == waitPrinter && s.seq != 0) {
    printers_note(waitPrinter);
    waitPrinter = 0;
    ui_session.shownSeq = UINT32_MAX;
  }

  bool home = home_showing();
  bool list = printers_showing();
  bool queue = queue_showing();
  bool assign = assign_showing();
  // Boot and setup messages stay until Bambuddy has answered the printer list. After that,
  // Home (or the printer page) takes the screen. A later message, such as Opening, stays
  // until the page it is waiting for is ready to draw.
  bool bootMessage = ui_message_showing() && !latestRoster.attempted;
  bool holdMessage = ui_message_showing() && (bootMessage || waitPrinter);
  bool drawHome = !holdMessage && home && (ui_session.shownSeq == UINT32_MAX || latestRoster.seq != shownRoster);
  bool drawList = !holdMessage && list && (ui_session.shownSeq == UINT32_MAX || latestRoster.seq != shownRoster);
  bool drawQueue = !holdMessage && queue && !holding && (ui_session.shownSeq == UINT32_MAX || latestRoster.seq != shownRoster);
  bool drawAssign = !holdMessage && assign && !holding && (ui_session.shownSeq == UINT32_MAX || latestRoster.seq != shownRoster ||
                                                           (s.seq != 0 && s.seq != ui_session.shownSeq));
  bool unread = filament_waiting(s); // the Filament screen says so by itself
  bool drawStatus = !holdMessage && !home && !list && !queue && !assign && !waitPrinter && s.seq != ui_session.shownSeq && (s.seq != 0 || unread) && !holding;
  if (drawHome || drawList || drawQueue || drawAssign || drawStatus) {
    // A status redraw can change what a button does, so a finger still down must not land on it.
    // The list redraws in place: cancelling the press there is what made a tap do nothing.
    if (pressed && !list && !home) lv_indev_wait_release(lv_indev_get_next(nullptr));
    ui_session.rendered = s;
    panelView = resolveView(s, options);
    if (home) {
      ui_message_drop();
          tasks_drop();
      filament_drop();
      printers_close();
      panel_hide();
      ui_show(mainBox, false);
      home_draw(latestRoster);
      shownRoster = latestRoster.seq;
      ui_session.shownSeq = s.seq;
    } else if (list) {
      ui_message_drop();
          tasks_drop();
      filament_drop();
      home_close();
      panel_hide();
      ui_show(mainBox, false);
      printers_draw();
      shownRoster = latestRoster.seq;
      ui_session.shownSeq = s.seq;
    } else if (queue || assign) {
      ui_message_drop();
          tasks_drop();
      filament_drop();
      printers_close();
      home_close();
      panel_hide();
      ui_show(mainBox, false);
      if (queue) queue_draw(latestRoster);
      else assign_draw(s, latestRoster);
      shownRoster = latestRoster.seq;
      ui_session.shownSeq = s.seq;
    } else if (unread) {
      ui_message_drop();
          tasks_drop();
      panel_hide();
      ui_show(mainBox, false);
      filament_draw(s, latestRoster);
      ui_session.shownSeq = s.seq;
    } else {
      home_close();
      draw(s);
      ui_session.shownSeq = s.seq; // after draw: a message screen resets it
    }
  }

  if (s.seq != 0 && !waitPrinter) update_led(s);

  // Bright while someone is at the panel or should come to it; dimmed otherwise.
  if (pressed) ui_touched();
  bool status = !lv_obj_has_flag(mainBox, LV_OBJ_FLAG_HIDDEN);
  bool rest = home_showing() || printers_showing() || queue_showing() || assign_showing() || (s.seq != 0 && status && !wants_someone() && !lost && !ui_session.pend.active);
  uint32_t idle = ui_idle_ms();
  ui_set_dimmed(rest && idle > DIM_AFTER_MS);
}

// Which screen is up and when it is drawn again, the LED, and dimming.
#include "app/ui_app.h"
#include "features/filament/assign_screen.h"
#include "features/filament/filament_screen.h"
#include "features/home/home_screen.h"
#include "features/maintenance/maintenance_screen.h"
#include "features/printers/printers_screen.h"
#include "features/queue/job_edit_screen.h"
#include "features/queue/queue_screen.h"
#include "features/status/panel_screen.h"
#include "features/status/status_screen.h"
#include "bambuddy/api.h"
#include "bambuddy/command_rules.h"
#include "bambuddy/printer_state.h"
#include "platform/display.h"
#include "ui/backlight.h"
#include "ui/command.h"
#include "ui/message_screen.h"
#include "ui/metrics.h"
#include "ui/navigator.h"
#include "ui/notice.h"
#include "ui/panel.h"
#include "ui/session.h"
#include "ui/theme.h"

#include <cstdio>
#include <cstring>

static const uint32_t PRESS_FREEZE_MS = 5000; // a finger this long is not mid-hold any more
static const uint32_t PENDING_NOTICE_MS = 12000; // longer than any request can take
static const uint32_t DIM_AFTER_MS = 60000;
static const int NOTICE_H = 40; // units

static uint32_t shownToast = 0, pressedSince = 0;
static PanelView panelView = PanelView::Offline;
static Roster latestRoster;
static bool bootDecided = false;
static uint32_t shownRoster = UINT32_MAX;
static int waitPrinter = 0; // the list has closed and this printer's first status has not arrived

// ---------------------------------------------------------------- starting

// Maintenance and Filament belong to the printer on screen, and go when its status can't be shown.
static void leave_printer_screens()
{
  if (nav_showing(ScreenId::Maintenance) || nav_showing(ScreenId::Filament)) nav_open(ScreenId::Status);
  nav_clear(false);
}

// A message comes in front of whatever is up.
static void cover()
{
  status_hide();
  leave_printer_screens();
}

void ui_begin()
{
  lv_obj_t *scr = lv_screen_active();
  ui_message_begin(cover);
  ui_layout_begin(lv_display_get_horizontal_resolution(nullptr), lv_display_get_vertical_resolution(nullptr));
  lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG), 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  nav_begin(ui_redraw_soon);
  nav_add(ScreenId::Maintenance, maintenance_screen);
  nav_add(ScreenId::Filament, filament_screen);
  nav_add(ScreenId::Printers, printers_screen);
  nav_add(ScreenId::Home, home_screen);
  nav_add(ScreenId::Queue, queue_screen);
  nav_add(ScreenId::Assign, assign_screen);
  status_create(printers_create, [](lv_obj_t *header) {
    filament_create(header);
    tasks_create(header);
  });

  // The notice: a band over the whole header, above everything. It covers the header on
  // purpose and entirely, the part of the screen that can best be missed for a moment.
  ui_notice_build(px(NOTICE_H), px(TARGET - NOTICE_H));

#ifndef PANEL_STATUS_CYCLE
  nav_open(ScreenId::Home);
  panel_show_queue();
#endif
  ui_session.activeAt = millis() | 1;
}

// ---------------------------------------------------------------- drawing

static const char *model_of(const Snapshot &s)
{
  if (!latestRoster.known) return "";
  for (int i = 0; i < latestRoster.count; i++)
    if (latestRoster.printers[i].id == s.printerId) return latestRoster.printers[i].model;
  return "";
}

// One printer's status, or the screen in front of it.
static void draw(const Snapshot &s)
{
  if (panelView == PanelView::Offline || panelView == PanelView::CheckSettings) {
    ui_notice_hide();
    ui_message_drop();
    leave_printer_screens();
    status_draw(panelView, s, "");
    return;
  }
  ui_message_drop();
  nav_clear(false);
  if (!nav_showing(ScreenId::Status)) {
    status_drop_print();
    status_hide();
    nav_draw(s, latestRoster);
    return;
  }
  tasks_draw_badge(s);
  filament_draw_badge(s);
  status_draw(panelView, s, model_of(s));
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

// Home, the printer list, the queue and Assign: about the whole fleet, not the printer on screen.
static bool shows_fleet()
{
  const ScreenId id = nav_current();
  return id == ScreenId::Home || id == ScreenId::Printers || id == ScreenId::Queue || id == ScreenId::Assign;
}

void ui_set_roster(const Roster &r)
{
  latestRoster = r;
  printers_set(r);
  if (shows_fleet() && r.seq != shownRoster) ui_redraw_soon();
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
  if (nav_tick(s, latestRoster)) ui_redraw_soon();

  // Don't change the screen under a finger that is in the middle of a hold. A "finger" that
  // stays far longer than any hold is a stuck or noisy touch, and must not freeze the screen.
  bool pressed = lv_indev_get_state(lv_indev_get_next(nullptr)) == LV_INDEV_STATE_PRESSED;
  if (!pressed) pressedSince = 0;
  else if (!pressedSince) pressedSince = millis();
  bool holding = pressed && millis() - pressedSince < PRESS_FREEZE_MS;

  // Not on Home: the hold there doesn't act on the printer.
  if (holding && !nav_showing(ScreenId::Home) && (s.reachable != ui_session.rendered.reachable || s.httpCode != ui_session.rendered.httpCode || strcmp(s.state, ui_session.rendered.state) ||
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
                 ((ui_session.pend.cmd == Command::PerformTask && nav_showing(ScreenId::Maintenance)) ||
                  (ui_session.pend.cmd == Command::QueueEdit && jobedit_showing() && !strstr(s.toast, "but")) ||
                  (ui_session.pend.cmd == Command::QueueMove && nav_showing(ScreenId::Queue))); // the new position says it
    // Only the answer to what that screen is waiting for: one it was left with can come after it was opened again.
    bool assignResult = nav_showing(ScreenId::Assign) && ui_session.pend.active && s.answeredRequest == ui_session.pend.request &&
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
    if (!(s.connected && printer_is(s, "PAUSE"))) ui_notice_draw(buf, true);
    ui_session.lostShown = true;
  } else if (!lost && ui_session.lostShown) {
    ui_notice_hide();
    ui_redraw_soon();
  }

  if (s.printerId > 0 && !waitPrinter) printers_note(s.printerId);
  if (!bootDecided && latestRoster.attempted) {
    bootDecided = true;
#ifdef PANEL_STATUS_CYCLE
    if (latestRoster.known && latestRoster.count > 1) nav_open(ScreenId::Printers);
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
    nav_open(ScreenId::Status);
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

  // Boot and setup messages stay until Bambuddy has answered the printer list. After that,
  // Home (or the printer page) takes the screen. A later message, such as Opening, stays
  // until the page it is waiting for is ready to draw.
  bool bootMessage = ui_message_showing() && !latestRoster.attempted;
  bool holdMessage = ui_message_showing() && (bootMessage || waitPrinter);
  const bool fresh = ui_session.shownSeq == UINT32_MAX || latestRoster.seq != shownRoster;
  const bool unread = filament_waiting(s); // the Filament screen says so by itself
  // Home and the list redraw in place, so they do it under a finger too.
  const bool inPlace = nav_showing(ScreenId::Home) || nav_showing(ScreenId::Printers);
  bool due;
  if (inPlace) due = fresh;
  else if (nav_showing(ScreenId::Queue)) due = fresh && !holding;
  else if (nav_showing(ScreenId::Assign)) due = !holding && (fresh || (s.seq != 0 && s.seq != ui_session.shownSeq));
  else due = !waitPrinter && s.seq != ui_session.shownSeq && (s.seq != 0 || unread) && !holding;
  if (due && !holdMessage) {
    // A status redraw can change what a button does, so a finger still down must not land on it.
    // Cancelling the press on the list is what made a tap there do nothing.
    if (pressed && !inPlace) lv_indev_wait_release(lv_indev_get_next(nullptr));
    ui_session.rendered = s;
    panelView = status_view(s);
    if (shows_fleet() || unread) {
      ui_message_drop();
      nav_clear(true);
      status_hide();
      nav_draw(s, latestRoster);
      shownRoster = latestRoster.seq;
    } else {
      draw(s);
    }
    ui_session.shownSeq = s.seq; // after drawing: leaving a screen resets it
  }

  if (s.seq != 0 && !waitPrinter) update_led(s);

  // Bright while someone is at the panel or should come to it; dimmed otherwise.
  if (pressed) ui_touched();
  bool rest = shows_fleet() || (s.seq != 0 && status_showing() && !wants_someone() && !lost && !ui_session.pend.active);
  uint32_t idle = ui_idle_ms();
  ui_set_dimmed(rest && idle > DIM_AFTER_MS);
}

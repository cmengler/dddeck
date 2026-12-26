// 480x272 Queue screen.
// Every printer's queue: the list, one job with what can be done to it, and the question before
// a job is removed. Made when it is opened and taken away when it closes, as the printer list is.
#include "features/queue/queue_screen.h"
#include "features/queue/job_edit_screen.h"
#include "ui/panel.h"
#include "ui/fonts.h"
#include "ui/icons.h"
#include "ui/parts.h"
#include "features/queue/queue_text.h"
#include "bambuddy/service.h"
#include "ui/button_kind.h"
#include "ui/format.h"
#include "ui/components/button.h"
#include "ui/components/card.h"
#include "ui/components/header.h"
#include "ui/components/icon_button.h"
#include "ui/components/icon_ring.h"
#include "ui/components/pager.h"
#include "ui/components/pill.h"
#include "ui/components/swatch.h"
#include "ui/backlight.h"
#include "ui/button.h"
#include "ui/command.h"
#include "ui/metrics.h"
#include "ui/notice.h"
#include "ui/session.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <Arduino.h>
#include <cstdio>
#include <cstring>

// Mockup pixels.
static const int ROW_GAP = 4;
static const int ROW_H = (BODY_H - (QUEUE_ROWS - 1) * ROW_GAP) / QUEUE_ROWS;
static const int MAX_DOTS = 6; // what fits between the arrows; more pages are counted instead

enum class Pane : uint8_t { List, Job, Remove };

static Pane pane = Pane::List;
static int page = 0;
static int jobId = 0;      // on the job and remove panes
static QueueView job;      // as shown there: what its buttons act on
static QueueInfo info;
static uint32_t shownSeq = UINT32_MAX;
static const Roster *roster = nullptr; // as given to draw()
static const uint32_t JOB_IDLE_MS = 60000; // a job left open goes back to the list

static lv_obj_t *box, *head, *lblTitle, *lblSub;
static UiButton btnBack;
// list
static lv_obj_t *listPane, *rail, *row[QUEUE_ROWS], *lblPlace[QUEUE_ROWS], *lblName[QUEUE_ROWS], *lblLine[QUEUE_ROWS];
static lv_obj_t *pill[QUEUE_ROWS], *lblPill[QUEUE_ROWS], *dot[MAX_DOTS], *lblPages;
static UiButton btnUp, btnDown;
static int rowId[QUEUE_ROWS], pressedId = 0;
// instead of rows: nothing queued, or no list
static lv_obj_t *emptyPane, *emptyRing, *lblEmpty, *lblEmptyWhy;
// job
static lv_obj_t *jobPane, *jobPill, *lblJobPill, *lblWhere, *colour[QUEUE_COLOURS], *lblTime, *lblNote;
static IconButton btnEdit, btnStart, btnMoveUp, btnMoveDown, btnRemove;
// remove
static lv_obj_t *removePane, *lblRemoveName;
static UiButton btnCancel;
static IconButton btnConfirm;

static void draw_pill(lv_obj_t *o, lv_obj_t *label, const QueueItem &q)
{
  static const struct {
    uint32_t bg, text;
  } look[] = {{C_INFO_BG, C_INFO_TEXT}, {C_PICKED, C_PRINT_TEAL}, {C_PRINT_QUEUE, C_PRINT_WAIT}, {C_STAGED_BG, C_STAGED_TEXT},
              {C_PRINT_LOST_BG, C_PRINT_PAUSE_TEXT}}; // in the order of QueueKind
  char text[24];
  queue_pill(text, sizeof(text), q, *roster);
  say(label, text);
  pill_look(o, label, look[(int)q.kind].bg, look[(int)q.kind].text);
}

// ---------------------------------------------------------------- moving about

static void show_pane(Pane p)
{
  pane = p;
  shownSeq = UINT32_MAX;
  let_go();
  ui_redraw_soon();
}

static void back_fire(UiButton &)
{
  if (pane != Pane::List) {
    show_pane(Pane::List);
    return;
  }
  ui_cancel_pending();
  nav_open(ScreenId::Home);
  panel_show_queue();
}

static void page_fire(UiButton &b)
{
  page += b.tag; // draw_list() keeps it in range
  show_pane(Pane::List);
}

static void row_event(lv_event_t *e)
{
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
    ui_touch_wakes(); // a dimmed list brightens, and the tap still opens the job
    pressedId = rowId[i];
  } else if (lv_event_get_code(e) == LV_EVENT_CLICKED && rowId[i] > 0 && rowId[i] == pressedId) {
    // Not when the list moved on under the finger: that is another job's row by now.
    jobId = rowId[i];
    show_pane(Pane::Job);
  }
}

static void start_fire(UiButton &)
{
  ui_send_queue(Command::QueueStart, 0, job);
  show_pane(Pane::Job);
}

static void move_fire(UiButton &b)
{
  ui_send_queue(Command::QueueMove, b.tag, job);
  show_pane(Pane::Job);
}

static void edit_fire(UiButton &)
{
  if (box) lv_obj_delete_async(box); // the memory is needed; made again on the way back
  box = nullptr;
  jobedit_open(job);
}

static void ask_remove_fire(UiButton &) { show_pane(Pane::Remove); }

static void cancel_fire(UiButton &) { show_pane(Pane::Job); }

static void remove_fire(UiButton &)
{
  ui_send_queue(Command::QueueRemove, 0, job);
  show_pane(Pane::Remove);
}

static void open()
{
  page = 0;
  show_pane(Pane::List);
}

static void close(bool)
{
  if (!box) return;
  lv_obj_delete_async(box); // Back is this screen's own button
  box = nullptr;
}

static bool tick(const Snapshot &, const Roster &)
{
  if (jobedit_showing()) return jobedit_tick();
  if (pane != Pane::List && !ui_busy() && ui_idle_ms() > JOB_IDLE_MS) show_pane(Pane::List);
  QueueInfo now;
  bambuddy_queue_info(now);
  return now.seq != shownSeq;
}

// ---------------------------------------------------------------- building

static void build_list()
{
  listPane = part(box, PAD, TOP, INNER_W, BODY_H);
  for (int i = 0; i < QUEUE_ROWS; i++) {
    lv_obj_t *r = row[i] = list_row(listPane, 0, i * (ROW_H + ROW_GAP), LIST_W, ROW_H, 8, 8);
    lv_obj_set_style_pad_right(r, print_px(10), 0);
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(r, row_event, LV_EVENT_PRESSED, (void *)(intptr_t)i);
    lv_obj_add_event_cb(r, row_event, LV_EVENT_CLICKED, (void *)(intptr_t)i);

    lv_obj_t *badge = part(r, 0, 0, 26, 26);
    lv_obj_set_style_radius(badge, print_px(13), 0);
    lv_obj_set_style_bg_color(badge, lv_color_hex(C_PRINT_BG), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lblPlace[i] = words(badge, Text::Mark, C_PRINT_DIM);
    lv_obj_set_width(lblPlace[i], LV_SIZE_CONTENT);
    lv_obj_center(lblPlace[i]);

    lv_obj_t *names = column(r, 0);
    lblName[i] = text(names, Text::RowTitle, C_TEXT, "", true);
    lblLine[i] = text(names, Text::Caption, C_PRINT_DIM, "", true);
    pill[i] = make_pill(r, lblPill[i]);
  }

  rail = part(listPane, INNER_W - RAIL_W, 0, RAIL_W, BODY_H);
  make_symbol(btnUp, rail, LV_SYMBOL_UP, page_fire, -1, 0, 0, RAIL_W, ARROW_H);
  make_symbol(btnDown, rail, LV_SYMBOL_DOWN, page_fire, 1, 0, BODY_H - ARROW_H, RAIL_W, ARROW_H);
  for (lv_obj_t *&d : dot) {
    d = part(rail, 0, 0, 8, 8);
    lv_obj_set_style_radius(d, print_px(4), 0);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
  }
  lblPages = words(rail, Text::Label, C_PRINT_DIM);
  lv_obj_set_width(lblPages, LV_SIZE_CONTENT);
  lv_obj_center(lblPages);
}

static void build_empty()
{
  emptyPane = part(box, PAD, TOP, INNER_W, BODY_H);
  lv_obj_t *o = build_statement(emptyPane, BODY_H, {&icon_queue_sm, C_PRINT_CARD, C_PRINT_TRACK, C_PRINT_QUIET_TEXT}, 8);
  emptyRing = lv_obj_get_child(o, 0);
  lblEmpty = middle(words(o, Text::Statement, C_TEXT));
  lblEmptyWhy = middle(words(o, Text::Body, C_PRINT_WAIT));
}

static void build_job()
{
  const int half = (INNER_W - 8) / 2, gridTop = 56, gridH = 47, last = BODY_H - 48;
  jobPane = part(box, PAD, TOP, INNER_W, BODY_H);
  lv_obj_t *strip = card(jobPane, 0, 0, INNER_W, 50, false);
  lv_obj_set_style_pad_hor(strip, print_px(12), 0);
  in_a_row(strip, 10);
  jobPill = make_pill(strip, lblJobPill);
  lblWhere = words(strip, Text::Label, C_TEXT);
  lv_obj_set_flex_grow(lblWhere, 1);
  lv_obj_t *colours = ui_plain(strip);
  lv_obj_set_size(colours, LV_SIZE_CONTENT, print_px(14));
  in_a_row(colours, 4);
  for (lv_obj_t *&c : colour) c = colour_dot(colours, 12, 0);
  lblTime = words(strip, Text::CellTitle, C_TEXT);
  lv_obj_set_width(lblTime, LV_SIZE_CONTENT);

  make_button(btnEdit, jobPane, edit_fire, 0, 0, gridTop, half, gridH);
  make_button(btnStart, jobPane, start_fire, 0, half + 8, gridTop, half, gridH);
  make_button(btnMoveUp, jobPane, move_fire, -1, 0, gridTop + gridH + 6, half, gridH);
  make_button(btnMoveDown, jobPane, move_fire, 1, half + 8, gridTop + gridH + 6, half, gridH);

  lblNote = lv_label_create(jobPane);
  lv_obj_set_style_text_font(lblNote, font_of(Text::Caption), 0);
  lv_obj_set_style_text_color(lblNote, lv_color_hex(C_PRINT_DIM), 0);
  lv_label_set_long_mode(lblNote, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(lblNote, print_px(INNER_W - 236 - 8 - 4));
  lv_obj_set_style_max_height(lblNote, print_px(48), 0);
  make_button(btnRemove, jobPane, ask_remove_fire, 0, INNER_W - 236, last, 236, 48);
}

static void build_remove()
{
  const int half = (INNER_W - 8) / 2, top = 256 - 48;
  removePane = part(box, PAD, PAD, INNER_W, 256);
  lv_obj_t *o = build_statement(removePane, top - 6, {&icon_trash, C_PRINT_ERR_BG, C_PRINT_STOP, C_PRINT_STOP_TEXT}, 6);
  lv_label_set_text(middle(words(o, Text::Question, C_TEXT)), "Remove from queue?");
  lblRemoveName = middle(words(o, Text::Body, C_PRINT_DIM));
  lv_label_set_text(middle(words(o, Text::BodySmall, C_PRINT_WAIT)), "The archive copy is kept.");
  btnCancel = UiButton();
  ui_button_create(btnCancel, removePane, cancel_fire);
  place_button(btnCancel, 0, top, half, 48);
  make_button(btnConfirm, removePane, remove_fire, 0, half + 8, top, half, 48);
}

static void build()
{
  if (box) return;
  box = make_screen();
  const Header h = make_header(box, btnBack, header_props("", back_fire));
  head = h.box;
  lblTitle = h.title;
  lblSub = h.sub;
  build_list();
  build_empty();
  build_job();
  build_remove();
}

// ---------------------------------------------------------------- drawing

static void draw_list()
{
  static QueueItem items[QUEUE_ROWS];
  const bool have = info.state == QueueState::Ready && info.total > 0;
  ui_show(listPane, have);
  ui_show(emptyPane, !have);
  say(lblTitle, "Queue");
  char text[80];
  queue_counts(text, sizeof(text), info);
  say(lblSub, text);
  if (!have) {
    const bool empty = info.state == QueueState::Ready;
    ui_show(emptyRing, empty);
    ui_show(lblEmpty, empty);
    if (empty) say(lblEmpty, "Queue is empty");
    if (empty) snprintf(text, sizeof(text), "Jobs sent from Bambuddy show up here.");
    else queue_problem(text, sizeof(text), info);
    say(lblEmptyWhy, text);
    return;
  }

  const int kept = info.total < MAX_QUEUE ? info.total : MAX_QUEUE;
  PrinterWindow w = printer_window(kept, page);
  page = w.page;
  const int n = bambuddy_queue(w.first, items, QUEUE_ROWS);
  for (int i = 0; i < QUEUE_ROWS; i++) {
    ui_show(row[i], i < n);
    rowId[i] = i < n ? items[i].id : 0;
    if (i >= n) continue;
    const QueueItem &q = items[i];
    const bool printing = q.kind == QueueKind::Printing;
    lv_obj_set_style_bg_color(row[i], lv_color_hex(printing ? C_INFO_BG : C_PRINT_CARD), 0);
    lv_obj_set_style_border_color(row[i], lv_color_hex(printing ? C_INFO_LINE : C_PRINT_LINE), 0);
    snprintf(text, sizeof(text), "%d", w.first + i + 1);
    say(lblPlace[i], text);
    say(lblName[i], q.name);
    queue_row_line(text, sizeof(text), q);
    say(lblLine[i], text);
    draw_pill(pill[i], lblPill[i], q);
  }

  page_arrow_look(btnUp, w.up);
  page_arrow_look(btnDown, w.down);
  const bool dots = w.pages <= MAX_DOTS;
  for (int i = 0; i < MAX_DOTS; i++) {
    ui_show(dot[i], dots && i < w.pages);
    lv_obj_align(dot[i], LV_ALIGN_CENTER, 0, print_px(i * 14 - (w.pages - 1) * 7));
    lv_obj_set_style_bg_color(dot[i], lv_color_hex(i == w.page ? C_INFO_TEXT : C_PRINT_TRACK), 0);
  }
  ui_show(lblPages, !dots);
  snprintf(text, sizeof(text), "%d/%d", w.page + 1, w.pages);
  say(lblPages, text);
}

static void draw_job()
{
  const QueueItem &q = job.item;
  char text[96];
  say(lblTitle, q.name);
  snprintf(text, sizeof(text), "Position %d of %d", job.index + 1, info.total);
  say(lblSub, text);
  draw_pill(jobPill, lblJobPill, q);
  queue_where(text, sizeof(text), q, true);
  say(lblWhere, text);
  for (int i = 0; i < QUEUE_COLOURS; i++) {
    ui_show(colour[i], i < q.colours);
    lv_obj_set_style_bg_color(colour[i], lv_color_hex(q.rgb[i]), 0);
  }
  format_duration(text, sizeof(text), q.seconds / 60);
  say(lblTime, q.seconds > 0 ? text : "");
  queue_note(text, sizeof(text), q);
  say(lblNote, text);
  lv_obj_update_layout(lblNote);
  lv_obj_set_pos(lblNote, print_px(4), print_px(BODY_H - 24) - lv_obj_get_height(lblNote) / 2);

  const bool free = !ui_busy() && info.state == QueueState::Ready;
  const bool pending = q.kind != QueueKind::Printing;
  draw_button(btnEdit, "Edit", &icon_edit, Kind::Quiet, free && pending, q.id);
  draw_button(btnStart, ui_pending(Command::QueueStart, q.id) ? "Starting..." : "Start now", &icon_hold, Kind::Neutral,
              free && q.kind == QueueKind::Staged, q.id);
  draw_button(btnMoveUp, "Move up", &icon_up, Kind::Quiet, free && job.above, q.id);
  draw_button(btnMoveDown, "Move down", &icon_down, Kind::Quiet, free && job.below, q.id);
  draw_button(btnRemove, "Remove", &icon_hold, Kind::Stop, free && pending, q.id);
}

static void draw_remove()
{
  const int id = job.item.id;
  say(lblRemoveName, job.item.name);
  const bool under = ui_pending(Command::QueueRemove, id);
  ui_button_set(btnCancel, "Cancel", Kind::Quiet, false);
  ui_button_enable(btnCancel, !under);
  ui_outline_button(btnCancel, C_PRINT_QUIET, under ? C_PRINT_OFF : C_PRINT_QUIET_TEXT, Text::ButtonSmall);
  lv_obj_center(btnCancel.label);
  draw_button(btnConfirm, under ? "Removing..." : "Remove", &icon_hold, Kind::Stop,
              !ui_busy() && info.state == QueueState::Ready, id);
}

static void draw(const Snapshot &, const Roster &r)
{
  if (jobedit_showing()) {
    jobedit_draw(r);
    if (jobedit_showing()) return;
  }
  roster = &r;
  build();
  bambuddy_queue_info(info);
  shownSeq = info.seq;
  if (pane != Pane::List && info.state == QueueState::Ready) {
    static QueueView now;
    if (bambuddy_queue_job(jobId, now)) job = now;
    else { // removed, finished, or taken out somewhere else; a removal's own answer says so already
      pane = Pane::List;
      if (!ui_session.noticeUntil) ui_notice("That job has left the queue", false);
    }
  }
  // A job that has started can't be removed any more.
  if (pane == Pane::Remove && job.item.kind == QueueKind::Printing) pane = Pane::Job;

  ui_show(head, pane != Pane::Remove);
  ui_show(jobPane, pane == Pane::Job);
  ui_show(removePane, pane == Pane::Remove);
  if (pane != Pane::List) {
    ui_show(listPane, false);
    ui_show(emptyPane, false);
  }
  switch (pane) {
  case Pane::List: draw_list(); break;
  case Pane::Job: draw_job(); break;
  case Pane::Remove: draw_remove(); break;
  }
}

const Screen queue_screen = {open, draw, close, tick, false};

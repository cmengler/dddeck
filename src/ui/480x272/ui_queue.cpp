// 480x272 Queue screen. Shared behaviour stays in ui/core and ui/logic.
// Every printer's queue: the list, one job with what can be done to it, and the question before
// a job is removed. Made when it is opened and taken away when it closes, as the printer list is.
#include "ui.h"
#include "fonts.h"
#include "icons.h"
#include "ui_home.h"
#include "ui/480x272/ui_internal.h"
#include "ui/logic/ui_logic.h"
#include "ui/logic/ui_queue.h"

#include <Arduino.h>
#include <cstdio>
#include <cstring>

// Mockup pixels.
static const int PAD = 8, HEAD_H = 40, TOP = 54, BODY_H = 210, INNER_W = 464;
static const int RAIL_W = 48, ARROW_H = 56, ROW_GAP = 4;
static const int LIST_W = INNER_W - RAIL_W - 8;
static const int ROW_H = (BODY_H - (QUEUE_ROWS - 1) * ROW_GAP) / QUEUE_ROWS;
static const int MAX_DOTS = 6; // what fits between the arrows; more pages are counted instead

enum class Pane : uint8_t { List, Job, Remove };

struct IconButton {
  UiButton b;
  lv_obj_t *icon = nullptr;
};

static bool showing = false;
static Pane pane = Pane::List;
static int page = 0;
static int jobId = 0;      // on the job and remove panes
static QueueView job;      // as shown there: what its buttons act on
static QueueInfo info;
static uint32_t shownSeq = UINT32_MAX;
static const Roster *roster = nullptr; // as given to queue_draw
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

// ---------------------------------------------------------------- small parts

static void say(lv_obj_t *label, const char *text)
{
  if (strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

static lv_obj_t *words(lv_obj_t *parent, int weight, int size, uint32_t color)
{
  return ui_label(parent, sora_font(weight, size), color, 0, 0, 0);
}

static lv_obj_t *part(lv_obj_t *parent, int x, int y, int w, int h)
{
  lv_obj_t *o = ui_plain(parent);
  lv_obj_set_pos(o, print_px(x), print_px(y));
  lv_obj_set_size(o, print_px(w), print_px(h));
  return o;
}

static void paint(lv_obj_t *o, uint32_t bg, uint32_t border, int radius)
{
  lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, print_px(radius), 0);
  lv_obj_set_style_border_width(o, print_px(2), 0);
  lv_obj_set_style_border_color(o, lv_color_hex(border), 0);
}

static void in_a_row(lv_obj_t *o, int gap)
{
  lv_obj_set_flex_flow(o, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(o, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(o, print_px(gap), 0);
}

static lv_obj_t *make_pill(lv_obj_t *parent, lv_obj_t *&label)
{
  lv_obj_t *o = ui_plain(parent);
  lv_obj_set_size(o, LV_SIZE_CONTENT, print_px(20));
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, print_px(10), 0);
  lv_obj_set_style_pad_hor(o, print_px(8), 0);
  label = words(o, 700, 11, C_TEXT);
  lv_obj_set_width(label, LV_SIZE_CONTENT);
  lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
  lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);
  return o;
}

static void draw_pill(lv_obj_t *o, lv_obj_t *label, const QueueItem &q)
{
  static const struct {
    uint32_t bg, text;
  } look[] = {{0x0F1D33, 0x4C9AFF}, {0x12262A, C_PRINT_TEAL}, {C_PRINT_QUEUE, C_PRINT_WAIT}, {0x1C1733, 0xB39DFF},
              {C_PRINT_LOST_BG, C_PRINT_PAUSE_TEXT}}; // in the order of QueueKind
  char text[24];
  queue_pill(text, sizeof(text), q, *roster);
  say(label, text);
  lv_obj_set_style_bg_color(o, lv_color_hex(look[(int)q.kind].bg), 0);
  lv_obj_set_style_text_color(label, lv_color_hex(look[(int)q.kind].text), 0);
}

// A dark button with a thin border: Back, the page arrows, Edit and the moves.
static void quiet_look(UiButton &b, uint32_t text)
{
  lv_obj_set_style_radius(b.btn, print_px(10), 0);
  lv_obj_set_style_bg_opa(b.btn, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(b.btn, lv_color_hex(C_PRINT_CARD), 0);
  lv_obj_set_style_border_width(b.btn, print_px(2), 0);
  lv_obj_set_style_border_color(b.btn, lv_color_hex(C_PRINT_LINE), 0);
  lv_obj_set_style_text_color(b.label, lv_color_hex(text), 0);
}

static void make_symbol(UiButton &b, lv_obj_t *parent, const char *symbol, void (*fire)(UiButton &), int tag, int x, int y, int w, int h)
{
  b = UiButton();
  ui_button_create(b, parent, fire, tag);
  lv_obj_set_pos(b.btn, print_px(x), print_px(y));
  lv_obj_set_size(b.btn, print_px(w), print_px(h));
  ui_button_set(b, symbol, Kind::Quiet, false);
  quiet_look(b, C_TEXT);
}

static void make_button(IconButton &k, lv_obj_t *parent, void (*fire)(UiButton &), int tag, int x, int y, int w, int h)
{
  k = IconButton();
  ui_button_create(k.b, parent, fire, tag);
  lv_obj_set_pos(k.b.btn, print_px(x), print_px(y));
  lv_obj_set_size(k.b.btn, print_px(w), print_px(h));
  k.icon = ui_icon(k.b.btn, &icon_hold, C_TEXT);
  lv_obj_add_flag(k.icon, LV_OBJ_FLAG_IGNORE_LAYOUT);
}

// Tap buttons are filled, hold buttons outlined in their own colour. `id` is the job it is for.
static void draw_button(IconButton &k, const char *text, const lv_image_dsc_t *glyph, Kind kind, bool on, int id)
{
  const bool hold = kind != Kind::Quiet;
  ui_button_set(k.b, text, kind, hold, Icon::None, (uint64_t)(uint32_t)id);
  ui_button_enable(k.b, on);
  uint32_t color = C_TEXT;
  if (hold) {
    uint32_t border = !on ? C_PRINT_TRACK : kind == Kind::Stop ? C_PRINT_STOP : C_PRINT_PAUSE;
    color = !on ? C_PRINT_OFF : kind == Kind::Stop ? C_PRINT_STOP_TEXT : C_PRINT_BTN_TEXT;
    ui_outline_button(k.b, border, color, sora_font(600, kind == Kind::Stop ? 16 : 15));
  } else {
    if (!on) color = C_PRINT_OFF;
    quiet_look(k.b, color);
    lv_obj_set_style_text_font(k.b.label, sora_font(600, 15), 0);
  }
  ui_place_icon(k.b, k.icon, glyph, color);
}

// ---------------------------------------------------------------- moving about

static void show_pane(Pane p)
{
  pane = p;
  shownSeq = UINT32_MAX;
  // The finger that held a button must not go on to press what the next screen has there.
  lv_indev_wait_release(lv_indev_get_next(nullptr));
  ui_redraw_soon();
}

static void back_fire(UiButton &)
{
  if (pane != Pane::List) {
    show_pane(Pane::List);
    return;
  }
  ui_cancel_pending();
  queue_close();
  home_open();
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

static void ask_remove_fire(UiButton &) { show_pane(Pane::Remove); }

static void cancel_fire(UiButton &) { show_pane(Pane::Job); }

static void remove_fire(UiButton &)
{
  ui_send_queue(Command::QueueRemove, 0, job);
  show_pane(Pane::Remove);
}

void queue_open()
{
  showing = true;
  page = 0;
  home_close();
  show_pane(Pane::List);
}

void queue_close()
{
  showing = false;
  if (!box) return;
  lv_obj_delete_async(box); // Back is this screen's own button
  box = nullptr;
}

bool queue_showing() { return showing; }

bool queue_tick()
{
  if (!showing) return false;
  if (pane != Pane::List && !ui_busy() && millis() - ui_session.activeAt > JOB_IDLE_MS) show_pane(Pane::List);
  QueueInfo now;
  bambuddy_queue_info(now);
  return now.seq != shownSeq;
}

// ---------------------------------------------------------------- building

static void build_list()
{
  listPane = part(box, PAD, TOP, INNER_W, BODY_H);
  for (int i = 0; i < QUEUE_ROWS; i++) {
    lv_obj_t *r = row[i] = part(listPane, 0, i * (ROW_H + ROW_GAP), LIST_W, ROW_H);
    paint(r, C_PRINT_CARD, C_PRINT_LINE, 10);
    lv_obj_set_style_pad_left(r, print_px(8), 0);
    lv_obj_set_style_pad_right(r, print_px(10), 0);
    in_a_row(r, 8);
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(r, row_event, LV_EVENT_PRESSED, (void *)(intptr_t)i);
    lv_obj_add_event_cb(r, row_event, LV_EVENT_CLICKED, (void *)(intptr_t)i);

    lv_obj_t *badge = part(r, 0, 0, 26, 26);
    lv_obj_set_style_radius(badge, print_px(13), 0);
    lv_obj_set_style_bg_color(badge, lv_color_hex(C_PRINT_BG), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lblPlace[i] = words(badge, 700, 12, C_PRINT_DIM);
    lv_obj_set_width(lblPlace[i], LV_SIZE_CONTENT);
    lv_obj_center(lblPlace[i]);

    lv_obj_t *text = ui_plain(r);
    lv_obj_set_size(text, 0, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(text, 1);
    lv_obj_set_flex_flow(text, LV_FLEX_FLOW_COLUMN);
    lblName[i] = words(text, 700, 14, C_TEXT);
    lv_obj_set_width(lblName[i], lv_pct(100));
    lblLine[i] = words(text, 400, 11, C_PRINT_DIM);
    lv_obj_set_width(lblLine[i], lv_pct(100));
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
  lblPages = words(rail, 600, 13, C_PRINT_DIM);
  lv_obj_set_width(lblPages, LV_SIZE_CONTENT);
  lv_obj_center(lblPages);
}

// An icon in a ring over a headline and a line of text: the empty list and the remove question.
static lv_obj_t *build_statement(lv_obj_t *parent, int h, const lv_image_dsc_t *glyph, uint32_t bg, uint32_t ring, uint32_t ink, int gap)
{
  lv_obj_t *o = part(parent, 0, 0, INNER_W, h);
  lv_obj_set_flex_flow(o, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(o, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(o, print_px(gap), 0);
  lv_obj_t *circle = part(o, 0, 0, 52, 52);
  paint(circle, bg, ring, 26);
  lv_obj_center(ui_icon(circle, glyph, ink));
  return o;
}

static lv_obj_t *middle(lv_obj_t *label)
{
  lv_obj_set_width(label, lv_pct(100));
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  return label;
}

static void build_empty()
{
  emptyPane = part(box, PAD, TOP, INNER_W, BODY_H);
  lv_obj_t *o = build_statement(emptyPane, BODY_H, &icon_queue_sm, C_PRINT_CARD, C_PRINT_TRACK, C_PRINT_QUIET_TEXT, 8);
  emptyRing = lv_obj_get_child(o, 0);
  lblEmpty = middle(words(o, 700, 28, C_TEXT));
  lblEmptyWhy = middle(words(o, 400, 14, C_PRINT_WAIT));
}

static void build_job()
{
  const int half = (INNER_W - 8) / 2, gridTop = 56, gridH = 47, last = BODY_H - 48;
  jobPane = part(box, PAD, TOP, INNER_W, BODY_H);
  lv_obj_t *strip = part(jobPane, 0, 0, INNER_W, 50);
  paint(strip, C_PRINT_CARD, C_PRINT_LINE, 12);
  lv_obj_set_style_pad_hor(strip, print_px(12), 0);
  in_a_row(strip, 10);
  jobPill = make_pill(strip, lblJobPill);
  lblWhere = words(strip, 600, 13, C_TEXT);
  lv_obj_set_flex_grow(lblWhere, 1);
  lv_obj_t *colours = ui_plain(strip);
  lv_obj_set_size(colours, LV_SIZE_CONTENT, print_px(14));
  in_a_row(colours, 4);
  for (lv_obj_t *&c : colour) {
    c = part(colours, 0, 0, 12, 12);
    paint(c, 0, C_PRINT_OFF, 6); // the thin ring keeps black visible on the dark strip
    lv_obj_set_style_border_width(c, 1, 0);
  }
  lblTime = words(strip, 700, 13, C_TEXT);
  lv_obj_set_width(lblTime, LV_SIZE_CONTENT);

  make_button(btnEdit, jobPane, nullptr, 0, 0, gridTop, half, gridH);
  make_button(btnStart, jobPane, start_fire, 0, half + 8, gridTop, half, gridH);
  make_button(btnMoveUp, jobPane, move_fire, -1, 0, gridTop + gridH + 6, half, gridH);
  make_button(btnMoveDown, jobPane, move_fire, 1, half + 8, gridTop + gridH + 6, half, gridH);

  lblNote = lv_label_create(jobPane);
  lv_obj_set_style_text_font(lblNote, sora_font(400, 11), 0);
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
  lv_obj_t *o = build_statement(removePane, top - 6, &icon_trash, C_PRINT_ERR_BG, C_PRINT_STOP, C_PRINT_STOP_TEXT, 6);
  lv_label_set_text(middle(words(o, 700, 24, C_TEXT)), "Remove from queue?");
  lblRemoveName = middle(words(o, 400, 14, C_PRINT_DIM));
  lv_label_set_text(middle(words(o, 400, 13, C_PRINT_WAIT)), "The archive copy is kept.");
  btnCancel = UiButton();
  ui_button_create(btnCancel, removePane, cancel_fire);
  lv_obj_set_pos(btnCancel.btn, 0, print_px(top));
  lv_obj_set_size(btnCancel.btn, print_px(half), print_px(48));
  make_button(btnConfirm, removePane, remove_fire, 0, half + 8, top, half, 48);
}

static void build()
{
  if (box) return;
  box = ui_box(lv_screen_active());
  lv_obj_set_style_bg_color(box, lv_color_hex(C_PRINT_BG), 0);
  head = part(box, PAD, PAD, INNER_W, HEAD_H);
  make_symbol(btnBack, head, LV_SYMBOL_LEFT, back_fire, 0, 0, 0, 44, HEAD_H);
  lv_obj_t *names = part(head, 52, 2, INNER_W - 52, HEAD_H - 2);
  lv_obj_set_flex_flow(names, LV_FLEX_FLOW_COLUMN);
  lblTitle = words(names, 700, 17, C_TEXT);
  lv_obj_set_width(lblTitle, lv_pct(100));
  lblSub = words(names, 400, 11, C_PRINT_DIM);
  lv_obj_set_width(lblSub, lv_pct(100));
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
    lv_obj_set_style_bg_color(row[i], lv_color_hex(printing ? 0x0F1D33 : C_PRINT_CARD), 0);
    lv_obj_set_style_border_color(row[i], lv_color_hex(printing ? 0x1E4A8A : C_PRINT_LINE), 0);
    snprintf(text, sizeof(text), "%d", w.first + i + 1);
    say(lblPlace[i], text);
    say(lblName[i], q.name);
    queue_row_line(text, sizeof(text), q);
    say(lblLine[i], text);
    draw_pill(pill[i], lblPill[i], q);
  }

  ui_button_enable(btnUp, w.up);
  ui_button_enable(btnDown, w.down);
  quiet_look(btnUp, w.up ? C_TEXT : C_CARET_OFF);
  quiet_look(btnDown, w.down ? C_TEXT : C_CARET_OFF);
  const bool dots = w.pages <= MAX_DOTS;
  for (int i = 0; i < MAX_DOTS; i++) {
    ui_show(dot[i], dots && i < w.pages);
    lv_obj_align(dot[i], LV_ALIGN_CENTER, 0, print_px(i * 14 - (w.pages - 1) * 7));
    lv_obj_set_style_bg_color(dot[i], lv_color_hex(i == w.page ? 0x4C9AFF : C_PRINT_TRACK), 0);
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
  // Editing a job is a set of screens of its own, not built yet: the button keeps its place.
  draw_button(btnEdit, "Edit", &icon_edit, Kind::Quiet, false, q.id);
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
  ui_outline_button(btnCancel, C_PRINT_QUIET, under ? C_PRINT_OFF : C_PRINT_QUIET_TEXT, sora_font(600, 15));
  lv_obj_center(btnCancel.label);
  draw_button(btnConfirm, under ? "Removing..." : "Remove", &icon_hold, Kind::Stop,
              !ui_busy() && info.state == QueueState::Ready, id);
}

void queue_draw(const Roster &r)
{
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

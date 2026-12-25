// 480x272 screens that edit a queued job, one question at a time: where it prints, which slots
// feed it, when it starts, and a last look before saving. They stand in front of the Queue
// screen. Nothing is sent before the last one.
#include "fonts.h"
#include "icons.h"
#include "job_edit.h"
#include "ui/480x272/ui_internal.h"
#include "ui/480x272/ui_parts.h"
#include "ui/logic/ui_jobedit.h"
#include "ui/logic/ui_logic.h"

#include <Arduino.h>
#include <cstdio>
#include <cstring>

static const int FOOT_H = 48, FOOT_Y = BODY_H - FOOT_H, NEXT_W = 236; // the last row of every step
static const int HALF = (INNER_W - 8) / 2;
static const uint32_t C_PICKED = 0x12262A, C_NEXT_OFF = 0x17233A;
static const uint32_t IDLE_MS = 5 * 60000; // left alone: back to the job, nothing saved

static bool showing = false;
static JobStep step = JobStep::Target;
static QueueView view;
static JobStore store;
static JobDraft draft;
static bool ready = false;     // the job has been read, and `draft` begun
static bool asked = false, saving = false;
static int traysWanted = 0;    // a printer whose slots are still to be asked for
static uint32_t storeSeq = 0, queueSeq = 0;
static int page = 0;
static int filament = 0, pick = -1; // the slot picker's
static bool pickExact = false;

// The whole screen is made again for every draw. ui_update never draws under a finger, so no
// press is lost to it, and each step can be written down as it looks.
static lv_obj_t *box;
static UiButton btnHead[2], btnPage[2], btnStep[6], btnCancel;
static IconButton btnNext;

// ---------------------------------------------------------------- small parts

static void redraw()
{
  lv_indev_wait_release(lv_indev_get_next(nullptr));
  ui_redraw_soon();
}

static void go(JobStep to)
{
  step = to;
  page = 0;
  redraw();
}

// Anything that is not a button but can be tapped: cards, tiles, rows, switches.
typedef void (*TapFn)(int);
static void tapped(lv_event_t *e)
{
  static bool swallowed = false;
  if (lv_event_get_code(e) == LV_EVENT_PRESSED) swallowed = ui_touch_wakes();
  else if (lv_event_get_code(e) == LV_EVENT_CLICKED && !swallowed)
    ((TapFn)lv_event_get_user_data(e))((int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target_obj(e)));
}

static void on_tap(lv_obj_t *o, TapFn fn, int index)
{
  lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_user_data(o, (void *)(intptr_t)index);
  lv_obj_add_event_cb(o, tapped, LV_EVENT_PRESSED, (void *)fn);
  lv_obj_add_event_cb(o, tapped, LV_EVENT_CLICKED, (void *)fn);
}

static lv_obj_t *text(lv_obj_t *parent, int weight, int size, uint32_t color, const char *s, bool wide = false)
{
  lv_obj_t *l = words(parent, weight, size, color);
  lv_label_set_text(l, s);
  lv_obj_set_width(l, wide ? lv_pct(100) : LV_SIZE_CONTENT);
  return l;
}

static lv_obj_t *column(lv_obj_t *parent, int gap) // takes what width its row leaves
{
  lv_obj_t *o = ui_plain(parent);
  lv_obj_set_size(o, 0, LV_SIZE_CONTENT);
  lv_obj_set_flex_grow(o, 1);
  lv_obj_set_flex_flow(o, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(o, print_px(gap), 0);
  return o;
}

static void colour_dot(lv_obj_t *parent, int size, uint32_t rgb)
{
  lv_obj_t *o = part(parent, 0, 0, size, size);
  paint(o, rgb, C_PRINT_OFF, size / 2);
  lv_obj_set_style_border_width(o, 1, 0); // keeps black visible on the dark cards
}

static lv_obj_t *card(lv_obj_t *parent, int x, int y, int w, int h, bool picked)
{
  lv_obj_t *o = part(parent, x, y, w, h);
  paint(o, picked ? C_PICKED : C_PRINT_CARD, picked ? C_PRINT_TEAL : C_PRINT_LINE, 12);
  return o;
}

static void upright(lv_obj_t *o, int gap) // stacks its parts in its middle
{
  lv_obj_set_flex_flow(o, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(o, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(o, print_px(gap), 0);
}

static void make_switch(lv_obj_t *parent, bool on)
{
  lv_obj_t *track = part(parent, 0, 0, 44, 24);
  paint(track, on ? C_PRINT_TEAL : C_PRINT_TRACK, 0, 12);
  lv_obj_set_style_border_width(track, 0, 0);
  lv_obj_t *knob = part(track, on ? 23 : 3, 3, 18, 18);
  paint(knob, on ? C_PRINT_BG : C_PRINT_DIM, 0, 9);
  lv_obj_set_style_border_width(knob, 0, 0);
}

// A row with a switch at its end. The whole row is the target.
static void switch_row(lv_obj_t *parent, int x, int y, int w, int h, const char *label, bool on, TapFn fn, int index)
{
  lv_obj_t *r = card(parent, x, y, w, h, false);
  lv_obj_set_style_radius(r, print_px(10), 0);
  lv_obj_set_style_pad_hor(r, print_px(10), 0);
  in_a_row(r, 8);
  lv_obj_t *l = text(r, 600, 13, C_TEXT, label);
  lv_obj_set_flex_grow(l, 1);
  make_switch(r, on);
  on_tap(r, fn, index);
}

static void next_button(lv_obj_t *parent, const char *label, void (*fire)(UiButton &), bool on)
{
  make_button(btnNext, parent, fire, 0, INNER_W - NEXT_W, FOOT_Y, NEXT_W, FOOT_H);
  ui_button_set(btnNext.b, label, Kind::Neutral, false);
  ui_button_enable(btnNext.b, on);
  ui_fill_button(btnNext.b, on ? C_PRINT_PAUSE : C_NEXT_OFF, on ? C_TEXT : C_PRINT_OFF, sora_font(600, 16));
  ui_place_icon(btnNext.b, btnNext.icon, nullptr, C_TEXT);
}

static void outline_button(lv_obj_t *parent, const char *label, void (*fire)(UiButton &), int x, int w, bool on)
{
  btnCancel = UiButton();
  ui_button_create(btnCancel, parent, fire);
  lv_obj_set_pos(btnCancel.btn, print_px(x), print_px(FOOT_Y));
  lv_obj_set_size(btnCancel.btn, print_px(w), print_px(FOOT_H));
  ui_button_set(btnCancel, label, Kind::Quiet, false);
  ui_button_enable(btnCancel, on);
  ui_outline_button(btnCancel, C_PRINT_QUIET, on ? C_PRINT_QUIET_TEXT : C_PRINT_OFF, sora_font(600, 15));
}

static void page_button(int i, lv_obj_t *parent, const char *symbol, void (*fire)(UiButton &), int x, int y, int w, int h, bool on)
{
  make_symbol(btnPage[i], parent, symbol, fire, i ? 1 : -1, x, y, w, h);
  ui_button_enable(btnPage[i], on);
  quiet_look(btnPage[i], on ? C_TEXT : C_CARET_OFF);
}

// ---------------------------------------------------------------- what a tap does

static void back_fire(UiButton &)
{
  if (!ready || step == JobStep::Target) {
    jobedit_close();
    return;
  }
  go(job_prev(step, draft));
}

static void close_fire(UiButton &) { jobedit_close(); }
static void next_fire(UiButton &) { go(job_next(step, draft)); }

static void page_fire(UiButton &b)
{
  page += b.tag;
  redraw();
}

// Another printer, or the same one read again: its slots are not those on the screen.
static void read_trays(int printerId)
{
  store.trays = JobTrays();
  store.trays.printerId = printerId;
  traysWanted = printerId;
}

static void reread_fire(UiButton &)
{
  read_trays(draft.printerId);
  redraw();
}

static void target_tap(int any)
{
  draft.any = any != 0;
  if (!draft.any && draft.printerId > 0 && store.trays.printerId != draft.printerId) read_trays(draft.printerId);
  redraw();
}

static void printer_tap(int id)
{
  if (id != draft.printerId) {
    draft.printerId = id;
    draft.picked = false;
    for (int &tray : draft.tray) tray = -1;
    read_trays(id);
  }
  redraw();
}

static void filament_tap(int i)
{
  filament = i;
  pick = draft.tray[i];
  pickExact = draft.exact[i];
  go(JobStep::Slot);
  for (int k = 0; k < store.trays.count; k++)
    if (store.trays.trays[k].id == pick) page = k / JOB_TILES;
}

static void slot_tap(int id)
{
  pick = id;
  redraw();
}

static void exact_tap(int)
{
  pickExact = !pickExact;
  redraw();
}

static void use_fire(UiButton &)
{
  draft.tray[filament] = pick;
  draft.exact[filament] = pickExact;
  draft.picked = true;
  const int on = filament / JOB_FILAMENT_ROWS;
  go(JobStep::Filament);
  page = on;
}

static void when_tap(int w)
{
  draft.when = (JobWhen)w;
  redraw();
}

static void step_fire(UiButton &b)
{
  draft_step(draft, (Stepper)(b.tag / 2), b.tag % 2 ? -1 : 1);
  redraw();
}

static void option_tap(int i)
{
  if (saving) return;
  bool &on = i == 0 ? draft.afterSuccess : i == 1 ? draft.powerOff : draft.askOutcome;
  on = !on;
  redraw();
}

static void save_fire(UiButton &)
{
  bambuddy_job_changes(draft, store.job.identity);
  ui_send_queue(Command::QueueEdit, 0, view);
  saving = ui_pending(Command::QueueEdit, view.item.id);
  redraw();
}

// ---------------------------------------------------------------- the steps

static void head(const char *title, const char *sub, uint32_t subColour = C_PRINT_DIM)
{
  lv_obj_t *h = part(box, PAD, PAD, INNER_W, HEAD_H);
  const bool first = !ready || step == JobStep::Target;
  make_symbol(btnHead[0], h, first ? LV_SYMBOL_CLOSE : LV_SYMBOL_LEFT, back_fire, 0, 0, 0, 44, HEAD_H);
  ui_button_enable(btnHead[0], !saving);
  quiet_look(btnHead[0], saving ? C_PRINT_OFF : C_TEXT);
  lv_obj_t *names = part(h, 52, 2, INNER_W - 52 - (step == JobStep::Filament ? 190 : 72), HEAD_H - 2);
  lv_obj_set_flex_flow(names, LV_FLEX_FLOW_COLUMN);
  text(names, 700, 17, C_TEXT, title, true);
  text(names, 400, 11, subColour, sub, true);
  const int at = ready ? job_dot(step) : -1;
  if (at < 0) return;
  lv_obj_t *dots = ui_plain(h);
  lv_obj_set_size(dots, LV_SIZE_CONTENT, print_px(6));
  in_a_row(dots, 4);
  for (int i = 0; i < 5; i++) {
    lv_obj_t *d = part(dots, 0, 0, i == at ? 16 : 6, 6);
    paint(d, i == at ? C_PRINT_TEAL : i < at ? 0x2A6F6B : C_PRINT_TRACK, 0, 3);
    lv_obj_set_style_border_width(d, 0, 0);
  }
  lv_obj_align(dots, LV_ALIGN_RIGHT_MID, 0, 0);
}

static void statement(lv_obj_t *parent, int h, const char *line)
{
  lv_obj_t *o = build_statement(parent, h, &icon_queue_sm, C_PRINT_CARD, C_PRINT_TRACK, C_PRINT_QUIET_TEXT, 8);
  lv_obj_t *l = middle(words(o, 400, 14, C_PRINT_WAIT));
  ui_set_text(l, line, 2);
}

static void target_card(lv_obj_t *parent, int x, bool any, const char *title, const char *sub, bool can)
{
  const bool picked = can && draft.any == any && (any || draft.printerId > 0 || view.item.printerId <= 0);
  lv_obj_t *c = card(parent, x, 70, HALF, 86, picked);
  lv_obj_set_style_pad_hor(c, print_px(12), 0);
  in_a_row(c, 10);
  lv_obj_t *ring = part(c, 0, 0, 44, 44);
  paint(ring, C_PRINT_BG, picked ? C_PRINT_TEAL : C_PRINT_TRACK, 22);
  lv_obj_center(ui_icon(ring, any ? &icon_users : &icon_print, picked ? C_PRINT_TEAL : C_PRINT_WAIT));
  lv_obj_t *names = column(c, 2);
  text(names, 700, 16, can ? C_TEXT : C_PRINT_OFF, title, true);
  text(names, 400, 11, C_PRINT_DIM, sub, true);
  if (can) on_tap(c, target_tap, any);
}

static void draw_target(lv_obj_t *b)
{
  const JobDetail &j = store.job;
  char line[80], label[40];
  head("Edit job", j.name);
  lv_obj_t *strip = card(b, 0, 0, INNER_W, 64, false);
  lv_obj_set_style_pad_hor(strip, print_px(12), 0);
  in_a_row(strip, 10);
  lv_obj_t *names = column(strip, 4);
  text(names, 700, 17, C_TEXT, j.name, true);
  lv_obj_t *what = ui_plain(names);
  lv_obj_set_size(what, lv_pct(100), LV_SIZE_CONTENT);
  in_a_row(what, 4);
  for (int i = 0; i < j.filamentCount && i < 6; i++) colour_dot(what, 12, j.filaments[i].rgb);
  job_amount(line, sizeof(line), j);
  text(what, 400, 11, C_PRINT_DIM, line);
  if (j.sliced[0]) {
    snprintf(label, sizeof(label), "SLICED FOR %s", j.sliced);
    text(strip, 600, 10, C_PRINT_TEAL, label);
  }
  const char *model = job_model(j);
  target_card(b, 0, false, "Specific printer", "Pick which one", true);
  snprintf(label, sizeof(label), "Any %s", *model ? model : "printer");
  target_card(b, HALF + 8, true, label, *model ? "First idle one takes it" : "The file names no model", *model);
  next_button(b, "Next", next_fire, true);
}

static void draw_printers(lv_obj_t *b, const Roster &r)
{
  static const struct {
    const char *text;
    uint32_t bg, ink;
  } state[] = {{"Printing", 0x0F1D33, 0x4C9AFF}, {"Paused", C_PRINT_LOST_BG, C_PRINT_PAUSE_TEXT}, {"Error", C_PRINT_ERR_BG, C_PRINT_STOP_TEXT},
               {"Idle", 0x102418, C_PRINT_OK}, {"Offline", C_PRINT_LOST_BG, C_PRINT_PAUSE_TEXT}}; // in the order of PrinterPill
  const int gap = 6, tileW = (INNER_W - 48 - 8 - gap) / 2, tileH = (FOOT_Y - 6 - gap) / 2;
  const PrinterCard *fit[MAX_PRINTERS];
  int n = 0, hidden = 0;
  for (int i = 0; i < r.count; i++) {
    if (job_model_fits(store.job, r.printers[i].model)) fit[n++] = &r.printers[i];
    else hidden++;
  }
  char line[64];
  if (hidden) snprintf(line, sizeof(line), "%d hidden (other model)", hidden);
  else snprintf(line, sizeof(line), "The job goes to one printer");
  head("Choose printer", line);
  const int pages = n ? (n + JOB_TILES - 1) / JOB_TILES : 1;
  if (page >= pages) page = pages - 1;
  if (page < 0) page = 0;
  if (!n) statement(b, FOOT_Y - 6, r.known ? "No printer here can run this file." : "The printers haven't been read yet.");
  for (int i = 0; i < JOB_TILES && page * JOB_TILES + i < n; i++) {
    const PrinterCard &p = *fit[page * JOB_TILES + i];
    const bool picked = p.id == draft.printerId;
    lv_obj_t *c = card(b, i % 2 * (tileW + gap), i / 2 * (tileH + gap), tileW, tileH, picked);
    lv_obj_set_style_pad_hor(c, print_px(7), 0);
    in_a_row(c, 6);
    lv_obj_t *mark = part(c, 0, 0, 20, 20); // round: one can be chosen
    paint(mark, picked ? C_PRINT_TEAL : C_PRINT_BG, picked ? C_PRINT_TEAL : C_PRINT_QUIET, 10);
    if (picked) lv_obj_center(ui_icon(mark, &icon_check_sm, C_PRINT_BG));
    lv_obj_t *names = column(c, 1);
    text(names, 700, 14, C_TEXT, p.name, true);
    text(names, 400, 11, C_PRINT_DIM, p.model, true);
    lv_obj_t *label, *pill = make_pill(c, label);
    lv_label_set_text(label, state[(int)p.pill].text);
    lv_obj_set_style_bg_color(pill, lv_color_hex(state[(int)p.pill].bg), 0);
    lv_obj_set_style_text_color(label, lv_color_hex(state[(int)p.pill].ink), 0);
    on_tap(c, printer_tap, p.id);
  }
  if (pages > 1) {
    page_button(0, b, LV_SYMBOL_UP, page_fire, INNER_W - 48, 0, 48, 52, page > 0);
    page_button(1, b, LV_SYMBOL_DOWN, page_fire, INNER_W - 48, FOOT_Y - 6 - 52, 48, 52, page + 1 < pages);
    snprintf(line, sizeof(line), "%d/%d", page + 1, pages);
    lv_obj_t *l = text(b, 600, 13, C_PRINT_DIM, line);
    lv_obj_update_layout(l);
    lv_obj_set_pos(l, print_px(INNER_W - 24) - lv_obj_get_width(l) / 2, print_px((FOOT_Y - 6) / 2) - lv_obj_get_height(l) / 2);
  }
  next_button(b, "Next", next_fire, job_can_go_on(step, draft, store.trays));
}

static void filament_row(lv_obj_t *b, int i, int y, int w, int h)
{
  const JobFilament &f = store.job.filaments[i];
  const JobTrays &t = store.trays;
  char line[80];
  lv_obj_t *r = card(b, 0, y, w, h, false);
  lv_obj_set_style_radius(r, print_px(10), 0);
  lv_obj_set_style_pad_hor(r, print_px(10), 0);
  in_a_row(r, 8);
  colour_dot(r, 18, f.rgb);
  lv_obj_t *names = part(r, 0, 0, 104, 34);
  upright(names, 0);
  lv_obj_set_flex_align(names, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  text(names, 700, 14, C_TEXT, f.type, true);
  if (draft.exact[i]) snprintf(line, sizeof(line), "%.1f g \xC2\xB7 exact", (double)f.grams);
  else snprintf(line, sizeof(line), "%.1f g", (double)f.grams);
  text(names, 400, 11, C_PRINT_DIM, line, true);
  ui_icon(r, &icon_right, C_PRINT_OFF);

  lv_obj_t *chip = part(r, 0, 0, 0, 34);
  lv_obj_set_flex_grow(chip, 1);
  lv_obj_set_style_pad_hor(chip, print_px(8), 0);
  in_a_row(chip, 8);
  const JobTray *tray = draft.any ? nullptr : tray_by_id(t, draft.tray[i]);
  if (draft.any || t.state != QueueState::Ready) {
    paint(chip, C_PRINT_BG, C_PRINT_QUIET, 8);
    lv_obj_t *l = text(chip, 400, 12, C_PRINT_DIM,
                       draft.any ? "Matched when a printer takes the job"
                       : t.state == QueueState::None ? "Reading its slots..."
                       : draft.tray[i] >= 0 ? "Keeps its slot, not checked" : "Matched when the job starts");
    lv_obj_set_flex_grow(l, 1);
    return;
  }
  const bool good = tray && tray_matches(f, *tray) && tray_fits(f, *tray, draft.exact[i]);
  paint(chip, good ? 0x0E2523 : 0x2A1D08, good ? 0x1F5C58 : C_PRINT_WRENCH, 8);
  if (tray) {
    colour_dot(chip, 14, tray->slot.rgb);
    job_slot(line, sizeof(line), *tray);
  } else snprintf(line, sizeof(line), "No %s chosen", f.type);
  lv_obj_t *l = text(chip, 600, 13, good ? C_TEXT : 0xFFD9A0, line);
  lv_obj_set_flex_grow(l, 1);
  if (tray && tray->remainG >= 0) {
    snprintf(line, sizeof(line), "%d g", tray->remainG);
    text(chip, 400, 11, tray->remainG < f.grams ? C_PRINT_PAUSE_TEXT : C_PRINT_DIM, line);
  }
  ui_icon(chip, good ? &icon_check_sm : &icon_warn_sm, good ? C_PRINT_OK : C_PRINT_PAUSE_TEXT);
  on_tap(r, filament_tap, i);
}

static void draw_filament(lv_obj_t *b)
{
  const JobDetail &j = store.job;
  const JobTrays &t = store.trays;
  const bool canPick = !draft.any && j.filamentsKnown && t.state == QueueState::Ready;
  head("Filament", !j.filamentsKnown ? "Bambuddy chooses the slots" : draft.any ? "Bambuddy matches the slots"
                   : canPick && !t.connected ? "Printer is off: slots as last seen"
                   : canPick ? "Tap a row to change its slot" : t.state == QueueState::None ? "Asking Bambuddy..." : "Couldn't read the slots");
  if (!draft.any && j.filamentsKnown) {
    make_symbol(btnHead[1], box, "", reread_fire, 0, PAD + INNER_W - 40, PAD, 40, HEAD_H);
    lv_obj_center(ui_icon(btnHead[1].btn, &icon_reread, C_TEXT));
    ui_button_enable(btnHead[1], t.state != QueueState::None);
    quiet_look(btnHead[1], C_TEXT);
    const SlotTrouble trouble = slot_trouble(draft, j, t);
    if (trouble == SlotTrouble::Colour || trouble == SlotTrouble::Missing) {
      lv_obj_t *label, *pill = make_pill(box, label);
      lv_obj_set_height(pill, print_px(26));
      lv_obj_set_style_radius(pill, print_px(8), 0);
      lv_obj_set_style_bg_color(pill, lv_color_hex(C_PRINT_LOST_BG), 0);
      lv_obj_set_style_text_color(label, lv_color_hex(C_PRINT_PAUSE_TEXT), 0);
      lv_label_set_text(label, trouble == SlotTrouble::Colour ? "Colour mismatch" : "Slot missing");
      lv_obj_align(pill, LV_ALIGN_TOP_RIGHT, -print_px(PAD + 48), print_px(PAD + 7));
    }
  }
  if (!j.filamentsKnown) statement(b, FOOT_Y - 6, "The slots for this job are matched by Bambuddy when it starts.");
  const int pages = j.filamentCount ? (j.filamentCount + JOB_FILAMENT_ROWS - 1) / JOB_FILAMENT_ROWS : 1;
  if (page >= pages) page = pages - 1;
  if (page < 0) page = 0;
  const int gap = 6, h = (FOOT_Y - 6 - 2 * gap) / JOB_FILAMENT_ROWS, w = pages > 1 ? INNER_W - 56 : INNER_W;
  for (int i = 0; i < JOB_FILAMENT_ROWS && page * JOB_FILAMENT_ROWS + i < j.filamentCount; i++)
    filament_row(b, page * JOB_FILAMENT_ROWS + i, i * (h + gap), w, h);
  if (pages > 1) {
    page_button(0, b, LV_SYMBOL_UP, page_fire, INNER_W - 48, 0, 48, 72, page > 0);
    page_button(1, b, LV_SYMBOL_DOWN, page_fire, INNER_W - 48, FOOT_Y - 6 - 72, 48, 72, page + 1 < pages);
  }
  char cost[24];
  job_cost(cost, sizeof(cost), j);
  if (cost[0]) {
    lv_obj_t *foot = part(b, 4, FOOT_Y, 200, FOOT_H);
    upright(foot, 0);
    lv_obj_set_flex_align(foot, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    text(foot, 400, 11, C_PRINT_DIM, "Filament cost");
    text(foot, 700, 17, C_TEXT, cost);
  }
  next_button(b, "Next", next_fire, !j.filamentsKnown || job_can_go_on(step, draft, t));
}

static void draw_slots(lv_obj_t *b)
{
  const JobFilament &f = store.job.filaments[filament];
  const JobTrays &t = store.trays;
  const int arrow = 36, gap = 6, tileH = 108;
  char line[64];
  snprintf(line, sizeof(line), "For %s%s%s, %.1f g", f.type, f.colour[0] ? " " : "", f.colour, (double)f.grams);
  head("Choose slot", line);
  const int pages = t.count ? (t.count + JOB_TILES - 1) / JOB_TILES : 1;
  if (page >= pages) page = pages - 1;
  if (page < 0) page = 0;
  const int left = pages > 1 ? arrow + gap : 0, tileW = (INNER_W - 2 * left - 3 * gap) / JOB_TILES;
  if (!t.count) statement(b, tileH, "Nothing is loaded in this printer.");
  const JobTray *chosen = tray_by_id(t, pick);
  if (chosen && !tray_fits(f, *chosen, pickExact)) chosen = nullptr;
  for (int i = 0; i < JOB_TILES && page * JOB_TILES + i < t.count; i++) {
    const JobTray &tray = t.trays[page * JOB_TILES + i];
    const bool fits = tray_fits(f, tray, pickExact), match = tray_matches(f, tray);
    lv_obj_t *c = card(b, left + i * (tileW + gap), 0, tileW, tileH, chosen == &tray);
    lv_obj_set_style_pad_all(c, print_px(8), 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_t *top = ui_plain(c);
    lv_obj_set_size(top, lv_pct(100), print_px(18));
    in_a_row(top, 6);
    colour_dot(top, 16, tray.slot.rgb);
    format_slot(line, sizeof(line), tray.slot);
    lv_obj_t *l = text(top, 700, 12, C_TEXT, line);
    lv_obj_set_flex_grow(l, 1);
    if (match) ui_icon(top, &icon_check_sm, C_PRINT_OK);
    text(c, 700, 13, C_TEXT, tray.slot.type, true);
    ui_set_text(text(c, 400, 11, C_PRINT_DIM, "", true), tray.name[0] ? tray.name : "Not in the inventory", 2);
    if (tray.remainG >= 0) snprintf(line, sizeof(line), "%d g", tray.remainG);
    text(c, 400, 11, tray.remainG >= 0 && tray.remainG < f.grams ? C_PRINT_PAUSE_TEXT : C_PRINT_DIM, tray.remainG >= 0 ? line : "", true);
    if (fits) on_tap(c, slot_tap, tray.id);
    else lv_obj_set_style_opa(c, LV_OPA_40, 0);
  }
  if (pages > 1) {
    page_button(0, b, LV_SYMBOL_LEFT, page_fire, 0, 0, arrow, tileH, page > 0);
    page_button(1, b, LV_SYMBOL_RIGHT, page_fire, INNER_W - arrow, 0, arrow, tileH, page + 1 < pages);
  }
  switch_row(b, 0, tileH + 5, INNER_W, 44, "Force colour match", pickExact, exact_tap, 0);
  outline_button(b, "Cancel", back_fire, 0, INNER_W - NEXT_W - 8, true);
  if (chosen) {
    char slot[12];
    format_slot(slot, sizeof(slot), chosen->slot);
    snprintf(line, sizeof(line), "Use %s", slot);
  } else snprintf(line, sizeof(line), "Choose a slot");
  next_button(b, line, use_fire, chosen != nullptr);
}

static void draw_when(lv_obj_t *b)
{
  const int gap = 8, w = (INNER_W - 2 * gap) / 3, h = FOOT_Y - 8;
  char place[32];
  QueueInfo info;
  bambuddy_queue_info(info);
  snprintf(place, sizeof(place), store.job.staged ? "Stays %d of %d, staged" : "Stays %d of %d", view.index + 1, info.total);
  const struct {
    JobWhen when;
    const lv_image_dsc_t *icon;
    const char *title, *sub;
    bool can;
  } cards[] = {
      {JobWhen::Top, &icon_clock, "ASAP", view.whole ? "Top of the queue" : "The queue is too long", view.whole},
      {JobWhen::Place, &icon_queue, "Queue", place, true},
      {JobWhen::Later, &icon_calendar, "Schedule", store.now ? "Pick a time" : "No clock to go by", store.now != 0},
  };
  head("When to print", store.job.name);
  for (int i = 0; i < 3; i++) {
    const bool picked = draft.when == cards[i].when;
    lv_obj_t *c = card(b, i * (w + gap), 0, w, h, picked);
    lv_obj_set_style_pad_hor(c, print_px(8), 0);
    upright(c, 6);
    ui_icon(c, cards[i].icon, !cards[i].can ? C_PRINT_OFF : picked ? C_PRINT_TEAL : C_PRINT_WAIT);
    text(c, 700, 17, cards[i].can ? C_TEXT : C_PRINT_OFF, cards[i].title);
    middle(text(c, 400, 11, C_PRINT_DIM, cards[i].sub));
    if (cards[i].can) on_tap(c, when_tap, (int)cards[i].when);
  }
  next_button(b, "Next", next_fire, true);
}

static void draw_schedule(lv_obj_t *b)
{
  static const char *const names[] = {"DAYS", "HOURS", "MINUTES"};
  const int gap = 8, w = (INNER_W - 2 * gap) / 3, h = 46, boxH = FOOT_Y - 8 - 2 * (h + 4);
  const int value[] = {draft.days, draft.hours, draft.minutes};
  char line[64], when[40];
  job_when(when, sizeof(when), draft, store.job, store.now);
  if (!job_can_go_on(step, draft, store.trays)) snprintf(line, sizeof(line), "Pick a time from now");
  else if (strncmp(when, "In ", 3) == 0) snprintf(line, sizeof(line), "Starts in %s", when + 3);
  else snprintf(line, sizeof(line), "%s", when);
  head("Start in", line, C_PRINT_TEAL);
  for (int i = 0; i < 3; i++) {
    const int x = i * (w + gap);
    make_symbol(btnStep[i * 2], b, LV_SYMBOL_UP, step_fire, i * 2, x, 0, w, h);
    make_symbol(btnStep[i * 2 + 1], b, LV_SYMBOL_DOWN, step_fire, i * 2 + 1, x, FOOT_Y - 8 - h, w, h);
    lv_obj_t *c = card(b, x, h + 4, w, boxH, true);
    lv_obj_set_style_radius(c, print_px(10), 0);
    upright(c, 0);
    text(c, 600, 10, C_PRINT_TEAL, names[i]);
    snprintf(line, sizeof(line), "%d", value[i]);
    text(c, 700, 22, C_TEXT, line);
  }
  next_button(b, "Next", next_fire, job_can_go_on(step, draft, store.trays));
}

static void where(char *out, size_t size, const Roster &r)
{
  if (draft.any) {
    snprintf(out, size, "Any %s", job_model(store.job));
    return;
  }
  snprintf(out, size, "%s", draft.printerId > 0 ? view.item.printerId == draft.printerId ? view.item.printer : "Printer" : "No printer chosen");
  for (int i = 0; i < r.count; i++)
    if (r.printers[i].id == draft.printerId) snprintf(out, size, "%s", r.printers[i].name);
}

static void draw_review(lv_obj_t *b, const Roster &r)
{
  static const char *const options[] = {"Only start if previous print succeeded", "Power off printer when done", "Ask for outcome"};
  const bool on[] = {draft.afterSuccess, draft.powerOff, draft.askOutcome};
  const int rowH = 36, gap = 4;
  char line[80];
  head("Review", store.job.name);
  lv_obj_t *strip = card(b, 0, 0, INNER_W, 36, false);
  lv_obj_set_style_pad_hor(strip, print_px(10), 0);
  in_a_row(strip, 10);
  where(line, sizeof(line), r);
  text(strip, 700, 14, C_TEXT, line);
  job_amount(line, sizeof(line), store.job);
  lv_obj_set_flex_grow(text(strip, 400, 11, C_PRINT_DIM, line), 1);
  job_when(line, sizeof(line), draft, store.job, store.now);
  text(strip, 700, 12, C_PRINT_TEAL, line);
  for (int i = 0; i < 3; i++) switch_row(b, 0, (i + 1) * (rowH + gap), INNER_W, rowH, options[i], on[i], option_tap, i);

  const bool changed = draft_changed(draft, store.job);
  outline_button(b, "Cancel", close_fire, 0, INNER_W - NEXT_W - 8, !saving);
  make_button(btnNext, b, save_fire, 0, INNER_W - NEXT_W, FOOT_Y, NEXT_W, FOOT_H);
  draw_button(btnNext, saving ? "Saving..." : changed ? "Save changes" : "Nothing changed", changed && !saving ? &icon_hold : nullptr,
              Kind::Neutral, changed && !ui_busy(), view.item.id);
}

static void draw_saved(const Roster &r)
{
  char line[96], place[40], when[40];
  lv_obj_t *b = part(box, PAD, PAD, INNER_W, 256);
  lv_obj_t *o = build_statement(b, 256 - FOOT_H - 6, &icon_check, 0x102418, 0x2A6F3E, C_PRINT_OK, 8);
  lv_label_set_text(middle(words(o, 700, 24, C_PRINT_OK)), "Changes saved");
  where(place, sizeof(place), r);
  job_when(when, sizeof(when), draft, store.job, store.now);
  snprintf(line, sizeof(line), "%s \xC2\xB7 %s", place, when);
  lv_label_set_text(middle(words(o, 400, 14, C_PRINT_WAIT)), store.job.name);
  lv_label_set_text(middle(words(o, 400, 14, C_PRINT_WAIT)), line);
  lv_obj_t *foot = part(b, 0, 256 - BODY_H, INNER_W, BODY_H);
  next_button(foot, "Done", close_fire, true);
  lv_obj_set_x(btnNext.b.btn, print_px((INNER_W - NEXT_W) / 2));
}

// ---------------------------------------------------------------- from the Queue screen

void jobedit_open(const QueueView &v)
{
  showing = true;
  view = v;
  store = JobStore();
  storeSeq = bambuddy_job_seq();
  ready = asked = saving = false;
  traysWanted = 0;
  go(JobStep::Target);
}

void jobedit_close()
{
  showing = false;
  if (box) lv_obj_delete_async(box); // it is one of its own buttons that closes it
  box = nullptr;
  redraw();
}

bool jobedit_showing() { return showing; }

bool jobedit_tick()
{
  if (!showing) return false;
  bool changed = false;
  if (!asked) asked = bambuddy_send(Command::LoadJob, view.item.id);
  if (traysWanted && bambuddy_send(Command::LoadTrays, traysWanted)) traysWanted = 0;
  const uint32_t seq = bambuddy_job_seq();
  if (seq != storeSeq) {
    storeSeq = seq;
    static JobStore now;
    bambuddy_job(now);
    if (now.id == view.item.id && !ready) {
      store = now;
      ready = now.state == QueueState::Ready && !now.job.alternatives;
      if (ready) {
        draft_begin(draft, store.job, store.now);
        draft_trays(draft, store.job, store.trays);
      }
      changed = true;
    } else if (now.id == view.item.id && now.trays.printerId == draft.printerId && !traysWanted && store.trays.state == QueueState::None) {
      store.trays = now.trays;
      draft_trays(draft, store.job, store.trays);
      changed = true;
    }
  }
  if (saving) {
    if (ui_answered()) {
      saving = false;
      step = JobStep::Saved;
      changed = true;
    } else if (!ui_pending(Command::QueueEdit, view.item.id)) {
      saving = false;
      changed = true;
    }
  }
  if (!saving && !ui_busy() && millis() - ui_session.activeAt > IDLE_MS) {
    jobedit_close();
    changed = true;
  }
  QueueInfo info;
  bambuddy_queue_info(info);
  return changed || info.seq != queueSeq;
}

void jobedit_draw(const Roster &r)
{
  QueueInfo info;
  bambuddy_queue_info(info);
  queueSeq = info.seq;
  if (info.state == QueueState::Ready && !saving && step != JobStep::Saved) {
    static QueueView now;
    const bool there = bambuddy_queue_job(view.item.id, now);
    if (!there || now.item.kind == QueueKind::Printing) {
      if (!ui_session.noticeUntil) ui_notice(there ? "That job has started" : "That job has left the queue", false);
      jobedit_close();
      return;
    }
    view = now;
  }
  if (box) lv_obj_delete(box); // drawn from ui_update, never from one of its own buttons
  box = ui_box(lv_screen_active());
  lv_obj_set_style_bg_color(box, lv_color_hex(C_PRINT_BG), 0);
  if (step == JobStep::Saved) {
    draw_saved(r);
    return;
  }
  lv_obj_t *b = part(box, PAD, TOP, INNER_W, BODY_H);
  if (!ready) {
    char line[96];
    job_problem(line, sizeof(line), store);
    head("Edit job", view.item.name);
    statement(b, BODY_H, line);
    return;
  }
  switch (step) {
  case JobStep::Target:   draw_target(b); break;
  case JobStep::Printer:  draw_printers(b, r); break;
  case JobStep::Filament: draw_filament(b); break;
  case JobStep::Slot:     draw_slots(b); break;
  case JobStep::When:     draw_when(b); break;
  case JobStep::Schedule: draw_schedule(b); break;
  case JobStep::Review:   draw_review(b, r); break;
  case JobStep::Saved:    break;
  }
}

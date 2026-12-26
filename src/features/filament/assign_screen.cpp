// 480x272 Assign screen: a printer and a spool, each scanned from its tag or picked from a list
// (assign_pick_screen.cpp), then the slot. One tree, made when it is opened and taken away when it
// closes; changes only rewrite labels and colours. Nothing is sent before a button is pressed.
// Opened from Home with nothing chosen, or from the Filament screen for one of its slots.
#include "features/filament/assign_screen.h"
#include "features/filament/assign_pick_screen.h"
#include "features/filament/filament_screen.h"
#include "ui/fonts.h"
#include "ui/icons.h"
#include "platform/nfc.h"
#include "ui/panel.h"
#include "ui/parts.h"
#include "features/filament/assign_view.h"
#include "bambuddy/service.h"
#include "bambuddy/text.h"
#include "ui/button_kind.h"
#include "ui/format.h"
#include "ui/components/button.h"
#include "ui/components/card.h"
#include "ui/components/header.h"
#include "ui/components/icon_button.h"
#include "ui/components/pager.h"
#include "ui/backlight.h"
#include "ui/button.h"
#include "ui/command.h"
#include "ui/metrics.h"
#include "ui/notice.h"
#include "ui/theme.h"
#include "ui/widgets.h"
#include "bambuddy/command_rules.h"

#include <cstdio>
#include <cstring>

static const int GAP = 6, CARDS = 84, SLOTS = 66, BTN_H = 48, REMOVE_W = 150;
static const int CARDS_Y = TOP;
static const int SLOTS_Y = CARDS_Y + CARDS + GAP;
static const int BTN_Y = SLOTS_Y + SLOTS + GAP;
enum { PRINTER, SPOOL };

static lv_obj_t *box, *lblTitle, *lblHint, *lblPage;
static lv_obj_t *emptyCard[2], *emptyNfc[2], *lblScan[2], *lblTap[2], *caret[2];
static lv_obj_t *fillBox[2], *fillMark[2], *spoolHole, *lblKicker[2], *lblName[2], *lblSub[2];
static lv_obj_t *slotArea, *lblPlace, *tile[ASSIGN_PAGE];
static lv_obj_t *lblSlot[ASSIGN_PAGE], *swatch[ASSIGN_PAGE], *lblType[ASSIGN_PAGE], *lblColor[ASSIGN_PAGE];
static lv_obj_t *assignBtn, *assignLbl;
static UiButton btnBack, btnPrev, btnNext;
static IconButton btnRemove;
static bool drawnReader = false;
static Snapshot lastSnap;

static AssignPicks picks;
static bool fromFilament = false; // and Back goes there
static Spool spool;       // what is known of it: from the inventory, or from its tag
static bool spoolRead = false; // looked up in the inventory

static void pulse(void *obj, int32_t v) { lv_obj_set_style_opa((lv_obj_t *)obj, (lv_opa_t)v, 0); }

static void start_pulse(lv_obj_t *o)
{
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, o);
  lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_40);
  lv_anim_set_duration(&a, 800);
  lv_anim_set_playback_duration(&a, 800);
  lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
  lv_anim_set_exec_cb(&a, pulse);
  lv_anim_start(&a);
}

// ---------------------------------------------------------------- what was scanned or picked

void assign_take_printer(int id)
{
  assign_choose_printer(picks, id);
  panel_select_printer(id);
  ui_redraw_soon();
}

void assign_take_spool(const Spool &sp)
{
  spool = sp;
  spoolRead = true;
  assign_choose_spool(picks);
  ui_redraw_soon();
}

static void take_scan(const NfcScan &scan, const Roster &r)
{
  pick_close();
  if (scan.kind == NfcKind::Printer) {
    for (int i = 0; i < r.count; i++)
      if (r.printers[i].id == scan.id) return assign_take_printer(scan.id);
    assign_retry(picks);
    snprintf(picks.error, sizeof(picks.error), "Printer %d is not in the list", scan.id);
  } else if (scan.kind == NfcKind::Spool) {
    Spool sp; // what the tag says, until the inventory has been read
    sp.id = scan.id;
    snprintf(sp.material, sizeof(sp.material), "%s", scan.type[0] ? scan.type : "Spool");
    if (scan.brand[0]) snprintf(sp.name, sizeof(sp.name), "%s", scan.brand);
    else snprintf(sp.name, sizeof(sp.name), "Spool %d", scan.id);
    sp.rgb = parse_rgb(scan.colorHex);
    assign_take_spool(sp);
    spoolRead = false;
  }
}

// A scanned spool, once there is an inventory to find it in. True when the screen changes.
static bool look_up_spool()
{
  if (!picks.spool || spoolRead || bambuddy_spool_state() != SpoolState::Ready) return false;
  spoolRead = true;
  Spool sp;
  if (bambuddy_spool(spool.id, sp)) spool = sp;
  else {
    picks.spool = false;
    snprintf(picks.error, sizeof(picks.error), "Spool %d is not in the inventory", spool.id);
  }
  return true;
}

// ---------------------------------------------------------------- what a tap does

static void back_fire(UiButton &)
{
  ui_cancel_pending();
  if (fromFilament) {
    filament_reopen(picks.printer);
    return;
  }
  nav_open(ScreenId::Home);
  panel_show_queue(); // Home counts the jobs too
}

static void card_tap(int which)
{
  if (ui_busy()) return;
  if (which == PRINTER) pick_printer(picks.printer);
  else pick_spool(picks.spool ? spool.id : 0);
}

static void page_fire(UiButton &b)
{
  picks.page += b.tag; // resolveAssign keeps it in range
  ui_redraw_soon();
}

static void tile_tap(int i)
{
  const int at = picks.page * ASSIGN_PAGE + i;
  const Snapshot &s = lastSnap;
  if (!picks.spool || picks.done == AssignDone::Assigned || ui_busy()) return;
  if (s.printerId != picks.printer || at >= s.slotCount) return;
  assign_choose_slot(picks, slot_code(s.slots[at].ams, s.slots[at].tray));
  ui_redraw_soon();
}

// Where the chosen slot is in the list as it is now, or -1.
static int chosen_slot()
{
  return picks.slot >= 0 && lastSnap.printerId == picks.printer ? slot_index(lastSnap, picks.slot) : -1;
}

static void assign_tap(int)
{
  if (!picks.printer || !picks.spool || picks.slot < 0 || picks.done == AssignDone::Assigned || picks.error[0] || ui_busy()) return;
  const int at = chosen_slot();
  if (at < 0) {
    snprintf(picks.error, sizeof(picks.error), "Slots are not ready yet");
  } else {
    assign_sent(picks, at);
    ui_send(Command::AssignSpool, spool.id, picks.slot);
  }
  ui_redraw_soon();
}

static void draw_remove(const char *words, bool on)
{
  draw_button(btnRemove, words, &icon_hold, Kind::Stop, on, picks.slot + 1);
}

static void remove_fire(UiButton &)
{
  const int at = chosen_slot();
  if (at < 0 || ui_busy()) return;
  assign_sent(picks, at);
  ui_send(Command::UnassignSpool, 0, picks.slot);
  if (ui_busy()) { // at once: the finger is still down, which holds back the redraw
    draw_remove("Removing...", false);
    say(lblHint, "");
  }
  ui_redraw_soon();
}

// ---------------------------------------------------------------- building

static void build()
{
  if (box) return;
  box = make_screen();
  HeaderProps head = header_props("Assign spool", back_fire);
  head.right = INNER_W - 52 - 260;
  const Header h = make_header(box, btnBack, head);
  lblTitle = h.title;
  lblHint = h.sub;
  lblPage = text(box, Text::LabelSmall, C_PRINT_DIM, "");

  const int cardW = (INNER_W - 8) / 2;
  for (int i = 0; i < 2; i++) {
    lv_obj_t *c = emptyCard[i] = card(box, PAD + i * (cardW + 8), CARDS_Y, cardW, CARDS, false);
    on_tap(c, card_tap, i);
    emptyNfc[i] = ui_icon(c, &icon_nfc, C_PRINT_TEAL);
    lv_obj_align(emptyNfc[i], LV_ALIGN_TOP_MID, 0, print_px(5));
    start_pulse(emptyNfc[i]);
    lblScan[i] = text(c, Text::RowTitle, C_TEXT, i == PRINTER ? "Printer" : "Spool");
    lblTap[i] = text(c, Text::Caption, C_PRINT_DIM, "");

    fillBox[i] = part(c, 0, 0, cardW - 4, CARDS - 4);
    lv_obj_set_style_pad_hor(fillBox[i], print_px(10), 0);
    in_a_row(fillBox[i], 10);
    fillMark[i] = part(fillBox[i], 0, 0, 40, 40);
    lv_obj_t *lines = column(fillBox[i], 1);
    lblKicker[i] = text(lines, Text::Caps, C_PRINT_TEAL, "", true);
    lblName[i] = text(lines, Text::Title, C_TEXT, "", true);
    lblSub[i] = text(lines, Text::Caption, C_PRINT_DIM, "", true);
    caret[i] = ui_label(fillBox[i], symbol_font(), C_PRINT_DIM, 0, 0, 0);
    lv_obj_set_width(caret[i], LV_SIZE_CONTENT);
    lv_label_set_text(caret[i], LV_SYMBOL_DOWN);
  }
  lv_obj_center(ui_icon(fillMark[PRINTER], &icon_print, C_PRINT_QUIET_TEXT));
  paint(fillMark[SPOOL], C_PRINT_CARD, C_CARET_OFF, 20);
  spoolHole = part(fillMark[SPOOL], 0, 0, 14, 14);
  paint(spoolHole, C_PRINT_CARD, C_PRINT_CARD, 7);
  lv_obj_center(spoolHole);

  slotArea = part(box, PAD, SLOTS_Y, INNER_W, SLOTS);
  paint(slotArea, C_PRINT_BG, C_PRINT_TRACK, CARD_R);
  lblPlace = text(slotArea, Text::Hint, C_PRINT_OFF, "");
  lv_obj_center(lblPlace);

  make_symbol(btnPrev, box, LV_SYMBOL_LEFT, page_fire, -1, PAD, SLOTS_Y, 36, SLOTS);
  make_symbol(btnNext, box, LV_SYMBOL_RIGHT, page_fire, 1, 480 - PAD - 36, SLOTS_Y, 36, SLOTS);
  for (int i = 0; i < ASSIGN_PAGE; i++) {
    lv_obj_t *t = tile[i] = card(box, 0, SLOTS_Y, 0, SLOTS, false);
    lv_obj_set_style_radius(t, print_px(ROW_R), 0);
    on_tap(t, tile_tap, i);
    lblSlot[i] = text(t, Text::Caps, C_PRINT_DIM, "");
    lv_obj_set_pos(lblSlot[i], print_px(6), print_px(4));
    swatch[i] = part(t, 6, 20, 18, 18);
    lblType[i] = text(t, Text::RowTitle, C_TEXT, "");
    lv_obj_set_pos(lblType[i], print_px(29), print_px(20));
    lblColor[i] = text(t, Text::Caption, C_PRINT_DIM, "");
    lv_obj_set_pos(lblColor[i], print_px(6), print_px(42));
  }

  assignBtn = part(box, PAD, BTN_Y, INNER_W, BTN_H);
  on_tap(assignBtn, assign_tap, 0);
  assignLbl = text(assignBtn, Text::Button, C_PRINT_OFF, "");
  lv_obj_center(assignLbl);
  make_button(btnRemove, box, remove_fire, 0, PAD, BTN_Y, REMOVE_W, BTN_H);
}

// ---------------------------------------------------------------- drawing

static void draw_card(int i, bool filled)
{
  lv_obj_t *c = emptyCard[i];
  lv_obj_set_style_bg_color(c, lv_color_hex(filled ? C_PRINT_CARD : C_PRINT_BG), 0);
  lv_obj_set_style_border_color(c, lv_color_hex(filled ? C_PRINT_TEAL : C_PRINT_QUIET), 0);
  ui_show(emptyNfc[i], !filled && drawnReader);
  ui_show(lblScan[i], !filled);
  ui_show(lblTap[i], !filled);
  ui_show(fillBox[i], filled);
  if (filled) return;
  if (drawnReader) say(lblTap[i], i == PRINTER ? "Scan its tag, or tap to choose" : "Scan its tag, or tap to search");
  else say(lblTap[i], i == PRINTER ? "Tap to choose" : "Tap to search");
  lv_obj_align(lblScan[i], LV_ALIGN_TOP_MID, 0, print_px(drawnReader ? 38 : 22));
  lv_obj_align(lblTap[i], LV_ALIGN_TOP_MID, 0, print_px(drawnReader ? 58 : 42));
}

static void place_tile(int i, int pages) // between the arrows when there are any
{
  const int left = pages > 1 ? 36 + GAP : 0, w = (INNER_W - 2 * left - 3 * GAP) / ASSIGN_PAGE;
  lv_obj_set_x(tile[i], print_px(PAD + left + i * (w + GAP)));
  lv_obj_set_width(tile[i], print_px(w));
  lv_obj_set_width(lblType[i], print_px(w - 4 - 29 - 2));
  lv_obj_set_width(lblColor[i], print_px(w - 4 - 12));
}

static void draw_tile(int i, const AssignTile &t, bool live)
{
  say(lblSlot[i], t.label);
  say(lblType[i], t.type);
  say(lblColor[i], t.color);
  lv_obj_set_style_text_color(lblType[i], lv_color_hex(t.empty ? C_PRINT_DIM : C_TEXT), 0);
  lv_obj_set_style_text_color(lblColor[i], lv_color_hex(t.assigned ? C_PRINT_OK : C_PRINT_DIM), 0);
  paint(swatch[i], t.empty ? C_PRINT_CARD : t.rgb, C_CARET_OFF, 9);
  const uint32_t bg = t.assigned ? C_GOOD_BG : t.selected ? C_PICKED : C_PRINT_CARD;
  const uint32_t line = t.assigned ? C_PRINT_OK : t.selected ? C_PRINT_TEAL : C_PRINT_LINE;
  lv_obj_set_style_bg_color(tile[i], lv_color_hex(bg), 0);
  lv_obj_set_style_border_color(tile[i], lv_color_hex(line), 0);
  if (live) lv_obj_add_flag(tile[i], LV_OBJ_FLAG_CLICKABLE);
  else lv_obj_remove_flag(tile[i], LV_OBJ_FLAG_CLICKABLE);
}

static void draw(const Snapshot &s, const Roster &r)
{
  lastSnap = s;
  drawnReader = nfc_ready();
  build();
  if (pick_showing()) {
    ui_show(box, false);
    pick_draw(r);
    return;
  }
  pick_drop();
  ui_show(box, true);

  static AssignIn in; // some hundreds of bytes each: not on the stack
  static AssignOut v;
  assign_input(picks, s, picks.spool && ui_pending(Command::AssignSpool, spool.id), ui_pending(Command::UnassignSpool, 0), in);
  in.reader = drawnReader;
  resolveAssign(in, v);
  picks.page = v.page;

  const uint32_t tone = v.hintTone == AssignHintTone::Teal   ? C_PRINT_TEAL
                        : v.hintTone == AssignHintTone::Ok   ? C_PRINT_OK
                        : v.hintTone == AssignHintTone::Fail ? C_PRINT_FAIL
                                                             : C_PRINT_DIM;
  say(lblHint, v.hint);
  lv_obj_set_style_text_color(lblHint, lv_color_hex(tone), 0);
  char mark[16] = "";
  if (v.showSlots && v.pages > 1) page_mark(mark, sizeof(mark), v.page, v.pages);
  say(lblPage, mark);
  lv_obj_align(lblPage, LV_ALIGN_TOP_RIGHT, print_px(-PAD), print_px(PAD + 12));

  draw_card(PRINTER, v.printerFilled);
  draw_card(SPOOL, v.spoolFilled);
  if (v.printerFilled) {
    const PrinterCard *p = nullptr;
    for (int i = 0; i < r.count; i++)
      if (r.printers[i].id == picks.printer) p = &r.printers[i];
    say(lblKicker[PRINTER], v.printerKicker);
    say(lblName[PRINTER], p && p->name[0] ? p->name : "Printer");
    say(lblSub[PRINTER], p ? p->model : "");
  }
  if (v.spoolFilled) {
    char left[20], line[40];
    format_remaining(left, sizeof(left), spool.remainG);
    snprintf(line, sizeof(line), left[0] ? "SPOOL #%d \xC2\xB7 %s" : "SPOOL #%d", spool.id, left);
    say(lblKicker[SPOOL], line);
    say(lblName[SPOOL], spool.material);
    say(lblSub[SPOOL], spool.name);
    lv_obj_set_style_bg_color(fillMark[SPOOL], lv_color_hex(spool.rgb), 0);
  }

  ui_show(slotArea, !v.showSlots);
  say(lblPlace, v.slotPlaceholder);
  const bool paged = v.showSlots && v.pages > 1;
  ui_show(btnPrev.btn, paged);
  ui_show(btnNext.btn, paged);
  page_arrow_look(btnPrev, v.prevOn);
  page_arrow_look(btnNext, v.nextOn);
  for (int i = 0; i < ASSIGN_PAGE; i++) {
    const bool on = v.showSlots && i < v.tileCount;
    ui_show(tile[i], on);
    if (on) place_tile(i, v.pages);
    if (on) draw_tile(i, v.tiles[i], v.tilesLive);
  }

  ui_show(btnRemove.b.btn, v.showRemove);
  if (v.showRemove) draw_remove(v.removeText, v.removeOn && ui_can_write());
  const int left = v.showRemove ? REMOVE_W + 8 : 0; // the main button takes the rest
  lv_obj_set_x(assignBtn, print_px(PAD + left));
  lv_obj_set_width(assignBtn, print_px(INNER_W - left));
  say(assignLbl, in.inFlight ? "Assigning..." : v.button);
  const bool go = v.btn == AssignBtnStyle::Enabled, done = v.btn == AssignBtnStyle::Assigned;
  paint(assignBtn, go ? C_PRINT_PAUSE : done ? C_PRINT_CARD : C_PRINT_BG, go ? C_PRINT_PAUSE : done ? C_GOOD_LINE : C_PRINT_TRACK, ROW_R);
  lv_obj_set_style_text_color(assignLbl, lv_color_hex(go ? C_WHITE : done ? C_GOOD_TEXT : C_PRINT_OFF), 0);
}

// ---------------------------------------------------------------- open, close, results

static void begin()
{
  NfcScan old; // read while another screen was up: not meant for this one
  while (nfc_take(old)) {}
  bambuddy_send(Command::LoadSpools);
  ui_redraw_soon();
}

static void open()
{
  fromFilament = false;
  assign_begin(picks, 0, -1, -1);
  begin();
  panel_show_printers();
}

void assign_open_slot(int printer, int slot, int index)
{
  fromFilament = true;
  assign_begin(picks, printer, slot, index);
  nav_show(ScreenId::Assign);
  begin(); // that printer is the one being read already
}

static void close(bool)
{
  pick_close();
  pick_drop(); // still there only when something else than a tap closed this
  if (box) lv_obj_delete_async(box); // Back is this screen's own button
  box = nullptr;
}

static bool tick(const Snapshot &s, const Roster &r)
{
  lastSnap = s;
  if (!picks.printer && r.known && r.count == 1) assign_take_printer(r.printers[0].id); // nothing to choose
  NfcScan scan;
  while (!ui_busy() && nfc_take(scan)) { // one that comes while a spool is being assigned waits
    ui_touched();
    take_scan(scan, r);
  }
  return look_up_spool() || nfc_ready() != drawnReader || pick_tick();
}

void assign_on_result(Command cmd, bool ok, const char *toast)
{
  if (!nav_showing(ScreenId::Assign)) return;
  assign_result(picks, cmd, ok, toast);
  if (ok && toast && strstr(toast, "pending")) ui_notice(toast, false); // done, but the printer lags behind
  ui_redraw_soon();
}

const Screen assign_screen = {open, draw, close, tick, false};

// 480x272 Filament screen: the printer's slots, with the inventory spool Bambuddy has in each.
// Opened by the spool in the status screen's header. A tap on a slot opens the Assign screen for
// it, and Back there comes here again. Made again for every draw, as the lists to pick from are.
#include "ui/icons.h"
#include "app/ui_app.h"
#include "features/filament/assign_screen.h"
#include "ui/ui_internal.h"
#include "ui/parts.h"
#include "features/filament/filament_text.h"
#include "bambuddy/command_rules.h"
#include "ui/format.h"

#include <Arduino.h>

static const uint32_t IDLE_MS = 60000; // then back to the status screen by itself
static const int ROW_GAP = 4, ROW_H = (BODY_H - (PRINTER_PAGE - 1) * ROW_GAP) / PRINTER_PAGE;

static lv_obj_t *box, *spoolImg;
static UiButton btnOpen, btnBack, btnPage[2];
static bool showing = false;
static int printerId = 0; // whose slots these are
static int page = 0;
static uint32_t touchedAt = 0;

static void touched()
{
  touchedAt = millis();
  let_go();
  ui_redraw_soon();
}

static void open_fire(UiButton &)
{
  showing = true;
  printerId = ui_session.rendered.printerId;
  page = 0;
  touched();
}

static void back_fire(UiButton &)
{
  showing = false;
  touched();
}

static void page_fire(UiButton &b)
{
  page += b.tag; // printer_window() keeps it in range
  touched();
}

static void row_tap(int code)
{
  const int at = slot_index(ui_session.rendered, code);
  if (at < 0 || !ui_can_write()) return;
  showing = false; // the Assign screen's first draw takes this one away
  let_go();
  assign_open_slot(printerId, code, at);
}

void filament_reopen(int selected)
{
  showing = true;
  if (selected != printerId) panel_select_printer(printerId); // another one was picked there
  touched();
}

void filament_create(lv_obj_t *header)
{
  // The spool: opens the filament screen. Small, so it takes taps from a little around it too.
  ui_button_create(btnOpen, header, open_fire);
  lv_obj_set_size(btnOpen.btn, print_px(40), print_px(40));
  lv_obj_set_ext_click_area(btnOpen.btn, px(HEADER_ICON_REACH));
  lv_obj_add_flag(btnOpen.label, LV_OBJ_FLAG_HIDDEN); // an icon instead of words
  spoolImg = ui_icon(btnOpen.btn, &icon_spool, C_TEXT);
  lv_obj_center(spoolImg);
  lv_obj_add_flag(btnOpen.btn, LV_OBJ_FLAG_HIDDEN);
  filament_print_chrome();
}

void filament_print_chrome()
{
  if (!btnOpen.btn) return;
  lv_obj_set_size(btnOpen.btn, print_px(40), print_px(40));
  lv_obj_set_style_radius(btnOpen.btn, print_px(10), 0);
  lv_obj_set_style_bg_color(btnOpen.btn, lv_color_hex(C_PRINT_CARD), 0);
  lv_obj_set_style_border_width(btnOpen.btn, print_px(2), 0);
  lv_obj_set_style_border_color(btnOpen.btn, lv_color_hex(C_PRINT_LINE), 0);
  lv_obj_center(spoolImg);
}

bool filament_showing() { return showing; }

bool filament_waiting(const Snapshot &s) { return showing && filament_unread(s, printerId); }

static void filament_free(bool now)
{
  showing = false;
  if (!box) return;
  // Back is one of this screen's own buttons, so a tap of it frees the screen afterwards.
  if (now) lv_obj_delete(box);
  else lv_obj_delete_async(box);
  box = nullptr;
}

void filament_close() { filament_free(false); }

void filament_drop() { filament_free(true); }

bool filament_idle_timeout()
{
  if (!showing || millis() - touchedAt <= IDLE_MS) return false;
  filament_close();
  return true;
}

static void draw_row(lv_obj_t *b, int i, const Snapshot &s, const Slot &slot)
{
  SlotRow v;
  resolve_slot_row(s, slot, v);
  const bool live = v.live && ui_can_write();
  lv_obj_t *r = card(b, 0, i * (ROW_H + ROW_GAP), LIST_W, ROW_H, false);
  lv_obj_set_style_radius(r, print_px(10), 0);
  lv_obj_set_style_pad_hor(r, print_px(8), 0);
  in_a_row(r, 8);
  lv_obj_set_width(text(r, 700, 13, C_PRINT_DIM, v.slot), print_px(36));
  if (v.swatch) spool_swatch(r, v.rgb);
  else part(r, 0, 0, 28, 28); // nothing there; the words still line up
  lv_obj_t *names = column(r, 0);
  text(names, 700, 14, v.dim ? C_PRINT_DIM : C_TEXT, v.line1, true);
  text(names, 400, 11, C_PRINT_DIM, v.line2, true);
  lv_obj_t *pill = part(r, 0, 0, 66, 26);
  paint(pill, v.assigned || !live ? C_PRINT_CARD : C_PICKED, !live ? C_PRINT_TRACK : v.assigned ? C_PRINT_QUIET : C_PRINT_TEAL, 13);
  lv_obj_center(text(pill, 600, 12, !live ? C_PRINT_OFF : v.assigned ? C_PRINT_QUIET_TEXT : C_PRINT_TEAL, v.assigned ? "Change" : "Assign"));
  if (live) on_tap(r, row_tap, slot_code(slot.ams, slot.tray));
}

void filament_draw(const Snapshot &s, const Roster &r)
{
  if (box) lv_obj_delete(box);
  box = ui_box(lv_screen_active());
  lv_obj_set_style_bg_color(box, lv_color_hex(C_PRINT_BG), 0);
  const bool unread = filament_waiting(s);

  char sub[64] = "";
  if (!unread) filament_subtitle(sub, sizeof(sub), s);
  for (int i = 0; unread && i < r.count; i++)
    if (r.printers[i].id == printerId) snprintf(sub, sizeof(sub), "%s", r.printers[i].name);
  make_symbol(btnBack, box, LV_SYMBOL_LEFT, back_fire, 0, PAD, PAD, 44, HEAD_H);
  lv_obj_t *names = part(box, PAD + 52, PAD + 2, INNER_W - 52, HEAD_H - 2);
  lv_obj_set_flex_flow(names, LV_FLEX_FLOW_COLUMN);
  text(names, 700, 17, C_TEXT, "Filament", true);
  text(names, 400, 11, C_PRINT_DIM, sub, true);

  lv_obj_t *b = part(box, PAD, TOP, INNER_W, BODY_H);
  if (unread || !s.slotCount) { // the page is kept for when they are there
    list_note(b, INNER_W, unread ? "Reading slots..." : "This printer reports no filament slots");
    return;
  }
  const PrinterWindow w = printer_window(s.slotCount, page); // four rows to a page here too
  page = w.page;
  for (int i = 0; i < w.count; i++) draw_row(b, i, s, s.slots[w.first + i]);
  page_rail(btnPage, b, page_fire, w.page, w.pages);
}

// The spool is offered only for a printer that has somewhere to put one.
void filament_draw_badge(const Snapshot &s)
{
  if (s.slotCount > 0) lv_obj_remove_flag(btnOpen.btn, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(btnOpen.btn, LV_OBJ_FLAG_HIDDEN);
}

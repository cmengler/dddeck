// 480x272 Filament screen: the printer's slots, with the inventory spool Bambuddy has in each.
// Opened by the spool in the status screen's header. A tap on a slot opens the Assign screen for
// it, and Back there comes here again. Made again for every draw, as the lists to pick from are.
#include "features/filament/filament_screen.h"
#include "ui/icons.h"
#include "ui/panel.h"
#include "features/filament/assign_screen.h"
#include "ui/parts.h"
#include "features/filament/filament_text.h"
#include "ui/format.h"
#include "ui/components/card.h"
#include "ui/components/header.h"
#include "ui/components/icon_button.h"
#include "ui/components/pager.h"
#include "ui/components/swatch.h"
#include "ui/button.h"
#include "ui/command.h"
#include "ui/metrics.h"
#include "ui/session.h"
#include "ui/theme.h"
#include "bambuddy/command_rules.h"

#include <Arduino.h>

static const uint32_t IDLE_MS = 60000; // then back to the status screen by itself
static const int ROW_GAP = 4, ROW_H = (BODY_H - (PRINTER_PAGE - 1) * ROW_GAP) / PRINTER_PAGE;

static lv_obj_t *box;
static UiButton btnOpen, btnBack;
static Pager pager;
static int printerId = 0; // whose slots these are
static int page = 0;
static uint32_t touchedAt = 0;

static void touched()
{
  touchedAt = millis();
  let_go();
  ui_redraw_soon();
}

static void open()
{
  printerId = ui_session.rendered.printerId;
  page = 0;
  touched();
}

static void open_fire(UiButton &) { nav_open(ScreenId::Filament); }

static void back_fire(UiButton &)
{
  nav_open(ScreenId::Status);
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
  let_go();
  assign_open_slot(printerId, code, at); // its first draw takes this one away
}

void filament_reopen(int selected)
{
  nav_show(ScreenId::Filament);
  if (selected != printerId) panel_select_printer(printerId); // another one was picked there
  touched();
}

void filament_create(lv_obj_t *header)
{
  make_header_icon(btnOpen, header, &icon_spool, open_fire); // opens the filament screen
}

bool filament_waiting(const Snapshot &s) { return nav_showing(ScreenId::Filament) && filament_unread(s, printerId); }

static void close(bool now)
{
  if (!box) return;
  // Back is one of this screen's own buttons, so a tap of it frees the screen afterwards.
  if (now) lv_obj_delete(box);
  else lv_obj_delete_async(box);
  box = nullptr;
}

static bool tick(const Snapshot &, const Roster &)
{
  if (millis() - touchedAt <= IDLE_MS) return false;
  nav_open(ScreenId::Status);
  return true;
}

static void draw_row(lv_obj_t *b, int i, int w, const Snapshot &s, const Slot &slot)
{
  SlotRow v;
  resolve_slot_row(s, slot, v);
  const bool live = v.live && ui_can_write();
  lv_obj_t *r = list_row(b, 0, i * (ROW_H + ROW_GAP), w, ROW_H, 8, 8);
  lv_obj_set_width(text(r, Text::CellTitle, C_PRINT_DIM, v.slot), print_px(36));
  if (v.swatch) spool_swatch(r, v.rgb);
  else part(r, 0, 0, 28, 28); // nothing there; the words still line up
  lv_obj_t *names = column(r, 0);
  text(names, Text::RowTitle, v.dim ? C_PRINT_DIM : C_TEXT, v.line1, true);
  text(names, Text::Caption, C_PRINT_DIM, v.line2, true);
  lv_obj_t *pill = part(r, 0, 0, 66, 26);
  paint(pill, v.assigned || !live ? C_PRINT_CARD : C_PICKED, !live ? C_PRINT_TRACK : v.assigned ? C_PRINT_QUIET : C_PRINT_TEAL, 13);
  lv_obj_center(text(pill, Text::LabelSmall, !live ? C_PRINT_OFF : v.assigned ? C_PRINT_QUIET_TEXT : C_PRINT_TEAL, v.assigned ? "Change" : "Assign"));
  if (live) on_tap(r, row_tap, slot_code(slot.ams, slot.tray));
}

static void draw(const Snapshot &s, const Roster &r)
{
  if (box) lv_obj_delete(box);
  box = make_screen();
  const bool unread = filament_waiting(s);

  char sub[64] = "";
  if (!unread) filament_subtitle(sub, sizeof(sub), s);
  for (int i = 0; unread && i < r.count; i++)
    if (r.printers[i].id == printerId) snprintf(sub, sizeof(sub), "%s", r.printers[i].name);
  HeaderProps head = header_props("Filament", back_fire);
  head.sub = sub;
  make_header(box, btnBack, head);

  lv_obj_t *b = part(box, PAD, TOP, INNER_W, BODY_H);
  if (unread || !s.slotCount) { // the page is kept for when they are there
    list_note(b, INNER_W, unread ? "Reading slots..." : "This printer reports no filament slots");
    return;
  }
  const PrinterWindow w = printer_window(s.slotCount, page); // four rows to a page here too
  page = w.page;
  for (int i = 0; i < w.count; i++) draw_row(b, i, list_width(w.pages), s, s.slots[w.first + i]);
  make_pager(pager, b, page_fire);
  draw_pager(pager, w.page, w.pages);
}

// The spool is offered only for a printer that has somewhere to put one.
void filament_draw_badge(const Snapshot &s)
{
  if (s.slotCount > 0) lv_obj_remove_flag(btnOpen.btn, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(btnOpen.btn, LV_OBJ_FLAG_HIDDEN);
}

const Screen filament_screen = {open, draw, close, tick, true};

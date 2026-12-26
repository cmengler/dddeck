// 480x272 printer list.
// The printer list: four cards to a page, and buttons to move a page. A tap manages that
// printer. Made when it is opened and taken away when a printer is chosen, the way the
// maintenance screen is, so both are not in LVGL's memory together.
#include "features/printers/printers_screen.h"
#include "ui/panel.h"
#include "ui/button_kind.h"
#include "ui/format.h"
#include "ui/components/header.h"
#include "ui/components/icon_button.h"
#include "ui/components/pager.h"
#include "ui/components/printer_tile.h"
#include "ui/backlight.h"
#include "ui/button.h"
#include "ui/command.h"
#include "ui/metrics.h"
#include "ui/parts.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <cstdio>
#include <cstring>

static lv_obj_t *box = nullptr;
static lv_obj_t *lblCount, *lblEmpty;
static PrinterTile tile[PRINTER_PAGE];
static UiButton btnBack, btnHome;
static Pager pager;
static int page = 0;
static int highlightId = 0; // the printer being managed, outlined on the list
static int openingId = 0;   // a tap is waiting for this printer's first status
static int tileId[PRINTER_PAGE];
static Roster roster;

static void back_fire(UiButton &)
{
  openingId = 0;
  ui_cancel_pending();
  panel_show_printers();
  nav_open(ScreenId::Printers);
}

static void home_fire(UiButton &)
{
  openingId = 0;
  ui_cancel_pending();
  nav_open(ScreenId::Home);
  panel_show_queue(); // Home counts the jobs too
}

static void page_fire(UiButton &b)
{
  PrinterWindow w = printer_window(roster.count, page);
  if (b.tag < 0 && w.up) page--;
  if (b.tag > 0 && w.down) page++;
  ui_touched();
  ui_redraw_soon();
}

static void tile_fire(lv_event_t *e)
{
  // A dimmed list brightens, and this tap still opens the printer. Waking is not a separate press.
  ui_touch_wakes();
  const int id = tileId[(int)(intptr_t)lv_event_get_user_data(e)];
  if (id <= 0) return;
  highlightId = openingId = id;
  ui_cancel_pending();
  panel_select_printer(openingId);
  ui_redraw_soon();
}

void printers_create(lv_obj_t *header)
{
  ui_button_create(btnBack, header, back_fire);
  lv_obj_set_size(btnBack.btn, print_px(BACK_W), print_px(HEAD_H));
  lv_obj_set_ext_click_area(btnBack.btn, px(HEADER_ICON_REACH));
  ui_button_set(btnBack, LV_SYMBOL_LEFT, Kind::Quiet, false);
  lv_obj_add_flag(btnBack.btn, LV_OBJ_FLAG_HIDDEN); // until the roster has more than one printer
  header_button_look(btnBack);
}

void printers_set_back(bool on)
{
  if (!btnBack.btn) return;
  ui_show(btnBack.btn, on);
}

void printers_note(int printerId)
{
  if (printerId > 0) highlightId = printerId;
}

void printers_set(const Roster &r) { roster = r; }

bool printers_claim(int &printerId)
{
  if (!nav_showing(ScreenId::Printers) || openingId <= 0) return false;
  printerId = openingId;
  openingId = 0;
  return true;
}

static void open()
{
  openingId = 0;
  int index = 0;
  for (int i = 0; i < roster.count; i++)
    if (roster.printers[i].id == highlightId) index = i;
  page = printer_window(roster.count, index / PRINTER_PAGE).page;
}

static void close(bool)
{
  openingId = 0;
  if (!box) return;
  lv_obj_delete(box);
  box = nullptr;
}

static void build()
{
  if (box) return;
  box = make_screen();
  lblCount = make_header(box, btnHome, header_props("Printers", home_fire)).sub;
  lv_obj_t *body = part(box, PAD, TOP, INNER_W, BODY_H);
  for (int i = 0; i < PRINTER_PAGE; i++) {
    tile[i] = make_printer_tile(body, i);
    lv_obj_add_flag(tile[i].box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(tile[i].box, tile_fire, LV_EVENT_CLICKED, (void *)(intptr_t)i);
  }
  make_pager(pager, body, page_fire);
  lblEmpty = text(body, Text::Hint, C_PRINT_DIM, "");
}

static void draw(const Snapshot &, const Roster &)
{
  build();
  PrinterWindow w = printer_window(roster.count, page);
  page = w.page;
  draw_pager(pager, w.page, w.pages);

  char line[24] = "";
  if (roster.count) snprintf(line, sizeof(line), roster.count == 1 ? "%d printer" : "%d printers", roster.count);
  say(lblCount, line);
  ui_show(lblEmpty, roster.count == 0);
  if (roster.count == 0) say(lblEmpty, roster.known ? "No printers." : "Asking Bambuddy...");

  for (int i = 0; i < PRINTER_PAGE; i++) {
    const bool on = i < w.count;
    ui_show(tile[i].box, on);
    tileId[i] = 0;
    if (!on) continue;
    const PrinterCard &p = roster.printers[w.first + i];
    tileId[i] = p.id;
    const bool picked = p.id == highlightId || p.id == openingId;
    draw_printer_tile(tile[i], i, w.pages, p, picked, true);
    if (picked) paint(tile[i].box, C_INFO_BG, C_PRINT_BLUE, CARD_R);
    ui_show(tile[i].pill, p.pill == PrinterPill::Paused || p.pill == PrinterPill::Error);
  }
}

const Screen printers_screen = {open, draw, close, nullptr, false};

// 480x272: what the Assign screen picks from. The printers, the spools, and the materials and
// colours that narrow the spools down, or the number to find one by. A tap on a card or a row picks it. Nothing is sent here.
#include "fonts.h"
#include "icons.h"
#include "nfc.h"
#include "ui/480x272/ui_assign.h"
#include "ui/480x272/ui_internal.h"
#include "ui/480x272/ui_parts.h"
#include "ui/logic/ui_assign.h"

#include <Arduino.h>
#include <cstdio>
#include <cstring>
#include <strings.h>

static const int ROWS = 4, TILES = 4, GRID_COLS = 3, GRID = 12;
static const int RAIL_W = 48, ARROW_H = 56, LIST_W = INNER_W - RAIL_W - 8, GAP = 6;
static const int KEY_W = 48; // the button that opens the number pad
static const int MAX_MATERIALS = 3 * GRID - 1; // with "All materials"

enum class Pick : uint8_t { None, Printer, Spool, Material, Colour, Number };

static Pick mode = Pick::None;
static int page = 0, spoolPage = 0; // the spool list's page while a filter is chosen
static int current = 0;
static bool findCurrent = false; // open on the page it is on
static SpoolState drawnState = SpoolState::None;
static bool drawnReader = false;

// What the spool list shows. The material outlives the screen: it is likely to be the next one too.
static char material[SPOOL_MATERIAL] = "";
static bool materialChosen = false;
static int colour = ANY_COLOUR;
static int number = 0; // instead of those two, unless it is 0
static int typed = 0;  // on the number pad, until Show is tapped

static Spool shown[ROWS];
static SpoolMaterial materials[MAX_MATERIALS];
static int materialCount = 0;

static lv_obj_t *box;
static UiButton btnBack, btnPage[2];

// ---------------------------------------------------------------- what a tap does

static void go(Pick to, int at = 0)
{
  mode = to;
  page = at;
  let_go();
  ui_redraw_soon();
}

static void back_fire(UiButton &)
{
  if (mode != Pick::Printer && mode != Pick::Spool) go(Pick::Spool, spoolPage);
  else go(Pick::None);
}

static void page_fire(UiButton &b) { go(mode, page + b.tag); }

static void printer_tap(int id)
{
  go(Pick::None);
  assign_take_printer(id);
}

static void spool_tap(int i)
{
  go(Pick::None);
  assign_take_spool(shown[i]);
}

static void filter_tap(int which)
{
  spoolPage = page;
  go((Pick)which);
}

static void material_tap(int i) // 0 is all of them
{
  if (i > materialCount) return;
  snprintf(material, sizeof(material), "%s", i ? materials[i - 1].name : "");
  materialChosen = true;
  colour = ANY_COLOUR; // the last one may have none of these
  go(Pick::Spool);
}

static void colour_tap(int i)
{
  colour = i - 1; // 0 is all of them, ANY_COLOUR
  go(Pick::Spool);
}

static void number_tap(int)
{
  typed = number;
  filter_tap((int)Pick::Number);
}

static void number_clear(int)
{
  number = 0;
  go(Pick::Spool);
}

static void key_tap(int key)
{
  typed = pad_press(typed, key);
  ui_redraw_soon();
}

static void number_show(int)
{
  number = typed;
  go(Pick::Spool);
}

// ---------------------------------------------------------------- parts

static int pages_for(int total, int each)
{
  const int pages = total > 0 ? (total + each - 1) / each : 1;
  if (page >= pages) page = pages - 1;
  if (page < 0) page = 0;
  return pages;
}

static void arrow(int i, lv_obj_t *parent, const char *symbol, int x, int y, int w, int h, bool on)
{
  make_symbol(btnPage[i], parent, symbol, page_fire, i ? 1 : -1, x, y, w, h);
  ui_button_enable(btnPage[i], on);
  quiet_look(btnPage[i], on ? C_TEXT : C_CARET_OFF);
}

static void rail(lv_obj_t *b, int pages)
{
  const int x = INNER_W - RAIL_W;
  arrow(0, b, LV_SYMBOL_UP, x, 0, RAIL_W, ARROW_H, page > 0);
  arrow(1, b, LV_SYMBOL_DOWN, x, BODY_H - ARROW_H, RAIL_W, ARROW_H, page + 1 < pages);
  char line[16];
  snprintf(line, sizeof(line), "%d/%d", page + 1, pages);
  lv_obj_t *middle = part(b, x, ARROW_H, RAIL_W, BODY_H - 2 * ARROW_H);
  lv_obj_center(text(middle, 600, 12, C_PRINT_DIM, line));
}

// Back at the left, the NFC sign at the right when there is a reader: tags work here too.
static lv_obj_t *head()
{
  lv_obj_t *h = part(box, PAD, PAD, INNER_W, HEAD_H);
  make_symbol(btnBack, h, LV_SYMBOL_LEFT, back_fire, 0, 0, 0, 44, HEAD_H);
  drawnReader = nfc_ready();
  if (drawnReader) {
    lv_obj_t *badge = part(h, INNER_W - 40, 0, 40, HEAD_H);
    paint(badge, C_PRINT_CARD, C_PRINT_LINE, 10);
    lv_obj_center(ui_icon(badge, &icon_nfc_sm, C_PRINT_TEAL));
  }
  return h;
}

static lv_obj_t *titles(const char *title, const char *sub)
{
  lv_obj_t *h = head();
  lv_obj_t *names = part(h, 52, 2, INNER_W - 52 - 48, HEAD_H - 2);
  lv_obj_set_flex_flow(names, LV_FLEX_FLOW_COLUMN);
  text(names, 700, 17, C_TEXT, title, true);
  text(names, 400, 11, C_PRINT_DIM, sub, true);
  return h;
}

static void note(lv_obj_t *b, int w, const char *line)
{
  lv_obj_t *o = part(b, 0, 0, w, BODY_H);
  paint(o, C_PRINT_BG, C_PRINT_TRACK, 12);
  lv_obj_t *l = middle(words(o, 400, 12, C_PRINT_DIM));
  lv_label_set_text(l, line);
  lv_obj_center(l);
}

// Why there are no spools to show; null when there are.
static const char *not_ready()
{
  drawnState = bambuddy_spool_state();
  if (drawnState == SpoolState::Ready) return nullptr;
  if (drawnState == SpoolState::Failed) return "Bambuddy didn't give the spool list. Go back and try again.";
  return "Reading the spools from Bambuddy...";
}

// ---------------------------------------------------------------- the lists

static void draw_printers(lv_obj_t *b, const Roster &r)
{
  titles("Choose printer", drawnReader ? "Or scan its tag" : "Its slots come next");
  for (int i = 0; findCurrent && i < r.count; i++)
    if (r.printers[i].id == current) page = i / TILES;
  findCurrent = false;
  const int pages = pages_for(r.count, TILES);
  const int w = (LIST_W - GAP) / 2, h = (BODY_H - GAP) / 2;
  if (!r.count) note(b, LIST_W, r.known ? "Bambuddy has no printers." : "The printers haven't been read yet.");
  for (int i = 0; i < TILES && page * TILES + i < r.count; i++) {
    const PrinterCard &p = r.printers[page * TILES + i];
    lv_obj_t *c = card(b, i % 2 * (w + GAP), i / 2 * (h + GAP), w, h, p.id == current);
    lv_obj_set_style_pad_hor(c, print_px(12), 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(c, print_px(3), 0);
    text(c, 700, 17, C_TEXT, p.name, true);
    text(c, 400, 11, C_PRINT_DIM, p.model, true);
    printer_pill(c, p.pill);
    on_tap(c, printer_tap, p.id);
  }
  rail(b, pages);
}

static void symbol_button(lv_obj_t *h, int x, const lv_image_dsc_t *icon, TapFn fn)
{
  lv_obj_t *c = card(h, x, 0, KEY_W, HEAD_H, false);
  lv_obj_set_style_radius(c, print_px(10), 0);
  lv_obj_center(ui_icon(c, icon, C_TEXT));
  on_tap(c, fn, 0);
}

static void filter_button(lv_obj_t *h, int x, int w, const char *caption, const char *value, Pick opens)
{
  const bool byNumber = opens == Pick::Number;
  lv_obj_t *c = card(h, x, 0, w, HEAD_H, byNumber);
  lv_obj_set_style_radius(c, print_px(10), 0);
  lv_obj_set_style_pad_hor(c, print_px(8), 0);
  in_a_row(c, 6);
  lv_obj_t *names = column(c, 0);
  text(names, 600, 10, byNumber ? C_PRINT_TEAL : C_PRINT_DIM, caption, true);
  text(names, 700, 14, C_TEXT, value, true);
  if (byNumber) {
    ui_icon(c, &icon_keypad, C_TEXT);
    on_tap(c, number_tap, 0);
    return;
  }
  lv_obj_t *caret = ui_label(c, &lv_font_montserrat_14, C_TEXT, 0, 0, 0);
  lv_obj_set_width(caret, LV_SIZE_CONTENT);
  lv_label_set_text(caret, LV_SYMBOL_DOWN);
  on_tap(c, filter_tap, (int)opens);
}

static int spools_at(int offset, int max, int &total)
{
  SpoolState state;
  return number ? bambuddy_spools_numbered(number, offset, shown, max, total)
                : bambuddy_spools(material, colour, offset, shown, max, total, state);
}

static void draw_spools(lv_obj_t *b)
{
  const char *why = not_ready();
  materialCount = bambuddy_spool_materials(materials, MAX_MATERIALS);
  if (!why) { // `material` is left alone until there is a list to say what there is
    const char *open = assign_material(materials, materialCount, materialChosen, material);
    if (strcasecmp(open, material) != 0) {
      snprintf(material, sizeof(material), "%s", open);
      colour = ANY_COLOUR;
    }
  }
  lv_obj_t *h = why ? titles("Choose spool", nfc_ready() ? "Or scan its tag" : "") : head();
  const int room = INNER_W - 52 - (drawnReader ? 48 : 0) - KEY_W - 8, w = (room - 8) / 2;
  if (!why && number) {
    char line[12];
    snprintf(line, sizeof(line), "#%d", number);
    filter_button(h, 52, room, "SPOOL NUMBER", line, Pick::Number);
    symbol_button(h, 52 + room + 8, &icon_close, number_clear);
  } else if (!why) {
    filter_button(h, 52, w, "MATERIAL", material[0] ? material : "All materials", Pick::Material);
    filter_button(h, 52 + w + 8, w, "COLOUR", colour == ANY_COLOUR ? "All colours" : spool_colours[colour].name, Pick::Colour);
    symbol_button(h, 52 + room + 8, &icon_keypad, number_tap);
  }

  int total = 0;
  spools_at(0, 0, total);
  const int pages = pages_for(total, ROWS);
  const int got = why ? 0 : spools_at(page * ROWS, ROWS, total);
  if (!got) note(b, LIST_W, why ? why : number ? "No spool with this number." : "No spools match. Change material or colour.");
  const int gap = 4, rowH = (BODY_H - (ROWS - 1) * gap) / ROWS;
  for (int i = 0; i < got; i++) {
    const Spool &sp = shown[i];
    lv_obj_t *r = card(b, 0, i * (rowH + gap), LIST_W, rowH, sp.id == current);
    lv_obj_set_style_radius(r, print_px(10), 0);
    lv_obj_set_style_pad_hor(r, print_px(10), 0);
    in_a_row(r, 12);
    lv_obj_t *swatch = part(r, 0, 0, 28, 28);
    paint(swatch, sp.rgb, C_CARET_OFF, 14);
    lv_obj_t *hole = part(swatch, 0, 0, 8, 8);
    paint(hole, C_PRINT_CARD, C_PRINT_CARD, 4);
    lv_obj_center(hole);
    lv_obj_t *names = column(r, 0);
    char line[48];
    text(names, 700, 14, C_TEXT, sp.name, true);
    assign_spool_line(line, sizeof(line), sp);
    text(names, 400, 11, C_PRINT_DIM, line, true);
    if (sp.remainG >= 0) {
      snprintf(line, sizeof(line), "%d g", sp.remainG);
      text(r, 600, 12, sp.remainG < SPOOL_LOW_G ? C_PRINT_PAUSE_TEXT : C_PRINT_QUIET_TEXT, line);
    }
    on_tap(r, spool_tap, i);
  }
  rail(b, pages);
}

static void choice(lv_obj_t *b, int cell, const char *name, int count, bool picked, const uint32_t *rgb, TapFn fn, int index)
{
  const int w = (INNER_W - (GRID_COLS - 1) * GAP) / GRID_COLS, h = (BODY_H - 3 * GAP) / 4;
  lv_obj_t *c = card(b, cell % GRID_COLS * (w + GAP), cell / GRID_COLS * (h + GAP), w, h, picked);
  lv_obj_set_style_radius(c, print_px(10), 0);
  lv_obj_set_style_pad_hor(c, print_px(10), 0);
  in_a_row(c, 8);
  if (rgb) {
    lv_obj_t *dot = part(c, 0, 0, 18, 18);
    paint(dot, *rgb, C_CARET_OFF, 9);
    if (!count) lv_obj_set_style_opa(dot, LV_OPA_40, 0);
  }
  lv_obj_t *l = text(c, 700, 14, count ? C_TEXT : C_PRINT_OFF, name);
  lv_obj_set_flex_grow(l, 1);
  char n[12];
  snprintf(n, sizeof(n), "%d", count);
  text(c, 600, 11, count ? C_PRINT_DIM : C_PRINT_OFF, n);
  if (count) on_tap(c, fn, index);
}

static void draw_materials(lv_obj_t *b)
{
  lv_obj_t *h = titles("Material", "Number of spools of each");
  if (const char *why = not_ready()) return note(b, INNER_W, why);
  materialCount = bambuddy_spool_materials(materials, MAX_MATERIALS);
  const int pages = pages_for(materialCount + 1, GRID);
  int none[SPOOL_COLOURS];
  for (int i = 0; i < GRID && page * GRID + i <= materialCount; i++) {
    const int at = page * GRID + i;
    const char *name = at ? materials[at - 1].name : "";
    choice(b, i, at ? name : "All materials", at ? materials[at - 1].count : bambuddy_spool_colours("", none),
           strcasecmp(name, material) == 0, nullptr, material_tap, at);
  }
  if (pages > 1) { // more than a screenful is rare: the arrows only come then
    const int right = INNER_W - (drawnReader ? 48 : 0);
    arrow(0, h, LV_SYMBOL_UP, right - 96, 0, 44, HEAD_H, page > 0);
    arrow(1, h, LV_SYMBOL_DOWN, right - 44, 0, 44, HEAD_H, page + 1 < pages);
  }
}

static void draw_colours(lv_obj_t *b)
{
  titles("Colour", material[0] ? material : "All materials");
  if (const char *why = not_ready()) return note(b, INNER_W, why);
  int count[SPOOL_COLOURS];
  const int all = bambuddy_spool_colours(material, count);
  choice(b, 0, "All colours", all, colour == ANY_COLOUR, nullptr, colour_tap, 0);
  for (int i = 0; i < SPOOL_COLOURS; i++)
    choice(b, i + 1, spool_colours[i].name, count[i], colour == i, &spool_colours[i].rgb, colour_tap, i + 1);
}

static void draw_number(lv_obj_t *b)
{
  titles("Find by number", "Type the number written on the spool");
  if (const char *why = not_ready()) return note(b, INNER_W, why);
  Spool first;
  int total;
  bambuddy_spools_numbered(typed, 0, &first, 1, total);
  NumberPadOut v;
  resolve_number_pad(typed, total, first, v);

  const int padW = 252, w = INNER_W - padW - 8, showH = 48;
  lv_obj_t *c = card(b, 0, 0, w, BODY_H - showH - GAP, false);
  if (v.exact) lv_obj_set_style_border_color(c, lv_color_hex(C_PRINT_TEAL), 0);
  lv_obj_set_style_pad_hor(c, print_px(12), 0);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(c, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(c, print_px(4), 0);
  text(c, 700, 34, typed ? C_TEXT : C_PRINT_OFF, v.number);
  lv_obj_t *line = part(c, 0, 0, w - 28, 18); // there without a name too, so the rest stays put
  if (v.exact) {
    in_a_row(line, 8);
    lv_obj_t *dot = part(line, 0, 0, 18, 18);
    paint(dot, first.rgb, C_CARET_OFF, 9);
    lv_obj_set_flex_grow(text(line, 700, 14, C_TEXT, v.name), 1);
  }
  text(c, 400, 11, v.missing ? C_PRINT_PAUSE_TEXT : C_PRINT_DIM, v.sub, true);

  lv_obj_t *show = part(b, 0, BODY_H - showH, w, showH);
  paint(show, v.go ? C_PRINT_PAUSE : C_PRINT_BG, v.go ? C_PRINT_PAUSE : C_PRINT_TRACK, 10);
  lv_obj_center(text(show, 600, 16, v.go ? 0xFFFFFF : C_PRINT_DIM, v.button));
  if (v.go) on_tap(show, number_show, 0);

  const int keyW = (padW - 2 * GAP) / 3, keyH = (BODY_H - 3 * GAP) / 4;
  static const int keys[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, PAD_CLEAR, 0, PAD_DELETE};
  for (int i = 0; i < 12; i++) {
    lv_obj_t *k = card(b, INNER_W - padW + i % 3 * (keyW + GAP), i / 3 * (keyH + GAP), keyW, keyH, false);
    lv_obj_set_style_radius(k, print_px(10), 0);
    if (keys[i] > 9) lv_obj_set_style_bg_color(k, lv_color_hex(C_PRINT_BG), 0);
    const char digit[] = {(char)('0' + keys[i]), 0};
    lv_obj_center(keys[i] == PAD_DELETE  ? ui_icon(k, &icon_backspace, C_PRINT_QUIET_TEXT)
                  : keys[i] == PAD_CLEAR ? text(k, 700, 14, C_PRINT_QUIET_TEXT, "Clear")
                                         : text(k, 700, 22, C_TEXT, digit));
    on_tap(k, key_tap, keys[i]);
  }
}

// ---------------------------------------------------------------- open, close, draw

void pick_printer(int now)
{
  current = now;
  findCurrent = true;
  go(Pick::Printer);
}

void pick_spool(int now)
{
  current = now;
  colour = ANY_COLOUR;
  number = 0;
  const SpoolState state = bambuddy_spool_state();
  if ((state == SpoolState::None || state == SpoolState::Failed) && !bambuddy_send(Command::LoadSpools)) {
    ui_notice("Busy, try again", true);
    return;
  }
  go(Pick::Spool);
}

void pick_close()
{
  if (mode != Pick::None) go(Pick::None);
}

bool pick_showing() { return mode != Pick::None; }

bool pick_tick()
{
  if (mode == Pick::None) return false;
  return nfc_ready() != drawnReader || (mode != Pick::Printer && bambuddy_spool_state() != drawnState);
}

void pick_drop()
{
  if (box) lv_obj_delete(box);
  box = nullptr;
}

void pick_draw(const Roster &r)
{
  pick_drop();
  box = ui_box(lv_screen_active());
  lv_obj_set_style_bg_color(box, lv_color_hex(C_PRINT_BG), 0);
  drawnReader = nfc_ready();
  lv_obj_t *b = part(box, PAD, TOP, INNER_W, BODY_H);
  switch (mode) {
  case Pick::Printer: draw_printers(b, r); break;
  case Pick::Spool: draw_spools(b); break;
  case Pick::Material: draw_materials(b); break;
  case Pick::Colour: draw_colours(b); break;
  case Pick::Number: draw_number(b); break;
  case Pick::None: break;
  }
}

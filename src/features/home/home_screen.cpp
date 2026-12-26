// 480x272 home screen. One tree, built once; roster changes only rewrite the labels.
#include "features/home/home_screen.h"
#include "ui/fonts.h"
#include "ui/icons.h"
#include "app/ui_app.h"
#include "features/filament/assign_screen.h"
#include "ui/parts.h"
#include "bambuddy/service.h"
#include "features/home/home_text.h"
#include "ui/button_kind.h"

#include <cstdio>
#include <cstring>

static const int GAP = 8;
static const int CARD_W = (INNER_W - GAP) / 2, CARD_H = (BODY_H - GAP) / 2; // two rows of two
static const int CIRCLE = 56;
enum { PRINTERS, ASSIGN, QUEUE, RESET, CARDS };
static const uint32_t C_PRINT_TILE = 0x0F1D33;
static const uint32_t C_ASSIGN_TILE = 0x0E2523, C_ASSIGN_RING = 0x1F5C58;
static const uint32_t C_PRINT_RING = 0x2F8CFF;
static const uint32_t C_QUEUE_TILE = 0x251D0A, C_QUEUE_RING = 0x5A4A1A;
static const uint32_t C_RESET_TILE = 0x1A2230, C_RESET_RING = 0x3A4658; // the ring's is the hold's fill too

static lv_obj_t *box, *lblTitle, *lblFleet, *dot, *lblLink;
static lv_obj_t *lblHint[CARDS], *hintIcon;
static UiButton btnReset;
static bool showing = false;
static char lastFleet[40] = "";
static char lastWaiting[24] = "";
static char lastLink[20] = "";
static uint32_t lastLinkColor = 0;
static bool lastKnown = false;
static uint32_t shownQueue = 0;

static void set_text(lv_obj_t *lbl, char *cache, size_t n, const char *text)
{
  if (strcmp(cache, text) == 0) return;
  snprintf(cache, n, "%s", text);
  lv_label_set_text(lbl, text);
}

static void card_fire(lv_event_t *e)
{
  if (ui_touch_wakes()) return;
  int which = (int)(intptr_t)lv_event_get_user_data(e);
  ui_touched();
  showing = false;
  if (which == PRINTERS) {
    printers_open();
    panel_show_printers();
  } else if (which == ASSIGN) {
    assign_open();
  } else {
    queue_open();
    panel_show_queue();
  }
  ui_redraw_soon();
}

// It restarts the panel into its settings, and erases nothing.
static void reset_fire(UiButton &b)
{
  ui_show(b.fill, false);
  ui_open_settings();
}

// The hint is too dim to read over what the hold has filled. Added after the button's own handler.
static void reset_ink(lv_event_t *e)
{
  const lv_event_code_t code = lv_event_get_code(e);
  if (code != LV_EVENT_PRESSING && code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST) return;
  const lv_color_t ink = lv_color_hex(lv_obj_has_flag(btnReset.fill, LV_OBJ_FLAG_HIDDEN) ? C_PRINT_DIM : C_TEXT);
  lv_obj_set_style_text_color(lblHint[RESET], ink, 0);
  lv_obj_set_style_image_recolor(hintIcon, ink, 0);
}

// The whole card is the button. Its words are the card's own, so the button's label stays away.
static lv_obj_t *build_reset(int x, int y)
{
  btnReset = UiButton();
  ui_button_create(btnReset, box, reset_fire);
  lv_obj_set_pos(btnReset.btn, print_px(x), print_px(y));
  lv_obj_set_size(btnReset.btn, print_px(CARD_W), print_px(CARD_H));
  ui_button_set(btnReset, "", Kind::Quiet, true);
  lv_obj_add_flag(btnReset.label, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_radius(btnReset.fill, print_px(14), 0);
  lv_obj_set_style_bg_color(btnReset.fill, lv_color_hex(C_RESET_RING), 0);
  lv_obj_add_event_cb(btnReset.btn, reset_ink, LV_EVENT_ALL, nullptr);
  return btnReset.btn;
}

static void build_card(int i)
{
  static const struct {
    const char *name, *hint;
    const lv_image_dsc_t *icon;
    uint32_t tile, ring, ink;
  } looks[CARDS] = {{"Printers", "Status, controls", &icon_print, C_PRINT_TILE, C_PRINT_RING, C_PRINT_RING},
                    {"Assign", "Spool to slot", &icon_nfc, C_ASSIGN_TILE, C_ASSIGN_RING, C_PRINT_TEAL},
                    {"Queue", "", &icon_queue, C_QUEUE_TILE, C_QUEUE_RING, C_PRINT_PAUSE_TEXT},
                    {"Reset Device", "Hold for settings", &icon_restart, C_RESET_TILE, C_RESET_RING, C_PRINT_QUIET_TEXT}};
  const auto &look = looks[i];
  const int x = PAD + i % 2 * (CARD_W + GAP), y = TOP + i / 2 * (CARD_H + GAP);
  lv_obj_t *o = i == RESET ? build_reset(x, y) : part(box, x, y, CARD_W, CARD_H);
  paint(o, C_PRINT_CARD, C_PRINT_LINE, 16);
  if (i == RESET) { // the padding is inside, so the hold fills the card from its edge
    o = ui_plain(o);
    lv_obj_set_size(o, lv_pct(100), lv_pct(100));
  } else {
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, card_fire, LV_EVENT_CLICKED, (void *)(intptr_t)i);
  }
  lv_obj_set_style_pad_hor(o, print_px(12), 0);
  in_a_row(o, 12);

  lv_obj_t *circle = part(o, 0, 0, CIRCLE, CIRCLE);
  paint(circle, look.tile, look.ring, CIRCLE / 2);
  lv_obj_center(ui_icon(circle, look.icon, look.ink));

  lv_obj_t *names = column(o, 2);
  text(names, 700, 18, C_TEXT, look.name, true);
  lv_obj_t *hint = names;
  if (i == RESET) {
    hint = ui_plain(names);
    lv_obj_set_size(hint, lv_pct(100), LV_SIZE_CONTENT);
    in_a_row(hint, 4);
    hintIcon = ui_icon(hint, &icon_hold_sm, C_PRINT_DIM);
  }
  lblHint[i] = text(hint, 400, 12, C_PRINT_DIM, look.hint, i != RESET);
}

static void build()
{
  if (box) return;
  box = ui_box(lv_screen_active());
  lv_obj_set_style_bg_color(box, lv_color_hex(C_PRINT_BG), 0);

  lblTitle = lv_label_create(box);
  lv_obj_set_style_text_font(lblTitle, sora_font(700, 22), 0);
  lv_obj_set_style_text_color(lblTitle, lv_color_hex(C_TEXT), 0);
  lv_obj_set_pos(lblTitle, print_px(PAD), print_px(10));
  lv_label_set_text(lblTitle, "Bambuddy");

  lblFleet = lv_label_create(box);
  lv_obj_set_style_text_font(lblFleet, sora_font(400, 13), 0);
  lv_obj_set_style_text_color(lblFleet, lv_color_hex(C_PRINT_DIM), 0);
  lv_obj_set_pos(lblFleet, print_px(PAD), print_px(36));
  lv_label_set_text(lblFleet, "");

  lblLink = lv_label_create(box);
  lv_obj_set_style_text_font(lblLink, sora_font(600, 13), 0);
  lv_obj_set_style_text_color(lblLink, lv_color_hex(C_PRINT_OK), 0);
  lv_label_set_text(lblLink, "Connected");
  lv_obj_align(lblLink, LV_ALIGN_TOP_RIGHT, print_px(-PAD), print_px(16));

  dot = ui_plain(box);
  lv_obj_set_size(dot, print_px(8), print_px(8));
  lv_obj_set_style_radius(dot, print_px(4), 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(C_PRINT_OK), 0);

  for (int i = 0; i < CARDS; i++) build_card(i);
}

void home_open()
{
  showing = true;
  ui_redraw_soon();
}

void home_close()
{
  showing = false;
  if (box) ui_show(box, false);
}

bool home_showing() { return showing; }

bool home_tick()
{
  if (!showing) return false;
  QueueInfo queue;
  bambuddy_queue_info(queue);
  return queue.seq != shownQueue;
}

void home_draw(const Roster &r)
{
  build();
  ui_show(box, true);

  char fleet[40];
  if (!r.known) snprintf(fleet, sizeof(fleet), "Asking Bambuddy...");
  else if (r.count == 1) snprintf(fleet, sizeof(fleet), "1 printer · %d printing", r.printing);
  else snprintf(fleet, sizeof(fleet), "%d printers · %d printing", r.count, r.printing);
  set_text(lblFleet, lastFleet, sizeof(lastFleet), fleet);

  QueueInfo queue;
  bambuddy_queue_info(queue);
  char waiting[24];
  queue_hint(waiting, sizeof(waiting), queue);
  set_text(lblHint[QUEUE], lastWaiting, sizeof(lastWaiting), waiting);
  shownQueue = queue.seq;

  const char *link = r.known ? "Connected" : "No connection";
  uint32_t color = r.known ? C_PRINT_OK : C_PRINT_DIM;
  if (strcmp(lastLink, link) != 0 || lastLinkColor != color || lastKnown != r.known) {
    snprintf(lastLink, sizeof(lastLink), "%s", link);
    lastLinkColor = color;
    lastKnown = r.known;
    lv_label_set_text(lblLink, link);
    lv_obj_set_style_text_color(lblLink, lv_color_hex(color), 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(color), 0);
    lv_obj_align(lblLink, LV_ALIGN_TOP_RIGHT, print_px(-PAD), print_px(16));
    lv_obj_update_layout(lblLink);
    lv_obj_align_to(dot, lblLink, LV_ALIGN_OUT_LEFT_MID, print_px(-6), 0);
  }
}

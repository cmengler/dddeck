// 480x272 home screen. One tree, built once; roster changes only rewrite the labels.
#include "ui_home.h"
#include "fonts.h"
#include "icons.h"
#include "ui.h"
#include "ui/480x272/ui_assign.h"
#include "ui/480x272/ui_internal.h"
#include "ui/logic/ui_queue.h"

#include <cstdio>
#include <cstring>

static const int PAD = 8;
static const int GAP = 8;
static const int CARD_TOP = 54;
static const int CARD_H = 210;
static const int CIRCLE = 60;
static const int CARDS = 3; // side by side, sharing the width
enum { PRINTERS, ASSIGN, QUEUE };
static const uint32_t C_PRINT_TILE = 0x0F1D33;
static const uint32_t C_ASSIGN_TILE = 0x0E2523, C_ASSIGN_RING = 0x1F5C58;
static const uint32_t C_PRINT_RING = 0x2F8CFF;
static const uint32_t C_QUEUE_TILE = 0x251D0A, C_QUEUE_RING = 0x5A4A1A;

static lv_obj_t *box, *lblTitle, *lblFleet, *dot, *lblLink;
static lv_obj_t *card[CARDS], *circle[CARDS], *lblName[CARDS], *lblHint[CARDS];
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

static void paint_card(lv_obj_t *o)
{
  lv_obj_set_style_bg_color(o, lv_color_hex(C_PRINT_CARD), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, print_px(16), 0);
  lv_obj_set_style_border_width(o, print_px(2), 0);
  lv_obj_set_style_border_color(o, lv_color_hex(C_PRINT_LINE), 0);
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

  const int inner = 480 - 2 * PAD;
  const int cardW = (inner - (CARDS - 1) * GAP) / CARDS;
  const char *names[CARDS] = {"Printers", "Assign", "Queue"};
  const char *hints[CARDS] = {"Status, controls", "Spool to slot", ""};
  const uint32_t tile[CARDS] = {C_PRINT_TILE, C_ASSIGN_TILE, C_QUEUE_TILE};
  const uint32_t ring[CARDS] = {C_PRINT_RING, C_ASSIGN_RING, C_QUEUE_RING};
  const uint32_t ink[CARDS] = {C_PRINT_RING, C_PRINT_TEAL, C_PRINT_PAUSE_TEXT};
  const lv_image_dsc_t *icon[CARDS] = {&icon_print, &icon_nfc, &icon_queue};

  for (int i = 0; i < CARDS; i++) {
    card[i] = ui_plain(box);
    lv_obj_set_pos(card[i], print_px(PAD + i * (cardW + GAP)), print_px(CARD_TOP));
    lv_obj_set_size(card[i], print_px(cardW), print_px(CARD_H));
    paint_card(card[i]);
    lv_obj_add_flag(card[i], LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(card[i], card_fire, LV_EVENT_CLICKED, (void *)(intptr_t)i);

    circle[i] = ui_plain(card[i]);
    lv_obj_set_size(circle[i], print_px(CIRCLE), print_px(CIRCLE));
    lv_obj_align(circle[i], LV_ALIGN_TOP_MID, 0, print_px(46));
    lv_obj_set_style_radius(circle[i], print_px(CIRCLE / 2), 0);
    lv_obj_set_style_bg_color(circle[i], lv_color_hex(tile[i]), 0);
    lv_obj_set_style_bg_opa(circle[i], LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(circle[i], print_px(2), 0);
    lv_obj_set_style_border_color(circle[i], lv_color_hex(ring[i]), 0);

    lv_obj_center(ui_icon(circle[i], icon[i], ink[i]));

    lblName[i] = lv_label_create(card[i]);
    lv_obj_set_style_text_font(lblName[i], sora_font(700, 22), 0);
    lv_obj_set_style_text_color(lblName[i], lv_color_hex(C_TEXT), 0);
    lv_label_set_text(lblName[i], names[i]);
    lv_obj_align(lblName[i], LV_ALIGN_TOP_MID, 0, print_px(120));

    lblHint[i] = lv_label_create(card[i]);
    lv_obj_set_style_text_font(lblHint[i], sora_font(400, 12), 0);
    lv_obj_set_style_text_color(lblHint[i], lv_color_hex(C_PRINT_DIM), 0);
    lv_label_set_text(lblHint[i], hints[i]);
    lv_obj_align(lblHint[i], LV_ALIGN_TOP_MID, 0, print_px(150));
  }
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

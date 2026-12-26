#include "sim/finger.h"

#include <SDL2/SDL.h>
#include <cstdio>
#include <cstring>

#include "platform/nfc.h"
#include "app/ui_app.h"
#include "bambuddy/model.h"
#include "sim/state.h"
#include "sim/fake_bambuddy.h"
#include "sim/demo.h"

int fingerX = 0, fingerY = 0; // where the pretend finger is

void spin(int ms)
{
  for (uint32_t t = millis(); millis() - t < (uint32_t)ms;) {
    bambuddy_tick();
    ui_update(cur);
    lv_timer_handler();
    if (virtualClock) {
      virtualMs += 5;
      demo_frames_until_now();
    } else SDL_Delay(5);
  }
}

void press(lv_display_t *disp, int x, int y, int ms)
{
  fingerX = x;
  fingerY = y;
  fingerDown = true;
  spin(ms);
  lv_refr_now(disp);
}

void release()
{
  fingerDown = false;
  spin(400); // let the release animation finish
}

void tap(lv_display_t *disp, lv_point_t at)
{
  press(disp, at.x, at.y, 120);
  fingerDown = false;
  spin(400); // until the button has faded back, so the picture doesn't depend on timing
  ui_update(cur);
  lv_refr_now(disp);
}

lv_obj_t *find_button(lv_obj_t *o, const char *text)
{
  if (lv_obj_check_type(o, &lv_button_class) && lv_obj_is_visible(o)) {
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
      lv_obj_t *c = lv_obj_get_child(o, i);
      if (text ? lv_obj_check_type(c, &lv_label_class) && strstr(lv_label_get_text(c), text) != nullptr
               : lv_obj_check_type(c, &lv_image_class))
        return o;
    }
  }
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
    if (lv_obj_t *found = find_button(lv_obj_get_child(o, i), text)) return found;
  return nullptr;
}

// The `nth` button on show under `o` that holds an icon, counting from 0, in the order they
// were made: in the status screen's header the spool, then the wrench.
static lv_obj_t *find_icon_button(lv_obj_t *o, int &nth)
{
  if (lv_obj_check_type(o, &lv_button_class) && lv_obj_is_visible(o))
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
      if (lv_obj_check_type(lv_obj_get_child(o, i), &lv_image_class) && nth-- == 0) return o;
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
    if (lv_obj_t *found = find_icon_button(lv_obj_get_child(o, i), nth)) return found;
  return nullptr;
}

lv_point_t icon_button(int nth, const char *what)
{
  lv_obj_update_layout(lv_screen_active());
  lv_obj_t *b = find_icon_button(lv_screen_active(), nth);
  if (!b) {
    fprintf(stderr, "no %s on the screen\n", what);
    exit(1);
  }
  lv_area_t a;
  lv_obj_get_coords(b, &a);
  return {(a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2};
}

// The spool and the wrench, by their pictures. Counting icon buttons would tap the wrong one.
static lv_obj_t *find_icon_src(lv_obj_t *o, const lv_image_dsc_t *icon)
{
  if (lv_obj_check_type(o, &lv_image_class) && lv_obj_is_visible(o)) {
    const void *src = lv_image_get_src(o);
    if (src == icon) {
      for (lv_obj_t *p = o; p; p = lv_obj_get_parent(p))
        if (lv_obj_check_type(p, &lv_button_class)) return p;
      return o;
    }
  }
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
    if (lv_obj_t *found = find_icon_src(lv_obj_get_child(o, i), icon)) return found;
  return nullptr;
}

lv_point_t icon_src(const lv_image_dsc_t *icon, const char *what)
{
  lv_obj_update_layout(lv_screen_active());
  lv_obj_t *o = find_icon_src(lv_screen_active(), icon);
  if (!o) {
    fprintf(stderr, "no %s on the screen\n", what);
    exit(1);
  }
  lv_area_t area;
  lv_obj_get_coords(o, &area);
  return {(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2};
}

// The middle of that button. Stops the run when the screen has no such button: the
// screenshots would be of something else than their names say.
// The clickable ancestor of a label, so a printer row can be tapped by the name it shows.
static lv_obj_t *find_label_text(lv_obj_t *o, const char *text)
{
  if (lv_obj_check_type(o, &lv_label_class) && lv_obj_is_visible(o) &&
      strcmp(lv_label_get_text(o), text) == 0)
    return o;
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
    if (lv_obj_t *found = find_label_text(lv_obj_get_child(o, i), text)) return found;
  return nullptr;
}

void scan_printer()
{
  NfcScan scan;
  scan.kind = NfcKind::Printer;
  scan.id = 1;
  nfc_inject(scan);
}

void scan_spool()
{
  NfcScan scan;
  scan.kind = NfcKind::Spool;
  scan.id = 3;
  nfc_inject(scan);
}

lv_point_t label_target(const char *text)
{
  lv_obj_update_layout(lv_screen_active());
  lv_obj_t *label = find_label_text(lv_screen_active(), text);
  lv_obj_t *hit = label;
  while (hit && !lv_obj_has_flag(hit, LV_OBJ_FLAG_CLICKABLE)) hit = lv_obj_get_parent(hit);
  if (!hit) {
    fprintf(stderr, "no row \"%s\" on the screen\n", text);
    exit(1);
  }
  lv_area_t a;
  lv_obj_get_coords(hit, &a);
  return {(a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2};
}

lv_point_t button(const char *text)
{
  lv_obj_update_layout(lv_screen_active());
  lv_obj_t *b = find_button(lv_screen_active(), text);
  if (!b) {
    fprintf(stderr, "no button \"%s\" on the screen\n", text ? text : "(icon)");
    exit(1);
  }
  lv_area_t a;
  lv_obj_get_coords(b, &a);
  return {(a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2};
}

bool shows(const char *text)
{
  lv_obj_update_layout(lv_screen_active());
  return find_label_text(lv_screen_active(), text) != nullptr;
}

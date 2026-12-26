// 480x272 maintenance screen. Shared behaviour stays in ui/core and ui/logic.
// The maintenance screen: the printer's maintenance tasks, most urgent first, four to a page,
// each with a button to hold when it is done; and the wrench in the status screen's header that
// opens it. Settings on it opens the panel's settings.
#include "fonts.h"
#include "icons.h"
#include "ui.h"
#include "ui/480x272/ui_internal.h"
#include "ui/480x272/ui_parts.h"
#include "ui/logic/ui_logic.h"

#include <cstdio>

static const int TASK_ROWS = PRINTER_PAGE;    // printer_window() turns the pages
static const uint32_t TASKS_IDLE_MS = 60000;  // then back to the status screen by itself

// Mockup pixels.
static const int RAIL = 48, ARROW = 56, GAP = 4;
static const int ROW = (BODY_H - (TASK_ROWS - 1) * GAP) / TASK_ROWS;
static const int DONE_W = 96, SETTINGS_W = 112;
static const int CARD_W = INNER_W - RAIL - 8 - DONE_W - GAP;
static const uint32_t C_HOLD_FILL = 0x1F5F5A; // grows across a held button

static lv_obj_t *maintBox, *wrenchImg, *lblTasksCount, *lblSub, *lblPage, *listPane, *notePane, *lblNote;
static lv_obj_t *taskRow[TASK_ROWS], *taskRing[TASK_ROWS], *taskIcon[TASK_ROWS], *lblTaskName[TASK_ROWS], *lblTaskDue[TASK_ROWS];
static UiButton btnWrench, btnBack, btnUp, btnDown;
static IconButton btnSettings, btnDone[TASK_ROWS];
static bool showing = false;
static int page = 0;
static uint32_t touchedAt = 0;
static Task shown[MAX_TASKS]; // what the rows show, so Done acts on the task the person sees
static int shownCount = 0;

static void touched()
{
  touchedAt = millis();
  ui_redraw_soon();
}

static void open_fire(UiButton &)
{
  showing = true;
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
  page += b.tag; // -1 back, 1 on; tasks_draw() keeps it in range
  touched();
}

static void settings_fire(UiButton &) { ui_open_settings(); }

static void draw_rows(); // below

// Done resets the task's counter in Bambuddy, so it takes a hold.
static void done_fire(UiButton &b)
{
  int i = page * TASK_ROWS + b.tag;
  if (i >= shownCount) return;
  touchedAt = millis();
  ui_send(Command::PerformTask, shown[i].id);
  draw_rows(); // at once: the finger is still down, which holds back the full redraw
}

void tasks_create(lv_obj_t *screen, lv_obj_t *header)
{
  // Wrench: opens the maintenance screen. Small, so it takes taps from a little around it too.
  ui_button_create(btnWrench, header, open_fire);
  lv_obj_set_height(btnWrench.btn, print_px(40));
  lv_obj_set_width(btnWrench.btn, LV_SIZE_CONTENT);
  lv_obj_set_style_min_width(btnWrench.btn, print_px(40), 0);
  lv_obj_set_ext_click_area(btnWrench.btn, px(HEADER_ICON_REACH));
  lv_obj_set_flex_flow(btnWrench.btn, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(btnWrench.btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(btnWrench.btn, px(3), 0);
  lv_obj_add_flag(btnWrench.label, LV_OBJ_FLAG_HIDDEN); // an icon and a count instead of words
  wrenchImg = ui_icon(btnWrench.btn, &icon_wrench, C_TEXT);
  lblTasksCount = lv_label_create(btnWrench.btn);
  lv_obj_set_style_text_font(lblTasksCount, ui.tiny, 0);
  lv_obj_set_style_text_color(lblTasksCount, lv_color_hex(C_TEXT), 0);
  lv_label_set_text(lblTasksCount, "");
  lv_obj_add_flag(btnWrench.btn, LV_OBJ_FLAG_HIDDEN);
  tasks_print_chrome();
  (void)screen;
}

// The words and the icon turn white over what the hold has filled, and back when it is let go.
// Added after the button's own handler, so the fill is already as wide as it will be drawn.
static void hold_ink(lv_event_t *e)
{
  const lv_event_code_t code = lv_event_get_code(e);
  if (code != LV_EVENT_PRESSING && code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST) return;
  IconButton &k = *(IconButton *)lv_event_get_user_data(e);
  if (!k.b.fill) return;
  const bool filling = !lv_obj_has_flag(k.b.fill, LV_OBJ_FLAG_HIDDEN);
  // The border keeps the button's resting look, but the words need their own colour back.
  const lv_color_t ink = filling ? lv_color_white() : lv_obj_get_style_text_color(k.b.btn, 0);
  lv_obj_set_style_text_color(k.b.label, ink, 0);
  lv_obj_set_style_image_recolor(k.icon, ink, 0);
}

static void make_hold(IconButton &k, lv_obj_t *parent, void (*fire)(UiButton &), int tag, int x, int y, int w, int h)
{
  make_button(k, parent, fire, tag, x, y, w, h);
  lv_obj_add_event_cb(k.b.btn, hold_ink, LV_EVENT_ALL, &k);
}

struct HoldLook {
  uint32_t border, ink, ground;
  bool filled; // `ground` is drawn
};

static void draw_hold(IconButton &k, const char *text, const lv_image_dsc_t *glyph, const HoldLook &look, const lv_font_t *font, bool on, int id)
{
  ui_button_set(k.b, text, Kind::Quiet, true, Icon::None, (uint64_t)(uint32_t)id);
  ui_button_enable(k.b, on);
  ui_outline_button(k.b, look.border, look.ink, font);
  lv_obj_set_style_text_color(k.b.btn, lv_color_hex(look.ink), 0); // for hold_ink to go back to
  if (look.filled) {
    lv_obj_set_style_bg_opa(k.b.btn, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(k.b.btn, lv_color_hex(look.ground), 0);
  }
  lv_obj_set_style_bg_color(k.b.fill, lv_color_hex(C_HOLD_FILL), 0);
  ui_place_icon(k.b, k.icon, glyph, look.ink);
}

static void build_row(int i)
{
  const int y = i * (ROW + GAP);
  lv_obj_t *r = taskRow[i] = part(listPane, 0, y, CARD_W, ROW);
  paint(r, C_PRINT_CARD, C_PRINT_LINE, 10);
  lv_obj_set_style_pad_hor(r, print_px(8), 0);
  in_a_row(r, 8);
  taskRing[i] = part(r, 0, 0, 28, 28);
  paint(taskRing[i], C_PRINT_BG, C_PRINT_TRACK, 14);
  taskIcon[i] = ui_icon(taskRing[i], &icon_wrench, C_PRINT_DIM);
  lv_obj_center(taskIcon[i]);
  lv_obj_t *names = column(r, 0);
  lblTaskName[i] = words(names, 700, 14, C_TEXT);
  lv_obj_set_width(lblTaskName[i], lv_pct(100));
  lblTaskDue[i] = words(names, 600, 12, C_PRINT_DIM);
  lv_obj_set_width(lblTaskDue[i], lv_pct(100));
  make_hold(btnDone[i], listPane, done_fire, i, CARD_W + GAP, y, DONE_W, ROW);
}

// Made when it is opened and taken away when it closes, to leave LVGL's small memory to the
// status screen.
static void build()
{
  if (maintBox) return;
  maintBox = ui_box(lv_screen_active());
  lv_obj_set_style_bg_color(maintBox, lv_color_hex(C_PRINT_BG), 0);
  lv_obj_t *head = part(maintBox, PAD, PAD, INNER_W, HEAD_H);
  make_symbol(btnBack, head, LV_SYMBOL_LEFT, back_fire, 0, 0, 0, 44, HEAD_H);
  lv_obj_t *names = part(head, 52, 2, INNER_W - 52 - 8 - SETTINGS_W, HEAD_H - 2);
  lv_obj_set_flex_flow(names, LV_FLEX_FLOW_COLUMN);
  text(names, 700, 17, C_TEXT, "Maintenance", true);
  lblSub = words(names, 400, 11, C_PRINT_DIM);
  lv_obj_set_width(lblSub, lv_pct(100));
  make_hold(btnSettings, head, settings_fire, 0, INNER_W - SETTINGS_W, 0, SETTINGS_W, HEAD_H);
  draw_hold(btnSettings, "Settings", &icon_hold, {C_PRINT_LINE, C_TEXT, C_PRINT_CARD, true}, sora_font(600, 13), true, 0);

  listPane = part(maintBox, PAD, TOP, INNER_W, BODY_H);
  for (int i = 0; i < TASK_ROWS; i++) build_row(i);
  lv_obj_t *rail = part(listPane, INNER_W - RAIL, 0, RAIL, BODY_H);
  make_symbol(btnUp, rail, LV_SYMBOL_UP, page_fire, -1, 0, 0, RAIL, ARROW);
  make_symbol(btnDown, rail, LV_SYMBOL_DOWN, page_fire, 1, 0, BODY_H - ARROW, RAIL, ARROW);
  lblPage = text(rail, 600, 12, C_PRINT_DIM, "");
  lv_obj_center(lblPage);

  notePane = part(maintBox, PAD, TOP, INNER_W, BODY_H);
  paint(notePane, C_PRINT_BG, C_PRINT_TRACK, 12);
  lblNote = middle(words(notePane, 400, 13, C_PRINT_DIM));
  lv_obj_center(lblNote);
}

bool tasks_showing() { return showing; }

static void tasks_free(bool now)
{
  showing = false;
  if (!maintBox) return;
  // Back and Settings are this screen's own buttons, so a tap of theirs frees it afterwards.
  // ui_update is not one of those taps and needs the memory before it builds the next screen.
  if (now) lv_obj_delete(maintBox);
  else lv_obj_delete_async(maintBox);
  maintBox = nullptr;
}

void tasks_close() { tasks_free(false); }

void tasks_drop() { tasks_free(true); }

bool tasks_idle_timeout()
{
  if (!showing || millis() - touchedAt <= TASKS_IDLE_MS) return false;
  tasks_close();
  return true;
}

static void draw_done(int row, const Task &t)
{
  const lv_font_t *font = sora_font(700, 14);
  const HoldLook wanted = {C_PRINT_TEAL, C_PRINT_TEAL, C_PICKED, true}, quiet = {C_PRINT_QUIET, C_PRINT_QUIET_TEXT, 0, false};
  // Teal only where something is due, so the eye lands there first.
  const HoldLook &look = t.level > 0 ? wanted : quiet;
  const bool on = ui_can_write();
  if (!ui_pending(Command::PerformTask, t.id)) {
    const HoldLook off = {C_PRINT_TRACK, C_PRINT_OFF, 0, false};
    draw_hold(btnDone[row], "Done", &icon_hold, on ? look : off, font, on, t.id);
  } else if (!ui_answered()) {
    draw_hold(btnDone[row], "Saving...", nullptr, look, font, on, t.id);
  } else {
    // The answer shows here, in the row that was held, until the list has been read again.
    draw_hold(btnDone[row], "Done", &icon_check_sm, {0x2A6F3E, C_PRINT_OK, 0x102418, true}, font, on, t.id);
  }
}

static void draw_rows()
{
  static const struct {
    const lv_image_dsc_t *icon;
    uint32_t ring, ground, ink;
  } looks[] = {{&icon_wrench, C_PRINT_TRACK, C_PRINT_BG, C_PRINT_DIM},
               {&icon_clock_sm, C_PRINT_WRENCH, C_PRINT_LOST_BG, C_PRINT_PAUSE_TEXT},
               {&icon_warn_sm, C_PRINT_STOP, C_PRINT_ERR_BG, C_PRINT_STOP_TEXT}}; // by Task::level
  if (!maintBox) return;
  char due[48];
  for (int row = 0; row < TASK_ROWS; row++) {
    const int i = page * TASK_ROWS + row;
    ui_show(taskRow[row], i < shownCount);
    ui_show(btnDone[row].b.btn, i < shownCount);
    if (i >= shownCount) continue;
    const Task &t = shown[i];
    const auto &look = looks[t.level];
    lv_obj_set_style_border_color(taskRing[row], lv_color_hex(look.ring), 0);
    lv_obj_set_style_bg_color(taskRing[row], lv_color_hex(look.ground), 0);
    lv_image_set_src(taskIcon[row], look.icon);
    lv_obj_set_style_image_recolor(taskIcon[row], lv_color_hex(look.ink), 0);
    say(lblTaskName[row], t.name);
    format_due(due, sizeof(due), t);
    say(lblTaskDue[row], due);
    lv_obj_set_style_text_color(lblTaskDue[row], lv_color_hex(look.ink), 0);
    draw_done(row, t);
  }
}

void tasks_draw(const Snapshot &s)
{
  build();
  shownCount = s.taskCount;
  for (int i = 0; i < s.taskCount; i++) shown[i] = s.tasks[i];

  char line[80];
  format_task_counts(line, sizeof(line), s);
  say(lblSub, line);

  const bool have = shownCount > 0;
  ui_show(listPane, have);
  ui_show(notePane, !have);
  say(lblNote, s.tasksKnown ? "No maintenance tasks for this printer" : "Bambuddy hasn't sent the tasks yet");

  const PrinterWindow w = printer_window(shownCount, page);
  page = w.page;
  ui_button_enable(btnUp, w.up);
  ui_button_enable(btnDown, w.down);
  quiet_look(btnUp, w.up ? C_TEXT : C_CARET_OFF);
  quiet_look(btnDown, w.down ? C_TEXT : C_CARET_OFF);
  snprintf(line, sizeof(line), "%d/%d", w.page + 1, w.pages);
  say(lblPage, line);
  draw_rows();
}

// Quiet when nothing is due. Due or due soon: orange ground, light icon and count.
// Red stays for errors and for Stop.
void tasks_draw_badge(const Snapshot &s)
{
  // The wrench also opens local settings when maintenance is unavailable.
  lv_obj_remove_flag(btnWrench.btn, LV_OBJ_FLAG_HIDDEN);
  int n = s.tasksDue + s.tasksWarn;
  char buf[12] = "";
  if (n > 0) snprintf(buf, sizeof(buf), "%d", n);
  lv_label_set_text(lblTasksCount, buf);
  bool warn = n > 0;
  lv_obj_set_style_image_recolor(wrenchImg, lv_color_hex(C_TEXT), 0);
  lv_obj_set_style_text_color(lblTasksCount, lv_color_hex(C_TEXT), 0);
  lv_obj_set_style_bg_color(btnWrench.btn, lv_color_hex(warn ? C_PRINT_WRENCH : C_PRINT_CARD), 0);
  lv_obj_set_style_border_width(btnWrench.btn, warn ? 0 : print_px(2), 0);
  lv_obj_set_style_border_color(btnWrench.btn, lv_color_hex(C_PRINT_LINE), 0);
}

void tasks_print_chrome()
{
  if (!btnWrench.btn) return;
  lv_obj_set_height(btnWrench.btn, print_px(40));
  lv_obj_set_width(btnWrench.btn, LV_SIZE_CONTENT);
  lv_obj_set_style_min_width(btnWrench.btn, print_px(40), 0);
  lv_obj_set_style_pad_hor(btnWrench.btn, print_px(10), 0);
  lv_obj_set_style_radius(btnWrench.btn, print_px(10), 0);
  lv_obj_set_style_text_font(lblTasksCount, sora_font(700, 14), 0);
}

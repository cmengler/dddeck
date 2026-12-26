// 480x272 maintenance screen. Shared behaviour stays in ui/core and ui/logic.
// The maintenance screen: the printer's maintenance tasks, most urgent first, four to a page. A tap
// on one opens its own screen (task_screen.cpp). And the wrench in the status screen's header that
// opens the list.
#include "ui/fonts.h"
#include "ui/icons.h"
#include "app/ui_app.h"
#include "ui/ui_internal.h"
#include "ui/parts.h"
#include "features/maintenance/task_screen.h"
#include "features/maintenance/maintenance_text.h"
#include "ui/format.h"

#include <cstdio>

static const int TASK_ROWS = PRINTER_PAGE;    // printer_window() turns the pages
static const uint32_t TASKS_IDLE_MS = 60000;  // then back to the status screen by itself

// Mockup pixels.
static const int RAIL = 48, ARROW = 56, GAP = 4;
static const int ROW = (BODY_H - (TASK_ROWS - 1) * GAP) / TASK_ROWS;
static const int CARD_W = INNER_W - RAIL - 8;

static lv_obj_t *maintBox, *wrenchImg, *lblTasksCount, *lblSub, *lblPage, *listPane, *notePane, *lblNote;
static lv_obj_t *taskRow[TASK_ROWS], *taskRing[TASK_ROWS], *taskIcon[TASK_ROWS], *lblTaskName[TASK_ROWS], *lblTaskDue[TASK_ROWS];
static UiButton btnWrench, btnBack, btnUp, btnDown;
static bool showing = false;
static int page = 0;
static uint32_t touchedAt = 0;
static Task shown[MAX_TASKS]; // what the rows show, so a tap opens the task the person sees
static int shownCount = 0;

void tasks_touched()
{
  touchedAt = millis();
  ui_redraw_soon();
}

static void open_fire(UiButton &)
{
  showing = true;
  page = 0;
  task_close();
  tasks_touched();
}

static void back_fire(UiButton &)
{
  showing = false;
  tasks_touched();
}

static void page_fire(UiButton &b)
{
  page += b.tag; // -1 back, 1 on; tasks_draw() keeps it in range
  tasks_touched();
}

static void row_tap(int row)
{
  const int i = page * TASK_ROWS + row;
  if (i < shownCount) task_open(shown[i]);
  tasks_touched();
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

static void build_row(int i)
{
  const int y = i * (ROW + GAP);
  lv_obj_t *r = taskRow[i] = part(listPane, 0, y, CARD_W, ROW);
  paint(r, C_PRINT_CARD, C_PRINT_LINE, 10);
  lv_obj_set_style_pad_hor(r, print_px(10), 0);
  in_a_row(r, 10);
  taskRing[i] = part(r, 0, 0, 28, 28);
  paint(taskRing[i], C_PRINT_BG, C_PRINT_TRACK, 14);
  taskIcon[i] = ui_icon(taskRing[i], &icon_wrench, C_PRINT_DIM);
  lv_obj_center(taskIcon[i]);
  lv_obj_t *names = column(r, 0);
  lblTaskName[i] = words(names, 700, 14, C_TEXT);
  lv_obj_set_width(lblTaskName[i], lv_pct(100));
  lblTaskDue[i] = words(names, 600, 12, C_PRINT_DIM);
  lv_obj_set_width(lblTaskDue[i], lv_pct(100));
  ui_icon(r, &icon_chevron, C_PRINT_DIM);
  on_tap(r, row_tap, i);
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
  lv_obj_t *names = part(head, 52, 2, INNER_W - 52, HEAD_H - 2);
  lv_obj_set_flex_flow(names, LV_FLEX_FLOW_COLUMN);
  text(names, 700, 17, C_TEXT, "Maintenance", true);
  lblSub = words(names, 400, 11, C_PRINT_DIM);
  lv_obj_set_width(lblSub, lv_pct(100));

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
  task_close();
  task_drop(now);
  if (!maintBox) return;
  // Closed by one of its own buttons, it is freed after that tap.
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

static void draw_rows()
{
  char due[48];
  for (int row = 0; row < TASK_ROWS; row++) {
    const int i = page * TASK_ROWS + row;
    ui_show(taskRow[row], i < shownCount);
    if (i >= shownCount) continue;
    const Task &t = shown[i];
    const TaskLook &look = task_look(t);
    lv_obj_set_style_border_color(taskRing[row], lv_color_hex(look.ring), 0);
    lv_obj_set_style_bg_color(taskRing[row], lv_color_hex(look.ground), 0);
    lv_image_set_src(taskIcon[row], look.icon);
    lv_obj_set_style_image_recolor(taskIcon[row], lv_color_hex(look.ink), 0);
    say(lblTaskName[row], t.name);
    format_due(due, sizeof(due), t);
    say(lblTaskDue[row], due);
    lv_obj_set_style_text_color(lblTaskDue[row], lv_color_hex(look.ink), 0);
  }
}

void tasks_draw(const Snapshot &s)
{
  // The list or one task: only the one on show is kept, to spare LVGL's memory.
  if (task_follow(s)) {
    if (maintBox) lv_obj_delete(maintBox);
    maintBox = nullptr;
    task_draw(s);
    return;
  }
  task_drop(true);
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
  // Always there: the screen behind it says so when there are no tasks, or none could be read.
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

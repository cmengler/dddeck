// 480x272 maintenance screen.
// The maintenance screen: the printer's maintenance tasks, most urgent first, four to a page. A tap
// on one opens its own screen (task_screen.cpp). And the wrench in the status screen's header that
// opens the list.
#include "features/maintenance/maintenance_screen.h"
#include "ui/fonts.h"
#include "ui/icons.h"
#include "ui/parts.h"
#include "features/maintenance/task_screen.h"
#include "features/maintenance/maintenance_text.h"
#include "ui/format.h"
#include "ui/components/card.h"
#include "ui/components/header.h"
#include "ui/components/icon_button.h"
#include "ui/components/icon_ring.h"
#include "ui/components/pager.h"
#include "ui/button.h"
#include "ui/command.h"
#include "ui/metrics.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <cstdio>

static const int TASK_ROWS = PRINTER_PAGE;    // printer_window() turns the pages
static const uint32_t TASKS_IDLE_MS = 60000;  // then back to the status screen by itself

// Mockup pixels.
static const int GAP = 4;
static const int ROW = (BODY_H - (TASK_ROWS - 1) * GAP) / TASK_ROWS;

static lv_obj_t *maintBox, *wrenchImg, *lblTasksCount, *lblSub, *listPane, *notePane, *lblNote;
static lv_obj_t *taskRow[TASK_ROWS], *lblTaskName[TASK_ROWS], *lblTaskDue[TASK_ROWS];
static IconRing taskRing[TASK_ROWS];
static UiButton btnWrench, btnBack;
static Pager pager;
static int page = 0;
static uint32_t touchedAt = 0;
static Task shown[MAX_TASKS]; // what the rows show, so a tap opens the task the person sees
static int shownCount = 0;

void tasks_touched()
{
  touchedAt = millis();
  ui_redraw_soon();
}

static void open()
{
  page = 0;
  task_close();
  tasks_touched();
}

static void open_fire(UiButton &) { nav_open(ScreenId::Maintenance); }

static void back_fire(UiButton &)
{
  nav_open(ScreenId::Status);
  tasks_touched();
}

static void page_fire(UiButton &b)
{
  page += b.tag; // -1 back, 1 on; draw() keeps it in range
  tasks_touched();
}

static void row_tap(int row)
{
  const int i = page * TASK_ROWS + row;
  if (i < shownCount) task_open(shown[i]);
  tasks_touched();
}

void tasks_create(lv_obj_t *header)
{
  // The wrench, with a count when something is due: it opens the maintenance screen.
  wrenchImg = make_header_icon(btnWrench, header, &icon_wrench, open_fire);
  lv_obj_set_width(btnWrench.btn, LV_SIZE_CONTENT);
  lv_obj_set_style_min_width(btnWrench.btn, print_px(HEAD_H), 0);
  lv_obj_set_style_pad_hor(btnWrench.btn, print_px(10), 0);
  lv_obj_set_flex_flow(btnWrench.btn, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(btnWrench.btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(btnWrench.btn, px(3), 0);
  lblTasksCount = lv_label_create(btnWrench.btn);
  lv_obj_set_style_text_font(lblTasksCount, font_of(Text::RowTitle), 0);
  lv_obj_set_style_text_color(lblTasksCount, lv_color_hex(C_TEXT), 0);
  lv_label_set_text(lblTasksCount, "");
}

static void build_row(int i)
{
  const int y = i * (ROW + GAP);
  lv_obj_t *r = taskRow[i] = list_row(listPane, 0, y, LIST_W, ROW, 10, 10);
  taskRing[i] = icon_ring(r, 28, {&icon_wrench, C_PRINT_BG, C_PRINT_TRACK, C_PRINT_DIM});
  lv_obj_t *names = column(r, 0);
  lblTaskName[i] = text(names, Text::RowTitle, C_TEXT, "", true);
  lblTaskDue[i] = text(names, Text::LabelSmall, C_PRINT_DIM, "", true);
  ui_icon(r, &icon_chevron, C_PRINT_DIM);
  on_tap(r, row_tap, i);
}

// Made when it is opened and taken away when it closes, to leave LVGL's small memory to the
// status screen.
static void build()
{
  if (maintBox) return;
  maintBox = make_screen();
  lblSub = make_header(maintBox, btnBack, header_props("Maintenance", back_fire)).sub;

  listPane = part(maintBox, PAD, TOP, INNER_W, BODY_H);
  for (int i = 0; i < TASK_ROWS; i++) build_row(i);
  make_pager(pager, listPane, page_fire);

  notePane = part(maintBox, PAD, TOP, INNER_W, BODY_H);
  paint(notePane, C_PRINT_BG, C_PRINT_TRACK, 12);
  lblNote = middle(words(notePane, Text::BodySmall, C_PRINT_DIM));
  lv_obj_center(lblNote);
}

static void close(bool now)
{
  task_close();
  task_drop(now);
  if (!maintBox) return;
  // Closed by one of its own buttons, it is freed after that tap.
  // ui_update is not one of those taps and needs the memory before it builds the next screen.
  if (now) lv_obj_delete(maintBox);
  else lv_obj_delete_async(maintBox);
  maintBox = nullptr;
}

static bool tick(const Snapshot &, const Roster &)
{
  if (millis() - touchedAt <= TASKS_IDLE_MS) return false;
  nav_open(ScreenId::Status);
  return true;
}

static void draw_rows(int pages)
{
  char due[48];
  for (int row = 0; row < TASK_ROWS; row++) {
    lv_obj_set_width(taskRow[row], print_px(list_width(pages)));
    const int i = page * TASK_ROWS + row;
    ui_show(taskRow[row], i < shownCount);
    if (i >= shownCount) continue;
    const Task &t = shown[i];
    const TaskLook &look = task_look(t);
    ring_look(taskRing[row], look.small);
    say(lblTaskName[row], t.name);
    format_due(due, sizeof(due), t);
    say(lblTaskDue[row], due);
    lv_obj_set_style_text_color(lblTaskDue[row], lv_color_hex(look.small.ink), 0);
  }
}

static void draw(const Snapshot &s, const Roster &)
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
  draw_pager(pager, w.page, w.pages);
  draw_rows(w.pages);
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

const Screen maintenance_screen = {open, draw, close, tick, true};

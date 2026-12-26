// 480x272 screen for one maintenance task: when it is due, how far through its interval it is,
// when it was last done, and a button to hold when it is done again.
#include "features/maintenance/task_screen.h"
#include "features/maintenance/maintenance_screen.h"
#include "ui/fonts.h"
#include "ui/icons.h"
#include "ui/parts.h"
#include "features/maintenance/maintenance_text.h"
#include "ui/button_kind.h"
#include "ui/components/button.h"
#include "ui/components/card.h"
#include "ui/components/header.h"
#include "ui/components/icon_ring.h"
#include "ui/components/progress_bar.h"
#include "ui/command.h"

#include <initializer_list>

// Mockup pixels.
static const int BUTTON_Y = 272 - PAD - BUTTON_H;
static const int CARD_H = BUTTON_Y - PAD - TOP;
static const int RING = 44;

static lv_obj_t *box, *lblTitle, *lblPrinter, *lblDue, *bar, *lblLast, *lblRepeats;
static IconRing ring;
static UiButton btnBack;
static IconButton btnDone;
static Task task;            // what the screen shows, so Done acts on the task the person sees
static bool isOpen = false;
static bool listRead = true; // false: `task` is from before a read that failed
static bool marked = false;  // Bambuddy has said yes, and the list hasn't been read since

static TaskLook look_of(const lv_image_dsc_t *icon, const lv_image_dsc_t *bigIcon, uint32_t ring, uint32_t ground, uint32_t ink)
{
  return {{icon, ground, ring, ink}, {bigIcon, ground, ring, ink}};
}

const TaskLook &task_look(const Task &t)
{
  static const TaskLook looks[] = {look_of(&icon_wrench, &icon_wrench_md, C_PRINT_TRACK, C_PRINT_BG, C_PRINT_DIM),
                                   look_of(&icon_clock_sm, &icon_clock_md, C_PRINT_WRENCH, C_PRINT_LOST_BG, C_PRINT_PAUSE_TEXT),
                                   look_of(&icon_warn_sm, &icon_warn_md, C_PRINT_STOP, C_PRINT_ERR_BG, C_PRINT_STOP_TEXT)}; // by Task::level
  return looks[t.level];
}

void task_open(const Task &t)
{
  task = t;
  isOpen = listRead = true;
  marked = false;
}

void task_close() { isOpen = false; }

bool task_follow(const Snapshot &s)
{
  if (isOpen && !task_refresh(task, s)) isOpen = false;
  listRead = s.tasksKnown;
  return isOpen;
}

void task_drop(bool now)
{
  if (!box) return;
  if (now) lv_obj_delete(box);
  else lv_obj_delete_async(box);
  box = nullptr;
}

static void back_fire(UiButton &)
{
  task_close();
  tasks_touched();
}

static void draw_done(); // below

// Done resets the task's counter in Bambuddy, so it takes a hold.
static void done_fire(UiButton &)
{
  tasks_touched();
  ui_send(Command::PerformTask, task.id);
  draw_done(); // at once: the finger is still down, which holds back the full redraw
}

// ---------------------------------------------------------------- the button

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

struct HoldLook {
  uint32_t border, ink, ground;
  bool filled; // `ground` is drawn
};

static void draw_hold(const char *words, const lv_image_dsc_t *glyph, const HoldLook &look, bool on)
{
  UiButton &b = btnDone.b;
  ui_button_set(b, words, Kind::Quiet, true, Icon::None, (uint64_t)(uint32_t)task.id);
  ui_button_enable(b, on);
  ui_outline_button(b, look.border, look.ink, Text::Button);
  lv_obj_set_style_text_color(b.btn, lv_color_hex(look.ink), 0); // for hold_ink to go back to
  if (look.filled) {
    lv_obj_set_style_bg_opa(b.btn, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b.btn, lv_color_hex(look.ground), 0);
  }
  lv_obj_set_style_bg_color(b.fill, lv_color_hex(C_TEAL_FILL), 0);
  ui_place_icon(b, btnDone.icon, glyph, look.ink);
}

static void draw_done()
{
  const HoldLook wanted = {C_PRINT_TEAL, C_PRINT_TEAL, C_PICKED, true}, quiet = {C_PRINT_QUIET, C_PRINT_QUIET_TEXT, 0, false};
  const HoldLook off = {C_PRINT_TRACK, C_PRINT_OFF, 0, false}, done = {C_GOOD_LINE, C_PRINT_OK, C_GOOD_BG, true};
  // Teal only where something is due.
  const HoldLook &look = task.level > 0 ? wanted : quiet;
  const bool pending = ui_pending(Command::PerformTask, task.id);
  if (pending) marked = ui_answered();
  else if (listRead) marked = false;
  const bool on = ui_can_write() && listRead;
  if (marked) draw_hold("Marked done", &icon_check_sm, done, false);
  else if (pending) draw_hold("Saving...", nullptr, look, false);
  else draw_hold("Hold to mark done", &icon_hold, on ? look : off, on);
}

// ---------------------------------------------------------------- the card

// A small heading over its value, sharing the row's width equally. Returns the value's label.
static lv_obj_t *fact(lv_obj_t *row, const char *heading)
{
  lv_obj_t *o = column(row, 2);
  text(o, Text::Caption, C_PRINT_DIM, heading, true);
  return text(o, Text::Value, C_TEXT, "", true);
}

static lv_obj_t *card_row(lv_obj_t *parent, int gap)
{
  lv_obj_t *o = ui_plain(parent);
  lv_obj_set_size(o, lv_pct(100), LV_SIZE_CONTENT);
  in_a_row(o, gap);
  return o;
}

// Its parts are spread from top to bottom: one more line is one more child.
static void build_card()
{
  lv_obj_t *c = card(box, PAD, TOP, INNER_W, CARD_H, false);
  lv_obj_set_style_pad_hor(c, print_px(14), 0);
  lv_obj_set_style_pad_ver(c, print_px(12), 0);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(c, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

  lv_obj_t *due = card_row(c, 12);
  ring = icon_ring(due, RING, {&icon_wrench_md, C_PRINT_BG, C_PRINT_TRACK, C_PRINT_DIM});
  lblDue = text(column(due, 0), Text::Headline, C_TEXT, "", true);

  bar = progress_bar(c);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);

  lv_obj_t *facts = card_row(c, 16);
  lblLast = fact(facts, "Last done");
  lblRepeats = fact(facts, "Repeats every");
}

// On one line, in the largest size it fits: a long one is worth more whole than large.
static void say_due(const char *words)
{
  lv_obj_update_layout(box);
  const int w = lv_obj_get_width(lblDue);
  const lv_font_t *font = nullptr;
  for (Text size : {Text::Headline, Text::Title, Text::RowTitle}) {
    int widest;
    font = font_of(size);
    if (ui_text_lines(words, font, w, &widest) == 1 && widest <= w) break;
  }
  lv_obj_set_style_text_font(lblDue, font, 0);
  lv_obj_set_height(lblDue, lv_font_get_line_height(font));
  say(lblDue, words);
}

static void draw_card()
{
  static const uint32_t due[] = {C_BRIGHT, C_PRINT_PAUSE_TEXT, C_PRINT_STOP_TEXT}, fill[] = {C_PRINT_TEAL, C_PRINT_AMBER, C_PRINT_STOP}; // by Task::level
  ring_look(ring, task_look(task).big);

  char line[48];
  format_due(line, sizeof(line), task);
  say_due(line);
  lv_obj_set_style_text_color(lblDue, lv_color_hex(due[task.level]), 0);

  const int percent = task_progress(task);
  ui_show(bar, percent >= 0);
  progress_look(bar, percent, fill[task.level]);

  format_last_done(line, sizeof(line), task);
  say(lblLast, line);
  format_interval(line, sizeof(line), task);
  say(lblRepeats, line);
}

// ---------------------------------------------------------------- the screen

static void build()
{
  if (box) return;
  box = make_screen();
  const Header h = make_header(box, btnBack, header_props("", back_fire));
  lblTitle = h.title;
  lblPrinter = h.sub;
  build_card();
  make_button(btnDone, box, done_fire, 0, PAD, BUTTON_Y, INNER_W, BUTTON_H);
  lv_obj_add_event_cb(btnDone.b.btn, hold_ink, LV_EVENT_ALL, &btnDone);
}

void task_draw(const Snapshot &s)
{
  build();
  say(lblTitle, task.name);
  say(lblPrinter, s.name);
  draw_card();
  draw_done();
}

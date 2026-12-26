// Maintenance tasks and their words.
#include "support.h"
#include "tests.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "bambuddy/parse.h"
#include "features/maintenance/maintenance_text.h"

static void test_tasks_sorted_by_urgency()
{
  const char *json = R"({"printer_id": 1, "due_count": 1, "warning_count": 1, "maintenance_items": [
    {"id": 1, "maintenance_type_name": "Far off", "enabled": true, "interval_type": "hours", "hours_until_due": 442.9, "is_due": false, "is_warning": false},
    {"id": 2, "maintenance_type_name": "Soon", "enabled": true, "interval_type": "hours", "hours_until_due": 8.0, "is_due": false, "is_warning": true},
    {"id": 3, "maintenance_type_name": "Switched off", "enabled": false, "interval_type": "hours", "hours_until_due": -50, "is_due": true, "is_warning": false},
    {"id": 4, "maintenance_type_name": "Overdue", "enabled": true, "interval_type": "hours", "hours_until_due": -3.2, "is_due": true, "is_warning": false},
    {"id": 5, "maintenance_type_name": "In two days", "enabled": true, "interval_type": "days", "days_until_due": 2, "hours_until_due": 0, "is_due": false, "is_warning": false},
    {"id": 6, "maintenance_type_name": "In 60 hours", "enabled": true, "interval_type": "hours", "hours_until_due": 60, "days_until_due": null, "is_due": false, "is_warning": false}
  ]})";
  Snapshot s;
  read(json, tasks_filter, [&](JsonDocument &d) { parse_tasks(d, s); });
  TEST_ASSERT_TRUE(s.tasksKnown);
  TEST_ASSERT_EQUAL_INT(5, s.taskCount); // the disabled one is left out
  TEST_ASSERT_EQUAL_INT(1, s.tasksDue);
  TEST_ASSERT_EQUAL_INT(1, s.tasksWarn);
  const int expected[] = {4, 2, 5, 6, 1}; // due, due soon, then by time left (2 days = 48 h)
  for (int i = 0; i < 5; i++) TEST_ASSERT_EQUAL_INT(expected[i], s.tasks[i].id);
  TEST_ASSERT_TRUE(s.tasks[2].unit == TaskUnit::Days);
  TEST_ASSERT_EQUAL_FLOAT(2, s.tasks[2].left);
}

static void test_tasks_without_a_time_go_last()
{
  const char *json = R"({"maintenance_items": [
    {"id": 1, "maintenance_type_name": "No time", "enabled": true, "interval_type": "days", "days_until_due": null, "is_due": false, "is_warning": false},
    {"id": 2, "maintenance_type_name": "Far off", "enabled": true, "interval_type": "hours", "hours_until_due": 442, "is_due": false, "is_warning": false}
  ]})";
  Snapshot s;
  read(json, tasks_filter, [&](JsonDocument &d) { parse_tasks(d, s); });
  TEST_ASSERT_EQUAL_INT(2, s.taskCount);
  TEST_ASSERT_EQUAL_INT(2, s.tasks[0].id);
  TEST_ASSERT_EQUAL_INT(1, s.tasks[1].id);
  char out[40];
  format_due(out, sizeof(out), s.tasks[1]);
  TEST_ASSERT_EQUAL_STRING("Not due", out); // no time to give, but never an empty line

  // An answer that isn't the task list leaves what was known alone.
  read(R"({"detail": "oops"})", tasks_filter, [&](JsonDocument &d) { parse_tasks(d, s); });
  TEST_ASSERT_EQUAL_INT(2, s.taskCount);
  Snapshot fresh;
  read(R"({"detail": "oops"})", tasks_filter, [&](JsonDocument &d) { parse_tasks(d, fresh); });
  TEST_ASSERT_FALSE(fresh.tasksKnown);
}

static void test_tasks_counted_in_prints_or_grams()
{
  const char *json = R"({"maintenance_items": [
    {"id": 1, "interval_type": "hours", "hours_until_due": 30},
    {"id": 2, "interval_type": "prints", "hours_until_due": 0, "days_until_due": null, "count_until_due": 12.0},
    {"id": 3, "interval_type": "grams", "hours_until_due": 0, "days_until_due": null, "count_until_due": 850.5},
    {"id": 4, "interval_type": "days", "days_until_due": 1},
    {"id": 5, "interval_type": "prints", "hours_until_due": 0, "days_until_due": null},
    {"id": 6, "interval_type": "moons", "hours_until_due": 5, "count_until_due": 5},
    {"id": 7, "interval_type": "prints", "hours_until_due": 0, "count_until_due": -3, "is_due": true},
    {"id": 8, "interval_type": "grams", "hours_until_due": 0, "is_warning": true},
    {"id": 9, "hours_until_due": 60}
  ]})";
  Snapshot s;
  read(json, tasks_filter, [&](JsonDocument &d) { parse_tasks(d, s); });
  // Due, due soon, then roughly 24, 24, 30, 42.5 and 60 hours; those without a remainder last.
  const int order[] = {7, 8, 2, 4, 1, 3, 9, 5, 6};
  const char *words[] = {"Overdue by 3 prints", "Due soon", "Due in 12 prints", "Due in 1 day", "Due in 30 print hours",
                         "Due in 851 g of filament", "Due in 60 print hours", "Not due", "Not due"};
  TEST_ASSERT_EQUAL_INT(9, s.taskCount);
  for (int i = 0; i < 9; i++) {
    char out[48];
    TEST_ASSERT_EQUAL_INT(order[i], s.tasks[i].id);
    format_due(out, sizeof(out), s.tasks[i]);
    TEST_ASSERT_EQUAL_STRING(words[i], out);
  }
}

static void test_tasks_carry_what_their_screen_shows()
{
  const char *json = R"({"maintenance_items": [
    {"id": 1, "interval_type": "hours", "interval_hours": 50.0, "hours_until_due": -3, "hours_since_maintenance": 53, "days_since_maintenance": null, "last_performed_at": "2026-11-02T10:00:00", "is_due": true},
    {"id": 2, "interval_type": "days", "interval_hours": 90, "days_until_due": 78, "hours_since_maintenance": 400, "days_since_maintenance": 12, "last_performed_at": "2026-12-14T10:00:00"},
    {"id": 3, "interval_type": "prints", "interval_hours": 200, "count_until_due": 191, "hours_since_maintenance": 7, "count_since_maintenance": 9, "last_performed_at": "2026-12-14T10:00:00"},
    {"id": 4, "interval_type": "grams", "interval_hours": 20000, "count_until_due": 19360, "last_performed_at": null},
    {"id": 5, "interval_type": "moons", "interval_hours": 5, "hours_since_maintenance": 4}
  ]})";
  Snapshot s;
  read(json, tasks_filter, [&](JsonDocument &d) { parse_tasks(d, s); });
  const float interval[] = {50, 200, 20000, 90, 5}, since[] = {53, 9, -1, 12, -1};
  const int order[] = {1, 3, 4, 2, 5};
  const bool performed[] = {true, true, false, true, false};
  TEST_ASSERT_EQUAL_INT(5, s.taskCount);
  for (int i = 0; i < 5; i++) {
    TEST_ASSERT_EQUAL_INT(order[i], s.tasks[i].id);
    TEST_ASSERT_EQUAL_FLOAT(interval[i], s.tasks[i].interval);
    TEST_ASSERT_EQUAL_FLOAT(since[i], s.tasks[i].since);
    TEST_ASSERT_TRUE(performed[i] == s.tasks[i].performed);
    TEST_ASSERT_TRUE(s.tasks[i].unitKnown == (order[i] != 5));
  }
}

static void test_long_task_names_are_kept()
{
  const char *json = R"({"maintenance_items": [
    {"id": 1, "maintenance_type_name": "Replace HEPA and carbon filter", "hours_until_due": 1},
    {"id": 2, "maintenance_type_name": "Lubricate the linear rails, the lead screws and the idler pulleys", "hours_until_due": 2}
  ]})";
  Snapshot s;
  read(json, tasks_filter, [&](JsonDocument &d) { parse_tasks(d, s); });
  TEST_ASSERT_EQUAL_STRING("Replace HEPA and carbon filter", s.tasks[0].name);
  TEST_ASSERT_EQUAL_STRING("Lubricate the linear rails, the lead screws and", s.tasks[1].name); // 47 characters
}

static void test_tasks_close_together_keep_their_order()
{
  // Fractions of an hour apart, far out: a single float sort key used to lose these.
  const char *json = R"({"maintenance_items": [
    {"id": 1, "enabled": true, "interval_type": "hours", "hours_until_due": 900.1, "is_due": false, "is_warning": false},
    {"id": 2, "enabled": true, "interval_type": "hours", "hours_until_due": 900.05, "is_due": false, "is_warning": false}
  ]})";
  Snapshot s;
  read(json, tasks_filter, [&](JsonDocument &d) { parse_tasks(d, s); });
  TEST_ASSERT_EQUAL_INT(2, s.tasks[0].id);
  TEST_ASSERT_EQUAL_INT(1, s.tasks[1].id);
}

static void test_tasks_keep_the_most_urgent_when_too_many()
{
  // 20 tasks, due in 20 h down to 1 h: the 12 kept must be the 1..12 h ones, in order.
  std::string json = "{\"maintenance_items\":[";
  for (int i = 20; i >= 1; i--) {
    char item[160];
    snprintf(item, sizeof(item), "%s{\"id\":%d,\"maintenance_type_name\":\"T%d\",\"enabled\":true,"
             "\"interval_type\":\"hours\",\"hours_until_due\":%d,\"is_due\":false,\"is_warning\":false}",
             i == 20 ? "" : ",", i, i, i);
    json += item;
  }
  json += "]}";
  Snapshot s;
  read(json.c_str(), tasks_filter, [&](JsonDocument &d) { parse_tasks(d, s); });
  TEST_ASSERT_EQUAL_INT(MAX_TASKS, s.taskCount);
  for (int i = 0; i < MAX_TASKS; i++) TEST_ASSERT_EQUAL_INT(i + 1, s.tasks[i].id);
}

static void test_due_text()
{
  char out[40];
  Task t;
  t.level = 2;
  t.left = -3.2f;
  format_due(out, sizeof(out), t);
  TEST_ASSERT_EQUAL_STRING("Overdue by 3 print hours", out); // print hours, not hours on the clock
  t.left = -0.4f;
  format_due(out, sizeof(out), t);
  TEST_ASSERT_EQUAL_STRING("Due now", out);
  t.level = 1;
  t.left = 0.4f; // never "Due in 0"
  format_due(out, sizeof(out), t);
  TEST_ASSERT_EQUAL_STRING("Due now", out);
  t.left = 1.2f;
  format_due(out, sizeof(out), t);
  TEST_ASSERT_EQUAL_STRING("Due in 1 print hour", out);
  t.level = 0;
  t.left = 0.4f;
  format_due(out, sizeof(out), t);
  TEST_ASSERT_EQUAL_STRING("Due within the hour", out);
  t.unit = TaskUnit::Days;
  t.left = 1;
  format_due(out, sizeof(out), t);
  TEST_ASSERT_EQUAL_STRING("Due in 1 day", out);
  t.left = 21;
  format_due(out, sizeof(out), t);
  TEST_ASSERT_EQUAL_STRING("Due in 21 days", out);
  t.left = -412;
  format_due(out, sizeof(out), t);
  TEST_ASSERT_EQUAL_STRING("Overdue by 412 days", out);
  t.timed = false; // Bambuddy sent no time: never an empty line
  format_due(out, sizeof(out), t);
  TEST_ASSERT_EQUAL_STRING("Not due", out);
}

static void expect_due(TaskUnit unit, int level, float left, const char *words)
{
  char out[48];
  Task t;
  t.unit = unit;
  t.level = (uint8_t)level;
  t.left = left;
  format_due(out, sizeof(out), t);
  TEST_ASSERT_EQUAL_STRING(words, out);
}

static void test_due_text_in_prints_and_grams()
{
  expect_due(TaskUnit::Prints, 0, 12, "Due in 12 prints");
  expect_due(TaskUnit::Prints, 1, 1, "Due in 1 print");
  expect_due(TaskUnit::Prints, 0, 0.4f, "Due in 1 print"); // not due yet, and never "Due in 0"
  expect_due(TaskUnit::Prints, 2, -3, "Overdue by 3 prints");
  expect_due(TaskUnit::Prints, 2, -1, "Overdue by 1 print");
  expect_due(TaskUnit::Prints, 2, 0, "Due now");
  expect_due(TaskUnit::Prints, 0, 0, "Due now");
  expect_due(TaskUnit::Prints, 2, -0.6f, "Due now");
  expect_due(TaskUnit::Grams, 0, 850, "Due in 850 g of filament");
  expect_due(TaskUnit::Grams, 2, -120, "Overdue by 120 g of filament");
  expect_due(TaskUnit::Grams, 2, 0, "Due now");
  expect_due(TaskUnit::Grams, 2, -0.4f, "Due now");
  expect_due(TaskUnit::Grams, 0, 999.4f, "Due in 999 g of filament");
  expect_due(TaskUnit::Grams, 0, 999.6f, "Due in 1.0 kg of filament");
  expect_due(TaskUnit::Grams, 0, 1500, "Due in 1.5 kg of filament");
  expect_due(TaskUnit::Grams, 0, 1960, "Due in 2.0 kg of filament");
  expect_due(TaskUnit::Grams, 2, -12340, "Overdue by 12.3 kg of filament");
  expect_due(TaskUnit::Hours, 2, -1, "Overdue by 1 print hour");
  expect_due(TaskUnit::Hours, 2, 0, "Due now");
  expect_due(TaskUnit::Days, 0, 0.4f, "Due today");
  expect_due(TaskUnit::Days, 2, -1, "Overdue by 1 day");
}

static Task done_task(TaskUnit unit, float interval, float since)
{
  Task t;
  t.unit = unit;
  t.interval = interval;
  t.since = since;
  t.left = interval - since;
  t.performed = true;
  return t;
}

static void expect_facts(const Task &t, const char *last, const char *repeats, int percent)
{
  char out[48];
  format_last_done(out, sizeof(out), t);
  TEST_ASSERT_EQUAL_STRING(last, out);
  format_interval(out, sizeof(out), t);
  TEST_ASSERT_EQUAL_STRING(repeats, out);
  TEST_ASSERT_EQUAL_INT(percent, task_progress(t));
}

static void test_last_done_and_interval_text()
{
  expect_facts(done_task(TaskUnit::Hours, 50, 53), "53 print hours ago", "50 print hours", 100);
  expect_facts(done_task(TaskUnit::Hours, 1, 1), "1 print hour ago", "1 print hour", 100);
  expect_facts(done_task(TaskUnit::Hours, 50, 0.3f), "Under 1 print hour ago", "50 print hours", 0);
  expect_facts(done_task(TaskUnit::Days, 90, 12), "12 days ago", "90 days", 13);
  expect_facts(done_task(TaskUnit::Days, 1, 1.2f), "1 day ago", "1 day", 100);
  expect_facts(done_task(TaskUnit::Days, 90, 0.8f), "Under 1 day ago", "90 days", 0);
  expect_facts(done_task(TaskUnit::Prints, 20, 9), "9 prints ago", "20 prints", 45);
  expect_facts(done_task(TaskUnit::Prints, 1, 1), "1 print ago", "1 print", 100);
  expect_facts(done_task(TaskUnit::Grams, 1500, 640), "640 g ago", "1.5 kg of filament", 42);
  expect_facts(done_task(TaskUnit::Grams, 800, 1200), "1.2 kg ago", "800 g of filament", 100);
  for (TaskUnit unit : {TaskUnit::Hours, TaskUnit::Days, TaskUnit::Prints, TaskUnit::Grams}) {
    char out[48];
    format_last_done(out, sizeof(out), done_task(unit, 500, 0));
    TEST_ASSERT_EQUAL_STRING("Just now", out);
  }
}

static void test_last_done_and_interval_when_not_known()
{
  Task t = done_task(TaskUnit::Hours, 50, 53);
  t.performed = false; // counted from when the printer was added: due, but never done
  expect_facts(t, "Not recorded", "50 print hours", 100);

  expect_facts(done_task(TaskUnit::Days, 0, 12), "12 days ago", "Not set", -1);

  t = done_task(TaskUnit::Prints, 20, 9);
  t.since = -1; // an older server: worked out from the interval and what is left
  expect_facts(t, "9 prints ago", "20 prints", 45);
  t.left = 25; // more left than there is
  expect_facts(t, "Just now", "20 prints", 0);
  t.timed = false;
  expect_facts(t, "Not recorded", "20 prints", -1);

  t = done_task(TaskUnit::Hours, 50, 10);
  t.unitKnown = false;
  expect_facts(t, "Not recorded", "Not set", -1);
}

static void test_open_task_is_followed_by_id()
{
  Snapshot s;
  s.tasksKnown = true;
  s.taskCount = 3;
  for (int i = 0; i < 3; i++) {
    s.tasks[i] = done_task(TaskUnit::Hours, 100, 95 - 10 * i);
    s.tasks[i].id = 7 + i;
  }
  Task open = s.tasks[0];
  std::swap(s.tasks[0], s.tasks[2]); // done, and so last
  s.tasks[2].since = 0;
  TEST_ASSERT_TRUE(task_refresh(open, s));
  TEST_ASSERT_EQUAL_INT(7, open.id);
  TEST_ASSERT_EQUAL_FLOAT(0, open.since);

  s.tasksKnown = false; // a read that failed says nothing about the task
  s.taskCount = 0;
  TEST_ASSERT_TRUE(task_refresh(open, s));
  TEST_ASSERT_EQUAL_INT(7, open.id);

  s.tasksKnown = true;
  s.taskCount = 2; // without it
  TEST_ASSERT_FALSE(task_refresh(open, s));
}

static void test_task_counts()
{
  Snapshot s;
  char out[80];
  auto expect = [&](int due, int soon, const char *words) {
    s.tasksDue = due;
    s.tasksWarn = soon;
    format_task_counts(out, sizeof(out), s);
    TEST_ASSERT_EQUAL_STRING(words, out);
  };
  strcpy(s.name, "X1C");
  s.tasksKnown = true;
  s.taskCount = 5;
  expect(1, 2, "X1C \xC2\xB7 1 due \xC2\xB7 2 due soon");
  expect(3, 0, "X1C \xC2\xB7 3 due");
  expect(0, 1, "X1C \xC2\xB7 1 due soon");
  expect(0, 0, "X1C \xC2\xB7 Nothing due");
  s.taskCount = 0;
  expect(0, 0, "X1C"); // no tasks: the box below says so
  s.tasksKnown = false;
  expect(0, 0, "X1C");
  s.tasksKnown = true;
  s.taskCount = 5;
  s.name[0] = 0; // no name read: no separator in front
  expect(1, 0, "1 due");
}

void run_maintenance_tests()
{
  RUN_TEST(test_tasks_sorted_by_urgency);
  RUN_TEST(test_tasks_without_a_time_go_last);
  RUN_TEST(test_tasks_counted_in_prints_or_grams);
  RUN_TEST(test_tasks_carry_what_their_screen_shows);
  RUN_TEST(test_long_task_names_are_kept);
  RUN_TEST(test_tasks_close_together_keep_their_order);
  RUN_TEST(test_tasks_keep_the_most_urgent_when_too_many);
  RUN_TEST(test_due_text);
  RUN_TEST(test_due_text_in_prints_and_grams);
  RUN_TEST(test_last_done_and_interval_text);
  RUN_TEST(test_last_done_and_interval_when_not_known);
  RUN_TEST(test_open_task_is_followed_by_id);
  RUN_TEST(test_task_counts);
}

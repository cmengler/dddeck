#include "features/maintenance/maintenance_text.h"

#include <cstdio>

// "3 print hours", "1 day", "640 g", "1.5 kg". Print hours and calendar days are different
// clocks, so it says which.
static void format_amount(char *out, size_t size, TaskUnit unit, int n)
{
  switch (unit) {
  case TaskUnit::Hours:  snprintf(out, size, "%d print hour%s", n, n == 1 ? "" : "s"); break;
  case TaskUnit::Days:   snprintf(out, size, "%d day%s", n, n == 1 ? "" : "s"); break;
  case TaskUnit::Prints: snprintf(out, size, "%d print%s", n, n == 1 ? "" : "s"); break;
  case TaskUnit::Grams:
    if (n < 1000) snprintf(out, size, "%d g", n);
    else snprintf(out, size, "%d.%d kg", (n + 50) / 1000, (n + 50) % 1000 / 100);
    break;
  }
}

static const char *of_filament(TaskUnit unit) { return unit == TaskUnit::Grams ? " of filament" : ""; }

void format_due(char *out, size_t size, const Task &t)
{
  if (!t.timed) {
    snprintf(out, size, "%s", t.level == 2 ? "Due now" : t.level == 1 ? "Due soon" : "Not due");
    return;
  }
  const float a = t.left < 0 ? -t.left : t.left;
  int n = (int)(a + 0.5f);
  const bool now = t.level > 0 || t.left <= 0;
  const bool counted = t.unit == TaskUnit::Prints || t.unit == TaskUnit::Grams;
  if (a < 1 || n == 0) {
    if (now || !counted) {
      snprintf(out, size, "%s", now ? "Due now" : t.unit == TaskUnit::Days ? "Due today" : "Due within the hour");
      return;
    }
    n = 1; // the last print or gram has begun
  }
  char amount[40];
  format_amount(amount, sizeof(amount), t.unit, n);
  snprintf(out, size, "%s %s%s", t.left < 0 ? "Overdue by" : "Due in", amount, of_filament(t.unit));
}

// How much has gone since the task was done, in its unit; -1 when that can't be told.
static float task_since(const Task &t)
{
  if (!t.unitKnown) return -1;
  if (t.since >= 0) return t.since;
  if (t.interval <= 0 || !t.timed) return -1;
  const float since = t.interval - t.left; // an older Bambuddy leaves it to be worked out
  return since > 0 ? since : 0;
}

void format_last_done(char *out, size_t size, const Task &t)
{
  const float since = task_since(t);
  if (!t.performed || since < 0) {
    snprintf(out, size, "Not recorded");
    return;
  }
  const bool counted = t.unit == TaskUnit::Prints || t.unit == TaskUnit::Grams;
  int n = (int)(since + 0.5f);
  if (since < 0.05f || (counted && n == 0)) {
    snprintf(out, size, "Just now");
    return;
  }
  if (n == 0) n = 1;
  char amount[40];
  format_amount(amount, sizeof(amount), t.unit, n);
  // Most of a day is not "just now", nor a day yet.
  snprintf(out, size, "%s%s ago", since < 1 && !counted ? "Under " : "", amount);
}

void format_interval(char *out, size_t size, const Task &t)
{
  if (!t.unitKnown || t.interval <= 0) {
    snprintf(out, size, "Not set");
    return;
  }
  const int n = (int)(t.interval + 0.5f);
  char amount[40];
  format_amount(amount, sizeof(amount), t.unit, n > 0 ? n : 1);
  snprintf(out, size, "%s%s", amount, of_filament(t.unit));
}

int task_progress(const Task &t)
{
  const float since = task_since(t);
  if (since < 0 || t.interval <= 0) return -1;
  return since >= t.interval ? 100 : (int)(since * 100 / t.interval);
}

bool task_refresh(Task &t, const Snapshot &s)
{
  if (!s.tasksKnown) return true;
  for (int i = 0; i < s.taskCount; i++)
    if (s.tasks[i].id == t.id) {
      t = s.tasks[i];
      return true;
    }
  return false;
}

void format_task_counts(char *out, size_t size, const Snapshot &s)
{
  const char *dot = " \xC2\xB7 ";
  int n = snprintf(out, size, "%s", s.name);
  if (!s.tasksKnown || s.taskCount == 0) return;
  auto add = [&](const char *text) {
    if (n < (int)size) n += snprintf(out + n, size - n, "%s%s", n ? dot : "", text);
  };
  char part[24];
  snprintf(part, sizeof(part), "%d due", s.tasksDue);
  if (s.tasksDue) add(part);
  snprintf(part, sizeof(part), "%d due soon", s.tasksWarn);
  if (s.tasksWarn) add(part);
  if (!s.tasksDue && !s.tasksWarn) add("Nothing due");
}

// What the maintenance screens say about a task. No LVGL in here, so the unit tests cover it.
#pragma once
#include <cstddef>
#include "bambuddy/model.h"

void format_due(char *out, size_t size, const Task &t);       // "Due in 8 print hours", "Overdue by 3 days"
void format_last_done(char *out, size_t size, const Task &t); // "53 print hours ago", "Just now", "Not recorded"
void format_interval(char *out, size_t size, const Task &t);  // "90 days", "Not set"
int task_progress(const Task &t); // how much of its interval has gone, 0 to 100; -1 when that can't be told
// Brings `t` up to date from `s`, by its id. False when Bambuddy no longer has it; a list that
// could not be read leaves it as it was.
bool task_refresh(Task &t, const Snapshot &s);
void format_task_counts(char *out, size_t size, const Snapshot &s); // "X1C · 1 due · 2 due soon"

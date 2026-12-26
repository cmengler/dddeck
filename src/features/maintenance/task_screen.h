// One maintenance task on a screen of its own, in front of the list (maintenance_screen.cpp), which owns
// when it is drawn and taken away.
#pragma once
#include "ui/ui_internal.h"

// How urgent a task is, as the list and its own screen both show it.
struct TaskLook {
  const lv_image_dsc_t *icon, *bigIcon;
  uint32_t ring, ground, ink;
};
const TaskLook &task_look(const Task &t);

void task_open(const Task &t);
void task_close(); // the list again on the next draw; the screen itself goes with task_drop
// The open task as Bambuddy has it now. False when none is open, or it is gone from Bambuddy.
bool task_follow(const Snapshot &s);
void task_draw(const Snapshot &s);
void task_drop(bool now); // `now` as in tasks_drop

void tasks_touched(); // maintenance_screen.cpp: puts off the idle timeout, and redraws

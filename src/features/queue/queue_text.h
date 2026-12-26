// What the Queue screen and Home's Queue card say and offer. No LVGL in here, as in status_view.h.
#pragma once
#include <cstddef>
#include "bambuddy/model.h"

static const int QUEUE_ROWS = 4; // on a page; printer_window() turns them, as in the printer list

// The state in a word or two: "Printing 42%", "Next", "Waiting", "Staged", "In 3h 12m".
void queue_pill(char *out, size_t size, const QueueItem &q, const Roster &r);
// Where it prints: "dundeez01", "Any P1S". `full` adds the model to a printer's name.
void queue_where(char *out, size_t size, const QueueItem &q, bool full);
void queue_row_line(char *out, size_t size, const QueueItem &q); // "Any P1S · 48m"
void queue_note(char *out, size_t size, const QueueItem &q);     // what the job is waiting for
void queue_counts(char *out, size_t size, const QueueInfo &i);   // "7 jobs · 1 staged · 1 scheduled"
void queue_hint(char *out, size_t size, const QueueInfo &i);     // Home's card: "7 jobs waiting"
void queue_problem(char *out, size_t size, const QueueInfo &i);  // why there is no list to show

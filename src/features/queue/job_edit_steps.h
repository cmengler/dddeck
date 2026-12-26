// The steps of editing a queued job, and what their screens say. No LVGL in here, as in status_view.h.
#pragma once
#include <cstddef>
#include "bambuddy/job_edit.h"

static const int JOB_TILES = 4;     // printers or slots on a page
static const int JOB_FILAMENT_ROWS = 3;

enum class JobStep : uint8_t { Target, Printer, Filament, Slot, When, Schedule, Review, Saved };

JobStep job_next(JobStep s, const JobDraft &d);
JobStep job_prev(JobStep s, const JobDraft &d);
int job_dot(JobStep s); // which of the five dots at the top; -1 for none
bool job_can_go_on(JobStep s, const JobDraft &d, const JobTrays &t);

enum class Stepper : uint8_t { Days, Hours, Minutes };
void draft_step(JobDraft &d, Stepper which, int direction);

// The worst thing about the slots as chosen. Unread: they can't be told.
enum class SlotTrouble : uint8_t { None, Colour, Missing, Unread };
SlotTrouble slot_trouble(const JobDraft &d, const JobDetail &j, const JobTrays &t);

void job_amount(char *out, size_t size, const JobDetail &j); // "3 filaments · 52 g · $0.74"
void job_cost(char *out, size_t size, const JobDetail &j);   // "$0.74"; empty when unknown
void job_in(char *out, size_t size, int seconds);            // "1 day 2h 05m"
// When it will start, for the last screens: "Top of the queue", "Keeps its place", "In 3h 15m".
void job_when(char *out, size_t size, const JobDraft &d, const JobDetail &j, uint32_t now);
void job_slot(char *out, size_t size, const JobTray &t);     // "A4 · Bambu Lab Black"
void job_problem(char *out, size_t size, const JobStore &st); // why the job can't be edited here; empty when it can

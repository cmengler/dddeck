// Talks to Bambuddy on a background task: polls one printer's status and queue,
// and sends the few commands the panel offers. The UI only ever reads a Snapshot.
#pragma once
#include "bambuddy/model.h"

bool bambuddy_begin(); // starts the background task; call once, after WiFi is set up
// Queues a command and returns at once. False when the queue is full.
bool bambuddy_send(Command c, int arg = 0, int arg2 = 0, CommandTarget target = {}, uint32_t request = 0);
void bambuddy_snapshot(Snapshot &out);
void bambuddy_roster(Roster &out);
// Home, the printer list or the Queue screen: poll every printer's short status, and not the open
// printer. `queue`: the whole queue too.
void bambuddy_watch_fleet(bool queue);
void bambuddy_queue_info(QueueInfo &out);
int bambuddy_queue(int offset, QueueItem *out, int max); // returns how many it gave
bool bambuddy_queue_job(int id, QueueView &out);         // false when it has left the queue
// The job being edited, as last read; `id` in it says which was asked for. `seq` alone is cheap.
struct JobStore;
struct JobDraft;
uint32_t bambuddy_job_seq();
void bambuddy_job(JobStore &out);
void bambuddy_job_changes(const JobDraft &draft, uint32_t identity); // then send Command::QueueEdit
// Manage this printer. The task drops the previous printer's snapshot before it polls.
void bambuddy_select(int printerId);

// The spool list is too big to hand around whole: the background task keeps it, and the
// screen asks for the few rows it is showing. Send Command::LoadSpools to have it read.
// Up to `max` spools of `material` (empty: all) and `colour` (or ANY_COLOUR), starting at the `offset`-th such. Returns how
// many it gave; `total` is how many there are, `state` how the reading stands.
int bambuddy_spools(const char *material, int colour, int offset, Spool *out, int max, int &total, SpoolState &state);
int bambuddy_spools_numbered(int number, int offset, Spool *out, int max, int &total); // as spools_numbered
SpoolState bambuddy_spool_state();
int bambuddy_spool_materials(SpoolMaterial *out, int max); // the most common first
int bambuddy_spool_colours(const char *material, int out[SPOOL_COLOURS]); // how many of each; returns the sum
bool bambuddy_spool(int id, Spool &out); // one retained spool, by Bambuddy id

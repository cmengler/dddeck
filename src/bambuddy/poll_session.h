// Which of Bambuddy's records are read in each round: the whole fleet for Home, the printer list,
// the queue and Assign, or the one printer that was opened. The panel's background task and the
// simulator's live mode both run this.
#pragma once
#include "bambuddy/poller.h"
#include "bambuddy/print_queue.h"

struct PollSession {
  Poller poller;
  Roster roster;
  bool fleet = false;
  bool wholeQueue = true; // with the fleet; Home, the first screen, counts the jobs
  uint32_t namesAt = 0;   // when the printer list was last read
};

// From now on the fleet, and with `queue` every printer's jobs.
void session_watch_fleet(PollSession &p, bool queue);
// From now on this printer. When it is another one, `s` starts empty: the previous printer's job
// must not flash under the new one's name. True then. An id of 0 only leaves the fleet.
bool session_select(PollSession &p, Snapshot &s, int printerId);
// Reads the printer list, and with `withStatus` what each one is doing. The first attempt counts
// as one even when it fails; a later failure leaves the list as it was.
void session_read_roster(PollSession &p, FetchFn fetch, void *ctx, bool withStatus);
// One round. `queueRead` is called as soon as the queue has been read, before the printers, which
// can take a while. `listed`: the printer list has just been read.
void session_poll(PollSession &p, Snapshot &s, QueueStore &q, FetchFn fetch, void *ctx, const uint32_t &serverNow,
                  void (*queueRead)(), bool listed);

#include "bambuddy/poll_session.h"

#include <Arduino.h>

void session_watch_fleet(PollSession &p, bool queue)
{
  p.fleet = true;
  p.wholeQueue = queue;
}

static void reset_printer(Poller &p, Snapshot &s, int id)
{
  const uint32_t toastSeq = s.toastSeq;
  s = Snapshot();
  s.toastSeq = toastSeq;
  s.printerId = id;
  p.printerId = id;
  p.tasksStale = p.settingsStale = p.assignedStale = true;
  p.tasksPolledAt = p.settingsPolledAt = p.assignedPolledAt = 0;
  p.misses = 0;
  p.workedOnId = 0;
  p.answeredAt = 0;
  p.refusedArchive = p.refusedRun = 0;
}

bool session_select(PollSession &p, Snapshot &s, int printerId)
{
  p.fleet = false;
  if (printerId <= 0 || printerId == p.poller.printerId) return false;
  reset_printer(p.poller, s, printerId);
  return true;
}

void session_read_roster(PollSession &p, FetchFn fetch, void *ctx, bool withStatus)
{
  const bool first = !p.roster.attempted;
  const bool ok = poll_roster(p.roster, fetch, ctx, withStatus);
  if (ok || first) {
    p.roster.attempted = true;
    p.roster.seq++;
  }
  // A failed refresh waits out the minute too, or a silent server would be asked on every pass.
  if (ok || !withStatus) p.namesAt = millis();
}

void session_poll(PollSession &p, Snapshot &s, QueueStore &q, FetchFn fetch, void *ctx, const uint32_t &serverNow,
                  void (*queueRead)(), bool listed)
{
  if (p.fleet) {
    if (p.wholeQueue) {
      poll_queue(q, fetch, ctx, serverNow);
      if (queueRead) queueRead();
    }
    if (!listed) session_read_roster(p, fetch, ctx, true);
    return;
  }
  poll_once(p.poller, s, fetch, ctx);
  if (millis() - p.namesAt >= ROSTER_NAMES_MS) session_read_roster(p, fetch, ctx, false);
}

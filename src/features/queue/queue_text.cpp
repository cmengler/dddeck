#include "features/queue/queue_text.h"
#include "bambuddy/api.h"
#include "features/status/status_view.h"

#include <cstdio>

#define DOT " \xC2\xB7 "

// "3h 12m", or whole days once hours would be a sum to do in the head.
static void until(char *out, size_t size, int seconds)
{
  int minutes = seconds / 60 + (seconds % 60 != 0);
  if (minutes >= 48 * 60) snprintf(out, size, "%d days", minutes / (24 * 60));
  else format_duration(out, size, minutes);
}

void queue_pill(char *out, size_t size, const QueueItem &q, const Roster &r)
{
  char in[16];
  switch (q.kind) {
  case QueueKind::Printing:
    // Until the printer has taken the job up, its progress is still the last print's.
    for (int i = 0; i < r.count; i++) {
      const PrinterCard &c = r.printers[i];
      if (c.id != q.printerId || (c.pill != PrinterPill::Printing && c.pill != PrinterPill::Paused)) continue;
      snprintf(out, size, "Printing %d%%", (int)c.progress);
      return;
    }
    snprintf(out, size, "Printing");
    return;
  case QueueKind::Next:    snprintf(out, size, "Next"); return;
  case QueueKind::Waiting: snprintf(out, size, "Waiting"); return;
  case QueueKind::Staged:  snprintf(out, size, "Staged"); return;
  case QueueKind::Scheduled:
    if (q.startsIn < 0) {
      snprintf(out, size, "Scheduled");
      return;
    }
    until(in, sizeof(in), q.startsIn);
    snprintf(out, size, "In %s", in);
    return;
  }
}

void queue_where(char *out, size_t size, const QueueItem &q, bool full)
{
  if (q.anyModel) snprintf(out, size, "Any %s", q.model);
  else if (q.printerId <= 0) snprintf(out, size, "No printer chosen");
  else {
    const char *name = q.printer[0] ? q.printer : "Printer";
    if (full && q.model[0]) snprintf(out, size, "%s" DOT "%s", name, q.model);
    else snprintf(out, size, "%s", name);
  }
}

void queue_row_line(char *out, size_t size, const QueueItem &q)
{
  char where[40], dur[16];
  queue_where(where, sizeof(where), q, false);
  format_duration(dur, sizeof(dur), q.seconds / 60);
  if (q.seconds > 0) snprintf(out, size, "%s" DOT "%s", where, dur);
  else snprintf(out, size, "%s", where);
}

void queue_note(char *out, size_t size, const QueueItem &q)
{
  char in[16];
  switch (q.kind) {
  case QueueKind::Printing: snprintf(out, size, "Printing now. Stop it from the printer's own page."); return;
  case QueueKind::Staged:
    if (q.why[0]) snprintf(out, size, "%s", q.why);
    else if (q.filamentShort) snprintf(out, size, "Held: not enough filament loaded.");
    else snprintf(out, size, "Staged jobs wait until you start them.");
    return;
  case QueueKind::Scheduled:
    if (q.startsIn < 0) {
      snprintf(out, size, "Waiting for its scheduled time.");
      return;
    }
    until(in, sizeof(in), q.startsIn);
    snprintf(out, size, "Scheduled to start in %s.", in);
    return;
  case QueueKind::Next:
  case QueueKind::Waiting:
    if (q.why[0]) snprintf(out, size, "%s", q.why);
    else if (q.anyModel) snprintf(out, size, "Waiting for any %s to be idle.", q.model);
    else if (q.printerId > 0) snprintf(out, size, "Waiting for %s to be idle.", q.printer[0] ? q.printer : "its printer");
    else snprintf(out, size, "Choose a printer for it in Bambuddy.");
    return;
  }
}

void queue_counts(char *out, size_t size, const QueueInfo &i)
{
  if (i.state != QueueState::Ready) {
    snprintf(out, size, "%s", i.state == QueueState::None ? "Asking Bambuddy..." : "Not available");
    return;
  }
  if (i.total == 0) {
    snprintf(out, size, "Nothing waiting");
    return;
  }
  int n = snprintf(out, size, "%d job%s", i.total, i.total == 1 ? "" : "s");
  if (i.staged && n < (int)size) n += snprintf(out + n, size - n, DOT "%d staged", i.staged);
  if (i.scheduled && n < (int)size) snprintf(out + n, size - n, DOT "%d scheduled", i.scheduled);
}

void queue_hint(char *out, size_t size, const QueueInfo &i)
{
  if (i.state == QueueState::None) snprintf(out, size, "Asking Bambuddy...");
  else if (i.state == QueueState::Failed) snprintf(out, size, "Not available");
  else if (i.pending == 0) snprintf(out, size, "Empty");
  else snprintf(out, size, "%d job%s waiting", i.pending, i.pending == 1 ? "" : "s");
}

void queue_problem(char *out, size_t size, const QueueInfo &i)
{
  if (i.state == QueueState::None) snprintf(out, size, "Reading the queue...");
  else if (i.code == 401) snprintf(out, size, "Bambuddy refused the API key.");
  else if (i.code == 403) snprintf(out, size, "The API key may not read the queue.");
  else if (i.code == ERR_NO_MEMORY) snprintf(out, size, "The queue is too long for this panel.");
  else if (i.code == ERR_NO_WIFI) snprintf(out, size, "WiFi is down. Retrying...");
  else if (i.code == ERR_HTTPS) snprintf(out, size, "Use an http:// address; https isn't supported.");
  else snprintf(out, size, "Bambuddy didn't send the queue. Retrying...");
}

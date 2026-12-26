#include "features/queue/job_edit_steps.h"
#include "bambuddy/api.h"
#include "features/status/status_view.h"

#include <cstdio>
#include <cstring>

#define DOT " \xC2\xB7 "

JobStep job_next(JobStep s, const JobDraft &d)
{
  switch (s) {
  case JobStep::Target:   return d.any ? JobStep::Filament : JobStep::Printer;
  case JobStep::Printer:
  case JobStep::Slot:     return JobStep::Filament;
  case JobStep::Filament: return JobStep::When;
  case JobStep::When:     return d.when == JobWhen::Later ? JobStep::Schedule : JobStep::Review;
  case JobStep::Schedule: return JobStep::Review;
  case JobStep::Review:
  case JobStep::Saved:    return JobStep::Saved;
  }
  return s;
}

JobStep job_prev(JobStep s, const JobDraft &d)
{
  switch (s) {
  case JobStep::Target:
  case JobStep::Printer:  return JobStep::Target;
  case JobStep::Filament: return d.any ? JobStep::Target : JobStep::Printer;
  case JobStep::Slot:
  case JobStep::When:     return JobStep::Filament;
  case JobStep::Schedule: return JobStep::When;
  case JobStep::Review:   return d.when == JobWhen::Later ? JobStep::Schedule : JobStep::When;
  case JobStep::Saved:    return s;
  }
  return s;
}

int job_dot(JobStep s)
{
  switch (s) {
  case JobStep::Target:   return 0;
  case JobStep::Printer:  return 1;
  case JobStep::When:
  case JobStep::Schedule: return 3;
  case JobStep::Review:   return 4;
  default:                return -1;
  }
}

bool job_can_go_on(JobStep s, const JobDraft &d, const JobTrays &t)
{
  if (s == JobStep::Printer) return d.any || d.printerId > 0;
  // Not while the slots are still being read. When they can't be, Bambuddy matches them itself.
  if (s == JobStep::Filament) return d.any || (t.printerId == d.printerId && t.state != QueueState::None);
  if (s == JobStep::Schedule) return !d.timeSet || draft_delay(d) > 0;
  return true;
}

void draft_step(JobDraft &d, Stepper which, int direction)
{
  static const int DAYS = 31;
  d.timeSet = true;
  if (which == Stepper::Days) d.days = (d.days + direction + DAYS) % DAYS;
  if (which == Stepper::Hours) d.hours = (d.hours + direction + 24) % 24;
  if (which == Stepper::Minutes) d.minutes = (d.minutes / 5 + direction + 12) % 12 * 5;
}

SlotTrouble slot_trouble(const JobDraft &d, const JobDetail &j, const JobTrays &t)
{
  if (d.any || !j.filamentsKnown) return SlotTrouble::None;
  if (t.state != QueueState::Ready || t.printerId != d.printerId) return SlotTrouble::Unread;
  SlotTrouble worst = SlotTrouble::None;
  for (int i = 0; i < j.filamentCount; i++) {
    const JobTray *tray = tray_by_id(t, d.tray[i]);
    if (!tray || !tray_fits(j.filaments[i], *tray, false)) return SlotTrouble::Missing;
    if (!tray_matches(j.filaments[i], *tray) || !tray_fits(j.filaments[i], *tray, d.exact[i])) worst = SlotTrouble::Colour;
  }
  return worst;
}

void job_cost(char *out, size_t size, const JobDetail &j)
{
  const char *c = j.currency;
  if (j.cost < 0) out[0] = 0;
  else if (!strcmp(c, "USD") || !strcmp(c, "AUD") || !strcmp(c, "CAD") || !strcmp(c, "NZD")) snprintf(out, size, "$%.2f", (double)j.cost);
  else snprintf(out, size, "%.2f%s%s", (double)j.cost, *c ? " " : "", c);
}

void job_amount(char *out, size_t size, const JobDetail &j)
{
  char cost[24];
  int n = 0;
  out[0] = 0;
  auto add = [&](const char *text) {
    if (*text && n < (int)size) n += snprintf(out + n, size - (size_t)n, "%s%s", n ? DOT : "", text);
  };
  char part[32] = "";
  if (j.filamentsKnown) snprintf(part, sizeof(part), "%d filament%s", j.filamentCount, j.filamentCount == 1 ? "" : "s");
  add(part);
  part[0] = 0;
  if (j.grams > 0) snprintf(part, sizeof(part), "%.0f g", (double)(j.grams < 1 ? 1 : j.grams));
  add(part);
  job_cost(cost, sizeof(cost), j);
  add(cost);
}

void job_in(char *out, size_t size, int seconds)
{
  const int minutes = seconds / 60 + (seconds % 60 != 0), days = minutes / (24 * 60);
  char rest[16];
  format_duration(rest, sizeof(rest), minutes % (24 * 60));
  if (days == 0) snprintf(out, size, "%s", rest);
  else if (minutes % (24 * 60) == 0) snprintf(out, size, "%d day%s", days, days == 1 ? "" : "s");
  else snprintf(out, size, "%d day%s %s", days, days == 1 ? "" : "s", rest);
}

void job_when(char *out, size_t size, const JobDraft &d, const JobDetail &j, uint32_t now)
{
  char in[24];
  switch (d.when) {
  case JobWhen::Top:   snprintf(out, size, "Top of the queue"); return;
  case JobWhen::Place: snprintf(out, size, j.staged ? "Keeps its place, staged" : "Keeps its place"); return;
  case JobWhen::Later:
    if (!d.timeSet && (!now || j.startsAt <= now)) {
      snprintf(out, size, "Keeps its time");
      return;
    }
    job_in(in, sizeof(in), d.timeSet ? draft_delay(d) : (int)(j.startsAt - now));
    snprintf(out, size, "In %s", in);
    return;
  }
}

void job_slot(char *out, size_t size, const JobTray &t)
{
  char slot[12];
  format_slot(slot, sizeof(slot), t.slot);
  snprintf(out, size, "%s" DOT "%s", slot, t.name[0] ? t.name : t.slot.type);
}

void job_problem(char *out, size_t size, const JobStore &st)
{
  out[0] = 0;
  if (st.state == QueueState::Ready) {
    if (st.job.alternatives) snprintf(out, size, "This job has several files to choose from. Edit it in Bambuddy.");
  } else if (st.state == QueueState::None) snprintf(out, size, "Reading the job...");
  else if (st.code == ERR_STALE) snprintf(out, size, "The job has started or left the queue.");
  else if (st.code == 401) snprintf(out, size, "Bambuddy refused the API key.");
  else if (st.code == 403) snprintf(out, size, "The API key may not read this job.");
  else snprintf(out, size, "Bambuddy didn't send the job. Go back and try again.");
}

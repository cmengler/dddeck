#include "features/status/status_view.h"
#include "bambuddy/api.h"
#include "bambuddy/command_rules.h"
#include "bambuddy/printer_state.h"
#include "ui/format.h"
#include "ui/button_kind.h"

#include <cstdio>

bool next_starts_by_itself(const Snapshot &s) { return s.nextId != 0 && s.nextAssigned && !s.nextManual && !s.nextWhy[0]; }

bool panel_buttons_locked(const Snapshot &s) { return link_lost(s); }

PanelView resolveView(const Snapshot &s, const ViewOptions &o)
{
  if (!s.reachable) {
    if (settings_are_wrong(s.httpCode)) return PanelView::CheckSettings;
    if (!link_lost(s)) return PanelView::Offline;
  }
  if (s.connected && printer_is(s, "PAUSE")) return link_lost(s) ? PanelView::PausedNoAnswer : PanelView::Paused;
  if (s.connected && preparing(s)) return PanelView::Heating;
  if (s.connected && printer_is(s, "RUNNING")) return s.errorCount > 0 ? PanelView::PrintingError : PanelView::Printing;
  if (s.connected && s.sending) return PanelView::Starting;
  bool skipped = s.archiveId == o.skippedArchive && s.runId == o.skippedRun;
  if (s.verdictPending && !skipped) return PanelView::Verdict;
  if (s.awaitingPlateClear && s.requirePlateClear)
    return printer_is(s, "FAILED") ? PanelView::PlateFailed : PanelView::PlateFinished;
  if (!s.connected) return PanelView::PrinterOffline;
  if (s.errorCount > 0) return PanelView::Error;
  if (printer_idle(s) && s.nextId != 0 && s.nextManual && s.nextAssigned &&
      (!s.awaitingPlateClear || s.settingsKnown)) return PanelView::Ready;
  if (printer_idle(s) && s.held > 0) return PanelView::QueueHeld;
  return PanelView::Idle;
}

int pick_panel_actions(PanelView v, const Snapshot &s, Action out[MAX_ACTIONS])
{
  int n = 0;
  auto add = [&](Action a) {
    if (n < MAX_ACTIONS) out[n++] = a;
  };
  const Action stop = {"Stop", "Stopping...", Command::Stop, true, Kind::Stop, Icon::Stop, 0, 0};
  auto resumeQueue = [&](bool main) {
    return Action{"Resume queue", "Resuming...", Command::ResumeQueue, true,
                  main ? Kind::Neutral : Kind::Quiet, Icon::None, 0, 0};
  };

  switch (v) {
  case PanelView::Heating:
  case PanelView::Printing:
  case PanelView::PrintingError:
    add({"Pause", "Pausing...", Command::Pause, false, Kind::Neutral, Icon::Pause, 0, 0});
    add(stop);
    break;
  case PanelView::Paused:
  case PanelView::PausedNoAnswer:
    add({"Resume", "Resuming...", Command::Resume, false, Kind::Go, Icon::Play, 0, 0});
    add(stop);
    break;
  case PanelView::PlateFinished:
  case PanelView::PlateFailed:
    add({"Clear plate", "Clearing...", Command::ClearPlate, true, Kind::Neutral, Icon::None, 0, 0});
    break;
  case PanelView::Error:
    add({"Clear error", "Clearing...", Command::ClearErrors, false, Kind::Neutral, Icon::None, 0, 0});
    if (s.held > 0) add(resumeQueue(false));
    break;
  case PanelView::Ready:
    add({"Start", "Starting...", Command::StartNext, true, Kind::Neutral, Icon::None, s.nextId, 0});
    if (s.held > 0) add(resumeQueue(false));
    break;
  case PanelView::QueueHeld:
    add(resumeQueue(true));
    break;
  default:
    break;
  }
  return n;
}

void format_estimated(char *out, size_t size, const Snapshot &s)
{
  if (s.remainingMin <= 0) {
    out[0] = 0;
    return;
  }
  char dur[16];
  format_duration(dur, sizeof(dur), s.remainingMin);
  snprintf(out, size, "%s estimated", dur);
}

void describe_panel_offline(int code, int printerId, char *out, size_t size)
{
  if (code == 401) {
    snprintf(out, size, "Bambuddy refused the API key. Check it in settings.");
    return;
  }
  if (code == -11) {
    snprintf(out, size, "Can't connect to Bambuddy (timed out). Retrying...");
    return;
  }
  if (code == -1) {
    snprintf(out, size, "Can't connect to Bambuddy (timed out). Retrying...");
    return;
  }
  describe_offline(code, printerId, out, size);
}

void pick_panel_face(PanelView v, const Snapshot &s, Face &f)
{
  f = Face();
  switch (v) {
  case PanelView::Heating:
    snprintf(f.headline, sizeof(f.headline), "Heating bed");
    if (s.job[0]) snprintf(f.sub, sizeof(f.sub), "%s", s.job);
    break;
  case PanelView::Starting:
    snprintf(f.headline, sizeof(f.headline), "Starting");
    if (s.runningName[0]) snprintf(f.sub, sizeof(f.sub), "%s", s.runningName);
    else if (s.job[0]) snprintf(f.sub, sizeof(f.sub), "%s", s.job);
    break;
  case PanelView::Paused:
  case PanelView::PausedNoAnswer:
    snprintf(f.headline, sizeof(f.headline), "Paused");
    break;
  case PanelView::Verdict:
    snprintf(f.headline, sizeof(f.headline), "How did it print?");
    if (s.job[0]) snprintf(f.sub, sizeof(f.sub), "%s", s.job);
    break;
  case PanelView::PlateFinished:
    snprintf(f.headline, sizeof(f.headline), "Print finished");
    if (!s.connected && s.nextId == 0) snprintf(f.sub, sizeof(f.sub), "Printer is switched off");
    else if (s.nextId == 0) snprintf(f.sub, sizeof(f.sub), "Nothing else queued");
    else if (next_starts_by_itself(s)) snprintf(f.sub, sizeof(f.sub), "Waiting for the plate:");
    else snprintf(f.sub, sizeof(f.sub), "Next in the queue:");
    break;
  case PanelView::PlateFailed:
    snprintf(f.headline, sizeof(f.headline), "Failed at %d%%", progress_percent(s));
    if (!s.connected && s.nextId == 0) snprintf(f.sub, sizeof(f.sub), "Printer is switched off");
    else if (s.nextId == 0) snprintf(f.sub, sizeof(f.sub), "Nothing else queued");
    else snprintf(f.sub, sizeof(f.sub), "Waiting for the plate:");
    break;
  case PanelView::Ready:
    snprintf(f.headline, sizeof(f.headline), "Ready");
    if (s.nextWhy[0]) snprintf(f.sub, sizeof(f.sub), "%s", s.nextWhy);
    break;
  case PanelView::QueueHeld:
    snprintf(f.headline, sizeof(f.headline), "%d job%s held", s.held, s.held == 1 ? "" : "s");
    if (printer_is(s, "FAILED") && s.job[0]) snprintf(f.sub, sizeof(f.sub), "after %s failed", s.job);
    else snprintf(f.sub, sizeof(f.sub), "after a failed print");
    break;
  case PanelView::PrinterOffline:
    snprintf(f.headline, sizeof(f.headline), "Printer offline");
    snprintf(f.sub, sizeof(f.sub), "Bambuddy can't reach it. Switched off?");
    break;
  case PanelView::Idle:
    if (s.nextId == 0) {
      snprintf(f.headline, sizeof(f.headline), "Nothing queued");
    } else {
      snprintf(f.headline, sizeof(f.headline), "Waiting");
      if (s.nextWhy[0]) snprintf(f.sub, sizeof(f.sub), "%s", s.nextWhy);
      else if (!s.nextAssigned)
        snprintf(f.sub, sizeof(f.sub), "For any printer of this model: Bambuddy picks one");
    }
    break;
  case PanelView::Offline:
    snprintf(f.headline, sizeof(f.headline), "Offline");
    describe_panel_offline(s.httpCode, s.printerId, f.sub, sizeof(f.sub));
    break;
  case PanelView::CheckSettings:
    snprintf(f.headline, sizeof(f.headline), "Check settings");
    describe_panel_offline(s.httpCode, s.printerId, f.sub, sizeof(f.sub));
    break;
  default:
    break;
  }
}

int progress_percent(const Snapshot &s)
{
  int p = (int)s.progress; // rounded down
  return p < 0 ? 0 : p > 100 ? 100 : p;
}

void format_left(char *out, size_t size, const Snapshot &s)
{
  char dur[16];
  format_duration(dur, sizeof(dur), s.remainingMin);
  snprintf(out, size, "%s left", dur); // always "left": a bare time could be time spent
}

void format_lost(char *out, size_t size, const Snapshot &s)
{
  if (s.lostSec < 90) snprintf(out, size, "No answer from Bambuddy for %d s", s.lostSec);
  else snprintf(out, size, "No answer from Bambuddy for %d min", s.lostSec / 60);
}

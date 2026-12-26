#include "bambuddy/command_rules.h"
#include "bambuddy/api.h"
#include "bambuddy/printer_state.h"

// An answer that says no, or an address that can't work. Asking again changes nothing.
bool settings_are_wrong(int code)
{
  return code == 401 || code == 403 || code == 404 || code == ERR_HTTPS || code == ERR_BAD_URL;
}

bool link_lost(const Snapshot &s)
{
  return !s.reachable && s.everReachable && !settings_are_wrong(s.httpCode) && s.lostSec < LINK_LOST_GIVE_UP_S;
}

CommandTarget command_target(const Job &job, const Snapshot &s)
{
  if (!s.reachable || s.httpCode != 200 || s.printerId <= 0) return {};
  CommandTarget target = {s.printerId, 0, 0, 0, 0};
  switch (job.cmd) {
  case Command::Pause:
  case Command::Resume:
  case Command::Stop:
    if ((!s.runningId && !s.currentArchive && !s.job[0]) || !s.connected || !printer_active(s) || (job.cmd == Command::Pause && printer_is(s, "PAUSE")) ||
        (job.cmd == Command::Resume && !printer_is(s, "PAUSE"))) return {};
    target.item = s.runningId;
    target.related = s.currentArchive;
    target.file = s.fileIdentity;
    break;
  case Command::ClearPlate:
    if (!s.queueKnown || !s.lastPrintKnown || !s.requirePlateClear || !s.awaitingPlateClear || (s.connected && (printer_active(s) || s.sending))) return {};
    target.next = s.nextId;
    target.item = s.archiveId;
    target.related = s.runId;
    target.file = s.fileIdentity;
    break;
  case Command::ClearErrors:
    if (!s.connected || !s.errorCount || printer_active(s)) return {};
    target.item = s.errorCount;
    target.file = s.errorIdentity;
    break;
  case Command::ResumeQueue:
    if (!s.connected || !printer_idle(s) || !s.held || s.sending) return {};
    target.file = s.heldIdentity;
    target.item = s.held;
    break;
  case Command::StartNext:
    if (!s.connected || !printer_idle(s) || s.sending || !s.nextManual || !s.nextAssigned ||
        job.arg <= 0 || job.arg != s.nextId || s.errorCount || (s.awaitingPlateClear && (!s.settingsKnown || s.requirePlateClear))) return {};
    target.item = job.arg;
    break;
  case Command::VerdictGood:
  case Command::VerdictReject:
    if (!s.verdictPending || job.arg2 <= 0 || job.arg <= 0 || job.arg != s.archiveId || job.arg2 != s.runId) return {};
    break;
  case Command::PerformTask:
    for (int i = 0; s.tasksKnown && i < s.taskCount; ++i)
      if (job.arg > 0 && s.tasks[i].id == job.arg) {
        target.file = s.tasks[i].lastPerformed;
        return target;
      }
    return {};
  case Command::AssignSpool:
  case Command::UnassignSpool:
    for (int i = 0; s.assignedKnown && i < s.slotCount; ++i) {
      const Slot &slot = s.slots[i];
      if (slot_code(slot.ams, slot.tray) != job.arg2) continue;
      target.related = int(slot.rgb) | (slot.empty ? 1 << 24 : 0);
      const Assignment *old = assignment_of(s, slot);
      target.item = old ? old->spoolId : 0;
      if (job.cmd == Command::UnassignSpool ? !old : job.arg <= 0 || job.arg == target.item) return {};
      return target;
    }
    return {};
  case Command::LoadSpools:
  case Command::QueueStart: // these act on the whole queue: queue_target, print_queue.h
  case Command::QueueRemove:
  case Command::QueueMove:
  case Command::QueueEdit:
  case Command::LoadJob:
  case Command::LoadTrays: return {};
  }
  return target;
}

int command_stale(const Job &job, const Snapshot &now, const CommandTarget &expected, uint32_t waitedMs)
{
  if (waitedMs >= COMMAND_MAX_WAIT_MS) return ERR_STALE_LATE;
  // A read that failed says nothing about whether the thing changed: say so, not "changed".
  if (!now.reachable || now.httpCode != 200) return ERR_STALE_UNREAD;
  bool slot = job.cmd == Command::AssignSpool || job.cmd == Command::UnassignSpool;
  if ((slot && !now.assignedKnown) || (job.cmd == Command::PerformTask && !now.tasksKnown)) return ERR_STALE_UNREAD;
  const CommandTarget current = command_target(job, now);
  return current.printer && current == expected ? 0 : ERR_STALE;
}

int slot_index(const Snapshot &s, int code)
{
  for (int i = 0; i < s.slotCount; i++)
    if (slot_code(s.slots[i].ams, s.slots[i].tray) == code) return i;
  return -1;
}

const Assignment *assignment_of(const Snapshot &s, const Slot &slot)
{
  for (int i = 0; i < s.assignedCount; i++)
    if (s.assigned[i].ams == slot.ams && s.assigned[i].tray == slot.tray) return &s.assigned[i];
  return nullptr;
}

#include "bambuddy/print_queue.h"
#include "bambuddy/api.h"
#include "bambuddy/parse.h"
#include "bambuddy/spools.h"
#include "bambuddy/command_rules.h"
#include "bambuddy/text.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

const char *const QUEUE_PATH = "/api/v1/queue/?status=pending,printing";

void print_queue_filter(JsonDocument &filter)
{
  for (const char *k : {"id", "position", "status", "printer_id", "printer_name", "target_model", "sliced_for_model",
                        "manual_start", "scheduled_time", "archive_name", "library_file_name", "print_time_seconds",
                        "filament_color", "filament_short", "waiting_reason"})
    filter[0][k] = true;
}

// ---------------------------------------------------------------- time

// Days since 1970-01-01 of a date in the Gregorian calendar.
static long days_from_civil(int y, int m, int d)
{
  y -= m <= 2;
  const long era = y / 400;
  const int yoe = y - (int)era * 400;
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + (yoe * 365 + yoe / 4 - yoe / 100 + doy) - 719468;
}

static uint32_t to_epoch(int y, int mo, int d, int h, int mi, int s)
{
  if (y < 1970 || y > 2100 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 60)
    return 0;
  return (uint32_t)(days_from_civil(y, mo, d) * 86400L + h * 3600L + mi * 60L + s);
}

uint32_t parse_iso_time(const char *text)
{
  int y, mo, d, h, mi, s = 0;
  if (!text || sscanf(text, "%4d-%2d-%2dT%2d:%2d:%2d", &y, &mo, &d, &h, &mi, &s) < 5) return 0;
  return to_epoch(y, mo, d, h, mi, s);
}

uint32_t parse_http_date(const char *text)
{
  static const char MONTHS[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char mon[4] = "";
  int y, d, h, mi, s;
  if (!text || sscanf(text, "%*3s, %2d %3s %4d %2d:%2d:%2d", &d, mon, &y, &h, &mi, &s) != 6 || strlen(mon) != 3) return 0;
  const char *at = strstr(MONTHS, mon);
  if (!at || (at - MONTHS) % 3) return 0;
  return to_epoch(y, (int)(at - MONTHS) / 3 + 1, d, h, mi, s);
}

void format_iso_time(char *out, size_t size, uint32_t at)
{
  long days = (long)(at / 86400) + 719468;
  const unsigned left = at % 86400;
  const long era = days / 146097;
  const unsigned doe = (unsigned)(days - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  const unsigned d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
  const unsigned y = (unsigned)(era * 400) + yoe + (m <= 2);
  snprintf(out, size, "%04u-%02u-%02uT%02u:%02u:%02uZ", y, m, d, left / 3600, left / 60 % 60, left % 60);
}

// ---------------------------------------------------------------- the list

static uint32_t name_hash(const QueueItem &q)
{
  uint32_t hash = 2166136261u;
  for (const char *c = q.name; *c; ++c) hash = (hash ^ (uint8_t)*c) * 16777619u;
  return hash;
}

// "#FFFFFF,#FFE824,#000000", one per filament.
static void parse_colours(const char *text, QueueItem &q)
{
  q.colours = 0;
  while (text && *text && q.colours < QUEUE_COLOURS) {
    const char *end = strchr(text, ',');
    size_t n = end ? (size_t)(end - text) : strlen(text);
    while (n && *text == ' ') text++, n--;
    char one[12];
    if (n > 0 && n < sizeof(one)) {
      memcpy(one, text, n);
      one[n] = 0;
      q.rgb[q.colours++] = parse_rgb(one);
    }
    text = end ? end + 1 : nullptr;
  }
}

static bool before(const QueueItem &a, const QueueItem &b)
{
  bool pa = a.kind == QueueKind::Printing, pb = b.kind == QueueKind::Printing;
  if (pa != pb) return pa;
  if (a.position != b.position) return a.position < b.position;
  return a.id < b.id;
}

bool parse_print_queue(JsonDocument &doc, uint32_t serverNow, QueueStore &st)
{
  if (!st.items) st.items = (QueueItem *)calloc(MAX_QUEUE, sizeof(QueueItem));
  if (!st.items) return false;
  st.count = 0;
  st.info.total = st.info.pending = st.info.staged = st.info.scheduled = 0;
  for (JsonObjectConst o : doc.as<JsonArrayConst>()) {
    const char *status = o["status"] | "";
    const bool printing = strcmp(status, "printing") == 0;
    if (!printing && strcmp(status, "pending") != 0) continue;
    int id = o["id"] | 0;
    if (id <= 0) continue;

    static QueueItem q; // only one task reads the queue, and its stack is small
    q = QueueItem();
    q.id = id;
    q.printerId = o["printer_id"] | 0;
    q.position = o["position"] | 0;
    int seconds = o["print_time_seconds"] | 0;
    q.seconds = seconds < 0 ? 0 : seconds;
    q.filamentShort = o["filament_short"] | false;
    const char *name = o["library_file_name"];
    if (!name || !*name) name = o["archive_name"];
    copy_name(q.name, sizeof(q.name), name);
    if (!q.name[0]) snprintf(q.name, sizeof(q.name), "Job %d", id);
    copy_ascii(q.printer, sizeof(q.printer), o["printer_name"]);
    const char *model = o["target_model"];
    if (q.printerId > 0 || !model || !*model) q.anyModel = false;
    else q.anyModel = true;
    if (!q.anyModel) model = o["sliced_for_model"];
    copy_ascii(q.model, sizeof(q.model), model);
    copy_ascii(q.why, sizeof(q.why), o["waiting_reason"]);
    parse_colours(o["filament_color"], q);

    const char *when = o["scheduled_time"];
    if (printing) q.kind = QueueKind::Printing;
    else if (o["manual_start"] | false) q.kind = QueueKind::Staged;
    else if (when && *when) {
      uint32_t at = parse_iso_time(when);
      if (!at || !serverNow) q.startsIn = -1; // scheduled, but not known for when
      else if (at > serverNow) q.startsIn = (int)(at - serverNow);
      q.kind = q.startsIn ? QueueKind::Scheduled : QueueKind::Waiting; // its time has come
    } else q.kind = QueueKind::Waiting;

    st.info.total++;
    if (!printing) st.info.pending++;
    if (q.kind == QueueKind::Staged) st.info.staged++;
    if (q.kind == QueueKind::Scheduled) st.info.scheduled++;

    int at = st.count;
    while (at > 0 && before(q, st.items[at - 1])) at--;
    if (at >= MAX_QUEUE) continue; // counted, but only the first MAX_QUEUE are kept
    int last = st.count < MAX_QUEUE ? st.count++ : MAX_QUEUE - 1;
    memmove(&st.items[at + 1], &st.items[at], sizeof(QueueItem) * (size_t)(last - at));
    st.items[at] = q;
  }
  // The first job nobody has to start and no clock holds back.
  for (int i = 0; i < st.count; i++)
    if (st.items[i].kind == QueueKind::Waiting) {
      st.items[i].kind = QueueKind::Next;
      break;
    }
  return true;
}

bool queue_copy(const QueueStore &from, QueueStore &to)
{
  if (from.count > 0 && !to.items) to.items = (QueueItem *)calloc(MAX_QUEUE, sizeof(QueueItem));
  if (from.count > 0 && !to.items) {
    to.count = 0;
    return false;
  }
  to.info = from.info;
  to.count = from.count;
  if (from.count > 0) memcpy(to.items, from.items, sizeof(QueueItem) * (size_t)from.count);
  return true;
}

int queue_page(const QueueStore &st, int offset, QueueItem *out, int max)
{
  int n = 0;
  for (int i = offset < 0 ? 0 : offset; i < st.count && n < max; i++) out[n++] = st.items[i];
  return n;
}

static int index_of(const QueueStore &st, int id)
{
  for (int i = 0; i < st.count; i++)
    if (st.items[i].id == id) return i;
  return -1;
}

bool queue_view(const QueueStore &st, int id, QueueView &out)
{
  out = QueueView();
  int i = index_of(st, id);
  if (id <= 0 || i < 0) return false;
  out.item = st.items[i];
  out.index = i;
  out.whole = st.info.total == st.count;
  // Places are numbered across the whole queue, so a list with jobs missing can't be renumbered.
  if (out.whole && out.item.kind != QueueKind::Printing) {
    if (i > 0 && st.items[i - 1].kind != QueueKind::Printing) out.above = st.items[i - 1].id;
    if (i + 1 < st.count) out.below = st.items[i + 1].id;
  }
  return true;
}

// ---------------------------------------------------------------- commands

CommandTarget queue_target(const Job &job, const QueueView &v)
{
  const QueueItem &q = v.item;
  if (q.id <= 0 || q.id != job.arg || q.kind == QueueKind::Printing) return {};
  CommandTarget t = {0, q.id, 0, name_hash(q), 0};
  switch (job.cmd) {
  case Command::QueueStart: // on the printer the screen named, or not at all
    if (q.kind != QueueKind::Staged) return {};
    t.printer = q.printerId;
    return t;
  case Command::QueueRemove:
  case Command::QueueEdit: return t;
  case Command::QueueMove: // past the job the screen showed beside it, or not at all
    t.related = job.arg2 < 0 ? v.above : v.below;
    t.next = job.arg2 < 0 ? -1 : 1;
    return t.related ? t : CommandTarget{};
  default: return {};
  }
}

int queue_command_stale(const Job &job, const QueueStore &now, const CommandTarget &expected, uint32_t waitedMs)
{
  if (waitedMs >= COMMAND_MAX_WAIT_MS) return ERR_STALE_LATE;
  if (now.info.state != QueueState::Ready || now.info.code != 200) return ERR_STALE_UNREAD;
  static QueueView v; // as in parse_print_queue: one task, a small stack
  if (!queue_view(now, job.arg, v)) return ERR_STALE;
  const CommandTarget current = queue_target(job, v);
  return current.item && current == expected ? 0 : ERR_STALE;
}

// Every pending job with its place, once the one at `from` has gone to `to`.
static bool places_body(const QueueStore &st, int from, int to, char *out, size_t size)
{
  size_t n = (size_t)snprintf(out, size, "{\"items\":[");
  int place = 0;
  for (int i = 0; i < st.count; i++) {
    int at = i == to ? from : from < to ? i + (i >= from && i < to) : i - (i > to && i <= from);
    const QueueItem &q = st.items[at];
    if (q.kind == QueueKind::Printing) continue;
    if (n < size) n += (size_t)snprintf(out + n, size - n, "%s{\"id\":%d,\"position\":%d}", place ? "," : "", q.id, place + 1);
    place++;
  }
  if (n < size) n += (size_t)snprintf(out + n, size - n, "]}");
  return n < size;
}

bool queue_move_body(const QueueStore &st, int id, int direction, char *out, size_t size)
{
  static QueueView v;
  if (!queue_view(st, id, v) || !(direction < 0 ? v.above : v.below)) return false;
  return places_body(st, v.index, direction < 0 ? v.index - 1 : v.index + 1, out, size);
}

bool queue_top_body(const QueueStore &st, int id, char *out, size_t size)
{
  static QueueView v;
  if (!queue_view(st, id, v) || !v.whole || v.item.kind == QueueKind::Printing) return false;
  int first = 0;
  while (st.items[first].kind == QueueKind::Printing) first++;
  return places_body(st, v.index, first, out, size);
}

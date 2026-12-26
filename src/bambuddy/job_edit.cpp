#include "bambuddy/job_edit.h"
#include "bambuddy/api.h"
#include "bambuddy/parse.h"
#include "bambuddy/print_queue.h"
#include "bambuddy/response_json.h"
#include "bambuddy/spools.h"
#include "bambuddy/text.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

// ---------------------------------------------------------------- reading

static void job_filter(JsonDocument &filter)
{
  for (const char *k : {"id", "status", "printer_id", "target_model", "target_location", "filament_overrides", "archive_id",
                        "library_file_id", "plate_id", "scheduled_time", "require_previous_success", "auto_off_after",
                        "manual_start", "ams_mapping", "confirm_outcome", "archive_name", "library_file_name",
                        "sliced_for_model", "estimated_cost", "filament_used_grams"})
    filter[k] = true;
  filter["variants"][0]["library_file_id"] = true;
}

namespace {
struct HashWriter { // takes a document's JSON as serializeJson writes it
  uint32_t hash = 2166136261u;
  size_t write(uint8_t c)
  {
    hash = (hash ^ c) * 16777619u;
    return 1;
  }
  size_t write(const uint8_t *data, size_t n)
  {
    for (size_t i = 0; i < n; i++) write(data[i]);
    return n;
  }
};
}

// Everything read that a person can change. The cost is Bambuddy's own sum and may be redone.
static uint32_t job_identity(JsonDocument &doc)
{
  HashWriter w;
  for (const char *k : {"status", "printer_id", "target_model", "target_location", "filament_overrides", "plate_id",
                        "scheduled_time", "require_previous_success", "auto_off_after", "manual_start", "ams_mapping",
                        "confirm_outcome"}) {
    serializeJson(doc[k], w);
    w.write('|');
  }
  return w.hash;
}

static int read_job(int id, JsonDocument &doc, FetchFn fetch, void *ctx)
{
  char path[48];
  JsonDocument filter;
  job_filter(filter);
  snprintf(path, sizeof(path), "/api/v1/queue/%d", id);
  int code = fetch(path, doc, filter, ctx);
  if (code == 200 && (doc["id"] | 0) != id) code = ERR_BAD_JSON;
  // Taken up by a printer since: no longer a job to change.
  if (code == 404 || (code == 200 && strcmp(doc["status"] | "", "pending") != 0)) code = ERR_STALE;
  return code;
}

int check_job(int id, uint32_t identity, FetchFn fetch, void *ctx)
{
  ResponseDocument doc;
  int code = read_job(id, doc, fetch, ctx);
  return code == 200 && job_identity(doc) != identity ? ERR_STALE : code;
}

static bool parse_job(JsonDocument &doc, JobDetail &j)
{
  j = JobDetail();
  j.id = doc["id"] | 0;
  j.identity = job_identity(doc);
  const char *name = doc["library_file_name"];
  if (!name || !*name) name = doc["archive_name"];
  copy_name(j.name, sizeof(j.name), name);
  if (!j.name[0]) snprintf(j.name, sizeof(j.name), "Job %d", j.id);
  copy_ascii(j.sliced, sizeof(j.sliced), doc["sliced_for_model"]);
  j.printerId = doc["printer_id"] | 0;
  if (j.printerId <= 0) copy_ascii(j.target, sizeof(j.target), doc["target_model"]);
  j.alternatives = doc["variants"].size() > 0;
  j.staged = doc["manual_start"] | false;
  j.startsAt = parse_iso_time(doc["scheduled_time"]);
  j.afterSuccess = doc["require_previous_success"] | false;
  j.powerOff = doc["auto_off_after"] | false;
  j.askOutcome = doc["confirm_outcome"] | false;
  if (doc["estimated_cost"].is<float>()) j.cost = doc["estimated_cost"].as<float>();
  j.grams = doc["filament_used_grams"] | 0.0f;
  return true;
}

static bool same_text(const char *a, const char *b) { return strcasecmp(a, b) == 0; }

// The file's filaments, with what the queue item changes about them laid over.
static void parse_filaments(JsonDocument &file, JsonDocument &item, JobDetail &j)
{
  j.filamentsKnown = file["filaments"].is<JsonArray>();
  float total = 0;
  for (JsonObjectConst o : file["filaments"].as<JsonArrayConst>()) {
    int slot = o["slot_id"] | 0;
    // On a printer with two nozzles a filament is bound to one of them, and so to some of the
    // trays: the wrong tray would ruin the print, so the choice is left to Bambuddy.
    if (slot < 1 || slot > JOB_FILE_SLOTS || j.filamentCount >= JOB_FILAMENTS || !o["nozzle_id"].isNull()) {
      j.filamentsKnown = false;
      break;
    }
    if (!(o["used_in_plate"] | true)) continue;
    JobFilament &f = j.filaments[j.filamentCount++];
    f = JobFilament();
    f.slot = slot;
    f.grams = o["used_grams"] | 0.0f;
    total += f.grams;
    copy_ascii(f.type, sizeof(f.type), o["type"]);
    f.rgb = parse_rgb(o["color"]);
    copy_ascii(f.variant, sizeof(f.variant), o["tray_info_idx"]);
    JsonVariantConst tray = item["ams_mapping"][slot - 1];
    if (tray.is<int>()) f.tray = tray.as<int>();
    for (JsonObjectConst c : item["filament_overrides"].as<JsonArrayConst>()) {
      if ((c["slot_id"] | 0) != slot) continue;
      char type[sizeof(f.type)];
      copy_ascii(type, sizeof(type), c["type"]);
      uint32_t rgb = parse_rgb(c["color"]);
      f.swapped = !same_text(type, f.type) || rgb != f.rgb;
      memcpy(f.type, type, sizeof(f.type));
      f.rgb = rgb;
      f.exact = c["force_color_match"] | false;
      copy_ascii(f.colour, sizeof(f.colour), c["color_name"]);
      const char *variant = c["tray_info_idx"];
      f.pinned = variant && *variant;
      if (f.pinned || f.swapped) copy_ascii(f.variant, sizeof(f.variant), variant);
    }
  }
  if (j.filamentCount == 0) j.filamentsKnown = false;
  if (!j.filamentsKnown) j.filamentCount = 0;
  else if (total > 0) j.grams = total;
}

void load_job_trays(JobTrays &t, int printerId, FetchFn fetch, void *ctx)
{
  static Snapshot s; // for the parsers' use; too big for the task's stack
  char path[64];
  t = JobTrays();
  t.printerId = printerId;
  t.state = QueueState::Failed;
  s = Snapshot();
  {
    JsonDocument filter;
    ResponseDocument doc;
    status_filter(filter);
    filter["ams"][0]["tray"][0]["tray_info_idx"] = true;
    filter["vt_tray"][0]["tray_info_idx"] = true;
    snprintf(path, sizeof(path), "/api/v1/printers/%d/status", printerId);
    if (fetch(path, doc, filter, ctx) != 200 || !doc["connected"].is<bool>()) return;
    t.connected = doc["connected"];
    parse_status(doc, s);
    for (int i = 0; i < s.slotCount; i++) {
      const Slot &slot = s.slots[i];
      if (slot.empty || !slot.type[0]) continue; // nothing in it to print with
      const bool holder = slot.ams == EXTERNAL_AMS;
      // Numbers Bambuddy uses for units this panel doesn't know the counting of are left out.
      if (!holder && slot.ams > 3 && slot.ams < 128) continue;
      if (!holder && slot.ams < 128 && slot.tray > 3) continue;
      JobTray &tray = t.trays[t.count++];
      tray = JobTray();
      tray.slot = slot;
      tray.id = holder ? 254 + slot.tray : slot.ams >= 128 ? slot.ams : slot.ams * 4 + slot.tray;
      auto details = [&tray](JsonObjectConst o) {
        const char *colour = o["tray_color"];
        tray.coloured = colour && strlen(colour) >= 6;
        copy_ascii(tray.variant, sizeof(tray.variant), o["tray_info_idx"]);
      };
      if (holder) {
        for (JsonObjectConst o : doc["vt_tray"].as<JsonArrayConst>())
          if ((o["id"] | -1) == tray.id) details(o);
      } else {
        for (JsonObjectConst unit : doc["ams"].as<JsonArrayConst>())
          if ((unit["id"] | -1) == slot.ams)
            for (JsonObjectConst o : unit["tray"].as<JsonArrayConst>())
              if ((o["id"] | -1) == slot.tray) details(o);
      }
    }
  }
  {
    // The inventory's names and weights. Nice to have: the slots work without them.
    JsonDocument filter;
    ResponseDocument doc;
    assignments_filter(filter);
    snprintf(path, sizeof(path), "/api/v1/inventory/assignments?printer_id=%d", printerId);
    if (fetch(path, doc, filter, ctx) == 200) parse_assignments(doc, printerId, s);
  }
  for (int i = 0; i < t.count; i++)
    for (int k = 0; k < s.assignedCount; k++) {
      const Assignment &a = s.assigned[k];
      if (a.ams != t.trays[i].slot.ams || a.tray != t.trays[i].slot.tray) continue;
      memcpy(t.trays[i].name, a.name, sizeof(t.trays[i].name));
      t.trays[i].remainG = a.remainG;
    }
  t.state = QueueState::Ready;
}

void load_job(JobStore &st, int id, FetchFn fetch, void *ctx)
{
  st.id = id;
  st.state = QueueState::Failed;
  st.job = JobDetail();
  st.trays = JobTrays();
  {
    ResponseDocument item;
    st.code = read_job(id, item, fetch, ctx);
    if (st.code == 200) {
      parse_job(item, st.job);
      JsonDocument filter;
      ResponseDocument file;
      char path[80];
      int archive = item["archive_id"] | 0, library = item["library_file_id"] | 0, plate = item["plate_id"] | 0;
      int n = archive > 0 ? snprintf(path, sizeof(path), "/api/v1/archives/%d/filament-requirements", archive)
                          : snprintf(path, sizeof(path), "/api/v1/library/files/%d/filament-requirements", library);
      if (plate > 0) snprintf(path + n, sizeof(path) - (size_t)n, "?plate_id=%d", plate);
      for (const char *k : {"slot_id", "type", "color", "used_grams", "tray_info_idx", "used_in_plate", "nozzle_id"})
        filter["filaments"][0][k] = true;
      if ((archive > 0 || library > 0) && fetch(path, file, filter, ctx) == 200) parse_filaments(file, item, st.job);
      st.state = QueueState::Ready;
    }
  }
  if (st.state != QueueState::Ready) return;
  if (st.job.cost >= 0) {
    JsonDocument filter, doc;
    filter["currency"] = true;
    if (fetch("/api/v1/settings/", doc, filter, ctx) == 200) copy_ascii(st.job.currency, sizeof(st.job.currency), doc["currency"]);
  }
  if (st.job.printerId > 0) load_job_trays(st.trays, st.job.printerId, fetch, ctx);
}

// ---------------------------------------------------------------- matching

const char *job_model(const JobDetail &j) { return j.target[0] ? j.target : j.sliced; }

static void plain_model(char *out, size_t size, const char *model)
{
  size_t n = 0;
  if (strncasecmp(model, "Bambu Lab ", 10) == 0) model += 10;
  for (; *model && n + 1 < size; model++)
    if (*model != ' ' && *model != '-') out[n++] = (char)toupper((unsigned char)*model);
  out[n] = 0;
}

// As Bambuddy has it: a file runs on the model it was sliced for, and the X1 and P1 series on
// each other's. A file that doesn't say runs anywhere.
bool job_model_fits(const JobDetail &j, const char *printerModel)
{
  char a[24], b[24];
  plain_model(a, sizeof(a), j.sliced[0] ? j.sliced : j.target);
  plain_model(b, sizeof(b), printerModel);
  if (!a[0] || !b[0] || strcmp(a, b) == 0) return true;
  bool family[2] = {};
  for (const char *m : {"X1", "X1C", "X1E", "P1P", "P1S"}) {
    if (strcmp(a, m) == 0) family[0] = true;
    if (strcmp(b, m) == 0) family[1] = true;
  }
  return family[0] && family[1];
}

// Bambuddy takes these three for one material.
static const char *material(const char *type)
{
  return same_text(type, "PA12-CF") || same_text(type, "PAHT-CF") ? "PA-CF" : type;
}

static bool same_material(const JobFilament &f, const JobTray &t)
{
  return t.slot.type[0] && same_text(material(f.type), material(t.slot.type));
}

static int channel_gap(uint32_t a, uint32_t b, int shift)
{
  return abs((int)(a >> shift & 255) - (int)(b >> shift & 255));
}

static bool similar(uint32_t a, uint32_t b)
{
  return channel_gap(a, b, 16) <= 40 && channel_gap(a, b, 8) <= 40 && channel_gap(a, b, 0) <= 40;
}

bool tray_fits(const JobFilament &f, const JobTray &t, bool exact)
{
  if (!same_material(f, t)) return false;
  if (!exact) return true;
  if (f.pinned && t.variant[0] && strcmp(f.variant, t.variant) != 0) return false;
  return t.coloured && t.slot.rgb == f.rgb;
}

bool tray_matches(const JobFilament &f, const JobTray &t)
{
  return same_material(f, t) && t.coloured && similar(t.slot.rgb, f.rgb);
}

const JobTray *tray_by_id(const JobTrays &t, int id)
{
  for (int i = 0; i < t.count; i++)
    if (t.trays[i].id == id) return &t.trays[i];
  return nullptr;
}

void draft_match(JobDraft &d, const JobDetail &j, const JobTrays &t)
{
  bool used[MAX_SLOTS] = {};
  for (int &tray : d.tray) tray = -1;
  // Filaments that must have their exact colour choose first.
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < j.filamentCount; i++) {
      const JobFilament &f = j.filaments[i];
      if (d.exact[i] != (pass == 0)) continue;
      int only = 0;
      for (int k = 0; k < t.count; k++) only += !used[k] && f.variant[0] && strcmp(t.trays[k].variant, f.variant) == 0;
      int best = -1, bestScore = 0;
      for (int k = 0; k < t.count; k++) {
        const JobTray &tray = t.trays[k];
        if (used[k] || !tray_fits(f, tray, d.exact[i])) continue;
        // The one tray with this very product, then the exact colour, the nearest close one,
        // and any of the material.
        const bool product = f.variant[0] && strcmp(tray.variant, f.variant) == 0;
        int score = 1;
        if (tray.coloured && tray.slot.rgb == f.rgb) score = 10000;
        else if (tray_matches(f, tray))
          score = 1000 - channel_gap(tray.slot.rgb, f.rgb, 16) - channel_gap(tray.slot.rgb, f.rgb, 8) - channel_gap(tray.slot.rgb, f.rgb, 0);
        if (product) score += only == 1 && !d.exact[i] ? 100000 : 20000;
        if (score > bestScore) {
          best = k;
          bestScore = score;
        }
      }
      if (best < 0) continue;
      used[best] = true;
      d.tray[i] = t.trays[best].id;
    }
}

void draft_trays(JobDraft &d, const JobDetail &j, const JobTrays &t)
{
  if (d.any || t.printerId != d.printerId) return;
  if (d.picked) { // kept, but for a slot that has been emptied since
    for (int i = 0; i < j.filamentCount && t.state == QueueState::Ready; i++)
      if (!tray_by_id(t, d.tray[i])) d.tray[i] = -1;
    return;
  }
  if (d.printerId == j.printerId) {
    bool saved = false;
    for (int i = 0; i < j.filamentCount; i++) saved = saved || j.filaments[i].tray >= 0;
    if (saved) {
      for (int i = 0; i < j.filamentCount; i++) d.tray[i] = j.filaments[i].tray;
      return;
    }
  }
  draft_match(d, j, t);
}

// ---------------------------------------------------------------- the changes

int draft_delay(const JobDraft &d) { return ((d.days * 24 + d.hours) * 60 + d.minutes) * 60; }

void draft_begin(JobDraft &d, const JobDetail &j, uint32_t now)
{
  d = JobDraft();
  d.any = j.printerId <= 0 && j.target[0];
  d.printerId = j.printerId;
  for (int i = 0; i < JOB_FILAMENTS; i++) {
    d.tray[i] = i < j.filamentCount ? j.filaments[i].tray : -1;
    d.exact[i] = i < j.filamentCount && j.filaments[i].exact;
  }
  d.when = j.startsAt ? JobWhen::Later : JobWhen::Place;
  d.timeSet = !j.startsAt;
  if (j.startsAt && now) {
    int left = j.startsAt > now ? (int)((j.startsAt - now + 299) / 300) * 5 : 5; // minutes, by fives
    d.days = left / (24 * 60);
    d.hours = left / 60 % 24;
    d.minutes = left % 60;
  }
  d.afterSuccess = j.afterSuccess;
  d.powerOff = j.powerOff;
  d.askOutcome = j.askOutcome;
}

static void build_body(const JobDraft &d, const JobDetail &j, uint32_t now, JsonDocument &doc)
{
  doc.to<JsonObject>();
  const bool wasAny = j.printerId <= 0 && j.target[0];
  const bool moved = !d.any && d.printerId != j.printerId;
  if (d.any && !wasAny) {
    doc["printer_id"] = nullptr;
    doc["target_model"] = job_model(j);
  } else if (moved) {
    doc["printer_id"] = d.printerId;
    if (wasAny) { // Bambuddy takes one or the other
      doc["target_model"] = nullptr;
      doc["target_location"] = nullptr;
    }
  }
  if (!d.any && j.filamentsKnown && (moved || d.picked)) {
    int highest = 0;
    bool some = false;
    for (int i = 0; i < j.filamentCount; i++) {
      if (j.filaments[i].slot > highest) highest = j.filaments[i].slot;
      some = some || d.tray[i] >= 0;
    }
    if (some) {
      JsonArray map = doc["ams_mapping"].to<JsonArray>();
      for (int slot = 1; slot <= highest; slot++) {
        int tray = -1;
        for (int i = 0; i < j.filamentCount; i++)
          if (j.filaments[i].slot == slot) tray = d.tray[i];
        map.add(tray);
      }
    } else doc["ams_mapping"] = nullptr; // Bambuddy matches them when the job starts
  }
  bool exactChanged = false;
  for (int i = 0; i < j.filamentCount; i++) exactChanged = exactChanged || d.exact[i] != j.filaments[i].exact;
  if (exactChanged) {
    JsonArray list = doc["filament_overrides"].to<JsonArray>();
    for (int i = 0; i < j.filamentCount; i++) {
      const JobFilament &f = j.filaments[i];
      if (!d.exact[i] && !f.swapped) continue;
      JsonObject o = list.add<JsonObject>();
      char colour[8];
      snprintf(colour, sizeof(colour), "#%06X", (unsigned)(f.rgb & 0xFFFFFF));
      o["slot_id"] = f.slot;
      o["type"] = f.type;
      o["color"] = colour;
      if (f.colour[0]) o["color_name"] = f.colour;
      if (f.pinned) o["tray_info_idx"] = f.variant;
      o["force_color_match"] = d.exact[i];
    }
    if (list.size() == 0) doc["filament_overrides"] = nullptr;
  }
  if (d.when == JobWhen::Later) {
    if (d.timeSet || !j.startsAt) {
      char at[24];
      format_iso_time(at, sizeof(at), now + (uint32_t)draft_delay(d));
      doc["scheduled_time"] = at;
    }
  } else if (j.startsAt) doc["scheduled_time"] = nullptr;
  if (d.when == JobWhen::Top && j.staged) doc["manual_start"] = false;
  if (d.afterSuccess != j.afterSuccess) doc["require_previous_success"] = d.afterSuccess;
  if (d.powerOff != j.powerOff) doc["auto_off_after"] = d.powerOff;
  if (d.askOutcome != j.askOutcome) doc["confirm_outcome"] = d.askOutcome;
}

bool draft_body(const JobDraft &d, const JobDetail &j, uint32_t now, char *out, size_t size)
{
  if (d.when == JobWhen::Later && (d.timeSet || !j.startsAt) && !now) return false;
  JsonDocument doc;
  build_body(d, j, now, doc);
  return !doc.overflowed() && measureJson(doc) < size && serializeJson(doc, out, size) > 0;
}

bool draft_changed(const JobDraft &d, const JobDetail &j)
{
  if (d.when == JobWhen::Top) return true;
  JsonDocument doc;
  build_body(d, j, 0, doc);
  return doc.size() > 0;
}

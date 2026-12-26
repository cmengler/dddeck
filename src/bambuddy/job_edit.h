// Changing a job that waits in the queue: what Bambuddy holds about it, the changes made on the
// panel, and the request that saves only those. No LVGL and no network code here: the panel, the
// simulator and the unit tests share it.
#pragma once
#include <ArduinoJson.h>
#include <cstddef>
#include <cstdint>
#include "bambuddy/model.h"
#include "bambuddy/poller.h"

static const int JOB_FILAMENTS = 16; // a job with more is edited in Bambuddy
static const int JOB_FILE_SLOTS = 32; // the highest filament number a file may use here

// One filament of the job, as the queue item asks for it.
struct JobFilament {
  int slot = 0;          // its number in the file, from 1
  float grams = 0;
  char type[12] = "";
  uint32_t rgb = 0;
  char variant[12] = ""; // Bambu's code for the exact product, such as GFA01; often empty
  char colour[24] = "";  // the colour's name, when the job carries one
  bool swapped = false;  // another filament than the file was sliced for
  bool pinned = false;   // `variant` was saved with the job, so an exact match needs it too
  bool exact = false;    // "force colour match"
  int tray = -1;         // the tray saved for it, in Bambuddy's numbering; -1 for none
};

struct JobDetail {
  int id = 0;
  uint32_t identity = 0; // of everything that can be edited: a job changed elsewhere isn't overwritten
  char name[64] = "";
  char sliced[24] = "";  // the model the file is for; empty when it doesn't say
  char target[24] = "";  // "any <model>"; empty for a job on one printer
  int printerId = 0;     // 0: not tied to one printer
  bool alternatives = false; // several files, one of which will print: only Bambuddy can edit it
  bool staged = false;
  uint32_t startsAt = 0; // a scheduled job's time, in seconds since 1970
  bool afterSuccess = false, powerOff = false, askOutcome = false;
  float cost = -1, grams = 0;
  char currency[4] = "";
  // False when the file's filaments can't be read, or differ per nozzle: Bambuddy then matches
  // the slots itself when the job starts.
  bool filamentsKnown = false;
  int filamentCount = 0;
  JobFilament filaments[JOB_FILAMENTS];
};

struct JobTray {
  Slot slot;
  int id = -1;          // in Bambuddy's numbering across the whole printer
  bool coloured = false; // the printer knows its colour
  char variant[12] = "";
  char name[36] = "";   // the inventory spool in it, when there is one
  int remainG = -1;
};

struct JobTrays {
  int printerId = 0;
  QueueState state = QueueState::None; // None while it is being read
  bool connected = false; // else the printer is off, and these are the slots as last seen
  int count = 0;
  JobTray trays[MAX_SLOTS];
};

struct JobStore {
  uint32_t seq = 0; // goes up when something has been read
  int id = 0;       // the job asked for, also when it couldn't be read
  uint32_t now = 0; // Bambuddy's clock then; 0 when unknown, and then no time can be set
  QueueState state = QueueState::None;
  int code = 0;
  JobDetail job;
  JobTrays trays;
};

// Reads the job, the filaments of its file, and its printer's trays when it has one.
void load_job(JobStore &st, int id, FetchFn fetch, void *ctx);
void load_job_trays(JobTrays &t, int printerId, FetchFn fetch, void *ctx);
// Reads the job again just before saving: 200 when it is still as `identity` says, ERR_STALE
// when it isn't, else what went wrong.
int check_job(int id, uint32_t identity, FetchFn fetch, void *ctx);

// ---- the changes

enum class JobWhen : uint8_t {
  Top,   // before every waiting job, and no longer staged
  Place, // where it is
  Later, // at a time
};

struct JobDraft {
  bool any = false;     // any printer of the model, not one
  int printerId = 0;
  int tray[JOB_FILAMENTS]; // of `printerId`; -1 when nothing there will do
  bool exact[JOB_FILAMENTS];
  bool picked = false;  // a slot was chosen by hand
  JobWhen when = JobWhen::Place;
  bool timeSet = false; // the steppers were used, or there was no time before
  int days = 0, hours = 1, minutes = 0;
  bool afterSuccess = false, powerOff = false, askOutcome = false;
};

void draft_begin(JobDraft &d, const JobDetail &j, uint32_t now);
const char *job_model(const JobDetail &j); // for "any <model>"; empty when it isn't known
bool job_model_fits(const JobDetail &j, const char *printerModel);
// The trays each filament goes to when nobody has picked any, by Bambuddy's own rules.
void draft_match(JobDraft &d, const JobDetail &j, const JobTrays &t);
// After another printer was chosen, or its trays read: the saved slots on the job's own
// printer, matched ones anywhere else. Slots picked by hand stay, unless they are empty now.
void draft_trays(JobDraft &d, const JobDetail &j, const JobTrays &t);
const JobTray *tray_by_id(const JobTrays &t, int id);
// Can be picked: the same material, and with `exact` the same colour.
bool tray_fits(const JobFilament &f, const JobTray &t, bool exact);
bool tray_matches(const JobFilament &f, const JobTray &t); // the material, and close to the colour
int draft_delay(const JobDraft &d); // seconds from now to the time on the steppers

static const size_t JOB_BODY_SIZE = 3072;
// The PATCH for what differs from `j`, "{}" when nothing does. False when it doesn't
// fit, or a time was picked and Bambuddy's clock isn't known.
bool draft_body(const JobDraft &d, const JobDetail &j, uint32_t now, char *out, size_t size);
bool draft_changed(const JobDraft &d, const JobDetail &j);

// What the Assign spool screen shows, worked out from what was scanned or picked. No LVGL
// in here, so the unit tests cover it; assign_screen.cpp only draws what this decides.
#pragma once
#include "bambuddy/model.h"

static const int ASSIGN_PAGE = 4; // slot tiles on one page

enum class AssignHintTone : uint8_t { Dim, Teal, Ok, Fail };
enum class AssignBtnStyle : uint8_t { Disabled, Enabled, Assigned };

enum class AssignDone : uint8_t { None, Assigned, Removed };

// What has been chosen, and what came of the last command. A slot is remembered by its
// slot_code(), not by its place in the list: that can change between two reads.
struct AssignPicks {
  int printer = 0;       // 0: none yet
  bool spool = false;
  int slot = -1;         // slot_code(), or -1
  bool keepSlot = false; // it was chosen before the spool, so another spool doesn't clear it
  bool named = false;    // opened from the Filament screen: "slot A3", as there, not "slot 3"
  int page = 0;
  AssignDone done = AssignDone::None;
  int sentSlot = -1;     // what the last command was about
  int sentNumber = 0;    // and its place in the list then, from 1
  char error[48] = "";
};
// `slot` and `index` (its place in the list): already chosen on the Filament screen, or -1.
void assign_begin(AssignPicks &p, int printer, int slot, int index);
void assign_retry(AssignPicks &p); // the last outcome is no longer news
void assign_choose_printer(AssignPicks &p, int id);
void assign_choose_spool(AssignPicks &p);
void assign_choose_slot(AssignPicks &p, int code);
void assign_sent(AssignPicks &p, int index); // a command about the chosen slot is on its way
void assign_result(AssignPicks &p, Command cmd, bool ok, const char *toast);

struct AssignSlotIn {
  char name[12] = "";
  char type[12] = "";
  char color[36] = "";
  uint32_t rgb = 0;
  bool empty = false;
  bool spool = false; // Bambuddy has an inventory spool in it
};

struct AssignIn {
  bool reader = false; // there is an NFC reader to scan tags on
  bool printer = false;
  bool spool = false;
  bool slotsReady = false;
  bool unread = false; // the printer was asked, and Bambuddy gave no answer
  int slotCount = 0;
  int selected = -1; // 0-based slot index, or -1
  int page = 0;
  bool justAssigned = false;
  bool justRemoved = false;
  int assignedSlot = 0; // 1-based, when justAssigned or justRemoved
  char assignedName[12] = ""; // the same, when `named`
  bool named = false;   // slots by name, not by number
  bool inFlight = false;
  bool removing = false;
  char error[48] = "";
  AssignSlotIn slots[MAX_SLOTS];
};

struct AssignTile {
  bool shown = false;
  int number = 0; // 1-based
  char label[20] = ""; // "SLOT 3" or "SLOT A3"
  char type[12] = "";
  char color[36] = "";
  uint32_t rgb = 0;
  bool empty = false;
  bool selected = false;
  bool assigned = false;
};

struct AssignOut {
  char hint[48] = "";
  AssignHintTone hintTone = AssignHintTone::Dim;
  char button[40] = "";
  AssignBtnStyle btn = AssignBtnStyle::Disabled;
  bool btnEnabled = false;
  bool showRemove = false;
  bool removeOn = false;
  const char *removeText = "Remove";
  bool printerFilled = false;
  bool spoolFilled = false;
  char printerKicker[24] = "";
  char slotPlaceholder[40] = "";
  bool showSlots = false;
  char pageLabel[40] = "";
  bool showPageLabel = false;
  bool prevOn = false;
  bool nextOn = false;
  bool tilesLive = false;
  int page = 0;
  int pages = 1;
  AssignTile tiles[ASSIGN_PAGE];
  int tileCount = 0;
};

// The spool list. "#12 · PLA Flexible"
void assign_spool_line(char *out, size_t size, const Spool &sp);
static const int SPOOL_LOW_G = 100; // less than this stands out
// The material the list opens on: the one chosen last when there still are such spools, else the
// most common. Empty: all of them, when that is what was chosen.
const char *assign_material(const SpoolMaterial *list, int n, bool chosen, const char *last);

// Finding a spool by its number: what the number pad has so far, 0 for nothing.
static const int PAD_CLEAR = 10, PAD_DELETE = 11; // the other keys are their digit
int pad_press(int number, int key);
struct NumberPadOut {
  char number[8]; // "#142"
  char name[36];  // the spool with just this number, empty when there is none
  char sub[48];
  char button[24];
  bool exact, missing, go; // `go`: there is something to show
};
// `total` spools start with `number`; `first` is the first of them, if any.
void resolve_number_pad(int number, int total, const Spool &first, NumberPadOut &out);

// `assigning`, `removing`: that command is under way, or done and not read back yet.
void assign_input(const AssignPicks &p, const Snapshot &s, bool assigning, bool removing, AssignIn &out);
void resolveAssign(const AssignIn &in, AssignOut &out);

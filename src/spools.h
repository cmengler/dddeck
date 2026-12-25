// Bambuddy's spool inventory, as much of it as the panel needs to offer a spool for a slot.
// No network code here: the panel, the simulator and the unit tests share it.
#pragma once
#include <ArduinoJson.h>
#include <cstddef>
#include <cstdint>

static const int SPOOL_MATERIAL = 20;
static const int MAX_SPOOLS = 1000; // more than that are left out, last in Bambuddy's order

// The colours a list can be narrowed to. A name such as "Galaxy Black" says which; where it
// doesn't, the colour itself does.
struct SpoolColour {
  const char *name;
  uint32_t rgb; // to show it by
};
static const int SPOOL_COLOURS = 11;
extern const SpoolColour spool_colours[SPOOL_COLOURS];
static const int ANY_COLOUR = -1;
int spool_colour(const char *name, const char *hex); // ANY_COLOUR when neither tells

struct Spool {
  int id = 0;
  char material[SPOOL_MATERIAL] = ""; // "PLA Flexible"
  char name[36] = "";                 // brand and colour: "Bambu Lab Black"
  int8_t colour = ANY_COLOUR;         // in spool_colours
  uint32_t rgb = 0;
  int remainG = -1;                   // grams left; -1 when Bambuddy doesn't know
};

enum class SpoolState : uint8_t { None, Loading, Ready, Failed };

// The list. `items` grows as a list is read, and is kept for the next one.
struct SpoolStore {
  Spool *items = nullptr;
  int count = 0, room = 0;
  int total = 0;      // how many Bambuddy has, which can be more than were kept
  SpoolState state = SpoolState::None;
  int code = 0;       // the HTTP code or client error when Failed
};

// GET SPOOLS_PATH gives every spool there is; Bambuddy can't be asked for some of them. So the
// answer is read one spool at a time: the whole of a large inventory doesn't fit in memory.
extern const char *const SPOOLS_PATH;
void spools_filter(JsonDocument &filter); // for one spool
void spools_add(SpoolStore &st, JsonObjectConst spool);

// Up to `max` spools of `material` (empty: all) and `colour`, starting at the `offset`-th such.
// Spools with nothing left come after the others. Returns how many it gave; `total` is how many
// such spools there are.
int spools_page(const SpoolStore &st, const char *material, int colour, int offset, Spool *out, int max, int &total);
// The same for the spools whose id starts with the digits of `number`, whatever they are of: the
// one with just that id first, then by id.
int spools_numbered(const SpoolStore &st, int number, int offset, Spool *out, int max, int &total);
// The spool with this id, if the retained list has it.
bool spools_find(const SpoolStore &st, int id, Spool &out);
// The different materials in the list, the one with the most spools first. Returns how many.
struct SpoolMaterial {
  char name[SPOOL_MATERIAL] = "";
  int count = 0;
};
int spools_materials(const SpoolStore &st, SpoolMaterial *out, int max);
// How many spools of `material` (empty: all) there are of each colour. Returns how many in all.
int spools_count_colours(const SpoolStore &st, const char *material, int out[SPOOL_COLOURS]);

// "Bambu Lab Black", from the parts of a spool Bambuddy sends (any may be missing).
void spool_name(char *out, size_t size, const char *brand, const char *subtype, const char *color);
// A colour as Bambuddy sends it, "RRGGBBAA" or "RRGGBB" with or without #. 0 when unreadable.
uint32_t parse_rgb(const char *hex);

int bounded_grams(float grams);

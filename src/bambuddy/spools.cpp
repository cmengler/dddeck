#include "bambuddy/spools.h"
#include "bambuddy/parse.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

const char *const SPOOLS_PATH = "/api/v1/inventory/spools";

const SpoolColour spool_colours[SPOOL_COLOURS] = {
    {"Black", 0x1A1A1A},  {"White", 0xF2F5F9}, {"Grey", 0x8C939C}, {"Red", 0xE5484D},    {"Orange", 0xFF7A1A}, {"Yellow", 0xF5C518},
    {"Green", 0x2F9E55}, {"Blue", 0x2F6FDB},  {"Purple", 0x7A4FD0}, {"Pink", 0xF08CB4}, {"Brown", 0x7A4A2B}};
enum { BLACK, WHITE, GREY, RED, ORANGE, YELLOW, GREEN, BLUE, PURPLE, PINK, BROWN };

void spools_filter(JsonDocument &filter)
{
  for (const char *k : {"id", "material", "subtype", "color_name", "rgba", "brand", "label_weight", "weight_used"})
    filter[k] = true;
}

uint32_t parse_rgb(const char *hex)
{
  if (!hex) return 0;
  if (*hex == '#') hex++;
  size_t n = strlen(hex);
  if (n != 6 && n != 8) return 0;
  uint32_t v = 0;
  for (int i = 0; i < 6; i++) {
    char c = hex[i];
    int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (d < 0) return 0;
    v = v << 4 | (uint32_t)d;
  }
  return v;
}

void spool_name(char *out, size_t size, const char *brand, const char *subtype, const char *color)
{
  char raw[96];
  auto has = [](const char *s) { return s && *s; };
  // The colour's name tells spools of one brand apart; the subtype stands in when there is none.
  const char *second = has(color) ? color : has(subtype) ? subtype : "";
  snprintf(raw, sizeof(raw), "%s%s%s", has(brand) ? brand : "", has(brand) && *second ? " " : "", second);
  copy_ascii(out, size, raw[0] ? raw : "Spool");
}

int bounded_grams(float grams)
{
  if (!(grams >= 0)) return 0;
  return grams > 100000 ? 100000 : (int)(grams + 0.5f);
}

// The last word that names a colour counts: "Blue Grey" is a grey, "Orange Red" a red.
static int colour_of_name(const char *name)
{
  static const struct {
    const char *word;
    int8_t colour;
  } words[] = {{"black", BLACK},    {"white", WHITE},   {"ivory", WHITE},    {"grey", GREY},     {"gray", GREY},
               {"silver", GREY},    {"red", RED},       {"orange", ORANGE},  {"tangerine", ORANGE}, {"yellow", YELLOW},
               {"gold", YELLOW},    {"green", GREEN},   {"olive", GREEN},    {"blue", BLUE},     {"navy", BLUE},
               {"cyan", BLUE},      {"teal", BLUE},     {"turquoise", BLUE}, {"purple", PURPLE}, {"violet", PURPLE},
               {"lavender", PURPLE}, {"pink", PINK},    {"magenta", PINK},   {"rose", PINK},     {"brown", BROWN},
               {"bronze", BROWN},   {"copper", BROWN},  {"chocolate", BROWN}, {"wood", BROWN},   {"beige", BROWN}};
  int found = ANY_COLOUR;
  for (const char *p = name ? name : ""; *p;) {
    size_t n = 0;
    while (isalpha((unsigned char)p[n])) n++;
    for (const auto &w : words)
      if (n == strlen(w.word) && strncasecmp(p, w.word, n) == 0) found = w.colour;
    p += n ? n : 1;
  }
  return found;
}

static int colour_of_rgb(uint32_t rgb)
{
  const int r = rgb >> 16 & 255, g = rgb >> 8 & 255, b = rgb & 255;
  const int high = r > g ? (r > b ? r : b) : (g > b ? g : b), low = r < g ? (r < b ? r : b) : (g < b ? g : b);
  const int span = high - low;
  if (high < 48) return BLACK;
  if (span * 100 < high * 14) return high > 224 ? WHITE : high < 64 ? BLACK : GREY;
  int hue = high == r ? 60 * (g - b) / span : high == g ? 120 + 60 * (b - r) / span : 240 + 60 * (r - g) / span;
  if (hue < 0) hue += 360;
  const bool pale = span * 2 < high;
  if (hue < 14 || hue >= 345) return pale && high > 180 ? PINK : RED;
  if (hue < 45) return pale || high < 180 ? BROWN : ORANGE;
  if (hue < 70) return YELLOW;
  if (hue < 165) return GREEN;
  if (hue < 250) return BLUE;
  return hue < 290 ? PURPLE : PINK;
}

int spool_colour(const char *name, const char *hex)
{
  const int named = colour_of_name(name);
  if (named != ANY_COLOUR) return named;
  const uint32_t rgb = parse_rgb(hex);
  if (rgb) return colour_of_rgb(rgb);
  if (hex && *hex == '#') hex++;
  return hex && strncmp(hex, "000000", 6) == 0 ? (int)BLACK : ANY_COLOUR; // 0 is also "unreadable"
}

void spools_add(SpoolStore &st, JsonObjectConst o)
{
  const int id = o["id"] | 0;
  if (id <= 0) return;
  st.total++;
  if (st.count >= MAX_SPOOLS) return;
  if (st.count == st.room) {
    const int room = st.room + 100;
    Spool *more = (Spool *)realloc(st.items, sizeof(Spool) * (size_t)room);
    if (!more) return; // the ones there are stay
    st.items = more;
    st.room = room;
  }
  Spool &s = st.items[st.count++];
  s = Spool();
  s.id = id;
  copy_ascii(s.material, sizeof(s.material), o["material"] | "");
  spool_name(s.name, sizeof(s.name), o["brand"], o["subtype"], o["color_name"]);
  s.rgb = parse_rgb(o["rgba"]);
  s.colour = (int8_t)spool_colour(o["color_name"], o["rgba"]);
  if (o["label_weight"].is<float>() && o["weight_used"].is<float>())
    s.remainG = bounded_grams(o["label_weight"].as<float>() - o["weight_used"].as<float>());
}

static bool is_of(const Spool &s, const char *material, int colour)
{
  return (!material || !*material || strcasecmp(s.material, material) == 0) && (colour == ANY_COLOUR || s.colour == colour);
}

int spools_page(const SpoolStore &st, const char *material, int colour, int offset, Spool *out, int max, int &total)
{
  total = 0;
  int given = 0;
  for (bool empty : {false, true})
    for (int i = 0; i < st.count; i++) {
      if ((st.items[i].remainG == 0) != empty || !is_of(st.items[i], material, colour)) continue;
      if (total >= offset && given < max) out[given++] = st.items[i];
      total++;
    }
  return given;
}

int spools_numbered(const SpoolStore &st, int number, int offset, Spool *out, int max, int &total)
{
  static int16_t match[MAX_SPOOLS]; // too much for the stack; only the screen asks, under the lock
  total = 0;
  if (number <= 0) return 0;
  for (int i = 0; i < st.count; i++) {
    int id = st.items[i].id;
    while (id > number) id /= 10;
    if (id == number) match[total++] = (int16_t)i;
  }
  // The shortest is the smallest, so the exact one comes first by itself.
  std::sort(match, match + total, [&](int16_t a, int16_t b) { return st.items[a].id < st.items[b].id; });
  int given = 0;
  for (int i = offset; i < total && given < max; i++) out[given++] = st.items[match[i]];
  return given;
}

bool spools_find(const SpoolStore &st, int id, Spool &out)
{
  if (id <= 0 || !st.items) return false;
  for (int i = 0; i < st.count; i++)
    if (st.items[i].id == id) {
      out = st.items[i];
      return true;
    }
  return false;
}

int spools_materials(const SpoolStore &st, SpoolMaterial *out, int max)
{
  int n = 0;
  for (int i = 0; i < st.count; i++) {
    const char *m = st.items[i].material;
    if (!*m) continue;
    int at = 0;
    while (at < n && strcasecmp(out[at].name, m) != 0) at++;
    if (at == max) continue;
    if (at == n) {
      out[n] = SpoolMaterial();
      snprintf(out[n++].name, sizeof(out[0].name), "%s", m);
    }
    out[at].count++;
  }
  for (int i = 1; i < n; i++) // few enough for this
    for (int j = i; j > 0 && out[j].count > out[j - 1].count; j--) {
      const SpoolMaterial swap = out[j];
      out[j] = out[j - 1];
      out[j - 1] = swap;
    }
  return n;
}

int spools_count_colours(const SpoolStore &st, const char *material, int out[SPOOL_COLOURS])
{
  int all = 0;
  for (int c = 0; c < SPOOL_COLOURS; c++) out[c] = 0;
  for (int i = 0; i < st.count; i++) {
    if (!is_of(st.items[i], material, ANY_COLOUR)) continue;
    all++;
    if (st.items[i].colour != ANY_COLOUR) out[st.items[i].colour]++;
  }
  return all;
}

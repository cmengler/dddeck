#include "bambuddy/text.h"

#include <cstring>
#include <initializer_list>

// ASCII for U+00C0..U+017F (Latin-1 Supplement letters and Latin Extended-A), two characters
// per code point; a space in the second place means "one character".
static const char LATIN[] =
    "A A A A A A AEC E E E E I I I I D N O O O O O x O U U U U Y THss" // C0-DF
    "a a a a a a aec e e e e i i i i d n o o o o o / o u u u u y thy " // E0-FF
    "A a A a A a C c C c C c C c D d D d E e E e E e E e E e G g G g " // 100-11F
    "G g G g H h H h I i I i I i I i I i IJijJ j K k k L l L l L l L " // 120-13F
    "l L l N n N n N n n N n O o O o O o OEoeR r R r R r S s S s S s " // 140-15F
    "S s T t T t T t U u U u U u U u U u U u W w Y y Y Z z Z z Z z s "; // 160-17F

// As copy_ascii, for the first `len` bytes of `src`.
static void copy_ascii_n(char *dst, size_t size, const char *src, size_t len)
{
  if (!size) return;
  size_t o = 0;
  const unsigned char *p = (const unsigned char *)(src ? src : "");
  const unsigned char *end = p + (src ? len : 0);
  while (p < end && *p) {
    char out[3] = {0, 0, 0};
    if (*p < 0x80) {
      out[0] = (*p >= 0x20 && *p != 0x7F) ? (char)*p : ' ';
      p++;
    } else {
      // Decode one UTF-8 sequence; a broken one counts as one unknown character.
      int len = (*p & 0xE0) == 0xC0 ? 2 : (*p & 0xF0) == 0xE0 ? 3 : (*p & 0xF8) == 0xF0 ? 4 : 1;
      uint32_t cp = len == 2 ? (*p & 0x1F) : len == 3 ? (*p & 0x0F) : (*p & 0x07);
      int i = 1;
      for (; i < len && p + i < end && (p[i] & 0xC0) == 0x80; i++) cp = (cp << 6) | (p[i] & 0x3F);
      if (i < len) len = i; // cut short: skip what was there
      p += len;
      if (len == 1) cp = 0;
      if (cp >= 0xC0 && cp <= 0x17F) {
        const char *pair = LATIN + (cp - 0xC0) * 2;
        out[0] = pair[0];
        if (pair[1] != ' ') out[1] = pair[1];
      } else if (cp == 0xA0) {
        out[0] = ' ';
      } else if (cp == 0x2018 || cp == 0x2019) {
        out[0] = '\'';
      } else if (cp == 0x201C || cp == 0x201D) {
        out[0] = '"';
      } else if (cp == 0x2013 || cp == 0x2014) {
        out[0] = '-';
      } else {
        out[0] = '?';
      }
    }
    size_t n = strlen(out);
    if (o + n >= size) break; // whole replacements only
    memcpy(dst + o, out, n);
    o += n;
  }
  dst[o] = 0;
}

void copy_ascii(char *dst, size_t size, const char *src) { copy_ascii_n(dst, size, src, src ? strlen(src) : 0); }

// A file name for the screen. "Dragon_plate_1.gcode.3mf" -> "Dragon_plate_1": the extension
// only costs screen space. It comes off before the name is cut to fit, so a long name never
// ends in half an extension.
void copy_name(char *dst, size_t size, const char *src)
{
  size_t n = src ? strlen(src) : 0;
  for (const char *ext : {".gcode.3mf", ".3mf", ".gcode"}) {
    size_t e = strlen(ext);
    if (n > e && memcmp(src + n - e, ext, e) == 0) {
      n -= e;
      break;
    }
  }
  copy_ascii_n(dst, size, src, n);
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

int bounded_grams(float grams)
{
  if (!(grams >= 0)) return 0;
  return grams > 100000 ? 100000 : (int)(grams + 0.5f);
}

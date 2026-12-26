#include "sim/screen.h"

#include <cstdio>
#include <cstring>

#include "sim/checks.h"
#include "sim/state.h"

std::vector<uint16_t> frame, strip;

void flush_strip(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
  int w = lv_area_get_width(a);
  for (int y = a->y1; y <= a->y2; y++)
    memcpy(&frame[y * screenW + a->x1], px + (y - a->y1) * w * 2, w * 2);
  lv_display_flush_ready(d);
}

static bool write_bmp(const std::string &path)
{
  FILE *f = fopen(path.c_str(), "wb");
  if (!f) return false;
  const uint32_t row = (screenW * 3 + 3) & ~3u, size = 54 + row * screenH; // rows pad to 4 bytes
  uint8_t h[54] = {'B', 'M'};
  auto put = [&](int at, uint32_t v) { memcpy(h + at, &v, 4); };
  put(2, size);
  put(10, 54);
  put(14, 40);
  put(18, screenW);
  put(22, screenH);
  h[26] = 1;
  h[28] = 24;
  put(34, row * screenH);
  fwrite(h, 1, 54, f);

  const uint8_t pad[3] = {0, 0, 0};
  for (int y = screenH - 1; y >= 0; y--) {
    for (int x = 0; x < screenW; x++) {
      uint16_t p = frame[y * screenW + x];
      uint8_t r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
      uint8_t bgr[3] = {(uint8_t)(b << 3 | b >> 2), (uint8_t)(g << 2 | g >> 4), (uint8_t)(r << 3 | r >> 2)};
      fwrite(bgr, 1, 3, f);
    }
    fwrite(pad, 1, row - screenW * 3, f);
  }
  fclose(f);
  return true;
}

lv_display_t *shotDisplay;

bool save(const std::string &dir, const char *name)
{
  std::string path = dir + "/" + name + ".bmp";
  if (!write_bmp(path)) {
    fprintf(stderr, "can't write %s\n", path.c_str());
    return false;
  }
  checks_run(name);
  checks_overlay_show();
  lv_refr_now(shotDisplay);
  bool ok = write_bmp(dir + "/targets/" + name + ".bmp");
  checks_overlay_hide();
  lv_refr_now(shotDisplay);
  if (!ok) {
    fprintf(stderr, "can't write into %s/targets\n", dir.c_str());
    return false;
  }
  lv_mem_monitor_t m;
  lv_mem_monitor(&m);
  printf("%s  led=%c%c%c  backlight %d%%  lvgl mem %u now, peak %u of %u\n", path.c_str(), ledR ? 'R' : '-',
         ledG ? 'G' : '-', ledB ? 'B' : '-', backlight, (unsigned)(m.total_size - m.free_size), (unsigned)m.max_used,
         (unsigned)m.total_size);
  fflush(stdout);
  return true;
}

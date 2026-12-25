#include "fonts.h"
#include "ui/480x272/ui_internal.h"

static const lv_font_t *pick(int want, const lv_font_t *const *fonts, const int *sizes, int n)
{
  const lv_font_t *best = fonts[0];
  int bestDiff = want > sizes[0] ? want - sizes[0] : sizes[0] - want;
  for (int i = 1; i < n; i++) {
    int diff = want > sizes[i] ? want - sizes[i] : sizes[i] - want;
    if (diff < bestDiff) {
      best = fonts[i];
      bestDiff = diff;
    }
  }
  return best;
}

const lv_font_t *sora_font(int weight, int mockPx)
{
  int want = (mockPx * ui.h + 136) / 272;
  if (want < 1) want = 1;
  if (weight == 400) {
    static const lv_font_t *f[] = {&sora_400_11, &sora_400_12, &sora_400_13, &sora_400_14};
    static const int s[] = {11, 12, 13, 14};
    return pick(want, f, s, 4);
  }
  if (weight == 600) {
    static const lv_font_t *f[] = {&sora_600_10, &sora_600_11, &sora_600_12, &sora_600_13, &sora_600_14, &sora_600_15, &sora_600_16, &sora_600_17};
    static const int s[] = {10, 11, 12, 13, 14, 15, 16, 17};
    return pick(want, f, s, 8);
  }
  static const lv_font_t *f[] = {&sora_700_11, &sora_700_12, &sora_700_13, &sora_700_14, &sora_700_17,
                                &sora_700_22, &sora_700_24, &sora_700_28, &sora_700_34};
  static const int s[] = {11, 12, 13, 14, 17, 22, 24, 28, 34};
  return pick(want, f, s, 9);
}

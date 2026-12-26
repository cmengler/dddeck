#include "ui/fonts.h"
#include "ui/metrics.h"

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

// The Sora face of `weight` (400, 600 or 700) closest to `mockPx` scaled to this screen.
static const lv_font_t *sora_font(int weight, int mockPx)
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

const lv_font_t *font_of(Text style)
{
  switch (style) {
  case Text::Percent:      return sora_font(700, 34);
  case Text::Statement:    return sora_font(700, 28);
  case Text::Question:     return sora_font(700, 24);
  case Text::Headline:     return sora_font(700, 22);
  case Text::Title:        return sora_font(700, 17);
  case Text::RowTitle:     return sora_font(700, 14);
  case Text::CellTitle:    return sora_font(700, 13);
  case Text::Mark:         return sora_font(700, 12);
  case Text::Pill:         return sora_font(700, 11);
  case Text::Button:       return sora_font(600, 17);
  case Text::ButtonMedium: return sora_font(600, 16);
  case Text::ButtonSmall:  return sora_font(600, 15);
  case Text::Value:        return sora_font(600, 14);
  case Text::Label:        return sora_font(600, 13);
  case Text::LabelSmall:   return sora_font(600, 12);
  case Text::LabelTiny:    return sora_font(600, 11);
  case Text::Caps:         return sora_font(600, 10);
  case Text::Body:         return sora_font(400, 14);
  case Text::BodySmall:    return sora_font(400, 13);
  case Text::Hint:         return sora_font(400, 12);
  case Text::Caption:      break;
  }
  return sora_font(400, 11);
}

const lv_font_t *symbol_font() { return &lv_font_montserrat_14; }

// The Montserrat sizes built into this firmware (LV_FONT_MONTSERRAT_nn in the build flags),
// smallest first.
static const struct {
  int size;
  const lv_font_t *font;
} built[] = {
    {14, &lv_font_montserrat_14},
    {16, &lv_font_montserrat_16},
    {22, &lv_font_montserrat_22},
    {32, &lv_font_montserrat_32},
};

const lv_font_t *plain_font(int units)
{
  const int want = px(units), count = sizeof(built) / sizeof(built[0]);
  const lv_font_t *best = built[0].font;
  for (int i = 1; i < count; i++)
    if (built[i].size <= want) best = built[i].font;
  return best;
}

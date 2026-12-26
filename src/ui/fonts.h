// Sora faces for the 480x272 screens. Sizes are mockup pixels.
#pragma once
#include <lvgl.h>
#include "ui/theme.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const lv_font_t sora_400_11, sora_400_12, sora_400_13, sora_400_14;
extern const lv_font_t sora_600_10, sora_600_11, sora_600_12, sora_600_13, sora_600_14, sora_600_15, sora_600_16, sora_600_17;
extern const lv_font_t sora_700_11, sora_700_12, sora_700_13, sora_700_14, sora_700_17, sora_700_22, sora_700_24, sora_700_28, sora_700_34;

#ifdef __cplusplus
}
#endif

const lv_font_t *font_of(Text style);
const lv_font_t *symbol_font(); // Montserrat, which has the arrows (LV_SYMBOL_*) that Sora lacks
// Montserrat in units: the biggest built-in size that is no taller, or the smallest there is.
const lv_font_t *plain_font(int units);

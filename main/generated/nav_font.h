#pragma once
#include "lvgl.h"

/* Montserrat with the Vietnamese letters LVGL's own copies leave out, for street names.
 * Baked by tools/bake_nav_font.py. */
extern const lv_font_t nav_font_20;
extern const lv_font_t nav_font_16;
/* "-", ".", "/" and 0 to 9, for the speed and the speed limit. */
extern const lv_font_t nav_digits_68;
extern const lv_font_t nav_digits_32;

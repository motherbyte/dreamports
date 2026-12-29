/*
 * Pure C11 Monocraft font renderer over baked glyph alpha atlases.
 * Zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DP_LAUNCHER_FONT_H
#define DP_LAUNCHER_FONT_H

#include <stddef.h>
#include <stdint.h>

typedef enum dp_font_style {
  DP_FONT_SM = 0,
  DP_FONT_MD = 1,
  DP_FONT_MD_BOLD = 2,
  DP_FONT_LG_BOLD = 3,
  /* the main screen's sizes, named by their pixels: a letter of these is not a whole number of pixels wide */
  DP_FONT_11 = 4,
  DP_FONT_11_5 = 5,
  DP_FONT_12_BOLD = 6,
  DP_FONT_13_5 = 7,
  DP_FONT_13_5_BOLD = 8,
  DP_FONT_14 = 9,
  DP_FONT_14_BOLD = 10,
  /* Settings' names and title */
  DP_FONT_15 = 11,
  DP_FONT_24 = 12,
  /* a game's page: its name, its name on a phone, its boxes' headings, and what an extra needs */
  DP_FONT_30 = 13,
  DP_FONT_22 = 14,
  DP_FONT_16 = 15,
  DP_FONT_12_5 = 16,
  /* L and R beside the tabs on a narrow window, drawn a third of a pixel to the right, where the site's stand */
  DP_FONT_11_BOLD_SHOULDER = 17,
  DP_FONT_STYLE_COUNT = 18
} dp_font_style;

int dp_font_line_height(dp_font_style style);
/*
 * Where to draw a line of `style` so that it stands where a browser puts it in a line box `line` high (CSS
 * line-height): the browser's half of what is left (rounded down) and its ascent, less the letters' own baseline.
 * Add it to the line box's top.
 */
int dp_font_line_top(dp_font_style style, int line);
int dp_font_measure(dp_font_style style, const char *utf8);
/* How far below the `y` a line of `style` is drawn at its letters stand on: add it to that `y` for the baseline. */
int dp_font_baseline(dp_font_style style);
int dp_font_measure_n(dp_font_style style, const char *utf8, size_t max_bytes);

/**
 * Measures tight visible ink bounds `[out_x0, out_x1) x [out_y0, out_y1)` relative to the
 * `(x, y)` draw origin of `dp_font_draw(style, utf8)`. Outputs zeroes when `utf8` has no ink.
 */
void dp_font_ink_bounds(dp_font_style style, const char *utf8,
                        int *out_x0, int *out_x1, int *out_y0, int *out_y1);

/* The width of one letter of `style` in pixels, which the site's rules call 1ch. */
double dp_font_ch(dp_font_style style);

void dp_font_draw(uint32_t *fb, int fb_w, int fb_h, int x, int y,
                  dp_font_style style, uint32_t rgba, const char *utf8);

void dp_font_draw_clipped(uint32_t *fb, int fb_w, int fb_h, int x, int y,
                          int max_w, dp_font_style style, uint32_t rgba,
                          const char *utf8);

int dp_font_draw_wrapped(uint32_t *fb, int fb_w, int fb_h, int x, int y,
                         int max_w, int max_lines, int line_gap,
                         dp_font_style style, uint32_t rgba, const char *utf8);

#endif

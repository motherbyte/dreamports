/*
 * Dreamports light and dark palettes and theme resolution for the native
 * launcher. Zero SDL3 dependencies; MIT licensed.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_THEME_H
#define DREAMPORTS_LAUNCHER_THEME_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum dp_theme_pref {
  DP_THEME_SYSTEM = 0,
  DP_THEME_LIGHT = 1,
  DP_THEME_DARK = 2
} dp_theme_pref;

typedef enum dp_system_theme {
  DP_SYSTEM_THEME_UNKNOWN = 0,
  DP_SYSTEM_THEME_LIGHT = 1,
  DP_SYSTEM_THEME_DARK = 2
} dp_system_theme;

typedef enum dp_theme_mode {
  DP_THEME_MODE_LIGHT = 0,
  DP_THEME_MODE_DARK = 1
} dp_theme_mode;

typedef enum dp_contrast_mode {
  DP_CONTRAST_NORMAL = 0,
  DP_CONTRAST_MORE = 1
} dp_contrast_mode;

/** Dreamports RGBA8888 (R in lowest byte) UI palette matching dreamports.net. */
typedef struct dp_theme_palette {
  uint32_t page;
  uint32_t paper;
  uint32_t hover;
  uint32_t line;
  uint32_t sky;
  uint32_t blue;
  uint32_t ink;
  uint32_t dim;
  uint32_t chip;
  uint32_t on_chip;
  uint32_t act;
  uint32_t on_act;
  uint32_t card;
  uint32_t card_dim;
  uint32_t focus;
  uint32_t ok;
  uint32_t warn;
  uint32_t err;
  uint32_t listen_bg;
  uint32_t listen_fg;
  uint32_t faint;
  uint32_t tint;
  uint32_t hollow;
  uint32_t page_glow;
  uint32_t mk_b1;
  uint32_t mk_b2;
  uint32_t mk_b3;
  float glow_o;
} dp_theme_palette;

/** Parses `"system"`, `"light"`, or `"dark"` (case-insensitive). Unknown values default to System (`*out_ok = 0`). */
dp_theme_pref dp_theme_pref_parse(const char *s, int *out_ok);

/** Returns canonical lowercase identifier (`"system"`, `"light"`, or `"dark"`). */
const char *dp_theme_pref_id(dp_theme_pref pref);

/** Returns display label (`"System"`, `"Light"`, or `"Dark"`). */
const char *dp_theme_pref_label(dp_theme_pref pref);

/** Cycles theme preference: System -> Light -> Dark -> System. */
dp_theme_pref dp_theme_pref_next(dp_theme_pref pref);

/** Parses `"light"`, `"dark"`, or `"unknown"` (case-insensitive). Unknown strings return UNKNOWN (`*out_ok = 0`). */
dp_system_theme dp_system_theme_parse(const char *s, int *out_ok);

/** Resolves effective Light or Dark mode from player preference and OS theme (unknown OS defaults cleanly to Light). */
dp_theme_mode dp_theme_resolve(dp_theme_pref pref, dp_system_theme sys_theme);

/** Sets the active contrast preference honored by dp_theme_palette_for(). */
void dp_theme_set_contrast(dp_contrast_mode contrast);

/** Returns the active contrast preference. */
dp_contrast_mode dp_theme_get_contrast(void);

/** Returns the Dreamports RGBA palette for `mode` and explicit `contrast`. */
const dp_theme_palette *dp_theme_palette_ex(dp_theme_mode mode, dp_contrast_mode contrast);

/** Returns the Dreamports RGBA palette for `mode`, honoring dp_theme_get_contrast(). */
const dp_theme_palette *dp_theme_palette_for(dp_theme_mode mode);

/** Extracts 8-bit RGB channels from an RGBA8888 little-endian color word. */
void dp_theme_rgba_to_rgb(uint32_t rgba, uint8_t *r, uint8_t *g, uint8_t *b);

/** Native game pixel scaling preference (`1x..4x`, largest integer fit, or stretched fit). */
typedef enum dp_display_scale {
  DP_DISPLAY_SCALE_LEGACY = 0,
  DP_DISPLAY_SCALE_1X = 1,
  DP_DISPLAY_SCALE_2X = 2,
  DP_DISPLAY_SCALE_3X = 3,
  DP_DISPLAY_SCALE_4X = 4,
  DP_DISPLAY_SCALE_AUTO = 5,
  DP_DISPLAY_SCALE_FIT = 6
} dp_display_scale;

/** Returns canonical lowercase identifier (`"1x"`, `"2x"`, `"3x"`, `"4x"`, `"auto"`, `"fit"`). */
const char *dp_display_scale_id(int scale);

/** Returns display label (`"1x"`, `"2x"`, `"3x"`, `"4x"`, `"Auto"`, `"Fit"`). */
const char *dp_display_scale_label(int scale);

/** Parses scale identifier or integer; unknown strings return DP_DISPLAY_SCALE_1X (`*out_ok = 0`). */
int dp_display_scale_parse(const char *s, int *out_ok);

/** Cycles display scale forward: 1x -> 2x -> 3x -> 4x -> Auto -> Fit -> 1x. */
int dp_display_scale_next(int scale);

/** Cycles display scale backward. */
int dp_display_scale_prev(int scale);

/**
 * What a system asks for on a screen (`system_scale`, 1 when it asks for nothing), to the nearest quarter: 1.25 where
 * everything is to be a quarter larger. A game's picked size counts in it, so `1x` takes as much of a screen that asks
 * for twice the size as of one that asks for nothing.
 */
float dp_screen_scale_step(float system_scale);

/**
 * How many of the window's pixels one pixel of a menu takes: what the system asks for on its screen, or what a window
 * as large as a 4K screen needs when that is more. Never so much that a menu would have less than 360 by 400 of its own
 * pixels, and always enough for it to need no more than the 3840 by 2160 one is drawn at.
 */
float dp_menu_scale_for(int win_w, int win_h, float system_scale);

/** A window's side in a menu's own pixels at `menu_scale`, a last pixel cut by the window's edge counted. */
int dp_menu_side(int win_side, float menu_scale);

/**
 * Computes centered destination rectangle for `game_w x game_h` inside `win_w x win_h`
 * using `display_scale` (falling back to `integer_scale ? AUTO : FIT` when LEGACY).
 * A picked scale (`1x` to `4x`) counts in steps of `screen_step` (`dp_screen_scale_step`) and comes to a whole number of
 * the window's pixels; Auto takes the largest whole number of them that fits.
 */
void dp_display_scale_rect(
  int win_w,
  int win_h,
  int game_w,
  int game_h,
  int display_scale,
  int integer_scale,
  float screen_step,
  float *out_x,
  float *out_y,
  float *out_w,
  float *out_h
);

/**
 * Computes dynamic widescreen frame dimensions for `(base_w, base_h)` up to `(max_w, max_h)`
 * inside `(win_w, win_h)` at the active display scale (matching Web `fitScreen()`).
 */
void dp_display_wideview_size(
  int win_w,
  int win_h,
  int base_w,
  int base_h,
  int max_w,
  int max_h,
  int display_scale,
  int integer_scale,
  float screen_step,
  int *out_w,
  int *out_h
);

/**
 * How the launcher's window stands, as the system counts it: the size and place it has when it is neither maximized
 * nor in full screen, and whether it is one of the two now.
 */
typedef struct dp_window_place {
  int width; /* 0 when none is known, and the first size is chosen */
  int height;
  int has_place; /* 0 where no place is known, as under Wayland, which places windows itself */
  int x;
  int y;
  int maximized;
  int fullscreen;
} dp_window_place;

/** One screen's room for windows, as the system counts it. */
typedef struct dp_screen_room {
  int x;
  int y;
  int w;
  int h;
} dp_screen_room;

/**
 * Makes a remembered `place` one that can be reached on the screens there are, the main one first: no larger than its
 * screen, and with no place of its own when its top would be out of reach, so the system puts it in view.
 */
void dp_window_place_fit(dp_window_place *place, const dp_screen_room *screens, int count);

#ifdef __cplusplus
}
#endif

#endif

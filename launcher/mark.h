/*
 * Pure-C11 Dreamports La Plata dolphin mark rasterizer, launch transitions
 * (Pixels, Power, Dive), and subtle menu sound synthesis. Zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_MARK_H
#define DREAMPORTS_LAUNCHER_MARK_H

#include <stdint.h>
#include "media.h"
#include "theme.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum dp_logo_pose {
  DP_LOGO_POSE_LEAP = 0,
  DP_LOGO_POSE_JUMP = 1,
  DP_LOGO_POSE_SLEEP = 2
} dp_logo_pose;

typedef enum dp_logo_colour {
  DP_LOGO_COLOUR_DEEP = 0,
  DP_LOGO_COLOUR_SOFT = 1,
  DP_LOGO_COLOUR_LAGOON = 2
} dp_logo_colour;

typedef enum dp_transition_kind {
  DP_TRANSITION_PIXELS = 0,
  DP_TRANSITION_POWER = 1,
  DP_TRANSITION_DIVE = 2,
  DP_TRANSITION_FADE = 3 /* Calm's plain fade through night, and Dive's with no picture to fly: never a setting */
} dp_transition_kind;

typedef enum dp_motion_pref {
  DP_MOTION_FULL = 0,
  DP_MOTION_CALM = 1
} dp_motion_pref;

typedef enum dp_fx_phase {
  DP_FX_COVER = 0,
  DP_FX_REVEAL = 1,
  DP_FX_HIDE = 2,
  DP_FX_UNCOVER = 3
} dp_fx_phase;

typedef enum dp_ui_sound_kind {
  DP_UI_SND_MOVE = 0,
  DP_UI_SND_OPEN = 1,
  DP_UI_SND_CLOSE = 2,
  DP_UI_SND_TICK = 3,
  DP_UI_SND_EDGE = 4,
  DP_UI_SND_EMPTY = 5,
  DP_UI_SND_FILTER_NEXT = 6,
  DP_UI_SND_FILTER_PREV = 7,
  DP_UI_SND_ON = 8,
  DP_UI_SND_OFF = 9,
  DP_UI_SND_UNLOCK = 10,
  DP_UI_SND_COUNT = 11,
  DP_UI_SND_SELECT = DP_UI_SND_OPEN,
  DP_UI_SND_BACK = DP_UI_SND_CLOSE,
  DP_UI_SND_TOGGLE = DP_UI_SND_TICK
} dp_ui_sound_kind;

dp_logo_pose dp_logo_pose_parse(const char *s, int *out_ok);
const char *dp_logo_pose_id(dp_logo_pose p);
const char *dp_logo_pose_label(dp_logo_pose p);

dp_logo_colour dp_logo_colour_parse(const char *s, int *out_ok);
const char *dp_logo_colour_id(dp_logo_colour c);
const char *dp_logo_colour_label(dp_logo_colour c);

dp_transition_kind dp_transition_parse(const char *s, int *out_ok);
const char *dp_transition_id(dp_transition_kind t);
const char *dp_transition_label(dp_transition_kind t);

dp_motion_pref dp_motion_parse(const char *s, int *out_ok);
const char *dp_motion_id(dp_motion_pref m);
const char *dp_motion_label(dp_motion_pref m);

/**
 * Renders the La Plata dolphin mark cleanly at `(x, y)` inside a `size x size` box
 * matching `src/lib/mark.ts`, `src/lib/mark-poses.ts`, and `src/styles/global.css`.
 * When `alone` is non-zero, stars, drops, and waves are omitted for compact UI headers.
 */
void dp_mark_draw(
  uint32_t *dst,
  int dst_w,
  int dst_h,
  int x,
  int y,
  int size,
  dp_logo_pose pose,
  dp_logo_colour colour,
  dp_theme_mode mode,
  int alone
);

/**
 * Gives `pal` the picked logo colour's blues, as `:root[data-logo-colour]` in `src/styles/tokens.css` gives the
 * whole page the logo's colours: the systems' drawings in the row take them (`.sys-icon` in `src/styles/global.css`).
 */
void dp_mark_tint_palette(dp_theme_palette *pal, dp_logo_colour colour, dp_theme_mode mode);

/**
 * Settings dolphin shape-morph and colour-flow engine matching `src/scripts/mark-morph.ts`
 * (760 ms edge-angle body bend + inner-part riding + eye-to-lid close + tail fluke rigid fit
 * on Full motion, 150 ms fade-out / 140 ms fade-in on Calm motion) and `src/styles/global.css`
 * (500 ms CSS ease colour flow on Full motion).
 */
typedef struct dp_mark_morph dp_mark_morph;

dp_mark_morph *dp_mark_morph_create(dp_logo_pose pose, dp_logo_colour colour, dp_theme_mode mode);
void dp_mark_morph_destroy(dp_mark_morph *m);
void dp_mark_morph_set(
  dp_mark_morph *m,
  dp_logo_pose pose,
  dp_logo_colour colour,
  dp_theme_mode mode,
  dp_motion_pref motion
);
void dp_mark_morph_tick(dp_mark_morph *m, uint32_t dt_ms);
int dp_mark_morph_active(const dp_mark_morph *m);
void dp_mark_morph_draw(
  dp_mark_morph *m,
  uint32_t *dst,
  int dst_w,
  int dst_h,
  int x,
  int y,
  int size
);

/** How long one move of a transition lasts, in ms, as `src/scripts/launch-transitions.ts` has it. */
uint32_t dp_transition_ms(dp_transition_kind kind, dp_fx_phase phase);

/**
 * Renders one animation frame of a launch/return transition (`Pixels`, `Power`, `Dive`, or Calm's fade)
 * matching `src/scripts/launch-transitions.ts` without mutating caller source buffers. `t` is how far
 * through the move it is, 0 to 1 of `dp_transition_ms()`. The card is the game's picture on the menu, which
 * Dive flies, and `ground` the page's own colour, which shows as Dive dims the menu.
 */
void dp_transition_render(
  uint32_t *dst,
  int width,
  int height,
  const uint32_t *menu_frame,
  const uint32_t *game_frame,
  const dp_media_frame *card_preview,
  int card_x,
  int card_y,
  int card_w,
  int card_h,
  uint32_t ground,
  dp_transition_kind kind,
  dp_fx_phase phase,
  float t
);

/**
 * The game's half of a transition, as a layer to lay over the whole window while the game shows under it:
 * `DP_FX_REVEAL` takes night off the game once it has drawn, and `DP_FX_HIDE` puts it back as the game is quit
 * (`reveal` and `hide` in `src/scripts/launch-transitions.ts`). Writes RGBA with alpha, clear where the game shows.
 * `picture` is what Dive flew to the middle, if it flew one; `t` is 0 to 1 of `dp_transition_ms()`.
 */
void dp_transition_layer(
  uint32_t *dst,
  int width,
  int height,
  const dp_media_frame *picture,
  dp_transition_kind kind,
  dp_fx_phase phase,
  float t
);

/**
 * Synthesizes a subtle click-free stereo UI chime into `out_l`/`out_r` at `sample_rate`.
 * Returns the number of stereo frames written (`<= max_frames`).
 */
int dp_ui_sound_synth(
  dp_ui_sound_kind kind,
  double sample_rate,
  float *out_l,
  float *out_r,
  int max_frames
);

#ifdef __cplusplus
}
#endif

#endif

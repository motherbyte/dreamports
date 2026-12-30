/*
 * Pure-C11 docked 4x10 pixel-art Controller On-Screen Keyboard (OSK) for
 * Dreamports catalog search. Zero SDL3 headers, zero per-frame allocations.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_OSK_UI_H
#define DREAMPORTS_LAUNCHER_OSK_UI_H

#include "mark.h"
#include "setup_ui.h"
#include "theme.h"
#include "ui_draw.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum dp_osk_result {
  DP_OSK_RES_NONE = 0,
  DP_OSK_RES_CHAR = 1,      /* out_utf8 populated */
  DP_OSK_RES_BACKSPACE = 2,
  DP_OSK_RES_CLEAR = 3,
  DP_OSK_RES_DONE = 4,
  DP_OSK_RES_CANCEL = 5
} dp_osk_result;

typedef struct dp_osk_ui {
  int open;
  int page;        /* 0 = alpha, 1 = digits/symbols */
  int row;         /* 0..3 */
  int col;         /* 0..9 */
  int hover_row;
  int hover_col;
  int mouse_down;
  uint32_t anim_ms; /* 0..180ms slide-up, instant under Calm */
  int last_sound;
} dp_osk_ui;

/** Initializes OSK state closed on the alpha page at row 0, col 0. */
void dp_osk_ui_init(dp_osk_ui *osk);

/** Opens or closes the docked OSK, sliding up in 180 ms (instant under Calm motion). */
void dp_osk_ui_set_open(dp_osk_ui *osk, int open, dp_motion_pref motion);

/** Advances the OSK slide-up transition clock by `dt_ms` milliseconds. */
void dp_osk_ui_tick(dp_osk_ui *osk, uint32_t dt_ms);

/** Returns 1 while the OSK open transition is still sliding (0 when settled or closed). */
int dp_osk_ui_is_animating(const dp_osk_ui *osk);

/** Returns the docked OSK panel height for viewport `(vp_w, vp_h)`. */
int dp_osk_ui_height(int vp_w, int vp_h);

/** Returns 1 if `(x, y)` lies inside the docked OSK panel bounds when open. */
int dp_osk_ui_contains_point(const dp_osk_ui *osk, int vp_w, int vp_h, int bottom_y, int x, int y);

/**
 * Processes one frame of D-pad/keyboard/mouse input on the docked OSK.
 * Sets `osk->last_sound` to a `dp_ui_sound_kind` or -1, writes UTF-8 into `out_utf8`
 * when returning `DP_OSK_RES_CHAR`, and returns one of `DP_OSK_RES_*`.
 */
dp_osk_result dp_osk_ui_step_input(
  dp_osk_ui *osk,
  int vp_w,
  int vp_h,
  int bottom_y,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  char out_utf8[8]
);

/** Renders the docked 4x10 pixel-art OSK directly above `bottom_y`. */
void dp_osk_ui_render(
  const dp_osk_ui *osk,
  uint32_t *fb,
  int vp_w,
  int vp_h,
  int bottom_y,
  dp_ui_input_mode input_mode,
  const dp_theme_palette *pal
);

#ifdef __cplusplus
}
#endif

#endif

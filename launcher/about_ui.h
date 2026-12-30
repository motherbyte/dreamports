/*
 * Pure-C11 Dreamports About screen matching src/components/AboutCard.astro
 * and src/styles/global.css (.card-about, .about, .about-nav, .about-text):
 * two-column layout with the 9-section nav rail on the left and scrollable prose
 * on the right, shared top/bottom bars, direct jump to #privacy, clickable links,
 * and staggered open/close view transitions. Zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_ABOUT_UI_H
#define DREAMPORTS_LAUNCHER_ABOUT_UI_H

#include <stdint.h>
#include "mark.h"
#include "setup_ui.h"
#include "theme.h"
#include "ui_draw.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_ABOUT_UI_WIDTH DP_SETUP_WIDTH
#define DP_ABOUT_UI_HEIGHT DP_SETUP_HEIGHT

typedef enum dp_about_section {
  DP_ABOUT_SEC_DREAMPORT = 0,
  DP_ABOUT_SEC_OWN_GAME = 1,
  DP_ABOUT_SEC_LEGAL = 2,
  DP_ABOUT_SEC_RIGHTS = 3,
  DP_ABOUT_SEC_PUBLISHERS = 4,
  DP_ABOUT_SEC_LABELS = 5,
  DP_ABOUT_SEC_PRIVACY = 6,
  DP_ABOUT_SEC_CREDITS = 7,
  DP_ABOUT_SEC_CONTACT = 8,
  DP_ABOUT_SEC_COUNT = 9
} dp_about_section;

typedef enum dp_about_action {
  DP_ABOUT_ACT_NONE = 0,
  DP_ABOUT_ACT_BACK = 1,
  DP_ABOUT_ACT_TOGGLE_SOUND = 2,
  DP_ABOUT_ACT_OPEN_URL = 3,
  DP_ABOUT_ACT_OPEN_PROFILE = 4,
  DP_ABOUT_ACT_THEME = 5
} dp_about_action;

typedef struct dp_about_ui {
  uint32_t pixels[DP_ABOUT_UI_WIDTH * DP_ABOUT_UI_HEIGHT];
  int vp_w;
  int vp_h;
  uint32_t *dyn_pixels;
  int dyn_cap;
  dp_ui_bg_cache bg_cache;
  int active_sec;
  int scroll_px;
  int max_scroll;
  double scroll_vis;
  int last_scroll_target;
  int scroll_ticked;
  int nav_scroll;
  int strip_scroll;
  uint32_t scroll_thumb_ms;
  uint32_t hover_anim_ms;
  int prev_hover_x;
  int prev_hover_y;
  uint32_t *strip_pixels;
  int strip_cap;
  int strip_dragging;
  int strip_drag_moved;
  int strip_drag_start_x;
  int strip_drag_start_scroll;
  int focus_link;       /* -1 = nav rail focused, >= 0 = inline link index focused */
  int focus_back;       /* 1 = bottom-left Back corner focused */
  int pending_jump_sec; /* >= 0 to scroll to that section on next layout */
  int keyed;
  int hover_x;
  int hover_y;
  int mouse_down;
  int last_sound;
  dp_theme_pref theme_pref;
  dp_theme_mode theme_mode;
  dp_motion_pref motion;
  dp_ui_input_mode input_mode;
  dp_logo_pose logo_pose;
  dp_logo_colour logo_colour;
  int menu_sounds;
  int pad_connected;
  char open_url[512];
  dp_ui_fade_buf fade_buf;
  /* site-matching view open/close transition (0 settled, 1 opening, 2 closing, 3 closed) */
  int view_phase;
  uint32_t view_ms;
  uint32_t open_ms;
  dp_motion_pref anim_motion;
  uint32_t *underlay_pixels;
  int underlay_w;
  int underlay_h;
  /* the menu as it was drawn, with no labels behind it, so the labels fade on their own clock (.labels) */
  uint32_t *bare_pixels;
  /* how strongly the labels showed as the view began to go, for the menu to bring them back from */
  double labels_from;
  uint32_t *layer_pixels;
  int layer_cap;
  dp_ui_underlay_pics under_pics; /* the menu under the screen, for the graphics card */
  /* the screen before any of its parts is laid, so each part comes in by itself */
  uint32_t *base_pixels;
  int base_cap;
} dp_about_ui;

/** Initializes the About screen cleanly. */
void dp_about_ui_init(dp_about_ui *ui);

/** Frees any dynamic native-resolution framebuffer and cached background on `ui`. */
void dp_about_ui_free(dp_about_ui *ui);

/** Sets the native viewport size (in pixels) used for rendering and hit-testing. */
void dp_about_ui_set_viewport(dp_about_ui *ui, int w, int h);

/** Updates the active theme preference and resolved mode. */
void dp_about_ui_set_theme(dp_about_ui *ui, dp_theme_pref pref, dp_theme_mode mode);

/** Updates the active input hint mode (keys, controller, or touch). */
void dp_about_ui_set_input_mode(dp_about_ui *ui, dp_ui_input_mode mode);

/** Updates the shared top bar state (dolphin logo pose/colour, menu sounds, controller indicator). */
void dp_about_ui_set_bar(
  dp_about_ui *ui,
  dp_logo_pose pose,
  dp_logo_colour colour,
  int menu_sounds,
  int pad_connected
);

/** Sets whether keyboard/gamepad focus outlines should be shown on entry. */
void dp_about_ui_set_keyed(dp_about_ui *ui, int keyed);

/** Updates the active motion preference (Full vs Calm) for smooth scrolling. */
void dp_about_ui_set_motion(dp_about_ui *ui, dp_motion_pref motion);

/** Returns the last UI sound cue emitted by the screen (`dp_ui_sound_kind`), or -1 if none. */
int dp_about_ui_last_sound(const dp_about_ui *ui);

/** Jumps immediately to `sec` (`DP_ABOUT_SEC_*`), scrolling the prose column to it. */
void dp_about_ui_jump_section(dp_about_ui *ui, dp_about_section sec);

/** Sets whether the primary mouse button is currently held down (for 2px :active press feel). */
void dp_about_ui_set_mouse_down(dp_about_ui *ui, int mouse_down);

/** Starts the site-matching open transition from an optional `w x h` menu underlay snapshot. */
void dp_about_ui_begin_open(
  dp_about_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
);

/** Starts the site-matching close transition. */
void dp_about_ui_begin_close(dp_about_ui *ui, dp_motion_pref motion);

/** Gives the view the menu it opened over with no labels behind it (`w x h`, as the menu given to it to open over),
    so the labels fade on their own clock as the site's `.labels` do; without it they fade with the menu. */
void dp_about_ui_set_bare_underlay(dp_about_ui *ui, const uint32_t *bare, int w, int h);

/** Advances the open/close transition by `dt_ms` milliseconds. */
void dp_about_ui_tick(dp_about_ui *ui, uint32_t dt_ms);

/** Returns 1 once a closing animation started by `dp_about_ui_begin_close` has completed. */
int dp_about_ui_close_done(const dp_about_ui *ui);

/** Returns 1 while the About screen has active motion (view transition, smooth scroll, or scroll thumb fade). */
int dp_about_ui_is_animating(const dp_about_ui *ui);

/** Scrolls the prose column by mouse wheel notches (`wheel_y > 0` scrolls up). */
int dp_about_ui_scroll_wheel(dp_about_ui *ui, int wheel_y);

/** Scrolls the narrow horizontal section strip by `wheel_x_px` pixels (>0 scrolls right). Returns 1 when changed. */
int dp_about_ui_scroll_wheel_x(dp_about_ui *ui, float wheel_x_px);

/** Scrolls the prose column vertically by `dy` pixels. Returns 1 when changed. */
int dp_about_ui_scroll_pixels(dp_about_ui *ui, int dy);

/** Renders the About screen and fills `out_frame`. */
void dp_about_ui_render(dp_about_ui *ui, dp_frame *out_frame);

/** Handles one frame of keyboard, controller, and mouse input. Returns `DP_ABOUT_ACT_*`. */
int dp_about_ui_step_input(
  dp_about_ui *ui,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked
);

#ifdef __cplusplus
}
#endif

#endif

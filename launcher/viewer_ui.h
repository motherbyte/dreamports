/*
 * Interactive pixel-font split-pane Asset Viewer UI for the Dreamports native
 * launcher, matching launcher/settings_ui.c and src/styles/global.css. Renders
 * at native window resolution with zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_VIEWER_UI_H
#define DREAMPORTS_LAUNCHER_VIEWER_UI_H

#include "mark.h"
#include "setup_ui.h"
#include "theme.h"
#include "ui_draw.h"
#include "viewer.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_VIEWER_UI_WIDTH DP_SETUP_WIDTH
#define DP_VIEWER_UI_HEIGHT DP_SETUP_HEIGHT

typedef enum dp_viewer_ui_action {
  DP_VIEWER_ACT_NONE = 0,
  DP_VIEWER_ACT_BACK = 1,
  DP_VIEWER_ACT_THEME = 2,
  DP_VIEWER_ACT_PICK_FILE = 3,
  DP_VIEWER_ACT_TOGGLE_PLAY = 4,
  DP_VIEWER_ACT_STOP_AUDIO = 5,
  DP_VIEWER_ACT_UPDATE_SHEET = 6,
  DP_VIEWER_ACT_SOUND = 7
} dp_viewer_ui_action;

typedef struct dp_viewer_ui {
  uint32_t pixels[DP_VIEWER_UI_WIDTH * DP_VIEWER_UI_HEIGHT];
  int vp_w;
  int vp_h;
  uint32_t *dyn_pixels;
  int dyn_cap;
  dp_ui_bg_cache bg_cache;
  int part_idx;
  int part_scroll;
  int fact_scroll;
  int zoom;
  int pic_scroll_x;
  int pic_scroll_y;
  int sound_idx;
  int sound_scroll;
  int pull_on;    /* what a finger pulls: 1 the list of parts, 2 what is shown of the picked one */
  int pull_rest;  /* how far it pulled a list short of its next row */
  int lists_free; /* a finger moved a list, which may leave what is picked out of sight until a key is pressed */
  int playing_sound;
  int palette_idx;
  int bpp_mode;
  uint32_t offset_page;
  int keyed;
  int prev_mouse_x;
  int prev_mouse_y;
  int hover_x;
  int hover_y;
  char note[256];
  int note_is_error;
  dp_theme_pref theme_pref;
  dp_theme_mode theme_mode;
  dp_ui_input_mode input_mode;
  dp_logo_pose logo_pose;
  dp_logo_colour logo_colour;
  int menu_sounds;
  int pad_connected;
  int mouse_down;
  dp_ui_view_anim view_anim;
} dp_viewer_ui;

/** Initializes Asset Viewer UI state cleanly. */
void dp_viewer_ui_init(dp_viewer_ui *ui, const dp_viewer_doc *doc);

/** Frees any dynamic native-resolution framebuffer and cached background allocated on `ui`. */
void dp_viewer_ui_free(dp_viewer_ui *ui);

/** Sets the native viewport size (in pixels) used for subsequent renders and hit-testing. */
void dp_viewer_ui_set_viewport(dp_viewer_ui *ui, int w, int h);

/** Updates the active theme preference and resolved mode rendered on screen. */
void dp_viewer_ui_set_theme(dp_viewer_ui *ui, dp_theme_pref pref, dp_theme_mode mode);

/** Updates the active input hint mode (keys, controller, or touch). */
void dp_viewer_ui_set_input_mode(dp_viewer_ui *ui, dp_ui_input_mode mode);

/** Updates the shared top bar state (dolphin logo pose/colour, menu sounds, and controller indicator). */
void dp_viewer_ui_set_bar(
  dp_viewer_ui *ui,
  dp_logo_pose pose,
  dp_logo_colour colour,
  int menu_sounds,
  int pad_connected
);

/** Sets the footer status message rendered on the Asset Viewer screen. */
void dp_viewer_ui_set_note(dp_viewer_ui *ui, const char *note, int is_error);

/**
 * Lets a finger pull the list of parts, or the picture, the facts or the sounds beside it: whichever it was put down on,
 * at `from_x`, `from_y`, as `landed` says it was just now. `dx` and `dy` are how much further it goes, in pixels.
 * Returns 0 once that is at its end.
 */
int dp_viewer_ui_pull(dp_viewer_ui *ui, const dp_viewer_doc *doc, int landed, int from_x, int from_y, int dx, int dy);

/** Marks which sound index is currently playing (`-1` when stopped). */
void dp_viewer_ui_set_playing(dp_viewer_ui *ui, int sound_index);

/** Sets whether the primary mouse button is currently held down (for 2px :active press feel). */
void dp_viewer_ui_set_mouse_down(dp_viewer_ui *ui, int mouse_down);

/** Starts the site-matching open transition from an optional `w x h` menu underlay snapshot. */
void dp_viewer_ui_begin_open(
  dp_viewer_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
);

/** Starts the open transition for this view taking another's place (dp_ui_view_anim_begin_replace()). */
void dp_viewer_ui_begin_replace(dp_viewer_ui *ui, dp_motion_pref motion);

/** Starts the site-matching close transition. */
void dp_viewer_ui_begin_close(dp_viewer_ui *ui, dp_motion_pref motion);

/** Advances the open/close transition by `dt_ms` milliseconds. */
void dp_viewer_ui_tick(dp_viewer_ui *ui, uint32_t dt_ms);

/** Returns 1 once a closing animation started by `dp_viewer_ui_begin_close` has completed. */
int dp_viewer_ui_close_done(const dp_viewer_ui *ui);

/** Renders the split-pane Asset Viewer into `ui->pixels` (or viewport buffer) and fills `out_frame`. */
void dp_viewer_ui_render(
  dp_viewer_ui *ui,
  const dp_viewer_doc *doc,
  dp_frame *out_frame
);

/**
 * Handles one frame of keyboard, controller, mouse click, and wheel input on the
 * Asset Viewer screen. Returns one of `DP_VIEWER_ACT_*`.
 */
int dp_viewer_ui_step_input(
  dp_viewer_ui *ui,
  const dp_viewer_doc *doc,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  int mouse_wheel_y
);

#ifdef __cplusplus
}
#endif

#endif

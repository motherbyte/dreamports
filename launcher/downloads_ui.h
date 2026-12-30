/*
 * Interactive pixel-font Get Games screen for downloading Ed25519-verified
 * Dreamport release modules without an account, styled to match
 * launcher/settings_ui.c and src/styles/global.css. Pure C11, MIT licensed,
 * renders at native window resolution, zero SDL3.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_DOWNLOADS_UI_H
#define DREAMPORTS_LAUNCHER_DOWNLOADS_UI_H

#include "downloads.h"
#include "mark.h"
#include "setup_ui.h"
#include "theme.h"
#include "ui_draw.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_DOWNLOADS_UI_WIDTH DP_SETUP_WIDTH
#define DP_DOWNLOADS_UI_HEIGHT DP_SETUP_HEIGHT

typedef enum dp_downloads_view {
  DP_DOWNLOADS_VIEW_GAMES = 0,
  DP_DOWNLOADS_VIEW_SOURCES = 1
} dp_downloads_view;

typedef enum dp_downloads_action {
  DP_DOWNLOADS_ACT_NONE = 0,
  DP_DOWNLOADS_ACT_BACK = 1,
  DP_DOWNLOADS_ACT_INSTALL = 2,
  DP_DOWNLOADS_ACT_REFRESH = 3,
  DP_DOWNLOADS_ACT_THEME = 4,
  DP_DOWNLOADS_ACT_SOUND = 5,
  DP_DOWNLOADS_ACT_UPDATE_LAUNCHER = 6,
  DP_DOWNLOADS_ACT_OPEN_SOURCES = 7,
  DP_DOWNLOADS_ACT_CLOSE_SOURCES = 8,
  DP_DOWNLOADS_ACT_SOURCE_ADD = 9,
  DP_DOWNLOADS_ACT_SOURCE_BROWSE_FOLDER = 10,
  DP_DOWNLOADS_ACT_SOURCE_MOVE_UP = 11,
  DP_DOWNLOADS_ACT_SOURCE_MOVE_DOWN = 12,
  DP_DOWNLOADS_ACT_SOURCE_REMOVE = 13,
  DP_DOWNLOADS_ACT_SOURCE_RESET = 14,
  DP_DOWNLOADS_ACT_CANCEL = 15,
  DP_DOWNLOADS_ACT_RELAUNCH = 16
} dp_downloads_action;

typedef struct dp_downloads_ui {
  uint32_t pixels[DP_DOWNLOADS_UI_WIDTH * DP_DOWNLOADS_UI_HEIGHT];
  int vp_w;
  int vp_h;
  uint32_t *dyn_pixels;
  int dyn_cap;
  dp_ui_bg_cache bg_cache;
  dp_downloads_view view_mode;
  int selected;
  int scroll;
  double scroll_vis;
  int scroll_last_top;
  int animate_scroll;
  int saved_selected;
  int saved_scroll;
  int max_scroll;
  int focus_zone; /* 0 = list row, 1 = Sources, 2 = Refresh, 3 = Back */
  int focus_back;
  int focus_refresh;
  int focus_sources;
  int loading;
  int busy;
  char busy_label[64];
  int progress_pct; /* 0..100 or -1 indeterminate */
  uint64_t progress_done;
  uint64_t progress_total;
  uint64_t progress_bps;
  char progress_phase[64];
  char failed_id[80];
  char failed_reason[192];
  char active_source[512];
  int drag_hover;
  uint32_t anim_ms;
  int keyed;
  int hover_x;
  int hover_y;
  int prev_mouse_x;
  int prev_mouse_y;
  int mouse_seen;
  int last_sound; /* pending dp_ui_sound_kind or -1 */
  char note[256];
  int note_is_error;
  char sources[DP_DOWNLOADS_MAX_SOURCES][512];
  int source_count;
  int sources_are_default;
  int source_selected; /* -3 = reset, -2 = input, -1 = add/folder, >=0 = row */
  int source_subbtn;   /* for input row: 0=box, 1=Add, 2=Folder; for source row: 0=Up, 1=Down, 2=Remove */
  int source_editing;
  char source_input[512];
  dp_theme_pref theme_pref;
  dp_theme_mode theme_mode;
  dp_ui_input_mode input_mode;
  dp_logo_pose logo_pose;
  dp_logo_colour logo_colour;
  int menu_sounds;
  int pad_connected;
  int mouse_down;
  dp_ui_view_anim view_anim;
  dp_ui_fade_buf fade_buf;
  int restart_ready; /* 1 after launcher binary self-update: row 0 shows "Restart to update" */
} dp_downloads_ui;

/** Initializes Get Games screen state cleanly. */
void dp_downloads_ui_init(dp_downloads_ui *ui);

/** Frees any dynamic native-resolution framebuffer and cached background allocated on `ui`. */
void dp_downloads_ui_free(dp_downloads_ui *ui);

/** Sets the native viewport size (in pixels) used for subsequent renders and hit-testing. */
void dp_downloads_ui_set_viewport(dp_downloads_ui *ui, int w, int h);

/** Moves the rows by `dy` pixels, down to what is below when positive, as a finger that pulls them does. */
int dp_downloads_ui_scroll_pixels(dp_downloads_ui *ui, const dp_download_list *list, int dy);

/** Scrolls visible download rows by mouse wheel delta (`wheel_y > 0` scrolls up). */
int dp_downloads_ui_scroll_wheel(dp_downloads_ui *ui, const dp_download_list *list, int wheel_y);

/** Updates the active theme preference and resolved mode rendered on screen. */
void dp_downloads_ui_set_theme(dp_downloads_ui *ui, dp_theme_pref pref, dp_theme_mode mode);

/** Updates the active input hint mode (keys, controller, or touch). */
void dp_downloads_ui_set_input_mode(dp_downloads_ui *ui, dp_ui_input_mode mode);

/** Updates the shared top bar state (dolphin logo pose/colour, menu sounds, and controller indicator). */
void dp_downloads_ui_set_bar(
  dp_downloads_ui *ui,
  dp_logo_pose pose,
  dp_logo_colour colour,
  int menu_sounds,
  int pad_connected
);

/** Sets the footer status or error message shown on screen. */
void dp_downloads_ui_set_note(dp_downloads_ui *ui, const char *note, int is_error);

/** Sets whether the release manifest is currently being fetched in the background. */
void dp_downloads_ui_set_loading(dp_downloads_ui *ui, int loading);

/** Sets async install/update busy state and status label shown on screen. */
void dp_downloads_ui_set_busy(dp_downloads_ui *ui, int busy, const char *label);

/**
 * Updates inline download/install progress shown in the busy banner with speed, ETA,
 * and an explicit Cancel button (`DP_DOWNLOADS_ACT_CANCEL`). Pass `pct = -1` for indeterminate.
 */
void dp_downloads_ui_set_progress(
  dp_downloads_ui *ui,
  int pct,
  uint64_t done,
  uint64_t total,
  uint64_t bps,
  const char *phase
);

/**
 * Marks a failed install/update row (`game_id`, or `"launcher"` for the launcher row)
 * so its action button displays "Retry". Pass NULL or empty string to clear.
 */
void dp_downloads_ui_set_failed(dp_downloads_ui *ui, const char *failed_id, const char *reason);

/** Records the raw configured source (e.g. `rad:...`, URL, or folder) that served the active list. */
void dp_downloads_ui_set_active_source(dp_downloads_ui *ui, const char *raw_source);

/** Switches the launcher row button to one-click "Restart to update" (`DP_DOWNLOADS_ACT_RELAUNCH`). */
void dp_downloads_ui_set_restart_ready(dp_downloads_ui *ui, int ready);

/** Returns 1 while a view transition, smooth scroll, busy/loading dots, or editing caret animates. */
int dp_downloads_ui_is_animating(const dp_downloads_ui *ui);

/** Sets whether a drag-and-drop file/folder is currently hovering over the window. */
void dp_downloads_ui_set_drag_hover(dp_downloads_ui *ui, int hover);

/** Sets whether keyboard/controller focus rings are initially shown (init defaults to 0). */
void dp_downloads_ui_set_keyed(dp_downloads_ui *ui, int keyed);

/** Returns and clears the most recent pending UI sound cue (`dp_ui_sound_kind`), or -1 if none. */
int dp_downloads_ui_take_sound(dp_downloads_ui *ui);

/** Sets whether the primary mouse button is currently held down (for 2px :active press feel). */
void dp_downloads_ui_set_mouse_down(dp_downloads_ui *ui, int mouse_down);

/** Populates the release sources displayed in the Release sources sub-view. */
void dp_downloads_ui_set_sources(dp_downloads_ui *ui, const char *sources_spec, int using_defaults);

/** Handles UTF-8 text input and backspace while typing a new release source. */
void dp_downloads_ui_text_input(dp_downloads_ui *ui, const char *utf8, int backspace);

/** Clears the Add source text box and stops editing. */
void dp_downloads_ui_clear_source_input(dp_downloads_ui *ui);

/** Starts the site-matching open transition from an optional `w x h` menu underlay snapshot. */
void dp_downloads_ui_begin_open(
  dp_downloads_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
);

/** Starts the site-matching close transition. */
void dp_downloads_ui_begin_close(dp_downloads_ui *ui, dp_motion_pref motion);

/** Advances the open/close transition by `dt_ms` milliseconds. */
void dp_downloads_ui_tick(dp_downloads_ui *ui, uint32_t dt_ms);

/** Returns 1 once a closing animation started by `dp_downloads_ui_begin_close` has completed. */
int dp_downloads_ui_close_done(const dp_downloads_ui *ui);

/** Processes keyboard, gamepad, or mouse input on the Get Games screen. */
dp_downloads_action dp_downloads_ui_step_input(
  dp_downloads_ui *ui,
  const dp_download_list *list,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  int *out_index
);

/** Renders the Get Games screen into `ui->pixels` (or viewport buffer) and fills `out_frame`. */
void dp_downloads_ui_render(
  dp_downloads_ui *ui,
  const dp_download_list *list,
  const char *target_triple,
  dp_frame *out_frame
);

#ifdef __cplusplus
}
#endif

#endif

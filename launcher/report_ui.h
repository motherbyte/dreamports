/*
 * Interactive pixel-font Report a Problem screen for the Dreamports native
 * launcher, styled to match launcher/settings_ui.c and src/styles/global.css.
 * Renders at native window resolution with zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_REPORT_UI_H
#define DREAMPORTS_LAUNCHER_REPORT_UI_H

#include "mark.h"
#include "report.h"
#include "setup_ui.h"
#include "theme.h"
#include "ui_draw.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_REPORT_UI_WIDTH DP_SETUP_WIDTH
#define DP_REPORT_UI_HEIGHT DP_SETUP_HEIGHT

typedef enum dp_report_ui_action {
  DP_REPORT_ACT_NONE = 0,
  DP_REPORT_ACT_SAVE_FILE = 1,
  DP_REPORT_ACT_SEND = 2,
  DP_REPORT_ACT_BACK = 3,
  DP_REPORT_ACT_THEME = 4,
  DP_REPORT_ACT_SOUND = 5,
  DP_REPORT_ACT_TOGGLE_SAVE = 6,
  DP_REPORT_ACT_OPEN_FOLDER = 7
} dp_report_ui_action;

typedef struct dp_report_ui {
  uint32_t pixels[DP_REPORT_UI_WIDTH * DP_REPORT_UI_HEIGHT];
  int vp_w;
  int vp_h;
  uint32_t *dyn_pixels;
  int dyn_cap;
  dp_ui_bg_cache bg_cache;
  dp_report_reason reason;
  int focus;
  int action_col; /* 0 = Save as file, 1 = Send report */
  int scroll_top;
  double scroll_vis;
  int scroll_last_top;
  int animate_scroll;
  int max_scroll;
  int keyed;
  int in_session;
  int can_send;
  int sending;
  int report_sent;
  int prev_mouse_x;
  int prev_mouse_y;
  int mouse_seen;
  int hover_x;
  int hover_y;
  int last_sound; /* pending dp_ui_sound_kind or -1 */
  char note[256];
  /* the line under the title as last drawn (the game, how long, its save), so what is under it follows its lines */
  char summary_shown[320];
  uint64_t save_omitted_bytes;
  uint64_t last_frames;
  char last_title[256];
  int last_has_save;
  int last_kept_save;
  int session_synced;
  int note_is_error;
  int note_kind; /* 0 = info (dim), 1 = success (ok), 2 = error (err) */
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
  int include_save;          /* default 1 when save_attached */
  int can_toggle_save;       /* 1 only when session->save_attached != 0 */
  uint32_t last_input_count; /* session->change_count */
  uint32_t last_save_bytes;  /* session->initial_save_size when save_attached */
  uint32_t est_payload_bytes;
  char saved_folder[DP_PROFILE_PATH_MAX];
} dp_report_ui;

/** Initializes Report UI screen state cleanly. */
void dp_report_ui_init(dp_report_ui *ui, int in_session);

/** Frees any dynamic native-resolution framebuffer and cached background allocated on `ui`. */
void dp_report_ui_free(dp_report_ui *ui);

/** Sets the native viewport size (in pixels) used for subsequent renders and hit-testing. */
void dp_report_ui_set_viewport(dp_report_ui *ui, int w, int h);

/** Moves the rows by `dy` pixels, down to what is below when positive, as a finger that pulls them does. */
int dp_report_ui_scroll_pixels(dp_report_ui *ui, int dy);

/** Scrolls Report screen content by mouse wheel delta (`wheel_y > 0` scrolls up). */
int dp_report_ui_scroll_wheel(dp_report_ui *ui, int wheel_y);

/** Updates the active theme preference and resolved mode rendered on screen. */
void dp_report_ui_set_theme(dp_report_ui *ui, dp_theme_pref pref, dp_theme_mode mode);

/** Updates the active input hint mode (keys, controller, or touch). */
void dp_report_ui_set_input_mode(dp_report_ui *ui, dp_ui_input_mode mode);

/** Updates the shared top bar state (dolphin logo pose/colour, menu sounds, and controller indicator). */
void dp_report_ui_set_bar(
  dp_report_ui *ui,
  dp_logo_pose pose,
  dp_logo_colour colour,
  int menu_sounds,
  int pad_connected
);

/** Sets the status or error message shown near the bottom of the screen. */
void dp_report_ui_set_note(dp_report_ui *ui, const char *note, int is_error);

/** Sets the status note with explicit visual kind (0 = info, 1 = success, 2 = error). */
void dp_report_ui_set_note_kind(dp_report_ui *ui, const char *note, int kind);

/** Updates send button availability and in-flight/sent state. */
void dp_report_ui_set_send_state(dp_report_ui *ui, int can_send, int sending, int sent);

/** Syncs summary lines and send eligibility immediately from `session` before first render/input. */
void dp_report_ui_sync_session(dp_report_ui *ui, const dp_report_session *session);

/** Records omitted save size (> 128 KiB) so the summary clearly notes the save could not be attached. */
void dp_report_ui_set_save_omitted_bytes(dp_report_ui *ui, uint64_t omitted_bytes);

/** Returns 1 if the starting save is toggled on for inclusion in the report, 0 otherwise. */
int dp_report_ui_include_save(const dp_report_ui *ui);

/** Reveals the post-save "Open reports folder" action button when `folder_path` is non-empty. */
void dp_report_ui_set_saved_folder(dp_report_ui *ui, const char *folder_path);

/** Returns 1 while a view transition, smooth scroll, or send state needs continuous animation ticks. */
int dp_report_ui_is_animating(const dp_report_ui *ui);

/** Sets whether keyboard/controller focus rings are initially shown (init defaults to 0). */
void dp_report_ui_set_keyed(dp_report_ui *ui, int keyed);

/** Returns and clears the most recent pending UI sound cue (`dp_ui_sound_kind`), or -1 if none. */
int dp_report_ui_take_sound(dp_report_ui *ui);

/** Sets whether the primary mouse button is currently held down (for 2px :active press feel). */
void dp_report_ui_set_mouse_down(dp_report_ui *ui, int mouse_down);

/** Starts the site-matching open transition from an optional `w x h` menu underlay snapshot. */
void dp_report_ui_begin_open(
  dp_report_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
);

/** Starts the site-matching close transition. */
void dp_report_ui_begin_close(dp_report_ui *ui, dp_motion_pref motion);

/** Advances the open/close transition by `dt_ms` milliseconds. */
void dp_report_ui_tick(dp_report_ui *ui, uint32_t dt_ms);

/** Returns 1 once a closing animation started by `dp_report_ui_begin_close` has completed. */
int dp_report_ui_close_done(const dp_report_ui *ui);

/** Renders the Report a Problem screen into `ui->pixels` (or viewport buffer) and fills `out_frame`. */
void dp_report_ui_render(
  dp_report_ui *ui,
  const dp_report_session *session,
  dp_frame *out_frame
);

/**
 * Handles one frame of keyboard, controller, and mouse input on the Report screen.
 * Returns one of `DP_REPORT_ACT_*`.
 */
int dp_report_ui_step_input(
  dp_report_ui *ui,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked
);

/**
 * Same as `dp_report_ui_step_input`, syncing `session` summary lines and send state
 * immediately before computing hitboxes so frame 1 has zero layout lag.
 */
int dp_report_ui_step_input_for(
  dp_report_ui *ui,
  const dp_report_session *session,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked
);

#ifdef __cplusplus
}
#endif

#endif

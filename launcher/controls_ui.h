/*
 * Interactive pixel-font Controls remapping screen for the Dreamports native
 * launcher, styled to match launcher/settings_ui.c and src/styles/global.css.
 * Renders at native window resolution with zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_CONTROLS_UI_H
#define DREAMPORTS_LAUNCHER_CONTROLS_UI_H

#include "controls.h"
#include "mark.h"
#include "module.h"
#include "setup_ui.h"
#include "theme.h"
#include "ui_draw.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_CONTROLS_WIDTH DP_SETUP_WIDTH
#define DP_CONTROLS_HEIGHT DP_SETUP_HEIGHT
#define DP_CONTROLS_MAX_CONSOLES 16

typedef enum dp_controls_action {
  DP_CONTROLS_ACT_NONE = 0,
  DP_CONTROLS_ACT_BACK = 1,
  DP_CONTROLS_ACT_THEME = 2,
  DP_CONTROLS_ACT_SOUND = 3,
  DP_CONTROLS_ACT_PREV_CONSOLE = 4,
  DP_CONTROLS_ACT_NEXT_CONSOLE = 5,
  DP_CONTROLS_ACT_SCOPE_TOGGLE = 6,
  DP_CONTROLS_ACT_PORT_SELECT = 7
} dp_controls_action;

typedef struct dp_controls_ui {
  uint32_t pixels[DP_CONTROLS_WIDTH * DP_CONTROLS_HEIGHT];
  int vp_w;
  int vp_h;
  uint32_t *dyn_pixels;
  int dyn_cap;
  dp_ui_bg_cache bg_cache;
  int focus_row;
  int focus_col;
  int scroll_top;
  int max_scroll;
  double scroll_vis;
  int last_scroll_target;
  int scroll_ticked;
  int listening;
  uint32_t listen_ms;
  int confirm_reset;
  int confirm_choice;
  int dirty;
  int keyed;
  int last_sound;
  int prev_mouse_x;
  int prev_mouse_y;
  int hover_x;
  int hover_y;
  char note[256];
  int note_is_error;
  dp_theme_pref theme_pref;
  dp_theme_mode theme_mode;
  dp_motion_pref motion;
  dp_ui_input_mode input_mode;
  dp_logo_pose logo_pose;
  dp_logo_colour logo_colour;
  int menu_sounds;
  int pad_connected;
  int mouse_down;
  dp_ui_view_anim view_anim;
  dp_ui_fade_buf fade_buf;
  int console_count;
  int console_index;
  char console_ids[DP_CONTROLS_MAX_CONSOLES][32];
  char console_names[DP_CONTROLS_MAX_CONSOLES][64];
  int scope_enabled;
  int using_game_scope;
  int has_game_overrides;
  char scope_game_id[128];
  char scope_game_title[128];
  int ports_enabled;
  int port_count; /* 2..4 players drawn while the strip is enabled */
  int active_port; /* 0..3 */
  uint32_t connected_ports_mask;
  int strip_focus_idx;
} dp_controls_ui;

/** Initializes controls remapping UI state for `cc`. */
void dp_controls_ui_init(dp_controls_ui *ui, const dp_console_controls *cc);

/** Frees any dynamic native-resolution framebuffer and cached background allocated on `ui`. */
void dp_controls_ui_free(dp_controls_ui *ui);

/** Sets the native viewport size (in pixels) used for subsequent renders and hit-testing. */
void dp_controls_ui_set_viewport(dp_controls_ui *ui, int w, int h);

/** Moves the rows by `dy` pixels, down to what is below when positive, as a finger that pulls them does. */
int dp_controls_ui_scroll_pixels(dp_controls_ui *ui, const dp_console_controls *cc, int dy);

/** Scrolls visible controls rows by mouse wheel delta (`wheel_y > 0` scrolls up). */
int dp_controls_ui_scroll_wheel(dp_controls_ui *ui, const dp_console_controls *cc, int wheel_y);

/** Updates the active theme preference and resolved mode rendered on screen. */
void dp_controls_ui_set_theme(dp_controls_ui *ui, dp_theme_pref pref, dp_theme_mode mode);

/** Updates the active input hint mode (keys, controller, or touch). */
void dp_controls_ui_set_input_mode(dp_controls_ui *ui, dp_ui_input_mode mode);

/** Updates the shared top bar state (dolphin logo pose/colour, menu sounds, and controller indicator). */
void dp_controls_ui_set_bar(
  dp_controls_ui *ui,
  dp_logo_pose pose,
  dp_logo_colour colour,
  int menu_sounds,
  int pad_connected
);

/** Sets the footer status message shown on the controls screen. */
void dp_controls_ui_set_note(dp_controls_ui *ui, const char *note, int is_error);

/** Sets whether keyboard/gamepad focus outlines should be shown on entry. */
void dp_controls_ui_set_keyed(dp_controls_ui *ui, int keyed);

/** Updates the active motion preference (Full vs Calm) for countdown and scroll behavior. */
void dp_controls_ui_set_motion(dp_controls_ui *ui, dp_motion_pref motion);

/** Returns the last UI sound cue emitted by the screen (`dp_ui_sound_kind`), or -1 if none. */
int dp_controls_ui_last_sound(const dp_controls_ui *ui);

/** Sets whether the primary mouse button is currently held down (for 2px :active press feel). */
void dp_controls_ui_set_mouse_down(dp_controls_ui *ui, int mouse_down);

/** Starts the site-matching open transition from an optional `w x h` menu underlay snapshot. */
void dp_controls_ui_begin_open(
  dp_controls_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
);

/** Starts the open transition for this view taking another's place (dp_ui_view_anim_begin_replace()). */
void dp_controls_ui_begin_replace(dp_controls_ui *ui, dp_motion_pref motion);

/** Starts the site-matching close transition. */
void dp_controls_ui_begin_close(dp_controls_ui *ui, dp_motion_pref motion);

/** Advances the open/close transition by `dt_ms` milliseconds. */
void dp_controls_ui_tick(dp_controls_ui *ui, uint32_t dt_ms);

/** Returns 1 once a closing animation started by `dp_controls_ui_begin_close` has completed. */
int dp_controls_ui_close_done(const dp_controls_ui *ui);

/** Returns 1 while an open/close transition, smooth scroll, or rebind countdown is active. */
int dp_controls_ui_is_animating(const dp_controls_ui *ui);

/**
 * Enables the top console switcher strip when `count > 1` (navigable via LB/RB or click,
 * returning DP_CONTROLS_ACT_PREV_CONSOLE / DP_CONTROLS_ACT_NEXT_CONSOLE).
 */
void dp_controls_ui_set_console_list(
  dp_controls_ui *ui,
  const char *const *console_ids,
  const char *const *console_names,
  int count,
  int active_index
);

/**
 * Enables the per-game scope toggle `[Console default | This game]` when `game_id` is non-empty
 * (passing NULL or empty disables it). Clicking or activating emits DP_CONTROLS_ACT_SCOPE_TOGGLE.
 */
void dp_controls_ui_set_scope(
  dp_controls_ui *ui,
  const char *game_id,
  const char *game_title,
  int using_game_scope
);

/** Updates whether the active game scope currently has saved per-game overrides. */
void dp_controls_ui_set_game_overrides(dp_controls_ui *ui, int has_overrides);

/**
 * Enables the P1-P`port_count` controller port selector strip (`port_count` clamped to 2..4;
 * `active_port` in 0..port_count-1; negative `active_port` or fewer than two players disables it).
 * Connected ports matching `(connected_mask & (1u << p))` render an online status dot.
 */
void dp_controls_ui_set_ports(dp_controls_ui *ui, int active_port, uint32_t connected_mask, int port_count);

/** Renders the per-button Keyboard/Controller grid, Reset defaults, and Back buttons. */
void dp_controls_ui_render(dp_controls_ui *ui, const dp_console_controls *cc, dp_frame *out_frame);

/**
 * Advances controls UI navigation, live rebind capture, conflict swapping, and
 * atomic persistence into `controls_path`. Returns DP_CONTROLS_ACT_BACK when closing.
 */
int dp_controls_ui_step_input(
  dp_controls_ui *ui,
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *controls_path,
  uint32_t ui_keys,
  dp_key_code captured_key,
  dp_pad_code captured_pad,
  int mouse_x,
  int mouse_y,
  int mouse_clicked
);

#ifdef __cplusplus
}
#endif

#endif

/*
 * Interactive pixel-font copy setup screen for the Dreamports native launcher,
 * matching launcher/settings_ui.c and src/styles/global.css. Renders at native
 * window resolution with zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_SETUP_UI_H
#define DREAMPORTS_LAUNCHER_SETUP_UI_H

#include "copies.h"
#include "mark.h"
#include "theme.h"
#include "ui_draw.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_SETUP_WIDTH 640
#define DP_SETUP_HEIGHT 400
#define DP_SETUP_MAX_ITEMS 128

typedef struct dp_setup_rect {
  int x;
  int y;
  int w;
  int h;
  int kind;
  int index;
} dp_setup_rect;

typedef enum dp_setup_action {
  DP_SETUP_ACT_NONE = 0,
  DP_SETUP_ACT_PLAY = 1,
  DP_SETUP_ACT_QUIT = 2,
  DP_SETUP_ACT_PICK_FILE = 3,
  DP_SETUP_ACT_CONTROLS = 4,
  DP_SETUP_ACT_THEME = 5,
  DP_SETUP_ACT_VIEWER = 6,
  DP_SETUP_ACT_SOUND = 7,
  DP_SETUP_ACT_CANCEL = 8
} dp_setup_action;

typedef struct dp_setup_ui {
  uint32_t pixels[DP_SETUP_WIDTH * DP_SETUP_HEIGHT];
  int vp_w;
  int vp_h;
  uint32_t *dyn_pixels;
  int dyn_cap;
  dp_ui_bg_cache bg_cache;
  int focus;
  int scroll_top;
  double scroll_vis;
  int scroll_last_top;
  int animate_scroll;
  int max_scroll;
  int keyed;
  int hover_x;
  int hover_y;
  int prev_mouse_x;
  int prev_mouse_y;
  int mouse_seen;
  int last_sound; /* pending dp_ui_sound_kind or -1 */
  int item_count;
  dp_setup_rect items[DP_SETUP_MAX_ITEMS];
  char note[256];
  int note_is_error;
  int extras_dirty;
  int hash_active;
  int hash_pct;
  uint64_t hash_done;
  uint64_t hash_total;
  char hash_label[128];
  uint32_t anim_ms;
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
} dp_setup_ui;

/** Initializes copy setup screen state and sets initial focus cleanly. */
void dp_setup_ui_init(dp_setup_ui *ui, const dp_copies_state *copies);

/** Frees any dynamic native-resolution framebuffer and cached background allocated on `ui`. */
void dp_setup_ui_free(dp_setup_ui *ui);

/** Sets the native viewport size (in pixels) used for subsequent renders and hit-testing. */
void dp_setup_ui_set_viewport(dp_setup_ui *ui, int w, int h);

/** Moves the rows by `dy` pixels, down to what is below when positive, as a finger that pulls them does. */
int dp_setup_ui_scroll_pixels(dp_setup_ui *ui, int dy);

/** Scrolls setup content vertically by mouse wheel delta (`wheel_y > 0` scrolls up). */
int dp_setup_ui_scroll_wheel(dp_setup_ui *ui, int wheel_y);

/** Updates the active theme preference and resolved mode rendered on screen. */
void dp_setup_ui_set_theme(dp_setup_ui *ui, dp_theme_pref pref, dp_theme_mode mode);

/** Updates the active input hint mode (keys, controller, or touch). */
void dp_setup_ui_set_input_mode(dp_setup_ui *ui, dp_ui_input_mode mode);

/** Updates the shared top bar state (dolphin logo pose/colour, menu sounds, and controller indicator). */
void dp_setup_ui_set_bar(
  dp_setup_ui *ui,
  dp_logo_pose pose,
  dp_logo_colour colour,
  int menu_sounds,
  int pad_connected
);

/** Updates the footer status line shown below the action buttons. */
void dp_setup_ui_set_note(dp_setup_ui *ui, const char *note, int is_error);

/**
 * Updates inline copy verification/hashing progress banner with a Cancel action (`DP_SETUP_ACT_CANCEL`).
 * Pass `active = 0` to hide the progress banner.
 */
void dp_setup_ui_set_progress(
  dp_setup_ui *ui,
  int active,
  int pct,
  uint64_t done,
  uint64_t total,
  const char *label
);

/** Returns 1 while a view transition, smooth scroll, or hashing banner is animating. */
int dp_setup_ui_is_animating(const dp_setup_ui *ui);

/** Sets whether the primary mouse button is currently held down (for 2px :active press feel). */
void dp_setup_ui_set_mouse_down(dp_setup_ui *ui, int mouse_down);

/** Starts the site-matching open transition from an optional `w x h` menu underlay snapshot. */
void dp_setup_ui_begin_open(
  dp_setup_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
);

/** Starts the open transition for this view taking another's place (dp_ui_view_anim_begin_replace()). */
void dp_setup_ui_begin_replace(dp_setup_ui *ui, dp_motion_pref motion);

/** Starts the site-matching close transition. */
void dp_setup_ui_begin_close(dp_setup_ui *ui, dp_motion_pref motion);

/** Advances the open/close transition by `dt_ms` milliseconds. */
void dp_setup_ui_tick(dp_setup_ui *ui, uint32_t dt_ms);

/** Returns 1 once a closing animation started by `dp_setup_ui_begin_close` has completed. */
int dp_setup_ui_close_done(const dp_setup_ui *ui);

/** Sets whether keyboard/controller focus rings are initially shown (init defaults to 0). */
void dp_setup_ui_set_keyed(dp_setup_ui *ui, int keyed);

/** Returns and clears the most recent pending UI sound cue (`dp_ui_sound_kind`), or -1 if none. */
int dp_setup_ui_take_sound(dp_setup_ui *ui);

/** Renders the copy setup UI into `ui->pixels` (or viewport buffer) and fills `out_frame`. */
void dp_setup_ui_render(dp_setup_ui *ui, const dp_copies_state *copies, int drag_hover, dp_frame *out_frame);

/**
 * Advances UI focus and applies one frame of navigation/mouse events.
 * Returns one of DP_SETUP_ACT_*. When returning DP_SETUP_ACT_PICK_FILE, sets
 * `*out_pick_slot` to the slot index for the host file picker.
 */
int dp_setup_ui_step_input(
  dp_setup_ui *ui,
  dp_copies_state *copies,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  int *out_pick_slot
);

enum {
  DP_UI_UP = 1u << 0,
  DP_UI_DOWN = 1u << 1,
  DP_UI_LEFT = 1u << 2,
  DP_UI_RIGHT = 1u << 3,
  DP_UI_ACTIVATE = 1u << 4,
  DP_UI_SECONDARY = 1u << 5,
  DP_UI_PLAY = 1u << 6,
  DP_UI_BACK = 1u << 7,
  DP_UI_NEXT_PANE = 1u << 8,
  DP_UI_THEME = 1u << 9,
  DP_UI_TROPHIES = 1u << 10,
  DP_UI_SETTINGS = 1u << 11,
  DP_UI_REPORT = 1u << 12,
  DP_UI_VIEWER = 1u << 13,
  DP_UI_PREV_PART = 1u << 14,
  DP_UI_NEXT_PART = 1u << 15,
  DP_UI_ZOOM = 1u << 16,
  DP_UI_PAGE_PREV = 1u << 17,
  DP_UI_PAGE_NEXT = 1u << 18,
  DP_UI_SEARCH = 1u << 19,
  DP_UI_GET_GAMES = 1u << 20,
  DP_UI_SOUND = 1u << 21,
  DP_UI_HOME = 1u << 22,
  DP_UI_END = 1u << 23,
  DP_UI_TAB_PREV = 1u << 24,
  DP_UI_TAB_NEXT = 1u << 25,
  DP_UI_ABOUT = 1u << 26,
  DP_UI_PROFILE = 1u << 27
};

#ifdef __cplusplus
}
#endif

#endif

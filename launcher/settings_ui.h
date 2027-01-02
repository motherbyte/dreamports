/*
 * The native launcher's Settings screen, drawn as the Settings card of the site's first launcher was:
 * menu sounds, appearance, motion, early Dreamports, transitions and the logo, then the settings only the
 * launcher has (sound, scaling, touch buttons, controls, the profile file and syncing), with Forget my choices
 * under them. Supports the site's opening/closing transitions, 4-step switch knob animation, logo crossfade,
 * and exact radio-option clicking. Renders at the window's own size with zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_SETTINGS_UI_H
#define DREAMPORTS_LAUNCHER_SETTINGS_UI_H

#include <stdint.h>
#include "mark.h"
#include "setup_ui.h"
#include "theme.h"
#include "ui_draw.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_SETTINGS_UI_WIDTH DP_SETUP_WIDTH
#define DP_SETTINGS_UI_HEIGHT DP_SETUP_HEIGHT

typedef enum dp_settings_action {
  DP_SETTINGS_ACT_NONE = 0,
  DP_SETTINGS_ACT_BACK = 1,
  DP_SETTINGS_ACT_THEME = 2,
  DP_SETTINGS_ACT_VOLUME_DOWN = 3,
  DP_SETTINGS_ACT_VOLUME_UP = 4,
  DP_SETTINGS_ACT_MUTE_TOGGLE = 5,
  DP_SETTINGS_ACT_SCALE_TOGGLE = 6,
  DP_SETTINGS_ACT_CONTROLS = 7,
  DP_SETTINGS_ACT_EXPORT = 8,
  DP_SETTINGS_ACT_IMPORT = 9,
  DP_SETTINGS_ACT_SYNC_TOGGLE = 10,
  DP_SETTINGS_ACT_SERVER_RESET = 11,
  DP_SETTINGS_ACT_SIGN_IN_BROWSER = 12,
  DP_SETTINGS_ACT_SIGN_IN_CODE = 13,
  DP_SETTINGS_ACT_SYNC_NOW = 14,
  DP_SETTINGS_ACT_SIGN_OUT = 15,
  DP_SETTINGS_ACT_FLOW_CANCEL = 16,
  DP_SETTINGS_ACT_MENU_SOUNDS_TOGGLE = 17,
  DP_SETTINGS_ACT_MOTION_TOGGLE = 18,
  DP_SETTINGS_ACT_EARLY_TOGGLE = 19,
  DP_SETTINGS_ACT_TRANSITION_NEXT = 20,
  DP_SETTINGS_ACT_TRANSITION_PREV = 21,
  DP_SETTINGS_ACT_POSE_NEXT = 22,
  DP_SETTINGS_ACT_POSE_PREV = 23,
  DP_SETTINGS_ACT_COLOUR_NEXT = 24,
  DP_SETTINGS_ACT_COLOUR_PREV = 25,
  DP_SETTINGS_ACT_FORGET_CHOICES = 26,
  DP_SETTINGS_ACT_TOUCH_OPACITY_DOWN = 27,
  DP_SETTINGS_ACT_TOUCH_OPACITY_UP = 28,
  DP_SETTINGS_ACT_THEME_PREV = 29,
  DP_SETTINGS_ACT_THEME_SYSTEM = 30,
  DP_SETTINGS_ACT_THEME_LIGHT = 31,
  DP_SETTINGS_ACT_THEME_DARK = 32,
  DP_SETTINGS_ACT_MOTION_FULL = 33,
  DP_SETTINGS_ACT_MOTION_CALM = 34,
  DP_SETTINGS_ACT_TRANSITION_PIXELS = 35,
  DP_SETTINGS_ACT_TRANSITION_POWER = 36,
  DP_SETTINGS_ACT_TRANSITION_DIVE = 37,
  DP_SETTINGS_ACT_POSE_LEAP = 38,
  DP_SETTINGS_ACT_POSE_JUMP = 39,
  DP_SETTINGS_ACT_POSE_SLEEP = 40,
  DP_SETTINGS_ACT_COLOUR_DEEP = 41,
  DP_SETTINGS_ACT_COLOUR_SOFT = 42,
  DP_SETTINGS_ACT_COLOUR_LAGOON = 43,
  DP_SETTINGS_ACT_PRIVACY = 44,
  DP_SETTINGS_ACT_FULLSCREEN_TOGGLE = 45,
  DP_SETTINGS_ACT_UNDO_FORGET = 46,
  DP_SETTINGS_ACT_MENU_VOL_DOWN = 47,
  DP_SETTINGS_ACT_MENU_VOL_UP = 48,
  DP_SETTINGS_ACT_FILTER_SET = 49,
  DP_SETTINGS_ACT_PERF_HUD_SET = 50,
  DP_SETTINGS_ACT_PAD_STYLE_SET = 51,
  DP_SETTINGS_ACT_DEADZONE_DOWN = 52,
  DP_SETTINGS_ACT_DEADZONE_UP = 53,
  DP_SETTINGS_ACT_RUMBLE_SET = 54,
  DP_SETTINGS_ACT_TOUCH_MODE_SET = 55,
  DP_SETTINGS_ACT_TOUCH_HAPTICS_SET = 56,
  DP_SETTINGS_ACT_AUTO_UPDATE_TOGGLE = 57,
  DP_SETTINGS_ACT_RELEASE_SOURCES = 58,
  DP_SETTINGS_ACT_EDIT_TOUCH_LAYOUT = 59,
  DP_SETTINGS_ACT_VOLUME_SET = 60,
  DP_SETTINGS_ACT_MENU_VOL_SET = 61,
  DP_SETTINGS_ACT_TOUCH_OPACITY_SET = 62,
  DP_SETTINGS_ACT_DEADZONE_SET = 63,
  DP_SETTINGS_ACT_CHECK_UPDATES = 64,
  DP_SETTINGS_ACT_REFRESH_HZ_SET = 65
} dp_settings_action;

/** Optional callback that refreshes the Catalog underlay (and optional bare underlay without labels) after look changes. */
typedef void (*dp_settings_underlay_refresh_fn)(
  void *ctx,
  uint32_t *out_underlay,
  uint32_t *out_bare,
  int w,
  int h
);

/* the switches there are, for the slide of their knobs */
#define DP_SETTINGS_SWITCHES 6

typedef struct dp_settings_view {
  float volume;
  int muted;
  int fullscreen;
  int integer_scale;
  int menu_sounds;
  dp_motion_pref motion;
  int early_dreamports;
  dp_transition_kind transition;
  dp_logo_pose logo_pose;
  dp_logo_colour logo_colour;
  int touch_opacity;
  uint32_t save_count;
  uint32_t achievement_count;
  int drag_hover;
  int sync_enabled;
  int signed_in;
  const char *server_url;
  const char *player_name;
  int flow_kind;
  const char *flow_code;
  const char *flow_url;
  /* whether a controller is connected, for its icon beside the sound's in the top corner */
  int pad_connected;
  dp_ui_input_mode input_mode;
  /* Extended Frontier settings (zero-initialized defaults remain safe) */
  int menu_sound_volume;  /* 0..100, default 100 (0 treated as 100 unless menu_vol_explicit) */
  int menu_vol_explicit;  /* 1 when menu_sound_volume is explicitly populated */
  int display_filter;     /* 0=Sharp, 1=LCD, 2=CRT */
  int perf_hud;           /* 0=Off, 1=FPS, 2=Detailed */
  int refresh_hz;         /* 0=60 Hz, 1=75 Hz, 2=120 Hz */
  int pad_style_override; /* 0=Auto, 1=Xbox, 2=PlayStation, 3=Nintendo */
  int stick_deadzone;     /* 5..40 (0 defaults to 22) */
  int rumble_level;       /* 0=Off, 1=Low, 2=High */
  int touch_mode;         /* 0=Auto, 1=On, 2=Off */
  int touch_haptics;      /* 0=Off, 1=Light, 2=Strong */
  int can_touch_haptic;   /* 1 where touch buttons can vibrate this device */
  int auto_check_updates; /* 0/1 */
} dp_settings_view;

typedef struct dp_settings_ui {
  uint32_t pixels[DP_SETTINGS_UI_WIDTH * DP_SETTINGS_UI_HEIGHT];
  int vp_w;
  int vp_h;
  uint32_t *dyn_pixels;
  int dyn_cap;
  dp_ui_bg_cache bg_cache;
  int focus;
  int no_fullscreen; /* no Full screen row, where the launcher always fills the screen */
  int can_touch_haptic; /* show Touch haptics only where the device can vibrate */
  /* how far the page has moved up, in pixels: the title, the box and the note move as one, as the site's do */
  int scroll_px;
  double scroll_vis;
  int last_scroll_target;
  int scroll_ticked;
  /* whether a key or a controller's button has been pressed here: as on the site, focus shows only after one */
  int keyed;
  int last_sound;
  int undo_available;
  /* whether the last view drawn had a controller connected, for where the top corner's buttons go */
  int last_pad;
  dp_ui_input_mode input_mode;
  int flow_active;
  int prev_mouse_x;
  int prev_mouse_y;
  int hover_x;
  int hover_y;
  int mouse_down;
  char note[256];
  /* the words under the box as last drawn, so the links below them sit after every line (.card-note wraps) */
  char note_shown[256];
  int note_is_error;
  dp_theme_pref theme_pref;
  dp_theme_mode theme_mode;
  /* last rendered radio & switch selections, so clicking an already-picked option is a no-op like <input type="radio"> */
  int view_synced;
  int has_choices; /* 1 when any remembered choice differs from default (#forget-wrap[hidden]) */
  dp_motion_pref last_motion;
  dp_transition_kind last_transition;
  dp_logo_pose last_pose;
  dp_logo_colour last_colour;
  int last_menu_sounds;
  int last_early;
  int last_muted;
  int last_fullscreen;
  int last_scale;
  int last_vol_pct;
  int last_touch_opacity;
  /* 760 ms shape morph / 150 ms calm fade / 500 ms colour flow for the 96px Settings logo */
  dp_mark_morph *mark_morph;
  dp_ui_fade_buf fade_buf;
  /* site-matching view open/close animation (0 settled, 1 opening, 2 closing, 3 closed) */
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
  dp_settings_underlay_refresh_fn underlay_refresh_fn;
  void *underlay_refresh_ctx;
  int confirm_forget;
  int confirm_forget_choice;
  int confirm_forget_on_key;
  uint32_t switch_anim_ms;
  int active_tab;         /* 0=General, 1=Audio&Display, 2=Controls&Touch, 3=Updates */
  int out_value;          /* payload value for *_SET actions */
  int drag_slider_row;    /* -1 or active dragged slider row */
  int last_menu_vol_pct;
  int last_display_filter;
  int last_perf_hud;
  int last_refresh_hz;
  int last_pad_style;
  int last_stick_deadzone;
  int last_rumble_level;
  int last_touch_mode;
  int last_touch_haptics;
  int last_auto_updates;
} dp_settings_ui;

/** Initializes Settings screen state cleanly. */
void dp_settings_ui_init(dp_settings_ui *ui);

/** Frees any dynamic native-resolution framebuffer and cached background allocated on `ui`. */
void dp_settings_ui_free(dp_settings_ui *ui);

/** Sets the native viewport size (in pixels) used for subsequent renders and hit-testing. */
void dp_settings_ui_set_viewport(dp_settings_ui *ui, int w, int h);

/** Sets whether the primary mouse button is currently held down (for 2px :active press feel). */
void dp_settings_ui_set_mouse_down(dp_settings_ui *ui, int mouse_down);

/** Sets whether the launcher's window can go into full screen; with none, Settings has no row for it. */
void dp_settings_ui_set_can_fullscreen(dp_settings_ui *ui, int can);

/** Starts the site-matching open transition from an optional `w x h` menu underlay snapshot. */
void dp_settings_ui_begin_open(
  dp_settings_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
);

/** Starts the site-matching close transition (leaving from any in-progress open position). */
void dp_settings_ui_begin_close(dp_settings_ui *ui, dp_motion_pref motion);

/** Sets whether the Settings screen was opened via keyboard/gamepad (shows focus ring immediately). */
void dp_settings_ui_set_opened_by_key(dp_settings_ui *ui, int keyed);

/** Alias of dp_settings_ui_set_opened_by_key() for uniform screen entry wiring. */
void dp_settings_ui_set_keyed(dp_settings_ui *ui, int keyed);

/** Returns the last UI sound cue emitted by the screen (`dp_ui_sound_kind`), or -1 if none. */
int dp_settings_ui_last_sound(const dp_settings_ui *ui);

/** Enables or clears the inline "Undo" link after "Forget my choices" clears remembered settings. */
void dp_settings_ui_set_undo_available(dp_settings_ui *ui, int available);

/** Replaces the cached menu underlay in place without restarting open/close animations. */
void dp_settings_ui_set_underlay(dp_settings_ui *ui, const uint32_t *underlay, int w, int h);

/** Registers an optional callback to refresh the Catalog underlay when closing after look changes. */
void dp_settings_ui_set_underlay_refresh(
  dp_settings_ui *ui,
  dp_settings_underlay_refresh_fn fn,
  void *ctx
);

/** Drops the cached menu underlay (used when theme changed so closing does not flash the old theme). */
void dp_settings_ui_drop_underlay(dp_settings_ui *ui);

/** Gives the view the menu it opened over with no labels behind it (`w x h`, as the menu given to it to open over),
    so the labels fade on their own clock as the site's `.labels` do; without it they fade with the menu. */
void dp_settings_ui_set_bare_underlay(dp_settings_ui *ui, const uint32_t *bare, int w, int h);

/** Advances Settings view, switch-knob, and logo animations by `dt_ms` milliseconds. */
void dp_settings_ui_tick(dp_settings_ui *ui, uint32_t dt_ms);

/** Returns 1 once a closing animation started by `dp_settings_ui_begin_close` has completed. */
int dp_settings_ui_close_done(const dp_settings_ui *ui);

/** Returns 1 while a view transition, logo morph, switch slide, or smooth scroll is active. */
int dp_settings_ui_is_animating(const dp_settings_ui *ui);

/**
 * Enables inline confirmation when activating "Forget my choices" via keyboard/gamepad
 * (pointer clicks always show the inline confirmation bar). Defaults to 0 for scripted parity.
 */
void dp_settings_ui_set_confirm_forget(dp_settings_ui *ui, int enable);

/** Moves the page by a mouse wheel's notches (`wheel_y > 0` moves it down, to what is above). */
int dp_settings_ui_scroll_wheel(dp_settings_ui *ui, int wheel_y);

/** Moves the page vertically by `dy` pixels (for controller right stick). Returns 1 when changed. */
int dp_settings_ui_scroll_pixels(dp_settings_ui *ui, int dy);

/** Updates the active theme preference and resolved mode rendered on screen. */
void dp_settings_ui_set_theme(dp_settings_ui *ui, dp_theme_pref pref, dp_theme_mode mode);

/** Sets the footer status or error message shown on the Settings screen. */
void dp_settings_ui_set_note(dp_settings_ui *ui, const char *note, int is_error);

/** Renders the Settings screen at the viewport's size (640x400 when none is set) and fills `out_frame`. */
void dp_settings_ui_render(
  dp_settings_ui *ui,
  const dp_settings_view *view,
  dp_frame *out_frame
);

/**
 * Handles one frame of keyboard, controller, and mouse input on the Settings
 * screen. Returns one of `DP_SETTINGS_ACT_*`.
 */
int dp_settings_ui_step_input(
  dp_settings_ui *ui,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked
);

#ifdef __cplusplus
}
#endif

#endif

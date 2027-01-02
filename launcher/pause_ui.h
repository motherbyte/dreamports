/*
 * Web-matching in-game pause/Settings overlay sheet for the Dreamports native
 * launcher (kit/gba/styles/kit.css, ui/sheet.js, ui/quit-view.js, ui/settings.js).
 * Renders at native window resolution over a softly blurred, gently zoomed paused
 * game frame with zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_PAUSE_UI_H
#define DREAMPORTS_LAUNCHER_PAUSE_UI_H

#include "catalog.h"
#include "mark.h"
#include "setup_ui.h"
#include "theme.h"
#include "touch_ui.h"
#include "ui_draw.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DP_PAUSE_WIDTH DP_SETUP_WIDTH
#define DP_PAUSE_HEIGHT DP_SETUP_HEIGHT
#define DP_PAUSE_MOST_REWINDS 8
#define DP_PAUSE_STATE_SLOTS 4

typedef enum dp_pause_view {
  DP_PAUSE_VIEW_SETTINGS = 0,
  DP_PAUSE_VIEW_QUIT = 1,
  /* the game stopped by itself: what happened, Rewind where there is a moment to go back to, Send report, Quit */
  DP_PAUSE_VIEW_STOPPED = 2,
  /* dedicated game extras sub-view opened from the Extras button in Settings */
  DP_PAUSE_VIEW_EXTRAS = 3,
  /* Quick Save States + Game Speed + Screenshot tab */
  DP_PAUSE_VIEW_STATES = 4,
  /* Per-game/global Display, Filter, Aspect, Performance HUD, and Touch Controls tab */
  DP_PAUSE_VIEW_DISPLAY = 5
} dp_pause_view;

typedef enum dp_pause_ui_action {
  DP_PAUSE_ACT_NONE = 0,
  DP_PAUSE_ACT_RESUME = 1,
  DP_PAUSE_ACT_QUIT = 2,
  DP_PAUSE_ACT_CONTROLS = 3,
  DP_PAUSE_ACT_ACHIEVEMENTS = 4,
  DP_PAUSE_ACT_VIEWER = 5,
  DP_PAUSE_ACT_REPORT = 6,
  DP_PAUSE_ACT_LAUNCHER_SETTINGS = 7,
  DP_PAUSE_ACT_TOGGLE_EXTRA = 8,
  DP_PAUSE_ACT_TOGGLE_SOUND = 9,
  DP_PAUSE_ACT_SCALE_PREV = 10,
  DP_PAUSE_ACT_SCALE_NEXT = 11,
  DP_PAUSE_ACT_OPACITY = 12,
  DP_PAUSE_ACT_REWIND = 13,
  DP_PAUSE_ACT_REWIND_PICK = 14,
  DP_PAUSE_ACT_SEND_REPORT = 15,
  DP_PAUSE_ACT_VOLUME = 16,
  DP_PAUSE_ACT_SCREENSHOT = 17,
  DP_PAUSE_ACT_SPEED = 18,
  DP_PAUSE_ACT_STATE_SAVE = 19,
  DP_PAUSE_ACT_STATE_LOAD = 20,
  DP_PAUSE_ACT_STATE_DELETE = 21,
  DP_PAUSE_ACT_DISPLAY_SCOPE = 22,
  DP_PAUSE_ACT_DISPLAY_RESET = 23,
  DP_PAUSE_ACT_FILTER = 24,
  DP_PAUSE_ACT_ASPECT = 25,
  DP_PAUSE_ACT_FULLSCREEN = 26,
  DP_PAUSE_ACT_PERF_HUD = 27,
  DP_PAUSE_ACT_TOUCH_MODE = 28,
  DP_PAUSE_ACT_TOUCH_HAPTICS = 29,
  DP_PAUSE_ACT_EDIT_TOUCH_LAYOUT = 30,
  DP_PAUSE_ACT_REFRESH_HZ = 31
} dp_pause_ui_action;

typedef struct dp_pause_state_slot {
  int exists;
  uint64_t timestamp_ms;
  uint64_t bytes;
  const uint32_t *thumb_pixels; /* optional RGBA8888 thumbnail, caller-owned */
  int thumb_w;
  int thumb_h;
  int thumb_stride;
} dp_pause_state_slot;

typedef struct dp_pause_display_opts {
  int is_game_scope;      /* 0 = Global, 1 = This game */
  int has_game_override;  /* 1 shows Reset to global */
  int aspect_mode;        /* 0 = Original, 1 = Integer, 2 = Fill */
  int display_filter;     /* 0 = Sharp, 1 = LCD, 2 = CRT */
  int fullscreen;
  int can_fullscreen;
  int perf_hud;           /* 0 = Off, 1 = FPS, 2 = Detailed */
  int refresh_hz;         /* 0 = 60 Hz, 1 = 75 Hz, 2 = 120 Hz */
  int touch_mode;         /* 0 = Auto, 1 = On, 2 = Off */
  int touch_haptics;      /* 0 = Off, 1 = Light, 2 = Strong */
  int can_touch_haptic;   /* 1 where touch buttons can vibrate this device */
  int game_speed;         /* 50, 100, 200, 300 */
} dp_pause_display_opts;

typedef struct dp_pause_extra_item {
  char id[64];
  char name[96];
  char description[160];
  int available;
  int enabled;
} dp_pause_extra_item;

/* a scaled thumbnail at the size shown, for the graphics card's list */
typedef struct dp_pause_thumb_pic {
  uint64_t key;
  uint32_t gen;
  uint32_t *pixels;
  int cap;
  int w, h;
  const uint32_t *src;
  int sw, sh, stride;
  uint32_t src_gen;
} dp_pause_thumb_pic;

typedef struct dp_pause_ui {
  uint32_t pixels[DP_PAUSE_WIDTH * DP_PAUSE_HEIGHT];
  int vp_w;
  int vp_h;
  uint32_t *dyn_pixels;
  int dyn_cap;

  uint32_t *game_bg;
  int game_w;
  int game_h;
  uint32_t *bg_sharp;
  uint32_t *bg_blurred;
  /* the window as it is under the sheet, when it was told: its size in its own pixels, how many of them one of the
     sheet's takes, and the step a game's picked size counts in on its screen */
  struct {
    int w, h;
    float menu_scale, screen_step;
  } win;
  /* where the game is in that window, when something else than its picked size says so; empty when nothing does */
  dp_touch_rect game_place;
  int bg_w;
  int bg_h;
  int bg_mode;
  int bg_scale;
  int bg_int_scale;
  int bg_valid;

  uint32_t *sheet_buf;
  int sheet_buf_cap;
  uint32_t *sheet_old;
  int sheet_old_cap;
  int sheet_old_w;
  int sheet_old_h;

  dp_pause_view view;
  int focus;
  int return_focus;
  int keyed;
  int hover_x;
  int hover_y;
  int mouse_down;
  int scroll_top;
  double scroll_vis;
  int scroll_last_top;
  int animate_scroll;
  int sliding; /* a finger that landed on the slider is still down */
  int mouse_sliding; /* primary mouse button started dragging a slider */
  int max_scroll;
  int last_sound; /* pending dp_ui_sound_kind or -1 */
  dp_ui_fade_buf fade_buf;

  int has_achievements;
  int earned_achievements;
  int total_achievements;
  int ach_beaten;
  int ach_mastered;
  int has_viewer;

  dp_pause_extra_item extras[DP_CATALOG_MAX_EXTRAS];
  uint32_t extra_count;
  int extras_implemented;

  int base_game_w;
  int base_game_h;
  int sound_on;
  int display_scale;
  int integer_scale;
  int size_settled; /* the touch buttons say how large the game is, so there's no size to pick */
  int touch_opacity;

  char note[256];
  int note_is_error;
  uint32_t note_ms;

  /* the stopped view: what happened in a line, how far back the game can go (seconds, shortest first), which of
     them is picked, and whether the report has gone */
  char stopped_text[160];
  char stopped_promise[200];
  int rewind_seconds[DP_PAUSE_MOST_REWINDS];
  int rewind_count;
  int rewind_pick;
  int report_sent;

  dp_theme_pref theme_pref;
  dp_theme_mode theme_mode;
  dp_ui_input_mode input_mode;
  int pad_connected;

  dp_motion_pref motion;
  uint32_t blink_ms;
  int open_anim;
  uint32_t open_ms;
  uint32_t open_dur;
  int close_anim;
  int close_finished;
  uint32_t close_ms;
  uint32_t close_dur;
  int morph_anim;
  uint32_t morph_ms;
  uint32_t morph_dur;
  /* the first twelve rows coming up one after another (sheet.js, `.sheet-rise > *`): 1 as the sheet opens, 2 as one
     page hands over to another, 0 at rest */
  int rows_kind;
  uint32_t rows_ms;
  uint32_t *rows_full;
  int rows_full_cap;
  /* the page's colour coming up over everything as the game is left (`.sheet-cover`) */
  int cover_anim;
  uint32_t cover_ms;
  uint32_t cover_dur;
  uint32_t *cover_buf;
  int cover_cap;
  int cover_w;
  int cover_h;
  int cover_mode;

  int show_opacity;
  int volume_pct;
  int settings_rewind_seconds[DP_PAUSE_MOST_REWINDS];
  int settings_rewind_count;
  int settings_rewind_pick;
  int active_slider_kind;
  uint32_t *blur_a;
  int blur_a_cap;
  uint32_t *blur_b;
  int blur_b_cap;
  uint32_t switch_anim_ms;

  int states_supported;
  dp_pause_state_slot state_slots[DP_PAUSE_STATE_SLOTS];
  uint64_t states_now_ms;
  int confirm_delete_slot;   /* -1 or 0..3 */
  int confirm_delete_choice; /* 0 = Cancel, 1 = Delete */
  dp_pause_display_opts display;
  int game_speed;            /* synced with display.game_speed: 50, 100, 200, 300 */

  /* the graphics card's names for what is made once and shown again (canvas.h) */
  uint64_t bg_sharp_key;
  uint32_t bg_sharp_gen;
  uint64_t bg_blurred_key;
  uint32_t bg_blurred_gen;
  uint64_t cover_key;
  uint32_t cover_gen;
  uint64_t shadow_key;
  uint32_t shadow_gen;
  uint32_t *shadow_px;
  size_t shadow_cap;
  int shadow_valid;
  int shadow_x, shadow_y, shadow_w, shadow_h;
  int shadow_sx, shadow_sy, shadow_sw, shadow_sh, shadow_dark;
  float shadow_alpha;
  uint64_t scaled_key;
  uint32_t scaled_gen;
  uint32_t *scaled_px;
  size_t scaled_cap;
  uint32_t thumb_src_gen[DP_PAUSE_STATE_SLOTS];
  dp_pause_thumb_pic thumb_pic[DP_PAUSE_STATE_SLOTS];
} dp_pause_ui;

/** Initializes in-game Settings sheet state cleanly. */
void dp_pause_ui_init(dp_pause_ui *ui);

/** Frees all dynamic framebuffers and caches owned by `ui`. */
void dp_pause_ui_free(dp_pause_ui *ui);

/** Sets the native viewport size (in pixels) used for rendering and hit-testing. */
void dp_pause_ui_set_viewport(dp_pause_ui *ui, int w, int h);

/**
 * Tells the sheet the window it covers, `w` by `h` of its own pixels: one of the sheet's takes `menu_scale` of them, and a
 * game's picked size counts in `screen_step` (`dp_display_scale_rect`), so the game stays where it was. Untold, the
 * window is as large as the sheet.
 */
void dp_pause_ui_set_window(dp_pause_ui *ui, int w, int h, float menu_scale, float screen_step);

/**
 * Tells the sheet where the game is in that window, in the window's own pixels, when the touch buttons say so and not its
 * picked size. With NULL the picked size says it again.
 */
void dp_pause_ui_set_game_place(dp_pause_ui *ui, const dp_touch_rect *place);

/** Captures the paused game's framebuffer to show and blur softly behind the sheet. */
void dp_pause_ui_set_game_frame(dp_pause_ui *ui, const uint32_t *pixels, int width, int height, int stride_pixels);

/** Invalidates the cached sharp/blurred backdrop (e.g. after changing resolution scale). */
void dp_pause_ui_invalidate_bg(dp_pause_ui *ui);

/** Populates extras from `copies` (and `info->extras` descriptions) for live in-game toggling. */
void dp_pause_ui_set_extras(dp_pause_ui *ui, const dp_module_info *info, const dp_copies_state *copies);

/** Updates the active theme preference and resolved mode rendered on screen. */
void dp_pause_ui_set_theme(dp_pause_ui *ui, dp_theme_pref pref, dp_theme_mode mode);

/** Updates the active input hint mode (keys, controller, or touch) and controller indicator. */
void dp_pause_ui_set_input_mode(dp_pause_ui *ui, dp_ui_input_mode mode, int pad_connected);

/** Sets a short status or error message inside the sheet. */
void dp_pause_ui_set_note(dp_pause_ui *ui, const char *note, int is_error);

/**
 * Shows the stopped view in place of Settings, for a game that stopped by itself: `text` says what happened in one
 * short line, and `seconds[0..count-1]` are how far back the game can be put, shortest first, none for a game that
 * can't go back. `promise` is what a report sends, shown under Send report until dp_pause_ui_set_note() puts how
 * the sending ended in its place. Nothing in this view goes back to the game but Rewind.
 */
void dp_pause_ui_set_stopped(dp_pause_ui *ui, const char *text, const char *promise, const int *seconds, int count);

/**
 * The stopped view's line for a game that stopped for the reason `why`, its own words for it: a part of the game with
 * no code yet, where the game stops itself (docs/STANDARD.md, Stops), or anything else that went wrong. `can_go_back`
 * is whether the view has Rewind.
 */
const char *dp_pause_stopped_line(const char *why, int can_go_back);

/** How many seconds back the player picked in the stopped view, or 0 when the game can't go back. */
int dp_pause_ui_rewind_seconds(const dp_pause_ui *ui);

/** Says in the stopped view that the report has gone, so Send report isn't offered twice. */
void dp_pause_ui_set_report_sent(dp_pause_ui *ui, int sent);

/** Writes "10 seconds", "1 minute" or "5 minutes" for `seconds` into `out`. */
void dp_pause_ui_span_words(int seconds, char *out, size_t out_size);

/** Updates hover coordinates and pressed state for clickable sheet rows/buttons. */
void dp_pause_ui_set_mouse(dp_pause_ui *ui, int mouse_x, int mouse_y, int mouse_down);

/** Shows or hides the Touch button opacity row (defaults to 1 for backward compatibility). */
void dp_pause_ui_set_touch_visible(dp_pause_ui *ui, int visible);

/** Sets the live game volume percentage (`0..100`) shown on the Sound row slider. */
void dp_pause_ui_set_volume(dp_pause_ui *ui, int volume_pct);

/** Returns the current live game volume percentage (`0..100`). */
int dp_pause_ui_volume(const dp_pause_ui *ui);

/**
 * Exposes an optional voluntary Rewind row inside DP_PAUSE_VIEW_SETTINGS when rewind
 * history is available (`count > 0`, shortest span first in `seconds`). Pass `count == 0` to hide.
 */
void dp_pause_ui_set_rewind_available(dp_pause_ui *ui, const int *seconds, int count);

/** Populates Save State slot metadata/thumbnails and whether quick states are supported for this game. */
void dp_pause_ui_set_states(
  dp_pause_ui *ui,
  int supported,
  const dp_pause_state_slot slots[DP_PAUSE_STATE_SLOTS],
  uint64_t now_ms
);

/** Populates Display tab options (per-game/global scope, aspect, filter, fullscreen, HUD, touch, speed). */
void dp_pause_ui_set_display(dp_pause_ui *ui, const dp_pause_display_opts *opts);

/** Updates the active game speed percentage (`50`, `100`, `200`, or `300`). */
void dp_pause_ui_set_speed(dp_pause_ui *ui, int speed_pct);

/** Returns 1 while open/close/morph/row-rise/quit-cover/scroll/note/switch animations are running. */
int dp_pause_ui_is_animating(const dp_pause_ui *ui);

/** Starts the Web sheet rise + veil + backdrop blur open transition. */
void dp_pause_ui_begin_open(dp_pause_ui *ui, dp_motion_pref motion);

/** Starts the Web sheet fade + scale + unblur close transition. */
void dp_pause_ui_begin_close(dp_pause_ui *ui, dp_motion_pref motion);

/** Returns 1 once the close transition has finished (or closing without animation). */
int dp_pause_ui_close_done(const dp_pause_ui *ui);

/**
 * Starts the page's colour coming up over everything as the game is left, over 280 ms (120 ms with Calm motion), as
 * the kit's quit() does for a game not opened by the launcher's menu (sheet.js, `.sheet-cover`).
 */
void dp_pause_ui_begin_quit(dp_pause_ui *ui, dp_motion_pref motion);

/** Returns 1 once the cover started by dp_pause_ui_begin_quit() is whole. */
int dp_pause_ui_quit_done(const dp_pause_ui *ui);

/** Advances note, pause-bar blink, and open/close/morph transitions by `dt_ms` milliseconds. */
void dp_pause_ui_tick(dp_pause_ui *ui, uint32_t dt_ms);

/** Moves the rows by `dy` pixels, down to what is below when positive, as a finger that pulls them does. */
int dp_pause_ui_scroll_pixels(dp_pause_ui *ui, int dy);

/**
 * Lets a finger move the sheet's slider: Button opacity's, or how far to rewind. `landed` says it was put down just now,
 * at `from_x`, `from_y`, and `x` where it is. Returns 1 while a finger that landed on the slider is down, with what the
 * launcher is to do about it in `out_action`, as dp_pause_ui_step_input() returns it. Call it only while one is down.
 */
int dp_pause_ui_slide(dp_pause_ui *ui, int landed, int from_x, int from_y, int x, int *out_action);

/** Scrolls overflowing sheet content via mouse wheel or right stick (`wheel_y > 0` scrolls up). */
int dp_pause_ui_scroll_wheel(dp_pause_ui *ui, int wheel_y);

/**
 * Handles navigation, slider/scale adjustment, back/close, and mouse clicks.
 * Returns one of `dp_pause_ui_action`; when `DP_PAUSE_ACT_TOGGLE_EXTRA` is returned,
 * writes the extra index into `*out_extra_idx`.
 */
int dp_pause_ui_step_input(
  dp_pause_ui *ui,
  uint32_t ui_keys,
  int sheet_toggle,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  int *out_extra_idx
);

/** Returns and clears the most recent pending UI sound cue (`dp_ui_sound_kind`), or -1 if none. */
int dp_pause_ui_take_sound(dp_pause_ui *ui);

/** Renders the blurred paused backdrop and animated Settings / Quit sheet into `out_frame`. */
void dp_pause_ui_render(dp_pause_ui *ui, dp_frame *out_frame);

#ifdef __cplusplus
}
#endif

#endif

/*
 * Interactive pixel-font Trophies / Achievements screen and toast banner renderer
 * for the Dreamports native launcher, matching src/components/AchievementsCard.astro
 * and src/styles/global.css. Renders at native window resolution with zero SDL3.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_ACHIEVEMENTS_UI_H
#define DREAMPORTS_LAUNCHER_ACHIEVEMENTS_UI_H

#include "achievements.h"
#include "catalog.h"
#include "labels_bg.h"
#include "mark.h"
#include "setup_ui.h"
#include "theme.h"
#include "ui_draw.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_ACHIEVEMENTS_UI_WIDTH DP_SETUP_WIDTH
#define DP_ACHIEVEMENTS_UI_HEIGHT DP_SETUP_HEIGHT
#define DP_ACHIEVEMENT_TOAST_MIN_WIDTH 116
#define DP_ACHIEVEMENT_TOAST_WIDTH 320
#define DP_ACHIEVEMENT_TOAST_HEIGHT 40
#define DP_HUD_TOAST_WIDTH 320
#define DP_HUD_TOAST_HEIGHT 56
#define DP_ACHIEVEMENTS_UI_MAX_ORDERED 512
#define DP_HUD_TOAST_QUEUE_MAX 8
#define DP_PERF_HUD_MAX_W 340
#define DP_PERF_HUD_MAX_H 44

typedef enum dp_toast_accent {
  DP_TOAST_ACCENT_DEFAULT = 0,
  DP_TOAST_ACCENT_BEATEN = 1,
  DP_TOAST_ACCENT_MASTERED = 2
} dp_toast_accent;

typedef enum dp_toast_kind {
  DP_TOAST_TROPHY = 0,
  DP_TOAST_SCREENSHOT = 1,
  DP_TOAST_SAVE_STATE = 2,
  DP_TOAST_STATE = 2,
  DP_TOAST_SAVE_WARN = 3,
  DP_TOAST_CONTROLLER = 4,
  DP_TOAST_SYNC = 5
} dp_toast_kind;

typedef struct dp_hud_toast_item {
  dp_toast_kind kind;
  dp_toast_accent accent;
  int is_error;
  char kicker[48];
  char title[96];
  char detail[128];
} dp_hud_toast_item;

typedef struct dp_hud_toast_queue {
  dp_hud_toast_item items[DP_HUD_TOAST_QUEUE_MAX];
  int count;
  uint32_t elapsed_ms;
  uint32_t pixels[DP_HUD_TOAST_WIDTH * DP_HUD_TOAST_HEIGHT];
} dp_hud_toast_queue;

typedef enum dp_perf_hud_mode {
  DP_PERF_HUD_OFF = 0,
  DP_PERF_HUD_FPS = 1,
  DP_PERF_HUD_DETAILED = 2
} dp_perf_hud_mode;

typedef struct dp_perf_hud_stats {
  float fps;
  float target_fps;
  float frame_ms;
  float audio_skew_pct;
  int speed_pct;        /* 100 = 1x */
  char scale_label[16]; /* e.g. "2x", "Fit" */
} dp_perf_hud_stats;

typedef struct dp_achievement_toast_opts {
  const char *kicker;      /* Optional header override (NULL uses accent-appropriate default) */
  const char *title;       /* Primary title line */
  const char *description; /* Optional short description line below the title */
  dp_toast_accent accent;  /* Default gold, Beaten emerald, or Mastered gold accent */
  int overflow_count;      /* Optional queued count > 0, shown as "+N more" in header */
} dp_achievement_toast_opts;

typedef struct dp_ach_cached_entry {
  int orig_idx;
  int earned;
  int64_t ts;
} dp_ach_cached_entry;

typedef enum dp_achievements_action {
  DP_ACHIEVEMENTS_ACT_NONE = 0,
  DP_ACHIEVEMENTS_ACT_BACK = 1,
  DP_ACHIEVEMENTS_ACT_THEME = 2,
  DP_ACHIEVEMENTS_ACT_SOUND = 3
} dp_achievements_action;

typedef void (*dp_achievements_labels_fn)(
  dp_labels_bg *bg,
  uint32_t *fb,
  int w,
  int h,
  int card_w,
  int row_y,
  const dp_theme_palette *pal,
  dp_theme_mode mode,
  dp_motion_pref motion,
  uint64_t anim_ms,
  int show_rows,
  dp_ui_bg_cache *bg_cache
);

typedef struct dp_achievements_ui {
  uint32_t pixels[DP_ACHIEVEMENTS_UI_WIDTH * DP_ACHIEVEMENTS_UI_HEIGHT];
  int vp_w;
  int vp_h;
  uint32_t *dyn_pixels;
  int dyn_cap;
  dp_ui_bg_cache bg_cache;
  int selected;
  int scroll;
  int max_scroll;
  double scroll_vis;
  int last_scroll_target;
  int scroll_ticked;
  int focus_back;
  int keyed;
  int last_sound;
  int prev_mouse_x;
  int prev_mouse_y;
  int hover_x;
  int hover_y;
  dp_theme_pref theme_pref;
  dp_theme_mode theme_mode;
  dp_ui_input_mode input_mode;
  dp_logo_pose logo_pose;
  dp_logo_colour logo_colour;
  int menu_sounds;
  int pad_connected;
  int mouse_down;
  dp_labels_bg *labels_bg;
  dp_achievements_labels_fn labels_draw;
  dp_motion_pref motion;
  uint64_t anim_ms;
  int labels_card_w;
  int labels_row_y;
  dp_ui_view_anim view_anim;
  dp_ui_fade_buf fade_buf;
  int cached_valid;
  char cached_game_id[128];
  uint32_t cached_ach_count;
  int cached_total;
  int cached_earned_n;
  int cached_locked_n;
  dp_ach_cached_entry cached_order[DP_ACHIEVEMENTS_UI_MAX_ORDERED];
} dp_achievements_ui;

/** Initializes selection and scroll state for the Achievements screen. */
void dp_achievements_ui_init(dp_achievements_ui *ui);

/** Frees any dynamic native-resolution framebuffer and cached background allocated on `ui`. */
void dp_achievements_ui_free(dp_achievements_ui *ui);

/** Sets the native viewport size (in pixels) used for subsequent renders and hit-testing. */
void dp_achievements_ui_set_viewport(dp_achievements_ui *ui, int w, int h);

/** Moves the rows by `dy` pixels, down to what is below when positive, as a finger that pulls them does. */
int dp_achievements_ui_scroll_pixels(dp_achievements_ui *ui, const dp_catalog_game *game, int dy);

/** Scrolls visible trophies by mouse wheel delta (`wheel_y > 0` scrolls up). */
int dp_achievements_ui_scroll_wheel(dp_achievements_ui *ui, const dp_catalog_game *game, int wheel_y);

/** Updates the theme preference and resolved mode rendered on screen. */
void dp_achievements_ui_set_theme(dp_achievements_ui *ui, dp_theme_pref pref, dp_theme_mode mode);

/** Updates the active input hint mode (keys, controller, or touch). */
void dp_achievements_ui_set_input_mode(dp_achievements_ui *ui, dp_ui_input_mode mode);

/** Updates the shared top bar state (dolphin logo pose/colour, menu sounds, and controller indicator). */
void dp_achievements_ui_set_bar(
  dp_achievements_ui *ui,
  dp_logo_pose pose,
  dp_logo_colour colour,
  int menu_sounds,
  int pad_connected
);

/** Attaches the shared drifting labels wall and animation clock shown behind the Trophies screen. */
void dp_achievements_ui_set_labels(
  dp_achievements_ui *ui,
  dp_achievements_labels_fn draw_fn,
  dp_labels_bg *labels_bg,
  dp_motion_pref motion,
  uint64_t anim_ms,
  int card_w,
  int row_y
);

/** Sets whether keyboard/gamepad focus outlines should be shown on entry. */
void dp_achievements_ui_set_keyed(dp_achievements_ui *ui, int keyed);

/** Returns the last UI sound cue emitted by the screen (`dp_ui_sound_kind`), or -1 if none. */
int dp_achievements_ui_last_sound(const dp_achievements_ui *ui);

/** Sets whether the primary mouse button is currently held down (for 2px :active press feel). */
void dp_achievements_ui_set_mouse_down(dp_achievements_ui *ui, int mouse_down);

/** Starts the site-matching open transition from an optional `w x h` menu underlay snapshot. */
void dp_achievements_ui_begin_open(
  dp_achievements_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
);

/** Starts the site-matching close transition. */
void dp_achievements_ui_begin_close(dp_achievements_ui *ui, dp_motion_pref motion);

/** Advances the open/close transition and background labels drift by `dt_ms` milliseconds. */
void dp_achievements_ui_tick(dp_achievements_ui *ui, uint32_t dt_ms);

/** Returns 1 once a closing animation started by `dp_achievements_ui_begin_close` has completed. */
int dp_achievements_ui_close_done(const dp_achievements_ui *ui);

/** Returns 1 while transitions, smooth scroll, or drifting background labels need animation frames. */
int dp_achievements_ui_is_animating(const dp_achievements_ui *ui);

/**
 * Renders the Achievements screen for `game` (using `game->achievements`
 * grouped into Earned newest-first and Locked, or an empty state).
 */
void dp_achievements_ui_render(
  dp_achievements_ui *ui,
  const dp_catalog_game *game,
  const dp_achievements_store *store,
  dp_frame *out_frame
);

/**
 * Handles one frame of keyboard, controller, and mouse input on the Achievements
 * screen cleanly. Returns one of `DP_ACHIEVEMENTS_ACT_*`.
 */
int dp_achievements_ui_step_input(
  dp_achievements_ui *ui,
  const dp_catalog_game *game,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked
);

/**
 * Renders an in-game trophy unlock notification toast (trophy and title only) into `pixels`
 * (`width` x `height`, up to DP_ACHIEVEMENT_TOAST_WIDTH x DP_ACHIEVEMENT_TOAST_HEIGHT) and fills `out_frame`.
 */
void dp_achievements_render_toast(
  const char *title,
  dp_theme_mode mode,
  uint32_t *pixels,
  int width,
  int height,
  dp_frame *out_frame
);

/**
 * Renders a trophy unlock notification toast (trophy and title only) with accent border styling.
 * Header kicker, description, and overflow fields on `opts` are ignored.
 */
void dp_achievements_render_toast_ex(
  const dp_achievement_toast_opts *opts,
  dp_theme_mode mode,
  uint32_t *pixels,
  int width,
  int height,
  dp_frame *out_frame
);

/** Initializes a generalized in-game HUD toast queue cleanly. */
void dp_hud_toast_queue_init(dp_hud_toast_queue *q);

/** Enqueues a toast (capacity DP_HUD_TOAST_QUEUE_MAX). Returns 1 if queued, 0 if full or invalid. */
int dp_hud_toast_queue_push(dp_hud_toast_queue *q, const dp_hud_toast_item *item);

/**
 * Advances the active toast clock by `dt_ms` (220ms slide-in, 3200ms dwell, 180ms fade-out;
 * instant snap under DP_MOTION_CALM), pops expired entries, and outputs compositor alpha & X offset.
 * Returns 1 while a toast remains active, 0 when the queue is empty.
 */
int dp_hud_toast_queue_tick(
  dp_hud_toast_queue *q,
  uint32_t dt_ms,
  dp_motion_pref motion,
  uint8_t *out_alpha,
  int *out_offset_x
);

/**
 * Renders the active head toast into `q->pixels` (content-sized W x 40 with trophy and title only
 * for DP_TOAST_TROPHY; 320 x 56 with "+N more" overflow badge for other HUD toasts) and fills
 * `out_frame` ready for `dp_host_set_hud_slot(DP_HUD_SLOT_TOAST, ...)`. Returns 1 when drawn.
 */
int dp_hud_toast_queue_render(dp_hud_toast_queue *q, dp_theme_mode mode, dp_frame *out_frame);

/** Returns 1 if at least one toast is currently active in `q`, 0 otherwise. */
int dp_hud_toast_queue_active(const dp_hud_toast_queue *q);

/**
 * Renders the top-left Performance HUD pill (`DP_PERF_HUD_FPS` or `DP_PERF_HUD_DETAILED`)
 * into `pixels` (`cap_w x cap_h`, expected `DP_PERF_HUD_MAX_W x DP_PERF_HUD_MAX_H`) with
 * `DP_TOK_NIGHT` 82% scrim and `#eef4ff` ink, filling `out_frame` with the tight pill bounds.
 * Returns 0 when `mode == DP_PERF_HUD_OFF`.
 */
int dp_hud_render_perf(
  dp_perf_hud_mode mode,
  const dp_perf_hud_stats *stats,
  int compact,
  uint32_t *pixels,
  int cap_w,
  int cap_h,
  dp_frame *out_frame
);

#ifdef __cplusplus
}
#endif

#endif

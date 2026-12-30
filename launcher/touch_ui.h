/*
 * On-screen Xbox touch controls drawn as dreamports.net draws them
 * (kit/gba/ui/touch.js, kit/gba/input.js, kit/gba/styles/kit.css).
 * Pure C11, MIT licensed, zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_TOUCH_UI_H
#define DREAMPORTS_LAUNCHER_TOUCH_UI_H

#include <stddef.h>
#include <stdint.h>
#include "controls.h"
#include "module.h"
#include "theme.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_TOUCH_OPACITY_MIN 20
#define DP_TOUCH_OPACITY_MAX 100
#define DP_TOUCH_OPACITY_STEP 5
#define DP_TOUCH_OPACITY_DEFAULT 60
#ifndef DP_TOUCH_SCALE_MIN
#define DP_TOUCH_SCALE_MIN 75
#endif
#ifndef DP_TOUCH_SCALE_MAX
#define DP_TOUCH_SCALE_MAX 150
#endif
#ifndef DP_TOUCH_SCALE_STEP
#define DP_TOUCH_SCALE_STEP 5
#endif
#define DP_TOUCH_MAX_FINGERS 16u

/* Console-aware touch button visibility bitmask. */
#define DP_TOUCH_BTN_DPAD       (1u << 0)
#define DP_TOUCH_BTN_A          (1u << 1)
#define DP_TOUCH_BTN_B          (1u << 2)
#define DP_TOUCH_BTN_X          (1u << 3)
#define DP_TOUCH_BTN_Y          (1u << 4)
#define DP_TOUCH_BTN_LB         (1u << 5)
#define DP_TOUCH_BTN_RB         (1u << 6)
#define DP_TOUCH_BTN_LT         (1u << 7)
#define DP_TOUCH_BTN_RT         (1u << 8)
#define DP_TOUCH_BTN_SELECT     (1u << 9)
#define DP_TOUCH_BTN_START      (1u << 10)
#define DP_TOUCH_BTN_LSTICK     (1u << 11)
#define DP_TOUCH_BTN_ALL_LEGACY 0x7FFu

/* Palette matching kit/gba/styles/kit.css (ABGR8888: R in low byte). */
#define DP_TOUCH_COL_FRAME    0xFF945D4Au /* #4a5d94 */
#define DP_TOUCH_COL_FILL     0xFF40120Bu /* #0b1240 */
#define DP_TOUCH_COL_INK      0xFFFFF4EEu /* #eef4ff */
#define DP_TOUCH_COL_HELD     0xFFFFD18Fu /* #8fd1ff */
#define DP_TOUCH_COL_HELD_INK 0xFF38170Au /* #0a1738 */
#define DP_TOUCH_COL_Y        0xFF5AD6FFu /* #ffd65a */
#define DP_TOUCH_COL_X        0xFFFFA974u /* #74a9ff */
#define DP_TOUCH_COL_B        0xFF6B7AFFu /* #ff7a6b */
#define DP_TOUCH_COL_A        0xFF6ADC7Fu /* #7fdc6a */

typedef enum dp_touch_mode {
  DP_TOUCH_MODE_AUTO = 0,
  DP_TOUCH_MODE_ON = 1,
  DP_TOUCH_MODE_OFF = 2
} dp_touch_mode;

typedef enum dp_touch_event_kind {
  DP_TOUCH_DOWN = 0,
  DP_TOUCH_MOVE = 1,
  DP_TOUCH_UP = 2,
  DP_TOUCH_CANCEL = 3
} dp_touch_event_kind;

typedef struct dp_touch_rect {
  int x;
  int y;
  int w;
  int h;
} dp_touch_rect;

typedef struct dp_touch_safe_area {
  int top;
  int bottom;
  int left;
  int right;
} dp_touch_safe_area;

/**
 * Where everything lies in a window of `win_w` by `win_h` of its own pixels. The buttons, the Menu button too, lie in
 * pixels of their own, as large as the website's: `area_w` by `area_h` of them from the window's top left corner, each
 * `scale` of the window's pixels across. Only `room`, `screen_rect` and `game_rect` are in the window's pixels.
 */
typedef struct dp_touch_layout {
  int win_w;
  int win_h;
  int area_w;
  int area_h;
  float scale;
  int portrait;
  int controls_visible;
  int pad_size;

  dp_touch_rect menu_btn;
  dp_touch_rect dpad;
  dp_touch_rect face;
  dp_touch_rect y_btn;
  dp_touch_rect x_btn;
  dp_touch_rect b_btn;
  dp_touch_rect a_btn;
  dp_touch_rect shoulders_left;
  dp_touch_rect shoulders_right;
  dp_touch_rect lt_btn;
  dp_touch_rect lb_btn;
  dp_touch_rect rb_btn;
  dp_touch_rect rt_btn;
  dp_touch_rect select_btn;
  dp_touch_rect start_btn;

  dp_touch_rect room;        /* what the buttons leave for the game's picture */
  float game_scale;          /* how many of the window's pixels each of the game's takes in it */
  dp_touch_rect screen_rect; /* the original screen, in the middle of the room */
  dp_touch_rect game_rect;   /* all the game shows: the original screen, or a wider view with it in the middle */

  int dpad_covers;
  int left_shoulders_covers;
  int right_shoulders_covers;
  int select_covers;
  int start_covers;
  int face_covers;

  uint32_t btn_mask;
  int single_shoulders;
  dp_touch_rect stick;
  int stick_covers;
  char lb_label[8];
  char rb_label[8];
  char lt_label[8];
  char rt_label[8];
} dp_touch_layout;

typedef enum dp_touch_target {
  DP_TOUCH_TGT_NONE = 0,
  DP_TOUCH_TGT_MENU = 1,
  DP_TOUCH_TGT_DPAD = 2,
  DP_TOUCH_TGT_A = 3,
  DP_TOUCH_TGT_B = 4,
  DP_TOUCH_TGT_X = 5,
  DP_TOUCH_TGT_Y = 6,
  DP_TOUCH_TGT_LB = 7,
  DP_TOUCH_TGT_RB = 8,
  DP_TOUCH_TGT_LT = 9,
  DP_TOUCH_TGT_RT = 10,
  DP_TOUCH_TGT_SELECT = 11,
  DP_TOUCH_TGT_START = 12,
  DP_TOUCH_TGT_GAME_SCREEN = 13,
  DP_TOUCH_TGT_LSTICK = 14
} dp_touch_target;

typedef struct dp_touch_finger {
  int active;
  uint64_t finger_id;
  dp_touch_target target;
  uint32_t dpad_mask;
  float last_x;
  float last_y;
  uint32_t face_mask;
} dp_touch_finger;

typedef struct dp_touch_ui {
  int opacity;
  dp_touch_finger fingers[DP_TOUCH_MAX_FINGERS];
  uint32_t held_pad_mask; /* bitmask shifted by dp_pad_code */
  int menu_held;
  int menu_pressed;
  int combo_triggered;
  int select_wait;
  int start_wait;
  int select_spent;
  int start_spent;
  int has_game_touch;
  int game_w;
  int game_h;
  int game_touch_x;
  int game_touch_y;
  int game_touch_w;
  int game_touch_h;
  int screen_touch_down;
  int32_t screen_touch_x;
  int32_t screen_touch_y;

  char console_id[32];
  uint32_t btn_mask;
  float stick_x;
  float stick_y;
  int stick_held;
  int stick_dir_was; /* the last recompute had a stick direction, so moving around ticks once */
  int press_pending; /* a button or new direction became held since it was last taken */
} dp_touch_ui;

#define DP_TOUCH_PULL_TRAIL 8u

/**
 * A finger on a menu, everything in a menu's pixels. One that lifts where it landed has tapped what is there. One that
 * goes further is a pull: it presses nothing, the rows follow it, and they glide on when it lets go while moving. A
 * finger put on gliding rows only stops them. The first finger counts, and one put beside it only makes it no tap.
 */
typedef struct dp_touch_pull {
  int down;
  uint64_t finger_id;
  float from_x; /* where it landed */
  float from_y;
  float x; /* where it is, or was as it lifted */
  float y;
  int landed; /* since the last dp_touch_pull_step() */
  int tapped;
  int pulled;  /* it went further than a tap does */
  int no_tap;  /* it stopped a glide, or isn't alone */
  int held;    /* it's on something it moves itself, so it scrolls nothing */
  int along_x; /* the ways it may scroll: a pull that is nearly straight is quite straight */
  int along_y;
  float due_x; /* how far the rows still have to go */
  float due_y;
  float speed_x; /* the glide's, in pixels per millisecond */
  float speed_y;
  uint64_t glide_ms; /* when the glide was last moved on */
  struct {
    float x;
    float y;
    uint64_t ms;
  } trail[DP_TOUCH_PULL_TRAIL]; /* its last places, for how fast it went as it let go */
  uint32_t trail_count;
} dp_touch_pull;

/** What a finger on a menu did since the last step. */
typedef struct dp_touch_pull_news {
  int landed;
  int tapped;
  int scroll_x; /* how much further the rows go: down and to the right when positive */
  int scroll_y;
} dp_touch_pull_news;

/** Takes one touch event of a menu, `x` and `y` in the menu's pixels. */
void dp_touch_pull_pointer(dp_touch_pull *pull, uint64_t finger_id, float x, float y, dp_touch_event_kind kind, uint64_t now_ms);

/** Moves a glide on to `now_ms`, and tells what the finger did since the last step. */
void dp_touch_pull_step(dp_touch_pull *pull, uint64_t now_ms, dp_touch_pull_news *out);

/** The finger is on something it moves itself, such as a slider: it scrolls nothing until it lifts, nor after. */
void dp_touch_pull_hold(dp_touch_pull *pull);

/** Nothing under the finger goes sideways, so neither does a pull or its glide. */
void dp_touch_pull_upright(dp_touch_pull *pull);

/** Stops a glide where it is, as when the rows have come to their end: the next finger's tap is a tap again. */
void dp_touch_pull_stop(dp_touch_pull *pull);

/** Parses `--touch-controls` mode (`auto`, `on`, `off`). Returns 1 on valid string. */
int dp_touch_parse_mode(const char *text, dp_touch_mode *out_mode);

/** Canonical lowercase name of `mode`. */
const char *dp_touch_mode_name(dp_touch_mode mode);

/** Clamps and snaps `opacity` into `[20, 100]` at steps of 5 (default 60 if <= 0). */
int dp_touch_clamp_opacity(int opacity);

/** Returns 1 if the on-screen controller should currently be shown. */
int dp_touch_ui_should_show(
  dp_touch_mode mode,
  int is_android,
  int touch_seen,
  int gamepad_connected
);

/** Initializes `ui` cleanly with default 60% opacity and cleared finger slots. */
void dp_touch_ui_init(dp_touch_ui *ui, int opacity);

/** Configures game screen size and optional touch sub-rectangle (e.g. NDS lower screen). */
void dp_touch_ui_set_game(
  dp_touch_ui *ui,
  int game_w,
  int game_h,
  int has_touch,
  int touch_x,
  int touch_y,
  int touch_w,
  int touch_h
);

/** Clears all held fingers and edges (for example when a physical gamepad connects). */
void dp_touch_ui_release_all(dp_touch_ui *ui);

/** Returns 1 once when a button or new direction became held, then clears it, for one tick a press. */
int dp_touch_ui_take_press(dp_touch_ui *ui);

/** Returns the console-appropriate `DP_TOUCH_BTN_*` bitmask for `console_id` (or `DP_TOUCH_BTN_ALL_LEGACY`). */
uint32_t dp_touch_mask_for_console(const char *console_id);

/** Configures `ui` to show the touch controls appropriate for `console_id` (NULL resets to all legacy controls). */
void dp_touch_ui_set_console(dp_touch_ui *ui, const char *console_id);

/** Configures an explicit `DP_TOUCH_BTN_*` visibility bitmask on `ui` (0 resets to `DP_TOUCH_BTN_ALL_LEGACY`). */
void dp_touch_ui_set_button_mask(dp_touch_ui *ui, uint32_t btn_mask);

/**
 * Computes widget bounds, portrait room(), integer game_rect fit, and .covers overlap flags. `win_w`, `win_h` and `safe`
 * are in the window's own pixels. A pixel of the buttons takes `screen_step` of them, what the system asks for on the
 * screen (`dp_screen_scale_step`, 1 when it asks for nothing), or fewer in a window too small to hold the buttons so.
 */
void dp_touch_ui_compute_layout(
  int win_w,
  int win_h,
  float screen_step,
  const dp_touch_safe_area *safe,
  int game_w,
  int game_h,
  int controls_visible,
  dp_touch_layout *out
);

/** Console-aware layout: hides unused buttons, expands 2-shoulder L/R pills, and places virtual analog stick when used. */
void dp_touch_ui_compute_layout_for(
  int win_w,
  int win_h,
  float screen_step,
  const dp_touch_safe_area *safe,
  int game_w,
  int game_h,
  int controls_visible,
  const char *console_id,
  dp_touch_layout *out
);

/** Explicit button-mask variant of `dp_touch_ui_compute_layout_for`. */
void dp_touch_ui_compute_layout_masked(
  int win_w,
  int win_h,
  float screen_step,
  const dp_touch_safe_area *safe,
  int game_w,
  int game_h,
  int controls_visible,
  uint32_t btn_mask,
  dp_touch_layout *out
);

/**
 * How much of a game the room of `layout` shows, each of its pixels as large as the original screen's there: even sides,
 * from the original's `game_w` by `game_h` up to `max_w` by `max_h`, as the site's fitScreen() has them.
 */
void dp_touch_ui_view_size(
  const dp_touch_layout *layout,
  int game_w,
  int game_h,
  int max_w,
  int max_h,
  int *out_w,
  int *out_h
);

/**
 * Makes what the game shows in `layout` a view of `view_w` by `view_h` of its pixels, each as large as before, around the
 * original screen, which stays where it is. Which buttons lie over it is told again.
 */
void dp_touch_ui_place_view(dp_touch_layout *layout, int view_w, int view_h);

/** Evaluates kit/gba/input.js D-pad direction bitmask (`DP_PAD_DPAD_*`) from normalized offset. */
uint32_t dp_touch_eval_dpad(float dx, float dy, float pad_size);

/** Processes one multi-touch pointer event (`down`, `move`, `up`, `cancel`), in the window's pixels, against `layout`. */
void dp_touch_ui_handle_pointer(
  dp_touch_ui *ui,
  const dp_touch_layout *layout,
  uint64_t finger_id,
  float x,
  float y,
  dp_touch_event_kind kind
);

/** Steps combo timing once per frame, populates `out_input`, and returns 1 if Menu triggered. */
int dp_touch_ui_step_input(
  dp_touch_ui *ui,
  const dp_console_controls *controls,
  dp_input *out_input
);

/**
 * Composites the Menu button (`opacity * 0.70`) and visible Xbox touch controls
 * (normal `opacity`, overlapping `.covers` `opacity * 0.65`) onto top-down `rgba`
 * without mutating game frame pixels. Frame borders never bleed through fills.
 * They're drawn in their own pixels: a picture of `area_w` by `area_h`, to show
 * `scale` times as large from the window's top left corner.
 */
void dp_touch_ui_render_rgba(
  const dp_touch_ui *ui,
  const dp_touch_layout *layout,
  uint32_t *rgba,
  int width,
  int height
);

#ifndef DP_TOUCH_SCALE_DEFAULT
#define DP_TOUCH_SCALE_DEFAULT 100
#endif
#ifndef DP_TOUCH_GROUP_ID_DEFINED
#define DP_TOUCH_GROUP_ID_DEFINED
typedef enum dp_touch_group_id {
  DP_TOUCH_GRP_DPAD = 0,
  DP_TOUCH_GRP_FACE = 1,
  DP_TOUCH_GRP_SHOULDERS = 2,
  DP_TOUCH_GRP_SELECT_START = 3,
  DP_TOUCH_GRP_SYS = 3,
  DP_TOUCH_GRP_MENU = 4,
  DP_TOUCH_GRP_COUNT = 5
} dp_touch_group_id;
#endif

typedef struct dp_touch_group_adj {
  int dx;
  int dy;
  int scale_pct; /* 75..150, 0 or 100 = default */
} dp_touch_group_adj;

typedef struct dp_touch_custom_layout {
  dp_touch_group_adj portrait[DP_TOUCH_GRP_COUNT];
  dp_touch_group_adj landscape[DP_TOUCH_GRP_COUNT];
} dp_touch_custom_layout;

typedef enum dp_touch_ed_action {
  DP_TOUCH_ED_ACT_NONE   = 0,
  DP_TOUCH_ED_ACT_DONE   = 1,
  DP_TOUCH_ED_ACT_CANCEL = 2,
  DP_TOUCH_ED_ACT_RESET  = 3
} dp_touch_ed_action;

typedef struct dp_touch_editor {
  dp_touch_custom_layout draft;
  dp_touch_custom_layout backup;
  int selected_group;
  int dragging;
  uint64_t drag_finger;
  float drag_start_x;
  float drag_start_y;
  int drag_orig_dx;
  int drag_orig_dy;
  int toolbar_at_bottom;
  int hover_btn; /* 0 none, 1 scale-, 2 scale+, 3 reset, 4 done */
  int last_sound;
  dp_touch_safe_area last_safe;
} dp_touch_editor;

/** Resets every portrait and landscape touch group adjustment to `(0, 0)` offset and `100%` scale. */
void dp_touch_custom_layout_reset(dp_touch_custom_layout *custom);

/**
 * Console-aware layout with per-orientation custom offsets and scales applied,
 * clamped strictly inside the safe area. Zero offsets / 100% scale match
 * `dp_touch_ui_compute_layout_for` identically.
 */
void dp_touch_ui_compute_layout_custom(
  int win_w,
  int win_h,
  float screen_step,
  const dp_touch_safe_area *safe,
  int game_w,
  int game_h,
  int controls_visible,
  const char *console_id,
  const dp_touch_custom_layout *custom,
  dp_touch_layout *out
);

/** Initializes the interactive full-screen touch layout editor from an optional initial layout. */
void dp_touch_editor_init(dp_touch_editor *ed, const dp_touch_custom_layout *initial);

/** Optionally primes the safe area insets used by the floating toolbar before pointer input. */
void dp_touch_editor_set_safe(dp_touch_editor *ed, const dp_touch_safe_area *safe);

/** Handles touch or mouse pointer input inside the touch layout editor (window pixels). */
dp_touch_ed_action dp_touch_editor_pointer(
  dp_touch_editor *ed,
  const dp_touch_layout *layout,
  const dp_touch_safe_area *safe,
  uint64_t finger_id,
  float x,
  float y,
  dp_touch_event_kind kind
);

/** Handles keyboard and gamepad navigation, nudging, scaling, reset, confirm, and cancel. */
dp_touch_ed_action dp_touch_editor_step_keys(
  dp_touch_editor *ed,
  const dp_touch_layout *layout,
  uint32_t ui_keys
);

/**
 * Renders the dimmed editor backdrop, 8px snap grid, live touch controls,
 * group outlines, active live coordinates pill, and auto-flipping toolbar.
 */
void dp_touch_editor_render_rgba(
  const dp_touch_editor *ed,
  const dp_touch_ui *ui,
  const dp_touch_layout *layout,
  const dp_theme_palette *pal,
  uint32_t *rgba,
  int width,
  int height
);

#ifdef __cplusplus
}
#endif

#endif

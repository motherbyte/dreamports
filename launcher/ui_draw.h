/*
 * Pure-C11 Dreamports web-matching UI drawing primitives for native-resolution
 * framebuffers (page radial glow cache, 2px pixel-notched frames, keycaps,
 * switches, segmented controls, crisp pixel icons, and baked system icons).
 * Zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_UI_DRAW_H
#define DREAMPORTS_LAUNCHER_UI_DRAW_H

#include "font.h"
#include "mark.h"
#include "theme.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum dp_ui_icon_id {
  DP_ICON_BACK = 0,
  DP_ICON_SETTINGS = 1,
  DP_ICON_INFO = 2,
  DP_ICON_PROFILE = 3,
  DP_ICON_SEARCH = 4,
  DP_ICON_CLOSE = 5,
  DP_ICON_SOUND_ON = 6,
  DP_ICON_SOUND_OFF = 7,
  DP_ICON_PAD = 8,
  DP_ICON_LOCK = 9,
  DP_ICON_GET = 10,
  DP_ICON_TROPHY = 11,
  DP_ICON_PAD_MENU = 12,
  DP_ICON_PAD_SELECT = 13,
  DP_ICON_EXTRAS = 14,
  DP_ICON_COUNT = 15
} dp_ui_icon_id;

/** Which device the player last used: matches the site's data-input ('keys', 'pad', 'touch'). */
typedef enum dp_ui_input_mode {
  DP_UI_INPUT_KEYS = 0,
  DP_UI_INPUT_PAD = 1,
  DP_UI_INPUT_TOUCH = 2
} dp_ui_input_mode;

/** Button hints that switch between keyboard keys, controller buttons, and hidden on touch (Key.astro). */
typedef enum dp_ui_hint_id {
  DP_HINT_BACK = 0,
  DP_HINT_ACTIVATE = 1,
  DP_HINT_SOUND = 2,
  DP_HINT_SETTINGS = 3,
  DP_HINT_SEARCH = 4,
  DP_HINT_ABOUT = 5,
  DP_HINT_PROFILE = 6,
  DP_HINT_GET = 7,
  DP_HINT_TROPHIES = 8,
  DP_HINT_COUNT = 9
} dp_ui_hint_id;

/** Controller glyph style for round button hints and pad chips. */
typedef enum dp_ui_pad_style {
  DP_UI_PAD_STYLE_XBOX = 0,
  DP_UI_PAD_STYLE_PS = 1,
  DP_UI_PAD_STYLE_NINTENDO = 2
} dp_ui_pad_style;

/** Sets active controller glyph style (`dp_ui_pad_style`, default Xbox = 0). */
void dp_ui_set_pad_style(int style);

/** Returns active controller glyph style (`dp_ui_pad_style`). */
int dp_ui_get_pad_style(void);

typedef struct dp_ui_bg_cache {
  uint32_t *pixels;
  int width;
  int height;
  dp_theme_mode mode;
  dp_contrast_mode contrast;
  int valid;
  uint64_t canvas_key; /* the graphics card's name for it (canvas.h) */
} dp_ui_bg_cache;

void dp_ui_bg_cache_free(dp_ui_bg_cache *cache);

void dp_ui_fill_rect(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, uint32_t rgba);
void dp_ui_blend_rect(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, uint32_t rgba);
void dp_ui_draw_line_h(uint32_t *fb, int fb_w, int fb_h, int x, int y, int len, int thickness, uint32_t rgba);
void dp_ui_draw_line_v(uint32_t *fb, int fb_w, int fb_h, int x, int y, int len, int thickness, uint32_t rgba);
void dp_ui_draw_dashed_rect(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, int thickness, int dash, uint32_t rgba);

/**
 * Ensures `cache` holds the rendered radial `--page-glow` background for `(w, h, pal, mode)`
 * and returns `cache->pixels` (or NULL on invalid arguments or allocation failure).
 */
const uint32_t *dp_ui_page_bg_ensure(
  int w,
  int h,
  const dp_theme_palette *pal,
  dp_theme_mode mode,
  dp_ui_bg_cache *cache
);

/** Draws `cache`, as dp_ui_page_bg_ensure() left it, over a picture whose list is open (canvas.h). Returns 0 when it
 *  isn't. */
int dp_ui_page_bg_canvas(uint32_t *fb, int w, int h, const dp_ui_bg_cache *cache);

/**
 * Fills `fb` (`w x h`) with `pal->page` plus the CSS radial `--page-glow` gradient.
 * Reuses cached pixels in O(1) when `(w, h, mode)` is unchanged.
 */
void dp_ui_draw_page_bg(
  uint32_t *fb,
  int w,
  int h,
  const dp_theme_palette *pal,
  dp_theme_mode mode,
  dp_ui_bg_cache *cache
);

/**
 * Draws the Dreamports pixel-notched frame (`[x, x+w) x [y, y+h)` interior filled
 * with `fill`, plus 4 outer border bars of `border_px` width leaving `border_px x border_px`
 * corners notched open). Pass `border_px <= 0` for fill only, or `fill & 0xFF000000 == 0` for border only.
 */
void dp_ui_draw_notched_box(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int w,
  int h,
  uint32_t fill,
  uint32_t border,
  int border_px
);

/**
 * Draws a 2px pixel-notched box whose outer border edges stay strictly inside
 * `[x, x + w) x [y, y + h)`.
 */
void dp_ui_draw_notched_outer(
  uint32_t *fb,
  int W,
  int H,
  int x,
  int y,
  int w,
  int h,
  uint32_t fill,
  uint32_t border
);

/** Draws a notched keycap hint pill at `(x, y)` and returns its outer content width (`>= 20`). */
int dp_ui_draw_keycap(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  const char *label,
  const dp_theme_palette *pal,
  int active
);

/**
 * Moves on, by `dt_ms`, what moves by itself between frames wherever it is drawn: a corner button's hover colour
 * (0.15 s) and a switch's knob (four steps over 0.12 s, at once when `calm`). Called once a frame; until it is first
 * called, everything is drawn at rest.
 */
void dp_ui_motion_tick(uint32_t dt_ms, int calm);

/** Draws a 32x16 notched toggle switch with 12x12 sliding knob at `(x, y)` (outer 36x20). */
void dp_ui_draw_switch(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int on,
  const dp_theme_palette *pal
);

/**
 * Extended toggle switch supporting hover brightening on OFF knobs, a muted disabled state,
 * and a stable non-zero `widget_id` to prevent scroll-position fade key collisions.
 */
void dp_ui_draw_switch_ex(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int on,
  int hover,
  int disabled,
  uint32_t widget_id,
  const dp_theme_palette *pal
);

/**
 * Draws a notched multi-option segmented control strictly inside outer bounds
 * `[x, x + w) x [y, y + h)` with `count` evenly divided segments.
 */
void dp_ui_draw_seg(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int w,
  int h,
  const char *const *labels,
  int count,
  int active_idx,
  const dp_theme_palette *pal
);

/**
 * Extended segmented control drawn strictly inside `[x, x + w) x [y, y + h)`.
 * - `widths`: optional per-segment interior slice widths (including leading 2px divider for `i > 0`,
 *   summing to `w - 4`), or NULL for even segment distribution.
 * - `active_idx`, `hover_idx`, `focus_idx`, `pressed_idx`, `ink_idx`: segment indices or -1.
 * - `font`: label font style (defaults to `DP_FONT_13_5` if out of range).
 */
void dp_ui_draw_seg_ex(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int w,
  int h,
  const char *const *labels,
  const int *widths,
  int count,
  int active_idx,
  int hover_idx,
  int focus_idx,
  int pressed_idx,
  int ink_idx,
  dp_font_style font,
  const dp_theme_palette *pal
);

/** Draws a crisp SVG-matched pixel icon scaled by `scale` at `(x, y)`. */
void dp_ui_draw_pixel_icon(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int scale,
  dp_ui_icon_id icon,
  uint32_t rgba
);

/**
 * Draws the same pixel icon to fit `w` by `h` at `(x, y)`, each square of its drawing ending on the nearest
 * whole pixel: the site draws a 9 by 9 icon at 15, and a square is then 1 or 2 pixels.
 */
void dp_ui_draw_pixel_icon_fit(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int w,
  int h,
  dp_ui_icon_id icon,
  uint32_t rgba
);

/** Returns intrinsic grid width and height of `icon` (at `scale == 1`). */
void dp_ui_pixel_icon_size(dp_ui_icon_id icon, int *out_w, int *out_h);

/** Returns 1 if a baked 96x96 console icon exists for `console_id`, 0 otherwise. */
int dp_ui_has_system_icon(const char *console_id);

/**
 * Draws the baked monochrome system icon for `console_id` resized cleanly to `size x size`
 * and tinted with `pal->mk_b1 -> pal->mk_b2 -> pal->mk_b3` diagonal linear gradient.
 * Returns 1 if drawn, 0 if unknown `console_id`.
 */
int dp_ui_draw_system_icon(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int size,
  const char *console_id,
  const dp_theme_palette *pal
);

/** The same, drawn at `opacity` of 255, for a card that is seen through. */
int dp_ui_draw_system_icon_opacity(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int size,
  const char *console_id,
  const dp_theme_palette *pal,
  int opacity
);

/* ---- What every screen shares with the site's menu: its corner buttons, the sound's status, focus ---- */

/** A key's width with its 2px margin each side (.key): 11px letters, 4px of padding each side, at least 20 wide. */
int dp_ui_key_width(const char *key);

/** Outer width of the shared 4-way arrow keycap (`49` px). */
int dp_ui_arrow_keycap_width(void);

/** Draws a crisp 49x22 notched keycap with centered pixel arrows (up, down, left, right) at `(x, y)`. */
void dp_ui_draw_arrow_keycap(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  const dp_theme_palette *pal
);

/** Outer width of a controller badge chip for `label` under the active `dp_ui_pad_style` (`20` circle, `24` 2-char pill, or wider pill). */
int dp_ui_pad_chip_width(const char *label);

/**
 * Draws a controller badge chip (`w x 20`) at `(x, y)` using `dp_ui_get_pad_style()` (round 20x20 circle
 * for face buttons, crisp 24x20 notched pill for 2-char buttons such as `RS`/`L1`/`R1`/`LB`/`RB`).
 * Pass `fg_override != 0` to tint the label/symbol (otherwise uses `pal->on_chip`).
 */
void dp_ui_draw_pad_chip_raw(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  const char *label,
  uint32_t fg_override,
  const dp_theme_palette *pal
);

/** Width of `hint` in `mode`: keycap in keys mode, 20px circle or 24px pill/icon box in pad mode, 0 on touch. */
int dp_ui_hint_width(dp_ui_hint_id hint, dp_ui_input_mode mode);

/**
 * Draws `hint` vertically centered in `[y, y + box_h)` at `x` for `mode` and returns its width.
 * Keys mode draws a notched keycap; pad mode draws a 20x20 pixel circle (.key.round) or 10x8 icon box;
 * touch mode (and hints with no pad button) draws nothing and returns 0.
 */
int dp_ui_draw_hint(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int box_h,
  dp_ui_hint_id hint,
  dp_ui_input_mode mode,
  const dp_theme_palette *pal,
  int active
);

/** A corner button's width (.corner): a 2px margin, 6px of padding, its key, an 8px gap and a 15px icon. */
int dp_ui_corner_width(const char *key);

/** Corner button width for `hint` in `mode` (switches to 10px side padding around the 15px icon when hint is hidden). */
int dp_ui_corner_width_for(dp_ui_hint_id hint, dp_ui_input_mode mode);

/** A corner button `w` by `h` at `x`,`y` (its margin included): its key and its icon, on the hover colour when `hover`. */
void dp_ui_draw_corner(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int w,
  int h,
  const char *key,
  dp_ui_icon_id icon,
  int hover,
  const dp_theme_palette *pal
);

/**
 * Corner button with input-mode hint (`hint`, `mode`), 15px `icon` tinted `icon_rgba` (or `pal->ink` when 0),
 * and frame `border_rgba` (or `pal->line` when 0).
 */
void dp_ui_draw_corner_for(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int w,
  int h,
  dp_ui_hint_id hint,
  dp_ui_input_mode mode,
  dp_ui_icon_id icon,
  uint32_t icon_rgba,
  int hover,
  uint32_t border_rgba,
  const dp_theme_palette *pal
);

/** Where the top bar's sound button and controller icon go (.status), for a window `w` wide whose top bar is `top_h`. */
typedef struct dp_ui_status_box {
  int x, y, w, h;
  int key;   /* whether the sound's key is drawn */
  int pad_x; /* the controller's icon, 0 wide when not drawn */
  int pad_w;
} dp_ui_status_box;

void dp_ui_status_layout(int w, int top_h, int pad_connected, dp_ui_status_box *out);

/** Same as dp_ui_status_layout, sizing the sound hint for `mode` (M key, RS circle, or hidden on touch). */
void dp_ui_status_layout_for(int w, int top_h, int pad_connected, dp_ui_input_mode mode, dp_ui_status_box *out);

/** Draws the sound's button (its key and its icon) and the controller's icon, laid out by dp_ui_status_layout. */
void dp_ui_draw_status(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  const dp_ui_status_box *box,
  int top_h,
  int sound_on,
  int hover,
  const dp_theme_palette *pal
);

/** Same as dp_ui_draw_status, drawing the sound hint for `mode`. */
void dp_ui_draw_status_for(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  const dp_ui_status_box *box,
  int top_h,
  int sound_on,
  int hover,
  dp_ui_input_mode mode,
  const dp_theme_palette *pal
);

/**
 * A focus ring as the site draws one (:focus-visible): a square line `thick` wide, `offset` pixels outside the box
 * `x`,`y`,`w`,`h`.
 */
void dp_ui_draw_outline(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, int offset, int thick, uint32_t rgba);

/**
 * Draws a crisp notched hover tooltip anchored horizontally at `anchor_cx` and vertically
 * at `anchor_y` (`above != 0` places the tooltip above `anchor_y`, `0` places it below),
 * clamped cleanly inside `[0, fb_w) x [0, fb_h)`.
 */
void dp_ui_draw_tooltip(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int anchor_cx,
  int anchor_y,
  int above,
  const char *text,
  const dp_theme_palette *pal
);

/**
 * Advances a smooth scroll position `*cur` toward `target` with a 65 ms exponential ease
 * (snapping within 0.5 px, or immediately when `calm != 0`). Returns 1 if still moving, 0 when settled.
 */
int dp_ui_smooth_scroll_step(double *cur, double target, uint32_t dt_ms, int calm);

/** Formats an ISO `"YYYY-MM-DD..."` date string as `"6 Dec 2026"`; empties `out` on invalid input. */
void dp_ui_format_date(const char *iso_ymd, char *out, size_t out_size);

/** Formats a UTC millisecond timestamp as `"6 Dec 2026"`; empties `out` when `utc_ms <= 0`. */
void dp_ui_format_date_ms(int64_t utc_ms, char *out, size_t out_size);

/** Which of the site's pixel icons (src/lib/icons.ts, baked in pixel_icons.h) is called `name`, or -1. */
int dp_ui_px_icon_find(const char *name);

/** Draws the site's pixel icon `index` at `size` (24 or 48) by `size`, a square of its 24 by 24 grid each size/24. */
void dp_ui_draw_px_icon(uint32_t *fb, int fb_w, int fb_h, int x, int y, int size, int index, uint32_t rgba);

/** The trophy every Dreamport's achievements show (kit/gba/achievements/pixels.js), 12 by 10 squares. */
#define DP_UI_TROPHY_W 12
#define DP_UI_TROPHY_H 10

/** Draws that trophy with squares `scale` pixels wide, gray until `earned` and gold from then on, as the site does. */
void dp_ui_draw_trophy(uint32_t *fb, int fb_w, int fb_h, int x, int y, int scale, int earned);

/** The Dreamports star for games without a recording (public/images/star.png), 20 by 22 pixels. */
#define DP_UI_STAR_W 20
#define DP_UI_STAR_H 22

/** Draws the 20 by 22 Dreamports pixel star fitted crisply into `w` by `h` at `(x, y)` at `opacity` of 255. */
void dp_ui_draw_star(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, int opacity);

/** Draws Start a Dreamport's plus (.st-plus, 16x16 grid with 2px arms inset by 2) fitted into `size` by `size`. */
void dp_ui_draw_start_plus(uint32_t *fb, int fb_w, int fb_h, int x, int y, int size, uint32_t rgba);

/* ---- Shared scroll edge fade buffer (.ins-text / .about-text / .card-achievements mask) ---- */

typedef struct dp_ui_fade_buf {
  uint32_t *pixels;
  int cap;
  int w;
  int top_h;
  int bot_h;
  uint8_t kept; /* what was under it is kept by the graphics card's list (canvas.h), not here */
} dp_ui_fade_buf;

/** Frees heap memory owned by `buf`. */
void dp_ui_fade_buf_free(dp_ui_fade_buf *buf);

/**
 * Saves the top `top_px` rows and bottom `bot_px` rows of the background inside
 * `[x, x + w) x [y, y + h)` before scrolled content is drawn into `fb`.
 */
void dp_ui_fade_capture(
  dp_ui_fade_buf *buf,
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int w,
  int h,
  int top_px,
  int bot_px
);

/**
 * Blends the top `top_px` and bottom `bot_px` rows of `[x, x + w) x [y, y + h)`
 * toward the background captured in `buf`, matching CSS `mask-image: linear-gradient(...)`.
 */
void dp_ui_fade_apply(
  dp_ui_fade_buf *buf,
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int w,
  int h,
  int top_px,
  int bot_px
);

/* ---- Shared staggered screen open/close transition (openView() / closeView()) ---- */

typedef struct dp_ui_view_anim {
  int phase;          /* 0 settled, 1 opening, 2 closing, 3 closed */
  uint32_t ms;
  uint32_t open_ms;
  dp_motion_pref motion;
  uint32_t *underlay;
  int underlay_w;
  int underlay_h;
  uint32_t *layer;
  int layer_cap;
  int replacing;      /* it took another view's place: the bars stay, and the body comes in at once */
  uint64_t underlay_key; /* the graphics card's name for the underlay (canvas.h) */
  uint32_t underlay_gen;
  uint64_t scaled_key;   /* and for the underlay scaled to the window, when its size changed */
  uint32_t scaled_gen;
  uint32_t *underlay_scaled;
  int underlay_scaled_w;
  int underlay_scaled_h;
  int underlay_scaled_src_w;
  int underlay_scaled_src_h;
  uint32_t underlay_scaled_src_gen;
} dp_ui_view_anim;

/**
 * Where part `part` of a full-screen view stands and how strongly it shows, as the site's viewIn() and viewOut() move
 * a view's parts (the site's first launcher): opening, each rises min(W,H) * 0.04 px (12 to 32) and fades in over
 * 480 ms, the first 60 ms in and each next one 60 ms later; a view taking another's place (`replacing`) starts its
 * first part at once and 32 ms along. Closing, every part sinks min(W,H) * 0.02 px (6 to 16) and fades out over
 * 160 ms from wherever its opening had brought it (`open_ms`). Calm motion fades the whole view in over 160 ms and
 * out over 120 ms, in place. `phase` is 1 opening and 2 closing; any other shows the part at rest.
 */
void dp_ui_view_part_pose(int phase, uint32_t ms, uint32_t open_ms, dp_motion_pref motion, int replacing, int part,
                          int w, int h, int *out_dy, double *out_alpha);

/** How long a full-screen view with `parts` parts takes to come in, as dp_ui_view_part_pose() moves them. */
uint32_t dp_ui_view_parts_in_ms(int parts, dp_motion_pref motion, int replacing);

/**
 * Lays one part of a view over `fb`: the pixels of rows `y0` to `y1` where `layer` differs from `base` (the screen
 * before any part was drawn), moved down `dy` px and at `alpha`, so each part comes in by itself whatever was laid
 * before it.
 */
void dp_ui_view_part_over(uint32_t *fb, const uint32_t *layer, const uint32_t *base, int w, int h, int y0, int y1,
                          int dy, double alpha);

/**
 * How strongly the labels behind the menu show under a full-screen view, as the site's `.labels` do
 * (src/styles/global.css): opening, they go over 0.3 s (`ease`), `ms` after the view began to open; closing, they
 * come back from `from` over 0.6 s once the menu returns, 110 ms into the view's going (60 ms under Calm motion), `ms`
 * after it began to go.
 */
double dp_ui_labels_open_level(uint32_t ms);
double dp_ui_labels_close_level(uint32_t ms, dp_motion_pref motion, double from);

/** How long the labels take to come back from the moment a full-screen view begins to go. */
uint32_t dp_ui_labels_close_ms(dp_motion_pref motion);

/** The menu under a screen as pictures for the graphics card: the menu, the menu without its labels, and its labels. */
typedef struct dp_ui_underlay_pics {
  uint64_t menu_key, bare_key, labels_key;
  uint32_t gen;
  uint32_t *labels; /* the menu's pixels where they aren't the bare menu's, and nothing elsewhere */
  size_t labels_cap;
  int labels_made;
} dp_ui_underlay_pics;

/** Before the menu's pixels, with labels or without, are changed or freed. */
void dp_ui_underlay_changed(dp_ui_underlay_pics *pics);
void dp_ui_underlay_free(dp_ui_underlay_pics *pics);

/**
 * dp_ui_view_underlay_mix() for a list (canvas.h): the menu at `menu` of 255, without its labels when there's a `bare`
 * one, and those over it at `labels` of 255. The rows from `band_y`, `band_h` of them, stand `drop` lower.
 */
void dp_ui_underlay_draw(dp_ui_underlay_pics *pics, uint32_t *fb, int w, int h, const uint32_t *full, const uint32_t *bare,
                         int band_y, int band_h, int drop, int menu, int labels);

/**
 * Lays the menu a full-screen view stands over onto `fb`, its `n` pixels at `menu` strength, with the labels behind it
 * at `labels` strength of their own: `full` is the menu as it was drawn, `bare` the same with no labels. Without
 * `bare`, the labels go with the menu.
 */
void dp_ui_view_underlay_mix(uint32_t *fb, const uint32_t *full, const uint32_t *bare, size_t n, double menu,
                             double labels);

/** Frees any underlay and layer scratch buffers owned by `a`. */
void dp_ui_view_anim_free(dp_ui_view_anim *a);

/** Starts an open transition from an optional `w x h` underlay snapshot. */
void dp_ui_view_anim_begin_open(
  dp_ui_view_anim *a,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
);

/** Starts a close transition returning to the underlay. */
void dp_ui_view_anim_begin_close(dp_ui_view_anim *a, dp_motion_pref motion);

/**
 * Starts an open transition for a view taking another's place, which went at once, as the site's viewIn() does when
 * replacing: no menu fades under it, its bars stand where they are, and its body comes in with no wait, 32 ms along.
 */
void dp_ui_view_anim_begin_replace(dp_ui_view_anim *a, dp_motion_pref motion);

/** Advances the transition clock by `dt_ms` milliseconds. */
void dp_ui_view_anim_tick(dp_ui_view_anim *a, uint32_t dt_ms);

/** Returns 1 while an open or close transition is active (including settled-closed). */
int dp_ui_view_anim_active(const dp_ui_view_anim *a);

/** Returns 1 once a close transition started by `dp_ui_view_anim_begin_close` has completed. */
int dp_ui_view_anim_close_done(const dp_ui_view_anim *a);

/**
 * Prepares the target framebuffer for drawing a screen's foreground content.
 * Returns `fb` when settled, a scratch layer buffer while animating, or NULL once closed.
 */
uint32_t *dp_ui_view_anim_begin_frame(dp_ui_view_anim *a, uint32_t *fb, int w, int h);

/**
 * Composites the foreground layer prepared by `dp_ui_view_anim_begin_frame` onto `fb`,
 * fading bars (`[0, top_h)` and `[h - bot_h, h)`) in place and gliding the body vertically.
 */
void dp_ui_view_anim_end_frame(
  dp_ui_view_anim *a,
  uint32_t *fb,
  int w,
  int h,
  int top_h,
  int bot_h
);

/* ---- Delayed launch cover (.game-cover in Launcher.astro / global.css) ---- */

/**
 * Renders the night launch cover (`#050a24`) onto `fb` (`w x h`):
 * - `elapsed_ms < 700`: night alone (fast launches stay clean).
 * - `700 <= elapsed_ms < 1000`: 300 ms ease-out fade-in (instant under Calm) of
 *   the 64 px La Plata dolphin mark and `"Opening <game_title>"` with a reserved
 *   3-character dot slot cycling `""`, `"."`, `".."`, `"..."` every 300 ms (static
 *   under Calm).
 * - `elapsed_ms >= 6000`: reveals the `#8fd1ff` `.bo-back` button (`Esc ←` / `B ←`,
 *   icon-only on touch) so a slow launch offers a clear way back.
 * Writes the visible Back button hit box `{x, y, w, h}` into `out_back_rect`
 * (or zeroes it when hidden).
 */
typedef void (*dp_ui_mark_draw_fn)(
  uint32_t *dst,
  int dst_w,
  int dst_h,
  int x,
  int y,
  int size,
  dp_logo_pose pose,
  dp_logo_colour colour,
  dp_theme_mode mode,
  int alone
);

void dp_ui_draw_opening_cover(
  uint32_t *fb,
  int w,
  int h,
  const char *game_title,
  uint32_t elapsed_ms,
  dp_logo_pose pose,
  dp_logo_colour colour,
  dp_motion_pref motion,
  dp_ui_input_mode input_mode,
  int back_hover,
  int back_focused,
  dp_ui_mark_draw_fn mark_fn,
  int out_back_rect[4]
);

#ifdef __cplusplus
}
#endif

#endif

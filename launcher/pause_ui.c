/*
 * Web-matching in-game pause/Settings overlay sheet for the Dreamports native
 * launcher (kit/gba/styles/kit.css, ui/sheet.js, ui/quit-view.js, ui/settings.js).
 * Zero SDL3 dependencies; MIT licensed.
 *
 * SPDX-License-Identifier: MIT
 */

#include "pause_ui.h"
#include "apart.h"
#include "canvas.h"
#include "font.h"
#include "tokens.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  COL_LEFT = 0,
  COL_RIGHT = 1
};

enum {
  STOP_RESUME = 0,
  STOP_OPEN_QUIT = 1,
  STOP_ACHIEVEMENTS = 2,
  STOP_OPEN_EXTRAS = 3,
  STOP_CONTROLS = 4,
  STOP_VIEWER = 5,
  STOP_REPORT = 6,
  STOP_LAUNCHER_SETTINGS = 7,
  STOP_EXTRA = 8,
  STOP_SOUND = 9,
  STOP_RES_SCALE = 10,
  STOP_OPACITY = 11,
  STOP_QUIT_BACK = 12,
  STOP_QUIT_CONFIRM = 13,
  STOP_REWIND_PICK = 14,
  STOP_REWIND_GO = 15,
  STOP_SEND = 16,
  STOP_HEADER_BACK = 17,
  STOP_SPEED = 18,
  STOP_SCREENSHOT = 19,
  STOP_STATE_LOAD = 20,
  STOP_STATE_SAVE = 21,
  STOP_STATE_DELETE = 22,
  STOP_STATE_DEL_CANCEL = 23,
  STOP_STATE_DEL_CONFIRM = 24,
  STOP_DISPLAY_SCOPE = 25,
  STOP_DISPLAY_RESET = 26,
  STOP_DISP_ASPECT = 27,
  STOP_DISP_FILTER = 28,
  STOP_DISP_FULLSCREEN = 29,
  STOP_DISP_PERF_HUD = 30,
  STOP_DISP_TOUCH_MODE = 31,
  STOP_DISP_TOUCH_HAPTICS = 32,
  STOP_DISP_EDIT_TOUCH = 33,
  STOP_DISP_REFRESH_HZ = 34
};

#define MAX_PAUSE_STOPS (32 + (int)DP_CATALOG_MAX_EXTRAS)
/* a switch as it shows, the 32 by 16 track in its 2 px frame (dp_ui_draw_switch) */
#define SHEET_SWITCH_W (DP_TOK_SWITCH_W + 2 * DP_TOK_FRAME_PX)
#define SHEET_SWITCH_H (DP_TOK_SWITCH_H + 2 * DP_TOK_FRAME_PX)
#define PAUSE_SEG_H 30

static const char *const PAUSE_TAB_LABS[3] = { "Play", "States", "Display" };
static const char *const SPEED_LABS[4] = { "0.5x", "1x", "2x", "3x" };
static const int SPEED_VALS[4] = { 50, 100, 200, 300 };
static const char *const SCOPE_LABS[2] = { "Global", "This game" };
static const char *const ASPECT_LABS[3] = { "Original", "Integer", "Fill" };
static const char *const FILTER_LABS[3] = { "Sharp", "LCD", "CRT" };
static const char *const HUD_LABS[3] = { "Off", "FPS", "Detailed" };
static const char *const REFRESH_LABS[3] = { "60 Hz", "75 Hz", "120 Hz" };
static const char *const TMODE_LABS[3] = { "Auto", "On", "Off" };
static const char *const HAPTICS_LABS[3] = { "Off", "Light", "Strong" };

static int is_top_tab_view(dp_pause_view v) {
  return v == DP_PAUSE_VIEW_SETTINGS || v == DP_PAUSE_VIEW_STATES || v == DP_PAUSE_VIEW_DISPLAY;
}

static int top_tab_index(dp_pause_view v) {
  if (v == DP_PAUSE_VIEW_STATES) return 1;
  if (v == DP_PAUSE_VIEW_DISPLAY) return 2;
  return 0;
}

static dp_pause_view view_for_top_tab(int idx) {
  if (idx == 1) return DP_PAUSE_VIEW_STATES;
  if (idx == 2) return DP_PAUSE_VIEW_DISPLAY;
  return DP_PAUSE_VIEW_SETTINGS;
}

static int speed_to_index(int speed_pct) {
  if (speed_pct <= 75) return 0;
  if (speed_pct <= 150) return 1;
  if (speed_pct <= 250) return 2;
  return 3;
}

static int clamp_speed_pct(int speed_pct) {
  return SPEED_VALS[speed_to_index(speed_pct)];
}

static int compute_seg_widths(
  const char *const *labels,
  int count,
  dp_font_style font,
  int pad_x,
  int max_w,
  int *out_widths
) {
  int total = 0;
  for (int i = 0; i < count; i++) {
    int tw = dp_font_measure(font, labels[i]);
    int lw = tw + pad_x * 2 + (i > 0 ? 2 : 0);
    out_widths[i] = lw;
    total += lw;
  }
  if (max_w > 0 && total + 4 > max_w && count > 0) {
    int over = (total + 4) - max_w;
    int each = (over + count - 1) / count;
    int max_trim = pad_x > 4 ? (pad_x - 4) * 2 : 0;
    if (each > max_trim) each = max_trim;
    total = 0;
    for (int i = 0; i < count; i++) {
      out_widths[i] -= each;
      if (out_widths[i] < 16) out_widths[i] = 16;
      total += out_widths[i];
    }
  }
  return total + 4;
}

static int hit_seg_widths(int px, int py, int seg_x, int seg_y, int seg_h, const int *widths, int count) {
  if (py < seg_y || py >= seg_y + seg_h) return -1;
  int lx = seg_x + 2;
  for (int i = 0; i < count; i++) {
    if (px >= lx && px < lx + widths[i]) return i;
    lx += widths[i];
  }
  return -1;
}

typedef struct pause_stop {
  int kind;
  int extra_idx;
  int col;
  int x;
  int y;
  int w;
  int h;
  int row_group;
  int is_first_in_group;
  int is_last_in_group;
} pause_stop;

typedef struct pause_layout {
  int w;
  int h;
  int two_col;
  int show_paused_badge;
  int sheet_x;
  int sheet_y;
  int sheet_w;
  int sheet_h;
  int head_h;
  int foot_h;
  int body_x;
  int body_y;
  int body_w;
  int body_h;
  int left_x;
  int left_w;
  int right_x;
  int right_w;
  int content_h;
  int max_scroll;
  int note_h; /* the room a notice has under the body while it shows, 0 when there is none */
  int note_cuts; /* the rows are cut above it */
  int back_x, back_y, back_w, back_h;
  int slider_x, slider_y, slider_w, slider_h;
  int vol_slider_x, vol_slider_y, vol_slider_w, vol_slider_h;
  int rew_slider_x, rew_slider_y, rew_slider_w, rew_slider_h;
  int warn_y, warn_h;
  int extras_lbl_y;
  int left_grp_y, left_grp_h;
  int extra_grp_y, extra_grp_h;
  int pref_grp_y, pref_grp_h;
  int show_tabs;
  int tab_compact;
  int tab_seg_x, tab_seg_y, tab_seg_w, tab_seg_h;
  int tab_widths[3];
  dp_font_style tab_font;
  int tab_show_lr;
  int tab_lb_x, tab_rb_x;
  int show_paused_dot;
  int paused_dot_x;
  int show_cam;
  int cam_x, cam_y, cam_w, cam_h;
  int states_grid_cols;
  int states_sub_y, states_sub_h;
  int states_empty_y, states_empty_h;
  int slot_card_x[DP_PAUSE_STATE_SLOTS];
  int slot_card_y[DP_PAUSE_STATE_SLOTS];
  int slot_card_w[DP_PAUSE_STATE_SLOTS];
  int slot_card_h[DP_PAUSE_STATE_SLOTS];
  int speed_seg_x, speed_seg_y, speed_seg_w, speed_seg_h;
  int speed_widths[4];
  dp_font_style speed_font;
  int scope_seg_x, scope_seg_y, scope_seg_w, scope_seg_h;
  int scope_widths[2];
  pause_stop stops[MAX_PAUSE_STOPS];
  int stop_count;
} pause_layout;

static int clamp_int(int v, int lo, int hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

static int pt_in(int x, int y, int rx, int ry, int rw, int rh) {
  return rw > 0 && rh > 0 && x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static uint32_t blend_px(uint32_t dst, uint32_t src, uint32_t a) {
  if (a == 0u) return dst;
  if (a >= 255u) return src | 0xFF000000u;
  uint32_t inv = 255u - a;
  uint32_t dr = dst & 0xFFu, dg = (dst >> 8) & 0xFFu, db = (dst >> 16) & 0xFFu;
  uint32_t sr = src & 0xFFu, sg = (src >> 8) & 0xFFu, sb = (src >> 16) & 0xFFu;
  uint32_t r = (sr * a + dr * inv + 127u) / 255u;
  uint32_t g = (sg * a + dg * inv + 127u) / 255u;
  uint32_t b = (sb * a + db * inv + 127u) / 255u;
  return 0xFF000000u | (b << 16) | (g << 8) | r;
}

static uint32_t pause_err_hover(const dp_theme_palette *pal, dp_theme_mode mode) {
  return blend_px(pal->err, mode == DP_THEME_MODE_DARK ? 0xFFFFFFFFu : 0xFF000000u, 36u);
}

static double ease_bezier(double x1, double y1, double x2, double y2, double t) {
  if (t <= 0.0) return 0.0;
  if (t >= 1.0) return 1.0;
  double u = t;
  for (int i = 0; i < 6; i++) {
    double inv = 1.0 - u;
    double x = 3.0 * inv * inv * u * x1 + 3.0 * inv * u * u * x2 + u * u * u;
    double dx = 3.0 * inv * inv * x1 + 6.0 * inv * u * (x2 - x1) + 3.0 * u * u * (1.0 - x2);
    if (dx > 1e-6 || dx < -1e-6) {
      u -= (x - t) / dx;
      if (u < 0.0) u = 0.0;
      if (u > 1.0) u = 1.0;
    }
  }
  double inv = 1.0 - u;
  return 3.0 * inv * inv * u * y1 + 3.0 * inv * u * u * y2 + u * u * u;
}

static double ease_rise(double t) { return ease_bezier(0.2, 0.9, 0.25, 1.0, t); }
static double ease_grow(double t) { return ease_bezier(0.65, 0.0, 0.2, 1.0, t); }
static double ease_out_css(double t) { return ease_bezier(0.0, 0.0, 0.58, 1.0, t); }
static double ease_in_css(double t) { return ease_bezier(0.42, 0.0, 1.0, 1.0, t); }
static double ease_css(double t) { return ease_bezier(0.25, 0.1, 0.25, 1.0, t); }
static double ease_in_out_css(double t) { return ease_bezier(0.42, 0.0, 0.58, 1.0, t); }
/* the rows' own rise (sheet.js) */
static double ease_row(double t) { return ease_bezier(0.2, 0.8, 0.2, 1.0, t); }

/* the rows' rise, as the sheet opens (90 ms, then 28 ms a row, over 320 ms, from 8 px) and as a page hands over
   (half the hand-over, then 22 ms a row, over 300 ms, from 10 px); the twelfth row's end bounds each */
#define ROWS_OPEN_WAIT 90u
#define ROWS_OPEN_STEP 28u
#define ROWS_OPEN_MS 320u
#define ROWS_PAGE_STEP 22u
#define ROWS_PAGE_MS 300u
#define ROWS_MAX 12

static uint32_t *ensure_buf(uint32_t **buf, int *cap, int need) {
  if (need <= 0) return NULL;
  if (*buf && *cap >= need) return *buf;
  uint32_t *nbuf = (uint32_t *)realloc(*buf, (size_t)need * sizeof(uint32_t));
  if (!nbuf) return *buf;
  *buf = nbuf;
  *cap = need;
  return *buf;
}

static uint32_t *pause_fb(dp_pause_ui *ui, int *out_w, int *out_h) {
  int w = (ui->vp_w > 0) ? ui->vp_w : DP_PAUSE_WIDTH;
  int h = (ui->vp_h > 0) ? ui->vp_h : DP_PAUSE_HEIGHT;
  if (w == DP_PAUSE_WIDTH && h == DP_PAUSE_HEIGHT) {
    *out_w = DP_PAUSE_WIDTH;
    *out_h = DP_PAUSE_HEIGHT;
    return ui->pixels;
  }
  int need = w * h;
  if (!ui->dyn_pixels || ui->dyn_cap < need) {
    dp_canvas_close(ui->dyn_pixels);
    uint32_t *nbuf = (uint32_t *)realloc(ui->dyn_pixels, (size_t)need * sizeof(uint32_t));
    if (!nbuf) {
      *out_w = DP_PAUSE_WIDTH;
      *out_h = DP_PAUSE_HEIGHT;
      return ui->pixels;
    }
    ui->dyn_pixels = nbuf;
    ui->dyn_cap = need;
  }
  *out_w = w;
  *out_h = h;
  return ui->dyn_pixels;
}

/* An extra's row: its name, the line under it, and how many lines each takes in the room beside the switch, which
   ends DP_TOK_ROW_PAD_X in with DP_TOK_SECTION_GAP before it (.row-text and .row-end) */
#define EXTRA_LINE 20
#define SHEET_ROW_PX DP_TOK_ROW_PAD_X
#define SHEET_ROW_PY DP_TOK_ROW_PAD_Y
#define SHEET_ROW_PY_TWO DP_TOK_ITEM_GAP
#define SHEET_ICON_SLOT 24

/* the room a notice has under the rows, and where they're cut above it, with a line between them as at the foot */
#define NOTE_ROOM 28
#define NOTE_CUT_ROOM 32

static int extra_text_w(int row_w) {
  int w = row_w - SHEET_ROW_PX - SHEET_SWITCH_W - SHEET_ROW_PX - DP_TOK_SECTION_GAP;
  return w > 60 ? w : 60;
}

static void format_extras_summary(const dp_pause_ui *ui, char *out, size_t out_size) {
  if (!out || out_size == 0u) return;
  if (!ui || ui->extra_count == 0u) {
    out[0] = '\0';
    return;
  }
  if (!ui->extras_implemented) {
    snprintf(out, out_size, "Not yet in C port");
    return;
  }
  unsigned on = 0u;
  for (uint32_t i = 0u; i < ui->extra_count; i++) {
    if (ui->extras[i].available && ui->extras[i].enabled) on++;
  }
  if (on == 0u) {
    snprintf(out, out_size, "None on");
  } else if (on == (unsigned)ui->extra_count && ui->extra_count > 1u) {
    snprintf(out, out_size, "All %u on", on);
  } else {
    snprintf(out, out_size, "%u of %u on", on, (unsigned)ui->extra_count);
  }
}

static const char *extra_sub(const dp_pause_ui *ui, const dp_pause_extra_item *ex) {
  if (!ui->extras_implemented) return "Not yet in C port";
  if (!ex->available) return "Requires optional copy";
  return ex->description[0] ? ex->description : NULL;
}

static int wrap_lines(dp_font_style style, int max_w, const char *words) {
  if (!words || !words[0] || max_w <= 0) return 1;
  int lh = dp_font_line_height(style);
  int h = dp_font_draw_wrapped(NULL, 0, 0, 0, 0, max_w, 0, 0, style, 0, words);
  int n = lh > 0 ? h / lh : 1;
  return n > 0 ? n : 1;
}

static void extra_lines(const dp_pause_ui *ui, uint32_t i, int row_w, int *name_lines, int *sub_lines) {
  const dp_pause_extra_item *ex = &ui->extras[i];
  int tw = extra_text_w(row_w);
  *name_lines = wrap_lines(DP_FONT_15, tw, ex->name);
  *sub_lines = wrap_lines(DP_FONT_13_5, tw, extra_sub(ui, ex));
}

/* how many lines draw_wrapped_warn() breaks the stopped view's line into, by the same greedy rule */
static int stopped_lines(const dp_pause_ui *ui, int max_w) {
  const char *p = ui->stopped_text;
  int lines = 0;
  while (*p) {
    const char *best = NULL;
    char cand[256];
    if (dp_font_measure(DP_FONT_14, p) <= max_w) return lines + 1;
    for (const char *scan = p; *scan; scan++) {
      if (*scan != ' ') continue;
      size_t len = (size_t)(scan - p);
      if (len >= sizeof cand) len = sizeof cand - 1u;
      memcpy(cand, p, len);
      cand[len] = '\0';
      if (dp_font_measure(DP_FONT_14, cand) > max_w) break;
      best = scan;
    }
    if (!best) return lines + 1;
    p = best + 1;
    lines++;
  }
  return lines > 0 ? lines : 1;
}

void dp_pause_ui_span_words(int seconds, char *out, size_t out_size) {
  if (!out || out_size == 0u) return;
  if (seconds >= 60 && seconds % 60 == 0) {
    snprintf(out, out_size, "%d minute%s", seconds / 60, seconds == 60 ? "" : "s");
  } else {
    snprintf(out, out_size, "%d second%s", seconds, seconds == 1 ? "" : "s");
  }
}

static void add_stop(
  pause_layout *L,
  int kind,
  int extra_idx,
  int col,
  int x,
  int y,
  int w,
  int h,
  int group,
  int is_first,
  int is_last
) {
  if (L->stop_count >= MAX_PAUSE_STOPS) return;
  pause_stop *s = &L->stops[L->stop_count++];
  s->kind = kind;
  s->extra_idx = extra_idx;
  s->col = col;
  s->x = x;
  s->y = y;
  s->w = w;
  s->h = h;
  s->row_group = group;
  s->is_first_in_group = is_first;
  s->is_last_in_group = is_last;
}

static const char QUIT_WARN_TEXT[] =
  "We advise saving your progress in the game first, if you haven't already. Anything not saved will be lost.";

static void emit_sound(dp_pause_ui *ui, int snd) {
  if (ui) ui->last_sound = snd;
}

static void sync_scroll_external(dp_pause_ui *ui) {
  if (!ui) return;
  if (ui->scroll_top != ui->scroll_last_top) {
    ui->scroll_vis = (double)ui->scroll_top;
    ui->scroll_last_top = ui->scroll_top;
  }
}

static void set_scroll_target(dp_pause_ui *ui, int next, int instant) {
  if (!ui) return;
  ui->scroll_top = next;
  ui->scroll_last_top = next;
  if (instant || !ui->animate_scroll || ui->motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)next;
  }
}

static int current_draw_scroll(dp_pause_ui *ui, int max_scroll) {
  sync_scroll_external(ui);
  if (ui->scroll_top > max_scroll) set_scroll_target(ui, max_scroll, 1);
  if (ui->scroll_top < 0) set_scroll_target(ui, 0, 1);
  if (!ui->animate_scroll || ui->motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)ui->scroll_top;
    return ui->scroll_top;
  }
  int v = (int)(ui->scroll_vis + 0.5);
  return clamp_int(v, 0, max_scroll);
}

static void step_smooth_scroll(double *vis, int target, uint32_t dt_ms, int calm) {
  if (calm) {
    *vis = (double)target;
    return;
  }
  if (dt_ms == 0u) {
    (void)dp_ui_smooth_scroll_step(vis, (double)target, 0u, 0);
    return;
  }
  uint32_t rem = dt_ms;
  while (rem > 0u) {
    uint32_t chunk = rem > 100u ? 100u : rem;
    rem -= chunk;
    if (!dp_ui_smooth_scroll_step(vis, (double)target, chunk, 0)) break;
  }
}

static void compute_layout(const dp_pause_ui *ui, pause_layout *L) {
  memset(L, 0, sizeof *L);
  L->w = (ui->vp_w > 0) ? ui->vp_w : DP_PAUSE_WIDTH;
  L->h = (ui->vp_h > 0) ? ui->vp_h : DP_PAUSE_HEIGHT;

  int compact = (L->h <= 500) ? 1 : 0;
  int narrow = (L->w <= 720) ? 1 : 0;
  int gap = compact ? 10 : (narrow ? 12 : 20);
  L->two_col = (ui->view == DP_PAUSE_VIEW_SETTINGS && !narrow) ? 1 : 0;
  int target_w = DP_TOK_COL_MAX_W;
  if (ui->view == DP_PAUSE_VIEW_STATES) target_w = 620;
  else if (ui->view == DP_PAUSE_VIEW_DISPLAY) target_w = 560;
  else if (ui->view == DP_PAUSE_VIEW_EXTRAS) target_w = 560;
  else if (ui->view != DP_PAUSE_VIEW_SETTINGS) target_w = 500;
  else if (!L->two_col) target_w = 460;

  L->sheet_w = L->w - gap * 2 - 4;
  if (L->sheet_w > target_w) L->sheet_w = target_w;
  if (L->sheet_w < 260) L->sheet_w = L->w > 260 ? 260 : L->w - 4;
  if (L->sheet_w < 200) L->sheet_w = L->w;

  L->head_h = compact ? DP_TOK_SHEET_HEAD_COMPACT_H : DP_TOK_SHEET_HEAD_H;
  int show_foot = (!compact && ui->input_mode != DP_UI_INPUT_TOUCH) ? 1 : 0;
  L->foot_h = show_foot ? DP_TOK_SHEET_FOOT_H : 0;
  L->show_paused_badge = 0;

  int body_pad = (narrow || compact) ? DP_TOK_SHEET_PAD_NARROW_X : DP_TOK_SHEET_PAD_X;
  L->body_x = body_pad;
  L->body_w = L->sheet_w - body_pad * 2;
  if (L->body_w < 160) L->body_w = L->sheet_w - 8;

  /* Top-level Pause 3-Tab Header (Play | States | Display) + pointer-only Camera icon inside head_h */
  if (is_top_tab_view(ui->view)) {
    L->show_tabs = 1;
    L->tab_compact = (L->sheet_w < 540) ? 1 : 0;
    int th = 34;
    int ty = (L->head_h - 2 - th) / 2;
    L->tab_seg_h = th;
    L->tab_seg_y = ty;
    L->show_paused_dot = 1;
    L->paused_dot_x = body_pad;

    if (L->sheet_w >= 300) {
      L->show_cam = 1;
      L->cam_w = 34;
      L->cam_h = 34;
      L->cam_x = L->sheet_w - body_pad - 34;
      L->cam_y = ty;
    }

    int right_edge = L->show_cam ? (L->cam_x - 10) : (L->sheet_w - body_pad);
    if (!L->tab_compact) {
      int title_w = dp_font_measure(L->sheet_w >= 680 ? DP_FONT_22 : DP_FONT_16, "Settings");
      int left_end = body_pad + 15 + title_w + 12;
      int avail = right_edge - left_end;
      L->tab_font = DP_FONT_13_5;
      L->tab_seg_w = compute_seg_widths(PAUSE_TAB_LABS, 3, L->tab_font, 10, avail, L->tab_widths);
      if (L->tab_seg_w > avail) {
        L->tab_font = DP_FONT_12_5;
        L->tab_seg_w = compute_seg_widths(PAUSE_TAB_LABS, 3, L->tab_font, 8, avail, L->tab_widths);
      }
      int lb_w = 0, rb_w = 0;
      if (ui->input_mode == DP_UI_INPUT_PAD) {
        lb_w = dp_ui_pad_chip_width("LB");
        rb_w = dp_ui_pad_chip_width("RB");
      } else if (ui->input_mode == DP_UI_INPUT_KEYS) {
        lb_w = dp_ui_key_width("L");
        rb_w = dp_ui_key_width("R");
      }
      int lr_tot = (lb_w > 0 && rb_w > 0) ? (lb_w + 6 + rb_w + 6) : 0;
      if (lr_tot > 0 && L->tab_seg_w + lr_tot <= avail) {
        L->tab_show_lr = 1;
        L->tab_rb_x = right_edge - rb_w;
        L->tab_seg_x = L->tab_rb_x - 6 - L->tab_seg_w;
        L->tab_lb_x = L->tab_seg_x - 6 - lb_w;
      } else {
        L->tab_seg_x = right_edge - L->tab_seg_w;
      }
    } else {
      int left_end = body_pad + 14;
      int avail = right_edge - left_end;
      L->tab_font = DP_FONT_12_5;
      L->tab_seg_w = compute_seg_widths(PAUSE_TAB_LABS, 3, L->tab_font, 8, avail, L->tab_widths);
      if (L->tab_seg_w > avail && L->show_cam) {
        L->show_cam = 0;
        right_edge = L->sheet_w - body_pad;
        avail = right_edge - left_end;
        L->tab_seg_w = compute_seg_widths(PAUSE_TAB_LABS, 3, L->tab_font, 6, avail, L->tab_widths);
      }
      L->tab_seg_x = left_end + (avail - L->tab_seg_w) / 2;
      if (L->tab_seg_x < left_end) L->tab_seg_x = left_end;
    }
  }

  /* Place header Back at index 0 in sub-views so focus flows naturally top-to-bottom */
  int b_sz = 34;
  int has_back = (ui->view == DP_PAUSE_VIEW_QUIT || ui->view == DP_PAUSE_VIEW_EXTRAS) ? 1 : 0;
  L->back_w = has_back ? b_sz : 0;
  L->back_h = b_sz;
  L->back_x = body_pad;
  L->back_y = (L->head_h - 2 - b_sz) / 2;
  if (has_back) {
    add_stop(L, STOP_HEADER_BACK, -1, COL_LEFT, L->back_x, L->back_y, L->back_w, L->back_h, -1, 1, 1);
  }

  if (ui->view == DP_PAUSE_VIEW_STOPPED) {
    int y = body_pad;
    int lh = dp_font_line_height(DP_FONT_14);
    int warn_lines = stopped_lines(ui, L->body_w);
    L->warn_y = y;
    L->warn_h = warn_lines * lh + (warn_lines - 1) * 6;
    y += L->warn_h + DP_TOK_SECTION_GAP;
    if (ui->rewind_count > 0) {
      if (ui->rewind_count > 1) {
        int pick_h = 64;
        L->pref_grp_y = y;
        L->pref_grp_h = pick_h;
        add_stop(L, STOP_REWIND_PICK, -1, COL_LEFT, L->body_x, y, L->body_w, pick_h, 0, 1, 1);
        L->slider_w = L->body_w / 3;
        if (L->slider_w > 160) L->slider_w = 160;
        if (L->slider_w < 72) L->slider_w = 72;
        L->slider_h = 16;
        L->slider_x = L->body_x + L->body_w - SHEET_ROW_PX - L->slider_w;
        L->slider_y = y + (pick_h - L->slider_h) / 2;
        y += pick_h + DP_TOK_ITEM_GAP;
      }
      add_stop(L, STOP_REWIND_GO, -1, COL_LEFT, L->body_x, y, L->body_w, DP_TOK_BTN_H, 0, 1, 1);
      y += DP_TOK_BTN_H + DP_TOK_ITEM_GAP;
    }
    add_stop(L, STOP_SEND, -1, COL_LEFT, L->body_x, y, L->body_w, DP_TOK_BTN_H, 0, 1, 1);
    y += DP_TOK_BTN_H + 10;
    /* what a report sends, then how the sending ended, in the same room so the sheet never changes size */
    L->extras_lbl_y = y;
    {
      int p_lines = wrap_lines(DP_FONT_13_5, L->body_w - 4, ui->stopped_promise);
      int n_lines = ui->note[0] ? wrap_lines(DP_FONT_13_5, L->body_w - 4, ui->note) : 0;
      int use_lines = n_lines > p_lines ? n_lines : p_lines;
      L->extra_grp_h = use_lines * dp_font_line_height(DP_FONT_13_5);
    }
    y += L->extra_grp_h + DP_TOK_SECTION_GAP;
    add_stop(L, STOP_QUIT_CONFIRM, -1, COL_LEFT, L->body_x, y, L->body_w, DP_TOK_BTN_H, 0, 1, 1);
    y += DP_TOK_BTN_H + body_pad;
    L->content_h = y;
  } else if (ui->view == DP_PAUSE_VIEW_QUIT) {
    int y = body_pad;
    int warn_lines = wrap_lines(DP_FONT_14, L->body_w, QUIT_WARN_TEXT);
    int lh = dp_font_line_height(DP_FONT_14);
    L->warn_y = y;
    L->warn_h = warn_lines * lh + (warn_lines - 1) * 6;
    y += L->warn_h + DP_TOK_SECTION_GAP;
    add_stop(L, STOP_QUIT_BACK, -1, COL_LEFT, L->body_x, y, L->body_w, DP_TOK_BTN_H, 0, 1, 1);
    y += DP_TOK_BTN_H + DP_TOK_ITEM_GAP;
    add_stop(L, STOP_QUIT_CONFIRM, -1, COL_LEFT, L->body_x, y, L->body_w, DP_TOK_BTN_H, 0, 1, 1);
    y += DP_TOK_BTN_H + body_pad;
    L->content_h = y;
  } else if (ui->view == DP_PAUSE_VIEW_EXTRAS) {
    int y = body_pad;
    if (ui->extra_count > 0u) {
      L->extra_grp_y = y;
      for (uint32_t i = 0u; i < ui->extra_count; i++) {
        int has_sub = (extra_sub(ui, &ui->extras[i]) != NULL) ? 1 : 0;
        int name_lines = 1, sub_lines = 1;
        extra_lines(ui, i, L->body_w, &name_lines, &sub_lines);
        int eh = has_sub
          ? (SHEET_ROW_PY * 2 + name_lines * EXTRA_LINE + 6 + sub_lines * EXTRA_LINE)
          : (SHEET_ROW_PY * 2 + name_lines * EXTRA_LINE);
        if (eh < 52) eh = 52;
        add_stop(L, STOP_EXTRA, (int)i, COL_LEFT, L->body_x, y, L->body_w, eh, 2, i == 0u, i + 1u == ui->extra_count);
        y += eh;
        if (i + 1u < ui->extra_count) y += 2;
      }
      L->extra_grp_h = y - L->extra_grp_y;
    } else {
      L->extras_lbl_y = y;
      y += dp_font_line_height(DP_FONT_14) + DP_TOK_ITEM_GAP;
    }
    y += body_pad;
    L->content_h = y;
  } else if (ui->view == DP_PAUSE_VIEW_STATES) {
    int y = body_pad;
    int side_by_side = (L->body_w >= 460) ? 1 : 0;
    if (side_by_side) {
      int sp_w = (L->body_w * 58) / 100;
      if (sp_w < 248) sp_w = 248;
      if (sp_w > L->body_w - 160) sp_w = L->body_w - 160;
      int sh_x = L->body_x + sp_w + DP_TOK_ITEM_GAP;
      int sh_w = (L->body_x + L->body_w) - sh_x;
      add_stop(L, STOP_SPEED, -1, COL_LEFT, L->body_x, y, sp_w, 44, 0, 1, 1);
      add_stop(L, STOP_SCREENSHOT, -1, COL_RIGHT, sh_x, y, sh_w, 44, 0, 1, 1);
      L->speed_font = DP_FONT_12_5;
      int lbl_w = dp_font_measure(DP_FONT_13_5, "Speed");
      int seg_avail = sp_w - 24 - lbl_w - 8;
      L->speed_seg_w = compute_seg_widths(SPEED_LABS, 4, L->speed_font, 8, seg_avail, L->speed_widths);
      L->speed_seg_h = PAUSE_SEG_H;
      L->speed_seg_x = L->body_x + sp_w - 10 - L->speed_seg_w;
      L->speed_seg_y = y + (44 - L->speed_seg_h) / 2;
      y += 44 + 10;
    } else {
      add_stop(L, STOP_SPEED, -1, COL_LEFT, L->body_x, y, L->body_w, 44, 0, 1, 1);
      L->speed_font = DP_FONT_12_5;
      int lbl_w = dp_font_measure(DP_FONT_13_5, "Speed");
      int seg_avail = L->body_w - 24 - lbl_w - 8;
      L->speed_seg_w = compute_seg_widths(SPEED_LABS, 4, L->speed_font, 7, seg_avail, L->speed_widths);
      L->speed_seg_h = PAUSE_SEG_H;
      L->speed_seg_x = L->body_x + L->body_w - 10 - L->speed_seg_w;
      L->speed_seg_y = y + (44 - L->speed_seg_h) / 2;
      y += 44 + 8;
      add_stop(L, STOP_SCREENSHOT, -1, COL_LEFT, L->body_x, y, L->body_w, 42, 0, 1, 1);
      y += 42 + 10;
    }

    L->states_sub_y = y;
    int sub_lines = wrap_lines(DP_FONT_12_5, L->body_w, "Quick states stay separate from in-game saves.");
    L->states_sub_h = sub_lines * (dp_font_line_height(DP_FONT_12_5) + 4);
    y += L->states_sub_h + 10;

    if (!ui->states_supported) {
      L->states_empty_y = y;
      L->states_empty_h = 84;
      y += L->states_empty_h + body_pad;
    } else {
      int cols = (L->sheet_w >= 560) ? 2 : 1;
      int gutter = DP_TOK_ITEM_GAP;
      int card_w = (cols == 2) ? (L->body_w - gutter) / 2 : L->body_w;
      int card_h = 12 + 65 + 10 + 38 + 12;
      L->states_grid_cols = cols;
      for (int slot = 0; slot < DP_PAUSE_STATE_SLOTS; slot++) {
        int r = slot / cols;
        int c = slot % cols;
        int cx = L->body_x + c * (card_w + gutter);
        int cy = y + r * (card_h + gutter);
        L->slot_card_x[slot] = cx;
        L->slot_card_y[slot] = cy;
        L->slot_card_w[slot] = card_w;
        L->slot_card_h[slot] = card_h;
        int bx = cx + 12;
        int by = cy + 12 + 65 + 10;
        int bw = card_w - 24;
        int bh = 38;
        if (ui->confirm_delete_slot == slot) {
          int bgap = 6;
          int del_w = dp_font_measure(DP_FONT_13_5, "Delete") + 20;
          int can_w = dp_font_measure(DP_FONT_13_5, "Cancel") + 20;
          int lbl_min = dp_font_measure(DP_FONT_12_5, "Delete?") + 8;
          if (lbl_min + can_w + bgap + del_w > bw) {
            can_w = (bw - bgap) / 2;
            del_w = bw - bgap - can_w;
            add_stop(L, STOP_STATE_DEL_CANCEL, slot, c, bx, by, can_w, bh, 4 + slot, 1, 0);
            add_stop(L, STOP_STATE_DEL_CONFIRM, slot, c, bx + can_w + bgap, by, del_w, bh, 4 + slot, 0, 1);
          } else {
            int dx = bx + bw - del_w;
            int kx = dx - bgap - can_w;
            add_stop(L, STOP_STATE_DEL_CANCEL, slot, c, kx, by, can_w, bh, 4 + slot, 1, 0);
            add_stop(L, STOP_STATE_DEL_CONFIRM, slot, c, dx, by, del_w, bh, 4 + slot, 0, 1);
          }
        } else if (!ui->state_slots[slot].exists) {
          add_stop(L, STOP_STATE_SAVE, slot, c, bx, by, bw, bh, 4 + slot, 1, 1);
        } else {
          int bgap = 6;
          int w0 = (bw - bgap * 2) * 38 / 100;
          int w1 = (bw - bgap * 2) * 31 / 100;
          int w2 = bw - bgap * 2 - w0 - w1;
          add_stop(L, STOP_STATE_LOAD, slot, c, bx, by, w0, bh, 4 + slot, 1, 0);
          add_stop(L, STOP_STATE_SAVE, slot, c, bx + w0 + bgap, by, w1, bh, 4 + slot, 0, 0);
          add_stop(L, STOP_STATE_DELETE, slot, c, bx + w0 + bgap + w1 + bgap, by, w2, bh, 4 + slot, 0, 1);
        }
      }
      int rows = (DP_PAUSE_STATE_SLOTS + cols - 1) / cols;
      y += rows * card_h + (rows - 1) * gutter + body_pad;
    }
    L->content_h = y;
  } else if (ui->view == DP_PAUSE_VIEW_DISPLAY) {
    int y = body_pad;
    int reset_w = ui->display.has_game_override ? (dp_font_measure(DP_FONT_12_5, "Reset to global") + 22) : 0;
    int scope_seg_avail = L->body_w - 24 - dp_font_measure(DP_FONT_13_5, "Applies to") - 10;
    if (reset_w > 0 && L->body_w >= 440) scope_seg_avail -= (reset_w + 10);
    L->scope_seg_w = compute_seg_widths(SCOPE_LABS, 2, DP_FONT_13_5, 10, scope_seg_avail, L->scope_widths);
    L->scope_seg_h = PAUSE_SEG_H;
    if (reset_w > 0 && L->body_w >= 440) {
      int sc_w = L->body_w - reset_w - 10;
      add_stop(L, STOP_DISPLAY_SCOPE, -1, COL_LEFT, L->body_x, y, sc_w, 42, 0, 1, 1);
      add_stop(L, STOP_DISPLAY_RESET, -1, COL_RIGHT, L->body_x + sc_w + 10, y, reset_w, 42, 0, 1, 1);
      L->scope_seg_x = L->body_x + sc_w - 10 - L->scope_seg_w;
      L->scope_seg_y = y + (42 - L->scope_seg_h) / 2;
      y += 42 + 12;
    } else {
      add_stop(L, STOP_DISPLAY_SCOPE, -1, COL_LEFT, L->body_x, y, L->body_w, 42, 0, 1, 1);
      L->scope_seg_x = L->body_x + L->body_w - 10 - L->scope_seg_w;
      L->scope_seg_y = y + (42 - L->scope_seg_h) / 2;
      y += 42 + 8;
      if (reset_w > 0) {
        add_stop(L, STOP_DISPLAY_RESET, -1, COL_LEFT, L->body_x, y, L->body_w, 38, 0, 1, 1);
        y += 38 + 10;
      } else {
        y += 4;
      }
    }

    int d_rows[12];
    int d_cnt = 0;
    if (!ui->size_settled) d_rows[d_cnt++] = STOP_RES_SCALE;
    d_rows[d_cnt++] = STOP_DISP_ASPECT;
    d_rows[d_cnt++] = STOP_DISP_FILTER;
    if (ui->display.can_fullscreen) d_rows[d_cnt++] = STOP_DISP_FULLSCREEN;
    d_rows[d_cnt++] = STOP_DISP_PERF_HUD;
    d_rows[d_cnt++] = STOP_DISP_REFRESH_HZ;
    d_rows[d_cnt++] = STOP_DISP_TOUCH_MODE;
    if (ui->display.touch_mode != 2) {
      if (ui->display.can_touch_haptic) d_rows[d_cnt++] = STOP_DISP_TOUCH_HAPTICS;
      d_rows[d_cnt++] = STOP_OPACITY;
    }
    d_rows[d_cnt++] = STOP_DISP_EDIT_TOUCH;

    L->pref_grp_y = y;
    L->right_x = L->body_x;
    L->right_w = L->body_w;
    int pref_h = 52;
    for (int i = 0; i < d_cnt; i++) {
      if (i > 0) y += 2;
      add_stop(L, d_rows[i], -1, COL_LEFT, L->body_x, y, L->body_w, pref_h, 3, i == 0, i + 1 == d_cnt);
      if (d_rows[i] == STOP_OPACITY) {
        L->slider_w = 112;
        if (L->slider_w > L->body_w / 3) L->slider_w = L->body_w / 3;
        if (L->slider_w < 56) L->slider_w = 56;
        L->slider_h = 16;
        L->slider_x = L->body_x + L->body_w - SHEET_ROW_PX - L->slider_w;
        L->slider_y = y + (pref_h - L->slider_h) / 2;
      }
      y += pref_h;
    }
    L->pref_grp_h = y - L->pref_grp_y;
    y += body_pad;
    L->content_h = y;
  } else {
    int col_gap = DP_TOK_SHEET_PAD_X;
    if (L->two_col) {
      L->left_w = (L->body_w - col_gap) / 2;
      L->right_w = L->body_w - col_gap - L->left_w;
      L->left_x = L->body_x;
      L->right_x = L->body_x + L->left_w + col_gap;
    } else {
      L->left_x = L->body_x;
      L->left_w = L->body_w;
      L->right_x = L->body_x;
      L->right_w = L->body_w;
    }

    int ly = body_pad;
    add_stop(L, STOP_RESUME, -1, COL_LEFT, L->left_x, ly, L->left_w, DP_TOK_BTN_H, 0, 1, 1);
    ly += DP_TOK_BTN_H + DP_TOK_ITEM_GAP;
    add_stop(L, STOP_OPEN_QUIT, -1, COL_LEFT, L->left_x, ly, L->left_w, DP_TOK_BTN_H, 0, 1, 1);
    ly += DP_TOK_BTN_H + DP_TOK_SECTION_GAP;

    int nav_h = 52;
    int nav_count = 3 + (ui->has_viewer ? 1 : 0);
    L->left_grp_y = ly;
    int n_idx = 0;
    add_stop(L, STOP_CONTROLS, -1, COL_LEFT, L->left_x, ly, L->left_w, nav_h, 1, n_idx == 0, n_idx == nav_count - 1);
    ly += nav_h;
    n_idx++;
    if (ui->has_viewer) {
      ly += 2;
      add_stop(L, STOP_VIEWER, -1, COL_LEFT, L->left_x, ly, L->left_w, nav_h, 1, n_idx == 0, n_idx == nav_count - 1);
      ly += nav_h;
      n_idx++;
    }
    ly += 2;
    add_stop(L, STOP_REPORT, -1, COL_LEFT, L->left_x, ly, L->left_w, nav_h, 1, n_idx == 0, n_idx == nav_count - 1);
    ly += nav_h + 2;
    n_idx++;
    add_stop(L, STOP_LAUNCHER_SETTINGS, -1, COL_LEFT, L->left_x, ly, L->left_w, nav_h, 1, n_idx == 0, 1);
    ly += nav_h;
    L->left_grp_h = ly - L->left_grp_y;
    ly += body_pad;

    int ry = L->two_col ? body_pad : (ly - body_pad + DP_TOK_SECTION_GAP);
    if (ui->has_achievements) {
      int ach_h = 76;
      add_stop(L, STOP_ACHIEVEMENTS, -1, COL_RIGHT, L->right_x, ry, L->right_w, ach_h, 0, 1, 1);
      ry += ach_h + DP_TOK_SECTION_GAP;
    }
    if (ui->extra_count > 0u) {
      int ex_btn_h = 52;
      add_stop(L, STOP_OPEN_EXTRAS, -1, COL_RIGHT, L->right_x, ry, L->right_w, ex_btn_h, 0, 1, 1);
      ry += ex_btn_h + DP_TOK_SECTION_GAP;
    }
    if (ui->settings_rewind_count > 0) {
      int rew_h = ui->settings_rewind_count > 1 ? 64 : 52;
      add_stop(L, STOP_REWIND_PICK, -1, COL_RIGHT, L->right_x, ry, L->right_w, rew_h, 0, 1, 1);
      if (ui->settings_rewind_count > 1) {
        L->rew_slider_w = 104;
        if (L->rew_slider_w > L->right_w / 3) L->rew_slider_w = L->right_w / 3;
        if (L->rew_slider_w < 56) L->rew_slider_w = 56;
        L->rew_slider_h = 16;
        L->rew_slider_x = L->right_x + L->right_w - SHEET_ROW_PX - L->rew_slider_w;
        L->rew_slider_y = ry + (rew_h - L->rew_slider_h) / 2;
      }
      ry += rew_h + DP_TOK_SECTION_GAP;
    }

    int show_res = !ui->size_settled ? 1 : 0;
    int show_op = ui->show_opacity ? 1 : 0;
    L->pref_grp_y = ry;
    int pref_h = 52;
    add_stop(L, STOP_SOUND, -1, COL_RIGHT, L->right_x, ry, L->right_w, pref_h, 3, 1, (!show_res && !show_op));
    {
      int sw_x = L->right_x + L->right_w - SHEET_ROW_PX - SHEET_SWITCH_W;
      int kw = dp_ui_hint_width(DP_HINT_SOUND, ui->input_mode);
      int right_edge = sw_x - (kw > 0 ? (kw + 10) : 0) - 10;
      int label_end = L->right_x + SHEET_ROW_PX + dp_font_measure(DP_FONT_15, "Sound") + 10;
      int pct_reserve = dp_font_measure(DP_FONT_13_5, "100%") + 8;
      int avail = right_edge - label_end - pct_reserve;
      if (avail >= 44) {
        int vw = avail > 84 ? 84 : avail;
        if (vw > 72 && right_edge - vw < label_end + pct_reserve) vw = 72;
        L->vol_slider_w = vw;
        L->vol_slider_h = 16;
        L->vol_slider_x = right_edge - vw;
        L->vol_slider_y = ry + (pref_h - L->vol_slider_h) / 2;
      }
    }
    ry += pref_h;
    if (show_res) {
      ry += 2;
      add_stop(L, STOP_RES_SCALE, -1, COL_RIGHT, L->right_x, ry, L->right_w, pref_h, 3, 0, !show_op);
      ry += pref_h;
    }
    if (show_op) {
      ry += 2;
      int op_h = pref_h;
      add_stop(L, STOP_OPACITY, -1, COL_RIGHT, L->right_x, ry, L->right_w, op_h, 3, 0, 1);
      L->slider_w = 104;
      if (L->slider_w > L->right_w / 3) L->slider_w = L->right_w / 3;
      if (L->slider_w < 56) L->slider_w = 56;
      L->slider_h = 16;
      L->slider_x = L->right_x + L->right_w - SHEET_ROW_PX - L->slider_w;
      L->slider_y = ry + (op_h - L->slider_h) / 2;
      ry += op_h;
    }
    L->pref_grp_h = ry - L->pref_grp_y;

    ry += body_pad;

    L->content_h = (L->two_col && ly > ry) ? ly : ry;
  }

  int max_sh = L->h - gap * 2 - 4;
  /* A notice shows for a moment in room of its own under the rows, which stay where they are as it comes and goes: a
     finger may be on one. The sheet grows down for it where the window has the room; where it hasn't, the rows end with
     that room at any time, so the last of them, with the ring around it, can be seen above the notice. */
  int grow = 0;
  if (ui->view == DP_PAUSE_VIEW_SETTINGS || ui->view == DP_PAUSE_VIEW_EXTRAS ||
      ui->view == DP_PAUSE_VIEW_STATES || ui->view == DP_PAUSE_VIEW_DISPLAY) {
    L->note_cuts = L->head_h + L->content_h + L->foot_h + 2 * NOTE_ROOM > max_sh;
    if (ui->note[0]) L->note_h = L->note_cuts ? NOTE_CUT_ROOM : NOTE_ROOM;
    if (L->note_cuts) L->content_h += NOTE_CUT_ROOM + 4 - body_pad;
    else grow = L->note_h;
  }
  int want_sh = L->head_h + L->content_h + L->foot_h;
  L->sheet_h = want_sh < max_sh ? want_sh : max_sh;
  int min_sh = L->head_h + L->foot_h + 90;
  if (L->sheet_h < min_sh && min_sh <= L->h - 4) L->sheet_h = min_sh;
  if (L->sheet_h > L->h - 4) L->sheet_h = L->h - 4;

  L->sheet_x = (L->w - L->sheet_w) / 2;
  L->sheet_y = (L->h - L->sheet_h) / 2;
  L->sheet_h += grow;
  L->body_y = L->sheet_y + L->head_h;
  L->body_h = L->sheet_h - L->head_h - L->foot_h - L->note_h;
  if (L->body_h < 40) L->body_h = 40;

  /* the same with a notice as without */
  int seen_h = L->body_h + L->note_h;
  L->max_scroll = L->content_h > seen_h ? (L->content_h - seen_h) : 0;
}

static void ensure_focus_visible(dp_pause_ui *ui, const pause_layout *L) {
  sync_scroll_external(ui);
  if (L->max_scroll <= 0 || ui->focus < 0 || ui->focus >= L->stop_count) {
    set_scroll_target(ui, 0, 0);
    return;
  }
  const pause_stop *s = &L->stops[ui->focus];
  if (s->kind == STOP_HEADER_BACK) {
    set_scroll_target(ui, 0, 0);
    return;
  }
  int next = ui->scroll_top;
  /* clear of a notice it may bring up, too */
  int below = s->y + s->h + (L->note_cuts ? NOTE_CUT_ROOM + 4 : 12) - (L->body_h + L->note_h);
  if (s->y - 12 < next) {
    next = s->y - 12;
  } else if (below > next) {
    next = below;
  }
  next = clamp_int(next, 0, L->max_scroll);
  set_scroll_target(ui, next, 0);
}

static void box_blur_rgba_scratch(uint32_t *buf, uint32_t *tmp, int w, int h, int radius) {
  if (!buf || !tmp || w <= 0 || h <= 0 || radius <= 0) return;

  for (int y = 0; y < h; y++) {
    const uint32_t *src = buf + (size_t)y * (size_t)w;
    uint32_t *dst = tmp + (size_t)y * (size_t)w;
    uint32_t sr = 0u, sg = 0u, sb = 0u;
    int init_end = radius < w - 1 ? radius : w - 1;
    for (int i = 0; i <= init_end; i++) {
      uint32_t p = src[i];
      sr += p & 0xFFu;
      sg += (p >> 8) & 0xFFu;
      sb += (p >> 16) & 0xFFu;
    }
    for (int x = 0; x < w; x++) {
      int x0 = x - radius;
      int x1 = x + radius;
      if (x > 0) {
        if (x0 - 1 >= 0) {
          uint32_t p = src[x0 - 1];
          sr -= p & 0xFFu;
          sg -= (p >> 8) & 0xFFu;
          sb -= (p >> 16) & 0xFFu;
        }
        if (x1 < w) {
          uint32_t p = src[x1];
          sr += p & 0xFFu;
          sg += (p >> 8) & 0xFFu;
          sb += (p >> 16) & 0xFFu;
        }
      }
      int lo = x0 < 0 ? 0 : x0;
      int hi = x1 >= w ? w - 1 : x1;
      uint32_t cnt = (uint32_t)(hi - lo + 1);
      dst[x] = 0xFF000000u | ((sb / cnt) << 16) | ((sg / cnt) << 8) | (sr / cnt);
    }
  }

  for (int x = 0; x < w; x++) {
    uint32_t sr = 0u, sg = 0u, sb = 0u;
    int init_end = radius < h - 1 ? radius : h - 1;
    for (int i = 0; i <= init_end; i++) {
      uint32_t p = tmp[(size_t)i * (size_t)w + (size_t)x];
      sr += p & 0xFFu;
      sg += (p >> 8) & 0xFFu;
      sb += (p >> 16) & 0xFFu;
    }
    for (int y = 0; y < h; y++) {
      int y0 = y - radius;
      int y1 = y + radius;
      if (y > 0) {
        if (y0 - 1 >= 0) {
          uint32_t p = tmp[(size_t)(y0 - 1) * (size_t)w + (size_t)x];
          sr -= p & 0xFFu;
          sg -= (p >> 8) & 0xFFu;
          sb -= (p >> 16) & 0xFFu;
        }
        if (y1 < h) {
          uint32_t p = tmp[(size_t)y1 * (size_t)w + (size_t)x];
          sr += p & 0xFFu;
          sg += (p >> 8) & 0xFFu;
          sb += (p >> 16) & 0xFFu;
        }
      }
      int lo = y0 < 0 ? 0 : y0;
      int hi = y1 >= h ? h - 1 : y1;
      uint32_t cnt = (uint32_t)(hi - lo + 1);
      buf[(size_t)y * (size_t)w + (size_t)x] =
        0xFF000000u | ((sb / cnt) << 16) | ((sg / cnt) << 8) | (sr / cnt);
    }
  }
}

static int compute_game_rect_in_sheet(
  int w,
  int h,
  const dp_pause_ui *ui,
  float zoom,
  float *out_rx,
  float *out_ry,
  float *out_rw,
  float *out_rh
) {
  const int gw = ui->game_w, gh = ui->game_h;
  if (!ui->game_bg || gw <= 0 || gh <= 0) return 0;
  const float k = ui->win.menu_scale > 1.0f ? ui->win.menu_scale : 1.0f;
  const dp_touch_rect *at = &ui->game_place;
  float rx = (float)at->x, ry = (float)at->y, rw = (float)at->w, rh = (float)at->h;
  if (at->w <= 0) {
    dp_display_scale_rect(ui->win.w > 0 ? ui->win.w : w, ui->win.h > 0 ? ui->win.h : h, gw, gh,
                          ui->display_scale, ui->integer_scale, ui->win.screen_step, &rx, &ry, &rw, &rh);
  }
  if (rw <= 0.0f || rh <= 0.0f) return 0;
  rx /= k;
  ry /= k;
  rw /= k;
  rh /= k;

  if (zoom != 1.0f) {
    float cx = rx + rw * 0.5f;
    float cy = ry + rh * 0.5f;
    rw *= zoom;
    rh *= zoom;
    rx = cx - rw * 0.5f;
    ry = cy - rh * 0.5f;
  }
  *out_rx = rx;
  *out_ry = ry;
  *out_rw = rw;
  *out_rh = rh;
  return 1;
}

/* The game where it stands in the window, in the sheet's own pixels: `w` by `h` of them. */
static void paint_game_scaled(uint32_t *dst, int w, int h, const dp_pause_ui *ui, float zoom) {
  const uint32_t *game_px = ui->game_bg;
  const int gw = ui->game_w, gh = ui->game_h;
  for (int i = 0; i < w * h; i++) dst[i] = 0xFF000000u;
  float rx = 0.0f, ry = 0.0f, rw = 0.0f, rh = 0.0f;
  if (!compute_game_rect_in_sheet(w, h, ui, zoom, &rx, &ry, &rw, &rh)) return;

  int x0 = (int)rx;
  int y0 = (int)ry;
  int x1 = (int)(rx + rw + 0.5f);
  int y1 = (int)(ry + rh + 0.5f);
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > w) x1 = w;
  if (y1 > h) y1 = h;

  for (int y = y0; y < y1; y++) {
    int sy = (int)(((float)y - ry) * (float)gh / rh);
    sy = clamp_int(sy, 0, gh - 1);
    const uint32_t *srow = game_px + (size_t)sy * (size_t)gw;
    uint32_t *drow = dst + (size_t)y * (size_t)w;
    for (int x = x0; x < x1; x++) {
      int sx = (int)(((float)x - rx) * (float)gw / rw);
      sx = clamp_int(sx, 0, gw - 1);
      drow[x] = srow[sx] | 0xFF000000u;
    }
  }
}

/* Downsamples the zoomed paused frame directly into a bounded `bw` by `bh` scratch buffer
   with fractional edge coverage so upsampling preserves exact subpixel game borders. */
static void paint_game_downsampled(uint32_t *dst, int bw, int bh, int full_w, int full_h, const dp_pause_ui *ui, float zoom) {
  const uint32_t *game_px = ui->game_bg;
  const int gw = ui->game_w, gh = ui->game_h;
  for (int i = 0; i < bw * bh; i++) dst[i] = 0xFF000000u;
  float rx = 0.0f, ry = 0.0f, rw = 0.0f, rh = 0.0f;
  if (!compute_game_rect_in_sheet(full_w, full_h, ui, zoom, &rx, &ry, &rw, &rh)) return;

  const float sx_scale = (float)bw / (float)full_w;
  const float sy_scale = (float)bh / (float)full_h;
  const float drx = rx * sx_scale;
  const float dry = ry * sy_scale;
  const float drw = rw * sx_scale;
  const float drh = rh * sy_scale;
  if (drw <= 0.0f || drh <= 0.0f) return;

  int bx0 = clamp_int((int)floorf(drx), 0, bw);
  int by0 = clamp_int((int)floorf(dry), 0, bh);
  int bx1 = clamp_int((int)ceilf(drx + drw), 0, bw);
  int by1 = clamp_int((int)ceilf(dry + drh), 0, bh);

  for (int by = by0; by < by1; by++) {
    float oy0 = (float)by > dry ? (float)by : dry;
    float oy1 = (float)(by + 1) < (dry + drh) ? (float)(by + 1) : (dry + drh);
    float cov_y = oy1 - oy0;
    if (cov_y <= 0.0f) continue;
    float sy_mid0 = oy0 + cov_y * 0.25f;
    float sy_mid1 = oy0 + cov_y * 0.75f;
    int gy0 = clamp_int((int)((sy_mid0 - dry) * (float)gh / drh), 0, gh - 1);
    int gy1 = clamp_int((int)((sy_mid1 - dry) * (float)gh / drh), 0, gh - 1);
    const uint32_t *srow0 = game_px + (size_t)gy0 * (size_t)gw;
    const uint32_t *srow1 = game_px + (size_t)gy1 * (size_t)gw;
    uint32_t *drow = dst + (size_t)by * (size_t)bw;
    for (int bx = bx0; bx < bx1; bx++) {
      float ox0 = (float)bx > drx ? (float)bx : drx;
      float ox1 = (float)(bx + 1) < (drx + drw) ? (float)(bx + 1) : (drx + drw);
      float cov_x = ox1 - ox0;
      if (cov_x <= 0.0f) continue;
      float sx_mid0 = ox0 + cov_x * 0.25f;
      float sx_mid1 = ox0 + cov_x * 0.75f;
      int gx0 = clamp_int((int)((sx_mid0 - drx) * (float)gw / drw), 0, gw - 1);
      int gx1 = clamp_int((int)((sx_mid1 - drx) * (float)gw / drw), 0, gw - 1);
      uint32_t p00 = srow0[gx0], p01 = srow0[gx1], p10 = srow1[gx0], p11 = srow1[gx1];
      uint32_t r = ((p00 & 0xFFu) + (p01 & 0xFFu) + (p10 & 0xFFu) + (p11 & 0xFFu) + 2u) >> 2;
      uint32_t g = (((p00 >> 8) & 0xFFu) + ((p01 >> 8) & 0xFFu) + ((p10 >> 8) & 0xFFu) + ((p11 >> 8) & 0xFFu) + 2u) >> 2;
      uint32_t b = (((p00 >> 16) & 0xFFu) + ((p01 >> 16) & 0xFFu) + ((p10 >> 16) & 0xFFu) + ((p11 >> 16) & 0xFFu) + 2u) >> 2;
      float cov = cov_x * cov_y;
      if (cov < 0.999f) {
        r = (uint32_t)((float)r * cov + 0.5f);
        g = (uint32_t)((float)g * cov + 0.5f);
        b = (uint32_t)((float)b * cov + 0.5f);
      }
      drow[bx] = 0xFF000000u | (b << 16) | (g << 8) | r;
    }
  }
}

static void ensure_backdrop(dp_pause_ui *ui, int w, int h) {
  int need = w * h;
  if (ui->bg_valid && ui->bg_sharp && ui->bg_blurred &&
      ui->bg_w == w && ui->bg_h == h &&
      ui->bg_mode == (int)ui->theme_mode &&
      ui->bg_scale == ui->display_scale &&
      ui->bg_int_scale == ui->integer_scale) {
    return;
  }

  dp_canvas_forget(ui->bg_sharp_key);
  dp_canvas_forget(ui->bg_blurred_key);
  uint32_t *sharp = (uint32_t *)realloc(ui->bg_sharp, (size_t)need * sizeof(uint32_t));
  if (!sharp) return;
  ui->bg_sharp = sharp;
  uint32_t *blurred = (uint32_t *)realloc(ui->bg_blurred, (size_t)need * sizeof(uint32_t));
  if (!blurred) return;
  ui->bg_blurred = blurred;

  ui->bg_w = w;
  ui->bg_h = h;
  ui->bg_mode = (int)ui->theme_mode;
  ui->bg_scale = ui->display_scale;
  ui->bg_int_scale = ui->integer_scale;
  ui->bg_valid = 1;
  if (!ui->bg_sharp_key) ui->bg_sharp_key = dp_canvas_key();
  if (!ui->bg_blurred_key) ui->bg_blurred_key = dp_canvas_key();
  ui->bg_sharp_gen++;
  ui->bg_blurred_gen++;

  paint_game_scaled(sharp, w, h, ui, 1.0f);

  /* Web .stage.sheet-open :is(#screen, .screens): scale(1.04) blur(12px) brightness(.7) saturate(1.1).
     Blur runs in a persistent bounded quarter-res scratch buffer (<= 480px longest side) with zero per-call allocs,
     keeping blur softness visually consistent from 640p to 4K while cutting 4K CPU cost by >16x. */
  int max_side = w > h ? w : h;
  int div = 1;
  if (max_side > 480) {
    div = (max_side + 479) / 480;
    if (div < 2) div = 2;
  } else if (max_side > 240) {
    div = 2;
  }
  int bw = (w + div - 1) / div;
  int bh = (h + div - 1) / div;
  if (bw < 1) bw = 1;
  if (bh < 1) bh = 1;

  uint32_t *small_a = ensure_buf(&ui->blur_a, &ui->blur_a_cap, bw * bh);
  uint32_t *small_b = ensure_buf(&ui->blur_b, &ui->blur_b_cap, bw * bh);
  float ref_scale = sqrtf(((float)w * (float)h) / (1280.0f * 760.0f));
  if (ref_scale < 0.35f) ref_scale = 0.35f;

  int use_small = (small_a && small_b) ? 1 : 0;
  if (use_small) {
    paint_game_downsampled(small_a, bw, bh, w, h, ui, 1.04f);
    float ds = (float)w / (float)bw;
    int r_big = (int)(5.0f * ref_scale / ds + 0.5f);
    int r_small = (int)(3.5f * ref_scale / ds + 0.5f);
    if (r_big < 1) r_big = 1;
    if (r_small < 1) r_small = 1;
    box_blur_rgba_scratch(small_a, small_b, bw, bh, r_big);
    box_blur_rgba_scratch(small_a, small_b, bw, bh, r_small);
    box_blur_rgba_scratch(small_a, small_b, bw, bh, r_small);
  } else {
    paint_game_scaled(blurred, w, h, ui, 1.04f);
  }

  int dark = (ui->theme_mode == DP_THEME_MODE_DARK);
  /* CSS .sheet-veil gradients from kit/gba/styles/kit.css lines 486 and 501, scaled proportionally */
  float g_cx = (float)w * 0.5f;
  float g_cy = dark ? (float)h * -0.10f : 0.0f;
  float g_rx = (dark ? 600.0f : 450.0f) * ref_scale;
  float g_ry = (dark ? 300.0f : 280.0f) * ref_scale;
  float g_stop = dark ? 0.60f : 0.80f;
  float g_stop2 = g_stop * g_stop;
  float base_a = dark ? 0.42f : 0.18f;
  float glow_a_max = dark ? 0.50f : 0.55f;
  float br_r = dark ? 5.0f : 238.0f;
  float br_g = dark ? 10.0f : 247.0f;
  float br_b = dark ? 36.0f : 255.0f;
  float gl_r = dark ? 26.0f : 221.0f;
  float gl_g = dark ? 60.0f : 239.0f;
  float gl_b = dark ? 184.0f : 255.0f;

  int32_t sx_step = (int32_t)(((int64_t)bw << 16) / w);
  int32_t sy_step = (int32_t)(((int64_t)bh << 16) / h);
  int32_t sx_start = (sx_step >> 1) - (1 << 15);
  int32_t sy_start = (sy_step >> 1) - (1 << 15);
  int32_t sx_max = (bw - 1) << 16;
  int32_t sy_max = (bh - 1) << 16;

  for (int y = 0; y < h; y++) {
    float dy = ((float)y - g_cy) / g_ry;
    float dy2 = dy * dy;
    uint32_t *row = blurred + (size_t)y * (size_t)w;
    int iy0 = 0, iy1 = 0;
    uint32_t wy = 0u, iwy = 256u;
    const uint32_t *sr0 = NULL, *sr1 = NULL;
    if (use_small) {
      int32_t sy = sy_start + y * sy_step;
      if (sy < 0) sy = 0;
      if (sy > sy_max) sy = sy_max;
      iy0 = sy >> 16;
      iy1 = iy0 + 1 < bh ? iy0 + 1 : iy0;
      wy = (uint32_t)((sy >> 8) & 0xFF);
      iwy = 256u - wy;
      sr0 = small_a + (size_t)iy0 * (size_t)bw;
      sr1 = small_a + (size_t)iy1 * (size_t)bw;
    }
    int32_t sx = sx_start;
    for (int x = 0; x < w; x++, sx += sx_step) {
      int ir, ig, ib;
      if (use_small) {
        int32_t csx = sx < 0 ? 0 : (sx > sx_max ? sx_max : sx);
        int ix0 = csx >> 16;
        int ix1 = ix0 + 1 < bw ? ix0 + 1 : ix0;
        uint32_t wx = (uint32_t)((csx >> 8) & 0xFF);
        uint32_t iwx = 256u - wx;
        uint32_t w00 = iwx * iwy;
        uint32_t w01 = wx * iwy;
        uint32_t w10 = iwx * wy;
        uint32_t w11 = wx * wy;
        uint32_t p00 = sr0[ix0], p01 = sr0[ix1], p10 = sr1[ix0], p11 = sr1[ix1];
        ir = (int)(((p00 & 0xFFu) * w00 + (p01 & 0xFFu) * w01 + (p10 & 0xFFu) * w10 + (p11 & 0xFFu) * w11 + 32768u) >> 16);
        ig = (int)((((p00 >> 8) & 0xFFu) * w00 + ((p01 >> 8) & 0xFFu) * w01 + ((p10 >> 8) & 0xFFu) * w10 + ((p11 >> 8) & 0xFFu) * w11 + 32768u) >> 16);
        ib = (int)((((p00 >> 16) & 0xFFu) * w00 + ((p01 >> 16) & 0xFFu) * w01 + ((p10 >> 16) & 0xFFu) * w10 + ((p11 >> 16) & 0xFFu) * w11 + 32768u) >> 16);
      } else {
        uint32_t p = row[x];
        ir = (int)(p & 0xFFu);
        ig = (int)((p >> 8) & 0xFFu);
        ib = (int)((p >> 16) & 0xFFu);
      }

      /* brightness(.7) + saturate(1.1) */
      float r = (float)ir * 0.70f;
      float g = (float)ig * 0.70f;
      float b = (float)ib * 0.70f;
      float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
      r = luma + (r - luma) * 1.10f;
      g = luma + (g - luma) * 1.10f;
      b = luma + (b - luma) * 1.10f;

      /* Base veil wash */
      r = br_r * base_a + r * (1.0f - base_a);
      g = br_g * base_a + g * (1.0f - base_a);
      b = br_b * base_a + b * (1.0f - base_a);

      /* Radial glow veil */
      float dx = ((float)x - g_cx) / g_rx;
      float d2 = dx * dx + dy2;
      if (d2 < g_stop2) {
        float norm = d2 / g_stop2;
        float atten = 1.0f - norm;
        float a = glow_a_max * atten * atten;
        r = gl_r * a + r * (1.0f - a);
        g = gl_g * a + g * (1.0f - a);
        b = gl_b * a + b * (1.0f - a);
      }

      int or_i = clamp_int((int)(r + 0.5f), 0, 255);
      int og_i = clamp_int((int)(g + 0.5f), 0, 255);
      int ob_i = clamp_int((int)(b + 0.5f), 0, 255);
      row[x] = 0xFF000000u | ((uint32_t)ob_i << 16) | ((uint32_t)og_i << 8) | (uint32_t)or_i;
    }
  }
}

void dp_pause_ui_init(dp_pause_ui *ui) {
  if (!ui) return;
  memset(ui, 0, sizeof *ui);
  ui->vp_w = DP_PAUSE_WIDTH;
  ui->vp_h = DP_PAUSE_HEIGHT;
  ui->sound_on = 1;
  ui->volume_pct = 100;
  ui->show_opacity = 1;
  ui->display_scale = DP_DISPLAY_SCALE_1X;
  ui->touch_opacity = DP_TOUCH_OPACITY_DEFAULT;
  ui->extras_implemented = 1;
  ui->theme_pref = DP_THEME_SYSTEM;
  ui->theme_mode = DP_THEME_MODE_LIGHT;
  ui->input_mode = DP_UI_INPUT_KEYS;
  ui->view = DP_PAUSE_VIEW_SETTINGS;
  ui->motion = DP_MOTION_FULL;
  ui->last_sound = -1;
  ui->confirm_delete_slot = -1;
  ui->game_speed = 100;
  ui->display.game_speed = 100;
}

void dp_pause_ui_free(dp_pause_ui *ui) {
  if (!ui) return;
  dp_canvas_close(ui->dyn_pixels);
  dp_canvas_close(ui->pixels);
  dp_canvas_forget(ui->bg_sharp_key);
  dp_canvas_forget(ui->bg_blurred_key);
  dp_canvas_forget(ui->cover_key);
  dp_canvas_forget(ui->shadow_key);
  for (int i = 0; i < DP_PAUSE_STATE_SLOTS; i++) {
    dp_canvas_forget(ui->thumb_pic[i].key);
    free(ui->thumb_pic[i].pixels);
    ui->thumb_pic[i].pixels = NULL;
    ui->thumb_pic[i].cap = 0;
  }
  free(ui->scaled_px);
  ui->scaled_px = NULL;
  ui->scaled_cap = 0;
  free(ui->shadow_px);
  ui->shadow_px = NULL;
  ui->shadow_cap = 0;
  free(ui->dyn_pixels);
  free(ui->game_bg);
  free(ui->bg_sharp);
  free(ui->bg_blurred);
  free(ui->blur_a);
  free(ui->blur_b);
  free(ui->sheet_buf);
  free(ui->sheet_old);
  free(ui->rows_full);
  ui->rows_full = NULL;
  ui->rows_full_cap = 0;
  free(ui->cover_buf);
  ui->cover_buf = NULL;
  ui->cover_cap = 0;
  dp_ui_fade_buf_free(&ui->fade_buf);
  ui->dyn_pixels = NULL;
  ui->dyn_cap = 0;
  ui->game_bg = NULL;
  ui->game_w = 0;
  ui->game_h = 0;
  ui->bg_sharp = NULL;
  ui->bg_blurred = NULL;
  ui->blur_a = NULL;
  ui->blur_a_cap = 0;
  ui->blur_b = NULL;
  ui->blur_b_cap = 0;
  ui->bg_w = 0;
  ui->bg_h = 0;
  ui->bg_valid = 0;
  ui->sheet_buf = NULL;
  ui->sheet_buf_cap = 0;
  ui->sheet_old = NULL;
  ui->sheet_old_cap = 0;
  ui->sheet_old_w = 0;
  ui->sheet_old_h = 0;
}

void dp_pause_ui_set_viewport(dp_pause_ui *ui, int w, int h) {
  if (!ui) return;
  w = clamp_int(w, 320, 3840);
  h = clamp_int(h, 240, 2160);
  if (ui->vp_w != w || ui->vp_h != h) {
    ui->vp_w = w;
    ui->vp_h = h;
    ui->bg_valid = 0;
  }
}

void dp_pause_ui_set_window(dp_pause_ui *ui, int w, int h, float menu_scale, float screen_step) {
  if (!ui) return;
  if (ui->win.w == w && ui->win.h == h && ui->win.menu_scale == menu_scale && ui->win.screen_step == screen_step) return;
  ui->win.w = w;
  ui->win.h = h;
  ui->win.menu_scale = menu_scale;
  ui->win.screen_step = screen_step;
  ui->bg_valid = 0;
}

void dp_pause_ui_set_game_place(dp_pause_ui *ui, const dp_touch_rect *place) {
  if (!ui) return;
  const dp_touch_rect next = place && place->w > 0 && place->h > 0 ? *place : (dp_touch_rect){ 0, 0, 0, 0 };
  const dp_touch_rect *was = &ui->game_place;
  if (was->x == next.x && was->y == next.y && was->w == next.w && was->h == next.h) return;
  ui->game_place = next;
  ui->bg_valid = 0;
}

void dp_pause_ui_set_game_frame(dp_pause_ui *ui, const uint32_t *pixels, int width, int height, int stride_pixels) {
  if (!ui || !pixels || width <= 0 || height <= 0) return;
  int stride = stride_pixels > 0 ? stride_pixels : width;
  size_t need = (size_t)width * (size_t)height;
  uint32_t *cp = (uint32_t *)realloc(ui->game_bg, need * sizeof(uint32_t));
  if (!cp) return;
  ui->game_bg = cp;
  ui->game_w = width;
  ui->game_h = height;
  for (int y = 0; y < height; y++) {
    memcpy(ui->game_bg + (size_t)y * (size_t)width, pixels + (size_t)y * (size_t)stride,
           (size_t)width * sizeof(uint32_t));
  }
  ui->bg_valid = 0;
}

void dp_pause_ui_invalidate_bg(dp_pause_ui *ui) {
  if (ui) ui->bg_valid = 0;
}

void dp_pause_ui_set_extras(dp_pause_ui *ui, const dp_module_info *info, const dp_copies_state *copies) {
  if (!ui) return;
  ui->extra_count = 0u;
  if (!copies) return;
  const dp_module_info *mi = info ? info : copies->info;
  if (!mi || !mi->extras) return;
  uint32_t n = copies->extra_count;
  if (mi->extra_count < n) n = mi->extra_count;
  if (n > DP_CATALOG_MAX_EXTRAS) n = DP_CATALOG_MAX_EXTRAS;
  if (n > DP_COPIES_MAX_EXTRAS) n = DP_COPIES_MAX_EXTRAS;
  for (uint32_t i = 0u; i < n; i++) {
    const dp_extra_desc *ed = &mi->extras[i];
    dp_pause_extra_item *dst = &ui->extras[ui->extra_count++];
    const char *eid = (ed->id && ed->id[0]) ? ed->id : "";
    const char *ename = (ed->name && ed->name[0]) ? ed->name : eid;
    snprintf(dst->id, sizeof dst->id, "%s", eid);
    snprintf(dst->name, sizeof dst->name, "%s", ename);
    snprintf(dst->description, sizeof dst->description, "%s",
             (ed->description && ed->description[0]) ? ed->description : "");
    dst->available = dp_copies_extra_available(copies, i) ? 1 : 0;
    dst->enabled = copies->extra_enabled[i] ? 1 : 0;
  }
}

void dp_pause_ui_set_theme(dp_pause_ui *ui, dp_theme_pref pref, dp_theme_mode mode) {
  if (!ui) return;
  ui->theme_pref = pref;
  if (ui->theme_mode != mode) {
    ui->theme_mode = mode;
    ui->bg_valid = 0;
  }
}

void dp_pause_ui_set_input_mode(dp_pause_ui *ui, dp_ui_input_mode mode, int pad_connected) {
  if (!ui) return;
  ui->input_mode = mode;
  ui->pad_connected = pad_connected ? 1 : 0;
}

void dp_pause_ui_set_note(dp_pause_ui *ui, const char *note, int is_error) {
  if (!ui) return;
  snprintf(ui->note, sizeof ui->note, "%s", note ? note : "");
  ui->note_is_error = is_error ? 1 : 0;
  ui->note_ms = (note && note[0]) ? 4000u : 0u;
  /* the row it's about comes up out of the notice's room, and no further, so a finger on that row is on it still */
  sync_scroll_external(ui);
  pause_layout L;
  compute_layout(ui, &L);
  if (L.note_h <= 0 || ui->focus < 0 || ui->focus >= L.stop_count) return;
  const pause_stop *s = &L.stops[ui->focus];
  if (s->kind == STOP_HEADER_BACK) return;
  int under = s->y + s->h + (ui->keyed ? 4 : 0) - (ui->scroll_top + L.body_h);
  if (under > 0) set_scroll_target(ui, clamp_int(ui->scroll_top + under, 0, L.max_scroll), 1);
}

const char *dp_pause_stopped_line(const char *why, int can_go_back) {
  /* a call to a function nobody has written yet, and a place where the game's C stops itself, which the runtime says
     in words of its own (kit/c/host-module.c) */
  int unfinished = why && (strstr(why, "which has no code in it yet") || strstr(why, "Unreachable instruction executed"));
  if (why && strncmp(why, DP_APART_CRASHED, sizeof DP_APART_CRASHED - 1u) == 0) return "The game crashed. Your saves are kept.";
  if (!unfinished) return "Something went wrong in the game.";
  return can_go_back ? "This part of the game isn't finished yet. It will stop here again."
                     : "This part of the game isn't finished yet.";
}

void dp_pause_ui_set_stopped(dp_pause_ui *ui, const char *text, const char *promise, const int *seconds, int count) {
  if (!ui) return;
  snprintf(ui->stopped_promise, sizeof ui->stopped_promise, "%s", promise ? promise : "");
  snprintf(ui->stopped_text, sizeof ui->stopped_text, "%s", (text && text[0]) ? text : "Something went wrong in the game.");
  ui->rewind_count = 0;
  for (int i = 0; seconds && i < count && ui->rewind_count < DP_PAUSE_MOST_REWINDS; i++) {
    if (seconds[i] > 0) ui->rewind_seconds[ui->rewind_count++] = seconds[i];
  }
  ui->rewind_pick = 0;
  ui->report_sent = 0;
  ui->view = DP_PAUSE_VIEW_STOPPED;
  /* on Rewind where there is one, which is the second stop when there is more than one moment to pick from */
  ui->focus = ui->rewind_count > 1 ? 1 : 0;
  set_scroll_target(ui, 0, 1);
  ui->mouse_sliding = 0;
  ui->sliding = 0;
  ui->note[0] = '\0';
}

int dp_pause_ui_rewind_seconds(const dp_pause_ui *ui) {
  if (!ui) return 0;
  if (ui->view == DP_PAUSE_VIEW_STOPPED) {
    if (ui->rewind_count <= 0) return 0;
    int pick = clamp_int(ui->rewind_pick, 0, ui->rewind_count - 1);
    return ui->rewind_seconds[pick];
  }
  if (ui->settings_rewind_count <= 0) return 0;
  int pick = clamp_int(ui->settings_rewind_pick, 0, ui->settings_rewind_count - 1);
  return ui->settings_rewind_seconds[pick];
}

void dp_pause_ui_set_report_sent(dp_pause_ui *ui, int sent) {
  if (ui) ui->report_sent = sent ? 1 : 0;
}

void dp_pause_ui_set_mouse(dp_pause_ui *ui, int mouse_x, int mouse_y, int mouse_down) {
  if (!ui) return;
  ui->hover_x = mouse_x;
  ui->hover_y = mouse_y;
  ui->mouse_down = mouse_down ? 1 : 0;
  if (!ui->mouse_down) {
    ui->mouse_sliding = 0;
    if (!ui->sliding) ui->active_slider_kind = 0;
  }
}

void dp_pause_ui_set_touch_visible(dp_pause_ui *ui, int visible) {
  if (!ui) return;
  ui->show_opacity = visible ? 1 : 0;
}

void dp_pause_ui_set_volume(dp_pause_ui *ui, int volume_pct) {
  if (!ui) return;
  ui->volume_pct = clamp_int(volume_pct, 0, 100);
}

int dp_pause_ui_volume(const dp_pause_ui *ui) {
  return ui ? clamp_int(ui->volume_pct, 0, 100) : 100;
}

void dp_pause_ui_set_rewind_available(dp_pause_ui *ui, const int *seconds, int count) {
  if (!ui) return;
  ui->settings_rewind_count = 0;
  for (int i = 0; seconds && i < count && ui->settings_rewind_count < DP_PAUSE_MOST_REWINDS; i++) {
    if (seconds[i] > 0) ui->settings_rewind_seconds[ui->settings_rewind_count++] = seconds[i];
  }
  if (ui->settings_rewind_pick >= ui->settings_rewind_count) {
    ui->settings_rewind_pick = ui->settings_rewind_count > 0 ? ui->settings_rewind_count - 1 : 0;
  }
  if (ui->settings_rewind_pick < 0) ui->settings_rewind_pick = 0;
}

void dp_pause_ui_set_states(
  dp_pause_ui *ui,
  int supported,
  const dp_pause_state_slot slots[DP_PAUSE_STATE_SLOTS],
  uint64_t now_ms
) {
  if (!ui) return;
  ui->states_supported = supported ? 1 : 0;
  ui->states_now_ms = now_ms;
  if (slots) {
    memcpy(ui->state_slots, slots, sizeof ui->state_slots);
  } else {
    memset(ui->state_slots, 0, sizeof ui->state_slots);
  }
  /* a slot saved again can bring its new picture in the old one's memory, so every picture given counts as new */
  for (int i = 0; i < DP_PAUSE_STATE_SLOTS; i++) ui->thumb_src_gen[i]++;
  if (ui->confirm_delete_slot >= 0 && ui->confirm_delete_slot < DP_PAUSE_STATE_SLOTS &&
      (!ui->states_supported || !ui->state_slots[ui->confirm_delete_slot].exists)) {
    ui->confirm_delete_slot = -1;
  }
}

void dp_pause_ui_set_display(dp_pause_ui *ui, const dp_pause_display_opts *opts) {
  if (!ui) return;
  if (!opts) {
    memset(&ui->display, 0, sizeof ui->display);
    ui->display.game_speed = 100;
    ui->game_speed = 100;
    return;
  }
  ui->display = *opts;
  ui->display.is_game_scope = opts->is_game_scope ? 1 : 0;
  ui->display.has_game_override = opts->has_game_override ? 1 : 0;
  ui->display.aspect_mode = clamp_int(opts->aspect_mode, 0, 2);
  ui->display.display_filter = clamp_int(opts->display_filter, 0, 2);
  ui->display.fullscreen = opts->fullscreen ? 1 : 0;
  ui->display.can_fullscreen = opts->can_fullscreen ? 1 : 0;
  ui->display.perf_hud = clamp_int(opts->perf_hud, 0, 2);
  ui->display.refresh_hz = clamp_int(opts->refresh_hz, 0, 2);
  ui->display.touch_mode = clamp_int(opts->touch_mode, 0, 2);
  ui->display.touch_haptics = clamp_int(opts->touch_haptics, 0, 2);
  ui->display.can_touch_haptic = opts->can_touch_haptic ? 1 : 0;
  ui->display.game_speed = opts->game_speed > 0 ? clamp_speed_pct(opts->game_speed) : clamp_speed_pct(ui->game_speed);
  ui->game_speed = ui->display.game_speed;
}

void dp_pause_ui_set_speed(dp_pause_ui *ui, int speed_pct) {
  if (!ui) return;
  int clamped = clamp_speed_pct(speed_pct);
  ui->game_speed = clamped;
  ui->display.game_speed = clamped;
}

int dp_pause_ui_is_animating(const dp_pause_ui *ui) {
  if (!ui) return 0;
  if (ui->open_anim || (ui->close_anim && !ui->close_finished) || ui->morph_anim ||
      ui->rows_kind || (ui->cover_anim && ui->cover_ms < ui->cover_dur) ||
      ui->switch_anim_ms > 0u) {
    return 1;
  }
  if (ui->note[0] && ui->note_ms > 0u && ui->view != DP_PAUSE_VIEW_STOPPED) return 1;
  if (ui->animate_scroll && ui->motion != DP_MOTION_CALM &&
      fabs(ui->scroll_vis - (double)ui->scroll_top) > 0.5) {
    return 1;
  }
  return 0;
}

void dp_pause_ui_begin_open(dp_pause_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  ui->motion = motion;
  ui->animate_scroll = (motion != DP_MOTION_CALM) ? 1 : 0;
  ui->close_anim = 0;
  ui->close_finished = 0;
  ui->close_ms = 0u;
  ui->morph_anim = 0;
  ui->morph_ms = 0u;
  ui->open_anim = 1;
  ui->open_ms = 0u;
  ui->open_dur = (motion == DP_MOTION_CALM) ? 120u : 450u;
  ui->rows_kind = (motion == DP_MOTION_CALM) ? 0 : 1;
  ui->rows_ms = 0u;
  ui->cover_anim = 0;
  ui->mouse_sliding = 0;
  ui->sliding = 0;
}

void dp_pause_ui_begin_close(dp_pause_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  ui->motion = motion;
  ui->open_anim = 0;
  ui->morph_anim = 0;
  ui->rows_kind = 0;
  ui->close_anim = 1;
  ui->close_finished = 0;
  ui->close_ms = 0u;
  ui->close_dur = (motion == DP_MOTION_CALM) ? 120u : 240u;
  ui->mouse_sliding = 0;
  ui->sliding = 0;
}

int dp_pause_ui_close_done(const dp_pause_ui *ui) {
  if (!ui) return 1;
  return !ui->close_anim || ui->close_finished;
}

void dp_pause_ui_begin_quit(dp_pause_ui *ui, dp_motion_pref motion) {
  if (!ui || ui->cover_anim) return;
  ui->motion = motion;
  ui->cover_anim = 1;
  ui->cover_ms = 0u;
  ui->cover_dur = (motion == DP_MOTION_CALM) ? 120u : 280u;
}

int dp_pause_ui_quit_done(const dp_pause_ui *ui) {
  if (!ui) return 1;
  return !ui->cover_anim || ui->cover_ms >= ui->cover_dur;
}

void dp_pause_ui_tick(dp_pause_ui *ui, uint32_t dt_ms) {
  if (!ui) return;
  ui->blink_ms = (ui->blink_ms + dt_ms) % 2400u;
  if (ui->note[0] && ui->note_ms > 0u && ui->view != DP_PAUSE_VIEW_STOPPED) {
    if (dt_ms >= ui->note_ms) {
      ui->note[0] = '\0';
      ui->note_ms = 0u;
    } else {
      ui->note_ms -= dt_ms;
    }
  }
  if (ui->open_anim) {
    ui->open_ms += dt_ms;
    if (ui->open_ms >= ui->open_dur) {
      ui->open_ms = ui->open_dur;
      ui->open_anim = 0;
    }
  }
  if (ui->morph_anim) {
    ui->morph_ms += dt_ms;
    if (ui->morph_ms >= ui->morph_dur) {
      ui->morph_ms = ui->morph_dur;
      ui->morph_anim = 0;
    }
  }
  if (ui->close_anim) {
    ui->close_ms += dt_ms;
    if (ui->close_ms >= ui->close_dur) {
      ui->close_ms = ui->close_dur;
      ui->close_finished = 1;
    }
  }
  if (ui->rows_kind) {
    ui->rows_ms += dt_ms;
    uint32_t end = (ui->rows_kind == 1)
      ? ROWS_OPEN_WAIT + (ROWS_MAX - 1) * ROWS_OPEN_STEP + ROWS_OPEN_MS
      : ui->morph_dur / 2u + (ROWS_MAX - 1) * ROWS_PAGE_STEP + ROWS_PAGE_MS;
    if (ui->rows_ms >= end) ui->rows_kind = 0;
  }
  if (ui->cover_anim && ui->cover_ms < ui->cover_dur) {
    ui->cover_ms += dt_ms;
    if (ui->cover_ms > ui->cover_dur) ui->cover_ms = ui->cover_dur;
  }
  if (ui->switch_anim_ms > 0u) {
    ui->switch_anim_ms = dt_ms >= ui->switch_anim_ms ? 0u : ui->switch_anim_ms - dt_ms;
  }
  sync_scroll_external(ui);
  step_smooth_scroll(&ui->scroll_vis, ui->scroll_top, dt_ms, !ui->animate_scroll || ui->motion == DP_MOTION_CALM);
}

int dp_pause_ui_take_sound(dp_pause_ui *ui) {
  if (!ui) return -1;
  int snd = ui->last_sound;
  ui->last_sound = -1;
  return snd;
}

int dp_pause_ui_scroll_pixels(dp_pause_ui *ui, int dy) {
  if (!ui || dy == 0) return 0;
  sync_scroll_external(ui);
  pause_layout L;
  compute_layout(ui, &L);
  if (L.max_scroll <= 0) return 0;
  int next = clamp_int(ui->scroll_top + dy, 0, L.max_scroll);
  if (next == ui->scroll_top) return 0;
  set_scroll_target(ui, next, 1);
  return 1;
}

int dp_pause_ui_scroll_wheel(dp_pause_ui *ui, int wheel_y) {
  if (!ui || wheel_y == 0) return 0;
  sync_scroll_external(ui);
  pause_layout L;
  compute_layout(ui, &L);
  if (L.max_scroll <= 0) return 0;
  int dy = wheel_y < 0 ? 48 : -48;
  int next = clamp_int(ui->scroll_top + dy, 0, L.max_scroll);
  if (next == ui->scroll_top) return 0;
  set_scroll_target(ui, next, 0);
  return 1;
}

static void draw_play_triangle(uint32_t *fb, int w, int h, int x, int y, uint32_t rgba) {
  /* Web 4x7 path scaled 2x cleanly to 8x14 matching resume svg */
  dp_ui_fill_rect(fb, w, h, x, y, 2, 14, rgba);
  dp_ui_fill_rect(fb, w, h, x + 2, y + 2, 2, 10, rgba);
  dp_ui_fill_rect(fb, w, h, x + 4, y + 4, 2, 6, rgba);
  dp_ui_fill_rect(fb, w, h, x + 6, y + 6, 2, 2, rgba);
}

static void draw_leave_arrow(uint32_t *fb, int w, int h, int x, int y, uint32_t rgba) {
  static const uint8_t ROWS[9][9] = {
    { 0,0,0,0,0,0,0,0,0 },
    { 0,0,0,0,1,0,0,0,0 },
    { 0,0,0,1,0,0,0,0,0 },
    { 0,0,1,0,0,0,0,0,0 },
    { 0,1,1,1,1,1,1,1,0 },
    { 0,0,1,0,0,0,0,0,0 },
    { 0,0,0,1,0,0,0,0,0 },
    { 0,0,0,0,1,0,0,0,0 },
    { 0,0,0,0,0,0,0,0,0 }
  };
  for (int ry = 0; ry < 9; ry++) {
    for (int rx = 0; rx < 9; rx++) {
      if (ROWS[ry][rx]) dp_ui_fill_rect(fb, w, h, x + rx * 2, y + ry * 2, 2, 2, rgba);
    }
  }
}

/* two arrowheads pointing back, the play triangle's size, turned round */
static void draw_rewind_arrows(uint32_t *fb, int w, int h, int x, int y, uint32_t rgba) {
  for (int k = 0; k < 2; k++) {
    int ax = x + k * 9;
    dp_ui_fill_rect(fb, w, h, ax + 6, y, 2, 14, rgba);
    dp_ui_fill_rect(fb, w, h, ax + 4, y + 2, 2, 10, rgba);
    dp_ui_fill_rect(fb, w, h, ax + 2, y + 4, 2, 6, rgba);
    dp_ui_fill_rect(fb, w, h, ax, y + 6, 2, 2, rgba);
  }
}

static void draw_chevron(uint32_t *fb, int w, int h, int x, int y, uint32_t rgba) {
  dp_ui_fill_rect(fb, w, h, x, y, 2, 2, rgba);
  dp_ui_fill_rect(fb, w, h, x + 2, y + 2, 2, 2, rgba);
  dp_ui_fill_rect(fb, w, h, x + 4, y + 4, 2, 2, rgba);
  dp_ui_fill_rect(fb, w, h, x + 2, y + 6, 2, 2, rgba);
  dp_ui_fill_rect(fb, w, h, x, y + 8, 2, 2, rgba);
}

static void draw_camera_icon(uint32_t *fb, int w, int h, int x, int y, uint32_t rgba, uint32_t cut_bg) {
  /* 16x12 pixel camera icon: viewfinder bump, solid body, hollow lens ring + center dot */
  dp_ui_fill_rect(fb, w, h, x + 5, y, 6, 2, rgba);
  dp_ui_fill_rect(fb, w, h, x, y + 2, 16, 10, rgba);
  dp_ui_fill_rect(fb, w, h, x + 5, y + 4, 6, 6, cut_bg);
  dp_ui_fill_rect(fb, w, h, x + 7, y + 6, 2, 2, rgba);
  dp_ui_fill_rect(fb, w, h, x + 12, y + 4, 2, 2, cut_bg);
}

static void draw_paused_bars(uint32_t *fb, int w, int h, int x, int y, const dp_theme_palette *pal, int bright) {
  uint32_t bar_col = bright ? pal->blue : blend_px(pal->paper, pal->blue, 64u);
  dp_ui_fill_rect(fb, w, h, x, y, 2, 9, bar_col);
  dp_ui_fill_rect(fb, w, h, x + 5, y, 2, 9, bar_col);
}

static void format_state_time(uint64_t ts_ms, uint64_t now_ms, char *out, size_t cap) {
  if (!out || cap == 0u) return;
  if (ts_ms == 0u) {
    snprintf(out, cap, "Saved");
    return;
  }
  unsigned hh = (unsigned)((ts_ms / 3600000ULL) % 24ULL);
  unsigned mm = (unsigned)((ts_ms / 60000ULL) % 60ULL);
  if (now_ms > 0u) {
    int64_t day_now = (int64_t)(now_ms / 86400000ULL);
    int64_t day_ts = (int64_t)(ts_ms / 86400000ULL);
    int64_t diff = day_now - day_ts;
    if (diff == 0) {
      snprintf(out, cap, "Today %02u:%02u", hh, mm);
      return;
    }
    if (diff == 1) {
      snprintf(out, cap, "Yesterday %02u:%02u", hh, mm);
      return;
    }
  }
  dp_ui_format_date_ms((int64_t)ts_ms, out, cap);
  if (!out[0]) snprintf(out, cap, "Saved");
}

static void format_state_bytes(uint64_t bytes, char *out, size_t cap) {
  if (!out || cap == 0u) return;
  if (bytes == 0u) {
    out[0] = '\0';
    return;
  }
  if (bytes < 1024u) {
    snprintf(out, cap, "%u B", (unsigned)bytes);
  } else if (bytes < 1048576u) {
    snprintf(out, cap, "%u KiB", (unsigned)((bytes + 512u) / 1024u));
  } else {
    snprintf(out, cap, "%.1f MiB", (double)bytes / 1048576.0);
  }
}

static void blit_thumb_rgba(
  dp_pause_ui *ui,
  int slot,
  uint32_t *fb,
  int fw,
  int fh,
  int dx,
  int dy,
  int dw,
  int dh,
  const uint32_t *src,
  int sw,
  int sh,
  int stride
) {
  if (!ui || !fb || !src || dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0) return;
  int st = stride > 0 ? stride : sw;
  if (dp_canvas_on(fb) && slot >= 0 && slot < DP_PAUSE_STATE_SLOTS) {
    dp_pause_thumb_pic *t = &ui->thumb_pic[slot];
    if (t->src != src || t->sw != sw || t->sh != sh || t->stride != st || t->w != dw || t->h != dh ||
        t->src_gen != ui->thumb_src_gen[slot]) {
      size_t need = (size_t)dw * (size_t)dh;
      if (need > (size_t)t->cap) {
        uint32_t *grown = (uint32_t *)realloc(t->pixels, need * sizeof(uint32_t));
        if (!grown) return;
        t->pixels = grown;
        t->cap = (int)need;
      }
      for (int y = 0; y < dh; y++) {
        int sy = (y * sh) / dh;
        if (sy >= sh) sy = sh - 1;
        const uint32_t *srow = src + (size_t)sy * (size_t)st;
        uint32_t *drow = t->pixels + (size_t)y * (size_t)dw;
        for (int x = 0; x < dw; x++) {
          int sx = (x * sw) / dw;
          if (sx >= sw) sx = sw - 1;
          drow[x] = srow[sx] | 0xFF000000u;
        }
      }
      if (!t->key) t->key = dp_canvas_key();
      t->gen++;
      t->src = src;
      t->sw = sw;
      t->sh = sh;
      t->stride = st;
      t->w = dw;
      t->h = dh;
      t->src_gen = ui->thumb_src_gen[slot];
    }
    const dp_canvas_pic pic = { t->key, t->gen, 0, dw, dh, dw, t->pixels, NULL };
    (void)dp_canvas_pic_at(fb, fw, fh, dx, dy, &pic, 0, 0, dw, dh, 0u, 255);
    return;
  }
  int x0 = clamp_int(dx, 0, fw);
  int y0 = clamp_int(dy, 0, fh);
  int x1 = clamp_int(dx + dw, 0, fw);
  int y1 = clamp_int(dy + dh, 0, fh);
  for (int y = y0; y < y1; y++) {
    int sy = ((y - dy) * sh) / dh;
    if (sy >= sh) sy = sh - 1;
    const uint32_t *srow = src + (size_t)sy * (size_t)st;
    uint32_t *drow = fb + (size_t)y * (size_t)fw;
    for (int x = x0; x < x1; x++) {
      int sx = ((x - dx) * sw) / dw;
      if (sx >= sw) sx = sw - 1;
      drow[x] = srow[sx] | 0xFF000000u;
    }
  }
}

static void disp_seg_info(
  const dp_pause_ui *ui,
  int kind,
  const char **out_label,
  const char *const **out_opts,
  int *out_count,
  int *out_active
) {
  *out_label = "";
  *out_opts = NULL;
  *out_count = 0;
  *out_active = 0;
  switch (kind) {
    case STOP_DISP_ASPECT:
      *out_label = "Aspect";
      *out_opts = ASPECT_LABS;
      *out_count = 3;
      *out_active = clamp_int(ui->display.aspect_mode, 0, 2);
      break;
    case STOP_DISP_FILTER:
      *out_label = "Filter";
      *out_opts = FILTER_LABS;
      *out_count = 3;
      *out_active = clamp_int(ui->display.display_filter, 0, 2);
      break;
    case STOP_DISP_PERF_HUD:
      *out_label = "Performance HUD";
      *out_opts = HUD_LABS;
      *out_count = 3;
      *out_active = clamp_int(ui->display.perf_hud, 0, 2);
      break;
    case STOP_DISP_REFRESH_HZ:
      *out_label = "Refresh rate";
      *out_opts = REFRESH_LABS;
      *out_count = 3;
      *out_active = clamp_int(ui->display.refresh_hz, 0, 2);
      break;
    case STOP_DISP_TOUCH_MODE:
      *out_label = "Touch controls";
      *out_opts = TMODE_LABS;
      *out_count = 3;
      *out_active = clamp_int(ui->display.touch_mode, 0, 2);
      break;
    case STOP_DISP_TOUCH_HAPTICS:
      *out_label = "Touch haptics";
      *out_opts = HAPTICS_LABS;
      *out_count = 3;
      *out_active = clamp_int(ui->display.touch_haptics, 0, 2);
      break;
    default:
      break;
  }
}

static void disp_seg_geom(
  const pause_stop *s,
  const char *label,
  const char *const *opts,
  int count,
  int *out_seg_x,
  int *out_seg_y,
  int *out_seg_w,
  int *out_seg_h,
  int out_widths[4],
  dp_font_style *out_font
) {
  int lbl_w = dp_font_measure(DP_FONT_15, label);
  int avail = s->w - SHEET_ROW_PX * 2 - lbl_w - 12;
  if (avail < 120) avail = s->w - SHEET_ROW_PX * 2 - 76;
  dp_font_style font = DP_FONT_13_5;
  int sw = compute_seg_widths(opts, count, font, 10, avail, out_widths);
  if (sw > avail) {
    font = DP_FONT_12_5;
    sw = compute_seg_widths(opts, count, font, 7, avail, out_widths);
  }
  *out_font = font;
  *out_seg_w = sw;
  *out_seg_h = PAUSE_SEG_H;
  *out_seg_x = s->x + s->w - SHEET_ROW_PX - sw;
  *out_seg_y = s->y + (s->h - PAUSE_SEG_H) / 2;
}

static uint32_t pad_face_color(const dp_theme_palette *pal, dp_theme_mode mode, const char *k) {
  int dark = (mode == DP_THEME_MODE_DARK);
  int style = dp_ui_get_pad_style();
  if (style == DP_UI_PAD_STYLE_PS) {
    if (strcmp(k, "A") == 0) return pal->blue;
    if (strcmp(k, "B") == 0) return dark ? DP_TOK_RGBA8888(0xff, 0x6b, 0x61, 0xff) : DP_TOK_RGBA8888(0xc8, 0x29, 0x1f, 0xff);
    return 0u;
  }
  if (style == DP_UI_PAD_STYLE_NINTENDO) {
    return 0u;
  }
  if (strcmp(k, "A") == 0) return dark ? DP_TOK_RGBA8888(0x6c, 0xc9, 0x5f, 0xff) : DP_TOK_RGBA8888(0x2e, 0x8a, 0x26, 0xff);
  if (strcmp(k, "B") == 0) return dark ? DP_TOK_RGBA8888(0xff, 0x6b, 0x61, 0xff) : DP_TOK_RGBA8888(0xc8, 0x29, 0x1f, 0xff);
  return 0u;
}

static int pad_close_combo_width(void) {
  int plus_w = dp_font_measure(DP_FONT_11, "+");
  return 24 + 2 + plus_w + 2 + 24;
}

static int draw_pad_close_combo(
  uint32_t *fb,
  int fw,
  int fh,
  int x,
  int ky,
  const dp_theme_palette *pal
) {
  uint32_t bg = pal->chip;
  uint32_t fg = pal->on_chip;
  dp_ui_draw_notched_box(fb, fw, fh, x + 2, ky + 2, 20, 18, bg, bg, 2);
  dp_ui_draw_pixel_icon(fb, fw, fh, x + 2 + (20 - 10) / 2, ky + 2 + (18 - 8) / 2, 1, DP_ICON_PAD_SELECT, fg);
  int cx = x + 24 + 2;
  int plus_w = dp_font_measure(DP_FONT_11, "+");
  dp_font_draw(fb, fw, fh, cx, ky + 7, DP_FONT_11, pal->dim, "+");
  cx += plus_w + 2;
  dp_ui_draw_notched_box(fb, fw, fh, cx + 2, ky + 2, 20, 18, bg, bg, 2);
  dp_ui_draw_pixel_icon(fb, fw, fh, cx + 2 + (20 - 10) / 2, ky + 2 + (18 - 8) / 2, 1, DP_ICON_PAD_MENU, fg);
  return (cx + 24) - x;
}

static void draw_footer(
  const dp_pause_ui *ui,
  const pause_layout *L,
  uint32_t *fb,
  int fw,
  int fh,
  int sx0,
  int sy0,
  int sw,
  int sh,
  const dp_theme_palette *pal
) {
  if (L->foot_h <= 0 || ui->input_mode == DP_UI_INPUT_TOUCH) return;
  int fy = sy0 + sh - L->foot_h;
  dp_ui_fill_rect(fb, fw, fh, sx0, fy, sw, 2, pal->line);

  int use_pad = (ui->input_mode == DP_UI_INPUT_PAD);
  typedef struct { const char *k; const char *label; int color_face; int show_kind; int is_close_combo; } fhint;
  /* show_kind: 0=always, 1=deeper only (QUIT/EXTRAS), 2=top tabs only (SETTINGS/STATES/DISPLAY) */
  static const fhint KEY_HINTS[] = {
    { NULL, "Move", 0, 0, 0 },
    { "Z", "Pick", 0, 0, 0 },
    { "Esc", "Back", 0, 0, 0 },
    { "L/R", "Tabs", 0, 2, 0 },
    { "H", "Close", 0, 1, 0 }
  };
  static const fhint PAD_HINTS[] = {
    { "D-pad", "Move", 0, 0, 0 },
    { "A", "Pick", 1, 0, 0 },
    { "B", "Back", 1, 0, 0 },
    { "LB/RB", "Tabs", 0, 2, 0 },
    { NULL, "Close", 0, 1, 1 }
  };
  const fhint *hints = use_pad ? PAD_HINTS : KEY_HINTS;
  int top_tabs = is_top_tab_view(ui->view);
  int deeper = (ui->view == DP_PAUSE_VIEW_QUIT || ui->view == DP_PAUSE_VIEW_EXTRAS);
  int avail_w = sw - L->body_x * 2;
  int total_w = 0;
  int shown = 0;
  for (int i = 0; i < 5; i++) {
    if (hints[i].show_kind == 1 && !deeper) continue;
    if (hints[i].show_kind == 2 && !top_tabs) continue;
    if (ui->view == DP_PAUSE_VIEW_STOPPED && i >= 2) continue;
    int kw = use_pad
      ? (hints[i].is_close_combo ? pad_close_combo_width() : dp_ui_pad_chip_width(hints[i].k))
      : (hints[i].k ? dp_ui_key_width(hints[i].k) : dp_ui_arrow_keycap_width());
    int lw = dp_font_measure(DP_FONT_SM, hints[i].label);
    total_w += kw + 8 + lw;
    shown++;
  }
  int item_gap = 20;
  if (shown > 1 && total_w + (shown - 1) * item_gap > avail_w) {
    int tight = (avail_w - total_w) / (shown - 1);
    item_gap = tight < 10 ? 10 : tight;
  }

  int x = sx0 + L->body_x;
  int row_mid = fy + 2 + (L->foot_h - 2) / 2;

  for (int i = 0; i < 5; i++) {
    if (hints[i].show_kind == 1 && !deeper) continue;
    if (hints[i].show_kind == 2 && !top_tabs) continue;
    /* nothing goes back from a game that stopped */
    if (ui->view == DP_PAUSE_VIEW_STOPPED && i >= 2) continue;
    int kw = use_pad
      ? (hints[i].is_close_combo ? pad_close_combo_width() : dp_ui_pad_chip_width(hints[i].k))
      : (hints[i].k ? dp_ui_key_width(hints[i].k) : dp_ui_arrow_keycap_width());
    int lw = dp_font_measure(DP_FONT_SM, hints[i].label);
    if (x + kw + 8 + lw > sx0 + sw - L->body_x) break;
    int ky = row_mid - 11;
    if (use_pad) {
      if (hints[i].is_close_combo) {
        (void)draw_pad_close_combo(fb, fw, fh, x, ky, pal);
      } else {
        uint32_t fg_col = hints[i].color_face ? pad_face_color(pal, ui->theme_mode, hints[i].k) : 0u;
        dp_ui_draw_pad_chip_raw(fb, fw, fh, x, row_mid - 10, hints[i].k, fg_col, pal);
      }
    } else if (!hints[i].k) {
      dp_ui_draw_arrow_keycap(fb, fw, fh, x, ky, pal);
    } else {
      (void)dp_ui_draw_keycap(fb, fw, fh, x, ky, hints[i].k, pal, 0);
    }
    x += kw + 8;
    /* DP_FONT_SM capitals are 10px tall (y_off=0): ky + 6 puts ink at [ky + 6 .. ky + 15], sharing center ky + 10.5 with the 22px keycap. */
    dp_font_draw(fb, fw, fh, x, ky + 6, DP_FONT_SM, pal->dim, hints[i].label);
    x += lw + item_gap;
  }
}

static void draw_wrapped_warn(uint32_t *fb, int fw, int fh, int x, int y, int max_w, uint32_t color, const char *text) {
  char buf[256];
  snprintf(buf, sizeof buf, "%s", text ? text : "");
  char *p = buf;
  int lh = dp_font_line_height(DP_FONT_14) + 6;
  int cy = y;
  while (*p) {
    char line[256] = "";
    char *best_break = NULL;
    char *scan = p;
    while (*scan) {
      if (*scan == ' ') {
        size_t len = (size_t)(scan - p);
        char cand[256];
        if (len >= sizeof cand) len = sizeof cand - 1u;
        memcpy(cand, p, len);
        cand[len] = '\0';
        if (dp_font_measure(DP_FONT_14, cand) <= max_w) {
          best_break = scan;
        } else {
          break;
        }
      }
      scan++;
    }
    if (dp_font_measure(DP_FONT_14, p) <= max_w) {
      snprintf(line, sizeof line, "%s", p);
      p += strlen(p);
    } else if (best_break) {
      size_t len = (size_t)(best_break - p);
      if (len >= sizeof line) len = sizeof line - 1u;
      memcpy(line, p, len);
      line[len] = '\0';
      p = best_break + 1;
    } else {
      snprintf(line, sizeof line, "%s", p);
      p += strlen(p);
    }
    dp_font_draw(fb, fw, fh, x, cy, DP_FONT_14, color, line);
    cy += lh;
  }
}

/* whether any of a box shows between `top` and `bot`, with its border or the ring around it, up to 4 px outside it */
static int box_shows(int y, int h, int top, int bot) {
  return y + h + 4 > top && y - 4 < bot;
}

static void render_sheet_contents(
  dp_pause_ui *ui,
  const pause_layout *L,
  uint32_t *fb,
  int fw,
  int fh,
  int ox,
  int oy,
  int hover_screen_x,
  int hover_screen_y,
  const dp_theme_palette *pal
) {
  int sw = L->sheet_w;
  int sh = L->sheet_h;
  int hx = hover_screen_x - (L->sheet_x - ox);
  int hy = hover_screen_y - (L->sheet_y - oy);

  /* Sheet surface */
  dp_ui_draw_notched_box(fb, fw, fh, ox, oy, sw, sh, pal->paper, pal->line, 2);

  /* Header */
  dp_ui_fill_rect(fb, fw, fh, ox, oy + L->head_h - 2, sw, 2, pal->line);
  int head_mid = oy + (L->head_h - 2) / 2;
  int title_x = ox + L->body_x;
  if (L->show_tabs) {
    int bright = (ui->motion == DP_MOTION_CALM) ? 1 : (ui->blink_ms < 1200u);
    if (L->show_paused_dot) {
      draw_paused_bars(fb, fw, fh, ox + L->paused_dot_x, head_mid - 4, pal, bright);
    }
    if (!L->tab_compact) {
      int tx = ox + L->paused_dot_x + 15;
      dp_font_style tstyle = (L->sheet_w >= 680) ? DP_FONT_22 : DP_FONT_16;
      int max_tw = (L->tab_show_lr ? (ox + L->tab_lb_x) : (ox + L->tab_seg_x)) - tx - 8;
      if (max_tw > 24) {
        dp_font_draw_clipped(fb, fw, fh, tx, oy + dp_font_line_top(tstyle, L->head_h - 2),
                             max_tw, tstyle, pal->ink, "Settings");
      }
    }
    if (L->tab_show_lr) {
      if (ui->input_mode == DP_UI_INPUT_PAD) {
        dp_ui_draw_pad_chip_raw(fb, fw, fh, ox + L->tab_lb_x, head_mid - 10, "LB", 0u, pal);
        dp_ui_draw_pad_chip_raw(fb, fw, fh, ox + L->tab_rb_x, head_mid - 10, "RB", 0u, pal);
      } else if (ui->input_mode == DP_UI_INPUT_KEYS) {
        (void)dp_ui_draw_keycap(fb, fw, fh, ox + L->tab_lb_x, head_mid - 11, "L", pal, 0);
        (void)dp_ui_draw_keycap(fb, fw, fh, ox + L->tab_rb_x, head_mid - 11, "R", pal, 0);
      }
    }
    int tab_hov = hit_seg_widths(hx, hy, ox + L->tab_seg_x, oy + L->tab_seg_y, L->tab_seg_h, L->tab_widths, 3);
    int tab_prs = (tab_hov >= 0 && ui->mouse_down) ? tab_hov : -1;
    dp_ui_draw_seg_ex(fb, fw, fh, ox + L->tab_seg_x, oy + L->tab_seg_y, L->tab_seg_w, L->tab_seg_h,
                      PAUSE_TAB_LABS, L->tab_widths, 3, top_tab_index(ui->view), tab_hov, -1, tab_prs, -1,
                      L->tab_font, pal);
    if (L->show_cam) {
      int chov = pt_in(hx, hy, ox + L->cam_x, oy + L->cam_y, L->cam_w, L->cam_h);
      int cpress = (chov && ui->mouse_down) ? 2 : 0;
      uint32_t cbg = chov ? pal->hover : pal->paper;
      dp_ui_draw_notched_outer(fb, fw, fh, ox + L->cam_x, oy + L->cam_y + cpress, L->cam_w, L->cam_h,
                               cbg, chov ? pal->sky : pal->line);
      draw_camera_icon(fb, fw, fh, ox + L->cam_x + (L->cam_w - 16) / 2,
                       oy + L->cam_y + cpress + (L->cam_h - 12) / 2, pal->ink, cbg);
    }
  } else {
    if (L->back_w > 0) {
      int bhov = pt_in(hx, hy, ox + L->back_x, oy + L->back_y, L->back_w, L->back_h);
      int bpress = (bhov && ui->mouse_down) ? 2 : 0;
      int bfocus = (ui->keyed && ui->focus >= 0 && ui->focus < L->stop_count &&
                    L->stops[ui->focus].kind == STOP_HEADER_BACK);
      dp_ui_draw_notched_box(fb, fw, fh, ox + L->back_x, oy + L->back_y + bpress, L->back_w, L->back_h,
                             bhov ? pal->hover : pal->paper, pal->line, 2);
      dp_ui_draw_pixel_icon_fit(fb, fw, fh, ox + L->back_x + 10, oy + L->back_y + bpress + 10, 14, 14, DP_ICON_BACK, pal->ink);
      if (bfocus) {
        dp_ui_draw_outline(fb, fw, fh, ox + L->back_x, oy + L->back_y + bpress, L->back_w, L->back_h,
                           DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->focus);
      }
      title_x = ox + L->back_x + L->back_w + DP_TOK_ITEM_GAP;
    }

    const char *title = (ui->view == DP_PAUSE_VIEW_QUIT) ? "Are you sure you want to quit?"
      : (ui->view == DP_PAUSE_VIEW_STOPPED) ? "The game stopped"
      : (ui->view == DP_PAUSE_VIEW_EXTRAS) ? "Extras" : "Settings";
    char ex_head_note[48] = "";
    int ex_head_w = 0;
    if (ui->view == DP_PAUSE_VIEW_EXTRAS && L->w > 500 && L->h > 500) {
      format_extras_summary(ui, ex_head_note, sizeof ex_head_note);
      if (ex_head_note[0]) ex_head_w = dp_font_measure(DP_FONT_13_5, ex_head_note);
    }
    int right_reserve = (ex_head_w > 0) ? (ex_head_w + DP_TOK_SECTION_GAP + L->body_x) : L->body_x;
    int right_limit = ox + sw - right_reserve;
    dp_font_style tstyle = (L->h > 500 && dp_font_measure(DP_FONT_22, title) <= right_limit - title_x)
      ? DP_FONT_22 : DP_FONT_16;
    dp_font_draw_clipped(fb, fw, fh, title_x, oy + dp_font_line_top(tstyle, L->head_h - 2),
                         right_limit - title_x, tstyle, pal->ink, title);

    if (ex_head_w > 0 && right_limit > title_x + 48) {
      dp_font_draw(fb, fw, fh, ox + sw - L->body_x - ex_head_w,
                   oy + dp_font_line_top(DP_FONT_13_5, L->head_h - 2), DP_FONT_13_5, pal->dim, ex_head_note);
    }
  }

  /* Body */
  int draw_scroll = current_draw_scroll(ui, L->max_scroll);
  int body_top = oy + L->head_h;
  int clip_top = body_top;
  int clip_bot = body_top + L->body_h;
  int clip_bot_full = body_top + L->body_h + L->note_h;
  uint32_t navy_ink = DP_TOK_ON_SKY;

  int fade_top_px = (L->max_scroll > 0 && draw_scroll > 0) ? DP_TOK_FADE_TROPHIES_TOP_PX : 0;
  int fade_bot_px = (L->max_scroll > 0 && draw_scroll < L->max_scroll && L->note_h == 0) ? DP_TOK_FADE_TROPHIES_TOP_PX : 0;
  if (fade_top_px > L->body_h / 3) fade_top_px = L->body_h / 3;
  if (fade_bot_px > L->body_h / 3) fade_bot_px = L->body_h / 3;
  if (fade_top_px > 0 || fade_bot_px > 0) {
    dp_ui_fade_capture(&ui->fade_buf, fb, fw, fh, ox, body_top, sw, clip_bot_full - body_top, fade_top_px, fade_bot_px);
  }

  /* the body scrolls between the header and the foot of the sheet and shows under neither, nor over the frame's lines
     past them: what is there is kept before the body is drawn and put back over it after */
  int keep_x0 = clamp_int(ox, 0, fw), keep_x1 = clamp_int(ox + sw, 0, fw);
  int keep_cols = keep_x1 - keep_x0;
  int keep_y0 = clamp_int(oy - 2, 0, fh), keep_y1 = clamp_int(clip_bot, 0, fh);
  int keep_top = clamp_int(clip_top, 0, fh) - keep_y0;
  int keep_bot = clamp_int(oy + sh + 2, 0, fh) - keep_y1;
  if (keep_top < 0) keep_top = 0;
  if (keep_bot < 0) keep_bot = 0;
  int on_canvas = dp_canvas_on(fb);
  uint32_t *kept = (!on_canvas && keep_cols > 0 && keep_top + keep_bot > 0)
    ? (uint32_t *)malloc((size_t)keep_cols * (size_t)(keep_top + keep_bot) * sizeof(uint32_t)) : NULL;
  if (kept) {
    for (int r = 0; r < keep_top; r++) {
      memcpy(kept + (size_t)r * keep_cols, fb + (size_t)(keep_y0 + r) * fw + keep_x0, (size_t)keep_cols * sizeof(uint32_t));
    }
    for (int r = 0; r < keep_bot; r++) {
      memcpy(kept + (size_t)(keep_top + r) * keep_cols, fb + (size_t)(keep_y1 + r) * fw + keep_x0, (size_t)keep_cols * sizeof(uint32_t));
    }
  }
  if (on_canvas) dp_canvas_clip(fb, ox, clip_top, sw, clip_bot - clip_top);

  if (ui->view == DP_PAUSE_VIEW_STOPPED) {
    int wy = body_top + L->warn_y - draw_scroll;
    if (wy + L->warn_h > clip_top && wy < clip_bot) {
      draw_wrapped_warn(fb, fw, fh, ox + L->body_x, wy, L->body_w, pal->ink, ui->stopped_text);
    }
    if (L->pref_grp_h > 0) {
      int pgy = body_top + L->pref_grp_y - draw_scroll;
      if (box_shows(pgy, L->pref_grp_h, clip_top, clip_bot)) {
        dp_ui_draw_notched_box(fb, fw, fh, ox + L->body_x, pgy, L->body_w, L->pref_grp_h, pal->paper, pal->line, 2);
      }
    }
    int ny = body_top + L->extras_lbl_y - draw_scroll;
    if (ny + L->extra_grp_h > clip_top && ny < clip_bot) {
      if (ui->note[0]) {
        dp_font_draw_wrapped(fb, fw, fh, ox + L->body_x + 2, ny, L->body_w - 4,
                             0, 0, DP_FONT_13_5,
                             ui->note_is_error ? pal->err : pal->dim, ui->note);
      } else {
        dp_font_draw_wrapped(fb, fw, fh, ox + L->body_x + 2, ny, L->body_w - 4, 0, 0, DP_FONT_13_5, pal->dim,
                             ui->stopped_promise);
      }
    }
  } else if (ui->view == DP_PAUSE_VIEW_QUIT) {
    int wy = body_top + L->warn_y - draw_scroll;
    if (wy + L->warn_h > clip_top && wy < clip_bot) {
      dp_font_draw_wrapped(fb, fw, fh, ox + L->body_x, wy, L->body_w, 0, 6, DP_FONT_14, pal->ink, QUIT_WARN_TEXT);
    }
  } else if (ui->view == DP_PAUSE_VIEW_EXTRAS) {
    if (L->extra_grp_h > 0) {
      int egy = body_top + L->extra_grp_y - draw_scroll;
      if (box_shows(egy, L->extra_grp_h, clip_top, clip_bot)) {
        dp_ui_draw_notched_box(fb, fw, fh, ox + L->body_x, egy, L->body_w, L->extra_grp_h, pal->paper, pal->line, 2);
      }
    } else {
      int ey = body_top + L->extras_lbl_y - draw_scroll;
      if (ey + dp_font_line_height(DP_FONT_14) > clip_top && ey < clip_bot) {
        dp_font_draw_wrapped(fb, fw, fh, ox + L->body_x, ey, L->body_w, 0, 4, DP_FONT_14, pal->dim,
                             "No extras available for this game.");
      }
    }
  } else if (ui->view == DP_PAUSE_VIEW_STATES) {
    int sub_y = body_top + L->states_sub_y - draw_scroll;
    if (box_shows(sub_y, L->states_sub_h, clip_top, clip_bot)) {
      dp_font_draw_wrapped(fb, fw, fh, ox + L->body_x, sub_y, L->body_w, 0, 4, DP_FONT_12_5, pal->dim,
                           "Quick states stay separate from in-game saves.");
    }
    if (!ui->states_supported) {
      int ey = body_top + L->states_empty_y - draw_scroll;
      if (box_shows(ey, L->states_empty_h, clip_top, clip_bot)) {
        dp_ui_draw_notched_box(fb, fw, fh, ox + L->body_x, ey, L->body_w, L->states_empty_h,
                               pal->paper, pal->line, 2);
        const char *msg = "Quick states aren't available for this game yet";
        int mw = dp_font_measure(DP_FONT_14, msg);
        if (mw <= L->body_w - 32) {
          dp_font_draw(fb, fw, fh, ox + L->body_x + (L->body_w - mw) / 2,
                       ey + dp_font_line_top(DP_FONT_14, L->states_empty_h), DP_FONT_14, pal->dim, msg);
        } else {
          dp_font_draw_wrapped(fb, fw, fh, ox + L->body_x + 16, ey + 20, L->body_w - 32, 0, 4,
                               DP_FONT_14, pal->dim, msg);
        }
      }
    } else {
      for (int slot = 0; slot < DP_PAUSE_STATE_SLOTS; slot++) {
        int cx = ox + L->slot_card_x[slot];
        int cy = body_top + L->slot_card_y[slot] - draw_scroll;
        int cw = L->slot_card_w[slot];
        int ch = L->slot_card_h[slot];
        if (!box_shows(cy, ch, clip_top, clip_bot)) continue;
        uint32_t cborder = (ui->confirm_delete_slot == slot) ? pal->err : pal->line;
        dp_ui_draw_notched_box(fb, fw, fh, cx, cy, cw, ch, pal->paper, cborder, 2);

        const dp_pause_state_slot *st = &ui->state_slots[slot];
        int tx = cx + 12;
        int ty = cy + 12;
        int tw = 104, th = 65;
        if (st->exists && st->thumb_pixels && st->thumb_w > 0 && st->thumb_h > 0) {
          blit_thumb_rgba(ui, slot, fb, fw, fh, tx + 1, ty + 1, tw - 2, th - 2,
                          st->thumb_pixels, st->thumb_w, st->thumb_h, st->thumb_stride);
          dp_ui_draw_line_h(fb, fw, fh, tx, ty, tw, 1, pal->line);
          dp_ui_draw_line_h(fb, fw, fh, tx, ty + th - 1, tw, 1, pal->line);
          dp_ui_draw_line_v(fb, fw, fh, tx, ty, th, 1, pal->line);
          dp_ui_draw_line_v(fb, fw, fh, tx + tw - 1, ty, th, 1, pal->line);
        } else if (st->exists) {
          dp_ui_fill_rect(fb, fw, fh, tx, ty, tw, th, pal->hover);
          dp_ui_draw_line_h(fb, fw, fh, tx, ty, tw, 1, pal->line);
          dp_ui_draw_line_h(fb, fw, fh, tx, ty + th - 1, tw, 1, pal->line);
          dp_ui_draw_line_v(fb, fw, fh, tx, ty, th, 1, pal->line);
          dp_ui_draw_line_v(fb, fw, fh, tx + tw - 1, ty, th, 1, pal->line);
          int sw_s = dp_font_measure(DP_FONT_12_5, "Saved");
          dp_font_draw(fb, fw, fh, tx + (tw - sw_s) / 2, ty + dp_font_line_top(DP_FONT_12_5, th),
                       DP_FONT_12_5, pal->dim, "Saved");
        } else {
          dp_ui_draw_dashed_rect(fb, fw, fh, tx, ty, tw, th, 1, 4, pal->line);
          int ew = dp_font_measure(DP_FONT_12_5, "Empty");
          dp_font_draw(fb, fw, fh, tx + (tw - ew) / 2, ty + dp_font_line_top(DP_FONT_12_5, th),
                       DP_FONT_12_5, pal->dim, "Empty");
        }

        int mx = tx + tw + 12;
        int mw = (cx + cw - 12) - mx;
        if (mw > 24) {
          char sname[24];
          snprintf(sname, sizeof sname, "Slot %d", slot + 1);
          dp_font_draw_clipped(fb, fw, fh, mx, ty + 2, mw, DP_FONT_15, pal->ink, sname);
          if (st->exists) {
            char tbuf[48], bbuf[32];
            format_state_time(st->timestamp_ms, ui->states_now_ms, tbuf, sizeof tbuf);
            format_state_bytes(st->bytes, bbuf, sizeof bbuf);
            dp_font_draw_clipped(fb, fw, fh, mx, ty + 24, mw, DP_FONT_12_5, pal->dim, tbuf);
            if (bbuf[0]) {
              dp_font_draw_clipped(fb, fw, fh, mx, ty + 44, mw, DP_FONT_11_5, pal->faint, bbuf);
            }
          } else {
            dp_font_draw_clipped(fb, fw, fh, mx, ty + 24, mw, DP_FONT_12_5, pal->dim, "No state saved");
          }
        }

        if (ui->confirm_delete_slot == slot) {
          int by = cy + 12 + 65 + 10;
          int del_lbl_w = dp_font_measure(DP_FONT_12_5, "Delete?");
          int cancel_left = cx + cw - 12;
          for (int k = 0; k < L->stop_count; k++) {
            if (L->stops[k].kind == STOP_STATE_DEL_CANCEL && L->stops[k].extra_idx == slot) {
              cancel_left = ox + L->stops[k].x;
              break;
            }
          }
          if (cancel_left - (cx + 12) >= del_lbl_w + 6) {
            dp_font_draw_clipped(fb, fw, fh, cx + 12, by + dp_font_line_top(DP_FONT_12_5, 38),
                                 cancel_left - (cx + 12) - 6, DP_FONT_12_5, pal->err, "Delete?");
          }
        }
      }
    }
  } else if (ui->view == DP_PAUSE_VIEW_DISPLAY) {
    if (L->pref_grp_h > 0) {
      int pgy = body_top + L->pref_grp_y - draw_scroll;
      if (box_shows(pgy, L->pref_grp_h, clip_top, clip_bot)) {
        dp_ui_draw_notched_box(fb, fw, fh, ox + L->right_x, pgy, L->right_w, L->pref_grp_h, pal->paper, pal->line, 2);
      }
    }
  } else {
    if (L->left_grp_h > 0) {
      int lgy = body_top + L->left_grp_y - draw_scroll;
      if (box_shows(lgy, L->left_grp_h, clip_top, clip_bot)) {
        dp_ui_draw_notched_box(fb, fw, fh, ox + L->left_x, lgy, L->left_w, L->left_grp_h, pal->paper, pal->line, 2);
      }
    }
    if (L->pref_grp_h > 0) {
      int pgy = body_top + L->pref_grp_y - draw_scroll;
      if (box_shows(pgy, L->pref_grp_h, clip_top, clip_bot)) {
        dp_ui_draw_notched_box(fb, fw, fh, ox + L->right_x, pgy, L->right_w, L->pref_grp_h, pal->paper, pal->line, 2);
      }
    }
  }

  for (int i = 0; i < L->stop_count; i++) {
    const pause_stop *s = &L->stops[i];
    if (s->kind == STOP_HEADER_BACK) continue;
    int sx = ox + s->x;
    int sy = body_top + s->y - draw_scroll;
    if (!box_shows(sy, s->h, clip_top, clip_bot)) continue;

    int hov = (hx >= ox && hx < ox + sw && hy >= clip_top && hy < clip_bot && pt_in(hx, hy, sx, sy, s->w, s->h));
    int focused = (ui->keyed && ui->focus == i);
    int press_dy = (hov && ui->mouse_down) ? 2 : 0;

    if (s->kind == STOP_RESUME || s->kind == STOP_QUIT_BACK) {
      int py = sy + press_dy;
      uint32_t bg = hov ? pal->act : pal->sky;
      uint32_t ink = hov ? pal->on_act : navy_ink;
      dp_ui_draw_notched_box(fb, fw, fh, sx, py, s->w, s->h, bg, bg, 2);
      const char *lbl = "Back to the game";
      int tw = dp_font_measure(DP_FONT_15, lbl);
      int cx = sx + (s->w - (8 + 12 + tw)) / 2;
      draw_play_triangle(fb, fw, fh, cx, py + (s->h - 14) / 2, ink);
      dp_font_draw(fb, fw, fh, cx + 20, py + dp_font_line_top(DP_FONT_15, s->h), DP_FONT_15, ink, lbl);
    } else if (s->kind == STOP_OPEN_QUIT) {
      int py = sy + press_dy;
      dp_ui_draw_notched_box(fb, fw, fh, sx, py, s->w, s->h, hov ? pal->hover : pal->paper, pal->sky, 2);
      const char *lbl = "Quit the game";
      int tw = dp_font_measure(DP_FONT_15, lbl);
      int cx = sx + (s->w - (18 + 12 + tw)) / 2;
      draw_leave_arrow(fb, fw, fh, cx, py + (s->h - 18) / 2, pal->ink);
      dp_font_draw(fb, fw, fh, cx + 30, py + dp_font_line_top(DP_FONT_15, s->h), DP_FONT_15, pal->ink, lbl);
    } else if (s->kind == STOP_QUIT_CONFIRM) {
      int py = sy + press_dy;
      const char *lbl = "Quit the game";
      int tw = dp_font_measure(DP_FONT_15, lbl);
      int cx = sx + (s->w - (18 + 12 + tw)) / 2;
      if (ui->view == DP_PAUSE_VIEW_QUIT) {
        uint32_t bg = hov ? pause_err_hover(pal, ui->theme_mode) : pal->err;
        uint32_t ink = pal->on_act;
        dp_ui_draw_notched_box(fb, fw, fh, sx, py, s->w, s->h, bg, bg, 2);
        draw_leave_arrow(fb, fw, fh, cx, py + (s->h - 18) / 2, ink);
        dp_font_draw(fb, fw, fh, cx + 30, py + dp_font_line_top(DP_FONT_15, s->h), DP_FONT_15, ink, lbl);
      } else {
        uint32_t bg = hov ? blend_px(pal->paper, pal->err, 36u) : pal->paper;
        dp_ui_draw_notched_box(fb, fw, fh, sx, py, s->w, s->h, bg, pal->err, 2);
        draw_leave_arrow(fb, fw, fh, cx, py + (s->h - 18) / 2, pal->err);
        dp_font_draw(fb, fw, fh, cx + 30, py + dp_font_line_top(DP_FONT_15, s->h), DP_FONT_15, pal->err, lbl);
      }
    } else if (s->kind == STOP_REWIND_GO || (s->kind == STOP_SEND && ui->rewind_count <= 0 && !ui->report_sent)) {
      /* the one thing to do first: going back where the game can, sending the report where it can't */
      int py = sy + press_dy;
      uint32_t bg = hov ? pal->act : pal->sky;
      uint32_t ink = hov ? pal->on_act : navy_ink;
      dp_ui_draw_notched_box(fb, fw, fh, sx, py, s->w, s->h, bg, bg, 2);
      char lbl[64];
      if (s->kind == STOP_REWIND_GO) {
        char span[32];
        dp_pause_ui_span_words(dp_pause_ui_rewind_seconds(ui), span, sizeof span);
        snprintf(lbl, sizeof lbl, "Rewind %s", span);
        int tw = dp_font_measure(DP_FONT_15, lbl);
        int cx = sx + (s->w - (18 + 12 + tw)) / 2;
        draw_rewind_arrows(fb, fw, fh, cx, py + (s->h - 14) / 2, ink);
        dp_font_draw(fb, fw, fh, cx + 30, py + dp_font_line_top(DP_FONT_15, s->h), DP_FONT_15, ink, lbl);
      } else {
        snprintf(lbl, sizeof lbl, "Send report");
        int tw = dp_font_measure(DP_FONT_15, lbl);
        dp_font_draw(fb, fw, fh, sx + (s->w - tw) / 2, py + dp_font_line_top(DP_FONT_15, s->h), DP_FONT_15, ink, lbl);
      }
    } else if (s->kind == STOP_SEND) {
      const char *lbl = ui->report_sent ? "Report sent" : "Send report";
      int live = !ui->report_sent;
      int py = sy + (live ? press_dy : 0);
      dp_ui_draw_notched_box(fb, fw, fh, sx, py, s->w, s->h, (hov && live) ? pal->hover : pal->paper,
                             live ? pal->sky : pal->line, 2);
      int tw = dp_font_measure(DP_FONT_15, lbl);
      dp_font_draw(fb, fw, fh, sx + (s->w - tw) / 2, py + dp_font_line_top(DP_FONT_15, s->h), DP_FONT_15,
                   live ? pal->ink : pal->dim, lbl);
    } else if (s->kind == STOP_REWIND_PICK) {
      if (ui->view == DP_PAUSE_VIEW_SETTINGS) {
        int py = sy + press_dy;
        dp_ui_draw_notched_box(fb, fw, fh, sx, py, s->w, s->h, hov ? pal->hover : pal->paper,
                               hov ? pal->sky : pal->line, 2);
        draw_rewind_arrows(fb, fw, fh, sx + SHEET_ROW_PX + (SHEET_ICON_SLOT - 18) / 2, py + (s->h - 14) / 2, pal->blue);
        int text_x = sx + SHEET_ROW_PX + SHEET_ICON_SLOT + DP_TOK_ITEM_GAP;
        char span[32], ago[48];
        dp_pause_ui_span_words(dp_pause_ui_rewind_seconds(ui), span, sizeof span);
        snprintf(ago, sizeof ago, "%s ago", span);
        if (ui->settings_rewind_count > 1 && L->rew_slider_w > 0) {
          int tx = ox + L->rew_slider_x;
          int ty = body_top + L->rew_slider_y - draw_scroll + press_dy;
          int tw_max = tx - DP_TOK_ITEM_GAP - text_x;
          dp_font_draw_clipped(fb, fw, fh, text_x, py + SHEET_ROW_PY_TWO + dp_font_line_top(DP_FONT_15, 20),
                               tw_max, DP_FONT_15, pal->ink, "Rewind");
          dp_font_draw_clipped(fb, fw, fh, text_x, py + SHEET_ROW_PY_TWO + 24 + dp_font_line_top(DP_FONT_13_5, 16),
                               tw_max, DP_FONT_13_5, pal->dim, ago);
          dp_ui_draw_notched_box(fb, fw, fh, tx, ty, L->rew_slider_w, L->rew_slider_h, pal->line, pal->line, 2);
          int span_w = L->rew_slider_w - 16;
          if (span_w < 1) span_w = 1;
          int last = ui->settings_rewind_count - 1;
          int pick = clamp_int(ui->settings_rewind_pick, 0, last);
          int kx = tx + 2 + (last > 0 ? (pick * span_w + last / 2) / last : 0);
          if (kx > tx + 2) {
            dp_ui_fill_rect(fb, fw, fh, tx + 2, ty + 4, kx - (tx + 2), L->rew_slider_h - 8, pal->blue);
          }
          for (int k = 0; k <= last; k++) {
            int mx = tx + 8 + (last > 0 ? (k * span_w + last / 2) / last : 0);
            dp_ui_fill_rect(fb, fw, fh, mx - 1, ty + 6, 2, 4, k < pick ? pal->on_act : pal->dim);
          }
          int active_rew = ((ui->sliding || ui->mouse_sliding) && ui->active_slider_kind == STOP_REWIND_PICK);
          dp_ui_fill_rect(fb, fw, fh, kx, ty + 2, 12, 12, (hov || active_rew) ? pal->act : pal->blue);
        } else {
          int chev_x = sx + s->w - SHEET_ROW_PX - 6;
          char lbl[64];
          snprintf(lbl, sizeof lbl, "Rewind %s", span);
          dp_font_draw_clipped(fb, fw, fh, text_x, py + dp_font_line_top(DP_FONT_15, s->h),
                               chev_x - text_x - DP_TOK_ITEM_GAP, DP_FONT_15, pal->ink, lbl);
          draw_chevron(fb, fw, fh, chev_x, py + (s->h - 10) / 2, pal->faint);
        }
      } else {
        if (hov) dp_ui_fill_rect(fb, fw, fh, sx, sy, s->w, s->h, pal->hover);
        int tx = ox + L->slider_x;
        int ty = body_top + L->slider_y - draw_scroll;
        char span[32], ago[48];
        dp_pause_ui_span_words(dp_pause_ui_rewind_seconds(ui), span, sizeof span);
        snprintf(ago, sizeof ago, "%s ago", span);
        int tw_max = tx - DP_TOK_ITEM_GAP - (sx + SHEET_ROW_PX);
        dp_font_draw_clipped(fb, fw, fh, sx + SHEET_ROW_PX, sy + SHEET_ROW_PY_TWO + dp_font_line_top(DP_FONT_15, 20),
                             tw_max, DP_FONT_15, pal->ink, "Go back to");
        dp_font_draw_clipped(fb, fw, fh, sx + SHEET_ROW_PX, sy + SHEET_ROW_PY_TWO + 24 + dp_font_line_top(DP_FONT_13_5, 16),
                             tw_max, DP_FONT_13_5, pal->dim, ago);
        dp_ui_draw_notched_box(fb, fw, fh, tx, ty, L->slider_w, L->slider_h, pal->line, pal->line, 2);
        /* filled blue track to the left of knob + tick marks + knob with zero deadzones */
        int span_w = L->slider_w - 16;
        if (span_w < 1) span_w = 1;
        int last = ui->rewind_count - 1;
        int kx = tx + 2 + (last > 0 ? (ui->rewind_pick * span_w + last / 2) / last : 0);
        if (kx > tx + 2) {
          dp_ui_fill_rect(fb, fw, fh, tx + 2, ty + 4, kx - (tx + 2), L->slider_h - 8, pal->blue);
        }
        for (int k = 0; k <= last; k++) {
          int mx = tx + 8 + (last > 0 ? (k * span_w + last / 2) / last : 0);
          dp_ui_fill_rect(fb, fw, fh, mx - 1, ty + 6, 2, 4, k < ui->rewind_pick ? pal->on_act : pal->dim);
        }
        int active_rew = ((ui->sliding || ui->mouse_sliding) && ui->active_slider_kind == STOP_REWIND_PICK);
        dp_ui_fill_rect(fb, fw, fh, kx, ty + 2, 12, 12, (hov || active_rew) ? pal->act : pal->blue);
      }
    } else if (s->kind == STOP_ACHIEVEMENTS) {
      int py = sy + press_dy;
      dp_ui_draw_notched_box(fb, fw, fh, sx, py, s->w, s->h, hov ? pal->hover : pal->paper,
                             hov ? pal->sky : pal->line, 2);
      int trophy_h = DP_UI_TROPHY_H * 3;
      dp_ui_draw_trophy(fb, fw, fh, sx + SHEET_ROW_PX, py + SHEET_ROW_PY, 3, ui->earned_achievements > 0);
      int tx = sx + SHEET_ROW_PX + DP_UI_TROPHY_W * 3 + 14;
      int chev_x = sx + s->w - SHEET_ROW_PX - 6;
      char cnt_buf[32];
      snprintf(cnt_buf, sizeof cnt_buf, "%d / %d", ui->earned_achievements, ui->total_achievements);
      int cw = dp_font_measure(DP_FONT_15, cnt_buf);
      int cnt_x = chev_x - DP_TOK_ITEM_GAP - cw;
      int top_y = py + SHEET_ROW_PY + dp_font_line_top(DP_FONT_15, trophy_h);
      dp_font_draw_clipped(fb, fw, fh, tx, top_y, cnt_x - tx - 8, DP_FONT_15, pal->ink, "Achievements");
      dp_font_draw(fb, fw, fh, cnt_x, top_y, DP_FONT_15, pal->blue, cnt_buf);
      draw_chevron(fb, fw, fh, chev_x, top_y + 1, pal->faint);

      /* Segmented .cells meter at bottom of achievements tile */
      int cx = sx + SHEET_ROW_PX;
      int cy = py + s->h - SHEET_ROW_PY - 8;
      int cw_tot = s->w - SHEET_ROW_PX * 2;
      int segs = ui->total_achievements > 0 ? ui->total_achievements : 1;
      if (segs > 24) segs = 24;
      int earned_segs = (ui->total_achievements > 0)
        ? (ui->earned_achievements * segs + ui->total_achievements - 1) / ui->total_achievements
        : 0;
      if (ui->earned_achievements == 0) earned_segs = 0;
      int gap = 2;
      int seg_w = (cw_tot - gap * (segs - 1)) / segs;
      if (seg_w < 2) {
        segs = cw_tot / 4;
        if (segs < 1) segs = 1;
        seg_w = (cw_tot - gap * (segs - 1)) / segs;
        earned_segs = (ui->total_achievements > 0)
          ? (ui->earned_achievements * segs + ui->total_achievements - 1) / ui->total_achievements
          : 0;
        if (ui->earned_achievements == 0) earned_segs = 0;
      }
      for (int k = 0; k < segs; k++) {
        int seg_x = cx + k * (seg_w + gap);
        int sw_k = (k == segs - 1) ? (cx + cw_tot - seg_x) : seg_w;
        dp_ui_fill_rect(fb, fw, fh, seg_x, cy, sw_k, 8, k < earned_segs ? pal->blue : pal->line);
      }
    } else if (s->kind == STOP_OPEN_EXTRAS) {
      int py = sy + press_dy;
      dp_ui_draw_notched_box(fb, fw, fh, sx, py, s->w, s->h, hov ? pal->hover : pal->paper,
                             hov ? pal->sky : pal->line, 2);
      int igw = 0, igh = 0;
      dp_ui_pixel_icon_size(DP_ICON_EXTRAS, &igw, &igh);
      int iw = igw * 2, ih = igh * 2;
      dp_ui_draw_pixel_icon(fb, fw, fh, sx + SHEET_ROW_PX + (SHEET_ICON_SLOT - iw) / 2,
                            py + (s->h - ih) / 2, 2, DP_ICON_EXTRAS, pal->blue);
      int tx = sx + SHEET_ROW_PX + SHEET_ICON_SLOT + DP_TOK_ITEM_GAP;
      int chev_x = sx + s->w - SHEET_ROW_PX - 6;
      int tw_max = chev_x - tx - DP_TOK_ITEM_GAP;
      dp_font_draw_clipped(fb, fw, fh, tx, py + dp_font_line_top(DP_FONT_15, s->h),
                           tw_max, DP_FONT_15, pal->ink, "Extras");
      draw_chevron(fb, fw, fh, chev_x, py + (s->h - 10) / 2, pal->faint);
    } else if (s->kind == STOP_CONTROLS || s->kind == STOP_VIEWER ||
               s->kind == STOP_REPORT || s->kind == STOP_LAUNCHER_SETTINGS) {
      if (hov) {
        dp_ui_fill_rect(fb, fw, fh, sx, sy, s->w, s->h, pal->hover);
      }
      if (!s->is_last_in_group) {
        dp_ui_fill_rect(fb, fw, fh, sx, sy + s->h, s->w, 2, pal->line);
      }
      const char *lbl = "Controls";
      dp_ui_icon_id icon = DP_ICON_PAD;
      if (s->kind == STOP_VIEWER) {
        lbl = "Asset viewer";
        icon = DP_ICON_SEARCH;
      } else if (s->kind == STOP_REPORT) {
        lbl = "Report a problem";
        icon = DP_ICON_INFO;
      } else if (s->kind == STOP_LAUNCHER_SETTINGS) {
        lbl = "Launcher settings";
        icon = DP_ICON_SETTINGS;
      }
      /* Draw every row icon at crisp 2x integer scale centered in SHEET_ICON_SLOT so wide icons keep their proportions. */
      int igw = 0, igh = 0;
      dp_ui_pixel_icon_size(icon, &igw, &igh);
      int iw = igw * 2, ih = igh * 2;
      dp_ui_draw_pixel_icon(fb, fw, fh, sx + SHEET_ROW_PX + (SHEET_ICON_SLOT - iw) / 2,
                            sy + (s->h - ih) / 2, 2, icon, pal->blue);
      int tx = sx + SHEET_ROW_PX + SHEET_ICON_SLOT + DP_TOK_ITEM_GAP;
      int chev_x = sx + s->w - SHEET_ROW_PX - 6;
      int tw_max = chev_x - tx - DP_TOK_ITEM_GAP;
      dp_font_draw_clipped(fb, fw, fh, tx, sy + dp_font_line_top(DP_FONT_15, s->h),
                           tw_max, DP_FONT_15, pal->ink, lbl);
      draw_chevron(fb, fw, fh, chev_x, sy + (s->h - 10) / 2, pal->faint);
    } else if (s->kind == STOP_EXTRA && s->extra_idx >= 0 && (uint32_t)s->extra_idx < ui->extra_count) {
      const dp_pause_extra_item *ex = &ui->extras[s->extra_idx];
      int usable = ui->extras_implemented && ex->available;
      if (hov && usable) {
        dp_ui_fill_rect(fb, fw, fh, sx, sy, s->w, s->h, pal->hover);
      }
      if (!s->is_last_in_group) {
        dp_ui_fill_rect(fb, fw, fh, sx, sy + s->h, s->w, 2, pal->line);
      }
      int sw_x = sx + s->w - SHEET_ROW_PX - SHEET_SWITCH_W;
      int sw_y = sy + (s->h - SHEET_SWITCH_H) / 2;
      dp_ui_draw_switch_ex(fb, fw, fh, sw_x, sw_y, usable && ex->enabled, hov && usable, !usable,
                           (uint32_t)(0x200u + (uint32_t)s->extra_idx), pal);
      int tw_max = extra_text_w(s->w);
      const char *sub = extra_sub(ui, ex);
      uint32_t name_col = usable ? pal->ink : pal->faint;
      uint32_t sub_col = usable ? pal->dim : pal->faint;
      int name_lines = 1, sub_lines = 1;
      extra_lines(ui, (uint32_t)s->extra_idx, s->w, &name_lines, &sub_lines);
      int ngap = EXTRA_LINE - dp_font_line_height(DP_FONT_15);
      int sgap = EXTRA_LINE - dp_font_line_height(DP_FONT_13_5);
      if (sub) {
        dp_font_draw_wrapped(fb, fw, fh, sx + SHEET_ROW_PX,
                             sy + SHEET_ROW_PY + dp_font_line_top(DP_FONT_15, EXTRA_LINE),
                             tw_max, 0, ngap > 0 ? ngap : 0, DP_FONT_15, name_col, ex->name);
        dp_font_draw_wrapped(fb, fw, fh, sx + SHEET_ROW_PX,
                             sy + SHEET_ROW_PY + name_lines * EXTRA_LINE + 6 + dp_font_line_top(DP_FONT_13_5, EXTRA_LINE),
                             tw_max, 0, sgap > 0 ? sgap : 0, DP_FONT_13_5, sub_col, sub);
      } else if (name_lines == 1) {
        dp_font_draw_clipped(fb, fw, fh, sx + SHEET_ROW_PX, sy + dp_font_line_top(DP_FONT_15, s->h),
                             tw_max, DP_FONT_15, name_col, ex->name);
      } else {
        dp_font_draw_wrapped(fb, fw, fh, sx + SHEET_ROW_PX,
                             sy + SHEET_ROW_PY + dp_font_line_top(DP_FONT_15, EXTRA_LINE),
                             tw_max, 0, ngap > 0 ? ngap : 0, DP_FONT_15, name_col, ex->name);
      }
    } else if (s->kind == STOP_SOUND) {
      if (hov) dp_ui_fill_rect(fb, fw, fh, sx, sy, s->w, s->h, pal->hover);
      if (!s->is_last_in_group) dp_ui_fill_rect(fb, fw, fh, sx, sy + s->h, s->w, 2, pal->line);
      int sw_x = sx + s->w - SHEET_ROW_PX - SHEET_SWITCH_W;
      int sw_y = sy + (s->h - SHEET_SWITCH_H) / 2;
      int kw = dp_ui_hint_width(DP_HINT_SOUND, ui->input_mode);
      if (kw > 0) (void)dp_ui_draw_hint(fb, fw, fh, sw_x - 10 - kw, sy, s->h, DP_HINT_SOUND, ui->input_mode, pal, 0);
      dp_ui_draw_switch_ex(fb, fw, fh, sw_x, sw_y, ui->sound_on, hov, 0, 0x100u, pal);
      int label_limit = sw_x - (kw > 0 ? (kw + 10) : 0) - (sx + SHEET_ROW_PX) - DP_TOK_ITEM_GAP;
      if (L->vol_slider_w > 0) {
        int vtx = ox + L->vol_slider_x;
        int vty = body_top + L->vol_slider_y - draw_scroll;
        int vol = clamp_int(ui->volume_pct, 0, 100);
        char vbuf[16];
        snprintf(vbuf, sizeof vbuf, "%d%%", vol);
        int vpw = dp_font_measure(DP_FONT_13_5, vbuf);
        int vx_pct = vtx - vpw - 8;
        dp_font_draw(fb, fw, fh, vx_pct, sy + dp_font_line_top(DP_FONT_13_5, s->h),
                     DP_FONT_13_5, ui->sound_on ? pal->dim : pal->faint, vbuf);
        dp_ui_draw_notched_box(fb, fw, fh, vtx, vty, L->vol_slider_w, L->vol_slider_h, pal->line, pal->line, 2);
        int span_w = L->vol_slider_w - 16;
        if (span_w < 1) span_w = 1;
        int kx = vtx + 2 + (vol * span_w + 50) / 100;
        uint32_t bar_col = ui->sound_on ? pal->blue : pal->dim;
        int active_vol = ((ui->sliding || ui->mouse_sliding) && ui->active_slider_kind == STOP_SOUND);
        uint32_t knob_col = !ui->sound_on ? pal->dim : ((hov || active_vol) ? pal->act : pal->blue);
        if (kx > vtx + 2) {
          dp_ui_fill_rect(fb, fw, fh, vtx + 2, vty + 4, kx - (vtx + 2), L->vol_slider_h - 8, bar_col);
        }
        dp_ui_fill_rect(fb, fw, fh, kx, vty + 2, 12, 12, knob_col);
        label_limit = vx_pct - (sx + SHEET_ROW_PX) - 8;
      }
      dp_font_draw_clipped(fb, fw, fh, sx + SHEET_ROW_PX, sy + dp_font_line_top(DP_FONT_15, s->h),
                           label_limit, DP_FONT_15, pal->ink, "Sound");
    } else if (s->kind == STOP_RES_SCALE) {
      if (hov) dp_ui_fill_rect(fb, fw, fh, sx, sy, s->w, s->h, pal->hover);
      if (!s->is_last_in_group) dp_ui_fill_rect(fb, fw, fh, sx, sy + s->h, s->w, 2, pal->line);
      const char *slbl = dp_display_scale_label(ui->display_scale);
      char pill[24];
      snprintf(pill, sizeof pill, "< %s >", slbl);
      int pw = dp_font_measure(DP_FONT_13_5, pill);
      int px = sx + s->w - SHEET_ROW_PX - pw;
      dp_font_draw(fb, fw, fh, px, sy + dp_font_line_top(DP_FONT_13_5, s->h), DP_FONT_13_5, pal->blue, pill);

      char rval[32];
      int bw = ui->base_game_w > 0 ? ui->base_game_w : (ui->game_w > 0 ? ui->game_w : 240);
      int bh = ui->base_game_h > 0 ? ui->base_game_h : (ui->game_h > 0 ? ui->game_h : 160);
      if (ui->display_scale == DP_DISPLAY_SCALE_AUTO || ui->display_scale == DP_DISPLAY_SCALE_FIT) {
        float drx = 0.0f, dry = 0.0f, drw = 0.0f, drh = 0.0f;
        int win_w = ui->win.w > 0 ? ui->win.w : L->w;
        int win_h = ui->win.h > 0 ? ui->win.h : L->h;
        dp_display_scale_rect(win_w, win_h, bw, bh, ui->display_scale, ui->integer_scale,
                              ui->win.screen_step, &drx, &dry, &drw, &drh);
        int rw_i = drw > 0.5f ? (int)(drw + 0.5f) : bw;
        int rh_i = drh > 0.5f ? (int)(drh + 0.5f) : bh;
        snprintf(rval, sizeof rval, "%dx%d", rw_i, rh_i);
      } else {
        int mult = (ui->display_scale >= DP_DISPLAY_SCALE_1X && ui->display_scale <= DP_DISPLAY_SCALE_4X)
          ? ui->display_scale : 1;
        snprintf(rval, sizeof rval, "%dx%d", bw * mult, bh * mult);
      }
      int lx = sx + SHEET_ROW_PX;
      int tw_max = px - lx - DP_TOK_ITEM_GAP;
      dp_font_draw_clipped(fb, fw, fh, lx, sy + dp_font_line_top(DP_FONT_15, s->h),
                           tw_max, DP_FONT_15, pal->ink, "Resolution");
      int lbl_w = dp_font_measure(DP_FONT_15, "Resolution");
      int vx = lx + lbl_w + 10;
      int vw_max = px - vx - DP_TOK_ITEM_GAP;
      if (vw_max >= 36) {
        dp_font_draw_clipped(fb, fw, fh, vx, sy + dp_font_line_top(DP_FONT_13_5, s->h),
                             vw_max, DP_FONT_13_5, pal->dim, rval);
      }
    } else if (s->kind == STOP_OPACITY) {
      if (hov) dp_ui_fill_rect(fb, fw, fh, sx, sy, s->w, s->h, pal->hover);
      int tx = ox + L->slider_x;
      int ty = body_top + L->slider_y - draw_scroll;
      char pct_buf[16];
      snprintf(pct_buf, sizeof pct_buf, "%d%%", ui->touch_opacity);
      int pw = dp_font_measure(DP_FONT_13_5, pct_buf);
      dp_font_draw(fb, fw, fh, tx - pw - 10, sy + dp_font_line_top(DP_FONT_13_5, s->h), DP_FONT_13_5, pal->dim, pct_buf);
      int tw_max = tx - pw - 10 - DP_TOK_ITEM_GAP - (sx + SHEET_ROW_PX);
      const char *op_lbl = (tw_max < 140) ? "Opacity" : "Button opacity";
      dp_font_draw_clipped(fb, fw, fh, sx + SHEET_ROW_PX, sy + dp_font_line_top(DP_FONT_15, s->h),
                           tw_max, DP_FONT_15, pal->ink, op_lbl);
      dp_ui_draw_notched_box(fb, fw, fh, tx, ty, L->slider_w, L->slider_h, pal->line, pal->line, 2);
      int span_w = L->slider_w - 16;
      if (span_w < 1) span_w = 1;
      int range = DP_TOUCH_OPACITY_MAX - DP_TOUCH_OPACITY_MIN;
      int kx = tx + 2 + ((ui->touch_opacity - DP_TOUCH_OPACITY_MIN) * span_w + range / 2) / range;
      if (kx > tx + 2) {
        dp_ui_fill_rect(fb, fw, fh, tx + 2, ty + 4, kx - (tx + 2), L->slider_h - 8, pal->blue);
      }
      int active_op = ((ui->sliding || ui->mouse_sliding) && ui->active_slider_kind == STOP_OPACITY);
      dp_ui_fill_rect(fb, fw, fh, kx, ty + 2, 12, 12, (hov || active_op) ? pal->act : pal->blue);
      if (!s->is_last_in_group) dp_ui_fill_rect(fb, fw, fh, sx, sy + s->h, s->w, 2, pal->line);
    } else if (s->kind == STOP_SPEED) {
      dp_ui_draw_notched_box(fb, fw, fh, sx, sy, s->w, s->h, hov ? pal->hover : pal->paper,
                             hov ? pal->sky : pal->line, 2);
      int spx = ox + L->speed_seg_x;
      int spy = body_top + L->speed_seg_y - draw_scroll;
      int tw_max = spx - (sx + 12) - 8;
      dp_font_draw_clipped(fb, fw, fh, sx + 12, sy + dp_font_line_top(DP_FONT_13_5, s->h),
                           tw_max > 24 ? tw_max : 24, DP_FONT_13_5, pal->ink, "Speed");
      int sh = hit_seg_widths(hx, hy, spx, spy, L->speed_seg_h, L->speed_widths, 4);
      int sp = (sh >= 0 && ui->mouse_down) ? sh : -1;
      int act_i = speed_to_index(ui->game_speed);
      dp_ui_draw_seg_ex(fb, fw, fh, spx, spy, L->speed_seg_w, L->speed_seg_h,
                        SPEED_LABS, L->speed_widths, 4, act_i, sh, focused ? act_i : -1, sp, -1,
                        L->speed_font, pal);
    } else if (s->kind == STOP_SCREENSHOT) {
      int py = sy + press_dy;
      uint32_t bg = hov ? pal->hover : pal->paper;
      dp_ui_draw_notched_box(fb, fw, fh, sx, py, s->w, s->h, bg, hov ? pal->sky : pal->line, 2);
      const char *lbl = (s->w >= 210) ? "Take screenshot" : "Screenshot";
      int lw = dp_font_measure(DP_FONT_13_5, lbl);
      int kw = (ui->input_mode == DP_UI_INPUT_KEYS) ? dp_ui_key_width("F12") : 0;
      int show_key = (kw > 0 && 16 + 8 + lw + 8 + kw + 16 <= s->w) ? 1 : 0;
      int tot_w = 16 + 8 + lw + (show_key ? (8 + kw) : 0);
      int cx = sx + (s->w - tot_w) / 2;
      if (cx < sx + 10) cx = sx + 10;
      draw_camera_icon(fb, fw, fh, cx, py + (s->h - 12) / 2, pal->blue, bg);
      dp_font_draw_clipped(fb, fw, fh, cx + 24, py + dp_font_line_top(DP_FONT_13_5, s->h),
                           s->w - (cx + 24 - sx) - 8, DP_FONT_13_5, pal->ink, lbl);
      if (show_key) {
        (void)dp_ui_draw_keycap(fb, fw, fh, cx + 24 + lw + 8, py + (s->h - 22) / 2, "F12", pal, 0);
      }
    } else if (s->kind == STOP_STATE_LOAD || s->kind == STOP_STATE_SAVE ||
               s->kind == STOP_STATE_DELETE || s->kind == STOP_STATE_DEL_CANCEL ||
               s->kind == STOP_STATE_DEL_CONFIRM) {
      int py = sy + press_dy;
      int primary = (s->kind == STOP_STATE_LOAD) ||
                    (s->kind == STOP_STATE_SAVE && s->extra_idx >= 0 &&
                     s->extra_idx < DP_PAUSE_STATE_SLOTS && !ui->state_slots[s->extra_idx].exists);
      uint32_t bg = pal->paper, bd = pal->line, fg = pal->ink;
      const char *lbl = "Save";
      if (s->kind == STOP_STATE_LOAD) {
        lbl = "Load";
      } else if (s->kind == STOP_STATE_DELETE) {
        lbl = "Delete";
      } else if (s->kind == STOP_STATE_DEL_CANCEL) {
        lbl = "Cancel";
      } else if (s->kind == STOP_STATE_DEL_CONFIRM) {
        lbl = "Delete";
      }
      if (s->kind == STOP_STATE_DEL_CONFIRM) {
        bg = hov ? pause_err_hover(pal, ui->theme_mode) : pal->err;
        bd = bg;
        fg = pal->on_act;
      } else if (s->kind == STOP_STATE_DELETE) {
        bg = hov ? blend_px(pal->paper, pal->err, 36u) : pal->paper;
        bd = pal->err;
        fg = pal->err;
      } else if (primary) {
        bg = hov ? pal->sky : pal->act;
        bd = bg;
        fg = hov ? navy_ink : pal->on_act;
      } else {
        bg = hov ? pal->hover : pal->paper;
        bd = hov ? pal->sky : pal->line;
        fg = pal->ink;
      }
      dp_ui_draw_notched_outer(fb, fw, fh, sx, py, s->w, s->h, bg, bd);
      int lw = dp_font_measure(DP_FONT_13_5, lbl);
      int lx = sx + (s->w - lw) / 2;
      if (lx < sx + 4) lx = sx + 4;
      dp_font_draw_clipped(fb, fw, fh, lx, py + dp_font_line_top(DP_FONT_13_5, s->h),
                           s->w - 8, DP_FONT_13_5, fg, lbl);
    } else if (s->kind == STOP_DISPLAY_SCOPE) {
      dp_ui_draw_notched_box(fb, fw, fh, sx, sy, s->w, s->h, hov ? pal->hover : pal->paper,
                             hov ? pal->sky : pal->line, 2);
      int scx = ox + L->scope_seg_x;
      int scy = body_top + L->scope_seg_y - draw_scroll;
      int tw_max = scx - (sx + 12) - 8;
      dp_font_draw_clipped(fb, fw, fh, sx + 12, sy + dp_font_line_top(DP_FONT_13_5, s->h),
                           tw_max > 24 ? tw_max : 24, DP_FONT_13_5, pal->ink, "Applies to");
      int sh = hit_seg_widths(hx, hy, scx, scy, L->scope_seg_h, L->scope_widths, 2);
      int sp = (sh >= 0 && ui->mouse_down) ? sh : -1;
      int act_i = ui->display.is_game_scope ? 1 : 0;
      dp_ui_draw_seg_ex(fb, fw, fh, scx, scy, L->scope_seg_w, L->scope_seg_h,
                        SCOPE_LABS, L->scope_widths, 2, act_i, sh, focused ? act_i : -1, sp, -1,
                        DP_FONT_13_5, pal);
    } else if (s->kind == STOP_DISPLAY_RESET) {
      int py = sy + press_dy;
      dp_ui_draw_notched_box(fb, fw, fh, sx, py, s->w, s->h, hov ? pal->hover : pal->paper,
                             hov ? pal->sky : pal->line, 2);
      const char *rlbl = "Reset to global";
      int rw = dp_font_measure(DP_FONT_12_5, rlbl);
      int rx = sx + (s->w - rw) / 2;
      if (rx < sx + 6) rx = sx + 6;
      dp_font_draw_clipped(fb, fw, fh, rx, py + dp_font_line_top(DP_FONT_12_5, s->h),
                           s->w - 12, DP_FONT_12_5, hov ? pal->ink : pal->blue, rlbl);
    } else if (s->kind == STOP_DISP_ASPECT || s->kind == STOP_DISP_FILTER ||
               s->kind == STOP_DISP_PERF_HUD || s->kind == STOP_DISP_REFRESH_HZ ||
               s->kind == STOP_DISP_TOUCH_MODE || s->kind == STOP_DISP_TOUCH_HAPTICS) {
      if (hov) dp_ui_fill_rect(fb, fw, fh, sx, sy, s->w, s->h, pal->hover);
      if (!s->is_last_in_group) dp_ui_fill_rect(fb, fw, fh, sx, sy + s->h, s->w, 2, pal->line);
      const char *dlbl = "";
      const char *const *dopts = NULL;
      int dcnt = 0, dact = 0;
      disp_seg_info(ui, s->kind, &dlbl, &dopts, &dcnt, &dact);
      int dseg_x = 0, dseg_y = 0, dseg_w = 0, dseg_h = 0, dwids[4] = {0};
      dp_font_style dfont = DP_FONT_13_5;
      disp_seg_geom(s, dlbl, dopts, dcnt, &dseg_x, &dseg_y, &dseg_w, &dseg_h, dwids, &dfont);
      int draw_x = ox + dseg_x;
      int draw_y = body_top + dseg_y - draw_scroll;
      int tw_max = draw_x - (sx + SHEET_ROW_PX) - 10;
      dp_font_draw_clipped(fb, fw, fh, sx + SHEET_ROW_PX, sy + dp_font_line_top(DP_FONT_15, s->h),
                           tw_max > 24 ? tw_max : 24, DP_FONT_15, pal->ink, dlbl);
      int sh = hit_seg_widths(hx, hy, draw_x, draw_y, dseg_h, dwids, dcnt);
      int sp = (sh >= 0 && ui->mouse_down) ? sh : -1;
      dp_ui_draw_seg_ex(fb, fw, fh, draw_x, draw_y, dseg_w, dseg_h,
                        dopts, dwids, dcnt, dact, sh, focused ? dact : -1, sp, -1, dfont, pal);
    } else if (s->kind == STOP_DISP_FULLSCREEN) {
      if (hov) dp_ui_fill_rect(fb, fw, fh, sx, sy, s->w, s->h, pal->hover);
      if (!s->is_last_in_group) dp_ui_fill_rect(fb, fw, fh, sx, sy + s->h, s->w, 2, pal->line);
      int sw_x = sx + s->w - SHEET_ROW_PX - SHEET_SWITCH_W;
      int sw_y = sy + (s->h - SHEET_SWITCH_H) / 2;
      dp_ui_draw_switch_ex(fb, fw, fh, sw_x, sw_y, ui->display.fullscreen, hov, 0, 0x300u, pal);
      int tw_max = sw_x - (sx + SHEET_ROW_PX) - DP_TOK_ITEM_GAP;
      dp_font_draw_clipped(fb, fw, fh, sx + SHEET_ROW_PX, sy + dp_font_line_top(DP_FONT_15, s->h),
                           tw_max > 24 ? tw_max : 24, DP_FONT_15, pal->ink, "Full screen");
    } else if (s->kind == STOP_DISP_EDIT_TOUCH) {
      if (hov) dp_ui_fill_rect(fb, fw, fh, sx, sy, s->w, s->h, pal->hover);
      if (!s->is_last_in_group) dp_ui_fill_rect(fb, fw, fh, sx, sy + s->h, s->w, 2, pal->line);
      int chev_x = sx + s->w - SHEET_ROW_PX - 6;
      int tw_max = chev_x - (sx + SHEET_ROW_PX) - DP_TOK_ITEM_GAP;
      dp_font_draw_clipped(fb, fw, fh, sx + SHEET_ROW_PX, sy + dp_font_line_top(DP_FONT_15, s->h),
                           tw_max > 24 ? tw_max : 24, DP_FONT_15, pal->ink, "Edit touch layout...");
      draw_chevron(fb, fw, fh, chev_x, sy + (s->h - 10) / 2, pal->faint);
    }

    if (focused) {
      int fy_off = (s->kind == STOP_RESUME || s->kind == STOP_QUIT_BACK ||
                    s->kind == STOP_OPEN_QUIT || s->kind == STOP_QUIT_CONFIRM ||
                    s->kind == STOP_REWIND_GO || s->kind == STOP_ACHIEVEMENTS ||
                    s->kind == STOP_OPEN_EXTRAS || s->kind == STOP_SCREENSHOT ||
                    s->kind == STOP_STATE_LOAD || s->kind == STOP_STATE_SAVE ||
                    s->kind == STOP_STATE_DELETE || s->kind == STOP_STATE_DEL_CANCEL ||
                    s->kind == STOP_STATE_DEL_CONFIRM || s->kind == STOP_DISPLAY_RESET ||
                    (s->kind == STOP_REWIND_PICK && ui->view == DP_PAUSE_VIEW_SETTINGS) ||
                    (s->kind == STOP_SEND && !ui->report_sent)) ? press_dy : 0;
      dp_ui_draw_outline(fb, fw, fh, sx, sy + fy_off, s->w, s->h,
                         DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->focus);
    }
  }

  if (fade_top_px > 0 || fade_bot_px > 0) {
    dp_ui_fade_apply(&ui->fade_buf, fb, fw, fh, ox, body_top, sw, clip_bot_full - body_top, fade_top_px, fade_bot_px);
  }

  if (on_canvas) dp_canvas_unclip(fb);
  if (kept) {
    for (int r = 0; r < keep_top; r++) {
      memcpy(fb + (size_t)(keep_y0 + r) * fw + keep_x0, kept + (size_t)r * keep_cols, (size_t)keep_cols * sizeof(uint32_t));
    }
    for (int r = 0; r < keep_bot; r++) {
      memcpy(fb + (size_t)(keep_y1 + r) * fw + keep_x0, kept + (size_t)(keep_top + r) * keep_cols, (size_t)keep_cols * sizeof(uint32_t));
    }
    free(kept);
  }

  if (L->note_h > 0) {
    int ny = oy + sh - L->foot_h - L->note_h;
    if (L->note_cuts) dp_ui_fill_rect(fb, fw, fh, ox, ny, sw, 2, pal->line);
    ny += L->note_cuts ? 2 + dp_font_line_top(DP_FONT_13_5, L->note_h - 2) : 2;
    dp_font_draw_clipped(fb, fw, fh, ox + L->body_x, ny, L->body_w, DP_FONT_13_5,
                         ui->note_is_error ? pal->err : pal->dim, ui->note);
  }

  draw_footer(ui, L, fb, fw, fh, ox, oy, sw, sh, pal);
}

static void draw_sheet_shadow(dp_pause_ui *ui, uint32_t *fb, int w, int h, int sx, int sy, int sw, int sh,
                              int dark, float alpha) {
  if (alpha <= 0.01f) return;
  int pad = 28;
  int off_y = 10;
  int x0 = clamp_int(sx - pad, 0, w - 1);
  int y0 = clamp_int(sy - pad + off_y, 0, h - 1);
  int x1 = clamp_int(sx + sw + pad, 0, w);
  int y1 = clamp_int(sy + sh + pad + off_y, 0, h);
  if (dp_canvas_on(fb)) {
    if (x1 <= x0 || y1 <= y0) return;
    int bw = x1 - x0, bh = y1 - y0;
    if (!ui->shadow_valid || ui->shadow_x != x0 || ui->shadow_y != y0 || ui->shadow_w != bw || ui->shadow_h != bh ||
        ui->shadow_sx != sx || ui->shadow_sy != sy || ui->shadow_sw != sw || ui->shadow_sh != sh ||
        ui->shadow_dark != dark || ui->shadow_alpha != alpha) {
      size_t need = (size_t)bw * (size_t)bh;
      if (need > ui->shadow_cap) {
        uint32_t *grown = (uint32_t *)realloc(ui->shadow_px, need * sizeof(uint32_t));
        if (!grown) return;
        ui->shadow_px = grown;
        ui->shadow_cap = need;
      }
      float max_a = (dark ? 0.50f : 0.32f) * alpha;
      for (int y = 0; y < bh; y++) {
        int gy = y0 + y;
        int dy = 0;
        if (gy < sy + off_y) dy = (sy + off_y) - gy;
        else if (gy >= sy + sh + off_y) dy = gy - (sy + sh + off_y - 1);
        int in_sheet_y = (gy >= sy && gy < sy + sh);
        uint32_t *row = ui->shadow_px + (size_t)y * (size_t)bw;
        for (int x = 0; x < bw; x++) {
          int gx = x0 + x;
          uint32_t a = 0u;
          if (!(in_sheet_y && gx >= sx && gx < sx + sw)) {
            int dx = 0;
            if (gx < sx) dx = sx - gx;
            else if (gx >= sx + sw) dx = gx - (sx + sw - 1);
            int d = dx + dy;
            if (d < pad) {
              float t = 1.0f - (float)d / (float)pad;
              a = (uint32_t)(t * t * max_a * 255.0f);
            }
          }
          row[x] = a ? ((a << 24) | 0x00240A05u) : 0u;
        }
      }
      if (!ui->shadow_key) ui->shadow_key = dp_canvas_key();
      ui->shadow_gen++;
      ui->shadow_valid = 1;
      ui->shadow_x = x0;
      ui->shadow_y = y0;
      ui->shadow_w = bw;
      ui->shadow_h = bh;
      ui->shadow_sx = sx;
      ui->shadow_sy = sy;
      ui->shadow_sw = sw;
      ui->shadow_sh = sh;
      ui->shadow_dark = dark;
      ui->shadow_alpha = alpha;
    }
    const dp_canvas_pic pic = { ui->shadow_key, ui->shadow_gen, 0, ui->shadow_w, ui->shadow_h, ui->shadow_w,
                                ui->shadow_px, NULL };
    (void)dp_canvas_pic_at(fb, w, h, ui->shadow_x, ui->shadow_y, &pic, 0, 0, ui->shadow_w, ui->shadow_h, 0u, 255);
    return;
  }
  float max_a = (dark ? 0.50f : 0.32f) * alpha;
  for (int y = y0; y < y1; y++) {
    int dy = 0;
    if (y < sy + off_y) dy = (sy + off_y) - y;
    else if (y >= sy + sh + off_y) dy = y - (sy + sh + off_y - 1);
    int in_sheet_y = (y >= sy && y < sy + sh);
    uint32_t *row = fb + (size_t)y * (size_t)w;
    for (int x = x0; x < x1; x++) {
      /* Skip only pixels covered by the sheet itself; the vertically offset band below the sheet still receives shadow. */
      if (in_sheet_y && x >= sx && x < sx + sw) continue;
      int dx = 0;
      if (x < sx) dx = sx - x;
      else if (x >= sx + sw) dx = x - (sx + sw - 1);
      int d = dx + dy;
      if (d >= pad) continue;
      float t = 1.0f - (float)d / (float)pad;
      uint32_t a = (uint32_t)(t * t * max_a * 255.0f);
      if (a > 0u) row[x] = blend_px(row[x], 0xFF240A05u, a);
    }
  }
}

static void blit_buf_scaled(
  dp_pause_ui *ui,
  uint32_t *fb,
  int fw,
  int fh,
  const uint32_t *src,
  int sw,
  int sh,
  int pad,
  float dst_cx,
  float dst_cy,
  float scale,
  float alpha
) {
  if (!src || sw <= 0 || sh <= 0 || alpha <= 0.01f) return;
  float dw = (float)sw * scale;
  float dh = (float)sh * scale;
  float rx = dst_cx - dw * 0.5f;
  float ry = dst_cy - dh * 0.5f;
  int x0 = clamp_int((int)rx, 0, fw);
  int y0 = clamp_int((int)ry, 0, fh);
  int x1 = clamp_int((int)(rx + dw + 0.99f), 0, fw);
  int y1 = clamp_int((int)(ry + dh + 0.99f), 0, fh);
  int fast_1to1 = (scale > 0.999f && scale < 1.001f);
  int fast_ix = (int)(rx + 0.5f);
  int fast_iy = (int)(ry + 0.5f);
  if (dp_canvas_on(fb)) {
    int bw = x1 - x0, bh = y1 - y0;
    if (bw <= 0 || bh <= 0) return;
    size_t need = (size_t)bw * (size_t)bh;
    if (need > ui->scaled_cap) {
      uint32_t *grown = (uint32_t *)realloc(ui->scaled_px, need * sizeof(uint32_t));
      if (!grown) return;
      ui->scaled_px = grown;
      ui->scaled_cap = need;
    }
    for (int y = 0; y < bh; y++) {
      int gy = y0 + y;
      int sy = fast_1to1 ? (gy - fast_iy) : (int)(((float)gy - ry) * (float)sh / dh);
      uint32_t *drow = ui->scaled_px + (size_t)y * (size_t)bw;
      if (sy < 0 || sy >= sh) {
        memset(drow, 0, (size_t)bw * sizeof(uint32_t));
        continue;
      }
      const uint32_t *srow = src + (size_t)sy * (size_t)sw;
      for (int x = 0; x < bw; x++) {
        int gx = x0 + x;
        int sx = fast_1to1 ? (gx - fast_ix) : (int)(((float)gx - rx) * (float)sw / dw);
        uint32_t px = 0u;
        if (sx >= 0 && sx < sw) {
          uint32_t sp = srow[sx];
          uint32_t sa = (sp >> 24) & 0xFFu;
          if (sa != 0u) {
            uint32_t a = (uint32_t)((float)sa * alpha + 0.5f);
            if (a > 255u) a = 255u;
            if (a > 0u) px = (a << 24) | (sp & 0x00FFFFFFu);
          }
        }
        drow[x] = px;
      }
    }
    if (!ui->scaled_key) ui->scaled_key = dp_canvas_key();
    ui->scaled_gen++;
    const dp_canvas_pic pic = { ui->scaled_key, ui->scaled_gen, 0, bw, bh, bw, ui->scaled_px, NULL };
    (void)dp_canvas_pic_at(fb, fw, fh, x0, y0, &pic, 0, 0, bw, bh, 0u, 255);
    return;
  }

  for (int y = y0; y < y1; y++) {
    int sy = fast_1to1 ? (y - fast_iy) : (int)(((float)y - ry) * (float)sh / dh);
    if (sy < 0 || sy >= sh) continue;
    const uint32_t *srow = src + (size_t)sy * (size_t)sw;
    uint32_t *drow = fb + (size_t)y * (size_t)fw;
    for (int x = x0; x < x1; x++) {
      int sx = fast_1to1 ? (x - fast_ix) : (int)(((float)x - rx) * (float)sw / dw);
      if (sx < 0 || sx >= sw) continue;
      uint32_t sp = srow[sx];
      uint32_t sa = (sp >> 24) & 0xFFu;
      if (sa == 0u) continue;
      uint32_t a = (uint32_t)((float)sa * alpha + 0.5f);
      if (a > 255u) a = 255u;
      drow[x] = blend_px(drow[x], sp, a);
    }
  }
  (void)pad;
}

/* a view's pixels inside its frame, `inset` from its edges, with the view's (0, 0) at (x0, y0) and scaled about its
   middle, cut to the clip box: the kit pins each view to the sheet's top left, which cuts what is past its edges */
static void blit_buf_clipped(
  dp_pause_ui *ui,
  uint32_t *fb,
  int fw,
  int fh,
  const uint32_t *src,
  int sw,
  int sh,
  int inset,
  float x0,
  float y0,
  float scale,
  float alpha,
  int cx0,
  int cy0,
  int cx1,
  int cy1
) {
  if (!src || sw <= 0 || sh <= 0 || alpha <= 0.01f) return;
  float dw = (float)sw * scale;
  float dh = (float)sh * scale;
  float rx = x0 + ((float)sw - dw) * 0.5f;
  float ry = y0 + ((float)sh - dh) * 0.5f;
  int bx0 = clamp_int((int)rx, 0, fw), by0 = clamp_int((int)ry, 0, fh);
  int bx1 = clamp_int((int)(rx + dw + 0.99f), 0, fw), by1 = clamp_int((int)(ry + dh + 0.99f), 0, fh);
  if (bx0 < cx0) bx0 = cx0;
  if (by0 < cy0) by0 = cy0;
  if (bx1 > cx1) bx1 = cx1;
  if (by1 > cy1) by1 = cy1;
  int one = (scale > 0.999f && scale < 1.001f);
  int ix = (int)(rx + 0.5f), iy = (int)(ry + 0.5f);
  if (dp_canvas_on(fb)) {
    int bw = bx1 - bx0, bh = by1 - by0;
    if (bw <= 0 || bh <= 0) return;
    size_t need = (size_t)bw * (size_t)bh;
    if (need > ui->scaled_cap) {
      uint32_t *grown = (uint32_t *)realloc(ui->scaled_px, need * sizeof(uint32_t));
      if (!grown) return;
      ui->scaled_px = grown;
      ui->scaled_cap = need;
    }
    for (int y = 0; y < bh; y++) {
      int gy = by0 + y;
      int sy = one ? (gy - iy) : (int)(((float)gy - ry) * (float)sh / dh);
      uint32_t *drow = ui->scaled_px + (size_t)y * (size_t)bw;
      if (sy < inset || sy >= sh - inset) {
        memset(drow, 0, (size_t)bw * sizeof(uint32_t));
        continue;
      }
      const uint32_t *srow = src + (size_t)sy * (size_t)sw;
      for (int x = 0; x < bw; x++) {
        int gx = bx0 + x;
        int sx = one ? (gx - ix) : (int)(((float)gx - rx) * (float)sw / dw);
        uint32_t px = 0u;
        if (sx >= inset && sx < sw - inset) {
          uint32_t sp = srow[sx];
          uint32_t sa = (sp >> 24) & 0xFFu;
          if (sa != 0u) {
            uint32_t a = (uint32_t)((float)sa * alpha + 0.5f);
            if (a > 255u) a = 255u;
            if (a > 0u) px = (a << 24) | (sp & 0x00FFFFFFu);
          }
        }
        drow[x] = px;
      }
    }
    if (!ui->scaled_key) ui->scaled_key = dp_canvas_key();
    ui->scaled_gen++;
    const dp_canvas_pic pic = { ui->scaled_key, ui->scaled_gen, 0, bw, bh, bw, ui->scaled_px, NULL };
    (void)dp_canvas_pic_at(fb, fw, fh, bx0, by0, &pic, 0, 0, bw, bh, 0u, 255);
    return;
  }
  for (int y = by0; y < by1; y++) {
    int sy = one ? (y - iy) : (int)(((float)y - ry) * (float)sh / dh);
    if (sy < inset || sy >= sh - inset) continue;
    const uint32_t *srow = src + (size_t)sy * (size_t)sw;
    uint32_t *drow = fb + (size_t)y * (size_t)fw;
    for (int x = bx0; x < bx1; x++) {
      int sx = one ? (x - ix) : (int)(((float)x - rx) * (float)sw / dw);
      if (sx < inset || sx >= sw - inset) continue;
      uint32_t sp = srow[sx];
      uint32_t sa = (sp >> 24) & 0xFFu;
      if (sa == 0u) continue;
      uint32_t a = (uint32_t)((float)sa * alpha + 0.5f);
      if (a > 255u) a = 255u;
      drow[x] = blend_px(drow[x], sp, a);
    }
  }
}

/* the rows that come up one after another, as the kit's `.sheet-rise > *` are: each button, the achievements card,
   each group of rows and the Extras label; on the quit page the warning and its two buttons. In the body's own
   measure, at most `max` */
static int rise_parts(const dp_pause_ui *ui, const pause_layout *L, int *px, int *py, int *pw, int *ph, int max) {
  int n = 0;
#define RISE_PART(X, Y, W, H) do { if (n < max && (W) > 0 && (H) > 0) { px[n] = (X); py[n] = (Y); pw[n] = (W); ph[n] = (H); n++; } } while (0)
  if (ui->view == DP_PAUSE_VIEW_STOPPED) RISE_PART(L->body_x, L->extras_lbl_y, L->body_w, L->extra_grp_h);
  if (ui->view == DP_PAUSE_VIEW_EXTRAS) {
    RISE_PART(L->body_x, L->extra_grp_y, L->body_w, L->extra_grp_h);
  } else if (ui->view == DP_PAUSE_VIEW_STATES) {
    for (int i = 0; i < L->stop_count; i++) {
      if (L->stops[i].kind == STOP_SPEED || L->stops[i].kind == STOP_SCREENSHOT) {
        RISE_PART(L->stops[i].x, L->stops[i].y, L->stops[i].w, L->stops[i].h);
      }
    }
    if (!ui->states_supported) {
      RISE_PART(L->body_x, L->states_empty_y, L->body_w, L->states_empty_h);
    } else {
      for (int s = 0; s < DP_PAUSE_STATE_SLOTS; s++) {
        RISE_PART(L->slot_card_x[s], L->slot_card_y[s], L->slot_card_w[s], L->slot_card_h[s]);
      }
    }
  } else if (ui->view == DP_PAUSE_VIEW_DISPLAY) {
    for (int i = 0; i < L->stop_count; i++) {
      if (L->stops[i].kind == STOP_DISPLAY_SCOPE || L->stops[i].kind == STOP_DISPLAY_RESET) {
        RISE_PART(L->stops[i].x, L->stops[i].y, L->stops[i].w, L->stops[i].h);
      }
    }
    RISE_PART(L->right_x, L->pref_grp_y, L->right_w, L->pref_grp_h);
  } else if (ui->view != DP_PAUSE_VIEW_SETTINGS) {
    RISE_PART(L->body_x, L->warn_y, L->body_w, L->warn_h);
    for (int i = 0; i < L->stop_count; i++) {
      if (L->stops[i].kind != STOP_HEADER_BACK) {
        RISE_PART(L->stops[i].x, L->stops[i].y, L->stops[i].w, L->stops[i].h);
      }
    }
  } else {
    for (int i = 0; i < L->stop_count; i++) {
      int k = L->stops[i].kind;
      if (k == STOP_RESUME || k == STOP_OPEN_QUIT) {
        RISE_PART(L->stops[i].x, L->stops[i].y, L->stops[i].w, L->stops[i].h);
      }
    }
    RISE_PART(L->left_x, L->left_grp_y, L->left_w, L->left_grp_h);
    for (int i = 0; i < L->stop_count; i++) {
      int k = L->stops[i].kind;
      if (k == STOP_ACHIEVEMENTS || k == STOP_OPEN_EXTRAS || k == STOP_REWIND_PICK) {
        RISE_PART(L->stops[i].x, L->stops[i].y, L->stops[i].w, L->stops[i].h);
      }
    }
    RISE_PART(L->right_x, L->pref_grp_y, L->right_w, L->pref_grp_h);
  }
#undef RISE_PART
  return n;
}

/* Brings the rows of the sheet drawn in `buf` (its frame's top left at ox, oy) up one after another: each fades in
   as it rises the last few pixels into place, within the body, from the sheet's paper */
static void rise_rows(dp_pause_ui *ui, const pause_layout *L, uint32_t *buf, int bw, int bh, int ox, int oy,
                      const dp_theme_palette *pal) {
  if (!ui->rows_kind || ui->motion == DP_MOTION_CALM) return;
  int px[ROWS_MAX], py[ROWS_MAX], pw[ROWS_MAX], ph[ROWS_MAX];
  int n = rise_parts(ui, L, px, py, pw, ph, ROWS_MAX);
  uint32_t wait = ui->rows_kind == 1 ? ROWS_OPEN_WAIT : ui->morph_dur / 2u;
  uint32_t step = ui->rows_kind == 1 ? ROWS_OPEN_STEP : ROWS_PAGE_STEP;
  uint32_t dur = ui->rows_kind == 1 ? ROWS_OPEN_MS : ROWS_PAGE_MS;
  double lift = ui->rows_kind == 1 ? 8.0 : 10.0;
  double e[ROWS_MAX];
  int moving = 0;
  for (int i = 0; i < n; i++) {
    uint32_t at = wait + (uint32_t)i * step;
    double t = ui->rows_ms <= at ? 0.0 : (double)(ui->rows_ms - at) / (double)dur;
    e[i] = t >= 1.0 ? 1.0 : ease_row(t);
    if (e[i] < 1.0) moving = 1;
  }
  if (!moving) return;
  uint32_t *full = ensure_buf(&ui->rows_full, &ui->rows_full_cap, bw * bh);
  if (!full) return;
  memcpy(full, buf, (size_t)bw * (size_t)bh * sizeof(uint32_t));
  /* the body, inside the sheet's frame, between its head and its foot */
  int draw_scroll = current_draw_scroll(ui, L->max_scroll);
  int cx0 = clamp_int(ox, 0, bw), cx1 = clamp_int(ox + L->sheet_w, 0, bw);
  int cy0 = clamp_int(oy + L->head_h, 0, bh), cy1 = clamp_int(oy + L->head_h + L->body_h, 0, bh);
  uint32_t paper = pal->paper;
  int rx0[ROWS_MAX], ry0[ROWS_MAX], rx1[ROWS_MAX], ry1[ROWS_MAX];
  for (int i = 0; i < n; i++) {
    /* with the 4 px around it, where its focus ring is drawn */
    rx0[i] = clamp_int(ox + px[i] - 4, cx0, cx1);
    rx1[i] = clamp_int(ox + px[i] + pw[i] + 4, cx0, cx1);
    ry0[i] = clamp_int(oy + L->head_h + py[i] - draw_scroll - 4, cy0, cy1);
    ry1[i] = clamp_int(oy + L->head_h + py[i] + ph[i] - draw_scroll + 4, cy0, cy1);
    if (e[i] >= 1.0) continue;
    for (int y = ry0[i]; y < ry1[i]; y++) {
      uint32_t *row = buf + (size_t)y * (size_t)bw;
      for (int x = rx0[i]; x < rx1[i]; x++) row[x] = paper;
    }
  }
  for (int i = 0; i < n; i++) {
    if (e[i] >= 1.0) continue;
    uint32_t a = (uint32_t)(e[i] * 255.0 + 0.5);
    if (a == 0u) continue;
    int dy = (int)(lift * (1.0 - e[i]) + 0.5);
    for (int y = ry0[i]; y < ry1[i]; y++) {
      int ty = y + dy;
      if (ty < cy0 || ty >= cy1) continue;
      const uint32_t *srow = full + (size_t)y * (size_t)bw;
      uint32_t *drow = buf + (size_t)ty * (size_t)bw;
      for (int x = rx0[i]; x < rx1[i]; x++) {
        if (srow[x] != paper) drow[x] = blend_px(drow[x], srow[x], a);
      }
    }
  }
}

static void start_view_morph(dp_pause_ui *ui, dp_pause_view next_view, int next_focus) {
  /* a notice goes with its page, as the site's does */
  ui->note[0] = '\0';
  pause_layout old_L;
  compute_layout(ui, &old_L);
  int buf_w = old_L.sheet_w + 4;
  int buf_h = old_L.sheet_h + 4;
  if (ui->open_anim == 0 && ui->close_anim == 0 && buf_w > 0 && buf_h > 0) {
    const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);
    uint32_t *old_buf = ensure_buf(&ui->sheet_old, &ui->sheet_old_cap, buf_w * buf_h);
    if (old_buf) {
      memset(old_buf, 0, (size_t)(buf_w * buf_h) * sizeof(uint32_t));
      render_sheet_contents(ui, &old_L, old_buf, buf_w, buf_h, 2, 2, ui->hover_x, ui->hover_y, pal);
      ui->sheet_old_w = buf_w;
      ui->sheet_old_h = buf_h;
      ui->morph_anim = 1;
      ui->morph_ms = 0u;
      ui->morph_dur = (ui->motion == DP_MOTION_CALM) ? 240u : 520u;
      ui->rows_kind = (ui->motion == DP_MOTION_CALM) ? 0 : 2;
      ui->rows_ms = 0u;
    }
  }
  ui->view = next_view;
  ui->focus = next_focus;
  ui->confirm_delete_slot = -1;
  set_scroll_target(ui, 0, 1);
  ui->mouse_sliding = 0;
  ui->sliding = 0;
  emit_sound(ui, next_view == DP_PAUSE_VIEW_SETTINGS ? DP_UI_SND_CLOSE : DP_UI_SND_OPEN);
}

static int activate_stop(dp_pause_ui *ui, const pause_stop *s, int *out_extra_idx) {
  switch (s->kind) {
    case STOP_RESUME: return DP_PAUSE_ACT_RESUME;
    case STOP_OPEN_QUIT:
      ui->return_focus = ui->focus;
      start_view_morph(ui, DP_PAUSE_VIEW_QUIT, 1);
      return DP_PAUSE_ACT_NONE;
    case STOP_OPEN_EXTRAS:
      ui->return_focus = ui->focus;
      start_view_morph(ui, DP_PAUSE_VIEW_EXTRAS, ui->extra_count > 0u ? 1 : 0);
      return DP_PAUSE_ACT_NONE;
    case STOP_HEADER_BACK:
      start_view_morph(ui, DP_PAUSE_VIEW_SETTINGS, ui->return_focus);
      return DP_PAUSE_ACT_NONE;
    case STOP_ACHIEVEMENTS: return DP_PAUSE_ACT_ACHIEVEMENTS;
    case STOP_CONTROLS: return DP_PAUSE_ACT_CONTROLS;
    case STOP_VIEWER: return DP_PAUSE_ACT_VIEWER;
    case STOP_REPORT: return DP_PAUSE_ACT_REPORT;
    case STOP_LAUNCHER_SETTINGS: return DP_PAUSE_ACT_LAUNCHER_SETTINGS;
    case STOP_EXTRA:
      if (ui->motion != DP_MOTION_CALM) ui->switch_anim_ms = 220u;
      if (out_extra_idx) *out_extra_idx = s->extra_idx;
      return DP_PAUSE_ACT_TOGGLE_EXTRA;
    case STOP_SOUND:
      if (ui->motion != DP_MOTION_CALM) ui->switch_anim_ms = 220u;
      return DP_PAUSE_ACT_TOGGLE_SOUND;
    case STOP_RES_SCALE: return DP_PAUSE_ACT_SCALE_NEXT;
    case STOP_QUIT_BACK: return DP_PAUSE_ACT_RESUME;
    case STOP_QUIT_CONFIRM: return DP_PAUSE_ACT_QUIT;
    case STOP_REWIND_PICK:
      return ui->view == DP_PAUSE_VIEW_SETTINGS ? DP_PAUSE_ACT_REWIND : DP_PAUSE_ACT_NONE;
    case STOP_REWIND_GO: return DP_PAUSE_ACT_REWIND;
    case STOP_SEND: return ui->report_sent ? DP_PAUSE_ACT_NONE : DP_PAUSE_ACT_SEND_REPORT;
    case STOP_SPEED: {
      int idx = (speed_to_index(ui->game_speed) + 1) % 4;
      dp_pause_ui_set_speed(ui, SPEED_VALS[idx]);
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_PAUSE_ACT_SPEED;
    }
    case STOP_SCREENSHOT:
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_PAUSE_ACT_SCREENSHOT;
    case STOP_STATE_LOAD:
      if (out_extra_idx) *out_extra_idx = s->extra_idx;
      emit_sound(ui, DP_UI_SND_OPEN);
      return DP_PAUSE_ACT_STATE_LOAD;
    case STOP_STATE_SAVE:
      if (out_extra_idx) *out_extra_idx = s->extra_idx;
      emit_sound(ui, DP_UI_SND_ON);
      return DP_PAUSE_ACT_STATE_SAVE;
    case STOP_STATE_DELETE: {
      ui->confirm_delete_slot = s->extra_idx;
      ui->confirm_delete_choice = 0;
      pause_layout nL;
      compute_layout(ui, &nL);
      for (int k = 0; k < nL.stop_count; k++) {
        if (nL.stops[k].kind == STOP_STATE_DEL_CANCEL && nL.stops[k].extra_idx == s->extra_idx) {
          ui->focus = k;
          break;
        }
      }
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_PAUSE_ACT_NONE;
    }
    case STOP_STATE_DEL_CANCEL: {
      int slot = s->extra_idx;
      ui->confirm_delete_slot = -1;
      pause_layout nL;
      compute_layout(ui, &nL);
      for (int k = 0; k < nL.stop_count; k++) {
        if (nL.stops[k].kind == STOP_STATE_DELETE && nL.stops[k].extra_idx == slot) {
          ui->focus = k;
          break;
        }
      }
      emit_sound(ui, DP_UI_SND_CLOSE);
      return DP_PAUSE_ACT_NONE;
    }
    case STOP_STATE_DEL_CONFIRM:
      ui->confirm_delete_slot = -1;
      if (out_extra_idx) *out_extra_idx = s->extra_idx;
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_PAUSE_ACT_STATE_DELETE;
    case STOP_DISPLAY_SCOPE:
      ui->display.is_game_scope = !ui->display.is_game_scope;
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_PAUSE_ACT_DISPLAY_SCOPE;
    case STOP_DISPLAY_RESET:
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_PAUSE_ACT_DISPLAY_RESET;
    case STOP_DISP_ASPECT:
      ui->display.aspect_mode = (ui->display.aspect_mode + 1) % 3;
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_PAUSE_ACT_ASPECT;
    case STOP_DISP_FILTER:
      ui->display.display_filter = (ui->display.display_filter + 1) % 3;
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_PAUSE_ACT_FILTER;
    case STOP_DISP_FULLSCREEN:
      ui->display.fullscreen = !ui->display.fullscreen;
      if (ui->motion != DP_MOTION_CALM) ui->switch_anim_ms = 220u;
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_PAUSE_ACT_FULLSCREEN;
    case STOP_DISP_PERF_HUD:
      ui->display.perf_hud = (ui->display.perf_hud + 1) % 3;
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_PAUSE_ACT_PERF_HUD;
    case STOP_DISP_REFRESH_HZ:
      ui->display.refresh_hz = (ui->display.refresh_hz + 1) % 3;
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_PAUSE_ACT_REFRESH_HZ;
    case STOP_DISP_TOUCH_MODE:
      ui->display.touch_mode = (ui->display.touch_mode + 1) % 3;
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_PAUSE_ACT_TOUCH_MODE;
    case STOP_DISP_TOUCH_HAPTICS:
      ui->display.touch_haptics = (ui->display.touch_haptics + 1) % 3;
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_PAUSE_ACT_TOUCH_HAPTICS;
    case STOP_DISP_EDIT_TOUCH:
      emit_sound(ui, DP_UI_SND_OPEN);
      return DP_PAUSE_ACT_EDIT_TOUCH_LAYOUT;
    default: return DP_PAUSE_ACT_NONE;
  }
}

static int nearest_in_column(const pause_layout *L, int from_idx, int target_col) {
  const pause_stop *from = &L->stops[from_idx];
  int from_cy = from->y + from->h / 2;
  int best = -1;
  int best_dist = 0x7FFFFFFF;
  for (int i = 0; i < L->stop_count; i++) {
    if (L->stops[i].kind == STOP_HEADER_BACK || L->stops[i].col != target_col) continue;
    int cy = L->stops[i].y + L->stops[i].h / 2;
    int d = cy >= from_cy ? (cy - from_cy) : (from_cy - cy);
    if (d < best_dist) {
      best_dist = d;
      best = i;
    }
  }
  return best;
}

/* The slider of a stop, put where `rel_x` of the sheet is along it. */
static int slide_to(dp_pause_ui *ui, const pause_layout *L, const pause_stop *s, int rel_x) {
  if (s->kind == STOP_SOUND) {
    if (L->vol_slider_w <= 0) return DP_PAUSE_ACT_NONE;
    int span_w = L->vol_slider_w - 16;
    if (span_w < 1) span_w = 1;
    int rx = clamp_int(rel_x - (L->vol_slider_x + 8), 0, span_w);
    int pct = (rx * 100 + span_w / 2) / span_w;
    pct = ((pct + 2) / 5) * 5;
    pct = clamp_int(pct, 0, 100);
    if (pct == ui->volume_pct) return DP_PAUSE_ACT_NONE;
    ui->volume_pct = pct;
    return DP_PAUSE_ACT_VOLUME;
  }
  if (s->kind == STOP_REWIND_PICK) {
    int in_settings = (ui->view == DP_PAUSE_VIEW_SETTINGS);
    int sx = in_settings ? L->rew_slider_x : L->slider_x;
    int sw = in_settings ? L->rew_slider_w : L->slider_w;
    int count = in_settings ? ui->settings_rewind_count : ui->rewind_count;
    int *pick_ptr = in_settings ? &ui->settings_rewind_pick : &ui->rewind_pick;
    int last = count - 1;
    int span_w = sw - 16;
    int rx = rel_x - (sx + 8);
    if (last <= 0 || span_w <= 0) return DP_PAUSE_ACT_NONE;
    int pick = (rx * last + span_w / 2) / span_w;
    pick = clamp_int(rx < 0 ? 0 : pick, 0, last);
    if (pick == *pick_ptr) return DP_PAUSE_ACT_NONE;
    *pick_ptr = pick;
    return DP_PAUSE_ACT_REWIND_PICK;
  }
  int span_w = L->slider_w - 16;
  if (span_w < 1) span_w = 1;
  int rx = clamp_int(rel_x - (L->slider_x + 8), 0, span_w);
  int pct = DP_TOUCH_OPACITY_MIN +
    ((rx * (DP_TOUCH_OPACITY_MAX - DP_TOUCH_OPACITY_MIN) + span_w / 2) / span_w);
  pct = ((pct + 2) / DP_TOUCH_OPACITY_STEP) * DP_TOUCH_OPACITY_STEP;
  pct = dp_touch_clamp_opacity(pct);
  if (pct == ui->touch_opacity) return DP_PAUSE_ACT_NONE;
  ui->touch_opacity = pct;
  return DP_PAUSE_ACT_OPACITY;
}

static int hit_slider_stop(const dp_pause_ui *ui, const pause_layout *L, int rel_x, int rel_y) {
  for (int i = 0; i < L->stop_count; i++) {
    const pause_stop *s = &L->stops[i];
    if (s->kind == STOP_OPACITY && L->slider_w > 0) {
      int hit_x0 = L->slider_x - 16;
      if (hit_x0 < s->x) hit_x0 = s->x;
      int hit_w = (s->x + s->w) - hit_x0;
      if (pt_in(rel_x, rel_y, hit_x0, s->y, hit_w, s->h)) return i;
    } else if (s->kind == STOP_REWIND_PICK) {
      int sx = (ui->view == DP_PAUSE_VIEW_SETTINGS) ? L->rew_slider_x : L->slider_x;
      int sw = (ui->view == DP_PAUSE_VIEW_SETTINGS) ? L->rew_slider_w : L->slider_w;
      if (sw > 0) {
        int hit_x0 = sx - 16;
        if (hit_x0 < s->x) hit_x0 = s->x;
        int hit_w = (s->x + s->w) - hit_x0;
        if (pt_in(rel_x, rel_y, hit_x0, s->y, hit_w, s->h)) return i;
      }
    } else if (s->kind == STOP_SOUND && L->vol_slider_w > 0) {
      int hit_x0 = L->vol_slider_x - 6;
      int hit_x1 = L->vol_slider_x + L->vol_slider_w + 6;
      if (hit_x0 < s->x) hit_x0 = s->x;
      if (hit_x1 > s->x + s->w) hit_x1 = s->x + s->w;
      if (pt_in(rel_x, rel_y, hit_x0, s->y, hit_x1 - hit_x0, s->h)) return i;
    }
  }
  return -1;
}

static int find_stop_by_kind(const pause_layout *L, int kind) {
  for (int i = 0; i < L->stop_count; i++) {
    if (L->stops[i].kind == kind) return i;
  }
  return -1;
}

int dp_pause_ui_slide(dp_pause_ui *ui, int landed, int from_x, int from_y, int x, int *out_action) {
  if (out_action) *out_action = DP_PAUSE_ACT_NONE;
  if (!ui) return 0;
  if (landed) {
    ui->sliding = 0;
    ui->active_slider_kind = 0;
  }
  if ((!landed && !ui->sliding) || ui->close_anim || ui->cover_anim) return 0;
  pause_layout L;
  compute_layout(ui, &L);
  int draw_scroll = current_draw_scroll(ui, L.max_scroll);
  int which = -1;
  if (landed) {
    if (from_y >= L.body_y && from_y < L.body_y + L.body_h) {
      which = hit_slider_stop(ui, &L, from_x - L.sheet_x, from_y - L.body_y + draw_scroll);
    }
    if (which >= 0) {
      ui->sliding = 1;
      ui->active_slider_kind = L.stops[which].kind;
    }
  } else {
    which = find_stop_by_kind(&L, ui->active_slider_kind);
    if (which < 0) {
      ui->sliding = 0;
      ui->active_slider_kind = 0;
    }
  }
  if (!ui->sliding || which < 0) return 0;
  ui->keyed = 0;
  ui->focus = which;
  const int act = slide_to(ui, &L, &L.stops[which], x - L.sheet_x);
  if (out_action) *out_action = act;
  return 1;
}

int dp_pause_ui_step_input(
  dp_pause_ui *ui,
  uint32_t ui_keys,
  int sheet_toggle,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  int *out_extra_idx
) {
  if (out_extra_idx) *out_extra_idx = -1;
  if (!ui) return DP_PAUSE_ACT_NONE;
  if (ui->close_anim || ui->cover_anim) return DP_PAUSE_ACT_NONE;

  int stopped = (ui->view == DP_PAUSE_VIEW_STOPPED);
  if (sheet_toggle) return stopped ? DP_PAUSE_ACT_NONE : DP_PAUSE_ACT_RESUME;

  pause_layout L;
  compute_layout(ui, &L);
  int draw_scroll = current_draw_scroll(ui, L.max_scroll);
  if (ui->focus < 0) ui->focus = 0;
  if (ui->focus >= L.stop_count) ui->focus = L.stop_count > 0 ? L.stop_count - 1 : 0;

  if (!ui->mouse_down) {
    ui->mouse_sliding = 0;
    if (!ui->sliding) ui->active_slider_kind = 0;
  }

  if (mouse_clicked) {
    ui->keyed = 0;
    ui->mouse_sliding = 0;
    ui->active_slider_kind = 0;
    if (!pt_in(mouse_x, mouse_y, L.sheet_x, L.sheet_y, L.sheet_w, L.sheet_h)) {
      return stopped ? DP_PAUSE_ACT_NONE : DP_PAUSE_ACT_RESUME;
    }
    if (L.show_tabs) {
      int hrx = mouse_x - L.sheet_x;
      int hry = mouse_y - L.sheet_y;
      if (L.show_cam && pt_in(hrx, hry, L.cam_x, L.cam_y, L.cam_w, L.cam_h)) {
        emit_sound(ui, DP_UI_SND_TICK);
        return DP_PAUSE_ACT_SCREENSHOT;
      }
      int thit = hit_seg_widths(hrx, hry, L.tab_seg_x, L.tab_seg_y, L.tab_seg_h, L.tab_widths, 3);
      if (thit >= 0) {
        dp_pause_view want = view_for_top_tab(thit);
        if (want != ui->view) {
          int cur_t = top_tab_index(ui->view);
          start_view_morph(ui, want, 0);
          emit_sound(ui, thit > cur_t ? DP_UI_SND_FILTER_NEXT : DP_UI_SND_FILTER_PREV);
        }
        return DP_PAUSE_ACT_NONE;
      }
    }
    if ((ui->view == DP_PAUSE_VIEW_QUIT || ui->view == DP_PAUSE_VIEW_EXTRAS) && L.back_w > 0 &&
        pt_in(mouse_x, mouse_y, L.sheet_x + L.back_x, L.sheet_y + L.back_y, L.back_w, L.back_h)) {
      start_view_morph(ui, DP_PAUSE_VIEW_SETTINGS, ui->return_focus);
      return DP_PAUSE_ACT_NONE;
    }
    if (mouse_x >= L.sheet_x && mouse_x < L.sheet_x + L.sheet_w &&
        mouse_y >= L.body_y && mouse_y < L.body_y + L.body_h) {
      int rel_x = mouse_x - L.sheet_x;
      int rel_y = mouse_y - L.body_y + draw_scroll;
      for (int i = 0; i < L.stop_count; i++) {
        const pause_stop *s = &L.stops[i];
        if (s->kind == STOP_HEADER_BACK) continue;
        if (pt_in(rel_x, rel_y, s->x, s->y, s->w, s->h)) {
          ui->focus = i;
          if (s->kind == STOP_OPACITY) {
            /* the words beside a slider only pick the row */
            if (rel_x < L.slider_x - 16) return DP_PAUSE_ACT_NONE;
            if (ui->mouse_down) {
              ui->mouse_sliding = 1;
              ui->active_slider_kind = STOP_OPACITY;
            }
            return slide_to(ui, &L, s, rel_x);
          }
          if (s->kind == STOP_REWIND_PICK) {
            int sx = (ui->view == DP_PAUSE_VIEW_SETTINGS) ? L.rew_slider_x : L.slider_x;
            int sw = (ui->view == DP_PAUSE_VIEW_SETTINGS) ? L.rew_slider_w : L.slider_w;
            if (sw > 0 && rel_x >= sx - 16) {
              if (ui->mouse_down) {
                ui->mouse_sliding = 1;
                ui->active_slider_kind = STOP_REWIND_PICK;
              }
              return slide_to(ui, &L, s, rel_x);
            }
            return ui->view == DP_PAUSE_VIEW_SETTINGS ? DP_PAUSE_ACT_REWIND : DP_PAUSE_ACT_NONE;
          }
          if (s->kind == STOP_SOUND && L.vol_slider_w > 0 &&
              rel_x >= L.vol_slider_x - 6 && rel_x <= L.vol_slider_x + L.vol_slider_w + 6) {
            if (ui->mouse_down) {
              ui->mouse_sliding = 1;
              ui->active_slider_kind = STOP_SOUND;
            }
            return slide_to(ui, &L, s, rel_x);
          }
          if (s->kind == STOP_RES_SCALE) {
            /* Measure exact "< label >" bounds: left half cycles backward, right half cycles forward */
            const char *slbl = dp_display_scale_label(ui->display_scale);
            char pill[24];
            snprintf(pill, sizeof pill, "< %s >", slbl);
            int pw = dp_font_measure(DP_FONT_13_5, pill);
            int px = s->x + s->w - SHEET_ROW_PX - pw;
            if (rel_x >= px && rel_x < px + pw / 2) {
              return DP_PAUSE_ACT_SCALE_PREV;
            }
            return DP_PAUSE_ACT_SCALE_NEXT;
          }
          if (s->kind == STOP_SPEED) {
            int sh = hit_seg_widths(rel_x, rel_y, L.speed_seg_x, L.speed_seg_y, L.speed_seg_h, L.speed_widths, 4);
            if (sh >= 0 && SPEED_VALS[sh] != ui->game_speed) {
              dp_pause_ui_set_speed(ui, SPEED_VALS[sh]);
              emit_sound(ui, DP_UI_SND_TICK);
              return DP_PAUSE_ACT_SPEED;
            }
            return DP_PAUSE_ACT_NONE;
          }
          if (s->kind == STOP_DISPLAY_SCOPE) {
            int sh = hit_seg_widths(rel_x, rel_y, L.scope_seg_x, L.scope_seg_y, L.scope_seg_h, L.scope_widths, 2);
            if (sh >= 0 && sh != (ui->display.is_game_scope ? 1 : 0)) {
              ui->display.is_game_scope = sh;
              emit_sound(ui, DP_UI_SND_TICK);
              return DP_PAUSE_ACT_DISPLAY_SCOPE;
            }
            return DP_PAUSE_ACT_NONE;
          }
          if (s->kind == STOP_DISP_ASPECT || s->kind == STOP_DISP_FILTER ||
              s->kind == STOP_DISP_PERF_HUD || s->kind == STOP_DISP_REFRESH_HZ ||
              s->kind == STOP_DISP_TOUCH_MODE || s->kind == STOP_DISP_TOUCH_HAPTICS) {
            const char *dlbl = "";
            const char *const *dopts = NULL;
            int dcnt = 0, dact = 0;
            disp_seg_info(ui, s->kind, &dlbl, &dopts, &dcnt, &dact);
            int dseg_x = 0, dseg_y = 0, dseg_w = 0, dseg_h = 0, dwids[4] = {0};
            dp_font_style dfont = DP_FONT_13_5;
            disp_seg_geom(s, dlbl, dopts, dcnt, &dseg_x, &dseg_y, &dseg_w, &dseg_h, dwids, &dfont);
            int sh = hit_seg_widths(rel_x, rel_y, dseg_x, dseg_y, dseg_h, dwids, dcnt);
            if (sh >= 0 && sh != dact) {
              emit_sound(ui, DP_UI_SND_TICK);
              if (s->kind == STOP_DISP_ASPECT) { ui->display.aspect_mode = sh; return DP_PAUSE_ACT_ASPECT; }
              if (s->kind == STOP_DISP_FILTER) { ui->display.display_filter = sh; return DP_PAUSE_ACT_FILTER; }
              if (s->kind == STOP_DISP_PERF_HUD) { ui->display.perf_hud = sh; return DP_PAUSE_ACT_PERF_HUD; }
              if (s->kind == STOP_DISP_REFRESH_HZ) { ui->display.refresh_hz = sh; return DP_PAUSE_ACT_REFRESH_HZ; }
              if (s->kind == STOP_DISP_TOUCH_MODE) { ui->display.touch_mode = sh; return DP_PAUSE_ACT_TOUCH_MODE; }
              if (s->kind == STOP_DISP_TOUCH_HAPTICS) { ui->display.touch_haptics = sh; return DP_PAUSE_ACT_TOUCH_HAPTICS; }
            }
            return DP_PAUSE_ACT_NONE;
          }
          return activate_stop(ui, s, out_extra_idx);
        }
      }
    }
    return DP_PAUSE_ACT_NONE;
  }

  /* Active mouse drag along Sound / Opacity / Rewind slider */
  if (ui->mouse_down && ui->mouse_sliding) {
    int which = find_stop_by_kind(&L, ui->active_slider_kind);
    if (which >= 0) {
      ui->keyed = 0;
      ui->focus = which;
      return slide_to(ui, &L, &L.stops[which], mouse_x - L.sheet_x);
    }
    ui->mouse_sliding = 0;
    ui->active_slider_kind = 0;
  }

  if (ui_keys != 0u) ui->keyed = 1;

  if (ui_keys & DP_UI_BACK) {
    if (ui->view == DP_PAUSE_VIEW_STATES && ui->confirm_delete_slot >= 0) {
      int slot = ui->confirm_delete_slot;
      ui->confirm_delete_slot = -1;
      pause_layout nL;
      compute_layout(ui, &nL);
      for (int k = 0; k < nL.stop_count; k++) {
        if (nL.stops[k].kind == STOP_STATE_DELETE && nL.stops[k].extra_idx == slot) {
          ui->focus = k;
          break;
        }
      }
      emit_sound(ui, DP_UI_SND_CLOSE);
      return DP_PAUSE_ACT_NONE;
    }
    if (ui->view == DP_PAUSE_VIEW_QUIT || ui->view == DP_PAUSE_VIEW_EXTRAS) {
      start_view_morph(ui, DP_PAUSE_VIEW_SETTINGS, ui->return_focus);
      return DP_PAUSE_ACT_NONE;
    }
    return stopped ? DP_PAUSE_ACT_NONE : DP_PAUSE_ACT_RESUME;
  }

  /* LB/RB and [/] switch top-level Pause tabs (Play | States | Display) with smooth morph */
  if (is_top_tab_view(ui->view) &&
      (ui_keys & (DP_UI_TAB_PREV | DP_UI_TAB_NEXT | DP_UI_PAGE_PREV | DP_UI_PAGE_NEXT))) {
    int dir = (ui_keys & (DP_UI_TAB_NEXT | DP_UI_PAGE_NEXT)) ? 1 : -1;
    int next_tab = (top_tab_index(ui->view) + dir + 3) % 3;
    start_view_morph(ui, view_for_top_tab(next_tab), 0);
    emit_sound(ui, dir > 0 ? DP_UI_SND_FILTER_NEXT : DP_UI_SND_FILTER_PREV);
    return DP_PAUSE_ACT_NONE;
  }

  if ((ui_keys & DP_UI_SOUND) && !stopped) {
    if (ui->motion != DP_MOTION_CALM) ui->switch_anim_ms = 220u;
    return DP_PAUSE_ACT_TOGGLE_SOUND;
  }

  if (L.stop_count <= 0) return DP_PAUSE_ACT_NONE;

  if (ui_keys & DP_UI_HOME) {
    if (ui->focus != 0) {
      ui->focus = 0;
      emit_sound(ui, DP_UI_SND_MOVE);
    } else {
      emit_sound(ui, DP_UI_SND_EDGE);
    }
    ensure_focus_visible(ui, &L);
    return DP_PAUSE_ACT_NONE;
  }
  if (ui_keys & DP_UI_END) {
    int last_idx = L.stop_count - 1;
    if (ui->focus != last_idx) {
      ui->focus = last_idx;
      emit_sound(ui, DP_UI_SND_MOVE);
    } else {
      emit_sound(ui, DP_UI_SND_EDGE);
    }
    ensure_focus_visible(ui, &L);
    return DP_PAUSE_ACT_NONE;
  }

  if (ui_keys & DP_UI_UP) {
    int prev = ui->focus;
    ui->focus = (ui->focus - 1 + L.stop_count) % L.stop_count;
    emit_sound(ui, ui->focus != prev ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
    ensure_focus_visible(ui, &L);
    return DP_PAUSE_ACT_NONE;
  }
  if (ui_keys & DP_UI_DOWN) {
    int prev = ui->focus;
    ui->focus = (ui->focus + 1) % L.stop_count;
    emit_sound(ui, ui->focus != prev ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
    ensure_focus_visible(ui, &L);
    return DP_PAUSE_ACT_NONE;
  }

  const pause_stop *cur = &L.stops[ui->focus];
  if ((ui_keys & DP_UI_NEXT_PANE) && L.two_col && cur->kind != STOP_HEADER_BACK) {
    int want_col = (cur->col == COL_LEFT) ? COL_RIGHT : COL_LEFT;
    int nb = nearest_in_column(&L, ui->focus, want_col);
    if (nb >= 0) {
      ui->focus = nb;
      emit_sound(ui, DP_UI_SND_MOVE);
      ensure_focus_visible(ui, &L);
    }
    return DP_PAUSE_ACT_NONE;
  }

  if (ui_keys & (DP_UI_LEFT | DP_UI_RIGHT)) {
    int delta = (ui_keys & DP_UI_LEFT) ? -1 : 1;
    if (cur->kind == STOP_REWIND_PICK || cur->kind == STOP_REWIND_GO) {
      int in_settings = (ui->view == DP_PAUSE_VIEW_SETTINGS);
      int count = in_settings ? ui->settings_rewind_count : ui->rewind_count;
      int *pick_ptr = in_settings ? &ui->settings_rewind_pick : &ui->rewind_pick;
      int next = clamp_int(*pick_ptr + delta, 0, count > 0 ? count - 1 : 0);
      if (next == *pick_ptr) {
        if (in_settings && delta < 0 && L.two_col && cur->col == COL_RIGHT) {
          int nb = nearest_in_column(&L, ui->focus, COL_LEFT);
          if (nb >= 0) {
            ui->focus = nb;
            emit_sound(ui, DP_UI_SND_MOVE);
            ensure_focus_visible(ui, &L);
            return DP_PAUSE_ACT_NONE;
          }
        }
        emit_sound(ui, DP_UI_SND_EDGE);
        return DP_PAUSE_ACT_NONE;
      }
      *pick_ptr = next;
      return DP_PAUSE_ACT_REWIND_PICK;
    }
    if (cur->kind == STOP_SOUND) {
      int next = clamp_int(ui->volume_pct + delta * 5, 0, 100);
      if (next != ui->volume_pct) {
        ui->volume_pct = next;
        return DP_PAUSE_ACT_VOLUME;
      }
      if (delta < 0 && L.two_col && cur->col == COL_RIGHT) {
        int nb = nearest_in_column(&L, ui->focus, COL_LEFT);
        if (nb >= 0) {
          ui->focus = nb;
          emit_sound(ui, DP_UI_SND_MOVE);
          ensure_focus_visible(ui, &L);
          return DP_PAUSE_ACT_NONE;
        }
      }
      emit_sound(ui, DP_UI_SND_EDGE);
      return DP_PAUSE_ACT_NONE;
    }
    if (cur->kind == STOP_OPACITY) {
      int next = dp_touch_clamp_opacity(ui->touch_opacity + delta * DP_TOUCH_OPACITY_STEP);
      if (next != ui->touch_opacity) {
        ui->touch_opacity = next;
        return DP_PAUSE_ACT_OPACITY;
      }
      if (delta < 0 && L.two_col && cur->col == COL_RIGHT) {
        int nb = nearest_in_column(&L, ui->focus, COL_LEFT);
        if (nb >= 0) {
          ui->focus = nb;
          emit_sound(ui, DP_UI_SND_MOVE);
          ensure_focus_visible(ui, &L);
          return DP_PAUSE_ACT_NONE;
        }
      }
      emit_sound(ui, DP_UI_SND_EDGE);
      return DP_PAUSE_ACT_NONE;
    }
    if (cur->kind == STOP_RES_SCALE) {
      return (delta < 0) ? DP_PAUSE_ACT_SCALE_PREV : DP_PAUSE_ACT_SCALE_NEXT;
    }
    if (cur->kind == STOP_SPEED) {
      int idx = speed_to_index(ui->game_speed);
      int next = clamp_int(idx + delta, 0, 3);
      if (next != idx) {
        dp_pause_ui_set_speed(ui, SPEED_VALS[next]);
        emit_sound(ui, DP_UI_SND_TICK);
        return DP_PAUSE_ACT_SPEED;
      }
      emit_sound(ui, DP_UI_SND_EDGE);
      return DP_PAUSE_ACT_NONE;
    }
    if (cur->kind == STOP_DISPLAY_SCOPE) {
      int next = clamp_int((ui->display.is_game_scope ? 1 : 0) + delta, 0, 1);
      if (next != (ui->display.is_game_scope ? 1 : 0)) {
        ui->display.is_game_scope = next;
        emit_sound(ui, DP_UI_SND_TICK);
        return DP_PAUSE_ACT_DISPLAY_SCOPE;
      }
      emit_sound(ui, DP_UI_SND_EDGE);
      return DP_PAUSE_ACT_NONE;
    }
    if (cur->kind == STOP_DISP_ASPECT || cur->kind == STOP_DISP_FILTER ||
        cur->kind == STOP_DISP_PERF_HUD || cur->kind == STOP_DISP_REFRESH_HZ ||
        cur->kind == STOP_DISP_TOUCH_MODE || cur->kind == STOP_DISP_TOUCH_HAPTICS) {
      int *field = &ui->display.aspect_mode;
      int act_id = DP_PAUSE_ACT_ASPECT;
      if (cur->kind == STOP_DISP_FILTER) { field = &ui->display.display_filter; act_id = DP_PAUSE_ACT_FILTER; }
      else if (cur->kind == STOP_DISP_PERF_HUD) { field = &ui->display.perf_hud; act_id = DP_PAUSE_ACT_PERF_HUD; }
      else if (cur->kind == STOP_DISP_REFRESH_HZ) { field = &ui->display.refresh_hz; act_id = DP_PAUSE_ACT_REFRESH_HZ; }
      else if (cur->kind == STOP_DISP_TOUCH_MODE) { field = &ui->display.touch_mode; act_id = DP_PAUSE_ACT_TOUCH_MODE; }
      else if (cur->kind == STOP_DISP_TOUCH_HAPTICS) { field = &ui->display.touch_haptics; act_id = DP_PAUSE_ACT_TOUCH_HAPTICS; }
      int cur_v = clamp_int(*field, 0, 2);
      int next = clamp_int(cur_v + delta, 0, 2);
      if (next != cur_v) {
        *field = next;
        emit_sound(ui, DP_UI_SND_TICK);
        return act_id;
      }
      emit_sound(ui, DP_UI_SND_EDGE);
      return DP_PAUSE_ACT_NONE;
    }
    if (cur->kind == STOP_DISP_FULLSCREEN) {
      int want = delta > 0 ? 1 : 0;
      if (want != (ui->display.fullscreen ? 1 : 0)) {
        ui->display.fullscreen = want;
        if (ui->motion != DP_MOTION_CALM) ui->switch_anim_ms = 220u;
        emit_sound(ui, want ? DP_UI_SND_ON : DP_UI_SND_OFF);
        return DP_PAUSE_ACT_FULLSCREEN;
      }
      emit_sound(ui, DP_UI_SND_EDGE);
      return DP_PAUSE_ACT_NONE;
    }
    if (cur->kind == STOP_STATE_LOAD || cur->kind == STOP_STATE_SAVE ||
        cur->kind == STOP_STATE_DELETE || cur->kind == STOP_STATE_DEL_CANCEL ||
        cur->kind == STOP_STATE_DEL_CONFIRM) {
      int next = ui->focus + delta;
      if (next >= 0 && next < L.stop_count && L.stops[next].row_group == cur->row_group) {
        ui->focus = next;
        emit_sound(ui, DP_UI_SND_MOVE);
        ensure_focus_visible(ui, &L);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
      return DP_PAUSE_ACT_NONE;
    }
    if (L.two_col && cur->kind != STOP_HEADER_BACK) {
      int want_col = (delta > 0) ? COL_RIGHT : COL_LEFT;
      if (cur->col != want_col) {
        int nb = nearest_in_column(&L, ui->focus, want_col);
        if (nb >= 0) {
          ui->focus = nb;
          emit_sound(ui, DP_UI_SND_MOVE);
          ensure_focus_visible(ui, &L);
        }
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    }
    return DP_PAUSE_ACT_NONE;
  }

  if (ui_keys & (DP_UI_ACTIVATE | DP_UI_ZOOM)) {
    if (cur->kind == STOP_OPACITY || (cur->kind == STOP_REWIND_PICK && ui->view == DP_PAUSE_VIEW_STOPPED)) {
      return DP_PAUSE_ACT_NONE;
    }
    return activate_stop(ui, cur, out_extra_idx);
  }

  return DP_PAUSE_ACT_NONE;
}

void dp_pause_ui_render(dp_pause_ui *ui, dp_frame *out_frame) {
  if (!ui || !out_frame) return;
  int w = 0, h = 0;
  uint32_t *fb = pause_fb(ui, &w, &h);
  (void)dp_canvas_begin(fb, w, h);
  const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);

  pause_layout L;
  compute_layout(ui, &L);
  if (ui->focus >= L.stop_count) ui->focus = L.stop_count > 0 ? L.stop_count - 1 : 0;
  /* a window that changed, or a phone that was turned, may leave less to scroll */
  sync_scroll_external(ui);
  if (ui->scroll_top < 0 || ui->scroll_top > L.max_scroll) {
    set_scroll_target(ui, clamp_int(ui->scroll_top, 0, L.max_scroll), 1);
  }

  ensure_backdrop(ui, w, h);

  float bg_mix = 1.0f;
  if (ui->open_anim && ui->open_dur > 0u) {
    double p = (double)ui->open_ms / (double)ui->open_dur;
    bg_mix = (float)ease_css(p);
  } else if (ui->close_anim && ui->close_dur > 0u) {
    double p = (double)ui->close_ms / (double)ui->close_dur;
    bg_mix = (float)(1.0 - ease_in_css(p));
  }
  uint32_t bg_a = (uint32_t)(bg_mix * 255.0f + 0.5f);
  int bg_ok = ui->bg_valid && ui->bg_sharp && ui->bg_blurred && ui->bg_w == w && ui->bg_h == h;
  if (dp_canvas_on(fb)) {
    if (bg_ok) {
      const dp_canvas_pic sharp = { ui->bg_sharp_key, ui->bg_sharp_gen, DP_CANVAS_KEPT, w, h, w, ui->bg_sharp, NULL };
      const dp_canvas_pic blurred = { ui->bg_blurred_key, ui->bg_blurred_gen, DP_CANVAS_KEPT, w, h, w, ui->bg_blurred, NULL };
      if (bg_a >= 255u) {
        (void)dp_canvas_pic_at(fb, w, h, 0, 0, &blurred, 0, 0, w, h, 0u, 255);
      } else if (bg_a == 0u) {
        (void)dp_canvas_pic_at(fb, w, h, 0, 0, &sharp, 0, 0, w, h, 0u, 255);
      } else {
        (void)dp_canvas_pic_at(fb, w, h, 0, 0, &sharp, 0, 0, w, h, 0u, 255);
        (void)dp_canvas_pic_at(fb, w, h, 0, 0, &blurred, 0, 0, w, h, 0u, (int)bg_a);
      }
    } else {
      dp_ui_fill_rect(fb, w, h, 0, 0, w, h, 0xFF000000u);
    }
  } else if (bg_ok) {
    if (bg_a >= 255u) {
      memcpy(fb, ui->bg_blurred, (size_t)(w * h) * sizeof(uint32_t));
    } else if (bg_a == 0u) {
      memcpy(fb, ui->bg_sharp, (size_t)(w * h) * sizeof(uint32_t));
    } else {
      for (int i = 0; i < w * h; i++) {
        fb[i] = blend_px(ui->bg_sharp[i], ui->bg_blurred[i], bg_a);
      }
    }
  } else {
    dp_ui_fill_rect(fb, w, h, 0, 0, w, h, 0xFF000000u);
  }

  int dark = (ui->theme_mode == DP_THEME_MODE_DARK);
  int morph_now = (ui->morph_anim && ui->morph_dur > 0u && ui->sheet_old) ? 1 : 0;
  int open_now = (!morph_now && ui->open_anim && ui->open_dur > 0u) ? 1 : 0;
  int close_now = (!morph_now && !open_now && ui->close_anim && ui->close_dur > 0u) ? 1 : 0;
  int rise_now = (!morph_now && !open_now && !close_now && ui->rows_kind && ui->motion != DP_MOTION_CALM) ? 1 : 0;
  int direct_sheet = (dp_canvas_on(fb) && !morph_now && !open_now && !close_now && !rise_now) ? 1 : 0;
  uint32_t *sbuf = NULL;
  int buf_w = 0, buf_h = 0;
  if (direct_sheet) {
    draw_sheet_shadow(ui, fb, w, h, L.sheet_x, L.sheet_y, L.sheet_w, L.sheet_h, dark, 1.0f);
    render_sheet_contents(ui, &L, fb, w, h, L.sheet_x, L.sheet_y, ui->hover_x, ui->hover_y, pal);
  } else {
    buf_w = L.sheet_w + 4;
    buf_h = L.sheet_h + 4;
    sbuf = ensure_buf(&ui->sheet_buf, &ui->sheet_buf_cap, buf_w * buf_h);
    if (sbuf) {
      memset(sbuf, 0, (size_t)(buf_w * buf_h) * sizeof(uint32_t));
      render_sheet_contents(ui, &L, sbuf, buf_w, buf_h, 2, 2, ui->hover_x, ui->hover_y, pal);
      rise_rows(ui, &L, sbuf, buf_w, buf_h, 2, 2, pal);
    }
  }

  if (!direct_sheet && morph_now && sbuf) {
    /* the sheet grows from one page's size to the other's, each page pinned to its top left and cut by its edges;
       with Calm motion the size changes at once and only the two pages' fades run (sheet.js, go()) */
    int calm = (ui->motion == DP_MOTION_CALM);
    double p = (double)ui->morph_ms / (double)ui->morph_dur;
    double g = calm ? 1.0 : ease_grow(p);
    int old_in_w = ui->sheet_old_w - 4;
    int old_in_h = ui->sheet_old_h - 4;
    int cur_w = (int)((double)old_in_w + (double)(L.sheet_w - old_in_w) * g + 0.5);
    int cur_h = (int)((double)old_in_h + (double)(L.sheet_h - old_in_h) * g + 0.5);
    int cur_x = (w - cur_w) / 2;
    int cur_y = (h - cur_h) / 2;
    draw_sheet_shadow(ui, fb, w, h, cur_x, cur_y, cur_w, cur_h, dark, 1.0f);
    dp_ui_draw_notched_box(fb, w, h, cur_x, cur_y, cur_w, cur_h, pal->paper, pal->line, 2);
    int kx0 = cur_x + 2, ky0 = cur_y + 2, kx1 = cur_x + cur_w - 2, ky1 = cur_y + cur_h - 2;

    if (p < 0.30) {
      double e = ease_in_css(p / 0.30);
      float oa = (float)(1.0 - e);
      float os = calm ? 1.0f : (float)(1.0 - 0.015 * e);
      blit_buf_clipped(ui, fb, w, h, ui->sheet_old, ui->sheet_old_w, ui->sheet_old_h, 4,
                       (float)(cur_x - 2), (float)(cur_y - 2), os, oa, kx0, ky0, kx1, ky1);
    }
    if (p >= 0.45) {
      double r = ease_rise((p - 0.45) / 0.55);
      float dy = calm ? 0.0f : (float)((1.0 - r) * 10.0);
      blit_buf_clipped(ui, fb, w, h, sbuf, buf_w, buf_h, 4,
                       (float)(cur_x - 2), (float)(cur_y - 2) + dy, 1.0f, (float)r, kx0, ky0, kx1, ky1);
    }
  } else if (!direct_sheet && open_now && sbuf) {
    uint32_t rise_dur = (ui->motion == DP_MOTION_CALM) ? 120u : 380u;
    double rp = (double)ui->open_ms / (double)rise_dur;
    if (rp > 1.0) rp = 1.0;
    double r = (ui->motion == DP_MOTION_CALM) ? rp : ease_rise(rp);
    float s_scale = (ui->motion == DP_MOTION_CALM) ? 1.0f : (float)(0.94 + 0.06 * r);
    float s_dy = (ui->motion == DP_MOTION_CALM) ? 0.0f : (float)(14.0 * (1.0 - r));
    float s_alpha = (float)ease_out_css(rp);
    draw_sheet_shadow(ui, fb, w, h, L.sheet_x, (int)((float)L.sheet_y + s_dy), L.sheet_w, L.sheet_h, dark, s_alpha);
    blit_buf_scaled(ui, fb, w, h, sbuf, buf_w, buf_h, 2,
                    (float)L.sheet_x + (float)L.sheet_w * 0.5f,
                    (float)L.sheet_y + (float)L.sheet_h * 0.5f + s_dy,
                    s_scale, s_alpha);
  } else if (!direct_sheet && close_now && sbuf) {
    uint32_t fade_dur = (ui->motion == DP_MOTION_CALM) ? 120u : 180u;
    double fp = (double)ui->close_ms / (double)fade_dur;
    if (fp > 1.0) fp = 1.0;
    float s_alpha = (float)(1.0 - ease_in_css(fp));
    float s_scale = (ui->motion == DP_MOTION_CALM) ? 1.0f : (float)(1.0 - 0.03 * fp);
    if (s_alpha > 0.01f) {
      draw_sheet_shadow(ui, fb, w, h, L.sheet_x, L.sheet_y, L.sheet_w, L.sheet_h, dark, s_alpha);
      blit_buf_scaled(ui, fb, w, h, sbuf, buf_w, buf_h, 2,
                      (float)L.sheet_x + (float)L.sheet_w * 0.5f,
                      (float)L.sheet_y + (float)L.sheet_h * 0.5f,
                      s_scale, s_alpha);
    }
  } else if (!direct_sheet && sbuf) {
    draw_sheet_shadow(ui, fb, w, h, L.sheet_x, L.sheet_y, L.sheet_w, L.sheet_h, dark, 1.0f);
    blit_buf_scaled(ui, fb, w, h, sbuf, buf_w, buf_h, 2,
                    (float)L.sheet_x + (float)L.sheet_w * 0.5f,
                    (float)L.sheet_y + (float)L.sheet_h * 0.5f,
                    1.0f, 1.0f);
  } else if (!direct_sheet) {
    render_sheet_contents(ui, &L, fb, w, h, L.sheet_x, L.sheet_y, ui->hover_x, ui->hover_y, pal);
  }

  /* leaving: the page's colour, with its glow, comes up over everything (.sheet-cover) */
  if (ui->cover_anim && ui->cover_dur > 0u) {
    uint32_t *cover = ensure_buf(&ui->cover_buf, &ui->cover_cap, w * h);
    if (cover) {
      if (ui->cover_w != w || ui->cover_h != h || ui->cover_mode != (int)ui->theme_mode) {
        dp_ui_draw_page_bg(cover, w, h, pal, ui->theme_mode, NULL);
        ui->cover_w = w;
        ui->cover_h = h;
        ui->cover_mode = (int)ui->theme_mode;
        if (!ui->cover_key) ui->cover_key = dp_canvas_key();
        ui->cover_gen++;
      }
      double e = ease_in_out_css((double)ui->cover_ms / (double)ui->cover_dur);
      uint32_t a = (uint32_t)(e * 255.0 + 0.5);
      if (dp_canvas_on(fb)) {
        if (a > 0u && ui->cover_key) {
          const dp_canvas_pic pic = { ui->cover_key, ui->cover_gen, 0, w, h, w, cover, NULL };
          (void)dp_canvas_pic_at(fb, w, h, 0, 0, &pic, 0, 0, w, h, 0u, a >= 255u ? 255 : (int)a);
        }
      } else if (a >= 255u) {
        memcpy(fb, cover, (size_t)w * (size_t)h * sizeof(uint32_t));
      } else if (a > 0u) {
        for (int i = 0; i < w * h; i++) fb[i] = blend_px(fb[i], cover[i], a);
      }
    }
  }

  out_frame->pixels = fb;
  out_frame->width = w;
  out_frame->height = h;
  out_frame->stride_pixels = w;
}

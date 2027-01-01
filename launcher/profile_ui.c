/*
 * Pure-C11 Dreamports Profile and Player screens matching
 * src/components/ProfileCard.astro, src/components/PlayerCard.astro, and
 * src/scripts/profile.ts. Zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "profile_ui.h"
#include "canvas.h"
#include "font.h"
#include "profile.h"
#include "tokens.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PF_WHEEL_STEP 48
#define PF_MAX_LINES 16
#define PF_NAVY_INK DP_TOK_ON_SKY
#define PF_ROW_BTN_H 42
#define PF_INT_VIEW_SUBMIT (-1)
#define PF_INT_SIGNOUT_KEEP (-2)
#define PF_INT_SIGNOUT_CONFIRM (-3)
#define PF_INT_OPEN_SAVES (-4)
#define PF_INT_RESTORE_CANCEL (-5)
#define PF_INT_RESTORE_CONFIRM (-6)
#define PF_SAVE_BTN_H 40

#define VIEW_MENU_FADE_MS DP_TOK_MS_VIEW_MENU_FADE_CARD
#define VIEW_PART_WAIT_MS DP_TOK_MS_VIEW_PART_WAIT
#define VIEW_PART_IN_MS DP_TOK_MS_VIEW_PART_IN
#define VIEW_OPEN_ALL_MS (VIEW_PART_WAIT_MS * 3u + VIEW_PART_IN_MS)
#define VIEW_PART_OUT_MS DP_TOK_MS_VIEW_PART_OUT
#define VIEW_CALM_IN_MS DP_TOK_MS_VIEW_CALM_IN
#define VIEW_CALM_OUT_MS DP_TOK_MS_VIEW_CALM_OUT
/* pf-soft: 0.2 s, ease-out */
#define PF_SOFT_MS 200u

static int pf_pt_in(int x, int y, int bx, int by, int bw, int bh) {
  return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

static uint32_t pf_blend(uint32_t bg, uint32_t fg, uint8_t a) {
  if (a == 0u) return bg;
  if (a == 255u) return fg;
  uint32_t inv = 255u - (uint32_t)a;
  uint32_t r = (((fg & 0xFFu) * a) + ((bg & 0xFFu) * inv)) / 255u;
  uint32_t g = ((((fg >> 8) & 0xFFu) * a) + (((bg >> 8) & 0xFFu) * inv)) / 255u;
  uint32_t b = ((((fg >> 16) & 0xFFu) * a) + (((bg >> 16) & 0xFFu) * inv)) / 255u;
  return 0xFF000000u | (b << 16) | (g << 8) | r;
}

static double pf_bezier(double x1, double y1, double x2, double y2, double x) {
  if (x <= 0.0) return 0.0;
  if (x >= 1.0) return 1.0;
  double lo = 0.0, hi = 1.0, t = x;
  for (int i = 0; i < 14; i++) {
    double u = 1.0 - t;
    double bx = 3.0 * u * u * t * x1 + 3.0 * u * t * t * x2 + t * t * t;
    if (bx < x) lo = t;
    else hi = t;
    t = 0.5 * (lo + hi);
  }
  double u = 1.0 - t;
  return 3.0 * u * u * t * y1 + 3.0 * u * t * t * y2 + t * t * t;
}

static void pf_draw_ext_arrow(uint32_t *fb, int fw, int fh, int x, int y, uint32_t col) {
  dp_ui_fill_rect(fb, fw, fh, x + 2, y, 5, 1, col);
  dp_ui_fill_rect(fb, fw, fh, x + 6, y, 1, 5, col);
  for (int i = 0; i < 7; i++) {
    dp_ui_fill_rect(fb, fw, fh, x + 6 - i, y + i, 1, 1, col);
  }
}

static int pf_wrap(dp_font_style style, const char *s, int max_w, int st[PF_MAX_LINES], int ln[PF_MAX_LINES]) {
  if (!s || !s[0] || max_w <= 20) return 0;
  int n = 0;
  int len = (int)strlen(s);
  int i = 0;
  while (i < len && n < PF_MAX_LINES) {
    while (i < len && s[i] == ' ') i++;
    if (i >= len) break;
    int ls = i;
    int last_ok = i;
    int cur = i;
    char tmp[320];
    while (cur < len) {
      int wend = cur;
      while (wend < len && s[wend] != ' ') wend++;
      int seg_len = wend - ls;
      if (seg_len >= (int)sizeof(tmp)) seg_len = (int)sizeof(tmp) - 1;
      memcpy(tmp, s + ls, (size_t)seg_len);
      tmp[seg_len] = '\0';
      int mw = dp_font_measure(style, tmp);
      if (mw <= max_w || last_ok == ls) {
        last_ok = wend;
        cur = wend;
        while (cur < len && s[cur] == ' ') cur++;
      } else {
        break;
      }
    }
    if (last_ok <= ls) last_ok = len;
    st[n] = ls;
    ln[n] = last_ok - ls;
    n++;
    i = last_ok;
  }
  return n;
}

static int pf_draw_wrapped(
  uint32_t *fb,
  int fw,
  int fh,
  int x,
  int y,
  int max_w,
  int line_h,
  dp_font_style style,
  uint32_t col,
  const char *text
) {
  int st[PF_MAX_LINES], ln[PF_MAX_LINES];
  int n = pf_wrap(style, text, max_w, st, ln);
  if (n < 1) return 0;
  if (fb) {
    char buf[320];
    int top = dp_font_line_top(style, line_h);
    for (int i = 0; i < n; i++) {
      int c = ln[i];
      if (c >= (int)sizeof(buf)) c = (int)sizeof(buf) - 1;
      memcpy(buf, text + st[i], (size_t)c);
      buf[c] = '\0';
      dp_font_draw(fb, fw, fh, x, y + i * line_h + top, style, col, buf);
    }
  }
  return n;
}

static void pf_dims(const dp_profile_ui *ui, int *out_w, int *out_h) {
  *out_w = (ui && ui->vp_w > 0) ? ui->vp_w : DP_PROFILE_UI_WIDTH;
  *out_h = (ui && ui->vp_h > 0) ? ui->vp_h : DP_PROFILE_UI_HEIGHT;
}

static uint32_t *pf_fb(dp_profile_ui *ui, int w, int h) {
  if (w == DP_PROFILE_UI_WIDTH && h == DP_PROFILE_UI_HEIGHT && !ui->dyn_pixels) return ui->pixels;
  int need = w * h;
  if (ui->dyn_cap < need) {
    dp_canvas_close(ui->dyn_pixels);
    uint32_t *p = (uint32_t *)realloc(ui->dyn_pixels, (size_t)need * sizeof(uint32_t));
    if (!p) return ui->pixels;
    ui->dyn_pixels = p;
    ui->dyn_cap = need;
  }
  return ui->dyn_pixels;
}

/* Draws a 2px-bordered notched box whose outer edges sit strictly inside [x, x + w) x [y, y + h). */
static void draw_outer_notched(
  uint32_t *fb,
  int W,
  int H,
  int x,
  int y,
  int w,
  int h,
  uint32_t fill,
  uint32_t border
) {
  if (w <= 4 || h <= 4) return;
  dp_ui_draw_notched_box(fb, W, H, x + 2, y + 2, w - 4, h - 4, fill, border, 2);
}

static int pf_has_custom_server(const dp_profile_view *view) {
  if (!view || !view->server_url || !view->server_url[0]) return 0;
  if (strcmp(view->server_url, DP_PROFILE_DEFAULT_SERVER) == 0) return 0;
  if (strcmp(view->server_url, "dreamports.net") == 0) return 0;
  return 1;
}

static int pf_format_sync_banner(const dp_profile_ui *ui, char *out, size_t out_sz) {
  if (!ui || !out || out_sz == 0u) return 0;
  out[0] = '\0';
  if (ui->sync_status[0]) {
    snprintf(out, out_sz, "%s", ui->sync_status);
    return 1;
  }
  if (ui->sync_session_expired && ui->sync_pending_unlocks > 0u) {
    snprintf(out, out_sz, "Session expired. Sign in again to sync %u pending unlock%s.",
             (unsigned)ui->sync_pending_unlocks, ui->sync_pending_unlocks == 1u ? "" : "s");
    return 1;
  }
  if (ui->sync_session_expired) {
    snprintf(out, out_sz, "Session expired. Sign in again to resume achievement sync.");
    return 1;
  }
  if (ui->sync_pending_unlocks > 0u) {
    snprintf(out, out_sz, "%u offline achievement%s waiting to sync.",
             (unsigned)ui->sync_pending_unlocks, ui->sync_pending_unlocks == 1u ? "" : "s");
    return 1;
  }
  return 0;
}

static int pf_ensure_stops(dp_profile_ui *ui, int need) {
  if (!ui) return 0;
  if (need <= ui->stop_cap) return 1;
  int new_cap = (ui->stop_cap > 0) ? ui->stop_cap : 64;
  while (new_cap < need) new_cap *= 2;
  int *buf = (int *)malloc((size_t)new_cap * 6u * sizeof(int));
  if (!buf) return 0;
  int *na = buf;
  int *ng = buf + new_cap;
  int *nx = buf + new_cap * 2;
  int *ny = buf + new_cap * 3;
  int *nw = buf + new_cap * 4;
  int *nh = buf + new_cap * 5;
  if (ui->stop_count > 0 && ui->stop_act) {
    size_t n = (size_t)ui->stop_count * sizeof(int);
    memcpy(na, ui->stop_act, n);
    memcpy(ng, ui->stop_arg, n);
    memcpy(nx, ui->stop_x, n);
    memcpy(ny, ui->stop_y, n);
    memcpy(nw, ui->stop_w, n);
    memcpy(nh, ui->stop_h, n);
  }
  free(ui->stop_act);
  ui->stop_act = na;
  ui->stop_arg = ng;
  ui->stop_x = nx;
  ui->stop_y = ny;
  ui->stop_w = nw;
  ui->stop_h = nh;
  ui->stop_cap = new_cap;
  return 1;
}

static void pf_add_stop(dp_profile_ui *ui, int act, int arg, int x, int y, int w, int h) {
  if (!ui) return;
  if (!pf_ensure_stops(ui, ui->stop_count + 1)) return;
  int i = ui->stop_count++;
  ui->stop_act[i] = act;
  ui->stop_arg[i] = arg;
  ui->stop_x[i] = x;
  ui->stop_y[i] = y;
  ui->stop_w[i] = w;
  ui->stop_h[i] = h;
}

static void pf_draw_btn(
  uint32_t *cb, int W, int CH,
  int x, int y, int w, int h,
  const char *label, int primary, int hov, int pressed,
  const dp_theme_palette *pal
) {
  int dy = (hov && pressed) ? 2 : 0;
  uint32_t bg = primary ? (hov ? pal->act : pal->sky) : (hov ? pal->hover : pal->paper);
  uint32_t br = primary ? (hov ? pal->act : pal->sky) : (hov ? pal->sky : pal->line);
  uint32_t ink = primary ? (hov ? pal->on_act : PF_NAVY_INK) : pal->ink;
  draw_outer_notched(cb, W, CH, x, y + dy, w, h, bg, br);
  int tw = dp_font_measure(DP_FONT_15, label);
  dp_font_draw(cb, W, CH, x + (w - tw) / 2, y + dy + dp_font_line_top(DP_FONT_15, h), DP_FONT_15, ink, label);
}

static void pf_draw_btn_sm(
  uint32_t *cb, int W, int CH,
  int x, int y, int w, int h,
  const char *label, int primary, int hov, int pressed,
  const dp_theme_palette *pal
) {
  int dy = (hov && pressed) ? 2 : 0;
  uint32_t bg = primary ? (hov ? pal->act : pal->sky) : (hov ? pal->hover : pal->paper);
  uint32_t br = primary ? (hov ? pal->act : pal->sky) : (hov ? pal->blue : pal->line);
  uint32_t ink = primary ? (hov ? pal->on_act : PF_NAVY_INK) : pal->ink;
  draw_outer_notched(cb, W, CH, x, y + dy, w, h, bg, br);
  int tw = dp_font_measure(DP_FONT_13_5, label);
  dp_font_draw(cb, W, CH, x + (w - tw) / 2, y + dy + dp_font_line_top(DP_FONT_13_5, h), DP_FONT_13_5, ink, label);
}

static void pf_draw_btn_danger(
  uint32_t *cb, int W, int CH,
  int x, int y, int w, int h,
  const char *label, int solid, int disabled, int hov, int pressed,
  const dp_theme_palette *pal
) {
  int dy = (!disabled && hov && pressed) ? 2 : 0;
  uint32_t bg, br, ink;
  if (disabled) {
    bg = pal->hover;
    br = pal->line;
    ink = pal->dim;
  } else if (solid) {
    /* Solid destructive confirm button: pal->err fill MUST use pal->on_act ink (WCAG AA >= 6.4:1 Light & Dark). */
    bg = pal->err;
    br = pal->err;
    ink = pal->on_act;
  } else {
    bg = hov ? pal->hover : pal->paper;
    br = pal->err;
    ink = pal->err;
  }
  draw_outer_notched(cb, W, CH, x, y + dy, w, h, bg, br);
  int tw = dp_font_measure(DP_FONT_13_5, label);
  dp_font_draw_clipped(cb, W, CH, x + (w > tw ? (w - tw) / 2 : 6),
                       y + dy + dp_font_line_top(DP_FONT_13_5, h),
                       w - 8, DP_FONT_13_5, ink, label);
}

static uint64_t pf_find_playtime_sec(const dp_profile_ui *ui, const char *game_id) {
  if (!ui || !game_id || !game_id[0] || !ui->playtime_items) return 0u;
  for (uint32_t i = 0u; i < ui->playtime_count; i++) {
    if (strcmp(ui->playtime_items[i].game_id, game_id) == 0) {
      return ui->playtime_items[i].play_time_sec;
    }
  }
  return 0u;
}

static void pf_format_playtime(uint64_t sec, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  out[0] = '\0';
  if (sec == 0u) return;
  if (sec < 60u) {
    snprintf(out, out_sz, "<1m");
  } else if (sec < 3600u) {
    snprintf(out, out_sz, "%llum", (unsigned long long)(sec / 60u));
  } else {
    uint64_t hrs = sec / 3600u;
    uint64_t mins = (sec % 3600u) / 60u;
    if (mins > 0u) {
      snprintf(out, out_sz, "%lluh %llum", (unsigned long long)hrs, (unsigned long long)mins);
    } else {
      snprintf(out, out_sz, "%lluh", (unsigned long long)hrs);
    }
  }
}

static void pf_format_bytes(uint64_t bytes, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  if (bytes < 1024u) {
    snprintf(out, out_sz, "%llu B", (unsigned long long)bytes);
  } else if (bytes < 1024u * 1024u) {
    uint64_t kib = bytes / 1024u;
    if (kib < 10u && (bytes % 1024u) >= 102u) {
      snprintf(out, out_sz, "%.1f KiB", (double)bytes / 1024.0);
    } else {
      snprintf(out, out_sz, "%llu KiB", (unsigned long long)((bytes + 512u) / 1024u));
    }
  } else {
    snprintf(out, out_sz, "%.1f MiB", (double)bytes / (1024.0 * 1024.0));
  }
}

static uint32_t pf_effective_save_count(const dp_profile_ui *ui, const dp_profile_view *view) {
  if (ui && ui->save_item_count > 0u) return ui->save_item_count;
  return view ? view->save_count : 0u;
}

static int pf_in_band(const dp_profile_ui *ui) {
  return ui && ui->hover_y >= ui->last_band_y && ui->hover_y < ui->last_band_y + ui->last_band_h;
}

static int pf_vis_scroll(const dp_profile_ui *ui) {
  int v = ui->scroll_ticked ? (int)floor(ui->scroll_vis + 0.5) : ui->scroll_px;
  if (v < 0) v = 0;
  if (v > ui->max_scroll) v = ui->max_scroll;
  return v;
}

static void pf_sync_scroll_vis(dp_profile_ui *ui) {
  if (ui->scroll_px < 0) ui->scroll_px = 0;
  if (ui->scroll_px > ui->max_scroll) ui->scroll_px = ui->max_scroll;
  if (!ui->scroll_ticked || ui->motion == DP_MOTION_CALM || ui->scroll_px != ui->last_scroll_target) {
    ui->scroll_vis = (double)ui->scroll_px;
    ui->last_scroll_target = ui->scroll_px;
  }
  if (ui->scroll_vis < 0.0) ui->scroll_vis = 0.0;
  if (ui->scroll_vis > (double)ui->max_scroll) ui->scroll_vis = (double)ui->max_scroll;
}

static void pf_set_scroll_target(dp_profile_ui *ui, int target) {
  if (target < 0) target = 0;
  if (target > ui->max_scroll) target = ui->max_scroll;
  ui->scroll_px = target;
  ui->last_scroll_target = target;
  if (!ui->scroll_ticked || ui->motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)target;
  }
}

/* Draws a 14x14 crisp pixel star matching .pf-star in src/scripts/profile.ts */
static void pf_draw_star(uint32_t *cb, int W, int CH, int x, int y, uint32_t col) {
  dp_ui_fill_rect(cb, W, CH, x + 6, y + 0, 2, 4, col);
  dp_ui_fill_rect(cb, W, CH, x + 0, y + 4, 14, 2, col);
  dp_ui_fill_rect(cb, W, CH, x + 2, y + 6, 10, 2, col);
  dp_ui_fill_rect(cb, W, CH, x + 3, y + 8, 8, 2, col);
  dp_ui_fill_rect(cb, W, CH, x + 2, y + 10, 4, 2, col);
  dp_ui_fill_rect(cb, W, CH, x + 8, y + 10, 4, 2, col);
  dp_ui_fill_rect(cb, W, CH, x + 1, y + 12, 3, 2, col);
  dp_ui_fill_rect(cb, W, CH, x + 10, y + 12, 3, 2, col);
}

/* Shared achievement row measurement & text-width helper so measure and draw never diverge. */
typedef struct pf_ach_metrics {
  char day[32];
  int date_w;
  int narrow_stack;
  int text_w;
  int title_lines;
  int desc_lines;
  int h;
} pf_ach_metrics;

static void pf_measure_ach_item(
  int col_w,
  const char *title,
  const char *desc,
  int64_t earned_ms,
  pf_ach_metrics *m
) {
  memset(m, 0, sizeof *m);
  dp_ui_format_date_ms(earned_ms, m->day, sizeof m->day);
  m->date_w = m->day[0] ? dp_font_measure(DP_FONT_13_5, m->day) : 0;
  m->narrow_stack = (col_w <= DP_TOK_BP_NARROW_W) ? 1 : 0;
  m->text_w = m->narrow_stack ? (col_w - 60) : (col_w - 60 - m->date_w - 16);
  if (m->text_w < 80) m->text_w = 80;
  m->title_lines = (title && title[0]) ? pf_draw_wrapped(NULL, 0, 0, 0, 0, m->text_w, 20, DP_FONT_15, 0, title) : 1;
  if (m->title_lines < 1) m->title_lines = 1;
  m->desc_lines = (desc && desc[0]) ? pf_draw_wrapped(NULL, 0, 0, 0, 0, m->text_w, 20, DP_FONT_13_5, 0, desc) : 0;
  int body_h = m->title_lines * 20;
  if (m->desc_lines > 0) body_h += 4 + m->desc_lines * 20;
  if (m->narrow_stack && m->day[0]) body_h += 4 + 20;
  if (body_h < 20) body_h = 20;
  m->h = 12 + body_h + 12;
}

static void pf_draw_ach_item(
  uint32_t *cb, int W, int CH,
  int col_x, int col_w, int item_y, int sy_off,
  const char *title, const char *desc,
  const pf_ach_metrics *m,
  const dp_theme_palette *pal
) {
  dp_ui_fill_rect(cb, W, CH, col_x + 2, item_y - 2 + sy_off, col_w - 4, 2, pal->line);
  pf_draw_star(cb, W, CH, col_x + 18, item_y + sy_off + 15, pal->blue);
  if (!m->narrow_stack && m->day[0]) {
    dp_font_draw(cb, W, CH, col_x + col_w - 18 - m->date_w,
                 item_y + sy_off + 12 + dp_font_line_top(DP_FONT_13_5, 20),
                 DP_FONT_13_5, pal->dim, m->day);
  }
  int ty = item_y + 12;
  pf_draw_wrapped(cb, W, CH, col_x + 42, ty + sy_off, m->text_w, 20, DP_FONT_15, pal->ink, title ? title : "");
  ty += m->title_lines * 20;
  if (m->desc_lines > 0 && desc && desc[0]) {
    ty += 4;
    pf_draw_wrapped(cb, W, CH, col_x + 42, ty + sy_off, m->text_w, 20, DP_FONT_13_5, pal->dim, desc);
    ty += m->desc_lines * 20;
  }
  if (m->narrow_stack && m->day[0]) {
    ty += 4;
    dp_font_draw(cb, W, CH, col_x + 42, ty + sy_off + dp_font_line_top(DP_FONT_13_5, 20),
                 DP_FONT_13_5, pal->dim, m->day);
  }
}

typedef struct pf_row_spec {
  const char *label;
  const char *desc;
  int kind; /* 0 button alt, 1 button primary, 2 switch, 3 lookup input + View submit */
  const char *btn_text;
  int sw_on;
  int act;
} pf_row_spec;

static int pf_box_pass(
  dp_profile_ui *ui,
  uint32_t *cb,
  int W,
  int CH,
  int col_x,
  int col_w,
  int y,
  int sy_off,
  const pf_row_spec *rows,
  int row_count,
  const dp_theme_palette *pal,
  int record_stops
) {
  int vp_w = 0, vp_h = 0;
  pf_dims(ui, &vp_w, &vp_h);
  int pad_x = DP_TOK_ROW_PAD_X;
  int pad_y = (vp_h < 500) ? DP_TOK_ROW_PAD_Y_COMPACT
                           : ((vp_w >= 700 && vp_h <= 820) ? DP_TOK_ROW_PAD_Y_TIGHT : DP_TOK_ROW_PAD_Y);
  int row_y[8], row_h[8];
  enum { PF_ROW_GAP = 18 };
  int view_btn_w = dp_font_measure(DP_FONT_15, "View") + 32;
  int cy = y;
  for (int i = 0; i < row_count && i < 8; i++) {
    if (i > 0) cy += 2; /* 2px divider spacing between rows */
    int ctrl_w = 0;
    if (rows[i].kind == 2) {
      ctrl_w = 40;
    } else if (rows[i].kind == 3) {
      int iw = (col_w < 460) ? 130 : 168;
      ctrl_w = iw + 8 + view_btn_w;
    } else {
      int btn_pad = (col_w < 460) ? 24 : 44;
      ctrl_w = dp_font_measure(DP_FONT_15, rows[i].btn_text) + btn_pad;
    }
    int text_w = col_w - pad_x * 2 - ctrl_w - PF_ROW_GAP;
    if (text_w < 100) text_w = 100;
    int dlines = (rows[i].desc && rows[i].desc[0])
      ? pf_draw_wrapped(NULL, 0, 0, 0, 0, text_w, 20, DP_FONT_13_5, 0, rows[i].desc) : 0;
    int th = 20 + (dlines > 0 ? 4 + dlines * 20 : 0);
    int ch = (rows[i].kind == 2) ? 32 : PF_ROW_BTN_H;
    int body = th > ch ? th : ch;
    row_y[i] = cy;
    row_h[i] = pad_y * 2 + body;
    cy += row_h[i];
  }
  int box_h = cy - y;
  if (cb && pal) {
    dp_ui_draw_notched_box(cb, W, CH, col_x + 2, y + sy_off, col_w - 4, box_h, pal->paper, pal->line, 2);
  }
  int in_band = pf_in_band(ui);
  for (int i = 0; i < row_count && i < 8; i++) {
    if (cb && pal && i > 0) {
      dp_ui_fill_rect(cb, W, CH, col_x + 2, row_y[i] - 2 + sy_off, col_w - 4, 2, pal->line);
    }
    int ctrl_w = 0, ctrl_h = 0, inp_w = 0;
    if (rows[i].kind == 2) {
      ctrl_w = 40;
      ctrl_h = 32;
    } else if (rows[i].kind == 3) {
      inp_w = (col_w < 460) ? 130 : 168;
      ctrl_w = inp_w + 8 + view_btn_w;
      ctrl_h = PF_ROW_BTN_H;
    } else {
      int btn_pad = (col_w < 460) ? 24 : 44;
      ctrl_w = dp_font_measure(DP_FONT_15, rows[i].btn_text) + btn_pad;
      ctrl_h = PF_ROW_BTN_H;
    }
    int cx = col_x + col_w - pad_x - ctrl_w;
    int cy_ctrl = row_y[i] + (row_h[i] - ctrl_h) / 2;
    int text_w = cx - (col_x + pad_x) - PF_ROW_GAP;
    if (text_w < 100) text_w = 100;

    if (record_stops) {
      if (rows[i].kind == 3) {
        pf_add_stop(ui, rows[i].act, 0, cx, cy_ctrl, inp_w, ctrl_h);
        pf_add_stop(ui, PF_INT_VIEW_SUBMIT, 0, cx + inp_w + 8, cy_ctrl, view_btn_w, ctrl_h);
      } else {
        pf_add_stop(ui, rows[i].act, 0, cx, cy_ctrl, ctrl_w, ctrl_h);
      }
    }
    if (cb && pal) {
      int tx = col_x + pad_x;
      int dlines = (rows[i].desc && rows[i].desc[0])
        ? pf_draw_wrapped(NULL, 0, 0, 0, 0, text_w, 20, DP_FONT_13_5, 0, rows[i].desc) : 0;
      int th = 20 + (dlines > 0 ? 4 + dlines * 20 : 0);
      int ty = row_y[i] + (row_h[i] - th) / 2 + sy_off;
      dp_font_draw_clipped(cb, W, CH, tx, ty + dp_font_line_top(DP_FONT_15, 20), text_w, DP_FONT_15, pal->ink, rows[i].label);
      if (dlines > 0) {
        pf_draw_wrapped(cb, W, CH, tx, ty + 24, text_w, 20, DP_FONT_13_5, pal->dim, rows[i].desc);
      }
      int hy_band = in_band ? (ui->hover_y - ui->last_band_y) : -100000;
      if (rows[i].kind == 2) {
        int hov = in_band && pf_pt_in(ui->hover_x, hy_band, cx, cy_ctrl + sy_off, ctrl_w, ctrl_h);
        int sdy = (hov && ui->mouse_down) ? 2 : 0;
        uint32_t wid = 0x50460000u | (uint32_t)(rows[i].act & 0xFFFF);
        dp_ui_draw_switch_ex(cb, W, CH, cx + 2, cy_ctrl + 6 + sy_off + sdy, rows[i].sw_on, hov, 0, wid, pal);
      } else if (rows[i].kind == 3) {
        int ihov = in_band && pf_pt_in(ui->hover_x, hy_band, cx, cy_ctrl + sy_off, inp_w, ctrl_h);
        uint32_t br = ui->lookup_editing ? pal->blue : (ihov ? pal->sky : pal->line);
        draw_outer_notched(cb, W, CH, cx, cy_ctrl + sy_off, inp_w, ctrl_h, pal->hollow, br);
        char shown[80];
        uint32_t col;
        if (ui->player_query[0]) {
          snprintf(shown, sizeof shown, "%s%s", ui->player_query, ui->lookup_editing ? "_" : "");
          col = pal->ink;
        } else {
          snprintf(shown, sizeof shown, "%s", ui->lookup_editing ? "_" : "Player name");
          col = pal->dim;
        }
        dp_font_draw_clipped(cb, W, CH, cx + 10, cy_ctrl + sy_off + dp_font_line_top(DP_FONT_13_5, ctrl_h),
                             inp_w - 20, DP_FONT_13_5, col, shown);
        int vx = cx + inp_w + 8;
        int vhov = in_band && pf_pt_in(ui->hover_x, hy_band, vx, cy_ctrl + sy_off, view_btn_w, ctrl_h);
        pf_draw_btn(cb, W, CH, vx, cy_ctrl + sy_off, view_btn_w, ctrl_h, "View", ui->player_query[0] != '\0',
                    vhov, ui->mouse_down, pal);
      } else {
        int hov = in_band && pf_pt_in(ui->hover_x, hy_band, cx, cy_ctrl + sy_off, ctrl_w, ctrl_h);
        pf_draw_btn(cb, W, CH, cx, cy_ctrl + sy_off, ctrl_w, ctrl_h, rows[i].btn_text, rows[i].kind == 1,
                    hov, ui->mouse_down, pal);
      }
    }
  }
  return box_h;
}

static int pf_own_pass(
  dp_profile_ui *ui,
  const dp_profile_view *view,
  uint32_t *cb,
  int W, int CH,
  int col_x, int col_w,
  int sy_off,
  const dp_theme_palette *pal,
  int record_stops
);

static int pf_saves_pass(
  dp_profile_ui *ui,
  uint32_t *cb,
  int W, int CH,
  int col_x, int col_w,
  int sy_off,
  const dp_theme_palette *pal,
  int record_stops
);

static int pf_title_y(const dp_profile_ui *ui) {
  int vp_w = 0, vp_h = 0;
  pf_dims(ui, &vp_w, &vp_h);
  return (vp_w <= DP_TOK_BP_PHONE_W) ? 22 : 30;
}

static int pf_content_pass(
  dp_profile_ui *ui,
  const dp_profile_view *view,
  const dp_player_view *player,
  uint32_t *cb,
  int W,
  int CH,
  int col_x,
  int col_w,
  int sy_off,
  const dp_theme_palette *pal,
  int record_stops
) {
  if (record_stops) ui->stop_count = 0;
  int cy = pf_title_y(ui);
  int in_band = pf_in_band(ui);
  int hy_band = in_band ? (ui->hover_y - ui->last_band_y) : -100000;

  if (ui->subview == DP_PROFILE_VIEW_SAVES) {
    return pf_saves_pass(ui, cb, W, CH, col_x, col_w, sy_off, pal, record_stops);
  }

  if (ui->is_player || ui->subview == DP_PROFILE_VIEW_PLAYER) {
    /* Public PlayerCard.astro view */
    const char *title = (player && player->name[0]) ? player->name : "Player";
    ui->title_top = cy;
    ui->title_bot = cy + 32;
    if (cb && pal) {
      dp_font_draw(cb, W, CH, col_x, cy + sy_off + dp_font_line_top(DP_FONT_24, 32), DP_FONT_24, pal->ink, title);
    }
    cy += 32 + 12;

    if (player && player->status[0]) {
      int n = pf_draw_wrapped(cb, W, CH, col_x, cy + sy_off, col_w, 22, DP_FONT_14,
                              pal ? (player->status_is_error ? pal->err : pal->dim) : 0u, player->status);
      cy += (n > 0 ? n : 1) * 22 + 10;
    }
    if (player && player->since[0]) {
      if (cb && pal) {
        dp_font_draw(cb, W, CH, col_x, cy + sy_off + dp_font_line_top(DP_FONT_13_5, 20), DP_FONT_13_5, pal->dim, player->since);
      }
      cy += 24;
    }

    if (player && player->game_count > 0u) {
      for (uint32_t gi = 0u; gi < player->game_count && gi < DP_PLAYER_MAX_GAMES; gi++) {
        const dp_player_game_block *gb = &player->games[gi];
        cy += 12;
        int box_y = cy;
        int head_h = 46;
        int item_y[DP_PLAYER_MAX_ACHS];
        pf_ach_metrics metrics[DP_PLAYER_MAX_ACHS];
        int ry = box_y + head_h;
        uint32_t shown = gb->earned_count > DP_PLAYER_MAX_ACHS ? DP_PLAYER_MAX_ACHS : gb->earned_count;
        if (shown == 0u) {
          ry += 2 + 44;
        } else {
          for (uint32_t ai = 0u; ai < shown; ai++) {
            ry += 2; /* 2px divider spacing above each item */
            pf_measure_ach_item(col_w, gb->items[ai].title, gb->items[ai].description,
                                gb->items[ai].earned_ms, &metrics[ai]);
            item_y[ai] = ry;
            ry += metrics[ai].h;
          }
        }
        int bh = ry - box_y;
        if (cb && pal) {
          dp_ui_draw_notched_box(cb, W, CH, col_x + 2, box_y + sy_off, col_w - 4, bh, pal->paper, pal->line, 2);
          dp_font_draw_clipped(cb, W, CH, col_x + 18, box_y + sy_off + dp_font_line_top(DP_FONT_15, head_h),
                               col_w - 120, DP_FONT_15, pal->ink, gb->title);
          if (gb->total_count > 0u) {
            char cnt[48];
            snprintf(cnt, sizeof cnt, "%u of %u", (unsigned)gb->earned_count, (unsigned)gb->total_count);
            int cw = dp_font_measure(DP_FONT_13_5, cnt);
            dp_font_draw(cb, W, CH, col_x + col_w - 18 - cw, box_y + sy_off + dp_font_line_top(DP_FONT_13_5, head_h),
                         DP_FONT_13_5, pal->dim, cnt);
          }
          if (shown == 0u) {
            dp_ui_fill_rect(cb, W, CH, col_x + 2, box_y + head_h + sy_off, col_w - 4, 2, pal->line);
            dp_font_draw(cb, W, CH, col_x + 18, box_y + head_h + 2 + sy_off + dp_font_line_top(DP_FONT_13_5, 44),
                         DP_FONT_13_5, pal->dim, "None yet.");
          } else {
            for (uint32_t ai = 0u; ai < shown; ai++) {
              pf_draw_ach_item(cb, W, CH, col_x, col_w, item_y[ai], sy_off,
                               gb->items[ai].title, gb->items[ai].description, &metrics[ai], pal);
            }
          }
        }
        cy += bh;
      }
    }

    if (player && player->web_url[0]) {
      cy += 18;
      const char *lbl = "Open on dreamports.net";
      int lw = dp_font_measure(DP_FONT_13_5, lbl) + 12;
      if (record_stops) pf_add_stop(ui, DP_PROFILE_ACT_OPEN_URL, 0, col_x, cy, lw, 20);
      if (cb && pal) {
        int lhov = in_band && pf_pt_in(ui->hover_x, hy_band, col_x, cy + sy_off, lw, 20);
        int ldy = (lhov && ui->mouse_down) ? 1 : 0;
        if (lhov) dp_ui_fill_rect(cb, W, CH, col_x - 4, cy + sy_off, lw + 8, 20, pal->hover);
        int dy = cy + sy_off + ldy + dp_font_line_top(DP_FONT_13_5, 20);
        uint32_t fg = lhov ? pal->ink : pal->blue;
        dp_font_draw(cb, W, CH, col_x, dy, DP_FONT_13_5, fg, lbl);
        pf_draw_ext_arrow(cb, W, CH, col_x + lw - 7, dy + dp_font_baseline(DP_FONT_13_5) - 8, fg);
        dp_ui_fill_rect(cb, W, CH, col_x, dy + dp_font_baseline(DP_FONT_13_5) + 3, lw, lhov ? 2 : 1, pal->blue);
      }
      cy += 24;
    }
    return cy + DP_TOK_FADE_TROPHIES_BOT_PX;
  }

  return pf_own_pass(ui, view, cb, W, CH, col_x, col_w, sy_off, pal, record_stops);
}

static int pf_draw_centered_wrapped(
  uint32_t *cb, int W, int CH,
  int x0, int y0, int max_w, int line_h,
  dp_font_style style, uint32_t col, const char *s
) {
  int st[32], ln[32];
  int n = pf_wrap(style, s, max_w, st, ln);
  if (cb && s) {
    char buf[512];
    int top = dp_font_line_top(style, line_h);
    for (int i = 0; i < n; i++) {
      int c = ln[i];
      if (c >= (int)sizeof buf) c = (int)sizeof buf - 1;
      memcpy(buf, s + st[i], (size_t)c);
      buf[c] = '\0';
      int lw = dp_font_measure(style, buf);
      dp_font_draw(cb, W, CH, x0 + (max_w - lw) / 2, y0 + i * line_h + top, style, col, buf);
    }
  }
  return n;
}

static void pf_build_flow_row(const dp_profile_view *view, char *fdesc, size_t fdesc_size, pf_row_spec *out) {
  if (view && view->flow_kind == 2 && view->flow_code && view->flow_code[0]) {
    /* short enough to read here and type on another device: where a profile is looked after has a place for the code */
    const char *host = view->flow_url ? strstr(view->flow_url, "://") : NULL;
    host = host ? host + 3 : NULL;
    if (host && host[0]) {
      snprintf(fdesc, fdesc_size, "Code: %s   Open %.*s/account to approve.", view->flow_code, (int)strcspn(host, "/?#"), host);
    } else {
      snprintf(fdesc, fdesc_size, "Code: %s   Open your browser to approve.", view->flow_code);
    }
    out->label = "Waiting for your code";
  } else {
    snprintf(fdesc, fdesc_size, "Finish signing in from your browser window.");
    out->label = "Waiting for browser sign-in";
  }
  out->desc = fdesc;
  out->kind = 0;
  out->btn_text = "Cancel";
  out->sw_on = 0;
  out->act = DP_PROFILE_ACT_FLOW_CANCEL;
}

static int pf_box_measure_height(const dp_profile_ui *ui, int col_w, const pf_row_spec *rows, int row_count) {
  int vp_w = 0, vp_h = 0;
  pf_dims(ui, &vp_w, &vp_h);
  int pad_x = DP_TOK_ROW_PAD_X;
  int pad_y = (vp_h < 500) ? DP_TOK_ROW_PAD_Y_COMPACT
                           : ((vp_w >= 700 && vp_h <= 820) ? DP_TOK_ROW_PAD_Y_TIGHT : DP_TOK_ROW_PAD_Y);
  enum { PF_ROW_GAP = 18 };
  int view_btn_w = dp_font_measure(DP_FONT_15, "View") + 32;
  int cy = 0;
  for (int i = 0; i < row_count && i < 8; i++) {
    if (i > 0) cy += 2;
    int ctrl_w = 0;
    if (rows[i].kind == 2) {
      ctrl_w = 40;
    } else if (rows[i].kind == 3) {
      int iw = (col_w < 460) ? 130 : 168;
      ctrl_w = iw + 8 + view_btn_w;
    } else {
      int btn_pad = (col_w < 460) ? 24 : 44;
      ctrl_w = dp_font_measure(DP_FONT_15, rows[i].btn_text) + btn_pad;
    }
    int text_w = col_w - pad_x * 2 - ctrl_w - PF_ROW_GAP;
    if (text_w < 100) text_w = 100;
    int dlines = (rows[i].desc && rows[i].desc[0])
      ? pf_draw_wrapped(NULL, 0, 0, 0, 0, text_w, 20, DP_FONT_13_5, 0, rows[i].desc) : 0;
    int th = 20 + (dlines > 0 ? 4 + dlines * 20 : 0);
    int ch = (rows[i].kind == 2) ? 32 : PF_ROW_BTN_H;
    int body = th > ch ? th : ch;
    cy += pad_y * 2 + body;
  }
  return cy;
}

static int pf_sync_banner_pass(
  dp_profile_ui *ui,
  uint32_t *cb, int W, int CH,
  int col_x, int col_w, int cy, int sy_off,
  int show_signin_btn,
  const dp_theme_palette *pal, int record_stops
) {
  char msg[256];
  if (!pf_format_sync_banner(ui, msg, sizeof msg)) return 0;
  int pad_x = 14;
  int pad_y = 10;
  int btn_w = show_signin_btn ? (dp_font_measure(DP_FONT_13_5, "Sign in") + 24) : 0;
  int btn_h = 30;
  int inner_w = col_w - 4 - pad_x * 2;
  int text_w = show_signin_btn ? (inner_w - btn_w - 12) : inner_w;
  int stacked = show_signin_btn && text_w < 120;
  if (stacked) text_w = inner_w;
  if (text_w < 80) text_w = 80;
  int lines = pf_draw_wrapped(NULL, 0, 0, 0, 0, text_w, 20, DP_FONT_13_5, 0, msg);
  if (lines < 1) lines = 1;
  int text_h = lines * 20;
  int box_h = stacked ? (pad_y * 2 + text_h + 8 + btn_h) : (pad_y * 2 + (text_h > btn_h ? text_h : (show_signin_btn ? btn_h : text_h)));
  int bx = stacked ? (col_x + 2 + pad_x) : (col_x + col_w - 2 - pad_x - btn_w);
  int by = stacked ? (cy + pad_y + text_h + 8) : (cy + (box_h - btn_h) / 2);
  if (record_stops && show_signin_btn) {
    pf_add_stop(ui, DP_PROFILE_ACT_SIGN_IN_BROWSER, 0, bx, by, btn_w, btn_h);
  }
  if (cb && pal) {
    uint32_t br = ui->sync_session_expired ? pal->err : (ui->sync_pending_unlocks > 0u ? pal->warn : pal->line);
    uint32_t fg = ui->sync_session_expired ? pal->err : (ui->sync_pending_unlocks > 0u ? pal->warn : pal->dim);
    dp_ui_draw_notched_box(cb, W, CH, col_x + 2, cy + sy_off, col_w - 4, box_h, pal->hover, br, 2);
    int ty = stacked ? (cy + pad_y) : (cy + (box_h - text_h) / 2);
    pf_draw_wrapped(cb, W, CH, col_x + 2 + pad_x, ty + sy_off, text_w, 20, DP_FONT_13_5, fg, msg);
    if (show_signin_btn) {
      int in_band = pf_in_band(ui);
      int hy_band = in_band ? (ui->hover_y - ui->last_band_y) : -100000;
      int hov = in_band && pf_pt_in(ui->hover_x, hy_band, bx, by + sy_off, btn_w, btn_h);
      pf_draw_btn_sm(cb, W, CH, bx, by + sy_off, btn_w, btn_h, "Sign in", 1, hov, ui->mouse_down, pal);
    }
  }
  return box_h;
}

static int pf_door_measure_height(const dp_profile_ui *ui, const dp_profile_view *view, int door_w) {
  int h = 32 + 14; /* title + gap */
  if (ui->note[0]) {
    int st[PF_MAX_LINES], ln[PF_MAX_LINES];
    int n = pf_wrap(DP_FONT_13_5, ui->note, door_w, st, ln);
    h += (n > 0 ? n : 1) * 20 + 10;
  }
  const char *lead = "Keep the achievements you earn on Dreamports, on any device.";
  int lst[PF_MAX_LINES], lln[PF_MAX_LINES];
  int ln_cnt = pf_wrap(DP_FONT_15, lead, door_w, lst, lln);
  h += (ln_cnt > 0 ? ln_cnt : 1) * 24 + 26;
  char sb_msg[256];
  if (pf_format_sync_banner(ui, sb_msg, sizeof sb_msg)) {
    int lines = pf_draw_wrapped(NULL, 0, 0, 0, 0, door_w - 32, 20, DP_FONT_13_5, 0, sb_msg);
    if (lines < 1) lines = 1;
    h += (20 + lines * 20) + 12;
  }
  if (pf_has_custom_server(view)) {
    pf_row_spec srv_row = { "Custom server", view->server_url, 0, "Reset", 0, DP_PROFILE_ACT_SERVER_RESET };
    h += pf_box_measure_height(ui, door_w, &srv_row, 1) + 12;
  }
  if (view && view->flow_kind != 0) {
    pf_row_spec flow_row;
    char fdesc[256];
    pf_build_flow_row(view, fdesc, sizeof fdesc, &flow_row);
    h += pf_box_measure_height(ui, door_w, &flow_row, 1);
  } else {
    h += DP_TOK_BTN_H + 12 + DP_TOK_BTN_H; /* two 48px .pf-way buttons */
  }
  const char *priv = "Dreamports keeps only an id from the account you pick: never its email, password or friends. Your profile is private until you make it public.";
  int pst[PF_MAX_LINES], pln[PF_MAX_LINES];
  int pn = pf_wrap(DP_FONT_13_5, priv, door_w, pst, pln);
  h += 18 + (pn > 0 ? pn : 1) * 20 + 6 + 20; /* privacy + Your privacy link */
  h += 16 + PF_ROW_BTN_H; /* Manage saves (N) button */
  h += 16 + 20; /* quiet device tools footer */
  if (ui->lookup_editing) {
    h += 14 + PF_ROW_BTN_H;
    if (view && view->input_mode == DP_UI_INPUT_PAD) h += 26;
  }
  return h;
}

/* Draws a row of blue underlined .linkish links separated by " · " with hover highlight */
static int pf_draw_link_row(
  dp_profile_ui *ui,
  uint32_t *cb, int W, int CH,
  int x0, int max_w, int cy, int sy_off, int centered,
  const char *const *labels, const int *acts, int count,
  const dp_theme_palette *pal, int record_stops
) {
  const char *sep = " \xC2\xB7 ";
  int sep_w = dp_font_measure(DP_FONT_13_5, sep);
  int widths[8];
  if (count > 8) count = 8;
  for (int i = 0; i < count; i++) widths[i] = dp_font_measure(DP_FONT_13_5, labels[i]);
  int in_band = pf_in_band(ui);
  int hy_band = in_band ? (ui->hover_y - ui->last_band_y) : -100000;
  int lines = 0;
  for (int first = 0; first < count; lines++) {
    int last = first, line_w = widths[first];
    while (last + 1 < count && line_w + sep_w + widths[last + 1] <= max_w) {
      last++;
      line_w += sep_w + widths[last];
    }
    int ly = cy + lines * 24;
    int lx = centered ? (x0 + (max_w - line_w) / 2) : x0;
    if (lx < x0) lx = x0;
    int dy = ly + sy_off + dp_font_line_top(DP_FONT_13_5, 20);
    for (int i = first; i <= last; i++) {
      if (i > first) {
        if (cb && pal) dp_font_draw(cb, W, CH, lx, dy, DP_FONT_13_5, pal->dim, sep);
        lx += sep_w;
      }
      if (record_stops) pf_add_stop(ui, acts[i], 0, lx, ly, widths[i], 20);
      if (cb && pal) {
        int hov = in_band && pf_pt_in(ui->hover_x, hy_band, lx, ly + sy_off, widths[i], 20);
        int ldy = (hov && ui->mouse_down) ? 1 : 0;
        if (hov) dp_ui_fill_rect(cb, W, CH, lx - 4, ly + sy_off, widths[i] + 8, 20, pal->hover);
        dp_font_draw(cb, W, CH, lx, dy + ldy, DP_FONT_13_5, hov ? pal->ink : pal->blue, labels[i]);
        dp_ui_fill_rect(cb, W, CH, lx, dy + ldy + dp_font_baseline(DP_FONT_13_5) + 3,
                        widths[i], hov ? 2 : 1, pal->blue);
      }
      lx += widths[i];
    }
    first = last + 1;
  }
  return lines > 0 ? 20 + (lines - 1) * 24 : 20;
}

/* Inline .pf-confirm box for signing out on this device */
static int pf_signout_confirm_pass(
  dp_profile_ui *ui,
  uint32_t *cb, int W, int CH,
  int col_x, int col_w, int cy, int sy_off,
  const dp_theme_palette *pal, int record_stops
) {
  const char *prompt = "Sign out on this device?";
  const char *keep_lbl = "Keep signed in";
  const char *out_lbl = "Sign out";
  int keep_w = dp_font_measure(DP_FONT_15, keep_lbl) + 32;
  int out_w = dp_font_measure(DP_FONT_15, out_lbl) + 32;
  int bh = PF_ROW_BTN_H;
  int pad = 14;
  int pw = dp_font_measure(DP_FONT_15, prompt);
  int btns_w = keep_w + 10 + out_w;
  int inner_w = col_w - 4 - 32;
  int stacked = (pw + 16 + btns_w > inner_w);
  int box_h = stacked ? (pad + 20 + 12 + bh + pad) : (pad * 2 + bh);
  int keep_x, out_x, btn_y;
  if (!stacked) {
    out_x = col_x + col_w - 2 - 16 - out_w;
    keep_x = out_x - 10 - keep_w;
    btn_y = cy + (box_h - bh) / 2;
  } else {
    keep_x = col_x + 2 + 16;
    out_x = keep_x + keep_w + 10;
    btn_y = cy + pad + 20 + 12;
  }
  if (record_stops) {
    pf_add_stop(ui, PF_INT_SIGNOUT_KEEP, 0, keep_x, btn_y, keep_w, bh);
    pf_add_stop(ui, PF_INT_SIGNOUT_CONFIRM, 0, out_x, btn_y, out_w, bh);
  }
  if (cb && pal) {
    int in_band = pf_in_band(ui);
    int hy_band = in_band ? (ui->hover_y - ui->last_band_y) : -100000;
    dp_ui_draw_notched_box(cb, W, CH, col_x + 2, cy + sy_off, col_w - 4, box_h, pal->paper, pal->line, 2);
    int py = stacked ? (cy + pad) : (cy + (box_h - 20) / 2);
    int pmax = stacked ? inner_w : (keep_x - (col_x + 18) - 12);
    if (pmax < 60) pmax = 60;
    dp_font_draw_clipped(cb, W, CH, col_x + 18, py + sy_off + dp_font_line_top(DP_FONT_15, 20),
                         pmax, DP_FONT_15, pal->ink, prompt);
    int khov = in_band && pf_pt_in(ui->hover_x, hy_band, keep_x, btn_y + sy_off, keep_w, bh);
    int ohov = in_band && pf_pt_in(ui->hover_x, hy_band, out_x, btn_y + sy_off, out_w, bh);
    pf_draw_btn(cb, W, CH, keep_x, btn_y + sy_off, keep_w, bh, keep_lbl, 0, khov, ui->mouse_down, pal);
    pf_draw_btn(cb, W, CH, out_x, btn_y + sy_off, out_w, bh, out_lbl, 1, ohov, ui->mouse_down, pal);
  }
  return box_h;
}

typedef struct pf_save_row_metrics {
  int stacked;
  int bw_bak, bw_rst, bw_exp;
  int btn_h;
  int base_h;
  int confirm_h;
  int confirm_stacked;
  int total_h;
  char meta[96];
  char pill[32];
  int pill_w;
  int meta_w;
  int pill_below;
  char confirm_msg[128];
} pf_save_row_metrics;

static void pf_measure_save_row(
  const dp_profile_save_item *item,
  int col_w,
  int confirming,
  pf_save_row_metrics *m
) {
  memset(m, 0, sizeof *m);
  m->btn_h = PF_SAVE_BTN_H;
  m->bw_bak = dp_font_measure(DP_FONT_13_5, "Backup") + 24;
  m->bw_rst = dp_font_measure(DP_FONT_13_5, "Restore") + 24;
  m->bw_exp = dp_font_measure(DP_FONT_13_5, "Export") + 24;
  int btns_w = m->bw_bak + 8 + m->bw_rst + 8 + m->bw_exp;
  int inner_w = col_w - 4 - 32;
  if (inner_w < 160) inner_w = 160;
  m->stacked = (col_w < DP_TOK_BP_NARROW_W || (inner_w - btns_w - 16) < 150) ? 1 : 0;
  if (m->stacked) {
    int each = (inner_w - 16) / 3;
    if (each < 64) each = 64;
    m->bw_bak = each;
    m->bw_rst = each;
    m->bw_exp = inner_w - 16 - each * 2;
    if (m->bw_exp < 64) m->bw_exp = 64;
  }

  char sz_str[32], date_str[32];
  pf_format_bytes(item->sav_bytes, sz_str, sizeof sz_str);
  dp_ui_format_date_ms(item->sav_mtime_ms, date_str, sizeof date_str);
  if (date_str[0]) {
    snprintf(m->meta, sizeof m->meta, "%s  \xC2\xB7  %s", sz_str, date_str);
  } else {
    snprintf(m->meta, sizeof m->meta, "%s", sz_str);
  }
  snprintf(m->pill, sizeof m->pill, "%u backup%s", (unsigned)item->bak_count,
           item->bak_count == 1u ? "" : "s");
  m->meta_w = dp_font_measure(DP_FONT_12_5, m->meta);
  m->pill_w = dp_font_measure(DP_FONT_11_5, m->pill) + 14;
  int left_w = m->stacked ? inner_w : (inner_w - btns_w - 16);
  m->pill_below = (m->meta_w + 10 + m->pill_w > left_w) ? 1 : 0;

  int text_h = 20 + 6 + 20 + (m->pill_below ? 24 : 0);
  if (!m->stacked) {
    int body = text_h > m->btn_h ? text_h : m->btn_h;
    m->base_h = 14 + body + 14;
    if (m->base_h < 68) m->base_h = 68;
  } else {
    m->base_h = 12 + text_h + 10 + m->btn_h + 12;
  }

  if (confirming) {
    char bdate[32];
    dp_ui_format_date_ms(item->latest_bak_mtime_ms, bdate, sizeof bdate);
    if (bdate[0]) {
      snprintf(m->confirm_msg, sizeof m->confirm_msg, "Replace current save with backup from %s?", bdate);
    } else {
      snprintf(m->confirm_msg, sizeof m->confirm_msg, "Replace current save with latest backup?");
    }
    int cw_cancel = dp_font_measure(DP_FONT_13_5, "Cancel") + 28;
    int cw_restore = dp_font_measure(DP_FONT_13_5, "Restore") + 28;
    int cbtns_w = cw_cancel + 8 + cw_restore;
    int ctext_w = inner_w - 16 - cbtns_w - 12;
    m->confirm_stacked = (col_w < DP_TOK_BP_NARROW_W || ctext_w < 140) ? 1 : 0;
    int wrap_w = m->confirm_stacked ? (inner_w - 12) : ctext_w;
    if (wrap_w < 100) wrap_w = 100;
    int lines = pf_draw_wrapped(NULL, 0, 0, 0, 0, wrap_w, 18, DP_FONT_13_5, 0, m->confirm_msg);
    if (lines < 1) lines = 1;
    int msg_h = lines * 18;
    if (!m->confirm_stacked) {
      int ch = msg_h > m->btn_h ? msg_h : m->btn_h;
      m->confirm_h = 10 + ch + 10;
    } else {
      m->confirm_h = 10 + msg_h + 10 + m->btn_h + 10;
    }
  }
  m->total_h = m->base_h + m->confirm_h;
}

static int pf_saves_pass(
  dp_profile_ui *ui,
  uint32_t *cb,
  int W, int CH,
  int col_x, int col_w,
  int sy_off,
  const dp_theme_palette *pal,
  int record_stops
) {
  int cy = pf_title_y(ui);
  int in_band = pf_in_band(ui);
  int hy_band = in_band ? (ui->hover_y - ui->last_band_y) : -100000;

  ui->title_top = cy;
  ui->title_bot = cy + 32;
  if (cb && pal) {
    dp_font_draw(cb, W, CH, col_x, cy + sy_off + dp_font_line_top(DP_FONT_24, 32),
                 DP_FONT_24, pal->ink, "Saves");
  }
  cy += 32 + 6;

  const char *sub = "Back up, restore, or export each game's save file.";
  int sub_n = pf_draw_wrapped(cb, W, CH, col_x, cy + sy_off, col_w, 20, DP_FONT_13_5,
                              pal ? pal->dim : 0u, sub);
  cy += (sub_n > 0 ? sub_n : 1) * 20 + 14;

  if (ui->note[0]) {
    int nn = pf_draw_wrapped(cb, W, CH, col_x, cy + sy_off, col_w, 20, DP_FONT_13_5,
                             pal ? (ui->note_is_error ? pal->err : pal->blue) : 0u, ui->note);
    cy += (nn > 0 ? nn : 1) * 20 + 12;
  }

  if (ui->save_item_count == 0u || !ui->save_items) {
    const char *empty_msg = "No saved games yet. Progress saves automatically while you play.";
    int el = pf_draw_wrapped(NULL, 0, 0, 0, 0, col_w - 36, 20, DP_FONT_13_5, 0, empty_msg);
    if (el < 1) el = 1;
    int bh = 28 + el * 20;
    if (cb && pal) {
      dp_ui_draw_notched_box(cb, W, CH, col_x + 2, cy + sy_off, col_w - 4, bh, pal->paper, pal->line, 2);
      pf_draw_wrapped(cb, W, CH, col_x + 18, cy + 14 + sy_off, col_w - 36, 20, DP_FONT_13_5,
                      pal->dim, empty_msg);
    }
    return cy + bh + DP_TOK_FADE_TROPHIES_BOT_PX;
  }

  /* Single notched list box wrapping all save rows */
  int box_y = cy;
  int box_h = 0;
  for (uint32_t i = 0u; i < ui->save_item_count; i++) {
    pf_save_row_metrics m;
    pf_measure_save_row(&ui->save_items[i], col_w, ui->confirm_restore_idx == (int)i, &m);
    if (i > 0u) box_h += 2;
    box_h += m.total_h;
  }
  if (cb && pal) {
    dp_ui_draw_notched_box(cb, W, CH, col_x + 2, box_y + sy_off, col_w - 4, box_h, pal->paper, pal->line, 2);
  }

  int ry = box_y;
  for (uint32_t i = 0u; i < ui->save_item_count; i++) {
    const dp_profile_save_item *item = &ui->save_items[i];
    int confirming = (ui->confirm_restore_idx == (int)i);
    pf_save_row_metrics m;
    pf_measure_save_row(item, col_w, confirming, &m);

    if (i > 0u) {
      if (cb && pal) {
        dp_ui_fill_rect(cb, W, CH, col_x + 2, ry + sy_off, col_w - 4, 2, pal->line);
      }
      ry += 2;
    }

    int tx = col_x + 18;
    int bx_bak, bx_rst, bx_exp, by_btns;
    int left_w;
    if (!m.stacked) {
      bx_exp = col_x + col_w - 18 - m.bw_exp;
      bx_rst = bx_exp - 8 - m.bw_rst;
      bx_bak = bx_rst - 8 - m.bw_bak;
      by_btns = ry + (m.base_h - m.btn_h) / 2;
      left_w = bx_bak - tx - 16;
      if (left_w < 80) left_w = 80;
    } else {
      bx_bak = tx;
      bx_rst = bx_bak + m.bw_bak + 8;
      bx_exp = bx_rst + m.bw_rst + 8;
      int text_h = 20 + 6 + 20 + (m.pill_below ? 24 : 0);
      by_btns = ry + 12 + text_h + 10;
      left_w = col_w - 36;
    }

    if (record_stops) {
      pf_add_stop(ui, DP_PROFILE_ACT_SAVE_BACKUP, (int)i, bx_bak, by_btns, m.bw_bak, m.btn_h);
      pf_add_stop(ui, DP_PROFILE_ACT_SAVE_RESTORE, (int)i, bx_rst, by_btns, m.bw_rst, m.btn_h);
      pf_add_stop(ui, DP_PROFILE_ACT_SAVE_EXPORT, (int)i, bx_exp, by_btns, m.bw_exp, m.btn_h);
    }

    if (cb && pal) {
      const char *title = item->title[0] ? item->title : item->game_id;
      int text_h = 20 + 6 + 20 + (m.pill_below ? 24 : 0);
      int ty = m.stacked ? (ry + 12) : (ry + (m.base_h - text_h) / 2);
      dp_font_draw_clipped(cb, W, CH, tx, ty + sy_off + dp_font_line_top(DP_FONT_15, 20),
                           left_w, DP_FONT_15, pal->ink, title);
      int my = ty + 26;
      int meta_max = m.pill_below ? left_w : (left_w - m.pill_w - 10);
      if (meta_max < 60) meta_max = 60;
      dp_font_draw_clipped(cb, W, CH, tx, my + sy_off + dp_font_line_top(DP_FONT_12_5, 20),
                           meta_max, DP_FONT_12_5, pal->dim, m.meta);

      int px = m.pill_below ? tx : (tx + (m.meta_w < meta_max ? m.meta_w : meta_max) + 10);
      int py = m.pill_below ? (my + 22) : (my + 1);
      uint32_t pill_bg = item->bak_count > 0u ? pal->chip : pal->hover;
      uint32_t pill_bd = item->bak_count > 0u ? pal->chip : pal->line;
      uint32_t pill_fg = item->bak_count > 0u ? pal->on_chip : pal->dim;
      dp_ui_draw_notched_box(cb, W, CH, px + 1, py + sy_off + 1, m.pill_w - 2, 18 - 2, pill_bg, pill_bd, 1);
      dp_font_draw(cb, W, CH, px + 7, py + sy_off + dp_font_line_top(DP_FONT_11_5, 18),
                   DP_FONT_11_5, pill_fg, m.pill);

      int bhov = in_band && pf_pt_in(ui->hover_x, hy_band, bx_bak, by_btns + sy_off, m.bw_bak, m.btn_h);
      int rhov = in_band && pf_pt_in(ui->hover_x, hy_band, bx_rst, by_btns + sy_off, m.bw_rst, m.btn_h);
      int ehov = in_band && pf_pt_in(ui->hover_x, hy_band, bx_exp, by_btns + sy_off, m.bw_exp, m.btn_h);
      pf_draw_btn_sm(cb, W, CH, bx_bak, by_btns + sy_off, m.bw_bak, m.btn_h, "Backup", 0, bhov, ui->mouse_down, pal);
      pf_draw_btn_danger(cb, W, CH, bx_rst, by_btns + sy_off, m.bw_rst, m.btn_h, "Restore",
                         0, item->bak_count == 0u, rhov, ui->mouse_down, pal);
      pf_draw_btn_sm(cb, W, CH, bx_exp, by_btns + sy_off, m.bw_exp, m.btn_h, "Export", 0, ehov, ui->mouse_down, pal);
    }

    if (confirming) {
      int cy_bar = ry + m.base_h;
      int cw_cancel = dp_font_measure(DP_FONT_13_5, "Cancel") + 28;
      int cw_restore = dp_font_measure(DP_FONT_13_5, "Restore") + 28;
      int cx_cancel, cx_restore, cy_cbtns, wrap_w;
      if (!m.confirm_stacked) {
        cx_restore = col_x + col_w - 18 - cw_restore;
        cx_cancel = cx_restore - 8 - cw_cancel;
        cy_cbtns = cy_bar + (m.confirm_h - m.btn_h) / 2;
        wrap_w = cx_cancel - (tx + 8) - 12;
      } else {
        cx_cancel = tx + 8;
        cx_restore = cx_cancel + cw_cancel + 8;
        wrap_w = col_w - 44;
        int lines = pf_draw_wrapped(NULL, 0, 0, 0, 0, wrap_w > 100 ? wrap_w : 100, 18, DP_FONT_13_5, 0, m.confirm_msg);
        if (lines < 1) lines = 1;
        cy_cbtns = cy_bar + 10 + lines * 18 + 10;
      }
      if (wrap_w < 100) wrap_w = 100;
      if (record_stops) {
        pf_add_stop(ui, PF_INT_RESTORE_CANCEL, (int)i, cx_cancel, cy_cbtns, cw_cancel, m.btn_h);
        pf_add_stop(ui, PF_INT_RESTORE_CONFIRM, (int)i, cx_restore, cy_cbtns, cw_restore, m.btn_h);
      }
      if (cb && pal) {
        dp_ui_fill_rect(cb, W, CH, col_x + 2, cy_bar + sy_off, col_w - 4, m.confirm_h, pal->hover);
        dp_ui_fill_rect(cb, W, CH, col_x + 2, cy_bar + sy_off, col_w - 4, 1, pal->line);
        dp_ui_fill_rect(cb, W, CH, col_x + 2, cy_bar + sy_off, 4, m.confirm_h, pal->err);
        int lines = pf_draw_wrapped(NULL, 0, 0, 0, 0, wrap_w, 18, DP_FONT_13_5, 0, m.confirm_msg);
        if (lines < 1) lines = 1;
        int msg_y = m.confirm_stacked ? (cy_bar + 10) : (cy_bar + (m.confirm_h - lines * 18) / 2);
        pf_draw_wrapped(cb, W, CH, tx + 8, msg_y + sy_off, wrap_w, 18, DP_FONT_13_5, pal->ink, m.confirm_msg);
        int chov = in_band && pf_pt_in(ui->hover_x, hy_band, cx_cancel, cy_cbtns + sy_off, cw_cancel, m.btn_h);
        int shov = in_band && pf_pt_in(ui->hover_x, hy_band, cx_restore, cy_cbtns + sy_off, cw_restore, m.btn_h);
        pf_draw_btn_sm(cb, W, CH, cx_cancel, cy_cbtns + sy_off, cw_cancel, m.btn_h, "Cancel", 0, chov, ui->mouse_down, pal);
        pf_draw_btn_danger(cb, W, CH, cx_restore, cy_cbtns + sy_off, cw_restore, m.btn_h, "Restore",
                           1, 0, shov, ui->mouse_down, pal);
      }
    }

    ry += m.total_h;
  }

  return box_y + box_h + DP_TOK_FADE_TROPHIES_BOT_PX;
}

/* Own ProfileCard.astro view */
static int pf_own_pass(
  dp_profile_ui *ui,
  const dp_profile_view *view,
  uint32_t *cb,
  int W, int CH,
  int col_x, int col_w,
  int sy_off,
  const dp_theme_palette *pal,
  int record_stops
) {
  int signed_in = view && view->signed_in;
  int in_band = pf_in_band(ui);
  int hy_band = in_band ? (ui->hover_y - ui->last_band_y) : -100000;

  /* Signed-out centered door (.pf-door, max-width 452px, vertically centered) */
  if (!signed_in) {
    int door_w = col_w < DP_TOK_DOOR_INNER_W ? col_w : DP_TOK_DOOR_INNER_W;
    int door_x = col_x + (col_w - door_w) / 2;
    int door_h = pf_door_measure_height(ui, view, door_w);
    int top_pad = pf_title_y(ui);
    int cy = (ui->last_band_h > door_h + 48) ? ((ui->last_band_h - door_h) / 2) : top_pad;

    const char *title = "Profile";
    int tw = dp_font_measure(DP_FONT_24, title);
    ui->title_top = cy;
    ui->title_bot = cy + 32;
    if (cb && pal) {
      dp_font_draw(cb, W, CH, door_x + (door_w - tw) / 2,
                   cy + sy_off + dp_font_line_top(DP_FONT_24, 32), DP_FONT_24, pal->ink, title);
    }
    cy += 32 + 14;

    if (ui->note[0]) {
      int n = pf_draw_centered_wrapped(cb, W, CH, door_x, cy + sy_off, door_w, 20, DP_FONT_13_5,
                                       pal ? (ui->note_is_error ? pal->err : pal->blue) : 0, ui->note);
      cy += (n > 0 ? n : 1) * 20 + 10;
    }

    const char *lead = "Keep the achievements you earn on Dreamports, on any device.";
    int ln = pf_draw_centered_wrapped(cb, W, CH, door_x, cy + sy_off, door_w, 24, DP_FONT_15,
                                      pal ? pal->dim : 0, lead);
    cy += (ln > 0 ? ln : 1) * 24 + 26;

    {
      int sbh = pf_sync_banner_pass(ui, cb, W, CH, door_x, door_w, cy, sy_off, 0, pal, record_stops);
      if (sbh > 0) cy += sbh + 12;
    }

    if (pf_has_custom_server(view)) {
      pf_row_spec srv_row = { "Custom server", view->server_url, 0, "Reset", 0, DP_PROFILE_ACT_SERVER_RESET };
      cy += pf_box_pass(ui, cb, W, CH, door_x, door_w, cy, sy_off, &srv_row, 1, pal, record_stops) + 12;
    }

    ui->soft_top = cy;
    if (view && view->flow_kind != 0) {
      pf_row_spec flow_row;
      char fdesc[256];
      pf_build_flow_row(view, fdesc, sizeof fdesc, &flow_row);
      cy += pf_box_pass(ui, cb, W, CH, door_x, door_w, cy, sy_off, &flow_row, 1, pal, record_stops);
    } else {
      static const char *const WAY_LABELS[2] = {
        "Sign in with browser",
        "Sign in with device code"
      };
      static const int WAY_ACTS[2] = {
        DP_PROFILE_ACT_SIGN_IN_BROWSER,
        DP_PROFILE_ACT_SIGN_IN_CODE
      };
      for (int i = 0; i < 2; i++) {
        int bx = door_x;
        int bw = door_w;
        int bh = DP_TOK_BTN_H;
        if (record_stops) pf_add_stop(ui, WAY_ACTS[i], 0, bx, cy, bw, bh);
        if (cb && pal) {
          int hov = in_band && pf_pt_in(ui->hover_x, hy_band, bx, cy + sy_off, bw, bh);
          pf_draw_btn(cb, W, CH, bx, cy + sy_off, bw, bh, WAY_LABELS[i], 0, hov, ui->mouse_down, pal);
        }
        cy += bh + (i == 0 ? 12 : 0);
      }
    }
    ui->soft_bot = cy;

    cy += 18;
    const char *priv = "Dreamports keeps only an id from the account you pick: never its email, password or friends. Your profile is private until you make it public.";
    int pn = pf_draw_centered_wrapped(cb, W, CH, door_x, cy + sy_off, door_w, 20, DP_FONT_13_5,
                                      pal ? pal->dim : 0, priv);
    cy += (pn > 0 ? pn : 1) * 20 + 6;
    {
      const char *plbl[1] = { "Your privacy" };
      const int pact[1] = { DP_PROFILE_ACT_PRIVACY };
      cy += pf_draw_link_row(ui, cb, W, CH, door_x, door_w, cy, sy_off, 1, plbl, pact, 1, pal, record_stops);
    }

    /* Local saves manager entry button (>= 42px) above quiet device tools bar */
    cy += 16;
    {
      char ms_lbl[48];
      snprintf(ms_lbl, sizeof ms_lbl, "Manage saves (%u)", (unsigned)pf_effective_save_count(ui, view));
      int bx = door_x;
      int bw = door_w;
      int bh = PF_ROW_BTN_H;
      if (record_stops) pf_add_stop(ui, PF_INT_OPEN_SAVES, 0, bx, cy, bw, bh);
      if (cb && pal) {
        int hov = in_band && pf_pt_in(ui->hover_x, hy_band, bx, cy + sy_off, bw, bh);
        pf_draw_btn(cb, W, CH, bx, cy + sy_off, bw, bh, ms_lbl, 0, hov, ui->mouse_down, pal);
      }
      cy += bh;
    }

    /* Quiet centered device tools bar */
    cy += 16;
    {
      static const char *const DEV_LBLS[4] = { "Export", "Import", "Get games", "View a player" };
      static const int DEV_ACTS[4] = {
        DP_PROFILE_ACT_EXPORT, DP_PROFILE_ACT_IMPORT, DP_PROFILE_ACT_GET_GAMES, DP_PROFILE_ACT_VIEW_PLAYER
      };
      cy += pf_draw_link_row(ui, cb, W, CH, door_x, door_w, cy, sy_off, 1, DEV_LBLS, DEV_ACTS, 4, pal, record_stops);
    }

    if (ui->lookup_editing) {
      cy += 14;
      int vbw = dp_font_measure(DP_FONT_15, "View") + 32;
      int ix = door_x + 2;
      int ih = PF_ROW_BTN_H;
      int iw = door_w - 4 - vbw - 10;
      if (iw < 120) iw = 120;
      int vx = ix + iw + 10;
      if (record_stops) {
        pf_add_stop(ui, DP_PROFILE_ACT_VIEW_PLAYER, 0, ix, cy, iw, ih);
        pf_add_stop(ui, PF_INT_VIEW_SUBMIT, 0, vx, cy, vbw, ih);
      }
      if (cb && pal) {
        draw_outer_notched(cb, W, CH, ix, cy + sy_off, iw, ih, pal->paper, pal->blue);
        char qbuf[80];
        uint32_t qcol;
        if (ui->player_query[0]) {
          snprintf(qbuf, sizeof qbuf, "%s_", ui->player_query);
          qcol = pal->ink;
        } else {
          snprintf(qbuf, sizeof qbuf, "Player name");
          qcol = pal->dim;
        }
        dp_font_draw_clipped(cb, W, CH, ix + 12, cy + sy_off + dp_font_line_top(DP_FONT_15, ih),
                             iw - 24, DP_FONT_15, qcol, qbuf);
        int vhov = in_band && pf_pt_in(ui->hover_x, hy_band, vx, cy + sy_off, vbw, ih);
        pf_draw_btn(cb, W, CH, vx, cy + sy_off, vbw, ih, "View", ui->player_query[0] != '\0',
                    vhov, ui->mouse_down, pal);
      }
      cy += ih;
      if (view && view->input_mode == DP_UI_INPUT_PAD) {
        cy += 6;
        if (cb && pal) {
          pf_draw_centered_wrapped(cb, W, CH, door_x, cy + sy_off, door_w, 20, DP_FONT_13_5,
                                   pal->dim, "Requires keyboard");
        }
        cy += 20;
      }
    }

    if (view && view->drag_hover && cb && pal) {
      int dw = door_w - 4, dx = door_x + 2, dy = cy + 12 + sy_off;
      dp_ui_draw_notched_box(cb, W, CH, dx, dy, dw, 32, pal->hover, pal->blue, 2);
      const char *dm = "Drop .dpprofile archive to import";
      int dmw = dp_font_measure(DP_FONT_13_5, dm);
      dp_font_draw(cb, W, CH, dx + (dw - dmw) / 2, dy + dp_font_line_top(DP_FONT_13_5, 32),
                   DP_FONT_13_5, pal->ink, dm);
    }
    return cy + DP_TOK_FADE_TROPHIES_BOT_PX;
  }

  /* Signed-in view (#pf-in, 760px column) */
  int cy = pf_title_y(ui);
  const char *title = (view->player_name && view->player_name[0]) ? view->player_name : "Profile";
  ui->title_top = cy;
  ui->title_bot = cy + 32;
  if (cb && pal) {
    dp_font_draw(cb, W, CH, col_x, cy + sy_off + dp_font_line_top(DP_FONT_24, 32), DP_FONT_24, pal->ink, title);
  }
  cy += 32 + 6;

  char since[256];
  snprintf(since, sizeof since, "Signed in on %s",
           (view->server_url && view->server_url[0]) ? view->server_url : "dreamports.net");
  if (pf_has_custom_server(view)) {
    const char *rst_lbl = "Reset server";
    int rw = dp_font_measure(DP_FONT_13_5, rst_lbl) + 22;
    int rh = 28;
    int rx = col_x + col_w - rw;
    int stacked_rst = (col_w < rw + 180);
    if (stacked_rst) {
      if (cb && pal) {
        dp_font_draw_clipped(cb, W, CH, col_x, cy + sy_off + dp_font_line_top(DP_FONT_13_5, 20),
                             col_w, DP_FONT_13_5, pal->dim, since);
      }
      cy += 24;
      rx = col_x;
      if (record_stops) pf_add_stop(ui, DP_PROFILE_ACT_SERVER_RESET, 0, rx, cy, rw, rh);
      if (cb && pal) {
        int rhov = in_band && pf_pt_in(ui->hover_x, hy_band, rx, cy + sy_off, rw, rh);
        pf_draw_btn_sm(cb, W, CH, rx, cy + sy_off, rw, rh, rst_lbl, 0, rhov, ui->mouse_down, pal);
      }
      cy += rh + 12;
    } else {
      if (record_stops) pf_add_stop(ui, DP_PROFILE_ACT_SERVER_RESET, 0, rx, cy - 4, rw, rh);
      if (cb && pal) {
        dp_font_draw_clipped(cb, W, CH, col_x, cy + sy_off + dp_font_line_top(DP_FONT_13_5, 20),
                             rx - col_x - 12, DP_FONT_13_5, pal->dim, since);
        int rhov = in_band && pf_pt_in(ui->hover_x, hy_band, rx, cy - 4 + sy_off, rw, rh);
        pf_draw_btn_sm(cb, W, CH, rx, cy - 4 + sy_off, rw, rh, rst_lbl, 0, rhov, ui->mouse_down, pal);
      }
      cy += 28 + 10;
    }
  } else {
    if (cb && pal) {
      dp_font_draw_clipped(cb, W, CH, col_x, cy + sy_off + dp_font_line_top(DP_FONT_13_5, 20),
                           col_w, DP_FONT_13_5, pal->dim, since);
    }
    cy += 20 + 14;
  }

  {
    int sbh = pf_sync_banner_pass(ui, cb, W, CH, col_x, col_w, cy, sy_off, ui->sync_session_expired, pal, record_stops);
    if (sbh > 0) cy += sbh + 12;
  }

  if (ui->note[0]) {
    int n = pf_draw_wrapped(cb, W, CH, col_x, cy + sy_off, col_w, 20, DP_FONT_13_5,
                            pal ? (ui->note_is_error ? pal->err : pal->blue) : 0u, ui->note);
    cy += (n > 0 ? n : 1) * 20 + 12;
  }

  /* Sync achievements switch box (.set-list) */
  pf_row_spec sync_row = {
    "Sync achievements", "Joins unlocks both ways while signed in.", 2, NULL, view->sync_enabled, DP_PROFILE_ACT_SYNC_TOGGLE
  };
  cy += pf_box_pass(ui, cb, W, CH, col_x, col_w, cy, sy_off, &sync_row, 1, pal, record_stops);

  /* Achievements by game (matching ProfileCard.astro + profile.ts gameBlocks) */
  cy += 24;
  if (cb && pal) {
    dp_font_draw(cb, W, CH, col_x, cy + sy_off + dp_font_line_top(DP_FONT_16, 24), DP_FONT_16, pal->ink, "Achievements");
  }
  cy += 24 + 10;

  int any_ach_game = 0;
  if (view->catalog) {
    for (uint32_t gi = 0u; gi < view->catalog->count; gi++) {
      const dp_catalog_game *g = &view->catalog->games[gi];
      if (g->achievement_count == 0u) continue;
      any_ach_game = 1;
      int box_y = cy;
      int head_h = 46;
      int *earned_idx = NULL;
      int *item_y = NULL;
      pf_ach_metrics *metrics = NULL;
      int earned_n = 0;
      if (g->achievements && g->achievement_count > 0u) {
        size_t cap = (size_t)g->achievement_count;
        earned_idx = (int *)malloc(cap * sizeof(int));
        if (earned_idx) {
          for (uint32_t ai = 0u; ai < g->achievement_count; ai++) {
            if (g->achievements[ai].earned) earned_idx[earned_n++] = (int)ai;
          }
          for (int a = 0; a < earned_n; a++) {
            for (int b = a + 1; b < earned_n; b++) {
              if (g->achievements[earned_idx[b]].timestamp_ms > g->achievements[earned_idx[a]].timestamp_ms) {
                int t = earned_idx[a]; earned_idx[a] = earned_idx[b]; earned_idx[b] = t;
              }
            }
          }
        }
      }
      int ry = box_y + head_h;
      char none_txt[180];
      snprintf(none_txt, sizeof none_txt, "None yet. Play %.80s and they'll show up here.", g->title);
      if (earned_n > 0) {
        item_y = (int *)malloc((size_t)earned_n * sizeof(int));
        metrics = (pf_ach_metrics *)malloc((size_t)earned_n * sizeof(pf_ach_metrics));
        if (!item_y || !metrics) {
          free(item_y);
          free(metrics);
          item_y = NULL;
          metrics = NULL;
          earned_n = 0;
        }
      }
      if (earned_n == 0) {
        int nl = pf_draw_wrapped(NULL, 0, 0, 0, 0, col_w - 36, 20, DP_FONT_13_5, 0, none_txt);
        ry += 2 + 24 + (nl > 0 ? nl : 1) * 20;
      } else {
        for (int k = 0; k < earned_n; k++) {
          const dp_catalog_achievement *ac = &g->achievements[earned_idx[k]];
          ry += 2; /* 2px divider spacing above each item */
          pf_measure_ach_item(col_w, ac->title, ac->description, ac->timestamp_ms, &metrics[k]);
          item_y[k] = ry;
          ry += metrics[k].h;
        }
      }
      int bh = ry - box_y;
      char cnt[96];
      uint64_t pt_sec = pf_find_playtime_sec(ui, g->game_id);
      if (pt_sec > 0u) {
        char pt_str[32];
        pf_format_playtime(pt_sec, pt_str, sizeof pt_str);
        snprintf(cnt, sizeof cnt, "%s \xC2\xB7 %u/%u trophies", pt_str,
                 (unsigned)g->achievements_earned, (unsigned)g->achievement_count);
      } else {
        snprintf(cnt, sizeof cnt, "%u of %u", (unsigned)g->achievements_earned, (unsigned)g->achievement_count);
      }
      int cw = dp_font_measure(DP_FONT_13_5, cnt);
      int title_max = col_w - 36 - cw - 12;
      if (title_max < 80) title_max = 80;
      int tw_title = dp_font_measure(DP_FONT_15, g->title);
      if (tw_title > title_max) tw_title = title_max;
      if (record_stops) {
        pf_add_stop(ui, DP_PROFILE_ACT_GAME_TROPHIES, (int)gi, col_x + 18, box_y + 10, tw_title, 26);
      }
      if (cb && pal) {
        dp_ui_draw_notched_box(cb, W, CH, col_x + 2, box_y + sy_off, col_w - 4, bh, pal->paper, pal->line, 2);
        int ghov = in_band && pf_pt_in(ui->hover_x, hy_band, col_x + 18, box_y + 10 + sy_off, tw_title, 26);
        int gdy = (ghov && ui->mouse_down) ? 1 : 0;
        if (ghov) dp_ui_fill_rect(cb, W, CH, col_x + 14, box_y + 10 + sy_off, tw_title + 8, 26, pal->hover);
        int dy_t = box_y + sy_off + gdy + dp_font_line_top(DP_FONT_15, head_h);
        dp_font_draw_clipped(cb, W, CH, col_x + 18, dy_t, title_max, DP_FONT_15,
                             ghov ? pal->ink : pal->blue, g->title);
        dp_ui_fill_rect(cb, W, CH, col_x + 18, dy_t + dp_font_baseline(DP_FONT_15) + 3,
                        tw_title, ghov ? 2 : 1, pal->blue);
        dp_font_draw(cb, W, CH, col_x + col_w - 18 - cw, box_y + sy_off + dp_font_line_top(DP_FONT_13_5, head_h),
                     DP_FONT_13_5, pal->dim, cnt);
        if (earned_n == 0) {
          dp_ui_fill_rect(cb, W, CH, col_x + 2, box_y + head_h + sy_off, col_w - 4, 2, pal->line);
          pf_draw_wrapped(cb, W, CH, col_x + 18, box_y + head_h + 14 + sy_off, col_w - 36, 20, DP_FONT_13_5,
                          pal->dim, none_txt);
        } else {
          for (int k = 0; k < earned_n; k++) {
            const dp_catalog_achievement *ac = &g->achievements[earned_idx[k]];
            pf_draw_ach_item(cb, W, CH, col_x, col_w, item_y[k], sy_off,
                             ac->title, ac->description, &metrics[k], pal);
          }
        }
      }
      free(metrics);
      free(item_y);
      free(earned_idx);
      cy += bh + 12;
    }
  }
  if (!any_ach_game) {
    if (cb && pal) {
      dp_ui_draw_notched_box(cb, W, CH, col_x + 2, cy + sy_off, col_w - 4, 48, pal->paper, pal->line, 2);
      dp_font_draw(cb, W, CH, col_x + 18, cy + sy_off + dp_font_line_top(DP_FONT_13_5, 48),
                   DP_FONT_13_5, pal->dim, "No installed games with achievements yet.");
    }
    cy += 48 + 12;
  }

  /* Compact This device section */
  cy += 12;
  if (cb && pal) {
    dp_font_draw(cb, W, CH, col_x, cy + sy_off + dp_font_line_top(DP_FONT_16, 24), DP_FONT_16, pal->ink, "This device");
  }
  cy += 24 + 10;

  char exp_desc[128];
  snprintf(exp_desc, sizeof exp_desc, "%u save%s, %u troph%s (never includes game copies).",
           (unsigned)view->save_count, view->save_count == 1u ? "" : "s",
           (unsigned)view->achievement_count, view->achievement_count == 1u ? "y" : "ies");
  char ms_btn[48];
  snprintf(ms_btn, sizeof ms_btn, "Manage saves (%u)", (unsigned)pf_effective_save_count(ui, view));
  pf_row_spec dev_rows[5];
  dev_rows[0] = (pf_row_spec){ "Export profile", exp_desc, 0, "Export", 0, DP_PROFILE_ACT_EXPORT };
  dev_rows[1] = (pf_row_spec){
    "Import profile",
    view->drag_hover ? "Drop .dpprofile archive to import." : "Merge a .dpprofile file, or drop one here.",
    0, "Import", 0, DP_PROFILE_ACT_IMPORT
  };
  dev_rows[2] = (pf_row_spec){
    "Saves", "Back up, restore, or export each game's save file.",
    0, ms_btn, 0, PF_INT_OPEN_SAVES
  };
  dev_rows[3] = (pf_row_spec){
    "Get games", "Browse and install signed Dreamport releases.", 0, "Get games", 0, DP_PROFILE_ACT_GET_GAMES
  };
  dev_rows[4] = (pf_row_spec){
    "View a player",
    (view->input_mode == DP_UI_INPUT_PAD) ? "Requires keyboard." : "Type a player name and press Enter.",
    3, NULL, 0, DP_PROFILE_ACT_VIEW_PLAYER
  };
  cy += pf_box_pass(ui, cb, W, CH, col_x, col_w, cy, sy_off, dev_rows, 5, pal, record_stops);

  /* Footer .card-note links or inline Sign out confirmation */
  cy += 18;
  if (ui->confirm_sign_out) {
    cy += pf_signout_confirm_pass(ui, cb, W, CH, col_x, col_w, cy, sy_off, pal, record_stops);
  } else {
    static const char *const FOOT_LBLS[3] = { "Sync now", "Sign out", "Your privacy" };
    static const int FOOT_ACTS[3] = { DP_PROFILE_ACT_SYNC_NOW, DP_PROFILE_ACT_SIGN_OUT, DP_PROFILE_ACT_PRIVACY };
    cy += pf_draw_link_row(ui, cb, W, CH, col_x, col_w, cy, sy_off, 0, FOOT_LBLS, FOOT_ACTS, 3, pal, record_stops);
  }
  return cy + DP_TOK_FADE_TROPHIES_BOT_PX;
}

static void pf_draw_back(const dp_profile_ui *ui, const dp_profile_view *view, int W, int H,
                         const dp_theme_palette *pal, uint32_t *fb) {
  dp_ui_input_mode mode = view ? view->input_mode : DP_UI_INPUT_KEYS;
  int back_hov = pf_pt_in(ui->hover_x, ui->hover_y, ui->last_back_x, ui->last_back_y,
                          ui->last_back_w, ui->last_back_h);
  int bdy = (back_hov && ui->mouse_down) ? 2 : 0;
  dp_ui_draw_corner_for(fb, W, H, ui->last_back_x, ui->last_back_y + bdy, ui->last_back_w, ui->last_back_h,
                        DP_HINT_BACK, mode, DP_ICON_BACK, pal->ink, back_hov, pal->line, pal);
  if (ui->keyed && ui->focus_back) {
    dp_ui_draw_outline(fb, W, H, ui->last_back_x + 2, ui->last_back_y + bdy + 2,
                       ui->last_back_w - 4, ui->last_back_h - 4,
                       DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
  }
}

/* the logo and the sound's button, which stay where they stand while the view comes and goes */
static void pf_draw_corners(const dp_profile_ui *ui, const dp_profile_view *view, int W, int H, int top_h,
                            const dp_theme_palette *pal, uint32_t *fb) {
  dp_logo_pose pose = view ? view->logo_pose : DP_LOGO_POSE_LEAP;
  dp_logo_colour colour = view ? view->logo_colour : DP_LOGO_COLOUR_DEEP;
  int snd = view ? view->menu_sounds : 0;
  dp_ui_input_mode mode = view ? view->input_mode : DP_UI_INPUT_KEYS;
  dp_mark_draw(fb, W, H, DP_TOK_BAR_MARK_X, (top_h - DP_TOK_BAR_MARK_PX) / 2, DP_TOK_BAR_MARK_PX, pose, colour, ui->theme_mode, 1);
  dp_ui_status_box st = ui->last_status;
  int snd_hov = pf_pt_in(ui->hover_x, ui->hover_y, st.x, st.y, st.w, st.h);
  if (snd_hov && ui->mouse_down) st.y += 2;
  dp_ui_draw_status_for(fb, W, H, &st, top_h, snd, snd_hov, mode, pal);
}

static void pf_draw_bars(
  const dp_profile_ui *ui,
  const dp_profile_view *view,
  int W, int H, int top_h, int bot_h,
  const dp_theme_palette *pal,
  uint32_t *fb
) {
  pf_draw_corners(ui, view, W, H, top_h, pal, fb);
  pf_draw_back(ui, view, W, H, pal, fb);
  (void)bot_h;
}

void dp_profile_ui_init(dp_profile_ui *ui) {
  if (!ui) return;
  memset(ui, 0, sizeof *ui);
  ui->last_sound = -1;
  ui->selected_game_idx = -1;
  ui->selected_save_idx = -1;
  ui->confirm_restore_idx = -1;
  ui->hover_x = -1;
  ui->hover_y = -1;
  ui->theme_pref = DP_THEME_SYSTEM;
  ui->theme_mode = DP_THEME_MODE_LIGHT;
  ui->motion = DP_MOTION_FULL;
  ui->soft_flow = -1;
}

void dp_profile_ui_free(dp_profile_ui *ui) {
  if (!ui) return;
  dp_canvas_close(ui->dyn_pixels);
  dp_canvas_close(ui->pixels);
  dp_ui_underlay_free(&ui->under_pics);
  free(ui->dyn_pixels);
  ui->dyn_pixels = NULL;
  ui->dyn_cap = 0;
  free(ui->bare_pixels);
  ui->bare_pixels = NULL;
  free(ui->underlay_pixels);
  ui->underlay_pixels = NULL;
  ui->underlay_w = ui->underlay_h = 0;
  free(ui->layer_pixels);
  ui->layer_pixels = NULL;
  ui->layer_cap = 0;
  free(ui->base_pixels);
  ui->base_pixels = NULL;
  ui->base_cap = 0;
  free(ui->stop_act);
  ui->stop_act = NULL;
  ui->stop_arg = NULL;
  ui->stop_x = NULL;
  ui->stop_y = NULL;
  ui->stop_w = NULL;
  ui->stop_h = NULL;
  ui->stop_cap = 0;
  ui->stop_count = 0;
  free(ui->save_items);
  ui->save_items = NULL;
  ui->save_item_count = 0u;
  ui->save_item_cap = 0u;
  free(ui->playtime_items);
  ui->playtime_items = NULL;
  ui->playtime_count = 0u;
  ui->playtime_cap = 0u;
  dp_ui_bg_cache_free(&ui->bg_cache);
  dp_ui_fade_buf_free(&ui->fade_buf);
}

static void pf_refresh_scroll_bounds(dp_profile_ui *ui) {
  int W = 0, H = 0;
  pf_dims(ui, &W, &H);
  int small = W < DP_TOK_BP_NARROW_W;
  int top_h = small ? DP_TOK_TOP_BAR_NARROW_H : DP_TOK_TOP_BAR_H;
  int bot_h = small ? DP_TOK_BOT_BAR_NARROW_H : DP_TOK_BOT_BAR_H;
  int band_h = H - top_h - bot_h;
  if (band_h < 80) band_h = 80;
  ui->last_band_y = top_h;
  ui->last_band_h = band_h;
  if (ui->last_content_h > 0) {
    ui->max_scroll = ui->last_content_h > band_h ? (ui->last_content_h - band_h) : 0;
  }
  pf_sync_scroll_vis(ui);
}

void dp_profile_ui_set_viewport(dp_profile_ui *ui, int w, int h) {
  if (!ui) return;
  if (w < 320) w = 320;
  if (h < 240) h = 240;
  ui->vp_w = w;
  ui->vp_h = h;
  pf_refresh_scroll_bounds(ui);
}

void dp_profile_ui_set_theme(dp_profile_ui *ui, dp_theme_pref pref, dp_theme_mode mode) {
  if (!ui) return;
  ui->theme_pref = pref;
  ui->theme_mode = mode;
}

void dp_profile_ui_set_keyed(dp_profile_ui *ui, int keyed) {
  if (!ui) return;
  ui->keyed = keyed ? 1 : 0;
}

void dp_profile_ui_set_motion(dp_profile_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  ui->motion = motion;
  if (motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)ui->scroll_px;
    ui->last_scroll_target = ui->scroll_px;
  }
}

int dp_profile_ui_last_sound(const dp_profile_ui *ui) {
  return ui ? ui->last_sound : -1;
}

void dp_profile_ui_set_note(dp_profile_ui *ui, const char *note, int is_error) {
  if (!ui) return;
  snprintf(ui->note, sizeof ui->note, "%s", note ? note : "");
  ui->note_is_error = is_error ? 1 : 0;
}

void dp_profile_ui_set_sync_status(
  dp_profile_ui *ui,
  int session_expired,
  uint32_t pending_unlocks,
  const char *status_text
) {
  if (!ui) return;
  ui->sync_session_expired = session_expired ? 1 : 0;
  ui->sync_pending_unlocks = pending_unlocks;
  snprintf(ui->sync_status, sizeof ui->sync_status, "%s", status_text ? status_text : "");
}

int dp_profile_ui_is_animating(const dp_profile_ui *ui) {
  if (!ui) return 0;
  if (ui->view_phase == 1 || ui->view_phase == 2) return 1;
  if (ui->soft_ms > 0u) return 1;
  if (ui->motion != DP_MOTION_CALM && ui->scroll_ticked &&
      fabs(ui->scroll_vis - (double)ui->scroll_px) > 0.5) {
    return 1;
  }
  return 0;
}

void dp_profile_ui_set_subview(dp_profile_ui *ui, dp_profile_subview subview) {
  if (!ui) return;
  if (subview != DP_PROFILE_VIEW_OWN && subview != DP_PROFILE_VIEW_PLAYER && subview != DP_PROFILE_VIEW_SAVES) {
    subview = DP_PROFILE_VIEW_OWN;
  }
  dp_profile_subview prev = ui->subview;
  if (prev == DP_PROFILE_VIEW_OWN && subview != DP_PROFILE_VIEW_OWN) {
    ui->return_focus = ui->focus;
    ui->return_scroll = ui->scroll_px;
    ui->return_focus_back = ui->focus_back;
    ui->subview = subview;
    ui->is_player = (subview == DP_PROFILE_VIEW_PLAYER) ? 1 : 0;
    ui->focus = 0;
    ui->focus_back = 0;
    ui->scroll_px = 0;
    ui->scroll_vis = 0.0;
    ui->last_scroll_target = 0;
  } else if (prev != DP_PROFILE_VIEW_OWN && subview == DP_PROFILE_VIEW_OWN) {
    ui->subview = DP_PROFILE_VIEW_OWN;
    ui->is_player = 0;
    ui->focus = ui->return_focus;
    ui->focus_back = ui->return_focus_back;
    ui->scroll_px = ui->return_scroll;
    ui->scroll_vis = (double)ui->scroll_px;
    ui->last_scroll_target = ui->scroll_px;
  } else {
    ui->subview = subview;
    ui->is_player = (subview == DP_PROFILE_VIEW_PLAYER) ? 1 : 0;
    ui->focus = 0;
    ui->focus_back = 0;
    ui->scroll_px = 0;
    ui->scroll_vis = 0.0;
    ui->last_scroll_target = 0;
  }
  ui->lookup_editing = 0;
  ui->confirm_sign_out = 0;
  ui->confirm_restore_idx = -1;
  ui->confirm_restore_choice = 0;
}

void dp_profile_ui_set_player_mode(dp_profile_ui *ui, int is_player) {
  dp_profile_ui_set_subview(ui, is_player ? DP_PROFILE_VIEW_PLAYER : DP_PROFILE_VIEW_OWN);
}

void dp_profile_ui_set_saves(dp_profile_ui *ui, const dp_profile_save_item *items, uint32_t count) {
  if (!ui) return;
  if (!items || count == 0u) {
    ui->save_item_count = 0u;
    ui->confirm_restore_idx = -1;
    return;
  }
  if (count > ui->save_item_cap) {
    dp_profile_save_item *nb = (dp_profile_save_item *)realloc(ui->save_items, (size_t)count * sizeof(*nb));
    if (!nb) return;
    ui->save_items = nb;
    ui->save_item_cap = count;
  }
  memcpy(ui->save_items, items, (size_t)count * sizeof(*items));
  ui->save_item_count = count;
  if (ui->confirm_restore_idx >= (int)count) {
    ui->confirm_restore_idx = -1;
  }
}

void dp_profile_ui_set_playtimes(dp_profile_ui *ui, const dp_profile_playtime_item *items, uint32_t count) {
  if (!ui) return;
  if (!items || count == 0u) {
    ui->playtime_count = 0u;
    return;
  }
  if (count > ui->playtime_cap) {
    dp_profile_playtime_item *nb = (dp_profile_playtime_item *)realloc(ui->playtime_items, (size_t)count * sizeof(*nb));
    if (!nb) return;
    ui->playtime_items = nb;
    ui->playtime_cap = count;
  }
  memcpy(ui->playtime_items, items, (size_t)count * sizeof(*items));
  ui->playtime_count = count;
}

void dp_profile_ui_set_mouse_down(dp_profile_ui *ui, int mouse_down) {
  if (!ui) return;
  ui->mouse_down = mouse_down ? 1 : 0;
}

void dp_profile_ui_begin_open(
  dp_profile_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
) {
  if (!ui) return;
  ui->motion = motion;
  ui->anim_motion = motion;
  ui->view_phase = 1;
  ui->view_ms = 0u;
  ui->open_ms = 0u;
  ui->replacing = 0;
  if (underlay && w > 0 && h > 0) {
    size_t n = (size_t)w * (size_t)h;
    dp_canvas_settle(underlay);
    dp_ui_underlay_changed(&ui->under_pics);
    uint32_t *cp = (uint32_t *)realloc(ui->underlay_pixels, n * sizeof(uint32_t));
    if (cp) {
      memcpy(cp, underlay, n * sizeof(uint32_t));
      ui->underlay_pixels = cp;
      ui->underlay_w = w;
      ui->underlay_h = h;
    }
  }
}

void dp_profile_ui_set_bare_underlay(dp_profile_ui *ui, const uint32_t *bare, int w, int h) {
  if (!ui) return;
  if (bare) dp_canvas_settle(bare);
  dp_ui_underlay_changed(&ui->under_pics);
  free(ui->bare_pixels);
  ui->bare_pixels = NULL;
  if (!bare || w <= 0 || h <= 0 || w != ui->underlay_w || h != ui->underlay_h) return;
  size_t n = (size_t)w * (size_t)h;
  ui->bare_pixels = (uint32_t *)malloc(n * sizeof(uint32_t));
  if (ui->bare_pixels) memcpy(ui->bare_pixels, bare, n * sizeof(uint32_t));
}

void dp_profile_ui_begin_close(dp_profile_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  if (ui->view_phase == 2 || ui->view_phase == 3) return;
  ui->motion = motion;
  ui->anim_motion = motion;
  ui->labels_from = (ui->view_phase == 1 && !ui->replacing) ? dp_ui_labels_open_level(ui->view_ms) : 0.0;
  ui->open_ms = (ui->view_phase == 1) ? ui->view_ms : VIEW_OPEN_ALL_MS;
  ui->view_phase = 2;
  ui->view_ms = 0u;
}

void dp_profile_ui_begin_replace(dp_profile_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  ui->motion = motion;
  ui->anim_motion = motion;
  ui->view_phase = 1;
  ui->view_ms = 0u;
  ui->open_ms = 0u;
  ui->replacing = 1;
}

void dp_profile_ui_tick(dp_profile_ui *ui, uint32_t dt_ms) {
  if (!ui) return;
  ui->scroll_ticked = 1;
  (void)dp_ui_smooth_scroll_step(&ui->scroll_vis, (double)ui->scroll_px, dt_ms, ui->motion == DP_MOTION_CALM);
  if (ui->soft_ms > 0u) {
    ui->soft_ms += dt_ms;
    if (ui->soft_ms > PF_SOFT_MS) ui->soft_ms = 0u;
  }
  if (ui->view_phase == 0 || ui->view_phase == 3) return;
  ui->view_ms += dt_ms;
  int calm = (ui->anim_motion == DP_MOTION_CALM);
  if (ui->view_phase == 1 &&
      ui->view_ms >= dp_ui_view_parts_in_ms(ui->replacing ? 2 : 3, ui->anim_motion, ui->replacing)) {
    ui->view_phase = 0;
  } else if (ui->view_phase == 2 && ui->view_ms >= (calm ? VIEW_CALM_OUT_MS : VIEW_PART_OUT_MS)) {
    ui->view_phase = 3;
  }
}

int dp_profile_ui_close_done(const dp_profile_ui *ui) {
  return ui && ui->view_phase == 3;
}

void dp_profile_ui_text_input(dp_profile_ui *ui, const char *utf8_text, int backspace) {
  if (!ui || !ui->lookup_editing) return;
  size_t len = strlen(ui->player_query);
  if (backspace && len > 0u) {
    ui->player_query[len - 1u] = '\0';
    len--;
  }
  if (utf8_text) {
    for (const char *p = utf8_text; *p && len + 1u < sizeof(ui->player_query); p++) {
      unsigned char c = (unsigned char)*p;
      if (isalnum(c) || c == '-' || c == '_') {
        ui->player_query[len++] = (char)c;
        ui->player_query[len] = '\0';
      }
    }
  }
}

static int pf_scroll_by(dp_profile_ui *ui, int dy, int immediate) {
  if (!ui || dy == 0) return 0;
  pf_refresh_scroll_bounds(ui);
  int next = ui->scroll_px + dy;
  if (next < 0) next = 0;
  if (next > ui->max_scroll) next = ui->max_scroll;
  if (next == ui->scroll_px) return 0;
  pf_set_scroll_target(ui, next);
  if (immediate) {
    ui->scroll_vis = (double)ui->scroll_px;
    ui->last_scroll_target = ui->scroll_px;
  }
  return 1;
}

int dp_profile_ui_scroll_pixels(dp_profile_ui *ui, int dy) {
  return pf_scroll_by(ui, dy, 1);
}

int dp_profile_ui_scroll_wheel(dp_profile_ui *ui, int wheel_y) {
  if (!ui || wheel_y == 0) return 0;
  return pf_scroll_by(ui, wheel_y > 0 ? -PF_WHEEL_STEP : PF_WHEEL_STEP, 0);
}

static void pf_layout_bars(dp_profile_ui *ui, const dp_profile_view *view, int W, int H, int *out_top, int *out_bot, int *out_col_x, int *out_col_w) {
  int small = W < DP_TOK_BP_NARROW_W;
  int top_h = small ? DP_TOK_TOP_BAR_NARROW_H : DP_TOK_TOP_BAR_H;
  int bot_h = small ? DP_TOK_BOT_BAR_NARROW_H : DP_TOK_BOT_BAR_H;
  int band_h = H - top_h - bot_h;
  if (band_h < 80) band_h = 80;
  int max_w = W < DP_TOK_COL_MAX_W ? W : DP_TOK_COL_MAX_W;
  int pad = W <= DP_TOK_BP_PHONE_W ? DP_TOK_COL_PAD_PHONE_X : DP_TOK_COL_PAD_X;
  int col_x = (W - max_w) / 2 + pad;
  int col_w = max_w - pad * 2;
  if (col_w < 200) col_w = 200;
  ui->last_band_y = top_h;
  ui->last_band_h = band_h;
  ui->last_back_x = DP_TOK_COL_PAD_NARROW_X;
  ui->last_back_h = DP_TOK_CORNER_H;
  ui->last_back_y = H - bot_h + (bot_h - ui->last_back_h) / 2;
  dp_ui_input_mode mode = view ? view->input_mode : DP_UI_INPUT_KEYS;
  ui->last_back_w = dp_ui_corner_width_for(DP_HINT_BACK, mode);
  dp_ui_status_layout_for(W, top_h, view ? view->pad_connected : 0, mode, &ui->last_status);
  *out_top = top_h;
  *out_bot = bot_h;
  *out_col_x = col_x;
  *out_col_w = col_w;
}

static void pf_render_content_into(
  dp_profile_ui *ui,
  const dp_profile_view *view,
  const dp_player_view *player,
  uint32_t *fb,
  int W, int H, int top_h, int bot_h, int col_x, int col_w,
  const dp_theme_palette *pal
) {
  int CH = ui->last_band_h;
  int vis_scroll = pf_vis_scroll(ui);
  int fade_top = (vis_scroll > 0) ? DP_TOK_FADE_TROPHIES_TOP_PX : 0;
  int fade_bot = (ui->max_scroll > 0 && vis_scroll < ui->max_scroll) ? DP_TOK_FADE_TROPHIES_BOT_PX : 0;
  if (fade_top > 0 || fade_bot > 0) {
    dp_ui_fade_capture(&ui->fade_buf, fb, W, H, col_x - 6, top_h, col_w + 12, CH, fade_top, fade_bot);
  }
  uint32_t *cb = fb + (size_t)top_h * (size_t)W;
  (void)pf_content_pass(ui, view, player, cb, W, CH, col_x, col_w, -vis_scroll, pal, 0);
  if (ui->keyed && !ui->focus_back && ui->focus >= 0 && ui->focus < ui->stop_count) {
    dp_ui_draw_outline(cb, W, CH, ui->stop_x[ui->focus], ui->stop_y[ui->focus] - vis_scroll,
                       ui->stop_w[ui->focus], ui->stop_h[ui->focus],
                       DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
  }
  if (fade_top > 0 || fade_bot > 0) {
    dp_ui_fade_apply(&ui->fade_buf, fb, W, H, col_x - 6, top_h, col_w + 12, CH, fade_top, fade_bot);
  }
  pf_draw_bars(ui, view, W, H, top_h, bot_h, pal, fb);
}

void dp_profile_ui_render(
  dp_profile_ui *ui,
  const dp_profile_view *view,
  const dp_player_view *player,
  dp_frame *out_frame
) {
  if (!ui) return;
  int W = 0, H = 0, top_h = 0, bot_h = 0, col_x = 0, col_w = 0;
  pf_dims(ui, &W, &H);
  pf_layout_bars(ui, view, W, H, &top_h, &bot_h, &col_x, &col_w);

  int content_h = pf_content_pass(ui, view, player, NULL, 0, 0, col_x, col_w, 0, NULL, 1);
  ui->last_content_h = content_h;
  ui->max_scroll = content_h > ui->last_band_h ? (content_h - ui->last_band_h) : 0;
  pf_sync_scroll_vis(ui);
  if (ui->stop_count == 0) {
    ui->focus = 0;
    ui->focus_back = 1;
  } else {
    if (ui->focus >= ui->stop_count) ui->focus = ui->stop_count - 1;
    if (ui->focus < 0) ui->focus = 0;
  }

  uint32_t *fb = pf_fb(ui, W, H);
  (void)dp_canvas_begin(fb, W, H);
  const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);
  dp_ui_draw_page_bg(fb, W, H, pal, ui->theme_mode, &ui->bg_cache);

  /* the way in giving way to a sign-in's waiting words, or those words to the way in, comes in softly
     (.card-profile[data-state='wait'] .pf-status and pf-soft); the first frame shows what is there at once */
  int signed_in = view && view->signed_in;
  int flow_now = (ui->subview == DP_PROFILE_VIEW_OWN && !ui->is_player && view && !signed_in) ? view->flow_kind : -2;
  if (ui->soft_flow != -1 && flow_now != ui->soft_flow && flow_now != -2 && ui->soft_flow != -2) ui->soft_ms = 1u;
  ui->soft_flow = flow_now;

  int vis_scroll = pf_vis_scroll(ui);
  int need = W * H;
  int animating = (ui->view_phase == 1 || ui->view_phase == 2 || ui->view_phase == 3);
  int listed = dp_canvas_on(fb);
  if (!animating) {
    if (listed) {
      if (ui->soft_ms > 0u) {
        double t = (double)(ui->soft_ms - 1u) / (double)PF_SOFT_MS;
        double e = pf_bezier(0.0, 0.0, 0.58, 1.0, t > 1.0 ? 1.0 : t);
        int a = (int)(e * 255.0 + 0.5);
        if (a > 255) a = 255;
        /* with the 4 px around them, as the boxes' borders reach past their rows; nothing else stands that close */
        int y0 = top_h + ui->soft_top - 4 - vis_scroll, y1 = top_h + ui->soft_bot + 4 - vis_scroll;
        if (y0 < top_h) y0 = top_h;
        if (y1 > top_h + ui->last_band_h) y1 = top_h + ui->last_band_h;
        int kept = (a < 255 && y1 > y0) ? dp_canvas_keep(fb, 0, y0, W, y1 - y0) : 0;
        pf_render_content_into(ui, view, player, fb, W, H, top_h, bot_h, col_x, col_w, pal);
        if (kept) {
          dp_canvas_mix(fb, 0, y0, W, y1 - y0, 255 - a);
          dp_canvas_drop(fb);
        }
      } else {
        pf_render_content_into(ui, view, player, fb, W, H, top_h, bot_h, col_x, col_w, pal);
      }
    } else {
      if (ui->base_cap < need) {
        uint32_t *bp = (uint32_t *)realloc(ui->base_pixels, (size_t)need * sizeof(uint32_t));
        if (bp) { ui->base_pixels = bp; ui->base_cap = need; }
      }
      int soft = ui->soft_ms > 0u && ui->base_pixels && ui->base_cap >= need;
      if (soft) memcpy(ui->base_pixels, fb, (size_t)need * sizeof(uint32_t));
      pf_render_content_into(ui, view, player, fb, W, H, top_h, bot_h, col_x, col_w, pal);
      if (soft) {
        double t = (double)(ui->soft_ms - 1u) / (double)PF_SOFT_MS;
        double e = pf_bezier(0.0, 0.0, 0.58, 1.0, t > 1.0 ? 1.0 : t);
        uint8_t a = (uint8_t)(e * 255.0 + 0.5);
        /* with the 4 px around them, as the boxes' borders reach past their rows; nothing else stands that close */
        int y0 = top_h + ui->soft_top - 4 - vis_scroll, y1 = top_h + ui->soft_bot + 4 - vis_scroll;
        if (y0 < top_h) y0 = top_h;
        if (y1 > top_h + ui->last_band_h) y1 = top_h + ui->last_band_h;
        for (int y = y0; y < y1; y++) {
          uint32_t *row = fb + (size_t)y * (size_t)W;
          const uint32_t *under = ui->base_pixels + (size_t)y * (size_t)W;
          for (int x = 0; x < W; x++) {
            if (row[x] != under[x]) row[x] = pf_blend(under[x], row[x], a);
          }
        }
      }
    }
  } else {
    int calm = (ui->anim_motion == DP_MOTION_CALM);
    if (!listed) {
      if (ui->base_cap < need) {
        uint32_t *bp = (uint32_t *)realloc(ui->base_pixels, (size_t)need * sizeof(uint32_t));
        if (bp) { ui->base_pixels = bp; ui->base_cap = need; }
      }
      if (ui->layer_cap < need) {
        uint32_t *lp = (uint32_t *)realloc(ui->layer_pixels, (size_t)need * sizeof(uint32_t));
        if (lp) { ui->layer_pixels = lp; ui->layer_cap = need; }
      }
    }
    /* the menu fades under it, except while it takes another view's place, which went at once */
    if (ui->underlay_pixels && ui->underlay_w == W && ui->underlay_h == H && !(ui->replacing && ui->view_phase == 1)) {
      double p = (ui->view_phase == 1)
        ? (double)ui->view_ms / (double)(calm ? VIEW_CALM_IN_MS : VIEW_MENU_FADE_MS)
        : (double)ui->view_ms / (double)(calm ? VIEW_CALM_OUT_MS : VIEW_PART_OUT_MS);
      if (p > 1.0) p = 1.0;
      double m_alpha = (ui->view_phase == 1) ? (1.0 - p) : p;
      /* the labels behind the menu go over 0.3 s and come back once the menu does, as the site's .labels do */
      double labels = ui->view_phase == 1 ? dp_ui_labels_open_level(ui->view_ms)
        : dp_ui_labels_close_level(ui->view_ms, ui->anim_motion, ui->labels_from);
      if (listed) {
        dp_ui_underlay_draw(&ui->under_pics, fb, W, H, ui->underlay_pixels, ui->bare_pixels, 0, 0, 0,
                            (int)(m_alpha * 255.0 + 0.5), (int)(labels * 255.0 + 0.5));
      } else {
        dp_ui_view_underlay_mix(fb, ui->underlay_pixels, ui->bare_pixels, (size_t)need, m_alpha, labels);
      }
    }
    /* its parts come in one after another, as the site's viewIn() brings .card-title, .pf-body and .view-bar, and
       leave together; the logo and the sound's button stay where they stand */
    if (listed) {
      if (ui->view_phase != 3) {
        int CH = ui->last_band_h;
        int fade_top = (vis_scroll > 0) ? DP_TOK_FADE_TROPHIES_TOP_PX : 0;
        int fade_bot = (ui->max_scroll > 0 && vis_scroll < ui->max_scroll) ? DP_TOK_FADE_TROPHIES_BOT_PX : 0;
        int band0 = top_h, band1 = top_h + CH;
        int ty0 = top_h + ui->title_top - vis_scroll, ty1 = top_h + ui->title_bot - vis_scroll;
        if (ty0 < band0) ty0 = band0;
        if (ty1 > band1) ty1 = band1;
        if (ty1 < ty0) ty1 = ty0;
        int dy = 0;
        double alpha = 1.0;
        (void)dp_canvas_group_begin(fb);
        if (fade_top > 0 || fade_bot > 0) {
          dp_ui_fade_capture(&ui->fade_buf, fb, W, H, col_x - 6, top_h, col_w + 12, CH, fade_top, fade_bot);
        }
        uint32_t *cb = fb + (size_t)top_h * (size_t)W;
        (void)pf_content_pass(ui, view, player, cb, W, CH, col_x, col_w, -vis_scroll, pal, 0);
        if (ui->keyed && !ui->focus_back && ui->focus >= 0 && ui->focus < ui->stop_count) {
          dp_ui_draw_outline(cb, W, CH, ui->stop_x[ui->focus], ui->stop_y[ui->focus] - vis_scroll,
                             ui->stop_w[ui->focus], ui->stop_h[ui->focus],
                             DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
        }
        if (fade_top > 0 || fade_bot > 0) {
          dp_ui_fade_apply(&ui->fade_buf, fb, W, H, col_x - 6, top_h, col_w + 12, CH, fade_top, fade_bot);
        }
        dp_ui_view_part_pose(ui->view_phase, ui->view_ms, ui->open_ms, ui->anim_motion, ui->replacing, 0, W, H, &dy, &alpha);
        int op = (int)((alpha > 1.0 ? 1.0 : alpha) * 255.0 + 0.5);
        if (op > 255) op = 255;
        if (op > 0 && ty1 > ty0) dp_canvas_group_put(fb, 0, ty0, W, ty1 - ty0, 0, dy, op);
        dp_ui_view_part_pose(ui->view_phase, ui->view_ms, ui->open_ms, ui->anim_motion, ui->replacing, 1, W, H, &dy, &alpha);
        op = (int)((alpha > 1.0 ? 1.0 : alpha) * 255.0 + 0.5);
        if (op > 255) op = 255;
        if (op > 0) {
          if (ty0 > band0) dp_canvas_group_put(fb, 0, band0, W, ty0 - band0, 0, dy, op);
          if (band1 > ty1) dp_canvas_group_put(fb, 0, ty1, W, band1 - ty1, 0, dy, op);
        }
        dp_canvas_group_end(fb);
        /* Back: the third part, or, as the view takes another's place, where it already stood */
        if (ui->replacing && ui->view_phase == 1) {
          dy = 0;
          alpha = 1.0;
        } else if (ui->replacing) {
          dp_ui_view_part_pose(2, ui->view_ms, VIEW_OPEN_ALL_MS, ui->anim_motion, 0, 2, W, H, &dy, &alpha);
        } else {
          dp_ui_view_part_pose(ui->view_phase, ui->view_ms, ui->open_ms, ui->anim_motion, 0, 2, W, H, &dy, &alpha);
        }
        if (alpha > 0.004) {
          op = (int)((alpha > 1.0 ? 1.0 : alpha) * 255.0 + 0.5);
          if (op > 255) op = 255;
          if (op > 0 && H > band1) {
            (void)dp_canvas_group_begin(fb);
            pf_draw_back(ui, view, W, H, pal, fb);
            dp_canvas_group_put(fb, 0, band1, W, H - band1, 0, dy, op);
            dp_canvas_group_end(fb);
          }
        }
      }
    } else if (ui->layer_pixels && ui->base_pixels && ui->base_cap >= need && ui->view_phase != 3) {
      memcpy(ui->base_pixels, fb, (size_t)need * sizeof(uint32_t));
      memcpy(ui->layer_pixels, fb, (size_t)need * sizeof(uint32_t));
      int CH = ui->last_band_h;
      int fade_top = (vis_scroll > 0) ? DP_TOK_FADE_TROPHIES_TOP_PX : 0;
      int fade_bot = (ui->max_scroll > 0 && vis_scroll < ui->max_scroll) ? DP_TOK_FADE_TROPHIES_BOT_PX : 0;
      if (fade_top > 0 || fade_bot > 0) {
        dp_ui_fade_capture(&ui->fade_buf, ui->layer_pixels, W, H, col_x - 6, top_h, col_w + 12, CH, fade_top, fade_bot);
      }
      uint32_t *cb = ui->layer_pixels + (size_t)top_h * (size_t)W;
      (void)pf_content_pass(ui, view, player, cb, W, CH, col_x, col_w, -vis_scroll, pal, 0);
      if (ui->keyed && !ui->focus_back && ui->focus >= 0 && ui->focus < ui->stop_count) {
        dp_ui_draw_outline(cb, W, CH, ui->stop_x[ui->focus], ui->stop_y[ui->focus] - vis_scroll,
                           ui->stop_w[ui->focus], ui->stop_h[ui->focus],
                           DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
      }
      if (fade_top > 0 || fade_bot > 0) {
        dp_ui_fade_apply(&ui->fade_buf, ui->layer_pixels, W, H, col_x - 6, top_h, col_w + 12, CH, fade_top, fade_bot);
      }
      int band0 = top_h, band1 = top_h + CH;
      int ty0 = top_h + ui->title_top - vis_scroll, ty1 = top_h + ui->title_bot - vis_scroll;
      if (ty0 < band0) ty0 = band0;
      if (ty1 > band1) ty1 = band1;
      if (ty1 < ty0) ty1 = ty0;
      int dy = 0;
      double alpha = 1.0;
      dp_ui_view_part_pose(ui->view_phase, ui->view_ms, ui->open_ms, ui->anim_motion, ui->replacing, 0, W, H, &dy, &alpha);
      dp_ui_view_part_over(fb, ui->layer_pixels, ui->base_pixels, W, H, ty0, ty1, dy, alpha);
      dp_ui_view_part_pose(ui->view_phase, ui->view_ms, ui->open_ms, ui->anim_motion, ui->replacing, 1, W, H, &dy, &alpha);
      dp_ui_view_part_over(fb, ui->layer_pixels, ui->base_pixels, W, H, band0, ty0, dy, alpha);
      dp_ui_view_part_over(fb, ui->layer_pixels, ui->base_pixels, W, H, ty1, band1, dy, alpha);
      /* Back: the third part, or, as the view takes another's place, where it already stood */
      if (ui->replacing && ui->view_phase == 1) {
        dy = 0;
        alpha = 1.0;
      } else if (ui->replacing) {
        dp_ui_view_part_pose(2, ui->view_ms, VIEW_OPEN_ALL_MS, ui->anim_motion, 0, 2, W, H, &dy, &alpha);
      } else {
        dp_ui_view_part_pose(ui->view_phase, ui->view_ms, ui->open_ms, ui->anim_motion, 0, 2, W, H, &dy, &alpha);
      }
      if (alpha > 0.004) {
        memcpy(ui->layer_pixels, ui->base_pixels, (size_t)need * sizeof(uint32_t));
        pf_draw_back(ui, view, W, H, pal, ui->layer_pixels);
        dp_ui_view_part_over(fb, ui->layer_pixels, ui->base_pixels, W, H, band1, H, dy, alpha);
      }
    }
    pf_draw_corners(ui, view, W, H, top_h, pal, fb);
  }

  if (out_frame) {
    out_frame->pixels = fb;
    out_frame->width = W;
    out_frame->height = H;
    out_frame->stride_pixels = W;
  }
}

static void pf_ensure_visible(dp_profile_ui *ui, int idx) {
  if (idx < 0 || idx >= ui->stop_count) return;
  int pad_top = (ui->last_band_h > DP_TOK_FADE_TROPHIES_TOP_PX + DP_TOK_FADE_TROPHIES_BOT_PX + ui->stop_h[idx] + 24)
    ? (DP_TOK_FADE_TROPHIES_TOP_PX + 8) : 16;
  int pad_bot = (ui->last_band_h > DP_TOK_FADE_TROPHIES_TOP_PX + DP_TOK_FADE_TROPHIES_BOT_PX + ui->stop_h[idx] + 24)
    ? (DP_TOK_FADE_TROPHIES_BOT_PX + 8) : 16;
  int top = ui->stop_y[idx] - pad_top;
  int bot = ui->stop_y[idx] + ui->stop_h[idx] + pad_bot;
  int target = ui->scroll_px;
  if (top < target) target = top < 0 ? 0 : top;
  else if (bot > target + ui->last_band_h) target = bot - ui->last_band_h;
  pf_set_scroll_target(ui, target);
}

static int pf_find_stop_by_act(const dp_profile_ui *ui, int act) {
  for (int i = 0; i < ui->stop_count; i++) {
    if (ui->stop_act[i] == act) return i;
  }
  return -1;
}

static int pf_trigger_stop(
  dp_profile_ui *ui,
  const dp_profile_view *view,
  const dp_player_view *player,
  int col_x,
  int col_w,
  int idx
) {
  if (idx < 0 || idx >= ui->stop_count) return DP_PROFILE_ACT_NONE;
  int act = ui->stop_act[idx];
  if (act == PF_INT_OPEN_SAVES) {
    dp_profile_ui_set_subview(ui, DP_PROFILE_VIEW_SAVES);
    ui->last_sound = DP_UI_SND_OPEN;
    return DP_PROFILE_ACT_NONE;
  }
  if (act == PF_INT_RESTORE_CANCEL) {
    ui->confirm_restore_idx = -1;
    ui->last_sound = DP_UI_SND_CLOSE;
    return DP_PROFILE_ACT_NONE;
  }
  if (act == PF_INT_RESTORE_CONFIRM) {
    int sidx = ui->stop_arg[idx];
    ui->confirm_restore_idx = -1;
    if (sidx >= 0 && (uint32_t)sidx < ui->save_item_count && ui->save_items) {
      ui->selected_save_idx = sidx;
      snprintf(ui->selected_save_game_id, sizeof ui->selected_save_game_id, "%s", ui->save_items[sidx].game_id);
      ui->last_sound = DP_UI_SND_SELECT;
      return DP_PROFILE_ACT_SAVE_RESTORE;
    }
    ui->last_sound = DP_UI_SND_EMPTY;
    return DP_PROFILE_ACT_NONE;
  }
  if (act == DP_PROFILE_ACT_SAVE_BACKUP || act == DP_PROFILE_ACT_SAVE_EXPORT) {
    int sidx = ui->stop_arg[idx];
    ui->confirm_restore_idx = -1;
    if (sidx >= 0 && (uint32_t)sidx < ui->save_item_count && ui->save_items) {
      ui->selected_save_idx = sidx;
      snprintf(ui->selected_save_game_id, sizeof ui->selected_save_game_id, "%s", ui->save_items[sidx].game_id);
      ui->last_sound = DP_UI_SND_SELECT;
      return act;
    }
    ui->last_sound = DP_UI_SND_EMPTY;
    return DP_PROFILE_ACT_NONE;
  }
  if (act == DP_PROFILE_ACT_SAVE_RESTORE) {
    int sidx = ui->stop_arg[idx];
    if (sidx < 0 || (uint32_t)sidx >= ui->save_item_count || !ui->save_items || ui->save_items[sidx].bak_count == 0u) {
      ui->last_sound = DP_UI_SND_EMPTY;
      return DP_PROFILE_ACT_NONE;
    }
    ui->confirm_restore_idx = sidx;
    ui->confirm_restore_choice = 0;
    int ch = pf_content_pass(ui, view, player, NULL, 0, 0, col_x, col_w, 0, NULL, 1);
    ui->last_content_h = ch;
    ui->max_scroll = ch > ui->last_band_h ? (ch - ui->last_band_h) : 0;
    int cancel_idx = pf_find_stop_by_act(ui, PF_INT_RESTORE_CANCEL);
    if (cancel_idx >= 0) {
      ui->focus = cancel_idx;
      ui->focus_back = 0;
      pf_ensure_visible(ui, cancel_idx);
    }
    ui->last_sound = DP_UI_SND_TICK;
    return DP_PROFILE_ACT_NONE;
  }
  if (act == PF_INT_SIGNOUT_KEEP) {
    ui->confirm_sign_out = 0;
    ui->last_sound = DP_UI_SND_CLOSE;
    return DP_PROFILE_ACT_NONE;
  }
  if (act == PF_INT_SIGNOUT_CONFIRM) {
    ui->confirm_sign_out = 0;
    ui->last_sound = DP_UI_SND_CLOSE;
    return DP_PROFILE_ACT_SIGN_OUT;
  }
  if (act == DP_PROFILE_ACT_SIGN_OUT) {
    ui->confirm_sign_out = 1;
    ui->confirm_choice = 0;
    int ch = pf_content_pass(ui, view, player, NULL, 0, 0, col_x, col_w, 0, NULL, 1);
    ui->last_content_h = ch;
    ui->max_scroll = ch > ui->last_band_h ? (ch - ui->last_band_h) : 0;
    int keep_idx = pf_find_stop_by_act(ui, PF_INT_SIGNOUT_KEEP);
    if (keep_idx >= 0) {
      ui->focus = keep_idx;
      ui->focus_back = 0;
      pf_ensure_visible(ui, keep_idx);
    } else {
      pf_set_scroll_target(ui, ui->max_scroll);
    }
    ui->last_sound = DP_UI_SND_TICK;
    return DP_PROFILE_ACT_NONE;
  }
  if (act == DP_PROFILE_ACT_GAME_TROPHIES) {
    ui->selected_game_idx = ui->stop_arg[idx];
    ui->last_sound = DP_UI_SND_OPEN;
    return act;
  }
  if (act == PF_INT_VIEW_SUBMIT) {
    if (ui->player_query[0]) {
      ui->lookup_editing = 0;
      ui->last_sound = DP_UI_SND_OPEN;
      return DP_PROFILE_ACT_VIEW_PLAYER;
    }
    if (view && view->input_mode == DP_UI_INPUT_PAD) {
      ui->lookup_editing = 0;
      dp_profile_ui_set_note(ui, "Connect a keyboard to search players by name.", 0);
      ui->last_sound = DP_UI_SND_EMPTY;
      return DP_PROFILE_ACT_NONE;
    }
    ui->lookup_editing = 1;
    ui->last_sound = DP_UI_SND_EMPTY;
    return DP_PROFILE_ACT_NONE;
  }
  if (act == DP_PROFILE_ACT_VIEW_PLAYER) {
    if (!ui->lookup_editing) {
      if (view && view->input_mode == DP_UI_INPUT_PAD) {
        if (ui->player_query[0]) {
          ui->last_sound = DP_UI_SND_OPEN;
          return DP_PROFILE_ACT_VIEW_PLAYER;
        }
        dp_profile_ui_set_note(ui, "Connect a keyboard to search players by name.", 0);
        ui->last_sound = DP_UI_SND_EMPTY;
        return DP_PROFILE_ACT_NONE;
      }
      ui->lookup_editing = 1;
      int ch = pf_content_pass(ui, view, player, NULL, 0, 0, col_x, col_w, 0, NULL, 1);
      ui->last_content_h = ch;
      ui->max_scroll = ch > ui->last_band_h ? (ch - ui->last_band_h) : 0;
      pf_set_scroll_target(ui, ui->max_scroll);
      ui->last_sound = DP_UI_SND_TICK;
      return DP_PROFILE_ACT_NONE;
    }
    if (ui->player_query[0]) {
      ui->lookup_editing = 0;
      ui->last_sound = DP_UI_SND_OPEN;
      return DP_PROFILE_ACT_VIEW_PLAYER;
    }
    ui->lookup_editing = 0;
    return DP_PROFILE_ACT_NONE;
  }
  if (act == DP_PROFILE_ACT_OPEN_URL && player && player->web_url[0]) {
    snprintf(ui->open_url, sizeof ui->open_url, "%s", player->web_url);
    ui->last_sound = DP_UI_SND_OPEN;
    return DP_PROFILE_ACT_OPEN_URL;
  }
  ui->last_sound = (act == DP_PROFILE_ACT_SYNC_TOGGLE) ? DP_UI_SND_TICK : DP_UI_SND_SELECT;
  return act;
}

int dp_profile_ui_step_input(
  dp_profile_ui *ui,
  const dp_profile_view *view,
  const dp_player_view *player,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked
) {
  if (!ui) return DP_PROFILE_ACT_NONE;
  ui->last_sound = -1;
  if (ui->view_phase == 2 || ui->view_phase == 3) return DP_PROFILE_ACT_NONE;
  if (mouse_x >= 0 && mouse_y >= 0) {
    ui->hover_x = mouse_x;
    ui->hover_y = mouse_y;
  }
  if (ui_keys != 0u) ui->keyed = 1;
  else if (mouse_clicked) ui->keyed = 0;

  int W = 0, H = 0, top_h = 0, bot_h = 0, col_x = 0, col_w = 0;
  pf_dims(ui, &W, &H);
  pf_layout_bars(ui, view, W, H, &top_h, &bot_h, &col_x, &col_w);
  int content_h = pf_content_pass(ui, view, player, NULL, 0, 0, col_x, col_w, 0, NULL, 1);
  ui->last_content_h = content_h;
  ui->max_scroll = content_h > ui->last_band_h ? (content_h - ui->last_band_h) : 0;
  pf_sync_scroll_vis(ui);

  if (ui_keys & DP_UI_THEME) {
    ui->last_sound = DP_UI_SND_TICK;
    return DP_PROFILE_ACT_THEME;
  }
  if (ui_keys & DP_UI_SOUND) {
    ui->last_sound = DP_UI_SND_TICK;
    return DP_PROFILE_ACT_TOGGLE_SOUND;
  }
  if (ui_keys & DP_UI_BACK) {
    if (ui->confirm_restore_idx >= 0) {
      ui->confirm_restore_idx = -1;
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_PROFILE_ACT_NONE;
    }
    if (ui->confirm_sign_out) {
      ui->confirm_sign_out = 0;
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_PROFILE_ACT_NONE;
    }
    if (ui->lookup_editing) {
      ui->lookup_editing = 0;
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_PROFILE_ACT_NONE;
    }
    if (ui->subview == DP_PROFILE_VIEW_SAVES) {
      dp_profile_ui_set_subview(ui, DP_PROFILE_VIEW_OWN);
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_PROFILE_ACT_NONE;
    }
    ui->last_sound = DP_UI_SND_CLOSE;
    return DP_PROFILE_ACT_BACK;
  }

  if (mouse_clicked) {
    if (pf_pt_in(mouse_x, mouse_y, ui->last_status.x, ui->last_status.y, ui->last_status.w, ui->last_status.h)) {
      ui->last_sound = DP_UI_SND_TICK;
      return DP_PROFILE_ACT_TOGGLE_SOUND;
    }
    if (pf_pt_in(mouse_x, mouse_y, ui->last_back_x, ui->last_back_y, ui->last_back_w, ui->last_back_h)) {
      ui->lookup_editing = 0;
      ui->confirm_sign_out = 0;
      if (ui->subview == DP_PROFILE_VIEW_SAVES) {
        dp_profile_ui_set_subview(ui, DP_PROFILE_VIEW_OWN);
        ui->last_sound = DP_UI_SND_CLOSE;
        return DP_PROFILE_ACT_NONE;
      }
      ui->focus_back = 1;
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_PROFILE_ACT_BACK;
    }
    if (mouse_y >= ui->last_band_y && mouse_y < ui->last_band_y + ui->last_band_h) {
      int doc_y = (mouse_y - ui->last_band_y) + pf_vis_scroll(ui);
      for (int i = 0; i < ui->stop_count; i++) {
        if (pf_pt_in(mouse_x, doc_y, ui->stop_x[i], ui->stop_y[i], ui->stop_w[i], ui->stop_h[i])) {
          ui->focus = i;
          ui->focus_back = 0;
          int sa = ui->stop_act[i];
          if (sa != DP_PROFILE_ACT_VIEW_PLAYER && sa != PF_INT_VIEW_SUBMIT) ui->lookup_editing = 0;
          if (sa != PF_INT_SIGNOUT_KEEP && sa != PF_INT_SIGNOUT_CONFIRM) ui->confirm_sign_out = 0;
          if (sa != PF_INT_RESTORE_CANCEL && sa != PF_INT_RESTORE_CONFIRM) ui->confirm_restore_idx = -1;
          return pf_trigger_stop(ui, view, player, col_x, col_w, i);
        }
      }
      ui->lookup_editing = 0;
      ui->confirm_sign_out = 0;
      ui->confirm_restore_idx = -1;
    }
  }

  if (ui->lookup_editing) {
    if (ui_keys & DP_UI_ACTIVATE) {
      if (ui->player_query[0]) {
        ui->lookup_editing = 0;
        ui->last_sound = DP_UI_SND_OPEN;
        return DP_PROFILE_ACT_VIEW_PLAYER;
      }
      if (view && view->input_mode == DP_UI_INPUT_PAD) {
        ui->lookup_editing = 0;
        ui->last_sound = DP_UI_SND_CLOSE;
        return DP_PROFILE_ACT_NONE;
      }
      ui->last_sound = DP_UI_SND_EMPTY;
      return DP_PROFILE_ACT_NONE;
    }
    if ((ui_keys & (DP_UI_UP | DP_UI_DOWN)) ||
        (view && view->input_mode == DP_UI_INPUT_PAD &&
         (ui_keys & (DP_UI_LEFT | DP_UI_RIGHT | DP_UI_HOME | DP_UI_END)))) {
      ui->lookup_editing = 0;
    } else {
      return DP_PROFILE_ACT_NONE;
    }
  }

  if (ui->confirm_restore_idx >= 0) {
    int cancel_idx = pf_find_stop_by_act(ui, PF_INT_RESTORE_CANCEL);
    int ok_idx = pf_find_stop_by_act(ui, PF_INT_RESTORE_CONFIRM);
    if (ui_keys & DP_UI_LEFT) {
      if (ui->confirm_restore_choice != 0) {
        ui->confirm_restore_choice = 0;
        if (cancel_idx >= 0) ui->focus = cancel_idx;
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_PROFILE_ACT_NONE;
    }
    if (ui_keys & DP_UI_RIGHT) {
      if (ui->confirm_restore_choice != 1) {
        ui->confirm_restore_choice = 1;
        if (ok_idx >= 0) ui->focus = ok_idx;
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_PROFILE_ACT_NONE;
    }
    if (ui_keys & DP_UI_ACTIVATE) {
      int chosen = ui->confirm_restore_choice;
      int sidx = ui->confirm_restore_idx;
      ui->confirm_restore_idx = -1;
      if (chosen == 1 && sidx >= 0 && (uint32_t)sidx < ui->save_item_count && ui->save_items) {
        ui->selected_save_idx = sidx;
        snprintf(ui->selected_save_game_id, sizeof ui->selected_save_game_id, "%s", ui->save_items[sidx].game_id);
        ui->last_sound = DP_UI_SND_SELECT;
        return DP_PROFILE_ACT_SAVE_RESTORE;
      }
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_PROFILE_ACT_NONE;
    }
    if (ui_keys & (DP_UI_UP | DP_UI_DOWN | DP_UI_HOME | DP_UI_END)) {
      ui->confirm_restore_idx = -1;
    } else {
      return DP_PROFILE_ACT_NONE;
    }
  }

  if (ui->confirm_sign_out) {
    int keep_idx = pf_find_stop_by_act(ui, PF_INT_SIGNOUT_KEEP);
    int out_idx = pf_find_stop_by_act(ui, PF_INT_SIGNOUT_CONFIRM);
    if (ui_keys & DP_UI_LEFT) {
      if (ui->confirm_choice != 0) {
        ui->confirm_choice = 0;
        if (keep_idx >= 0) ui->focus = keep_idx;
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_PROFILE_ACT_NONE;
    }
    if (ui_keys & DP_UI_RIGHT) {
      if (ui->confirm_choice != 1) {
        ui->confirm_choice = 1;
        if (out_idx >= 0) ui->focus = out_idx;
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_PROFILE_ACT_NONE;
    }
    if (ui_keys & DP_UI_ACTIVATE) {
      int chosen = ui->confirm_choice;
      ui->confirm_sign_out = 0;
      ui->last_sound = DP_UI_SND_CLOSE;
      return chosen == 1 ? DP_PROFILE_ACT_SIGN_OUT : DP_PROFILE_ACT_NONE;
    }
    if (ui_keys & (DP_UI_UP | DP_UI_DOWN | DP_UI_HOME | DP_UI_END)) {
      ui->confirm_sign_out = 0;
    } else {
      return DP_PROFILE_ACT_NONE;
    }
  }

  if (ui->stop_count == 0) {
    ui->focus_back = 1;
    if (ui_keys & DP_UI_ACTIVATE) {
      if (ui->subview == DP_PROFILE_VIEW_SAVES) {
        dp_profile_ui_set_subview(ui, DP_PROFILE_VIEW_OWN);
        ui->last_sound = DP_UI_SND_CLOSE;
        return DP_PROFILE_ACT_NONE;
      }
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_PROFILE_ACT_BACK;
    }
    if (ui_keys & (DP_UI_UP | DP_UI_DOWN | DP_UI_LEFT | DP_UI_RIGHT | DP_UI_HOME | DP_UI_END)) {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_PROFILE_ACT_NONE;
  }

  if (ui->focus_back) {
    if (ui_keys & DP_UI_ACTIVATE) {
      if (ui->subview == DP_PROFILE_VIEW_SAVES) {
        dp_profile_ui_set_subview(ui, DP_PROFILE_VIEW_OWN);
        ui->last_sound = DP_UI_SND_CLOSE;
        return DP_PROFILE_ACT_NONE;
      }
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_PROFILE_ACT_BACK;
    }
    if (ui_keys & (DP_UI_UP | DP_UI_LEFT)) {
      ui->focus_back = 0;
      ui->focus = ui->stop_count - 1;
      pf_ensure_visible(ui, ui->focus);
      ui->last_sound = DP_UI_SND_MOVE;
      return DP_PROFILE_ACT_NONE;
    }
    if (ui_keys & DP_UI_HOME) {
      ui->focus_back = 0;
      ui->focus = 0;
      pf_set_scroll_target(ui, 0);
      ui->last_sound = DP_UI_SND_MOVE;
      return DP_PROFILE_ACT_NONE;
    }
    if (ui_keys & (DP_UI_DOWN | DP_UI_RIGHT | DP_UI_END)) {
      ui->last_sound = DP_UI_SND_EDGE;
      return DP_PROFILE_ACT_NONE;
    }
    return DP_PROFILE_ACT_NONE;
  }

  if (ui_keys & DP_UI_HOME) {
    if (ui->focus == 0 && ui->scroll_px == 0) {
      ui->last_sound = DP_UI_SND_EDGE;
    } else {
      ui->focus = 0;
      pf_set_scroll_target(ui, 0);
      ui->last_sound = DP_UI_SND_MOVE;
    }
    return DP_PROFILE_ACT_NONE;
  }
  if (ui_keys & DP_UI_END) {
    if (ui->focus == ui->stop_count - 1) {
      ui->last_sound = DP_UI_SND_EDGE;
    } else {
      ui->focus = ui->stop_count - 1;
      pf_ensure_visible(ui, ui->focus);
      ui->last_sound = DP_UI_SND_MOVE;
    }
    return DP_PROFILE_ACT_NONE;
  }
  if (ui_keys & (DP_UI_UP | DP_UI_LEFT)) {
    if (ui->focus > 0) {
      ui->focus--;
      pf_ensure_visible(ui, ui->focus);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_PROFILE_ACT_NONE;
  }
  if (ui_keys & (DP_UI_DOWN | DP_UI_RIGHT)) {
    if (ui->focus + 1 < ui->stop_count) {
      ui->focus++;
      pf_ensure_visible(ui, ui->focus);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->focus_back = 1;
      ui->last_sound = DP_UI_SND_MOVE;
    }
    return DP_PROFILE_ACT_NONE;
  }
  if (ui_keys & DP_UI_ACTIVATE) {
    return pf_trigger_stop(ui, view, player, col_x, col_w, ui->focus);
  }
  return DP_PROFILE_ACT_NONE;
}

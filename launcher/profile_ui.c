/*
 * Pure-C11 Dreamports Profile and Player screens matching
 * src/components/ProfileCard.astro, src/components/PlayerCard.astro, and
 * src/scripts/profile.ts. Zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "profile_ui.h"
#include "font.h"
#include "tokens.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PF_WHEEL_STEP 48
#define PF_MAX_LINES 16
#define PF_NAVY_INK DP_TOK_RGBA(DP_TOK_LIGHT_INK)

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

static void pf_format_day(int64_t ms, char *out, size_t out_sz) {
  static const char *const MON[12] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun",
    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
  };
  if (!out || out_sz == 0u) return;
  if (ms <= 0) {
    out[0] = '\0';
    return;
  }
  /* Howard Hinnant's civil-from-days algorithm: portable pure C11 UTC date with zero POSIX macros */
  int64_t z = (ms / 86400000LL) + 719468LL;
  int64_t era = (z >= 0 ? z : z - 146096LL) / 146097LL;
  unsigned doe = (unsigned)(z - era * 146097LL);
  unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
  int64_t y = (int64_t)yoe + era * 400LL;
  unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
  unsigned mp = (5u * doy + 2u) / 153u;
  unsigned d = doy - (153u * mp + 2u) / 5u + 1u;
  unsigned m = mp < 10u ? mp + 3u : mp - 9u;
  if (m <= 2u) y += 1LL;
  snprintf(out, out_sz, "%u %s %lld", d, MON[(m - 1u) % 12u], (long long)y);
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
    uint32_t *p = (uint32_t *)realloc(ui->dyn_pixels, (size_t)need * sizeof(uint32_t));
    if (!p) return ui->pixels;
    ui->dyn_pixels = p;
    ui->dyn_cap = need;
  }
  return ui->dyn_pixels;
}

static void pf_add_stop(dp_profile_ui *ui, int act, int arg, int x, int y, int w, int h) {
  if (!ui || ui->stop_count >= 96) return;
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
  dp_ui_draw_notched_box(cb, W, CH, x, y + dy, w, h, bg, br, 2);
  int tw = dp_font_measure(DP_FONT_13_5, label);
  dp_font_draw(cb, W, CH, x + (w - tw) / 2, y + dy + dp_font_line_top(DP_FONT_13_5, h), DP_FONT_13_5, ink, label);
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

typedef struct pf_row_spec {
  const char *label;
  const char *desc;
  int kind; /* 0 button alt, 1 button primary, 2 switch, 3 lookup input */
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
  int pad_x = 18;
  int pad_y = 14;
  int row_y[8], row_h[8];
  /* .set-row: 18 px between a row's words and its control; a switch is its 40 by 32 button (.switch) */
  enum { PF_ROW_GAP = 18 };
  int cy = y;
  for (int i = 0; i < row_count && i < 8; i++) {
    int ctrl_w = 0;
    if (rows[i].kind == 2) ctrl_w = 40;
    else if (rows[i].kind == 3) ctrl_w = 180;
    else ctrl_w = dp_font_measure(DP_FONT_13_5, rows[i].btn_text) + 28;
    int text_w = col_w - pad_x * 2 - ctrl_w - PF_ROW_GAP;
    if (text_w < 100) text_w = 100;
    int dlines = (rows[i].desc && rows[i].desc[0]) ? pf_draw_wrapped(NULL, 0, 0, 0, 0, text_w, 20, DP_FONT_13_5, 0, rows[i].desc) : 0;
    int th = 20 + (dlines > 0 ? 4 + dlines * 20 : 0);
    int ch = (rows[i].kind == 2) ? 32 : 38;
    int body = th > ch ? th : ch;
    row_y[i] = cy;
    row_h[i] = pad_y * 2 + body;
    cy += row_h[i];
  }
  int box_h = cy - y;
  if (cb && pal) {
    dp_ui_draw_notched_box(cb, W, CH, col_x + 2, y + sy_off, col_w - 4, box_h, pal->paper, pal->line, 2);
  }
  for (int i = 0; i < row_count && i < 8; i++) {
    if (cb && pal && i > 0) {
      dp_ui_fill_rect(cb, W, CH, col_x + 2, row_y[i] + sy_off, col_w - 4, 2, pal->line);
    }
    int ctrl_w = 0, ctrl_h = 0;
    if (rows[i].kind == 2) { ctrl_w = 40; ctrl_h = 32; }
    else if (rows[i].kind == 3) { ctrl_w = 180; ctrl_h = 34; }
    else { ctrl_w = dp_font_measure(DP_FONT_13_5, rows[i].btn_text) + 28; ctrl_h = 36; }
    int cx = col_x + col_w - pad_x - ctrl_w;
    int cy_ctrl = row_y[i] + (row_h[i] - ctrl_h) / 2;
    int text_w = cx - (col_x + pad_x) - PF_ROW_GAP;
    if (text_w < 100) text_w = 100;

    if (record_stops) {
      pf_add_stop(ui, rows[i].act, 0, cx, cy_ctrl, ctrl_w, ctrl_h);
    }
    if (cb && pal) {
      int tx = col_x + pad_x;
      int dlines = (rows[i].desc && rows[i].desc[0]) ? pf_draw_wrapped(NULL, 0, 0, 0, 0, text_w, 20, DP_FONT_13_5, 0, rows[i].desc) : 0;
      int th = 20 + (dlines > 0 ? 4 + dlines * 20 : 0);
      int ty = row_y[i] + (row_h[i] - th) / 2 + sy_off;
      dp_font_draw_clipped(cb, W, CH, tx, ty + dp_font_line_top(DP_FONT_15, 20), text_w, DP_FONT_15, pal->ink, rows[i].label);
      if (dlines > 0) {
        pf_draw_wrapped(cb, W, CH, tx, ty + 24, text_w, 20, DP_FONT_13_5, pal->dim, rows[i].desc);
      }
      int hov = pf_pt_in(ui->hover_x, ui->hover_y - ui->last_band_y, cx, cy_ctrl + sy_off, ctrl_w, ctrl_h);
      if (rows[i].kind == 2) {
        /* .switch: its frame 2 px in from the button's sides and 6 px from its top and bottom */
        dp_ui_draw_switch(cb, W, CH, cx + 2, cy_ctrl + 6 + sy_off, rows[i].sw_on, pal);
      } else if (rows[i].kind == 3) {
        uint32_t br = ui->lookup_editing ? pal->blue : (hov ? pal->sky : pal->line);
        dp_ui_draw_notched_box(cb, W, CH, cx, cy_ctrl + sy_off, ctrl_w, ctrl_h, pal->hollow, br, 2);
        const char *shown = ui->player_query[0] ? ui->player_query : (ui->lookup_editing ? "_" : "Player name");
        uint32_t col = ui->player_query[0] ? pal->ink : pal->dim;
        dp_font_draw_clipped(cb, W, CH, cx + 10, cy_ctrl + sy_off + dp_font_line_top(DP_FONT_13_5, ctrl_h),
                             ctrl_w - 20, DP_FONT_13_5, col, shown);
      } else {
        pf_draw_btn(cb, W, CH, cx, cy_ctrl + sy_off, ctrl_w, ctrl_h, rows[i].btn_text, rows[i].kind == 1, hov, ui->mouse_down, pal);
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
  int cy = 30;

  if (ui->is_player) {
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
        int item_y[DP_PLAYER_MAX_ACHS], item_h[DP_PLAYER_MAX_ACHS];
        int ry = box_y + head_h;
        uint32_t shown = gb->earned_count > DP_PLAYER_MAX_ACHS ? DP_PLAYER_MAX_ACHS : gb->earned_count;
        if (shown == 0u) {
          ry += 44;
        } else {
          for (uint32_t ai = 0u; ai < shown; ai++) {
            int tw = col_w - 150;
            if (tw < 100) tw = 100;
            int dl = gb->items[ai].description[0]
              ? pf_draw_wrapped(NULL, 0, 0, 0, 0, tw, 20, DP_FONT_13_5, 0, gb->items[ai].description) : 0;
            item_y[ai] = ry;
            item_h[ai] = 24 + 20 + (dl > 0 ? 4 + dl * 20 : 0);
            ry += item_h[ai];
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
            dp_font_draw(cb, W, CH, col_x + 18, box_y + head_h + sy_off + dp_font_line_top(DP_FONT_13_5, 44),
                         DP_FONT_13_5, pal->dim, "None yet.");
          } else {
            for (uint32_t ai = 0u; ai < shown; ai++) {
              dp_ui_fill_rect(cb, W, CH, col_x + 2, item_y[ai] + sy_off, col_w - 4, 2, pal->line);
              pf_draw_star(cb, W, CH, col_x + 18, item_y[ai] + sy_off + 15, pal->blue);
              char day[32];
              pf_format_day(gb->items[ai].earned_ms, day, sizeof day);
              int dw = day[0] ? dp_font_measure(DP_FONT_12_5, day) : 0;
              if (day[0]) {
                dp_font_draw(cb, W, CH, col_x + col_w - 18 - dw,
                             item_y[ai] + sy_off + 12 + dp_font_line_top(DP_FONT_12_5, 20),
                             DP_FONT_12_5, pal->dim, day);
              }
              int tw = col_w - 60 - dw - 16;
              if (tw < 100) tw = 100;
              dp_font_draw_clipped(cb, W, CH, col_x + 42, item_y[ai] + sy_off + 12 + dp_font_line_top(DP_FONT_15, 20),
                                   tw, DP_FONT_15, pal->ink, gb->items[ai].title);
              if (gb->items[ai].description[0]) {
                pf_draw_wrapped(cb, W, CH, col_x + 42, item_y[ai] + sy_off + 36, tw, 20, DP_FONT_13_5,
                                pal->dim, gb->items[ai].description);
              }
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
        int dy = cy + sy_off + dp_font_line_top(DP_FONT_13_5, 20);
        dp_font_draw(cb, W, CH, col_x, dy, DP_FONT_13_5, pal->blue, lbl);
        pf_draw_ext_arrow(cb, W, CH, col_x + lw - 7, dy + dp_font_baseline(DP_FONT_13_5) - 8, pal->blue);
        dp_ui_fill_rect(cb, W, CH, col_x, dy + dp_font_baseline(DP_FONT_13_5) + 3, lw, 1, pal->blue);
      }
      cy += 24;
    }
    return cy + 36;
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

static int pf_door_measure_height(const dp_profile_ui *ui, const dp_profile_view *view, int door_w) {
  int h = 32 + 14; /* title + gap */
  if (ui->note[0]) {
    int n = pf_wrap(DP_FONT_13_5, ui->note, door_w, (int[32]){0}, (int[32]){0});
    h += (n > 0 ? n : 1) * 20 + 10;
  }
  const char *lead = "Keep the achievements you earn on Dreamports, on any device.";
  int ln = pf_wrap(DP_FONT_15, lead, door_w, (int[32]){0}, (int[32]){0});
  h += (ln > 0 ? ln : 1) * 24 + 26;
  if (view && view->flow_kind != 0) {
    h += 96;
  } else {
    h += DP_TOK_BTN_H + 12 + DP_TOK_BTN_H; /* two 48px .pf-way buttons */
  }
  const char *priv = "Dreamports keeps only an id from the account you pick: never its email, password or friends. Your profile is private until you make it public.";
  int pn = pf_wrap(DP_FONT_13_5, priv, door_w, (int[32]){0}, (int[32]){0});
  h += 18 + (pn > 0 ? pn : 1) * 20 + 6 + 20; /* privacy + Your privacy link */
  h += 24 + 20; /* quiet device tools footer */
  if (ui->lookup_editing) h += 14 + DP_TOK_BTN_H;
  return h;
}

/* Draws a centered row of blue underlined .linkish links separated by " · " */
static int pf_draw_link_row(
  dp_profile_ui *ui,
  uint32_t *cb, int W, int CH,
  int x0, int max_w, int cy, int sy_off, int centered,
  const char *const *labels, const int *acts, int count,
  const dp_theme_palette *pal, int record_stops
) {
  /* links in a line with dots between them, as words are: one that doesn't fit goes on to a new line, 4 px under,
     with no dot at the end of the one before, so a narrow window never cuts one off at its edge */
  const char *sep = " \xC2\xB7 ";
  int sep_w = dp_font_measure(DP_FONT_13_5, sep);
  int widths[8];
  if (count > 8) count = 8;
  for (int i = 0; i < count; i++) widths[i] = dp_font_measure(DP_FONT_13_5, labels[i]);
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
        dp_font_draw(cb, W, CH, lx, dy, DP_FONT_13_5, pal->blue, labels[i]);
        dp_ui_fill_rect(cb, W, CH, lx, dy + dp_font_baseline(DP_FONT_13_5) + 3, widths[i], 1, pal->blue);
      }
      lx += widths[i];
    }
    first = last + 1;
  }
  return lines > 0 ? 20 + (lines - 1) * 24 : 20;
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

  /* Signed-out centered door (.pf-door, max-width 452px, vertically centered) */
  if (!signed_in) {
    int door_w = col_w < DP_TOK_DOOR_INNER_W ? col_w : DP_TOK_DOOR_INNER_W;
    int door_x = col_x + (col_w - door_w) / 2;
    int door_h = pf_door_measure_height(ui, view, door_w);
    int cy = (ui->last_band_h > door_h + 48) ? ((ui->last_band_h - door_h) / 2) : 28;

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

    ui->soft_top = cy;
    if (view && view->flow_kind != 0) {
      pf_row_spec flow_row;
      char fdesc[256];
      if (view->flow_kind == 2 && view->flow_code && view->flow_code[0]) {
        snprintf(fdesc, sizeof fdesc, "Code: %s   Open %s to approve.",
                 view->flow_code, (view->flow_url && view->flow_url[0]) ? view->flow_url : "your browser");
        flow_row.label = "Waiting for device-code sign-in";
      } else {
        snprintf(fdesc, sizeof fdesc, "Finish signing in from your browser window.");
        flow_row.label = "Waiting for browser sign-in";
      }
      flow_row.desc = fdesc;
      flow_row.kind = 0;
      flow_row.btn_text = "Cancel";
      flow_row.sw_on = 0;
      flow_row.act = DP_PROFILE_ACT_FLOW_CANCEL;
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
        int bx = door_x + 2;
        int bw = door_w - 4;
        int bh = DP_TOK_BTN_H;
        if (record_stops) pf_add_stop(ui, WAY_ACTS[i], 0, bx, cy, bw, bh);
        if (cb && pal) {
          int hy_doc = (ui->hover_y >= ui->last_band_y && ui->hover_y < ui->last_band_y + ui->last_band_h)
            ? (ui->hover_y - ui->last_band_y + ui->scroll_px) : -100000;
          int hov = pf_pt_in(ui->hover_x, hy_doc, bx, cy, bw, bh);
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

    /* Quiet centered device tools bar */
    cy += 24;
    {
      static const char *const DEV_LBLS[4] = { "Export", "Import", "Get games", "View a player" };
      static const int DEV_ACTS[4] = {
        DP_PROFILE_ACT_EXPORT, DP_PROFILE_ACT_IMPORT, DP_PROFILE_ACT_GET_GAMES, DP_PROFILE_ACT_VIEW_PLAYER
      };
      cy += pf_draw_link_row(ui, cb, W, CH, door_x, door_w, cy, sy_off, 1, DEV_LBLS, DEV_ACTS, 4, pal, record_stops);
    }

    if (ui->lookup_editing) {
      cy += 14;
      int ix = door_x + 2, iw = door_w - 4, ih = DP_TOK_BTN_H;
      if (record_stops) pf_add_stop(ui, DP_PROFILE_ACT_VIEW_PLAYER, 0, ix, cy, iw, ih);
      if (cb && pal) {
        dp_ui_draw_notched_box(cb, W, CH, ix, cy + sy_off, iw, ih, pal->paper, pal->blue, 2);
        char qbuf[80];
        snprintf(qbuf, sizeof qbuf, "%s_", ui->player_query);
        dp_font_draw_clipped(cb, W, CH, ix + 14, cy + sy_off + dp_font_line_top(DP_FONT_15, ih),
                             iw - 28, DP_FONT_15, pal->ink, qbuf);
      }
      cy += ih;
    }

    if (view && view->drag_hover && cb && pal) {
      int dw = door_w - 4, dx = door_x + 2, dy = cy + 12 + sy_off;
      dp_ui_draw_notched_box(cb, W, CH, dx, dy, dw, 32, pal->hover, pal->blue, 2);
      const char *dm = "Drop .dpprofile archive to import";
      int dmw = dp_font_measure(DP_FONT_13_5, dm);
      dp_font_draw(cb, W, CH, dx + (dw - dmw) / 2, dy + dp_font_line_top(DP_FONT_13_5, 32),
                   DP_FONT_13_5, pal->ink, dm);
    }
    return cy + 28;
  }

  /* Signed-in view (#pf-in, 760px column) */
  int cy = 30;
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
  if (cb && pal) {
    dp_font_draw_clipped(cb, W, CH, col_x, cy + sy_off + dp_font_line_top(DP_FONT_13_5, 20),
                         col_w, DP_FONT_13_5, pal->dim, since);
  }
  cy += 20 + 14;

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
      int earned_idx[64];
      int earned_n = 0;
      if (g->achievements) {
        for (uint32_t ai = 0u; ai < g->achievement_count && earned_n < 64; ai++) {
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
      int ry = box_y + head_h;
      int item_y[64], item_h[64];
      char none_txt[180];
      snprintf(none_txt, sizeof none_txt, "None yet. Play %.80s and they'll show up here.", g->title);
      if (earned_n == 0) {
        int nl = pf_draw_wrapped(NULL, 0, 0, 0, 0, col_w - 36, 20, DP_FONT_13_5, 0, none_txt);
        ry += 24 + (nl > 0 ? nl : 1) * 20;
      } else {
        for (int k = 0; k < earned_n; k++) {
          const dp_catalog_achievement *ac = &g->achievements[earned_idx[k]];
          int tw = col_w - 150;
          if (tw < 100) tw = 100;
          int dl = ac->description[0] ? pf_draw_wrapped(NULL, 0, 0, 0, 0, tw, 20, DP_FONT_13_5, 0, ac->description) : 0;
          item_y[k] = ry;
          item_h[k] = 24 + 20 + (dl > 0 ? 4 + dl * 20 : 0);
          ry += item_h[k];
        }
      }
      int bh = ry - box_y;
      int tw_title = dp_font_measure(DP_FONT_15, g->title);
      if (tw_title > col_w - 120) tw_title = col_w - 120;
      if (record_stops) {
        pf_add_stop(ui, DP_PROFILE_ACT_GAME_TROPHIES, (int)gi, col_x + 18, box_y + 10, tw_title, 26);
      }
      if (cb && pal) {
        dp_ui_draw_notched_box(cb, W, CH, col_x + 2, box_y + sy_off, col_w - 4, bh, pal->paper, pal->line, 2);
        int dy_t = box_y + sy_off + dp_font_line_top(DP_FONT_15, head_h);
        dp_font_draw_clipped(cb, W, CH, col_x + 18, dy_t, col_w - 120, DP_FONT_15, pal->blue, g->title);
        dp_ui_fill_rect(cb, W, CH, col_x + 18, dy_t + dp_font_baseline(DP_FONT_15) + 3, tw_title, 1, pal->blue);
        char cnt[48];
        snprintf(cnt, sizeof cnt, "%u of %u", (unsigned)g->achievements_earned, (unsigned)g->achievement_count);
        int cw = dp_font_measure(DP_FONT_13_5, cnt);
        dp_font_draw(cb, W, CH, col_x + col_w - 18 - cw, box_y + sy_off + dp_font_line_top(DP_FONT_13_5, head_h),
                     DP_FONT_13_5, pal->dim, cnt);
        if (earned_n == 0) {
          dp_ui_fill_rect(cb, W, CH, col_x + 2, box_y + head_h + sy_off, col_w - 4, 2, pal->line);
          pf_draw_wrapped(cb, W, CH, col_x + 18, box_y + head_h + 12 + sy_off, col_w - 36, 20, DP_FONT_13_5,
                          pal->dim, none_txt);
        } else {
          for (int k = 0; k < earned_n; k++) {
            const dp_catalog_achievement *ac = &g->achievements[earned_idx[k]];
            dp_ui_fill_rect(cb, W, CH, col_x + 2, item_y[k] + sy_off, col_w - 4, 2, pal->line);
            pf_draw_star(cb, W, CH, col_x + 18, item_y[k] + sy_off + 15, pal->blue);
            char day[32];
            pf_format_day(ac->timestamp_ms, day, sizeof day);
            int dw = day[0] ? dp_font_measure(DP_FONT_12_5, day) : 0;
            if (day[0]) {
              dp_font_draw(cb, W, CH, col_x + col_w - 18 - dw,
                           item_y[k] + sy_off + 12 + dp_font_line_top(DP_FONT_12_5, 20),
                           DP_FONT_12_5, pal->dim, day);
            }
            int tw = col_w - 60 - dw - 16;
            if (tw < 100) tw = 100;
            dp_font_draw_clipped(cb, W, CH, col_x + 42, item_y[k] + sy_off + 12 + dp_font_line_top(DP_FONT_15, 20),
                                 tw, DP_FONT_15, pal->ink, ac->title);
            if (ac->description[0]) {
              pf_draw_wrapped(cb, W, CH, col_x + 42, item_y[k] + sy_off + 36, tw, 20, DP_FONT_13_5,
                              pal->dim, ac->description);
            }
          }
        }
      }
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
  pf_row_spec dev_rows[4];
  dev_rows[0] = (pf_row_spec){ "Export profile", exp_desc, 0, "Export", 0, DP_PROFILE_ACT_EXPORT };
  dev_rows[1] = (pf_row_spec){
    "Import profile",
    view->drag_hover ? "Drop .dpprofile archive to import." : "Merge a .dpprofile file, or drop one here.",
    0, "Import", 0, DP_PROFILE_ACT_IMPORT
  };
  dev_rows[2] = (pf_row_spec){
    "Get games", "Browse and install signed Dreamport releases.", 0, "Get games", 0, DP_PROFILE_ACT_GET_GAMES
  };
  dev_rows[3] = (pf_row_spec){
    "View a player", "Type a player name and press Enter.", 3, NULL, 0, DP_PROFILE_ACT_VIEW_PLAYER
  };
  cy += pf_box_pass(ui, cb, W, CH, col_x, col_w, cy, sy_off, dev_rows, 4, pal, record_stops);

  /* Footer .card-note links (Sync now · Sign out · Your privacy) */
  cy += 18;
  {
    static const char *const FOOT_LBLS[3] = { "Sync now", "Sign out", "Your privacy" };
    static const int FOOT_ACTS[3] = { DP_PROFILE_ACT_SYNC_NOW, DP_PROFILE_ACT_SIGN_OUT, DP_PROFILE_ACT_PRIVACY };
    cy += pf_draw_link_row(ui, cb, W, CH, col_x, col_w, cy, sy_off, 0, FOOT_LBLS, FOOT_ACTS, 3, pal, record_stops);
  }
  return cy + 36;
}

static void pf_draw_back(const dp_profile_ui *ui, const dp_profile_view *view, int W, int H,
                         const dp_theme_palette *pal, uint32_t *fb) {
  dp_ui_input_mode mode = view ? view->input_mode : DP_UI_INPUT_KEYS;
  int back_hov = pf_pt_in(ui->hover_x, ui->hover_y, ui->last_back_x, ui->last_back_y,
                          ui->last_back_w, ui->last_back_h);
  int bdy = (back_hov && ui->mouse_down) ? 2 : 0;
  dp_ui_draw_corner_for(fb, W, H, ui->last_back_x, ui->last_back_y + bdy, ui->last_back_w, ui->last_back_h,
                        DP_HINT_BACK, mode, DP_ICON_BACK, pal->ink, back_hov, pal->line, pal);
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
  ui->hover_x = -1;
  ui->hover_y = -1;
  ui->theme_pref = DP_THEME_SYSTEM;
  ui->theme_mode = DP_THEME_MODE_LIGHT;
  ui->soft_flow = -1;
}

void dp_profile_ui_free(dp_profile_ui *ui) {
  if (!ui) return;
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
  dp_ui_bg_cache_free(&ui->bg_cache);
}

void dp_profile_ui_set_viewport(dp_profile_ui *ui, int w, int h) {
  if (!ui || w <= 0 || h <= 0) return;
  ui->vp_w = w;
  ui->vp_h = h;
}

void dp_profile_ui_set_theme(dp_profile_ui *ui, dp_theme_pref pref, dp_theme_mode mode) {
  if (!ui) return;
  ui->theme_pref = pref;
  ui->theme_mode = mode;
}

void dp_profile_ui_set_note(dp_profile_ui *ui, const char *note, int is_error) {
  if (!ui) return;
  snprintf(ui->note, sizeof ui->note, "%s", note ? note : "");
  ui->note_is_error = is_error ? 1 : 0;
}

void dp_profile_ui_set_player_mode(dp_profile_ui *ui, int is_player) {
  if (!ui) return;
  ui->is_player = is_player ? 1 : 0;
  ui->focus = 0;
  ui->scroll_px = 0;
  ui->lookup_editing = 0;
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
  ui->anim_motion = motion;
  ui->view_phase = 1;
  ui->view_ms = 0u;
  ui->open_ms = 0u;
  ui->replacing = 0;
  if (underlay && w > 0 && h > 0) {
    size_t n = (size_t)w * (size_t)h;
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
  free(ui->bare_pixels);
  ui->bare_pixels = NULL;
  if (!bare || w <= 0 || h <= 0 || w != ui->underlay_w || h != ui->underlay_h) return;
  size_t n = (size_t)w * (size_t)h;
  ui->bare_pixels = (uint32_t *)malloc(n * sizeof(uint32_t));
  if (ui->bare_pixels) memcpy(ui->bare_pixels, bare, n * sizeof(uint32_t));
}

void dp_profile_ui_begin_close(dp_profile_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  ui->anim_motion = motion;
  ui->labels_from = (ui->view_phase == 1 && !ui->replacing) ? dp_ui_labels_open_level(ui->view_ms) : 0.0;
  ui->open_ms = (ui->view_phase == 1) ? ui->view_ms : VIEW_OPEN_ALL_MS;
  ui->view_phase = 2;
  ui->view_ms = 0u;
}

void dp_profile_ui_begin_replace(dp_profile_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  ui->anim_motion = motion;
  ui->view_phase = 1;
  ui->view_ms = 0u;
  ui->open_ms = 0u;
  ui->replacing = 1;
}

void dp_profile_ui_tick(dp_profile_ui *ui, uint32_t dt_ms) {
  if (!ui) return;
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

int dp_profile_ui_scroll_pixels(dp_profile_ui *ui, int dy) {
  if (!ui || dy == 0) return 0;
  int next = ui->scroll_px + dy;
  if (next < 0) next = 0;
  if (next > ui->max_scroll) next = ui->max_scroll;
  if (next == ui->scroll_px) return 0;
  ui->scroll_px = next;
  return 1;
}

int dp_profile_ui_scroll_wheel(dp_profile_ui *ui, int wheel_y) {
  if (!ui || wheel_y == 0) return 0;
  return dp_profile_ui_scroll_pixels(ui, wheel_y > 0 ? -PF_WHEEL_STEP : PF_WHEEL_STEP);
}

static void pf_layout_bars(dp_profile_ui *ui, const dp_profile_view *view, int W, int H, int *out_top, int *out_bot, int *out_col_x, int *out_col_w) {
  int small = W < DP_TOK_BP_NARROW_W;
  int top_h = small ? DP_TOK_TOP_BAR_NARROW_H : DP_TOK_TOP_BAR_H;
  int bot_h = small ? DP_TOK_BOT_BAR_NARROW_H : DP_TOK_BOT_BAR_H;
  int band_h = H - top_h - bot_h;
  if (band_h < 80) band_h = 80;
  int max_w = W < DP_TOK_COL_MAX_W ? W : DP_TOK_COL_MAX_W;
  int pad = W <= DP_TOK_BP_PHONE_W ? DP_TOK_COL_PAD_NARROW_X : DP_TOK_COL_PAD_X;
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
  uint32_t *cb = fb + (size_t)top_h * (size_t)W;
  (void)pf_content_pass(ui, view, player, cb, W, CH, col_x, col_w, -ui->scroll_px, pal, 0);
  if (ui->keyed && ui->focus >= 0 && ui->focus < ui->stop_count) {
    dp_ui_draw_outline(cb, W, CH, ui->stop_x[ui->focus], ui->stop_y[ui->focus] - ui->scroll_px,
                       ui->stop_w[ui->focus], ui->stop_h[ui->focus], 4, 2, pal->blue);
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
  ui->max_scroll = content_h > ui->last_band_h ? (content_h - ui->last_band_h) : 0;
  if (ui->scroll_px < 0) ui->scroll_px = 0;
  if (ui->scroll_px > ui->max_scroll) ui->scroll_px = ui->max_scroll;
  if (ui->focus >= ui->stop_count && ui->stop_count > 0) ui->focus = ui->stop_count - 1;
  if (ui->focus < 0) ui->focus = 0;

  uint32_t *fb = pf_fb(ui, W, H);
  const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);
  dp_ui_draw_page_bg(fb, W, H, pal, ui->theme_mode, &ui->bg_cache);

  /* the way in giving way to a sign-in's waiting words, or those words to the way in, comes in softly
     (.card-profile[data-state='wait'] .pf-status and pf-soft); the first frame shows what is there at once */
  int signed_in = view && view->signed_in;
  int flow_now = (!ui->is_player && view && !signed_in) ? view->flow_kind : -2;
  if (ui->soft_flow != -1 && flow_now != ui->soft_flow && flow_now != -2 && ui->soft_flow != -2) ui->soft_ms = 1u;
  ui->soft_flow = flow_now;

  int need = W * H;
  if (ui->base_cap < need) {
    uint32_t *bp = (uint32_t *)realloc(ui->base_pixels, (size_t)need * sizeof(uint32_t));
    if (bp) { ui->base_pixels = bp; ui->base_cap = need; }
  }
  int animating = (ui->view_phase == 1 || ui->view_phase == 2 || ui->view_phase == 3);
  if (!animating) {
    int soft = ui->soft_ms > 0u && ui->base_pixels && ui->base_cap >= need;
    if (soft) memcpy(ui->base_pixels, fb, (size_t)need * sizeof(uint32_t));
    pf_render_content_into(ui, view, player, fb, W, H, top_h, bot_h, col_x, col_w, pal);
    if (soft) {
      double t = (double)(ui->soft_ms - 1u) / (double)PF_SOFT_MS;
      double e = pf_bezier(0.0, 0.0, 0.58, 1.0, t > 1.0 ? 1.0 : t);
      uint8_t a = (uint8_t)(e * 255.0 + 0.5);
      /* with the 4 px around them, as the boxes' borders reach past their rows; nothing else stands that close */
      int y0 = top_h + ui->soft_top - 4 - ui->scroll_px, y1 = top_h + ui->soft_bot + 4 - ui->scroll_px;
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
  } else {
    int calm = (ui->anim_motion == DP_MOTION_CALM);
    if (ui->layer_cap < need) {
      uint32_t *lp = (uint32_t *)realloc(ui->layer_pixels, (size_t)need * sizeof(uint32_t));
      if (lp) { ui->layer_pixels = lp; ui->layer_cap = need; }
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
      dp_ui_view_underlay_mix(fb, ui->underlay_pixels, ui->bare_pixels, (size_t)need, m_alpha, labels);
    }
    /* its parts come in one after another, as the site's viewIn() brings .card-title, .pf-body and .view-bar, and
       leave together; the logo and the sound's button stay where they stand */
    if (ui->layer_pixels && ui->base_pixels && ui->base_cap >= need && ui->view_phase != 3) {
      memcpy(ui->base_pixels, fb, (size_t)need * sizeof(uint32_t));
      memcpy(ui->layer_pixels, fb, (size_t)need * sizeof(uint32_t));
      int CH = ui->last_band_h;
      uint32_t *cb = ui->layer_pixels + (size_t)top_h * (size_t)W;
      (void)pf_content_pass(ui, view, player, cb, W, CH, col_x, col_w, -ui->scroll_px, pal, 0);
      if (ui->keyed && ui->focus >= 0 && ui->focus < ui->stop_count) {
        dp_ui_draw_outline(cb, W, CH, ui->stop_x[ui->focus], ui->stop_y[ui->focus] - ui->scroll_px,
                           ui->stop_w[ui->focus], ui->stop_h[ui->focus], 4, 2, pal->blue);
      }
      int band0 = top_h, band1 = top_h + CH;
      int ty0 = top_h + ui->title_top - ui->scroll_px, ty1 = top_h + ui->title_bot - ui->scroll_px;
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
  int top = ui->stop_y[idx] - 16;
  int bot = ui->stop_y[idx] + ui->stop_h[idx] + 16;
  if (top < ui->scroll_px) ui->scroll_px = top < 0 ? 0 : top;
  else if (bot > ui->scroll_px + ui->last_band_h) ui->scroll_px = bot - ui->last_band_h;
  if (ui->scroll_px < 0) ui->scroll_px = 0;
  if (ui->scroll_px > ui->max_scroll) ui->scroll_px = ui->max_scroll;
}

static int pf_trigger_stop(dp_profile_ui *ui, const dp_player_view *player, int idx) {
  if (idx < 0 || idx >= ui->stop_count) return DP_PROFILE_ACT_NONE;
  int act = ui->stop_act[idx];
  if (act == DP_PROFILE_ACT_GAME_TROPHIES) {
    ui->selected_game_idx = ui->stop_arg[idx];
    ui->last_sound = DP_UI_SND_OPEN;
    return act;
  }
  if (act == DP_PROFILE_ACT_VIEW_PLAYER) {
    if (!ui->lookup_editing) {
      ui->lookup_editing = 1;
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
  ui->max_scroll = content_h > ui->last_band_h ? (content_h - ui->last_band_h) : 0;

  if (ui_keys & DP_UI_SOUND) return DP_PROFILE_ACT_TOGGLE_SOUND;
  if (ui_keys & DP_UI_BACK) {
    if (ui->lookup_editing) {
      ui->lookup_editing = 0;
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_PROFILE_ACT_NONE;
    }
    ui->last_sound = DP_UI_SND_CLOSE;
    return DP_PROFILE_ACT_BACK;
  }

  if (mouse_clicked) {
    if (pf_pt_in(mouse_x, mouse_y, ui->last_status.x, ui->last_status.y, ui->last_status.w, ui->last_status.h)) {
      return DP_PROFILE_ACT_TOGGLE_SOUND;
    }
    if (pf_pt_in(mouse_x, mouse_y, ui->last_back_x, ui->last_back_y, ui->last_back_w, ui->last_back_h)) {
      ui->lookup_editing = 0;
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_PROFILE_ACT_BACK;
    }
    if (mouse_y >= ui->last_band_y && mouse_y < ui->last_band_y + ui->last_band_h) {
      int doc_y = (mouse_y - ui->last_band_y) + ui->scroll_px;
      for (int i = 0; i < ui->stop_count; i++) {
        if (pf_pt_in(mouse_x, doc_y, ui->stop_x[i], ui->stop_y[i], ui->stop_w[i], ui->stop_h[i])) {
          ui->focus = i;
          if (ui->stop_act[i] != DP_PROFILE_ACT_VIEW_PLAYER) ui->lookup_editing = 0;
          return pf_trigger_stop(ui, player, i);
        }
      }
      ui->lookup_editing = 0;
    }
  }

  if (ui->lookup_editing) {
    if (ui_keys & DP_UI_ACTIVATE) {
      ui->lookup_editing = 0;
      if (ui->player_query[0]) {
        ui->last_sound = DP_UI_SND_OPEN;
        return DP_PROFILE_ACT_VIEW_PLAYER;
      }
    }
    return DP_PROFILE_ACT_NONE;
  }

  if (ui->stop_count > 0) {
    if (ui_keys & DP_UI_HOME) {
      ui->focus = 0;
      ui->scroll_px = 0;
      ui->last_sound = DP_UI_SND_MOVE;
      return DP_PROFILE_ACT_NONE;
    }
    if (ui_keys & DP_UI_END) {
      ui->focus = ui->stop_count - 1;
      pf_ensure_visible(ui, ui->focus);
      ui->last_sound = DP_UI_SND_MOVE;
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
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_PROFILE_ACT_NONE;
    }
    if (ui_keys & DP_UI_ACTIVATE) {
      return pf_trigger_stop(ui, player, ui->focus);
    }
  }
  return DP_PROFILE_ACT_NONE;
}

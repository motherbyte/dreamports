/*
 * Pure-C11 docked 4x10 pixel-art Controller On-Screen Keyboard (OSK) for
 * Dreamports catalog search. Zero SDL3 headers, zero per-frame allocations.
 *
 * SPDX-License-Identifier: MIT
 */

#include "osk_ui.h"
#include "font.h"
#include "tokens.h"

#include <string.h>

#define OSK_ANIM_MS 180u
#define OSK_ROWS 4
#define OSK_MAX_ROW_KEYS 10
#define OSK_HALF_COLS 20

typedef enum osk_key_kind {
  OSK_KEY_CHAR = 0,
  OSK_KEY_PAGE = 1,
  OSK_KEY_BKSP = 2,
  OSK_KEY_SPACE = 3,
  OSK_KEY_CLEAR = 4,
  OSK_KEY_DONE = 5
} osk_key_kind;

typedef struct osk_key_def {
  const char *label;
  const char *value;
  uint8_t half_x0; /* in [0..20] half-columns */
  uint8_t half_x1;
  uint8_t kind;
} osk_key_def;

typedef struct osk_row_def {
  int count;
  osk_key_def keys[OSK_MAX_ROW_KEYS];
} osk_row_def;

static const osk_row_def OSK_PAGES[2][OSK_ROWS] = {
  /* Page 0: Alpha */
  {
    { 10, {
      { "q", "q",  0,  2, OSK_KEY_CHAR },
      { "w", "w",  2,  4, OSK_KEY_CHAR },
      { "e", "e",  4,  6, OSK_KEY_CHAR },
      { "r", "r",  6,  8, OSK_KEY_CHAR },
      { "t", "t",  8, 10, OSK_KEY_CHAR },
      { "y", "y", 10, 12, OSK_KEY_CHAR },
      { "u", "u", 12, 14, OSK_KEY_CHAR },
      { "i", "i", 14, 16, OSK_KEY_CHAR },
      { "o", "o", 16, 18, OSK_KEY_CHAR },
      { "p", "p", 18, 20, OSK_KEY_CHAR }
    }},
    { 10, {
      { "a", "a",  0,  2, OSK_KEY_CHAR },
      { "s", "s",  2,  4, OSK_KEY_CHAR },
      { "d", "d",  4,  6, OSK_KEY_CHAR },
      { "f", "f",  6,  8, OSK_KEY_CHAR },
      { "g", "g",  8, 10, OSK_KEY_CHAR },
      { "h", "h", 10, 12, OSK_KEY_CHAR },
      { "j", "j", 12, 14, OSK_KEY_CHAR },
      { "k", "k", 14, 16, OSK_KEY_CHAR },
      { "l", "l", 16, 18, OSK_KEY_CHAR },
      { "-", "-", 18, 20, OSK_KEY_CHAR }
    }},
    { 9, {
      { "123",  "",   0,  3, OSK_KEY_PAGE },
      { "z",    "z",  3,  5, OSK_KEY_CHAR },
      { "x",    "x",  5,  7, OSK_KEY_CHAR },
      { "c",    "c",  7,  9, OSK_KEY_CHAR },
      { "v",    "v",  9, 11, OSK_KEY_CHAR },
      { "b",    "b", 11, 13, OSK_KEY_CHAR },
      { "n",    "n", 13, 15, OSK_KEY_CHAR },
      { "m",    "m", 15, 17, OSK_KEY_CHAR },
      { "Bksp", "",  17, 20, OSK_KEY_BKSP }
    }},
    { 3, {
      { "Space", " ",  0,  8, OSK_KEY_SPACE },
      { "Clear", "",   8, 12, OSK_KEY_CLEAR },
      { "Done",  "",  12, 20, OSK_KEY_DONE }
    }}
  },
  /* Page 1: Digits & Symbols */
  {
    { 10, {
      { "1", "1",  0,  2, OSK_KEY_CHAR },
      { "2", "2",  2,  4, OSK_KEY_CHAR },
      { "3", "3",  4,  6, OSK_KEY_CHAR },
      { "4", "4",  6,  8, OSK_KEY_CHAR },
      { "5", "5",  8, 10, OSK_KEY_CHAR },
      { "6", "6", 10, 12, OSK_KEY_CHAR },
      { "7", "7", 12, 14, OSK_KEY_CHAR },
      { "8", "8", 14, 16, OSK_KEY_CHAR },
      { "9", "9", 16, 18, OSK_KEY_CHAR },
      { "0", "0", 18, 20, OSK_KEY_CHAR }
    }},
    { 10, {
      { "!", "!",  0,  2, OSK_KEY_CHAR },
      { "@", "@",  2,  4, OSK_KEY_CHAR },
      { "#", "#",  4,  6, OSK_KEY_CHAR },
      { "$", "$",  6,  8, OSK_KEY_CHAR },
      { "%", "%",  8, 10, OSK_KEY_CHAR },
      { "&", "&", 10, 12, OSK_KEY_CHAR },
      { "(", "(", 12, 14, OSK_KEY_CHAR },
      { ")", ")", 14, 16, OSK_KEY_CHAR },
      { "_", "_", 16, 18, OSK_KEY_CHAR },
      { "+", "+", 18, 20, OSK_KEY_CHAR }
    }},
    { 9, {
      { "ABC",  "",    0,  3, OSK_KEY_PAGE },
      { ":",    ":",   3,  5, OSK_KEY_CHAR },
      { ";",    ";",   5,  7, OSK_KEY_CHAR },
      { "'",    "'",   7,  9, OSK_KEY_CHAR },
      { "\"",   "\"",  9, 11, OSK_KEY_CHAR },
      { ",",    ",",  11, 13, OSK_KEY_CHAR },
      { ".",    ".",  13, 15, OSK_KEY_CHAR },
      { "/",    "/",  15, 17, OSK_KEY_CHAR },
      { "Bksp", "",   17, 20, OSK_KEY_BKSP }
    }},
    { 3, {
      { "Space", " ",  0,  8, OSK_KEY_SPACE },
      { "Clear", "",   8, 12, OSK_KEY_CLEAR },
      { "Done",  "",  12, 20, OSK_KEY_DONE }
    }}
  }
};

typedef struct osk_geom {
  int px, py, pw, ph;
  int inner_x, inner_y, inner_w, inner_h;
  int gap;
  int row_h;
  int compact;
} osk_geom;

static double osk_ease_out(double t) {
  if (t <= 0.0) return 0.0;
  if (t >= 1.0) return 1.0;
  double u = 1.0 - t;
  return 1.0 - u * u * u;
}

int dp_osk_ui_height(int vp_w, int vp_h) {
  return (vp_w < 560 || vp_h < 500) ? 168 : 196;
}

static void osk_compute_geom(const dp_osk_ui *osk, int vp_w, int vp_h, int bottom_y, osk_geom *g) {
  int compact = (vp_w < 560 || vp_h < 500) ? 1 : 0;
  int ph = dp_osk_ui_height(vp_w, vp_h);
  int margin_x = (vp_w < 360) ? 6 : 12;
  int pw = vp_w - margin_x * 2;
  if (pw > 620) pw = 620;
  if (pw < 260) pw = vp_w > 0 ? vp_w : 260;
  int px = (vp_w - pw) / 2;
  int rest_y = bottom_y - ph;
  if (rest_y < 4) rest_y = 4;

  int slide_dy = 0;
  if (osk && osk->open && osk->anim_ms < OSK_ANIM_MS) {
    double e = osk_ease_out((double)osk->anim_ms / (double)OSK_ANIM_MS);
    slide_dy = (int)((1.0 - e) * (double)(ph + 8) + 0.5);
  }

  int pad_x = (pw < 420) ? 6 : (compact ? 8 : 12);
  int pad_y = compact ? 8 : 12;
  int gap = (pw < 420) ? 2 : 4;

  g->px = px;
  g->py = rest_y + slide_dy;
  g->pw = pw;
  g->ph = ph;
  g->inner_x = px + pad_x;
  g->inner_y = g->py + pad_y;
  g->inner_w = pw - pad_x * 2;
  g->inner_h = ph - pad_y * 2;
  g->gap = gap;
  g->row_h = (g->inner_h - gap * (OSK_ROWS - 1)) / OSK_ROWS;
  if (g->row_h < 28) g->row_h = 28;
  g->compact = compact;
}

static void osk_key_rect(const osk_geom *g, int page, int row, int col, int *ox, int *oy, int *ow, int *oh) {
  const osk_row_def *r = &OSK_PAGES[page ? 1 : 0][row];
  const osk_key_def *k = &r->keys[col];
  int x0 = g->inner_x + ((int)k->half_x0 * (g->inner_w + g->gap)) / OSK_HALF_COLS;
  int x1 = g->inner_x + ((int)k->half_x1 * (g->inner_w + g->gap)) / OSK_HALF_COLS - g->gap;
  if (x1 <= x0 + 4) x1 = x0 + 4;
  *ox = x0;
  *oy = g->inner_y + row * (g->row_h + g->gap);
  *ow = x1 - x0;
  *oh = g->row_h;
}

static void osk_clamp_focus(dp_osk_ui *osk) {
  if (!osk) return;
  osk->page = osk->page ? 1 : 0;
  if (osk->row < 0) osk->row = 0;
  if (osk->row >= OSK_ROWS) osk->row = OSK_ROWS - 1;
  int n = OSK_PAGES[osk->page][osk->row].count;
  if (osk->col < 0) osk->col = 0;
  if (osk->col >= n) osk->col = n - 1;
}

static int osk_nearest_col_in_row(int page, int from_row, int from_col, int to_row) {
  const osk_row_def *src = &OSK_PAGES[page ? 1 : 0][from_row];
  const osk_row_def *dst = &OSK_PAGES[page ? 1 : 0][to_row];
  int fc = from_col < 0 ? 0 : (from_col >= src->count ? src->count - 1 : from_col);
  int cx2 = (int)src->keys[fc].half_x0 + (int)src->keys[fc].half_x1;
  int best = 0;
  int best_d = 9999;
  for (int i = 0; i < dst->count; i++) {
    int dx2 = (int)dst->keys[i].half_x0 + (int)dst->keys[i].half_x1;
    int d = dx2 - cx2;
    if (d < 0) d = -d;
    if (d < best_d) {
      best_d = d;
      best = i;
    }
  }
  return best;
}

static dp_osk_result osk_activate_key(dp_osk_ui *osk, int row, int col, char out_utf8[8]) {
  const osk_key_def *k = &OSK_PAGES[osk->page ? 1 : 0][row].keys[col];
  switch ((osk_key_kind)k->kind) {
    case OSK_KEY_CHAR:
    case OSK_KEY_SPACE:
      if (out_utf8) {
        size_t len = strlen(k->value);
        if (len >= 8u) len = 7u;
        memcpy(out_utf8, k->value, len);
        out_utf8[len] = '\0';
      }
      osk->last_sound = DP_UI_SND_TICK;
      return DP_OSK_RES_CHAR;
    case OSK_KEY_PAGE:
      osk->page ^= 1;
      osk_clamp_focus(osk);
      osk->last_sound = DP_UI_SND_TOGGLE;
      return DP_OSK_RES_NONE;
    case OSK_KEY_BKSP:
      osk->last_sound = DP_UI_SND_BACK;
      return DP_OSK_RES_BACKSPACE;
    case OSK_KEY_CLEAR:
      osk->last_sound = DP_UI_SND_BACK;
      return DP_OSK_RES_CLEAR;
    case OSK_KEY_DONE:
      osk->last_sound = DP_UI_SND_SELECT;
      return DP_OSK_RES_DONE;
    default:
      return DP_OSK_RES_NONE;
  }
}

void dp_osk_ui_init(dp_osk_ui *osk) {
  if (!osk) return;
  memset(osk, 0, sizeof *osk);
  osk->hover_row = -1;
  osk->hover_col = -1;
  osk->last_sound = -1;
}

void dp_osk_ui_set_open(dp_osk_ui *osk, int open, dp_motion_pref motion) {
  if (!osk) return;
  int want = open ? 1 : 0;
  if (want == osk->open) {
    if (want && motion == DP_MOTION_CALM) osk->anim_ms = OSK_ANIM_MS;
    return;
  }
  osk->open = want;
  osk->hover_row = -1;
  osk->hover_col = -1;
  osk->mouse_down = 0;
  if (want) {
    osk->anim_ms = (motion == DP_MOTION_CALM) ? OSK_ANIM_MS : 0u;
    osk_clamp_focus(osk);
  } else {
    osk->anim_ms = 0u;
  }
}

void dp_osk_ui_tick(dp_osk_ui *osk, uint32_t dt_ms) {
  if (!osk || !osk->open) return;
  if (osk->anim_ms < OSK_ANIM_MS) {
    if (dt_ms >= OSK_ANIM_MS - osk->anim_ms) osk->anim_ms = OSK_ANIM_MS;
    else osk->anim_ms += dt_ms;
  }
}

int dp_osk_ui_is_animating(const dp_osk_ui *osk) {
  return (osk && osk->open && osk->anim_ms < OSK_ANIM_MS) ? 1 : 0;
}

int dp_osk_ui_contains_point(const dp_osk_ui *osk, int vp_w, int vp_h, int bottom_y, int x, int y) {
  if (!osk || !osk->open || x < 0 || y < 0) return 0;
  osk_geom g;
  osk_compute_geom(osk, vp_w, vp_h, bottom_y, &g);
  return x >= g.px && x < g.px + g.pw && y >= g.py && y < g.py + g.ph;
}

dp_osk_result dp_osk_ui_step_input(
  dp_osk_ui *osk,
  int vp_w,
  int vp_h,
  int bottom_y,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  char out_utf8[8]
) {
  if (out_utf8) out_utf8[0] = '\0';
  if (!osk || !osk->open) return DP_OSK_RES_NONE;
  osk->last_sound = -1;
  osk_clamp_focus(osk);

  osk_geom g;
  osk_compute_geom(osk, vp_w, vp_h, bottom_y, &g);

  /* Update hover coordinates from pointer */
  osk->hover_row = -1;
  osk->hover_col = -1;
  if (mouse_x >= g.px && mouse_x < g.px + g.pw && mouse_y >= g.py && mouse_y < g.py + g.ph) {
    for (int r = 0; r < OSK_ROWS; r++) {
      int n = OSK_PAGES[osk->page][r].count;
      for (int c = 0; c < n; c++) {
        int kx, ky, kw, kh;
        osk_key_rect(&g, osk->page, r, c, &kx, &ky, &kw, &kh);
        if (mouse_x >= kx && mouse_x < kx + kw && mouse_y >= ky && mouse_y < ky + kh) {
          osk->hover_row = r;
          osk->hover_col = c;
          break;
        }
      }
      if (osk->hover_row >= 0) break;
    }
  }

  if (mouse_clicked && osk->hover_row >= 0 && osk->hover_col >= 0) {
    osk->row = osk->hover_row;
    osk->col = osk->hover_col;
    return osk_activate_key(osk, osk->row, osk->col, out_utf8);
  }

  if (ui_keys == 0u) return DP_OSK_RES_NONE;

  /* Clear pointer hover when navigating with keyboard/controller */
  osk->hover_row = -1;
  osk->hover_col = -1;

  if (ui_keys & DP_UI_BACK) {
    osk->last_sound = DP_UI_SND_BACK;
    return DP_OSK_RES_CANCEL;
  }
  if ((ui_keys & DP_UI_PLAY) && !(ui_keys & DP_UI_PROFILE)) {
    osk->last_sound = DP_UI_SND_SELECT;
    return DP_OSK_RES_DONE;
  }
  if (ui_keys & DP_UI_SECONDARY) {
    osk->last_sound = DP_UI_SND_BACK;
    return DP_OSK_RES_BACKSPACE;
  }
  if ((ui_keys & (DP_UI_ABOUT | DP_UI_TROPHIES)) == (DP_UI_ABOUT | DP_UI_TROPHIES)) {
    if (out_utf8) {
      out_utf8[0] = ' ';
      out_utf8[1] = '\0';
    }
    osk->last_sound = DP_UI_SND_TICK;
    return DP_OSK_RES_CHAR;
  }

  if (ui_keys & DP_UI_LEFT) {
    int n = OSK_PAGES[osk->page][osk->row].count;
    osk->col = (osk->col + n - 1) % n;
    osk->last_sound = DP_UI_SND_MOVE;
    return DP_OSK_RES_NONE;
  }
  if (ui_keys & DP_UI_RIGHT) {
    int n = OSK_PAGES[osk->page][osk->row].count;
    osk->col = (osk->col + 1) % n;
    osk->last_sound = DP_UI_SND_MOVE;
    return DP_OSK_RES_NONE;
  }
  if (ui_keys & DP_UI_UP) {
    if (osk->row > 0) {
      int next_r = osk->row - 1;
      osk->col = osk_nearest_col_in_row(osk->page, osk->row, osk->col, next_r);
      osk->row = next_r;
      osk->last_sound = DP_UI_SND_MOVE;
    } else {
      osk->last_sound = DP_UI_SND_EDGE;
    }
    return DP_OSK_RES_NONE;
  }
  if (ui_keys & DP_UI_DOWN) {
    if (osk->row + 1 < OSK_ROWS) {
      int next_r = osk->row + 1;
      osk->col = osk_nearest_col_in_row(osk->page, osk->row, osk->col, next_r);
      osk->row = next_r;
      osk->last_sound = DP_UI_SND_MOVE;
      return DP_OSK_RES_NONE;
    }
    osk->last_sound = DP_UI_SND_SELECT;
    return DP_OSK_RES_DONE;
  }
  if (ui_keys & DP_UI_ACTIVATE) {
    return osk_activate_key(osk, osk->row, osk->col, out_utf8);
  }
  return DP_OSK_RES_NONE;
}

void dp_osk_ui_render(
  const dp_osk_ui *osk,
  uint32_t *fb,
  int vp_w,
  int vp_h,
  int bottom_y,
  dp_ui_input_mode input_mode,
  const dp_theme_palette *pal
) {
  if (!osk || !osk->open || !fb || !pal || vp_w <= 0 || vp_h <= 0) return;

  osk_geom g;
  osk_compute_geom(osk, vp_w, vp_h, bottom_y, &g);

  /* Docked panel container: pal->paper fill, 2px pal->line notched outer border */
  dp_ui_draw_notched_outer(fb, vp_w, vp_h, g.px, g.py, g.pw, g.ph, pal->paper, pal->line);

  int page = osk->page ? 1 : 0;
  int show_focus = (input_mode != DP_UI_INPUT_TOUCH);
  dp_font_style char_font = g.compact ? DP_FONT_13_5 : DP_FONT_14;
  dp_font_style word_font = g.compact ? DP_FONT_11_5 : DP_FONT_12_5;

  int fx = 0, fy = 0, fw = 0, fh = 0, has_focus = 0;

  for (int r = 0; r < OSK_ROWS; r++) {
    int n = OSK_PAGES[page][r].count;
    for (int c = 0; c < n; c++) {
      const osk_key_def *k = &OSK_PAGES[page][r].keys[c];
      int kx, ky, kw, kh;
      osk_key_rect(&g, page, r, c, &kx, &ky, &kw, &kh);

      int is_foc = show_focus && (r == osk->row && c == osk->col);
      int is_hov = (r == osk->hover_row && c == osk->hover_col);
      int dy = (is_hov && osk->mouse_down) ? 1 : 0;

      uint32_t bg = pal->paper;
      uint32_t bd = pal->line;
      uint32_t fg = pal->ink;

      if (k->kind == OSK_KEY_DONE) {
        bg = (is_foc || is_hov) ? pal->act : pal->sky;
        bd = bg;
        fg = (is_foc || is_hov) ? pal->on_act : DP_TOK_ON_SKY;
      } else if (is_foc) {
        bg = pal->sky;
        bd = pal->sky;
        fg = DP_TOK_ON_SKY;
      } else if (is_hov) {
        bg = pal->hover;
        bd = pal->sky;
        fg = pal->ink;
      } else if (k->kind == OSK_KEY_PAGE || k->kind == OSK_KEY_BKSP || k->kind == OSK_KEY_CLEAR) {
        bg = pal->hover;
        bd = pal->line;
        fg = pal->ink;
      }

      dp_ui_draw_notched_outer(fb, vp_w, vp_h, kx, ky + dy, kw, kh, bg, bd);

      dp_font_style fst = (k->kind == OSK_KEY_CHAR) ? char_font : word_font;
      int tw = dp_font_measure(fst, k->label);
      int tx = kx + (kw - tw) / 2;
      int ty = ky + dy + dp_font_line_top(fst, kh);
      if (tw <= kw - 4) {
        dp_font_draw(fb, vp_w, vp_h, tx, ty, fst, fg, k->label);
      } else if (kw > 6) {
        dp_font_draw_clipped(fb, vp_w, vp_h, kx + 3, ty, kw - 6, fst, fg, k->label);
      }

      if (is_foc) {
        fx = kx;
        fy = ky + dy;
        fw = kw;
        fh = kh;
        has_focus = 1;
      }
    }
  }

  /* Draw 2px blue focus ring on top of neighboring keys so it never clips */
  if (has_focus && fw > 0 && fh > 0) {
    dp_ui_draw_outline(fb, vp_w, vp_h, fx, fy, fw, fh,
                       DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->blue);
  }
}

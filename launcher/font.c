/*
 * Pure C11 Monocraft font renderer over baked glyph alpha atlases.
 * Zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "font.h"
#include "canvas.h"
#include "monocraft_font.h"

#include <stddef.h>
#include <string.h>

static const dp_monocraft_glyph *s_ascii_lut[DP_FONT_STYLE_COUNT][128];
static uint8_t s_ascii_lut_init[DP_FONT_STYLE_COUNT];

static void init_ascii_lut(int idx) {
  const dp_monocraft_face *face = &dp_monocraft_faces[idx];
  for (size_t i = 0u; i < face->count; i++) {
    uint32_t cp = face->glyphs[i].codepoint;
    if (cp >= 128u) break;
    s_ascii_lut[idx][cp] = &face->glyphs[i];
  }
  s_ascii_lut_init[idx] = 1u;
}

static const dp_monocraft_face *get_face(dp_font_style style) {
  int idx = (int)style;
  if (idx < 0 || idx >= (int)DP_FONT_STYLE_COUNT) idx = (int)DP_FONT_MD;
  if (!s_ascii_lut_init[idx]) init_ascii_lut(idx);
  return &dp_monocraft_faces[idx];
}

static uint32_t decode_utf8(const char **p, const char *end) {
  const unsigned char *s = (const unsigned char *)(*p);
  const unsigned char *limit = (const unsigned char *)end;
  if (!s || (limit && s >= limit) || *s == 0u) return 0u;

  unsigned char c = s[0];
  if (c < 0x80u) {
    *p = (const char *)(s + 1);
    return (uint32_t)c;
  }
  if ((c & 0xE0u) == 0xC0u) {
    if ((!limit || s + 1 < limit) && (s[1] & 0xC0u) == 0x80u) {
      uint32_t cp = ((uint32_t)(c & 0x1Fu) << 6) | (uint32_t)(s[1] & 0x3Fu);
      *p = (const char *)(s + 2);
      return cp >= 0x80u ? cp : (uint32_t)'?';
    }
  } else if ((c & 0xF0u) == 0xE0u) {
    if ((!limit || s + 2 < limit) && (s[1] & 0xC0u) == 0x80u && (s[2] & 0xC0u) == 0x80u) {
      uint32_t cp = ((uint32_t)(c & 0x0Fu) << 12) |
                    ((uint32_t)(s[1] & 0x3Fu) << 6) |
                    (uint32_t)(s[2] & 0x3Fu);
      *p = (const char *)(s + 3);
      return cp >= 0x800u ? cp : (uint32_t)'?';
    }
  } else if ((c & 0xF8u) == 0xF0u) {
    if ((!limit || s + 3 < limit) && (s[1] & 0xC0u) == 0x80u &&
        (s[2] & 0xC0u) == 0x80u && (s[3] & 0xC0u) == 0x80u) {
      uint32_t cp = ((uint32_t)(c & 0x07u) << 18) |
                    ((uint32_t)(s[1] & 0x3Fu) << 12) |
                    ((uint32_t)(s[2] & 0x3Fu) << 6) |
                    (uint32_t)(s[3] & 0x3Fu);
      *p = (const char *)(s + 4);
      return cp >= 0x10000u ? cp : (uint32_t)'?';
    }
  }

  *p = (const char *)(s + 1);
  return (uint32_t)'?';
}

static const dp_monocraft_glyph *find_glyph(const dp_monocraft_face *face, uint32_t cp) {
  if (cp < 128u) {
    ptrdiff_t idx = face - dp_monocraft_faces;
    if (idx >= 0 && idx < (ptrdiff_t)DP_FONT_STYLE_COUNT) {
      if (!s_ascii_lut_init[idx]) init_ascii_lut((int)idx);
      return s_ascii_lut[idx][cp];
    }
  }
  size_t lo = 0u;
  size_t hi = face->count;
  while (lo < hi) {
    size_t mid = lo + (hi - lo) / 2u;
    uint32_t mcp = face->glyphs[mid].codepoint;
    if (mcp == cp) return &face->glyphs[mid];
    if (mcp < cp) lo = mid + 1u;
    else hi = mid;
  }
  return NULL;
}

static const dp_monocraft_glyph *resolve_glyph(const dp_monocraft_face *face, uint32_t cp) {
  if (cp == (uint32_t)'\t') cp = (uint32_t)' ';
  const dp_monocraft_glyph *g = find_glyph(face, cp);
  if (g) return g;
  g = find_glyph(face, (uint32_t)'?');
  if (g) return g;
  return face->count > 0u ? &face->glyphs[0] : NULL;
}

/* Exact (x + 127) / 255 for all x in [0, 65025] (max v = 65152 <= 65534). */
static inline uint32_t div255_round(uint32_t x) {
  uint32_t v = x + 127u;
  return (v + 1u + (v >> 8)) >> 8;
}

static void draw_glyph(uint32_t *fb, int fb_w, int fb_h, int pen_x, int pen_y,
                       int clip_x1, const dp_monocraft_glyph *g, uint32_t rgba) {
  if (!fb || fb_w <= 0 || fb_h <= 0 || !g || g->width == 0u || g->height == 0u) return;
  int limit_x = (clip_x1 < fb_w) ? clip_x1 : fb_w;
  if (limit_x <= 0) return;
  uint32_t fg_a = (rgba >> 24) & 0xFFu;
  if (fg_a == 0u) return;

  int gx0 = pen_x + (int)g->x_off;
  int gy0 = pen_y + (int)g->y_off;
  int gw = (int)g->width;
  int gh = (int)g->height;
  if (dp_canvas_glyph(fb, fb_w, fb_h, gx0, gy0, clip_x1, dp_monocraft_alpha + g->data_off, gw, gh, rgba)) return;
  if (gx0 >= limit_x || gx0 + gw <= 0 || gy0 >= fb_h || gy0 + gh <= 0) return;

  int row0 = (gy0 < 0) ? -gy0 : 0;
  int row1 = (gy0 + gh > fb_h) ? (fb_h - gy0) : gh;
  int col0 = (gx0 < 0) ? -gx0 : 0;
  int col1 = (gx0 + gw > limit_x) ? (limit_x - gx0) : gw;
  if (row0 >= row1 || col0 >= col1) return;

  uint32_t fg_r = rgba & 0xFFu;
  uint32_t fg_g = (rgba >> 8) & 0xFFu;
  uint32_t fg_b = (rgba >> 16) & 0xFFu;
  uint32_t opaque_px = 0xFF000000u | (fg_b << 16) | (fg_g << 8) | fg_r;

  const uint8_t *alpha = dp_monocraft_alpha + g->data_off;
  int span = col1 - col0;
  for (int row = row0; row < row1; row++) {
    uint32_t *dp = fb + (size_t)(gy0 + row) * (size_t)fb_w + (size_t)(gx0 + col0);
    const uint8_t *ap = alpha + (size_t)row * (size_t)gw + (size_t)col0;
    for (int i = 0; i < span; i++) {
      uint32_t ga = (uint32_t)ap[i];
      if (ga == 0u) continue;
      uint32_t eff_a = (fg_a == 255u) ? ga : div255_round(ga * fg_a);
      if (eff_a == 0u) continue;
      if (eff_a == 255u) {
        dp[i] = opaque_px;
      } else {
        uint32_t dst = dp[i];
        uint32_t inv_a = 255u - eff_a;
        uint32_t dr = div255_round((fg_r * eff_a) + ((dst & 0xFFu) * inv_a));
        uint32_t dg = div255_round((fg_g * eff_a) + (((dst >> 8) & 0xFFu) * inv_a));
        uint32_t db = div255_round((fg_b * eff_a) + (((dst >> 16) & 0xFFu) * inv_a));
        uint32_t da = eff_a + div255_round(((dst >> 24) & 0xFFu) * inv_a);
        if (da > 255u) da = 255u;
        dp[i] = (da << 24) | (db << 16) | (dg << 8) | dr;
      }
    }
  }
}

/* A line's length in 64ths of a pixel: the letters of the sizes after the first four are not a whole number wide. */
static int measure_q6(const dp_monocraft_face *face, const char *p, const char *end) {
  int width = 0;
  while (p < end && *p != '\0') {
    uint32_t cp = decode_utf8(&p, end);
    if (cp == 0u) break;
    if (cp == (uint32_t)'\n' || cp == (uint32_t)'\r') continue;
    const dp_monocraft_glyph *g = resolve_glyph(face, cp);
    if (g) width += (int)g->x_adv_q6;
  }
  return width;
}

/*
 * The nearest whole pixel to a length, which is where a pen at that length draws from and how wide a line is
 * said to be: a width kept to a 64th is a little off its rule's, so rounding up would add a pixel to some lines.
 */
static int q6_round(int q6) { return (q6 + 32) >> 6; }

int dp_font_line_height(dp_font_style style) {
  return get_face(style)->line_height;
}

int dp_font_line_top(dp_font_style style, int line) {
  const dp_monocraft_face *face = get_face(style);
  int left = line - face->css_ascent - face->css_descent;
  /* a negative half rounds down too, as a browser's does */
  int half = left >= 0 ? left / 2 : -((-left + 1) / 2);
  return half + face->css_ascent - face->baseline;
}

int dp_font_baseline(dp_font_style style) {
  return get_face(style)->baseline;
}

int dp_font_measure_n(dp_font_style style, const char *utf8, size_t max_bytes) {
  if (!utf8 || max_bytes == 0u) return 0;
  const dp_monocraft_face *face = get_face(style);
  const char *p = utf8;
  const char *end = utf8 + max_bytes;
  return q6_round(measure_q6(face, p, end));
}

double dp_font_ch(dp_font_style style) {
  const dp_monocraft_glyph *g = resolve_glyph(get_face(style), (uint32_t)'0');
  return g ? (double)g->x_adv_q6 / 64.0 : 0.0;
}

int dp_font_measure(dp_font_style style, const char *utf8) {
  if (!utf8) return 0;
  return dp_font_measure_n(style, utf8, strlen(utf8));
}

void dp_font_ink_bounds(dp_font_style style, const char *utf8,
                        int *out_x0, int *out_x1, int *out_y0, int *out_y1) {
  int found = 0;
  int min_x = 0, max_x = 0, min_y = 0, max_y = 0;
  if (utf8 && utf8[0]) {
    const dp_monocraft_face *face = get_face(style);
    const char *p = utf8;
    const char *end = utf8 + strlen(utf8);
    int pen_q6 = 0;
    while (p < end && *p != '\0') {
      uint32_t cp = decode_utf8(&p, end);
      if (cp == 0u) break;
      if (cp == (uint32_t)'\n' || cp == (uint32_t)'\r') continue;
      const dp_monocraft_glyph *g = resolve_glyph(face, cp);
      if (!g) continue;
      if (g->width > 0u && g->height > 0u) {
        int gx0 = q6_round(pen_q6) + (int)g->x_off;
        int gy0 = (int)g->y_off;
        int gw = (int)g->width;
        int gh = (int)g->height;
        const uint8_t *alpha = dp_monocraft_alpha + g->data_off;
        for (int row = 0; row < gh; row++) {
          const uint8_t *arow = alpha + (size_t)row * (size_t)gw;
          for (int col = 0; col < gw; col++) {
            if (arow[col] == 0u) continue;
            int px = gx0 + col;
            int py = gy0 + row;
            if (!found) {
              min_x = px;
              max_x = px + 1;
              min_y = py;
              max_y = py + 1;
              found = 1;
            } else {
              if (px < min_x) min_x = px;
              if (px + 1 > max_x) max_x = px + 1;
              if (py < min_y) min_y = py;
              if (py + 1 > max_y) max_y = py + 1;
            }
          }
        }
      }
      pen_q6 += (int)g->x_adv_q6;
    }
  }
  if (out_x0) *out_x0 = found ? min_x : 0;
  if (out_x1) *out_x1 = found ? max_x : 0;
  if (out_y0) *out_y0 = found ? min_y : 0;
  if (out_y1) *out_y1 = found ? max_y : 0;
}

static int ellipsis_width_q6(const dp_monocraft_face *face) {
  const dp_monocraft_glyph *eg = resolve_glyph(face, 0x2026u);
  if (!eg) return 0;
  int adv_q6 = (int)eg->x_adv_q6;
  int ink_q6 = ((int)eg->x_off + (int)eg->width) * 64;
  int w = (ink_q6 > adv_q6) ? ink_q6 : adv_q6;
  return w > 0 ? w : 0;
}

static void draw_span_clipped(uint32_t *fb, int fb_w, int fb_h, int x, int y,
                              int clip_x1, dp_font_style style, uint32_t rgba,
                              const char *utf8, size_t nbytes, int append_ellipsis) {
  if (!fb || fb_w <= 0 || fb_h <= 0) return;
  const dp_monocraft_face *face = get_face(style);
  const char *p = utf8;
  const char *end = utf8 + nbytes;
  int pen_q6 = 0;
  while (p < end && *p != '\0') {
    uint32_t cp = decode_utf8(&p, end);
    if (cp == 0u) break;
    if (cp == (uint32_t)'\n' || cp == (uint32_t)'\r') continue;
    const dp_monocraft_glyph *g = resolve_glyph(face, cp);
    if (!g) continue;
    draw_glyph(fb, fb_w, fb_h, x + q6_round(pen_q6), y, clip_x1, g, rgba);
    pen_q6 += (int)g->x_adv_q6;
  }
  if (append_ellipsis) {
    const dp_monocraft_glyph *eg = resolve_glyph(face, 0x2026u);
    if (eg) draw_glyph(fb, fb_w, fb_h, x + q6_round(pen_q6), y, clip_x1, eg, rgba);
  }
}

static void draw_clipped_n(uint32_t *fb, int fb_w, int fb_h, int x, int y,
                           int max_w, dp_font_style style, uint32_t rgba,
                           const char *utf8, size_t len, int force_ellipsis) {
  if (!fb || fb_w <= 0 || fb_h <= 0 || !utf8 || max_w <= 0) return;
  const dp_monocraft_face *face = get_face(style);
  int clip_x1 = x + max_w;
  if (!force_ellipsis && dp_font_measure_n(style, utf8, len) <= max_w) {
    draw_span_clipped(fb, fb_w, fb_h, x, y, clip_x1, style, rgba, utf8, len, 0);
    return;
  }

  int ell_w = ellipsis_width_q6(face);
  int max_q6 = max_w * 64;
  if (ell_w > max_q6) return;

  const char *p = utf8;
  const char *end = utf8 + len;
  const char *fit_end = utf8;
  int used_w = 0;
  while (p < end && *p != '\0') {
    const char *prev = p;
    uint32_t cp = decode_utf8(&p, end);
    if (cp == 0u) break;
    if (cp == (uint32_t)'\n' || cp == (uint32_t)'\r') {
      fit_end = p;
      continue;
    }
    const dp_monocraft_glyph *g = resolve_glyph(face, cp);
    int adv = g ? (int)g->x_adv_q6 : 0;
    if (q6_round(used_w + adv) * 64 + ell_w > max_q6) {
      fit_end = prev;
      break;
    }
    used_w += adv;
    fit_end = p;
  }
  while (fit_end > utf8 && (fit_end[-1] == ' ' || fit_end[-1] == '\r')) fit_end--;
  draw_span_clipped(fb, fb_w, fb_h, x, y, clip_x1, style, rgba, utf8, (size_t)(fit_end - utf8), 1);
}

void dp_font_draw(uint32_t *fb, int fb_w, int fb_h, int x, int y,
                  dp_font_style style, uint32_t rgba, const char *utf8) {
  if (!fb || fb_w <= 0 || fb_h <= 0 || !utf8) return;
  draw_span_clipped(fb, fb_w, fb_h, x, y, fb_w, style, rgba, utf8, strlen(utf8), 0);
}

void dp_font_draw_clipped(uint32_t *fb, int fb_w, int fb_h, int x, int y,
                          int max_w, dp_font_style style, uint32_t rgba,
                          const char *utf8) {
  if (!fb || fb_w <= 0 || fb_h <= 0 || !utf8 || max_w <= 0) return;
  draw_clipped_n(fb, fb_w, fb_h, x, y, max_w, style, rgba, utf8, strlen(utf8), 0);
}

int dp_font_draw_wrapped(uint32_t *fb, int fb_w, int fb_h, int x, int y,
                         int max_w, int max_lines, int line_gap,
                         dp_font_style style, uint32_t rgba, const char *utf8) {
  if (!utf8 || max_w <= 0) return 0;
  const dp_monocraft_face *face = get_face(style);
  int lh = face->line_height;
  int step_y = lh + (line_gap > 0 ? line_gap : 0);
  int lines_drawn = 0;

  const char *p = utf8;
  const char *end = utf8 + strlen(utf8);
  while (p < end && *p != '\0') {
    if (max_lines > 0 && lines_drawn >= max_lines) break;

    if (max_lines > 0 && lines_drawn == max_lines - 1) {
      /* Final allowed line: clip remainder cleanly with ellipsis (budgeting ell_w inside max_w). */
      const char *nl = (const char *)memchr(p, '\n', (size_t)(end - p));
      if (nl) {
        draw_clipped_n(fb, fb_w, fb_h, x, y + lines_drawn * step_y, max_w, style, rgba,
                       p, (size_t)(nl - p), 1);
      } else {
        draw_clipped_n(fb, fb_w, fb_h, x, y + lines_drawn * step_y, max_w, style, rgba,
                       p, (size_t)(end - p), 0);
      }
      lines_drawn++;
      break;
    }

    const char *line_start = p;
    const char *last_space = NULL;
    const char *after_space = NULL;
    const char *scan = p;
    const char *fit_end = p;
    int width = 0;
    int hit_nl = 0;
    int broke = 0;

    while (scan < end && *scan != '\0') {
      const char *cur = scan;
      uint32_t cp = decode_utf8(&scan, end);
      if (cp == 0u) break;
      if (cp == (uint32_t)'\r') {
        fit_end = scan;
        continue;
      }
      if (cp == (uint32_t)'\n') {
        fit_end = cur;
        p = scan;
        hit_nl = 1;
        break;
      }
      const dp_monocraft_glyph *g = resolve_glyph(face, cp);
      int adv = g ? (int)g->x_adv_q6 : 0;
      if (width + adv > max_w * 64 && cur > line_start) {
        broke = 1;
        if (last_space && last_space > line_start) {
          fit_end = last_space;
          p = after_space;
        } else {
          fit_end = cur;
          p = cur;
        }
        break;
      }
      width += adv;
      fit_end = scan;
      if (cp == (uint32_t)' ') {
        last_space = cur;
        after_space = scan;
      }
    }

    /* the words ran out on this line, unless it broke at its last letter, whose word starts the next line */
    if (!hit_nl && !broke && scan >= end) p = end;
    /* Trim trailing spaces when wrapping mid-line. */
    if (!hit_nl && p == scan && scan < end) {
      while (fit_end > line_start && fit_end[-1] == ' ') fit_end--;
    }

    draw_span_clipped(fb, fb_w, fb_h, x, y + lines_drawn * step_y, x + max_w, style, rgba,
                      line_start, (size_t)(fit_end - line_start), 0);
    lines_drawn++;

    if (!hit_nl) {
      while (p < end && *p == ' ') p++;
    }
  }

  if (lines_drawn == 0) return 0;
  return lines_drawn * step_y - (line_gap > 0 ? line_gap : 0);
}

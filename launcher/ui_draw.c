/*
 * Pure-C11 Dreamports web-matching UI drawing primitives for native-resolution
 * framebuffers. Zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "ui_draw.h"
#include "canvas.h"
#include "font.h"
#include "systems_icons.h"
#include "pixel_icons.h"
#include "tokens.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_pad_style = DP_UI_PAD_STYLE_XBOX;

void dp_ui_set_pad_style(int style) {
  if (style == DP_UI_PAD_STYLE_PS || style == DP_UI_PAD_STYLE_NINTENDO) {
    s_pad_style = style;
  } else {
    s_pad_style = DP_UI_PAD_STYLE_XBOX;
  }
}

int dp_ui_get_pad_style(void) {
  return s_pad_style;
}

/* ---- What moves on its own between one frame and the next ----
   A corner button's colour as the pointer comes and goes, and a switch's knob as it is turned, move as the site's CSS
   transitions move them, wherever they are drawn. Each is kept by a key, from where it was last drawn, for as long as
   it goes on being drawn; one not drawn for two frames is forgotten, so it shows as it is when it comes back. The clock
   runs only once dp_ui_motion_tick() has been called, so a picture drawn without it shows everything at rest. */
#define UI_FADES 48
typedef struct {
  uint32_t key;
  float from;
  uint32_t ms, dur, seen;
  int aim;
} ui_fade;
static ui_fade s_fades[UI_FADES];
static uint32_t s_frame = 1u;
static int s_motion_runs, s_motion_calm;

enum { UI_FADE_EASE, UI_FADE_STEPS4 };

static double ui_bezier(double x1, double y1, double x2, double y2, double x);

void dp_ui_motion_tick(uint32_t dt_ms, int calm) {
  s_motion_runs = 1;
  s_motion_calm = calm ? 1 : 0;
  s_frame++;
  for (int i = 0; i < UI_FADES; i++) {
    ui_fade *f = &s_fades[i];
    if (!f->key) continue;
    if (s_frame - f->seen > 2u) {
      f->key = 0u;
      continue;
    }
    if (f->ms > 0u && (f->ms += dt_ms) - 1u >= f->dur) f->ms = 0u;
  }
}

static double ui_fade_level(const ui_fade *f, int kind) {
  double rest = f->aim ? 1.0 : 0.0;
  if (f->ms == 0u || f->dur == 0u || f->ms - 1u >= f->dur) return rest;
  double t = (double)(f->ms - 1u) / (double)f->dur;
  /* steps(4): a quarter of the way at a time, the last on arrival */
  double e = kind == UI_FADE_STEPS4 ? floor(t * 4.0) / 4.0 : ui_bezier(0.25, 0.1, 0.25, 1.0, t);
  return (double)f->from + (rest - (double)f->from) * e;
}

/* how far the one kept by `key` is from 0 to 1, heading for `aim` over `full_ms` for the whole way (and the part of it
   for the part of the way back, as a CSS transition turned back halfway), or there at once with `calm_stops` under
   Calm motion */
static double ui_fade_to(uint32_t key, int aim, uint32_t full_ms, int kind, int calm_stops) {
  aim = aim ? 1 : 0;
  if (!s_motion_runs || !key) return (double)aim;
  ui_fade *f = NULL, *oldest = &s_fades[0];
  for (int i = 0; i < UI_FADES; i++) {
    if (s_fades[i].key == key) {
      f = &s_fades[i];
      break;
    }
    if (!s_fades[i].key || (oldest->key && s_fades[i].seen < oldest->seen)) oldest = &s_fades[i];
  }
  if (!f) {
    f = oldest;
    memset(f, 0, sizeof *f);
    f->key = key;
    f->aim = aim;
  }
  f->seen = s_frame;
  if (aim != f->aim) {
    double now = ui_fade_level(f, kind);
    double way = aim ? 1.0 - now : now;
    f->from = (float)now;
    f->dur = (uint32_t)((double)full_ms * way + 0.5);
    f->ms = ((calm_stops && s_motion_calm) || f->dur == 0u) ? 0u : 1u;
    f->aim = aim;
  }
  return ui_fade_level(f, kind);
}

static uint32_t ui_mix(uint32_t a, uint32_t b, double t) {
  if (t <= 0.0) return a;
  if (t >= 1.0) return b;
  uint32_t out = 0u;
  for (int sh = 0; sh < 32; sh += 8) {
    double ca = (double)((a >> sh) & 0xFFu), cb = (double)((b >> sh) & 0xFFu);
    out |= ((uint32_t)(ca + (cb - ca) * t + 0.5) & 0xFFu) << sh;
  }
  return out;
}

static uint32_t blend_pixel(uint32_t dst, uint32_t fg_r, uint32_t fg_g, uint32_t fg_b, uint32_t fg_a) {
  if (fg_a == 0u) return dst;
  if (fg_a == 255u) return 0xFF000000u | (fg_b << 16) | (fg_g << 8) | fg_r;
  uint32_t inv = 255u - fg_a;
  uint32_t r = ((fg_r * fg_a) + ((dst & 0xFFu) * inv) + 127u) / 255u;
  uint32_t g = ((fg_g * fg_a) + (((dst >> 8) & 0xFFu) * inv) + 127u) / 255u;
  uint32_t b = ((fg_b * fg_a) + (((dst >> 16) & 0xFFu) * inv) + 127u) / 255u;
  uint32_t a = fg_a + ((((dst >> 24) & 0xFFu) * inv + 127u) / 255u);
  if (a > 255u) a = 255u;
  return (a << 24) | (b << 16) | (g << 8) | r;
}

static void clip_rect(int fb_w, int fb_h, int *x0, int *y0, int *x1, int *y1) {
  if (*x0 < 0) *x0 = 0;
  if (*y0 < 0) *y0 = 0;
  if (*x1 > fb_w) *x1 = fb_w;
  if (*y1 > fb_h) *y1 = fb_h;
}

void dp_ui_blend_rect(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, uint32_t rgba) {
  if (!fb || fb_w <= 0 || fb_h <= 0 || w <= 0 || h <= 0) return;
  uint32_t a = (rgba >> 24) & 0xFFu;
  if (a == 0u) return;
  if (dp_canvas_rect(fb, fb_w, fb_h, x, y, w, h, rgba)) return;

  int x0 = x, y0 = y, x1 = x + w, y1 = y + h;
  clip_rect(fb_w, fb_h, &x0, &y0, &x1, &y1);
  if (x0 >= x1 || y0 >= y1) return;

  if (a == 255u) {
    uint32_t px = rgba;
    for (int row = y0; row < y1; row++) {
      uint32_t *d = fb + (size_t)row * (size_t)fb_w;
      for (int col = x0; col < x1; col++) d[col] = px;
    }
    return;
  }

  uint32_t r = rgba & 0xFFu;
  uint32_t g = (rgba >> 8) & 0xFFu;
  uint32_t b = (rgba >> 16) & 0xFFu;
  for (int row = y0; row < y1; row++) {
    uint32_t *d = fb + (size_t)row * (size_t)fb_w;
    for (int col = x0; col < x1; col++) {
      d[col] = blend_pixel(d[col], r, g, b, a);
    }
  }
}

void dp_ui_fill_rect(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, uint32_t rgba) {
  dp_ui_blend_rect(fb, fb_w, fb_h, x, y, w, h, rgba);
}

void dp_ui_draw_line_h(uint32_t *fb, int fb_w, int fb_h, int x, int y, int len, int thickness, uint32_t rgba) {
  if (len <= 0 || thickness <= 0) return;
  dp_ui_blend_rect(fb, fb_w, fb_h, x, y, len, thickness, rgba);
}

void dp_ui_draw_line_v(uint32_t *fb, int fb_w, int fb_h, int x, int y, int len, int thickness, uint32_t rgba) {
  if (len <= 0 || thickness <= 0) return;
  dp_ui_blend_rect(fb, fb_w, fb_h, x, y, thickness, len, rgba);
}

void dp_ui_draw_dashed_rect(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, int thickness, int dash, uint32_t rgba) {
  if (!fb || w <= 0 || h <= 0 || thickness <= 0) return;
  if (dash <= 0) dash = 6;
  int step = dash * 2;
  for (int ox = 0; ox < w; ox += step) {
    int seg = (ox + dash <= w) ? dash : (w - ox);
    dp_ui_blend_rect(fb, fb_w, fb_h, x + ox, y, seg, thickness, rgba);
    dp_ui_blend_rect(fb, fb_w, fb_h, x + ox, y + h - thickness, seg, thickness, rgba);
  }
  for (int oy = 0; oy < h; oy += step) {
    int seg = (oy + dash <= h) ? dash : (h - oy);
    dp_ui_blend_rect(fb, fb_w, fb_h, x, y + oy, thickness, seg, rgba);
    dp_ui_blend_rect(fb, fb_w, fb_h, x + w - thickness, y + oy, thickness, seg, rgba);
  }
}

void dp_ui_bg_cache_free(dp_ui_bg_cache *cache) {
  if (!cache) return;
  dp_canvas_forget(cache->canvas_key);
  cache->canvas_key = 0u;
  free(cache->pixels);
  cache->pixels = NULL;
  cache->width = 0;
  cache->height = 0;
  cache->valid = 0;
}

static void render_page_bg(uint32_t *dst, int w, int h, const dp_theme_palette *pal, dp_theme_mode mode) {
  uint8_t br = 0u, bg = 0u, bb = 0u;
  uint8_t gr = 0u, gg = 0u, gb = 0u;
  dp_theme_rgba_to_rgb(pal->page, &br, &bg, &bb);
  dp_theme_rgba_to_rgb(pal->page_glow, &gr, &gg, &gb);

  /* Match global.css: light 900x560 at 50% 0 to 80%, dark 1200x600 at 50% -10% to 60%. */
  float cx = (mode == DP_THEME_MODE_DARK)
    ? ((float)w * (float)DP_TOK_DARK_GLOW_CX_PCT / 100.0f)
    : ((float)w * (float)DP_TOK_LIGHT_GLOW_CX_PCT / 100.0f);
  float cy = (mode == DP_THEME_MODE_DARK)
    ? ((float)DP_TOK_DARK_GLOW_CY_PCT / 100.0f * (float)h)
    : ((float)DP_TOK_LIGHT_GLOW_CY_PCT / 100.0f * (float)h);
  float rx = (mode == DP_THEME_MODE_DARK) ? (float)DP_TOK_DARK_GLOW_RX : (float)DP_TOK_LIGHT_GLOW_RX;
  float ry = (mode == DP_THEME_MODE_DARK) ? (float)DP_TOK_DARK_GLOW_RY : (float)DP_TOK_LIGHT_GLOW_RY;
  float cutoff = (mode == DP_THEME_MODE_DARK)
    ? ((float)DP_TOK_DARK_GLOW_STOP_PCT / 100.0f)
    : ((float)DP_TOK_LIGHT_GLOW_STOP_PCT / 100.0f);

  float inv_rx2 = 1.0f / (rx * rx);
  float inv_ry2 = 1.0f / (ry * ry);
  float inv_cutoff = 1.0f / cutoff;
  uint32_t base_px = 0xFF000000u | ((uint32_t)bb << 16) | ((uint32_t)bg << 8) | (uint32_t)br;

  for (int y = 0; y < h; y++) {
    float dy = (float)y - cy;
    float dy2 = dy * dy * inv_ry2;
    uint32_t *row = dst + (size_t)y * (size_t)w;
    if (dy2 >= cutoff * cutoff) {
      for (int x = 0; x < w; x++) row[x] = base_px;
      continue;
    }
    for (int x = 0; x < w; x++) {
      float dx = (float)x - cx;
      float d2 = dx * dx * inv_rx2 + dy2;
      if (d2 >= cutoff * cutoff) {
        row[x] = base_px;
      } else {
        float t = 1.0f - sqrtf(d2) * inv_cutoff;
        if (t < 0.0f) t = 0.0f;
        uint32_t rr = (uint32_t)((float)br + ((float)gr - (float)br) * t + 0.5f);
        uint32_t rg = (uint32_t)((float)bg + ((float)gg - (float)bg) * t + 0.5f);
        uint32_t rb = (uint32_t)((float)bb + ((float)gb - (float)bb) * t + 0.5f);
        row[x] = 0xFF000000u | (rb << 16) | (rg << 8) | rr;
      }
    }
  }
}

const uint32_t *dp_ui_page_bg_ensure(
  int w,
  int h,
  const dp_theme_palette *pal,
  dp_theme_mode mode,
  dp_ui_bg_cache *cache
) {
  if (w <= 0 || h <= 0 || !pal || !cache) return NULL;
  size_t n = (size_t)w * (size_t)h;
  dp_contrast_mode contrast = dp_theme_get_contrast();
  if (!cache->valid || !cache->pixels || cache->width != w || cache->height != h ||
      cache->mode != mode || cache->contrast != contrast) {
    dp_canvas_forget(cache->canvas_key);
    cache->canvas_key = dp_canvas_key();
    uint32_t *buf = (uint32_t *)realloc(cache->pixels, n * sizeof(uint32_t));
    if (!buf) return NULL;
    cache->pixels = buf;
    cache->width = w;
    cache->height = h;
    cache->mode = mode;
    cache->contrast = contrast;
    cache->valid = 1;
    render_page_bg(cache->pixels, w, h, pal, mode);
  }
  return cache->pixels;
}

int dp_ui_page_bg_canvas(uint32_t *fb, int w, int h, const dp_ui_bg_cache *cache) {
  if (!dp_canvas_on(fb)) return 0;
  const dp_canvas_pic pic = { cache->canvas_key, 0u, DP_CANVAS_KEPT, w, h, w, cache->pixels, NULL };
  return dp_canvas_pic_at(fb, w, h, 0, 0, &pic, 0, 0, w, h, 0u, 255);
}

void dp_ui_draw_page_bg(
  uint32_t *fb,
  int w,
  int h,
  const dp_theme_palette *pal,
  dp_theme_mode mode,
  dp_ui_bg_cache *cache
) {
  if (!fb || w <= 0 || h <= 0 || !pal) return;
  const uint32_t *cached = dp_ui_page_bg_ensure(w, h, pal, mode, cache);
  if (cached) {
    if (!dp_ui_page_bg_canvas(fb, w, h, cache)) memcpy(fb, cached, (size_t)w * (size_t)h * sizeof(uint32_t));
    return;
  }
  dp_canvas_settle(fb);
  render_page_bg(fb, w, h, pal, mode);
}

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
) {
  if (!fb || w <= 0 || h <= 0) return;
  dp_ui_blend_rect(fb, fb_w, fb_h, x, y, w, h, fill);
  if (border_px > 0 && ((border >> 24) & 0xFFu) > 0u) {
    dp_ui_blend_rect(fb, fb_w, fb_h, x, y - border_px, w, border_px, border);
    dp_ui_blend_rect(fb, fb_w, fb_h, x, y + h, w, border_px, border);
    dp_ui_blend_rect(fb, fb_w, fb_h, x - border_px, y, border_px, h, border);
    dp_ui_blend_rect(fb, fb_w, fb_h, x + w, y, border_px, h, border);
  }
}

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
) {
  if (!fb || w <= DP_TOK_FRAME_PX * 2 || h <= DP_TOK_FRAME_PX * 2) return;
  dp_ui_draw_notched_box(fb, W, H,
                         x + DP_TOK_FRAME_PX, y + DP_TOK_FRAME_PX,
                         w - DP_TOK_FRAME_PX * 2, h - DP_TOK_FRAME_PX * 2,
                         fill, border, DP_TOK_FRAME_PX);
}

static int keycap_inner_width_from(int tw, int iw) {
  int w = tw + 8;
  if (w < DP_TOK_KEYCAP_MIN_W) {
    w = DP_TOK_KEYCAP_MIN_W;
    /* Keep (w - iw) even so odd-width glyphs like M, Z, H get equal left/right padding. */
    if (((w - iw) & 1) != 0) w += 1;
  }
  return w;
}

static int keycap_inner_width(const char *label) {
  const char *text = label ? label : "";
  int tw = dp_font_measure(DP_FONT_11, text);
  int ix0 = 0, ix1 = 0, iy0 = 0, iy1 = 0;
  dp_font_ink_bounds(DP_FONT_11, text, &ix0, &ix1, &iy0, &iy1);
  int iw = (ix1 > ix0) ? (ix1 - ix0) : tw;
  return keycap_inner_width_from(tw, iw);
}

int dp_ui_draw_keycap(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  const char *label,
  const dp_theme_palette *pal,
  int active
) {
  if (!pal) return 0;
  const char *text = label ? label : "";
  int tw = dp_font_measure(DP_FONT_11, text);
  int ix0 = 0, ix1 = 0, iy0 = 0, iy1 = 0;
  dp_font_ink_bounds(DP_FONT_11, text, &ix0, &ix1, &iy0, &iy1);
  int iw = (ix1 > ix0) ? (ix1 - ix0) : tw;
  int ih = iy1 - iy0;
  int w = keycap_inner_width_from(tw, iw);
  int h = DP_TOK_KEYCAP_H;
  uint32_t bg = active ? pal->act : pal->chip;
  uint32_t fg = active ? pal->on_act : pal->on_chip;

  /* Outer border occupies [x, x+w+4) x [y, y+h+4), so place inner box at x+2, y+2. */
  dp_ui_draw_notched_box(fb, fb_w, fb_h, x + DP_TOK_FRAME_PX, y + DP_TOK_FRAME_PX, w, h, bg, bg, DP_TOK_FRAME_PX);
  int tx = x + DP_TOK_FRAME_PX + (w - iw) / 2 - ix0;
  /* True ink centering: 8px DP_FONT_11 caps sit at exact 7px top / 7px bottom inside 22px keycap. */
  int ty = (ih > 0)
    ? (y + DP_TOK_FRAME_PX + (h - ih) / 2 - iy0)
    : (y + DP_TOK_FRAME_PX + (h - 11 + 1) / 2 + dp_font_line_top(DP_FONT_11, 11));
  dp_font_draw(fb, fb_w, fb_h, tx, ty, DP_FONT_11, fg, text);
  return w + DP_TOK_FRAME_PX * 2;
}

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
) {
  if (!fb || !pal) return;
  if (disabled) {
    uint32_t fill = on ? ui_mix(pal->paper, pal->sky, 0.30) : pal->paper;
    uint32_t knob = on ? pal->dim : pal->line;
    dp_ui_draw_notched_box(fb, fb_w, fb_h, x + DP_TOK_FRAME_PX, y + DP_TOK_FRAME_PX,
                           DP_TOK_SWITCH_W, DP_TOK_SWITCH_H, fill, pal->line, DP_TOK_FRAME_PX);
    int kx = x + DP_TOK_FRAME_PX + 2 + (on ? 16 : 0);
    int ky = y + DP_TOK_FRAME_PX + 2;
    dp_ui_blend_rect(fb, fb_w, fb_h, kx, ky, DP_TOK_SWITCH_KNOB_PX, DP_TOK_SWITCH_KNOB_PX, knob);
    return;
  }

  uint32_t track = on ? pal->sky : pal->line;
  uint32_t off_base = (dp_theme_get_contrast() == DP_CONTRAST_MORE) ? pal->dim : pal->faint;
  uint32_t knob = on ? DP_TOK_ON_SKY : (hover ? pal->ink : off_base);
  dp_ui_draw_notched_box(fb, fb_w, fb_h, x + DP_TOK_FRAME_PX, y + DP_TOK_FRAME_PX,
                         DP_TOK_SWITCH_W, DP_TOK_SWITCH_H, track, track, DP_TOK_FRAME_PX);
  /* The knob slides across in four steps over 0.12 s, and at once with Calm motion (.switch-knob). */
  uint32_t key = widget_id
    ? (0xC0000000u | (widget_id & 0x3FFFFFFFu))
    : (0x80000000u | ((uint32_t)(x & 0x7FFF) << 15) | (uint32_t)(y & 0x7FFF));
  double over = ui_fade_to(key, on, DP_TOK_MS_SWITCH_KNOB, UI_FADE_STEPS4, 1);
  int kx = x + DP_TOK_FRAME_PX + 2 + (int)floor(16.0 * over + 0.5);
  int ky = y + DP_TOK_FRAME_PX + 2;
  dp_ui_blend_rect(fb, fb_w, fb_h, kx, ky, DP_TOK_SWITCH_KNOB_PX, DP_TOK_SWITCH_KNOB_PX, knob);
}

void dp_ui_draw_switch(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int on,
  const dp_theme_palette *pal
) {
  dp_ui_draw_switch_ex(fb, fb_w, fb_h, x, y, on, 0, 0, 0u, pal);
}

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
) {
  if (!fb || !pal || count <= 0 || w <= 4 || h <= 4) return;
  dp_font_style st = ((int)font >= 0 && (int)font < (int)DP_FONT_STYLE_COUNT) ? font : DP_FONT_13_5;
  int ix = x + DP_TOK_FRAME_PX;
  int iy = y + DP_TOK_FRAME_PX;
  int iw = w - DP_TOK_FRAME_PX * 2;
  int ih = h - DP_TOK_FRAME_PX * 2;
  dp_ui_draw_notched_box(fb, fb_w, fb_h, ix, iy, iw, ih, pal->paper, pal->line, DP_TOK_FRAME_PX);

  int div_total = (count - 1) * 2;
  int avail = iw - div_total;
  if (avail < 0) avail = 0;

  int cursor_x = ix;
  int focus_x = 0, focus_w = 0, have_focus = 0;

  for (int i = 0; i < count; i++) {
    int seg_x = 0, seg_w = 0, sx = 0, sw = 0;
    if (widths) {
      seg_x = cursor_x;
      seg_w = widths[i];
      cursor_x += seg_w;
      int max_end = ix + iw;
      if (seg_x >= max_end) continue;
      if (seg_x + seg_w > max_end) seg_w = max_end - seg_x;
      int div_w = (i > 0) ? 2 : 0;
      sx = seg_x + div_w;
      sw = seg_w - div_w;
    } else {
      int p0 = (i * avail) / count;
      int p1 = ((i + 1) * avail) / count;
      sx = ix + p0 + i * 2;
      sw = p1 - p0;
      seg_x = (i > 0) ? (sx - 2) : sx;
      seg_w = sw + (i > 0 ? 2 : 0);
    }

    if (i > 0) {
      dp_ui_draw_line_v(fb, fb_w, fb_h, seg_x, iy, ih, 2, pal->line);
    }

    int is_act = (i == active_idx);
    int is_hov = (!is_act && i == hover_idx);
    int is_prs = (i == pressed_idx);
    uint32_t fg = pal->dim;
    if (is_act) {
      if (sw > 0) {
        uint32_t fill = is_prs ? ui_mix(pal->sky, pal->blue, 0.14) : pal->sky;
        dp_ui_blend_rect(fb, fb_w, fb_h, sx, iy, sw, ih, fill);
      }
      fg = DP_TOK_ON_SKY;
    } else if (is_hov || is_prs) {
      if (sw > 0) {
        uint32_t fill = is_prs ? ui_mix(pal->hover, pal->line, 0.35) : pal->hover;
        dp_ui_blend_rect(fb, fb_w, fb_h, sx, iy, sw, ih, fill);
      }
      fg = pal->ink;
    } else if (i == ink_idx) {
      fg = pal->ink;
    }

    if (labels && labels[i] && sw > 0) {
      const char *lbl = labels[i];
      int tw = dp_font_measure(st, lbl);
      int tx = sx + (sw - tw + 1) / 2;
      int ty = iy + dp_font_line_top(st, ih) + (is_prs ? 1 : 0);
      if (tw <= sw - 4) {
        dp_font_draw(fb, fb_w, fb_h, tx, ty, st, fg, lbl);
      } else if (sw > 4) {
        dp_font_draw_clipped(fb, fb_w, fb_h, sx + 2, ty, sw - 4, st, fg, lbl);
      }
    }

    if (i == focus_idx) {
      focus_x = seg_x;
      focus_w = seg_w;
      have_focus = 1;
    }
  }

  if (have_focus && focus_w > 0) {
    dp_ui_draw_outline(fb, fb_w, fb_h, focus_x, iy, focus_w, ih,
                       DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->focus);
  }
}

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
) {
  dp_ui_draw_seg_ex(fb, fb_w, fb_h, x, y, w, h, labels, NULL, count,
                    active_idx, -1, -1, -1, -1, DP_FONT_13_5, pal);
}

typedef struct pixel_rect {
  uint8_t x, y, w, h;
} pixel_rect;

typedef struct pixel_icon_def {
  uint8_t w, h;
  uint8_t count;
  uint8_t neg_count;
  const pixel_rect *rects;
  const pixel_rect *neg;
} pixel_icon_def;

static const pixel_rect ICON_BACK_R[] = {
  {3,1,1,1}, {2,2,2,1}, {1,3,8,1}, {0,4,9,1}, {1,5,8,1}, {2,6,2,1}, {3,7,1,1}
};
static const pixel_rect ICON_SETTINGS_R[] = {
  {0,1,9,1}, {5,0,2,3}, {0,4,9,1}, {1,3,2,3}, {0,7,9,1}, {4,6,2,3}
};
static const pixel_rect ICON_INFO_R[] = {
  {2,0,5,1}, {1,1,1,1}, {7,1,1,1}, {0,2,1,5}, {8,2,1,5},
  {1,7,1,1}, {7,7,1,1}, {2,8,5,1}, {4,2,1,1}, {4,4,1,3}
};
static const pixel_rect ICON_PROFILE_R[] = {
  {3,0,3,4}, {1,5,7,1}, {0,6,9,3}
};
static const pixel_rect ICON_SEARCH_R[] = {
  {1,0,4,1}, {0,1,1,4}, {5,1,1,4}, {1,5,4,1}, {5,5,2,2}, {7,7,2,2}
};
static const pixel_rect ICON_CLOSE_R[] = {
  {0,0,1,1}, {6,0,1,1}, {1,1,1,1}, {5,1,1,1}, {2,2,1,1}, {4,2,1,1},
  {3,3,1,1},
  {2,4,1,1}, {4,4,1,1}, {1,5,1,1}, {5,5,1,1}, {0,6,1,1}, {6,6,1,1}
};
static const pixel_rect ICON_SOUND_ON_R[] = {
  {0,3,2,3}, {2,2,1,5}, {3,1,1,7}, {4,0,1,9}, {6,3,1,3}, {8,1,1,7}
};
static const pixel_rect ICON_SOUND_OFF_R[] = {
  {0,3,2,3}, {2,2,1,5}, {3,1,1,7}, {4,0,1,9},
  {6,2,1,1}, {10,2,1,1}, {7,3,1,1}, {9,3,1,1}, {8,4,1,1},
  {7,5,1,1}, {9,5,1,1}, {6,6,1,1}, {10,6,1,1}
};
/* Rectangular NES-style controller outline (12x7): notched casing, left D-pad, level B/A buttons. */
static const pixel_rect ICON_PAD_R[] = {
  {1,0,10,1}, {1,6,10,1}, {0,1,1,5}, {11,1,1,5},
  {3,2,1,3}, {2,3,3,1},
  {7,4,1,1}, {9,4,1,1}
};
static const pixel_rect ICON_LOCK_R[] = {
  {2,0,4,1}, {1,1,1,2}, {6,1,1,2}, {0,3,8,1}, {0,4,3,2}, {5,4,3,2}, {0,6,8,1}
};

static const pixel_rect ICON_GET_R[] = {
  {3,0,3,5}, {1,4,7,1}, {2,5,5,1}, {3,6,3,1}, {4,7,1,1}, {0,8,9,1}
};
/* Symmetric 9x9 trophy: x=2..6 bowl, x=4 (w=1) stem, x=2..6 base. */
static const pixel_rect ICON_TROPHY_R[] = {
  {2,0,5,1}, {0,1,9,2}, {1,3,7,1}, {2,4,5,1}, {4,5,1,2}, {3,7,3,1}, {2,8,5,1}
};
/* Controller Menu/Start and Select/View button hints (Launcher.astro 5x4 SVGs at 10x8). */
static const pixel_rect ICON_PAD_MENU_R[] = {
  {0,0,10,2}, {0,3,10,2}, {0,6,10,2}
};
static const pixel_rect ICON_PAD_SELECT_R[] = {
  {0,0,6,2}, {0,2,2,2}, {4,2,6,2}, {0,4,6,2}, {8,4,2,2}, {4,6,6,2}
};
/* Hollow 4-point pixel sparkle (9x9) matching the 2px stroke outline style of Search and Info. */
static const pixel_rect ICON_EXTRAS_R[] = {
  {4,0,1,1}, {3,1,1,2}, {5,1,1,2}, {1,3,2,1}, {6,3,2,1},
  {0,4,1,1}, {8,4,1,1},
  {1,5,2,1}, {6,5,2,1}, {3,6,1,2}, {5,6,1,2}, {4,8,1,1}
};

static const pixel_icon_def PIXEL_ICONS[DP_ICON_COUNT] = {
  /* BACK       */ {  9, 9, 7, 0, ICON_BACK_R, NULL },
  /* SETTINGS   */ {  9, 9, 6, 0, ICON_SETTINGS_R, NULL },
  /* INFO       */ {  9, 9, 10, 0, ICON_INFO_R, NULL },
  /* PROFILE    */ {  9, 9, 3, 0, ICON_PROFILE_R, NULL },
  /* SEARCH     */ {  9, 9, 6, 0, ICON_SEARCH_R, NULL },
  /* CLOSE      */ {  7, 7, 13, 0, ICON_CLOSE_R, NULL },
  /* SOUND_ON   */ { 11, 9, 6, 0, ICON_SOUND_ON_R, NULL },
  /* SOUND_OFF  */ { 11, 9, 13, 0, ICON_SOUND_OFF_R, NULL },
  /* PAD        */ { 12, 7, 8, 0, ICON_PAD_R, NULL },
  /* LOCK       */ {  8, 7, 7, 0, ICON_LOCK_R, NULL },
  /* GET        */ {  9, 9, 6, 0, ICON_GET_R, NULL },
  /* TROPHY     */ {  9, 9, 7, 0, ICON_TROPHY_R, NULL },
  /* PAD_MENU   */ { 10, 8, 3, 0, ICON_PAD_MENU_R, NULL },
  /* PAD_SELECT */ { 10, 8, 6, 0, ICON_PAD_SELECT_R, NULL },
  /* EXTRAS     */ {  9, 9, 12, 0, ICON_EXTRAS_R, NULL }
};

void dp_ui_pixel_icon_size(dp_ui_icon_id icon, int *out_w, int *out_h) {
  int idx = (int)icon;
  if (idx < 0 || idx >= (int)DP_ICON_COUNT) {
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    return;
  }
  if (out_w) *out_w = PIXEL_ICONS[idx].w;
  if (out_h) *out_h = PIXEL_ICONS[idx].h;
}

/* The icon's drawing on a small grid, so overlapping parts and holes are drawn once. */
static const pixel_icon_def *pixel_icon_mask(dp_ui_icon_id icon, uint8_t mask[16][16]) {
  int idx = (int)icon;
  if (idx < 0 || idx >= (int)DP_ICON_COUNT) return NULL;
  const pixel_icon_def *def = &PIXEL_ICONS[idx];
  memset(mask, 0, 16u * 16u);
  for (uint8_t i = 0u; i < def->count; i++) {
    const pixel_rect *r = &def->rects[i];
    for (int py = r->y; py < (int)r->y + (int)r->h && py < 16; py++) {
      for (int px = r->x; px < (int)r->x + (int)r->w && px < 16; px++) {
        mask[py][px] = 1u;
      }
    }
  }
  for (uint8_t i = 0u; i < def->neg_count; i++) {
    const pixel_rect *r = &def->neg[i];
    for (int py = r->y; py < (int)r->y + (int)r->h && py < 16; py++) {
      for (int px = r->x; px < (int)r->x + (int)r->w && px < 16; px++) {
        mask[py][px] = 0u;
      }
    }
  }
  return def;
}

void dp_ui_draw_pixel_icon(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int scale,
  dp_ui_icon_id icon,
  uint32_t rgba
) {
  if (scale <= 0) return;
  int gw = 0, gh = 0;
  dp_ui_pixel_icon_size(icon, &gw, &gh);
  dp_ui_draw_pixel_icon_fit(fb, fb_w, fb_h, x, y, gw * scale, gh * scale, icon, rgba);
}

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
) {
  if (!fb || w <= 0 || h <= 0 || ((rgba >> 24) & 0xFFu) == 0u) return;
  uint8_t mask[16][16];
  const pixel_icon_def *def = pixel_icon_mask(icon, mask);
  if (!def) return;
  int gw = (int)def->w;
  int gh = (int)def->h;
  /* each square of the drawing ends on the nearest whole pixel, as a browser draws it with crisp edges */
  for (int gy = 0; gy < gh; gy++) {
    int y0 = (gy * h * 2 + gh) / (gh * 2);
    int y1 = ((gy + 1) * h * 2 + gh) / (gh * 2);
    if (y1 <= y0) continue;
    for (int gx = 0; gx < gw; gx++) {
      if (!mask[gy][gx]) continue;
      int x0 = (gx * w * 2 + gw) / (gw * 2);
      int x1 = ((gx + 1) * w * 2 + gw) / (gw * 2);
      if (x1 <= x0) continue;
      dp_ui_blend_rect(fb, fb_w, fb_h, x + x0, y + y0, x1 - x0, y1 - y0, rgba);
    }
  }
}

static const dp_system_icon_entry *find_system_icon(const char *console_id) {
  if (!console_id || !console_id[0]) return NULL;
  for (size_t i = 0u; i < DP_SYSTEM_ICON_COUNT; i++) {
    if (strcmp(dp_system_icons[i].id, console_id) == 0) return &dp_system_icons[i];
  }
  return NULL;
}

int dp_ui_has_system_icon(const char *console_id) {
  return find_system_icon(console_id) != NULL;
}

int dp_ui_draw_system_icon(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int size,
  const char *console_id,
  const dp_theme_palette *pal
) {
  return dp_ui_draw_system_icon_opacity(fb, fb_w, fb_h, x, y, size, console_id, pal, 255);
}

#define SYS_ICON_CACHE_SLOTS 16
#define SYS_ICON_CACHE_MAX_SIZE 512

typedef struct sys_icon_cache_slot {
  const dp_system_icon_entry *entry;
  int size;
  uint32_t mk_b1;
  uint32_t mk_b2;
  uint32_t mk_b3;
  uint32_t *pixels; /* straight RGBA: (a << 24) | (b << 16) | (g << 8) | r */
  uint64_t use_tick;
  uint64_t canvas_key;
} sys_icon_cache_slot;

static sys_icon_cache_slot s_sys_icon_cache[SYS_ICON_CACHE_SLOTS];
static uint64_t s_sys_icon_cache_tick = 0u;

static int rasterize_system_icon(
  const dp_system_icon_entry *entry,
  int size,
  uint32_t mk_b1,
  uint32_t mk_b2,
  uint32_t mk_b3,
  uint32_t *out_rgba
) {
  int sw = (int)entry->width;
  int sh = (int)entry->height;
  size_t total = (size_t)sw * (size_t)sh;
  uint8_t *alpha = (uint8_t *)malloc(total);
  if (!alpha) return 0;

  /* Decode RLE alpha mask cleanly. */
  const uint8_t *src = dp_system_icons_rle + entry->rle_off;
  size_t rle_pos = 0u;
  size_t dst_pos = 0u;
  while (rle_pos + 1u < entry->rle_len && dst_pos < total) {
    uint8_t cnt = src[rle_pos++];
    uint8_t val = src[rle_pos++];
    size_t n = (size_t)cnt;
    if (dst_pos + n > total) n = total - dst_pos;
    memset(alpha + dst_pos, val, n);
    dst_pos += n;
  }
  if (dst_pos < total) memset(alpha + dst_pos, 0, total - dst_pos);

  uint8_t r1, g1, b1, r2, g2, b2, r3, g3, b3;
  dp_theme_rgba_to_rgb(mk_b1, &r1, &g1, &b1);
  dp_theme_rgba_to_rgb(mk_b2, &r2, &g2, &b2);
  dp_theme_rgba_to_rgb(mk_b3, &r3, &g3, &b3);
  float denom = (float)(2 * size > 0 ? 2 * size : 1);

  for (int ry = 0; ry < size; ry++) {
    int sy0 = (int)(((int64_t)ry * sh) / size);
    int sy1 = (int)(((int64_t)(ry + 1) * sh) / size);
    if (sy1 <= sy0) sy1 = sy0 + 1;
    if (sy1 > sh) sy1 = sh;
    uint32_t *orow = out_rgba + (size_t)ry * (size_t)size;

    for (int rx = 0; rx < size; rx++) {
      int sx0 = (int)(((int64_t)rx * sw) / size);
      int sx1 = (int)(((int64_t)(rx + 1) * sw) / size);
      if (sx1 <= sx0) sx1 = sx0 + 1;
      if (sx1 > sw) sx1 = sw;

      uint32_t sum_a = 0u, cnt = 0u;
      for (int yy = sy0; yy < sy1; yy++) {
        const uint8_t *arow = alpha + (size_t)yy * (size_t)sw;
        for (int xx = sx0; xx < sx1; xx++) {
          sum_a += (uint32_t)arow[xx];
          cnt++;
        }
      }
      uint32_t a = cnt > 0u ? (sum_a / cnt) : 0u;
      if (a == 0u) {
        orow[rx] = 0u;
        continue;
      }

      /* CSS: linear-gradient(to bottom right, mk-b1 0%, mk-b2 55%, mk-b3 100%). */
      float t = (float)(rx + ry) / denom;
      uint32_t gr = 0u, gg = 0u, gb = 0u;
      if (t <= 0.55f) {
        float u = t / 0.55f;
        gr = (uint32_t)((float)r1 + ((float)r2 - (float)r1) * u + 0.5f);
        gg = (uint32_t)((float)g1 + ((float)g2 - (float)g1) * u + 0.5f);
        gb = (uint32_t)((float)b1 + ((float)b2 - (float)b1) * u + 0.5f);
      } else {
        float u = (t - 0.55f) / 0.45f;
        gr = (uint32_t)((float)r2 + ((float)r3 - (float)r2) * u + 0.5f);
        gg = (uint32_t)((float)g2 + ((float)g3 - (float)g2) * u + 0.5f);
        gb = (uint32_t)((float)b2 + ((float)b3 - (float)b2) * u + 0.5f);
      }
      orow[rx] = (a << 24) | (gb << 16) | (gg << 8) | gr;
    }
  }

  free(alpha);
  return 1;
}

static void composite_system_icon(
  uint64_t canvas_key,
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  int size,
  int x0,
  int y0,
  int x1,
  int y1,
  const uint32_t *icon_rgba,
  int opacity
) {
  const dp_canvas_pic pic = { canvas_key, 0u, 0, size, size, size, icon_rgba, NULL };
  if (dp_canvas_pic_at(fb, fb_w, fb_h, x, y, &pic, 0, 0, size, size, 0u, opacity)) return;
  uint32_t op = (uint32_t)opacity;
  int span = x1 - x0;
  for (int dy = y0; dy < y1; dy++) {
    const uint32_t *sp = icon_rgba + (size_t)(dy - y) * (size_t)size + (size_t)(x0 - x);
    uint32_t *dp = fb + (size_t)dy * (size_t)fb_w + (size_t)x0;
    if (op == 255u) {
      for (int i = 0; i < span; i++) {
        uint32_t px = sp[i];
        uint32_t a = px >> 24;
        if (a == 0u) continue;
        dp[i] = blend_pixel(dp[i], px & 0xFFu, (px >> 8) & 0xFFu, (px >> 16) & 0xFFu, a);
      }
    } else {
      for (int i = 0; i < span; i++) {
        uint32_t px = sp[i];
        uint32_t a = ((px >> 24) * op) / 255u;
        if (a == 0u) continue;
        dp[i] = blend_pixel(dp[i], px & 0xFFu, (px >> 8) & 0xFFu, (px >> 16) & 0xFFu, a);
      }
    }
  }
}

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
) {
  if (opacity < 0) opacity = 0;
  if (opacity > 255) opacity = 255;
  const dp_system_icon_entry *entry = find_system_icon(console_id);
  if (!entry) return 0;
  if (!fb || !pal || size <= 0 || fb_w <= 0 || fb_h <= 0 || opacity == 0) return 1;

  int x0 = x < 0 ? 0 : x;
  int y0 = y < 0 ? 0 : y;
  int x1 = x + size > fb_w ? fb_w : x + size;
  int y1 = y + size > fb_h ? fb_h : y + size;
  if (x0 >= x1 || y0 >= y1) return 1;

  uint32_t b1 = pal->mk_b1, b2 = pal->mk_b2, b3 = pal->mk_b3;
  if (size <= SYS_ICON_CACHE_MAX_SIZE) {
    int victim = 0;
    for (int i = 0; i < SYS_ICON_CACHE_SLOTS; i++) {
      sys_icon_cache_slot *s = &s_sys_icon_cache[i];
      if (s->pixels && s->entry == entry && s->size == size &&
          s->mk_b1 == b1 && s->mk_b2 == b2 && s->mk_b3 == b3) {
        s->use_tick = ++s_sys_icon_cache_tick;
        composite_system_icon(s->canvas_key, fb, fb_w, fb_h, x, y, size, x0, y0, x1, y1, s->pixels, opacity);
        return 1;
      }
      if (!s->pixels) {
        if (s_sys_icon_cache[victim].pixels) victim = i;
      } else if (s_sys_icon_cache[victim].pixels && s->use_tick < s_sys_icon_cache[victim].use_tick) {
        victim = i;
      }
    }

    sys_icon_cache_slot *slot = &s_sys_icon_cache[victim];
    size_t npx = (size_t)size * (size_t)size;
    uint32_t *buf = (slot->pixels && slot->size == size) ? slot->pixels
                                                         : (uint32_t *)malloc(npx * sizeof(uint32_t));
    if (!buf) return 0;
    if (!rasterize_system_icon(entry, size, b1, b2, b3, buf)) {
      if (buf != slot->pixels) free(buf);
      else slot->entry = NULL;
      return 0;
    }
    if (buf != slot->pixels) {
      free(slot->pixels);
      slot->pixels = buf;
    }
    slot->entry = entry;
    slot->size = size;
    slot->mk_b1 = b1;
    slot->mk_b2 = b2;
    slot->mk_b3 = b3;
    slot->use_tick = ++s_sys_icon_cache_tick;
    slot->canvas_key = dp_canvas_key();
    composite_system_icon(slot->canvas_key, fb, fb_w, fb_h, x, y, size, x0, y0, x1, y1, slot->pixels, opacity);
    return 1;
  }

  uint32_t *tmp = (uint32_t *)malloc((size_t)size * (size_t)size * sizeof(uint32_t));
  if (!tmp) return 0;
  int ok = rasterize_system_icon(entry, size, b1, b2, b3, tmp);
  if (ok) composite_system_icon(dp_canvas_key(), fb, fb_w, fb_h, x, y, size, x0, y0, x1, y1, tmp, opacity);
  free(tmp);
  return ok;
}

int dp_ui_key_width(const char *key) {
  return keycap_inner_width(key) + DP_TOK_FRAME_PX * 2;
}

#define ARROW_KEYCAP_INNER_W 45
#define ARROW_KEYCAP_OUTER_W (ARROW_KEYCAP_INNER_W + DP_TOK_FRAME_PX * 2)

int dp_ui_arrow_keycap_width(void) {
  return ARROW_KEYCAP_OUTER_W;
}

void dp_ui_draw_arrow_keycap(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  const dp_theme_palette *pal
) {
  if (!fb || !pal) return;
  int h = DP_TOK_KEYCAP_H;
  int w = ARROW_KEYCAP_INNER_W;
  int ix = x + DP_TOK_FRAME_PX;
  int iy = y + DP_TOK_FRAME_PX;
  uint32_t bg = pal->chip;
  uint32_t fg = pal->on_chip;
  dp_ui_draw_notched_box(fb, fb_w, fb_h, ix, iy, w, h, bg, bg, DP_TOK_FRAME_PX);

  /* Up arrow (5x8) at ix + 6, iy + 5 -> [y + 7 .. y + 14], 7px above and 7px below */
  int ux = ix + 6, uy = iy + 5;
  dp_ui_fill_rect(fb, fb_w, fb_h, ux + 2, uy, 1, 8, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, ux + 1, uy + 1, 1, 1, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, ux + 3, uy + 1, 1, 1, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, ux, uy + 2, 1, 1, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, ux + 4, uy + 2, 1, 1, fg);

  /* Down arrow (5x8) at ix + 14, iy + 5 -> [y + 7 .. y + 14] */
  int dx = ix + 14, dy = iy + 5;
  dp_ui_fill_rect(fb, fb_w, fb_h, dx + 2, dy, 1, 8, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, dx + 1, dy + 6, 1, 1, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, dx + 3, dy + 6, 1, 1, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, dx, dy + 5, 1, 1, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, dx + 4, dy + 5, 1, 1, fg);

  /* Left arrow (7x5) at ix + 22, iy + 6 -> [y + 8 .. y + 12] */
  int lx = ix + 22, ly = iy + 6;
  dp_ui_fill_rect(fb, fb_w, fb_h, lx, ly + 2, 7, 1, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, lx + 1, ly + 1, 1, 1, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, lx + 1, ly + 3, 1, 1, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, lx + 2, ly, 1, 1, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, lx + 2, ly + 4, 1, 1, fg);

  /* Right arrow (7x5) at ix + 32, iy + 6 -> [y + 8 .. y + 12] */
  int rx = ix + 32, ry = iy + 6;
  dp_ui_fill_rect(fb, fb_w, fb_h, rx, ry + 2, 7, 1, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, rx + 5, ry + 1, 1, 1, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, rx + 5, ry + 3, 1, 1, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, rx + 4, ry, 1, 1, fg);
  dp_ui_fill_rect(fb, fb_w, fb_h, rx + 4, ry + 4, 1, 1, fg);
}

enum {
  PS_SYM_NONE = 0,
  PS_SYM_CROSS = 1,
  PS_SYM_CIRCLE = 2,
  PS_SYM_SQUARE = 3,
  PS_SYM_TRIANGLE = 4
};

/* Maps canonical Xbox pad label to active controller glyph style (Xbox / PlayStation / Nintendo). */
static const char *pad_label_for_style(const char *label, int *out_ps_sym) {
  if (out_ps_sym) *out_ps_sym = PS_SYM_NONE;
  if (!label) return "";
  if (s_pad_style == DP_UI_PAD_STYLE_PS) {
    if (strcmp(label, "A") == 0) { if (out_ps_sym) *out_ps_sym = PS_SYM_CROSS; return "X"; }
    if (strcmp(label, "B") == 0) { if (out_ps_sym) *out_ps_sym = PS_SYM_CIRCLE; return "O"; }
    if (strcmp(label, "X") == 0) { if (out_ps_sym) *out_ps_sym = PS_SYM_SQUARE; return "Sq"; }
    if (strcmp(label, "Y") == 0) { if (out_ps_sym) *out_ps_sym = PS_SYM_TRIANGLE; return "Tr"; }
    if (strcmp(label, "LB") == 0) return "L1";
    if (strcmp(label, "RB") == 0) return "R1";
    if (strcmp(label, "LT") == 0) return "L2";
    if (strcmp(label, "RT") == 0) return "R2";
    if (strcmp(label, "LS") == 0) return "L3";
    if (strcmp(label, "RS") == 0) return "R3";
  } else if (s_pad_style == DP_UI_PAD_STYLE_NINTENDO) {
    if (strcmp(label, "A") == 0) return "B";
    if (strcmp(label, "B") == 0) return "A";
    if (strcmp(label, "X") == 0) return "Y";
    if (strcmp(label, "Y") == 0) return "X";
    if (strcmp(label, "LB") == 0) return "L";
    if (strcmp(label, "RB") == 0) return "R";
    if (strcmp(label, "LT") == 0) return "ZL";
    if (strcmp(label, "RT") == 0) return "ZR";
  }
  return label;
}

static void draw_ps_symbol(uint32_t *fb, int fb_w, int fb_h, int x, int y, int sym, uint32_t fg) {
  /* Centered inside a 20x20 circle: 8x8 symbols sit at (x + 6, y + 6) for exact 6px padding all around. */
  int sx = x + 6;
  int sy = y + 6;
  if (sym == PS_SYM_CROSS) {
    for (int i = 0; i < 8; i++) {
      dp_ui_blend_rect(fb, fb_w, fb_h, sx + i, sy + i, 1, 1, fg);
      dp_ui_blend_rect(fb, fb_w, fb_h, sx + 7 - i, sy + i, 1, 1, fg);
    }
  } else if (sym == PS_SYM_CIRCLE) {
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 2, sy + 0, 4, 1, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 1, sy + 1, 1, 1, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 6, sy + 1, 1, 1, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 0, sy + 2, 1, 4, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 7, sy + 2, 1, 4, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 1, sy + 6, 1, 1, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 6, sy + 6, 1, 1, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 2, sy + 7, 4, 1, fg);
  } else if (sym == PS_SYM_SQUARE) {
    /* Optical-weight 6x6 hollow square centered at (x + 7, y + 7) -> 7px padding all around. */
    dp_ui_blend_rect(fb, fb_w, fb_h, x + 7, y + 7, 6, 1, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, x + 7, y + 12, 6, 1, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, x + 7, y + 8, 1, 4, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, x + 12, y + 8, 1, 4, fg);
  } else if (sym == PS_SYM_TRIANGLE) {
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 3, sy + 0, 2, 1, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 2, sy + 1, 1, 2, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 5, sy + 1, 1, 2, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 1, sy + 3, 1, 2, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 6, sy + 3, 1, 2, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 0, sy + 5, 1, 2, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 7, sy + 5, 1, 2, fg);
    dp_ui_blend_rect(fb, fb_w, fb_h, sx + 0, sy + 7, 8, 1, fg);
  }
}

int dp_ui_pad_chip_width(const char *label) {
  int ps_sym = PS_SYM_NONE;
  const char *mapped = pad_label_for_style(label, &ps_sym);
  if (ps_sym != PS_SYM_NONE) return 20;
  int ix0 = 0, ix1 = 0, iy0 = 0, iy1 = 0;
  dp_font_ink_bounds(DP_FONT_11, mapped, &ix0, &ix1, &iy0, &iy1);
  int iw = (ix1 > ix0) ? (ix1 - ix0) : dp_font_measure(DP_FONT_11, mapped);
  if (strlen(mapped) <= 1u && iw <= 8) return 20;
  if (iw <= 14) return 24;
  return iw + 10;
}

static int draw_pad_chip_impl(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  const char *label,
  uint32_t bg,
  uint32_t fg
) {
  int ps_sym = PS_SYM_NONE;
  const char *mapped = pad_label_for_style(label, &ps_sym);
  int ix0 = 0, ix1 = 0, iy0 = 0, iy1 = 0;
  dp_font_ink_bounds(DP_FONT_11, mapped, &ix0, &ix1, &iy0, &iy1);
  int iw = (ix1 > ix0) ? (ix1 - ix0) : dp_font_measure(DP_FONT_11, mapped);
  int ih = iy1 - iy0;
  int is_circle = (ps_sym != PS_SYM_NONE) || (strlen(mapped) <= 1u && iw <= 8);

  if (is_circle) {
    /* Exact 20x20 pixel circle matching :root[data-input='pad'] .key.round clip-path in global.css. */
    dp_ui_blend_rect(fb, fb_w, fb_h, x + 6, y + 0,  8, 2, bg);
    dp_ui_blend_rect(fb, fb_w, fb_h, x + 3, y + 2, 14, 2, bg);
    dp_ui_blend_rect(fb, fb_w, fb_h, x + 2, y + 4, 16, 2, bg);
    dp_ui_blend_rect(fb, fb_w, fb_h, x + 0, y + 6, 20, 8, bg);
    dp_ui_blend_rect(fb, fb_w, fb_h, x + 2, y + 14, 16, 2, bg);
    dp_ui_blend_rect(fb, fb_w, fb_h, x + 3, y + 16, 14, 2, bg);
    dp_ui_blend_rect(fb, fb_w, fb_h, x + 6, y + 18,  8, 2, bg);
    if (ps_sym != PS_SYM_NONE) {
      draw_ps_symbol(fb, fb_w, fb_h, x, y, ps_sym, fg);
    } else {
      int tx = x + (20 - iw) / 2 - ix0;
      int ty = (ih > 0) ? (y + (20 - ih) / 2 - iy0) : (y + 6);
      dp_font_draw(fb, fb_w, fb_h, tx, ty, DP_FONT_11, fg, mapped);
    }
    return 20;
  }

  /* Crisp 24x20 (or wider for multi-word labels) notched pill so 2-char badges like RS/L1/R1/LB/RB never clip. */
  int pill_w = (iw <= 14) ? 24 : (iw + 10);
  dp_ui_draw_notched_box(fb, fb_w, fb_h, x + 2, y + 2, pill_w - 4, 16, bg, bg, 2);
  int tx = x + (pill_w - iw) / 2 - ix0;
  int ty = (ih > 0) ? (y + (20 - ih) / 2 - iy0) : (y + 6);
  dp_font_draw(fb, fb_w, fb_h, tx, ty, DP_FONT_11, fg, mapped);
  return pill_w;
}

void dp_ui_draw_pad_chip_raw(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  const char *label,
  uint32_t fg_override,
  const dp_theme_palette *pal
) {
  if (!fb || !pal) return;
  uint32_t fg = fg_override ? fg_override : pal->on_chip;
  (void)draw_pad_chip_impl(fb, fb_w, fb_h, x, y, label, pal->chip, fg);
}

typedef struct hint_def {
  const char *key_label;
  const char *pad_label;
  int pad_icon;
  int pad_round;
} hint_def;

static const hint_def HINT_DEFS[DP_HINT_COUNT] = {
  /* BACK     */ { "Esc",   "B",  -1,                 1 },
  /* ACTIVATE */ { "Enter", "A",  -1,                 1 },
  /* SOUND    */ { "M",     "RS", -1,                 1 },
  /* SETTINGS */ { "S",     NULL, DP_ICON_PAD_MENU,   0 },
  /* SEARCH   */ { "/",     NULL, DP_ICON_PAD_SELECT, 0 },
  /* ABOUT    */ { "A",     "Y",  -1,                 1 },
  /* PROFILE  */ { "P",     "X",  -1,                 1 },
  /* GET      */ { "G",     NULL, -1,                 0 },
  /* TROPHIES */ { "T",     "Y",  -1,                 1 }
};

int dp_ui_hint_width(dp_ui_hint_id hint, dp_ui_input_mode mode) {
  int idx = (int)hint;
  if (idx < 0 || idx >= (int)DP_HINT_COUNT) return 0;
  if (mode == DP_UI_INPUT_TOUCH) return 0;
  const hint_def *d = &HINT_DEFS[idx];
  if (mode == DP_UI_INPUT_PAD) {
    if (d->pad_round && d->pad_label) return dp_ui_pad_chip_width(d->pad_label);
    if (d->pad_icon >= 0) return 24;
    return 0;
  }
  return d->key_label ? dp_ui_key_width(d->key_label) : 0;
}

static int draw_round_pad_chip(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int x,
  int y,
  const char *label,
  const dp_theme_palette *pal,
  int active
) {
  uint32_t bg = active ? pal->act : pal->chip;
  uint32_t fg = active ? pal->on_act : pal->on_chip;
  return draw_pad_chip_impl(fb, fb_w, fb_h, x, y, label, bg, fg);
}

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
) {
  int idx = (int)hint;
  if (!fb || !pal || idx < 0 || idx >= (int)DP_HINT_COUNT) return 0;
  if (mode == DP_UI_INPUT_TOUCH) return 0;
  const hint_def *d = &HINT_DEFS[idx];
  if (mode == DP_UI_INPUT_PAD) {
    if (d->pad_round && d->pad_label) {
      return draw_round_pad_chip(fb, fb_w, fb_h, x, y + (box_h - 20) / 2, d->pad_label, pal, active);
    }
    if (d->pad_icon >= 0) {
      int ky = y + (box_h - 22) / 2;
      uint32_t bg = active ? pal->act : pal->chip;
      uint32_t fg = active ? pal->on_act : pal->on_chip;
      dp_ui_draw_notched_box(fb, fb_w, fb_h, x + 2, ky + 2, 20, 18, bg, bg, 2);
      dp_ui_draw_pixel_icon(fb, fb_w, fb_h, x + 2 + (20 - 10) / 2, ky + 2 + (18 - 8) / 2,
                            1, (dp_ui_icon_id)d->pad_icon, fg);
      return 24;
    }
    return 0;
  }
  if (!d->key_label) return 0;
  return dp_ui_draw_keycap(fb, fb_w, fb_h, x, y + (box_h - 22) / 2, d->key_label, pal, active);
}

#define CORNER_ICON 15

int dp_ui_corner_width(const char *key) {
  return 2 + 6 + dp_ui_key_width(key) + 8 + CORNER_ICON + 6 + 2;
}

int dp_ui_corner_width_for(dp_ui_hint_id hint, dp_ui_input_mode mode) {
  int hw = dp_ui_hint_width(hint, mode);
  if (hw > 0) return 2 + 6 + hw + 8 + CORNER_ICON + 6 + 2;
  /* .corner.no-label with no hint (.key hidden on touch): padding 0 10px + 2px margin each side. */
  return 2 + 10 + CORNER_ICON + 10 + 2;
}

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
) {
  if (!fb || !pal) return;
  /* Distinct namespace 0x20000u prevents fade-key collisions with dp_ui_draw_corner_for (0x10000u, DP_HINT_BACK == 0). */
  uint32_t key_ch = (key && key[0]) ? (uint32_t)(unsigned char)key[0] : 0xFFu;
  double lit = ui_fade_to(0x20000u | ((uint32_t)icon << 8) | key_ch, hover, DP_TOK_MS_CORNER_HOVER, UI_FADE_EASE, 0);
  dp_ui_draw_notched_box(fb, fb_w, fb_h, x + 2, y + 2, w - 4, h - 4, ui_mix(pal->paper, pal->hover, lit), pal->line, 2);
  int kw = dp_ui_draw_keycap(fb, fb_w, fb_h, x + 8, y + (h - 22) / 2, key, pal, 0);
  dp_ui_draw_pixel_icon_fit(fb, fb_w, fb_h, x + 8 + kw + 8, y + (h - CORNER_ICON) / 2, CORNER_ICON, CORNER_ICON, icon,
                            pal->ink);
}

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
) {
  if (!fb || !pal) return;
  uint32_t ic = icon_rgba ? icon_rgba : pal->ink;
  uint32_t bd = border_rgba ? border_rgba : pal->line;
  /* its colour fades to the hover colour and back in 0.15 s (.corner), the button known by its icon and its key */
  double lit = ui_fade_to(0x10000u | ((uint32_t)icon << 8) | ((uint32_t)hint & 0xFFu), hover, DP_TOK_MS_CORNER_HOVER,
                          UI_FADE_EASE, 0);
  dp_ui_draw_notched_box(fb, fb_w, fb_h, x + 2, y + 2, w - 4, h - 4, ui_mix(pal->paper, pal->hover, lit), bd, 2);
  int hw = dp_ui_hint_width(hint, mode);
  if (hw > 0) {
    dp_ui_draw_hint(fb, fb_w, fb_h, x + 8, y, h, hint, mode, pal, 0);
    dp_ui_draw_pixel_icon_fit(fb, fb_w, fb_h, x + 8 + hw + 8, y + (h - CORNER_ICON) / 2,
                              CORNER_ICON, CORNER_ICON, icon, ic);
  } else {
    dp_ui_draw_pixel_icon_fit(fb, fb_w, fb_h, x + (w - CORNER_ICON) / 2, y + (h - CORNER_ICON) / 2,
                              CORNER_ICON, CORNER_ICON, icon, ic);
  }
}

/* Sound icon is 16x13 fitted; NES controller icon (12x7) is drawn at crisp integer 2x (24x14). */
#define SOUND_ICON_W 16
#define PAD_ICON_W 24
#define PAD_ICON_H 14
#define STATUS_ICON_H 13

void dp_ui_status_layout(int w, int top_h, int pad_connected, dp_ui_status_box *out) {
  dp_ui_status_layout_for(w, top_h, pad_connected, DP_UI_INPUT_KEYS, out);
}

void dp_ui_status_layout_for(int w, int top_h, int pad_connected, dp_ui_input_mode mode, dp_ui_status_box *out) {
  if (!out) return;
  /*
   * .status: the sound's key, a 6px gap and its icon 13 high, with 8px each side, reaching 6px into the bar's
   * 18px of padding. With little room the key goes first, sooner beside a controller's icon, and then that icon.
   */
  int hw = dp_ui_hint_width(DP_HINT_SOUND, mode);
  out->key = (hw > 0) && !(w <= 519) && !(pad_connected && w <= 619);
  out->w = 8 + (out->key ? hw + 6 : 0) + SOUND_ICON_W + 8;
  out->h = 30;
  out->x = w - 12 - out->w;
  out->y = (top_h - out->h) / 2;
  out->pad_w = (pad_connected && w > 437) ? PAD_ICON_W : 0;
  out->pad_x = out->x - 4 - out->pad_w;
}

void dp_ui_draw_status(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  const dp_ui_status_box *box,
  int top_h,
  int sound_on,
  int hover,
  const dp_theme_palette *pal
) {
  dp_ui_draw_status_for(fb, fb_w, fb_h, box, top_h, sound_on, hover, DP_UI_INPUT_KEYS, pal);
}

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
) {
  if (!fb || !box || !pal) return;
  double lit = ui_fade_to(0x30001u, hover, DP_TOK_MS_CORNER_HOVER, UI_FADE_EASE, 0);
  if (lit > 0.0) {
    uint8_t ha = (uint8_t)(lit * 255.0 + 0.5);
    if (ha == 255u) {
      dp_ui_fill_rect(fb, fb_w, fb_h, box->x, box->y, box->w, box->h, pal->hover);
    } else if (ha > 0u) {
      dp_ui_blend_rect(fb, fb_w, fb_h, box->x, box->y, box->w, box->h,
                       (pal->hover & 0x00FFFFFFu) | ((uint32_t)ha << 24));
    }
  }
  int sx = box->x + 8;
  if (box->key) sx += dp_ui_draw_hint(fb, fb_w, fb_h, sx, box->y, box->h, DP_HINT_SOUND, mode, pal, sound_on) + 6;
  dp_ui_draw_pixel_icon_fit(fb, fb_w, fb_h, sx, box->y + (box->h - STATUS_ICON_H) / 2, SOUND_ICON_W, STATUS_ICON_H,
                            sound_on ? DP_ICON_SOUND_ON : DP_ICON_SOUND_OFF, sound_on ? pal->ink : pal->dim);
  if (box->pad_w > 0) {
    dp_ui_draw_pixel_icon(fb, fb_w, fb_h, box->pad_x, (top_h - PAD_ICON_H) / 2, 2, DP_ICON_PAD, pal->ink);
  }
}

void dp_ui_draw_outline(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, int offset, int thick, uint32_t rgba) {
  if (!fb || w <= 0 || h <= 0 || thick <= 0) return;
  int ox = x - offset - thick, oy = y - offset - thick;
  int ow = w + 2 * (offset + thick), oh = h + 2 * (offset + thick);
  dp_ui_fill_rect(fb, fb_w, fb_h, ox, oy, ow, thick, rgba);
  dp_ui_fill_rect(fb, fb_w, fb_h, ox, oy + oh - thick, ow, thick, rgba);
  dp_ui_fill_rect(fb, fb_w, fb_h, ox, oy + thick, thick, oh - 2 * thick, rgba);
  dp_ui_fill_rect(fb, fb_w, fb_h, ox + ow - thick, oy + thick, thick, oh - 2 * thick, rgba);
}

void dp_ui_draw_tooltip(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int anchor_cx,
  int anchor_y,
  int above,
  const char *text,
  const dp_theme_palette *pal
) {
  if (!fb || !pal || !text || !text[0] || fb_w <= 16 || fb_h <= 16) return;
  const dp_font_style st = DP_FONT_12_5;
  const int pad_x = 8;
  const int ih = 22;
  int max_iw = fb_w - 20;
  if (max_iw < 32) max_iw = fb_w - 8;
  int tw = dp_font_measure(st, text);
  int iw = tw + pad_x * 2;
  if (iw > max_iw) iw = max_iw;
  int ow = iw + DP_TOK_FRAME_PX * 2;
  int oh = ih + DP_TOK_FRAME_PX * 2;

  int ox = anchor_cx - ow / 2;
  if (ox < 8) ox = 8;
  if (ox + ow > fb_w - 8) ox = fb_w - 8 - ow;
  if (ox < 2) ox = 2;

  int oy = above ? (anchor_y - 6 - oh) : (anchor_y + 6);
  if (above && oy < 4) oy = anchor_y + 6;
  if (oy < 4) oy = 4;
  if (oy + oh > fb_h - 4) oy = fb_h - 4 - oh;
  if (oy < 2) oy = 2;

  int ix = ox + DP_TOK_FRAME_PX;
  int iy = oy + DP_TOK_FRAME_PX;
  dp_ui_draw_notched_box(fb, fb_w, fb_h, ix, iy, iw, ih, pal->paper, pal->blue, DP_TOK_FRAME_PX);

  /* Small pixel pointer notch facing the anchor edge. */
  int px = anchor_cx - 2;
  if (px < ox + 6) px = ox + 6;
  if (px > ox + ow - 10) px = ox + ow - 10;
  if (above && oy + oh <= anchor_y) {
    dp_ui_fill_rect(fb, fb_w, fb_h, px, oy + oh, 4, 2, pal->blue);
  } else if (!above && oy >= anchor_y) {
    dp_ui_fill_rect(fb, fb_w, fb_h, px, oy - 2, 4, 2, pal->blue);
  }

  int max_tw = iw - pad_x * 2;
  int ty = iy + dp_font_line_top(st, ih);
  if (tw <= max_tw) {
    dp_font_draw(fb, fb_w, fb_h, ix + (iw - tw) / 2, ty, st, pal->ink, text);
  } else if (max_tw > 0) {
    dp_font_draw_clipped(fb, fb_w, fb_h, ix + pad_x, ty, max_tw, st, pal->ink, text);
  }
}

int dp_ui_smooth_scroll_step(double *cur, double target, uint32_t dt_ms, int calm) {
  if (!cur) return 0;
  double diff = target - *cur;
  if (calm || fabs(diff) <= 0.5) {
    *cur = target;
    return 0;
  }
  if (dt_ms == 0u) return 1;
  uint32_t dt = dt_ms > 100u ? 100u : dt_ms;
  double alpha = 1.0 - exp(-(double)dt / 65.0);
  *cur += diff * alpha;
  if (fabs(target - *cur) <= 0.5) {
    *cur = target;
    return 0;
  }
  return 1;
}

static const char *const UI_MONTH_NAMES[12] = {
  "Jan", "Feb", "Mar", "Apr", "May", "Jun",
  "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
};

void dp_ui_format_date(const char *iso_ymd, char *out, size_t out_size) {
  static const int MDAYS[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  if (!out || out_size == 0u) return;
  out[0] = '\0';
  if (!iso_ymd || strlen(iso_ymd) < 10u) return;
  if (iso_ymd[4] != '-' || iso_ymd[7] != '-') return;
  for (int i = 0; i < 10; i++) {
    if (i == 4 || i == 7) continue;
    if (iso_ymd[i] < '0' || iso_ymd[i] > '9') return;
  }
  int y = (iso_ymd[0] - '0') * 1000 + (iso_ymd[1] - '0') * 100 +
          (iso_ymd[2] - '0') * 10 + (iso_ymd[3] - '0');
  int m = (iso_ymd[5] - '0') * 10 + (iso_ymd[6] - '0');
  int d = (iso_ymd[8] - '0') * 10 + (iso_ymd[9] - '0');
  if (m < 1 || m > 12) return;
  int leap = (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
  int max_d = MDAYS[m - 1] + (m == 2 && leap ? 1 : 0);
  if (d < 1 || d > max_d) return;
  snprintf(out, out_size, "%d %s %04d", d, UI_MONTH_NAMES[m - 1], y);
}

void dp_ui_format_date_ms(int64_t utc_ms, char *out, size_t out_size) {
  if (!out || out_size == 0u) return;
  out[0] = '\0';
  if (utc_ms <= 0) return;
  /* Howard Hinnant's civil-from-days algorithm: portable pure C11 UTC date. */
  int64_t z = (utc_ms / 86400000LL) + 719468LL;
  int64_t era = (z >= 0 ? z : z - 146096LL) / 146097LL;
  unsigned doe = (unsigned)(z - era * 146097LL);
  unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
  int64_t y = (int64_t)yoe + era * 400LL;
  unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
  unsigned mp = (5u * doy + 2u) / 153u;
  unsigned d = doy - (153u * mp + 2u) / 5u + 1u;
  unsigned m = mp < 10u ? mp + 3u : mp - 9u;
  if (m <= 2u) y += 1LL;
  snprintf(out, out_size, "%u %s %lld", d, UI_MONTH_NAMES[(m - 1u) % 12u], (long long)y);
}

int dp_ui_px_icon_find(const char *name) {
  if (!name || !name[0]) return -1;
  for (int i = 0; i < DP_PIXEL_ICON_COUNT; i++) {
    if (strcmp(dp_pixel_icons[i].name, name) == 0) return i;
  }
  return -1;
}

void dp_ui_draw_px_icon(uint32_t *fb, int fb_w, int fb_h, int x, int y, int size, int index, uint32_t rgba) {
  if (!fb || index < 0 || index >= DP_PIXEL_ICON_COUNT || size <= 0 || ((rgba >> 24) & 0xFFu) == 0u) return;
  const uint32_t *rows = dp_pixel_icons[index].rows;
  for (int gy = 0; gy < 24; gy++) {
    int y0 = (gy * size * 2 + 24) / 48;
    int y1 = ((gy + 1) * size * 2 + 24) / 48;
    if (y1 <= y0) continue;
    uint32_t bits = rows[gy];
    if (!bits) continue;
    int gx = 0;
    while (gx < 24) {
      if (!(bits & (1u << gx))) {
        gx++;
        continue;
      }
      int run = gx;
      while (run < 24 && (bits & (1u << run))) run++;
      int x0 = (gx * size * 2 + 24) / 48;
      int x1 = (run * size * 2 + 24) / 48;
      if (x1 > x0) {
        dp_ui_blend_rect(fb, fb_w, fb_h, x + x0, y + y0, x1 - x0, y1 - y0, rgba);
      }
      gx = run;
    }
  }
}

void dp_ui_draw_trophy(uint32_t *fb, int fb_w, int fb_h, int x, int y, int scale, int earned) {
  /* '.' clear, 'G' gold, 'S' shade, 'L' light, and the colours each one takes (.ach-tile, .ach-tile.is-on) */
  static const char *const TROPHY[DP_UI_TROPHY_H] = {
    "..GGGGGGGG..",
    "GGGLGGGGSGGG",
    "G.GLGGGGSG.G",
    "G.GLGGGGSG.G",
    ".GGGLGGSGGG.",
    "...GLGGSG...",
    "....GGSG....",
    ".....GS.....",
    "....GGGS....",
    "....GLLS....",
  };
  uint32_t g = earned ? DP_TOK_RGBA(DP_TOK_TROPHY_GOLD) : DP_TOK_RGBA(DP_TOK_TROPHY_LOCK);
  uint32_t sh = earned ? DP_TOK_RGBA(DP_TOK_TROPHY_SHADE) : DP_TOK_RGBA(DP_TOK_TROPHY_LOCK_SHADE);
  uint32_t l = earned ? DP_TOK_RGBA(DP_TOK_TROPHY_LIGHT) : DP_TOK_RGBA(DP_TOK_TROPHY_LOCK_LIGHT);
  if (!fb || scale <= 0) return;
  for (int ty = 0; ty < DP_UI_TROPHY_H; ty++) {
    for (int tx = 0; tx < DP_UI_TROPHY_W; tx++) {
      char c = TROPHY[ty][tx];
      uint32_t col = c == 'G' ? g : (c == 'S' ? sh : (c == 'L' ? l : 0u));
      if (col) dp_ui_fill_rect(fb, fb_w, fb_h, x + tx * scale, y + ty * scale, scale, scale, col);
    }
  }
}

void dp_ui_draw_star(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, int opacity) {
  /* Exact 20x22 sprite from public/images/star.png: A #0a0a0a, B #f5b800, C #ffffff, D #b47c00. */
  static const char *const STAR[DP_UI_STAR_H] = {
    ".........AA.........",
    "........ABBA........",
    "........ABBA........",
    ".......ABBBBA.......",
    ".......ABBBBA.......",
    "......ABBBBBBA......",
    "AAAAAAABBBBBBAAAAAAA",
    "ABBBBBBBBBBBBBBBBBBA",
    "ACBBBBBBBBBBBBBBBBCA",
    "ADCBBBBBBBBBBBBBBCDA",
    "ADDCBBBBBBBBBBBBCDDA",
    ".ADDCBBBBBBBBBBCDDA.",
    "..ADDBBBBBBBBBBDDA..",
    "...ADBBBBBBBBBBDA...",
    "....ABBBBBBBBBBA....",
    "...ABBBBBCCBBBBBA...",
    "...ABBBCCDDCCBBBA...",
    "..ABBCCDDDDDDCCBBA..",
    "..ACCDDDDAADDDDCCA..",
    "..ADDDDAA..AADDDDA..",
    "..ADDAA......AADDA..",
    "..AAA..........AAA..",
  };
  if (!fb || w <= 0 || h <= 0 || opacity <= 0) return;
  if (opacity > 255) opacity = 255;
  uint32_t a = (uint32_t)opacity << 24;
  for (int gy = 0; gy < DP_UI_STAR_H; gy++) {
    int y0 = (gy * h * 2 + DP_UI_STAR_H) / (DP_UI_STAR_H * 2);
    int y1 = ((gy + 1) * h * 2 + DP_UI_STAR_H) / (DP_UI_STAR_H * 2);
    if (y1 <= y0) continue;
    for (int gx = 0; gx < DP_UI_STAR_W; gx++) {
      char c = STAR[gy][gx];
      if (c == '.') continue;
      uint32_t rgb = (c == 'A') ? (DP_TOK_STAR_EDGE & 0x00FFFFFFu)
                   : (c == 'B') ? (DP_TOK_STAR_GOLD & 0x00FFFFFFu)
                   : (c == 'C') ? (DP_TOK_STAR_LIGHT & 0x00FFFFFFu)
                                : (DP_TOK_STAR_SHADE & 0x00FFFFFFu);
      int x0 = (gx * w * 2 + DP_UI_STAR_W) / (DP_UI_STAR_W * 2);
      int x1 = ((gx + 1) * w * 2 + DP_UI_STAR_W) / (DP_UI_STAR_W * 2);
      if (x1 <= x0) continue;
      dp_ui_blend_rect(fb, fb_w, fb_h, x + x0, y + y0, x1 - x0, y1 - y0, a | rgb);
    }
  }
}

void dp_ui_draw_start_plus(uint32_t *fb, int fb_w, int fb_h, int x, int y, int size, uint32_t rgba) {
  if (!fb || size <= 0 || ((rgba >> 24) & 0xFFu) == 0u) return;
  /* Slot.astro .st-plus: viewBox="0 0 16 16", M7 2h2v12H7zM2 7h12v2H2z. Split to avoid double-blending center. */
  int a0 = (2 * size * 2 + 16) / 32;
  int a1 = (14 * size * 2 + 16) / 32;
  int b0 = (7 * size * 2 + 16) / 32;
  int b1 = (9 * size * 2 + 16) / 32;
  if (b1 <= b0) b1 = b0 + 1;
  dp_ui_blend_rect(fb, fb_w, fb_h, x + b0, y + a0, b1 - b0, a1 - a0, rgba);
  dp_ui_blend_rect(fb, fb_w, fb_h, x + a0, y + b0, b0 - a0, b1 - b0, rgba);
  dp_ui_blend_rect(fb, fb_w, fb_h, x + b1, y + b0, a1 - b1, b1 - b0, rgba);
}

static uint32_t ui_blend_opaque(uint32_t bg, uint32_t fg, uint8_t a) {
  if (a == 0u) return bg;
  if (a == 255u) return fg;
  uint32_t inv = 255u - (uint32_t)a;
  uint32_t r = (((fg & 0xFFu) * a) + ((bg & 0xFFu) * inv) + 127u) / 255u;
  uint32_t g = ((((fg >> 8) & 0xFFu) * a) + (((bg >> 8) & 0xFFu) * inv) + 127u) / 255u;
  uint32_t b = ((((fg >> 16) & 0xFFu) * a) + (((bg >> 16) & 0xFFu) * inv) + 127u) / 255u;
  return 0xFF000000u | (b << 16) | (g << 8) | r;
}

void dp_ui_fade_buf_free(dp_ui_fade_buf *buf) {
  if (!buf) return;
  free(buf->pixels);
  buf->pixels = NULL;
  buf->cap = 0;
  buf->w = 0;
  buf->top_h = 0;
  buf->bot_h = 0;
}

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
) {
  if (!buf || !fb || fb_w <= 0 || fb_h <= 0 || w <= 0 || h <= 0) return;
  int x0 = x < 0 ? 0 : x;
  int x1 = x + w > fb_w ? fb_w : x + w;
  int y0 = y < 0 ? 0 : y;
  int y1 = y + h > fb_h ? fb_h : y + h;
  int cw = x1 - x0;
  int ch = y1 - y0;
  if (cw <= 0 || ch <= 0) {
    buf->w = 0;
    buf->top_h = 0;
    buf->bot_h = 0;
    return;
  }
  int tp = top_px > 0 ? top_px : 0;
  int bp = bot_px > 0 ? bot_px : 0;
  if (tp > ch) tp = ch;
  if (bp > ch) bp = ch;
  int total_rows = tp + bp;
  if (total_rows <= 0) {
    buf->w = 0;
    buf->top_h = 0;
    buf->bot_h = 0;
    return;
  }
  int need = cw * total_rows;
  if (buf->cap < need) {
    uint32_t *p = (uint32_t *)realloc(buf->pixels, (size_t)need * sizeof(uint32_t));
    if (!p) {
      buf->w = 0;
      buf->top_h = 0;
      buf->bot_h = 0;
      return;
    }
    buf->pixels = p;
    buf->cap = need;
  }
  buf->w = cw;
  buf->top_h = tp;
  buf->bot_h = bp;
  if (dp_canvas_on(fb)) {
    /* what is under the whole of it: only its two edges are brought back */
    buf->kept = (uint8_t)dp_canvas_keep((uint32_t *)fb, x0, y0, cw, ch);
    return;
  }
  buf->kept = 0u;
  for (int r = 0; r < tp; r++) {
    memcpy(buf->pixels + (size_t)r * (size_t)cw,
           fb + (size_t)(y0 + r) * (size_t)fb_w + x0,
           (size_t)cw * sizeof(uint32_t));
  }
  for (int r = 0; r < bp; r++) {
    memcpy(buf->pixels + (size_t)(tp + r) * (size_t)cw,
           fb + (size_t)(y1 - bp + r) * (size_t)fb_w + x0,
           (size_t)cw * sizeof(uint32_t));
  }
}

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
) {
  (void)top_px;
  (void)bot_px;
  if (!buf || !buf->pixels || buf->w <= 0 || !fb || fb_w <= 0 || fb_h <= 0 || w <= 0 || h <= 0) return;
  int x0 = x < 0 ? 0 : x;
  int x1 = x + w > fb_w ? fb_w : x + w;
  int y0 = y < 0 ? 0 : y;
  int y1 = y + h > fb_h ? fb_h : y + h;
  int cw = x1 - x0;
  if (cw != buf->w || y1 <= y0) return;

  int tp = buf->top_h;
  int bp = buf->bot_h;
  if (buf->kept) {
    for (int r = 0; r < tp; r++) dp_canvas_mix(fb, x0, y0 + r, cw, 1, 255 - ((r * 2 + 1) * 255 + tp) / (tp * 2));
    for (int r = 0; r < bp; r++) dp_canvas_mix(fb, x0, y1 - 1 - r, cw, 1, 255 - ((r * 2 + 1) * 255 + bp) / (bp * 2));
    dp_canvas_drop(fb);
    buf->kept = 0u;
    return;
  }
  for (int r = 0; r < tp; r++) {
    int ry = y0 + r;
    if (ry < 0 || ry >= fb_h) continue;
    uint8_t keep = (uint8_t)(((r * 2 + 1) * 255 + tp) / (tp * 2));
    uint32_t *dst = fb + (size_t)ry * (size_t)fb_w + x0;
    const uint32_t *under = buf->pixels + (size_t)r * (size_t)cw;
    for (int col = 0; col < cw; col++) {
      if (dst[col] != under[col]) dst[col] = ui_blend_opaque(under[col], dst[col], keep);
    }
  }
  for (int r = 0; r < bp; r++) {
    int ry = y1 - bp + r;
    if (ry < 0 || ry >= fb_h) continue;
    int from_bot = bp - 1 - r;
    uint8_t keep = (uint8_t)(((from_bot * 2 + 1) * 255 + bp) / (bp * 2));
    uint32_t *dst = fb + (size_t)ry * (size_t)fb_w + x0;
    const uint32_t *under = buf->pixels + (size_t)(tp + r) * (size_t)cw;
    for (int col = 0; col < cw; col++) {
      if (dst[col] != under[col]) dst[col] = ui_blend_opaque(under[col], dst[col], keep);
    }
  }
}

#define DP_VIEW_MENU_FADE_MS DP_TOK_MS_VIEW_MENU_FADE_OVERLAY
#define DP_VIEW_PART_WAIT_MS DP_TOK_MS_VIEW_PART_WAIT
#define DP_VIEW_PART_IN_MS DP_TOK_MS_VIEW_PART_IN
#define DP_VIEW_BAR_IN_MS DP_TOK_MS_VIEW_BAR_IN
#define DP_VIEW_PART_OUT_MS DP_TOK_MS_VIEW_PART_OUT
#define DP_VIEW_CALM_IN_MS DP_TOK_MS_VIEW_CALM_IN
#define DP_VIEW_CALM_OUT_MS DP_TOK_MS_VIEW_CALM_OUT

static double ui_bezier(double x1, double y1, double x2, double y2, double x) {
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

static int ui_clamp_round(double v, int lo, int hi) {
  if (v < (double)lo) v = (double)lo;
  if (v > (double)hi) v = (double)hi;
  return (int)floor(v + 0.5);
}

static void view_part_open(uint32_t ms, dp_motion_pref motion, int replacing, int part, int w, int h, int *out_dy,
                           double *out_alpha) {
  uint32_t at = ms + (replacing ? 32u : 0u);
  if (motion == DP_MOTION_CALM) {
    double t = (double)at / (double)DP_VIEW_CALM_IN_MS;
    *out_dy = 0;
    *out_alpha = t > 1.0 ? 1.0 : t;
    return;
  }
  int d = ui_clamp_round((double)(w < h ? w : h) * 0.04, 12, 32);
  uint32_t delay = (replacing ? 0u : DP_VIEW_PART_WAIT_MS) + (uint32_t)part * DP_VIEW_PART_WAIT_MS;
  if (at <= delay) {
    *out_dy = d;
    *out_alpha = 0.0;
    return;
  }
  double t = (double)(at - delay) / (double)DP_VIEW_PART_IN_MS;
  if (t >= 1.0) {
    *out_dy = 0;
    *out_alpha = 1.0;
    return;
  }
  double e = ui_bezier(0.2, 0.9, 0.25, 1.0, t);
  *out_dy = (int)floor((double)d * (1.0 - e) + 0.5);
  *out_alpha = e;
}

void dp_ui_view_part_pose(int phase, uint32_t ms, uint32_t open_ms, dp_motion_pref motion, int replacing, int part,
                          int w, int h, int *out_dy, double *out_alpha) {
  if (phase == 1) {
    view_part_open(ms, motion, replacing, part, w, h, out_dy, out_alpha);
    return;
  }
  if (phase != 2) {
    *out_dy = 0;
    *out_alpha = 1.0;
    return;
  }
  int from_dy = 0;
  double from_a = 1.0;
  view_part_open(open_ms, motion, replacing, part, w, h, &from_dy, &from_a);
  if (motion == DP_MOTION_CALM) {
    double t = (double)ms / (double)DP_VIEW_CALM_OUT_MS;
    if (t > 1.0) t = 1.0;
    *out_dy = from_dy;
    *out_alpha = from_a * (1.0 - t);
    return;
  }
  int to = ui_clamp_round((double)(w < h ? w : h) * 0.02, 6, 16);
  double t = (double)ms / (double)DP_VIEW_PART_OUT_MS;
  if (t > 1.0) t = 1.0;
  double e = ui_bezier(0.4, 0.0, 1.0, 1.0, t);
  *out_dy = (int)floor((double)from_dy + ((double)to - (double)from_dy) * e + 0.5);
  *out_alpha = from_a * (1.0 - e);
}

uint32_t dp_ui_view_parts_in_ms(int parts, dp_motion_pref motion, int replacing) {
  if (motion == DP_MOTION_CALM) return DP_VIEW_CALM_IN_MS - (replacing ? 32u : 0u);
  if (parts < 1) parts = 1;
  uint32_t last = (replacing ? 0u : DP_VIEW_PART_WAIT_MS) + (uint32_t)(parts - 1) * DP_VIEW_PART_WAIT_MS;
  return last + DP_VIEW_PART_IN_MS - (replacing ? 32u : 0u);
}

void dp_ui_view_part_over(uint32_t *fb, const uint32_t *layer, const uint32_t *base, int w, int h, int y0, int y1,
                          int dy, double alpha) {
  if (!fb || !layer || !base || w <= 0 || h <= 0 || alpha <= 0.0) return;
  uint8_t a = (uint8_t)((alpha > 1.0 ? 1.0 : alpha) * 255.0 + 0.5);
  if (a == 0u) return;
  if (y0 < 0) y0 = 0;
  if (y1 > h) y1 = h;
  for (int y = 0; y < h; y++) {
    int sy = y - dy;
    if (sy < y0 || sy >= y1) continue;
    const uint32_t *src = layer + (size_t)sy * (size_t)w;
    const uint32_t *ref = base + (size_t)sy * (size_t)w;
    uint32_t *dst = fb + (size_t)y * (size_t)w;
    for (int x = 0; x < w; x++) {
      if (src[x] != ref[x]) dst[x] = ui_blend_opaque(dst[x], src[x], a);
    }
  }
}

#define DP_LABELS_OUT_MS ((uint32_t)DP_TOK_MS_LABELS_OUT)
#define DP_LABELS_IN_MS ((uint32_t)DP_TOK_MS_LABELS_IN)
#define DP_LABELS_BACK_MS ((uint32_t)DP_TOK_MS_LABELS_BACK)
#define DP_LABELS_BACK_CALM_MS ((uint32_t)DP_TOK_MS_LABELS_BACK_CALM)

double dp_ui_labels_open_level(uint32_t ms) {
  double t = (double)ms / (double)DP_LABELS_OUT_MS;
  return 1.0 - ui_bezier(0.25, 0.1, 0.25, 1.0, t > 1.0 ? 1.0 : t);
}

double dp_ui_labels_close_level(uint32_t ms, dp_motion_pref motion, double from) {
  uint32_t back = motion == DP_MOTION_CALM ? DP_LABELS_BACK_CALM_MS : DP_LABELS_BACK_MS;
  if (ms <= back) return from;
  double t = (double)(ms - back) / (double)DP_LABELS_IN_MS;
  return from + (1.0 - from) * ui_bezier(0.25, 0.1, 0.25, 1.0, t > 1.0 ? 1.0 : t);
}

uint32_t dp_ui_labels_close_ms(dp_motion_pref motion) {
  return (motion == DP_MOTION_CALM ? DP_LABELS_BACK_CALM_MS : DP_LABELS_BACK_MS) + DP_LABELS_IN_MS;
}

void dp_ui_view_underlay_mix(uint32_t *fb, const uint32_t *full, const uint32_t *bare, size_t n, double menu,
                             double labels) {
  if (!fb || !full) return;
  uint8_t m = (uint8_t)((menu < 0.0 ? 0.0 : menu > 1.0 ? 1.0 : menu) * 255.0 + 0.5);
  if (!bare) {
    if (m == 0u) return;
    for (size_t i = 0; i < n; i++) fb[i] = ui_blend_opaque(fb[i], full[i], m);
    return;
  }
  uint8_t l = (uint8_t)((labels < 0.0 ? 0.0 : labels > 1.0 ? 1.0 : labels) * 255.0 + 0.5);
  for (size_t i = 0; i < n; i++) {
    uint32_t px = m ? ui_blend_opaque(fb[i], bare[i], m) : fb[i];
    if (l && full[i] != bare[i]) px = ui_blend_opaque(px, full[i], l);
    fb[i] = px;
  }
}

void dp_ui_underlay_changed(dp_ui_underlay_pics *pics) {
  dp_canvas_forget(pics->menu_key);
  dp_canvas_forget(pics->bare_key);
  dp_canvas_forget(pics->labels_key);
  pics->gen++;
  pics->labels_made = 0;
}

void dp_ui_underlay_free(dp_ui_underlay_pics *pics) {
  dp_ui_underlay_changed(pics);
  free(pics->labels);
  pics->labels = NULL;
  pics->labels_cap = 0;
}

static int underlay_labels(dp_ui_underlay_pics *pics, const uint32_t *full, const uint32_t *bare, size_t n) {
  if (pics->labels_made) return 1;
  if (pics->labels_cap < n) {
    uint32_t *grown = (uint32_t *)realloc(pics->labels, n * sizeof(uint32_t));
    if (!grown) return 0;
    pics->labels = grown;
    pics->labels_cap = n;
  }
  for (size_t i = 0; i < n; i++) pics->labels[i] = full[i] != bare[i] ? (full[i] | 0xFF000000u) : 0u;
  pics->labels_made = 1;
  return 1;
}

void dp_ui_underlay_draw(dp_ui_underlay_pics *pics, uint32_t *fb, int w, int h, const uint32_t *full, const uint32_t *bare,
                         int band_y, int band_h, int drop, int menu, int labels) {
  if (!full) return;
  if (!pics->menu_key) {
    pics->menu_key = dp_canvas_key();
    pics->bare_key = dp_canvas_key();
    pics->labels_key = dp_canvas_key();
  }
  if (menu > 255) menu = 255;
  if (labels > 255) labels = 255;
  if (menu > 0) {
    const dp_canvas_pic pic = { bare ? pics->bare_key : pics->menu_key, pics->gen, DP_CANVAS_KEPT, w, h, w, bare ? bare : full, NULL };
    if (drop == 0) {
      (void)dp_canvas_pic_at(fb, w, h, 0, 0, &pic, 0, 0, w, h, 0u, menu);
    } else {
      int end = band_y + band_h > h ? h : band_y + band_h;
      if (band_y > 0) (void)dp_canvas_pic_at(fb, w, h, 0, 0, &pic, 0, 0, w, band_y, 0u, menu);
      if (end - band_y > drop) (void)dp_canvas_pic_at(fb, w, h, 0, band_y + drop, &pic, 0, band_y, w, end - band_y - drop, 0u, menu);
      if (end < h) (void)dp_canvas_pic_at(fb, w, h, 0, end, &pic, 0, end, w, h - end, 0u, menu);
    }
  }
  if (labels > 0 && bare && underlay_labels(pics, full, bare, (size_t)w * (size_t)h)) {
    const dp_canvas_pic pic = { pics->labels_key, pics->gen, DP_CANVAS_KEPT, w, h, w, pics->labels, NULL };
    (void)dp_canvas_pic_at(fb, w, h, 0, 0, &pic, 0, 0, w, h, 0u, labels);
  }
}

void dp_ui_view_anim_free(dp_ui_view_anim *a) {
  if (!a) return;
  dp_canvas_forget(a->underlay_key);
  dp_canvas_forget(a->scaled_key);
  free(a->underlay);
  a->underlay = NULL;
  a->underlay_w = 0;
  a->underlay_h = 0;
  a->underlay_key = 0u;
  a->underlay_gen = 0u;
  free(a->underlay_scaled);
  a->underlay_scaled = NULL;
  a->underlay_scaled_w = 0;
  a->underlay_scaled_h = 0;
  a->underlay_scaled_src_w = 0;
  a->underlay_scaled_src_h = 0;
  a->underlay_scaled_src_gen = 0u;
  a->scaled_key = 0u;
  a->scaled_gen = 0u;
  free(a->layer);
  a->layer = NULL;
  a->layer_cap = 0;
  a->phase = 0;
  a->ms = 0u;
  a->open_ms = 0u;
}

void dp_ui_view_anim_begin_open(
  dp_ui_view_anim *a,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
) {
  if (!a) return;
  dp_canvas_settle(underlay);
  a->phase = 1;
  a->ms = 0u;
  a->open_ms = 0u;
  a->motion = motion;
  a->replacing = 0;
  dp_canvas_forget(a->underlay_key);
  dp_canvas_forget(a->scaled_key);
  free(a->underlay);
  a->underlay = NULL;
  a->underlay_w = 0;
  a->underlay_h = 0;
  free(a->underlay_scaled);
  a->underlay_scaled = NULL;
  a->underlay_scaled_w = 0;
  a->underlay_scaled_h = 0;
  a->underlay_scaled_src_w = 0;
  a->underlay_scaled_src_h = 0;
  a->underlay_scaled_src_gen = 0u;
  a->scaled_key = 0u;
  a->scaled_gen = 0u;
  if (underlay && w > 0 && h > 0) {
    size_t n = (size_t)w * (size_t)h;
    a->underlay = (uint32_t *)malloc(n * sizeof(uint32_t));
    if (a->underlay) {
      memcpy(a->underlay, underlay, n * sizeof(uint32_t));
      a->underlay_w = w;
      a->underlay_h = h;
      if (!a->underlay_key) a->underlay_key = dp_canvas_key();
      a->underlay_gen++;
    }
  }
}

void dp_ui_view_anim_begin_close(dp_ui_view_anim *a, dp_motion_pref motion) {
  if (!a) return;
  if (a->phase == 2 || a->phase == 3) return;
  a->open_ms = (a->phase == 1) ? a->ms : (DP_VIEW_PART_WAIT_MS + DP_VIEW_PART_IN_MS);
  a->phase = 2;
  a->ms = 0u;
  a->motion = motion;
}

void dp_ui_view_anim_begin_replace(dp_ui_view_anim *a, dp_motion_pref motion) {
  if (!a) return;
  dp_ui_view_anim_begin_open(a, NULL, 0, 0, motion);
  a->replacing = 1;
}

void dp_ui_view_anim_tick(dp_ui_view_anim *a, uint32_t dt_ms) {
  if (!a || (a->phase != 1 && a->phase != 2)) return;
  a->ms += dt_ms;
  if (a->phase == 1) {
    uint32_t done = (a->motion == DP_MOTION_CALM)
      ? DP_VIEW_CALM_IN_MS
      : (DP_VIEW_PART_WAIT_MS + DP_VIEW_PART_IN_MS);
    if (a->replacing) done = (a->motion == DP_MOTION_CALM ? DP_VIEW_CALM_IN_MS : DP_VIEW_PART_IN_MS) - 32u;
    if (a->ms >= done) {
      a->phase = 0;
      a->ms = done;
    }
  } else if (a->phase == 2) {
    uint32_t done = (a->motion == DP_MOTION_CALM) ? DP_VIEW_CALM_OUT_MS : DP_VIEW_PART_OUT_MS;
    if (a->ms >= done) {
      a->phase = 3;
      a->ms = done;
    }
  }
}

int dp_ui_view_anim_active(const dp_ui_view_anim *a) {
  return a && (a->phase == 1 || a->phase == 2 || a->phase == 3);
}

int dp_ui_view_anim_close_done(const dp_ui_view_anim *a) {
  return a && a->phase == 3;
}

static double view_underlay_open_alpha(uint32_t ms, int calm) {
  double denom = (double)(calm ? DP_VIEW_CALM_IN_MS : DP_VIEW_MENU_FADE_MS);
  double p = (double)ms / denom;
  if (p < 0.0) p = 0.0;
  if (p > 1.0) p = 1.0;
  double e = calm ? p : ui_bezier(0.25, 0.1, 0.25, 1.0, p);
  return 1.0 - e;
}

static double view_bar_open_alpha(uint32_t ms, dp_motion_pref motion, int replacing) {
  if (replacing) return 1.0;
  if (motion == DP_MOTION_CALM) {
    double t = (double)ms / (double)DP_VIEW_CALM_IN_MS;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    return t;
  }
  double ub = (double)ms / (double)DP_VIEW_BAR_IN_MS;
  if (ub < 0.0) ub = 0.0;
  if (ub > 1.0) ub = 1.0;
  return ui_bezier(0.2, 0.9, 0.25, 1.0, ub);
}

/* the underlay at the size of the window, in its own buffer, made again only when it or the window changes */
static uint32_t *view_underlay_scaled(dp_ui_view_anim *a, int w, int h) {
  if (a->underlay_scaled && a->underlay_scaled_w == w && a->underlay_scaled_h == h &&
      a->underlay_scaled_src_w == a->underlay_w && a->underlay_scaled_src_h == a->underlay_h &&
      a->underlay_scaled_src_gen == a->underlay_gen) {
    return a->underlay_scaled;
  }
  dp_canvas_forget(a->scaled_key);
  size_t n = (size_t)w * (size_t)h;
  uint32_t *buf = (uint32_t *)realloc(a->underlay_scaled, n * sizeof(uint32_t));
  if (!buf) return NULL;
  a->underlay_scaled = buf;
  int uw = a->underlay_w;
  int uh = a->underlay_h;
  for (int y = 0; y < h; y++) {
    int sy = (int)(((int64_t)y * uh) / h);
    if (sy >= uh) sy = uh - 1;
    const uint32_t *urow = a->underlay + (size_t)sy * (size_t)uw;
    uint32_t *drow = buf + (size_t)y * (size_t)w;
    for (int x = 0; x < w; x++) {
      int sx = (int)(((int64_t)x * uw) / w);
      if (sx >= uw) sx = uw - 1;
      drow[x] = urow[sx];
    }
  }
  if (!a->scaled_key) a->scaled_key = dp_canvas_key();
  a->scaled_gen++;
  a->underlay_scaled_w = w;
  a->underlay_scaled_h = h;
  a->underlay_scaled_src_w = a->underlay_w;
  a->underlay_scaled_src_h = a->underlay_h;
  a->underlay_scaled_src_gen = a->underlay_gen;
  return buf;
}

uint32_t *dp_ui_view_anim_begin_frame(dp_ui_view_anim *a, uint32_t *fb, int w, int h) {
  if (!fb || w <= 0 || h <= 0) return NULL;
  if (!dp_ui_view_anim_active(a)) return fb;

  int need = w * h;
  int calm = (a->motion == DP_MOTION_CALM);
  double m_alpha = 0.0;
  int has_underlay = a->underlay && a->underlay_w > 0 && a->underlay_h > 0;
  if (has_underlay) {
    if (a->phase == 1) {
      m_alpha = view_underlay_open_alpha(a->ms, calm);
    } else if (a->phase == 2) {
      double from_m = view_underlay_open_alpha(a->open_ms, calm);
      double denom = (double)(calm ? DP_VIEW_CALM_OUT_MS : DP_VIEW_PART_OUT_MS);
      double p = (double)a->ms / denom;
      if (p < 0.0) p = 0.0;
      if (p > 1.0) p = 1.0;
      double e = calm ? p : ui_bezier(0.25, 0.1, 0.25, 1.0, p);
      m_alpha = from_m + (1.0 - from_m) * e;
    } else {
      m_alpha = 1.0;
    }
  }
  uint8_t ma = (uint8_t)(m_alpha * 255.0 + 0.5);

  if (dp_canvas_on(fb)) {
    if (has_underlay && ma > 0u) {
      if (a->underlay_w == w && a->underlay_h == h) {
        if (!a->underlay_key) a->underlay_key = dp_canvas_key();
        const dp_canvas_pic pic = { a->underlay_key, a->underlay_gen, DP_CANVAS_KEPT, w, h, w, a->underlay, NULL };
        (void)dp_canvas_pic_at(fb, w, h, 0, 0, &pic, 0, 0, w, h, 0u, ma);
      } else if (view_underlay_scaled(a, w, h)) {
        const dp_canvas_pic pic = { a->scaled_key, a->scaled_gen, DP_CANVAS_KEPT, w, h, w, a->underlay_scaled, NULL };
        (void)dp_canvas_pic_at(fb, w, h, 0, 0, &pic, 0, 0, w, h, 0u, ma);
      }
    }
    if (a->phase == 3) return NULL;
    (void)dp_canvas_group_begin(fb);
    return fb;
  }

  if (has_underlay && ma > 0u) {
    if (a->underlay_w == w && a->underlay_h == h) {
      if (ma == 255u) {
        memcpy(fb, a->underlay, (size_t)need * sizeof(uint32_t));
      } else {
        for (int i = 0; i < need; i++) {
          fb[i] = ui_blend_opaque(fb[i], a->underlay[i], ma);
        }
      }
    } else if (view_underlay_scaled(a, w, h)) {
      /* Window resized while view was open: scale underlay cleanly instead of dropping to blank. */
      for (int i = 0; i < need; i++) {
        fb[i] = (ma == 255u) ? a->underlay_scaled[i] : ui_blend_opaque(fb[i], a->underlay_scaled[i], ma);
      }
    }
  }

  if (a->phase == 3) return NULL;
  if (a->layer_cap < need) {
    uint32_t *lp = (uint32_t *)realloc(a->layer, (size_t)need * sizeof(uint32_t));
    if (!lp) return fb;
    a->layer = lp;
    a->layer_cap = need;
  }
  memcpy(a->layer, fb, (size_t)need * sizeof(uint32_t));
  return a->layer;
}

void dp_ui_view_anim_end_frame(
  dp_ui_view_anim *a,
  uint32_t *fb,
  int w,
  int h,
  int top_h,
  int bot_h
) {
  if (!a || !fb || w <= 0 || h <= 0) return;
  if (a->phase != 1 && a->phase != 2) return;

  int calm = (a->motion == DP_MOTION_CALM);
  double t_body = 0.0;
  double t_bar = 0.0;
  int dy = 0;

  /* Body uses viewport-scaled travel and mid-open continuity via dp_ui_view_part_pose(). */
  dp_ui_view_part_pose(a->phase, a->ms, a->open_ms, a->motion, a->replacing, 0, w, h, &dy, &t_body);

  if (a->phase == 1) {
    t_bar = view_bar_open_alpha(a->ms, a->motion, a->replacing);
  } else {
    double from_bar = view_bar_open_alpha(a->open_ms, a->motion, a->replacing);
    double dur = (double)(calm ? DP_VIEW_CALM_OUT_MS : DP_VIEW_PART_OUT_MS);
    double u = (double)a->ms / dur;
    if (u < 0.0) u = 0.0;
    if (u > 1.0) u = 1.0;
    double out = calm ? u : ui_bezier(0.4, 0.0, 1.0, 1.0, u);
    t_bar = from_bar * (1.0 - out);
  }

  uint8_t abody = (uint8_t)(t_body * 255.0 + 0.5);
  uint8_t abar = (uint8_t)(t_bar * 255.0 + 0.5);

  if (top_h < 0) top_h = 0;
  if (top_h > h) top_h = h;
  int bot_y = h - (bot_h > 0 ? bot_h : 0);
  if (bot_y < top_h) bot_y = top_h;

  if (dp_canvas_on(fb)) {
    int body_y0 = top_h + (dy < 0 ? -dy : 0);
    int body_y1 = bot_y - (dy > 0 ? dy : 0);
    if (abody > 0u && body_y1 > body_y0) {
      dp_canvas_group_put(fb, 0, body_y0, w, body_y1 - body_y0, 0, dy, abody);
    }
    if (abar > 0u) {
      if (top_h > 0) dp_canvas_group_put(fb, 0, 0, w, top_h, 0, 0, abar);
      if (bot_y < h) dp_canvas_group_put(fb, 0, bot_y, w, h - bot_y, 0, 0, abar);
    }
    dp_canvas_group_end(fb);
    return;
  }
  if (!a->layer) return;

  /* Body band: iterate so sy = y - dy always reads untouched fb[sy]. */
  if (abody > 0u) {
    if (dy >= 0) {
      for (int y = bot_y - 1; y >= top_h; y--) {
        int sy = y - dy;
        if (sy < top_h || sy >= bot_y) continue;
        const uint32_t *src = a->layer + (size_t)sy * (size_t)w;
        const uint32_t *ref = fb + (size_t)sy * (size_t)w;
        uint32_t *dst = fb + (size_t)y * (size_t)w;
        for (int x = 0; x < w; x++) {
          if (src[x] != ref[x]) dst[x] = ui_blend_opaque(dst[x], src[x], abody);
        }
      }
    } else {
      for (int y = top_h; y < bot_y; y++) {
        int sy = y - dy;
        if (sy < top_h || sy >= bot_y) continue;
        const uint32_t *src = a->layer + (size_t)sy * (size_t)w;
        const uint32_t *ref = fb + (size_t)sy * (size_t)w;
        uint32_t *dst = fb + (size_t)y * (size_t)w;
        for (int x = 0; x < w; x++) {
          if (src[x] != ref[x]) dst[x] = ui_blend_opaque(dst[x], src[x], abody);
        }
      }
    }
  }
  /* Top and bottom bars fade in place without vertical shift. */
  if (abar > 0u) {
    for (int y = 0; y < top_h; y++) {
      const uint32_t *src = a->layer + (size_t)y * (size_t)w;
      uint32_t *dst = fb + (size_t)y * (size_t)w;
      for (int x = 0; x < w; x++) {
        if (src[x] != dst[x]) dst[x] = ui_blend_opaque(dst[x], src[x], abar);
      }
    }
    for (int y = bot_y; y < h; y++) {
      const uint32_t *src = a->layer + (size_t)y * (size_t)w;
      uint32_t *dst = fb + (size_t)y * (size_t)w;
      for (int x = 0; x < w; x++) {
        if (src[x] != dst[x]) dst[x] = ui_blend_opaque(dst[x], src[x], abar);
      }
    }
  }
}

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
) {
  if (out_back_rect) {
    out_back_rect[0] = 0;
    out_back_rect[1] = 0;
    out_back_rect[2] = 0;
    out_back_rect[3] = 0;
  }
  if (!fb || w <= 0 || h <= 0) return;

  /* .game-cover: solid night #050a24 */
  const uint32_t night = DP_TOK_RGBA(DP_TOK_NIGHT);
  const uint32_t sky = DP_TOK_RGBA(DP_TOK_FX_SKY);
  const uint32_t sky_hover = DP_TOK_RGBA(DP_TOK_COVER_SKY_HOVER);
  const uint32_t on_sky = DP_TOK_RGBA(DP_TOK_COVER_ON_SKY);
  dp_ui_fill_rect(fb, w, h, 0, 0, w, h, night);

  /* a game that opens at once (< 700 ms) shows night alone */
  if (elapsed_ms < (uint32_t)DP_TOK_MS_COVER_WAIT) return;

  float op = 1.0f;
  if (motion != DP_MOTION_CALM && elapsed_ms < (uint32_t)(DP_TOK_MS_COVER_WAIT + DP_TOK_MS_COVER_FADE)) {
    float t = (float)(elapsed_ms - (uint32_t)DP_TOK_MS_COVER_WAIT) / (float)DP_TOK_MS_COVER_FADE;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    op = 1.0f - (1.0f - t) * (1.0f - t);
  }
  uint8_t op_u8 = (uint8_t)(op * 255.0f + 0.5f);
  if (op_u8 == 0u) return;

  int show_back = (elapsed_ms >= (uint32_t)DP_TOK_MS_COVER_BACK_WAIT) ? 1 : 0;
  const int mark_sz = DP_TOK_COVER_MARK_PX;
  const int gap = 18;
  const int line_h = 20;
  const int back_inner_h = DP_TOK_BO_BACK_H;
  const int back_outer_h = back_inner_h + DP_TOK_FRAME_PX * 2;

  /* Keep mark & title anchored when .bo-back appears; on very short viewports ease top_y smoothly over 240 ms. */
  int base_h = mark_sz + gap + line_h;
  int base_top = (h - base_h) / 2;
  if (base_top < 16) base_top = 16;
  int top_y = base_top;
  double back_ease = 1.0;
  if (show_back) {
    if (motion != DP_MOTION_CALM && elapsed_ms < (uint32_t)(DP_TOK_MS_COVER_BACK_WAIT + DP_VIEW_BAR_IN_MS)) {
      double bt = (double)(elapsed_ms - (uint32_t)DP_TOK_MS_COVER_BACK_WAIT) / (double)DP_VIEW_BAR_IN_MS;
      back_ease = ui_bezier(0.2, 0.9, 0.25, 1.0, bt);
    }
    int full_h = base_h + gap + back_outer_h;
    if (base_top + full_h > h - 16) {
      int target_top = (h - full_h) / 2;
      if (target_top < 16) target_top = 16;
      top_y = base_top + (int)floor((double)(target_top - base_top) * back_ease + 0.5);
    }
  }

  /* 64x64 La Plata dolphin mark in dark palette on night */
  int mx = (w - mark_sz) / 2;
  int my = top_y;
  if (mark_fn) mark_fn(fb, w, h, mx, my, mark_sz, pose, colour, DP_THEME_MODE_DARK, 0);
  if (op_u8 < 255u) {
    int y0 = my < 0 ? 0 : my;
    int y1 = my + mark_sz > h ? h : my + mark_sz;
    int x0 = mx < 0 ? 0 : mx;
    int x1 = mx + mark_sz > w ? w : mx + mark_sz;
    for (int y = y0; y < y1; y++) {
      uint32_t *row = fb + (size_t)y * (size_t)w;
      for (int x = x0; x < x1; x++) {
        if (row[x] != night) row[x] = ui_blend_opaque(night, row[x], op_u8);
      }
    }
  }

  /* "Opening <title>" + animated dots slot when not Calm and not truncated (avoids double ellipsis). */
  char line[192];
  const char *prefix = "Opening ";
  const char *title = (game_title && game_title[0]) ? game_title : "game";
  size_t plen = strlen(prefix);
  size_t tlen = strlen(title);
  if (plen + tlen >= sizeof line) tlen = sizeof(line) - 1u - plen;
  memcpy(line, prefix, plen);
  memcpy(line + plen, title, tlen);
  line[plen + tlen] = '\0';

  int raw_w = dp_font_measure(DP_FONT_14, line);
  int dots_slot = (motion != DP_MOTION_CALM) ? dp_font_measure(DP_FONT_14, "...") : 0;
  int max_avail = w - 48;
  if (max_avail < 40) max_avail = 40;
  int truncated = (raw_w + dots_slot > max_avail) ? 1 : 0;
  int dots_w = truncated ? 0 : dots_slot;
  int max_line_w = max_avail - dots_w;
  if (max_line_w < 40) max_line_w = 40;
  int text_w = (raw_w > max_line_w) ? max_line_w : raw_w;

  const char *dots = "";
  if (!truncated && motion != DP_MOTION_CALM) {
    static const char *const DOTS[4] = {"", ".", "..", "..."};
    dots = DOTS[((elapsed_ms - (uint32_t)DP_TOK_MS_COVER_WAIT) / (uint32_t)DP_TOK_MS_COVER_DOT_STEP) % 4u];
  }

  int full_w = text_w + dots_w;
  int lx = (w - full_w) / 2;
  int ly = my + mark_sz + gap + dp_font_line_top(DP_FONT_14, line_h);
  uint32_t ink = ui_blend_opaque(night, sky, op_u8);
  dp_font_draw_clipped(fb, w, h, lx, ly, max_line_w, DP_FONT_14, ink, line);
  if (dots[0]) dp_font_draw(fb, w, h, lx + text_w, ly, DP_FONT_14, ink, dots);

  /* .bo-back button revealed after 6000 ms (back_hover: bit 0 = hovered, bit 1 = pressed shift) */
  if (show_back) {
    int hw = dp_ui_hint_width(DP_HINT_BACK, input_mode);
    int pad_x = (hw > 0) ? 10 : 16;
    int inner_w = (hw > 0) ? (pad_x + hw + 10 + CORNER_ICON + pad_x) : (pad_x + CORNER_ICON + pad_x);
    int bw = inner_w + 4;
    int bh = back_outer_h;
    int bx = (w - bw) / 2;
    int pressed = (back_hover & 2) ? 1 : 0;
    int by = my + mark_sz + gap + line_h + gap + (pressed ? 1 : 0);

    double hlit = ui_fade_to(0x40001u, (back_hover != 0), DP_TOK_MS_CORNER_HOVER, UI_FADE_EASE, 0);
    uint32_t bg_solid = ui_mix(sky, sky_hover, hlit);
    uint8_t ba = (uint8_t)(back_ease * 255.0 + 0.5);
    uint32_t bg = (ba < 255u) ? ui_blend_opaque(night, bg_solid, ba) : bg_solid;
    uint32_t fg = (ba < 255u) ? ui_blend_opaque(night, on_sky, ba) : on_sky;
    dp_ui_draw_notched_box(fb, w, h, bx + 2, by + 2, inner_w, back_inner_h, bg, bg, 2);

    /* Keycap / pad hint inside .bo-back uses rgba(10, 23, 56, 0.14) over bg with #0a1738 ink */
    dp_theme_palette back_pal = *dp_theme_palette_for(DP_THEME_MODE_DARK);
    back_pal.chip = ui_blend_opaque(bg, fg, 36u); /* ~0.14 alpha */
    back_pal.on_chip = fg;
    back_pal.act = back_pal.chip;
    back_pal.on_act = fg;

    if (hw > 0) {
      int cx = bx + 2 + pad_x;
      dp_ui_draw_hint(fb, w, h, cx, by, bh, DP_HINT_BACK, input_mode, &back_pal, 0);
      dp_ui_draw_pixel_icon_fit(
        fb, w, h, cx + hw + 10, by + (bh - CORNER_ICON) / 2,
        CORNER_ICON, CORNER_ICON, DP_ICON_BACK, fg
      );
    } else {
      dp_ui_draw_pixel_icon_fit(
        fb, w, h, bx + (bw - CORNER_ICON) / 2, by + (bh - CORNER_ICON) / 2,
        CORNER_ICON, CORNER_ICON, DP_ICON_BACK, fg
      );
    }
    if (back_focused) {
      uint32_t fcol = (ba < 255u) ? ui_blend_opaque(night, sky, ba) : sky;
      dp_ui_draw_outline(fb, w, h, bx + 2, by + 2, inner_w, back_inner_h, 5, DP_TOK_FOCUS_THICK, fcol);
    }

    if (out_back_rect) {
      out_back_rect[0] = bx;
      out_back_rect[1] = by - (pressed ? 1 : 0);
      out_back_rect[2] = bw;
      out_back_rect[3] = bh;
    }
  }
}

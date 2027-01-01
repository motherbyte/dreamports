/*
 * Pure-C11 Dreamports La Plata dolphin mark rasterizer, launch transitions
 * (Pixels, Power, Dive), and subtle menu sound synthesis. Zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "mark.h"
#include "canvas.h"
#include "mark_poses_data.h"
#include "tokens.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define RGBA(r, g, b) DP_TOK_RGBA8888((r), (g), (b), 255u)

static int ci_eq_str(const char *a, const char *b) {
  if (!a || !b) return 0;
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    a++;
    b++;
  }
  return *a == '\0' && *b == '\0';
}

dp_logo_pose dp_logo_pose_parse(const char *s, int *out_ok) {
  if (out_ok) *out_ok = 0;
  if (!s || !s[0]) return DP_LOGO_POSE_LEAP;
  if (ci_eq_str(s, "leap")) { if (out_ok) *out_ok = 1; return DP_LOGO_POSE_LEAP; }
  if (ci_eq_str(s, "jump")) { if (out_ok) *out_ok = 1; return DP_LOGO_POSE_JUMP; }
  if (ci_eq_str(s, "sleep")) { if (out_ok) *out_ok = 1; return DP_LOGO_POSE_SLEEP; }
  return DP_LOGO_POSE_LEAP;
}

const char *dp_logo_pose_id(dp_logo_pose p) {
  if (p == DP_LOGO_POSE_JUMP) return "jump";
  if (p == DP_LOGO_POSE_SLEEP) return "sleep";
  return "leap";
}

const char *dp_logo_pose_label(dp_logo_pose p) {
  if (p == DP_LOGO_POSE_JUMP) return "Jump";
  if (p == DP_LOGO_POSE_SLEEP) return "Sleep";
  return "Leap";
}

dp_logo_colour dp_logo_colour_parse(const char *s, int *out_ok) {
  if (out_ok) *out_ok = 0;
  if (!s || !s[0]) return DP_LOGO_COLOUR_DEEP;
  if (ci_eq_str(s, "deep")) { if (out_ok) *out_ok = 1; return DP_LOGO_COLOUR_DEEP; }
  if (ci_eq_str(s, "soft")) { if (out_ok) *out_ok = 1; return DP_LOGO_COLOUR_SOFT; }
  if (ci_eq_str(s, "lagoon")) { if (out_ok) *out_ok = 1; return DP_LOGO_COLOUR_LAGOON; }
  return DP_LOGO_COLOUR_DEEP;
}

const char *dp_logo_colour_id(dp_logo_colour c) {
  if (c == DP_LOGO_COLOUR_SOFT) return "soft";
  if (c == DP_LOGO_COLOUR_LAGOON) return "lagoon";
  return "deep";
}

const char *dp_logo_colour_label(dp_logo_colour c) {
  if (c == DP_LOGO_COLOUR_SOFT) return "Soft";
  if (c == DP_LOGO_COLOUR_LAGOON) return "Lagoon";
  return "Deep";
}

dp_transition_kind dp_transition_parse(const char *s, int *out_ok) {
  if (out_ok) *out_ok = 0;
  if (!s || !s[0]) return DP_TRANSITION_PIXELS;
  if (ci_eq_str(s, "pixels")) { if (out_ok) *out_ok = 1; return DP_TRANSITION_PIXELS; }
  if (ci_eq_str(s, "power")) { if (out_ok) *out_ok = 1; return DP_TRANSITION_POWER; }
  if (ci_eq_str(s, "dive")) { if (out_ok) *out_ok = 1; return DP_TRANSITION_DIVE; }
  return DP_TRANSITION_PIXELS;
}

const char *dp_transition_id(dp_transition_kind t) {
  if (t == DP_TRANSITION_POWER) return "power";
  if (t == DP_TRANSITION_DIVE) return "dive";
  return "pixels";
}

const char *dp_transition_label(dp_transition_kind t) {
  if (t == DP_TRANSITION_POWER) return "Power";
  if (t == DP_TRANSITION_DIVE) return "Dive";
  return "Pixels";
}

dp_motion_pref dp_motion_parse(const char *s, int *out_ok) {
  if (out_ok) *out_ok = 0;
  if (!s || !s[0]) return DP_MOTION_FULL;
  if (ci_eq_str(s, "full")) { if (out_ok) *out_ok = 1; return DP_MOTION_FULL; }
  if (ci_eq_str(s, "calm")) { if (out_ok) *out_ok = 1; return DP_MOTION_CALM; }
  return DP_MOTION_FULL;
}

const char *dp_motion_id(dp_motion_pref m) {
  return m == DP_MOTION_CALM ? "calm" : "full";
}

const char *dp_motion_label(dp_motion_pref m) {
  return m == DP_MOTION_CALM ? "Calm" : "Full";
}

/* --- Mark Palette Tokens (Exact Match to src/styles/global.css) ----------------------------- */

typedef struct mark_palette {
  uint32_t b1, b2, b3;
  uint32_t w1, w2;
  uint32_t line, eye;
  uint32_t s1, s2, s3;
} mark_palette;

static void get_mark_palette(dp_logo_colour colour, dp_theme_mode mode, mark_palette *out) {
  if (colour == DP_LOGO_COLOUR_SOFT) {
    *out = (mark_palette){
      DP_TOK_RGBA(DP_TOK_MK_SOFT_B1), DP_TOK_RGBA(DP_TOK_MK_SOFT_B2), DP_TOK_RGBA(DP_TOK_MK_SOFT_B3),
      DP_TOK_RGBA(DP_TOK_MK_DEEP_L_W1), DP_TOK_RGBA(DP_TOK_MK_SOFT_W2),
      DP_TOK_RGBA(DP_TOK_MK_SOFT_LINE), DP_TOK_RGBA(DP_TOK_MK_SOFT_EYE),
      DP_TOK_RGBA(DP_TOK_MK_SOFT_S1), DP_TOK_RGBA(DP_TOK_MK_SOFT_S2), DP_TOK_RGBA(DP_TOK_MK_SOFT_S3)
    };
  } else if (colour == DP_LOGO_COLOUR_LAGOON) {
    *out = (mark_palette){
      DP_TOK_RGBA(DP_TOK_MK_LAGOON_B1), DP_TOK_RGBA(DP_TOK_MK_LAGOON_B2), DP_TOK_RGBA(DP_TOK_MK_LAGOON_B3),
      DP_TOK_RGBA(DP_TOK_MK_DEEP_L_W1), DP_TOK_RGBA(DP_TOK_MK_LAGOON_W2),
      DP_TOK_RGBA(DP_TOK_MK_LAGOON_LINE), DP_TOK_RGBA(DP_TOK_MK_LAGOON_EYE),
      DP_TOK_RGBA(DP_TOK_MK_LAGOON_S1), DP_TOK_RGBA(DP_TOK_MK_LAGOON_S2), DP_TOK_RGBA(DP_TOK_MK_LAGOON_S3)
    };
  } else if (mode == DP_THEME_MODE_DARK) {
    *out = (mark_palette){
      DP_TOK_RGBA(DP_TOK_MK_DEEP_D_B1), DP_TOK_RGBA(DP_TOK_MK_DEEP_D_B2), DP_TOK_RGBA(DP_TOK_MK_DEEP_D_B3),
      DP_TOK_RGBA(DP_TOK_MK_DEEP_L_W1), DP_TOK_RGBA(DP_TOK_MK_DEEP_L_W2),
      DP_TOK_RGBA(DP_TOK_MK_DEEP_D_LINE), DP_TOK_RGBA(DP_TOK_MK_DEEP_L_EYE),
      DP_TOK_RGBA(DP_TOK_MK_DEEP_D_S1), DP_TOK_RGBA(DP_TOK_MK_DEEP_D_S2), DP_TOK_RGBA(DP_TOK_MK_DEEP_D_S3)
    };
  } else {
    *out = (mark_palette){
      DP_TOK_RGBA(DP_TOK_MK_DEEP_L_B1), DP_TOK_RGBA(DP_TOK_MK_DEEP_L_B2), DP_TOK_RGBA(DP_TOK_MK_DEEP_L_B3),
      DP_TOK_RGBA(DP_TOK_MK_DEEP_L_W1), DP_TOK_RGBA(DP_TOK_MK_DEEP_L_W2),
      DP_TOK_RGBA(DP_TOK_MK_DEEP_L_LINE), DP_TOK_RGBA(DP_TOK_MK_DEEP_L_EYE),
      DP_TOK_RGBA(DP_TOK_MK_DEEP_L_S1), DP_TOK_RGBA(DP_TOK_MK_DEEP_L_S2), DP_TOK_RGBA(DP_TOK_MK_DEEP_L_S3)
    };
  }
}

void dp_mark_tint_palette(dp_theme_palette *pal, dp_logo_colour colour, dp_theme_mode mode) {
  if (!pal) return;
  mark_palette mp;
  get_mark_palette(colour, mode, &mp);
  pal->mk_b1 = mp.b1;
  pal->mk_b2 = mp.b2;
  pal->mk_b3 = mp.b3;
}

static uint32_t lerp_rgba(uint32_t a, uint32_t b, float t) {
  if (t <= 0.0f) return a;
  if (t >= 1.0f) return b;
  float ar = (float)(a & 0xFFu), ag = (float)((a >> 8) & 0xFFu), ab = (float)((a >> 16) & 0xFFu);
  float br = (float)(b & 0xFFu), bg = (float)((b >> 8) & 0xFFu), bb = (float)((b >> 16) & 0xFFu);
  uint32_t r = (uint32_t)(ar + (br - ar) * t + 0.5f);
  uint32_t g = (uint32_t)(ag + (bg - ag) * t + 0.5f);
  uint32_t bl = (uint32_t)(ab + (bb - ab) * t + 0.5f);
  return RGBA(r, g, bl);
}

static uint32_t grad3(uint32_t c0, uint32_t c1, uint32_t c2, float t) {
  if (t < 0.5f) return lerp_rgba(c0, c1, t * 2.0f);
  return lerp_rgba(c1, c2, (t - 0.5f) * 2.0f);
}

static uint32_t blend_pixel(uint32_t bg, uint32_t fg, uint8_t cov) {
  if (cov == 0u) return bg;
  if (cov == 255u) return fg;
  uint32_t inv = 255u - (uint32_t)cov;
  uint32_t r = (((fg & 0xFFu) * cov) + ((bg & 0xFFu) * inv)) / 255u;
  uint32_t g = ((((fg >> 8) & 0xFFu) * cov) + (((bg >> 8) & 0xFFu) * inv)) / 255u;
  uint32_t b = ((((fg >> 16) & 0xFFu) * cov) + (((bg >> 16) & 0xFFu) * inv)) / 255u;
  return RGBA(r, g, b);
}

/* a CSS cubic-bezier(x1, y1, x2, y2) at `t` */
static double fx_bezier(double x1, double y1, double x2, double y2, double t) {
  if (t <= 0.0) return 0.0;
  if (t >= 1.0) return 1.0;
  double lo = 0.0, hi = 1.0, u = t;
  for (int i = 0; i < 24; i++) {
    double x = 3.0 * (1.0 - u) * (1.0 - u) * u * x1 + 3.0 * (1.0 - u) * u * u * x2 + u * u * u;
    if (x < t) lo = u; else hi = u;
    u = (lo + hi) / 2.0;
  }
  return 3.0 * (1.0 - u) * (1.0 - u) * u * y1 + 3.0 * (1.0 - u) * u * u * y2 + u * u * u;
}
static double fx_ease_in(double t) { return fx_bezier(0.42, 0.0, 1.0, 1.0, t); }
static double fx_ease_out(double t) { return fx_bezier(0.0, 0.0, 0.58, 1.0, t); }
static double fx_ease_in_out(double t) { return fx_bezier(0.42, 0.0, 0.58, 1.0, t); }
static double fx_part(double ms, double wait, double length) {
  double t = (ms - wait) / length;
  return t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
}

/* which of Pixels' shades a square shows at `t`: 0 sky, 1 blue, 2 night, or -1 for none */
static int fx_pixel_shade(int c, int r, int cols, int rows, int covering, int reverse_corner, double t) {
  const double turn = 0.24, stray = 0.14;
  double along = (double)(c + r) / (double)(cols + rows - 2);
  if (reverse_corner) along = 1.0 - along;
  /* the site strays each square by chance; here each has its own stray, the same every time */
  uint32_t hash = ((uint32_t)c * 73856093u) ^ ((uint32_t)r * 19349663u);
  hash ^= hash >> 13;
  hash *= 0x5bd1e995u;
  hash ^= hash >> 15;
  double start = along * (1.0 - turn - stray) + (double)(hash & 1023u) / 1023.0 * stray;
  double p = (t - start) / turn;
  if (p < 0.0) p = 0.0;
  if (p > 1.0) p = 1.0;
  if (covering) {
    /* nothing, sky, blue, night */
    if (p < 0.25) return -1;
    int shade = (int)floor(p * 4.0) - 1;
    return shade > 2 ? 2 : shade;
  }
  /* night, blue, sky, nothing */
  if (p >= 1.0) return -1;
  int shade = (int)floor(p * 3.0);
  return 2 - (shade > 2 ? 2 : shade);
}

/* Dive's lengths: the picture holds, then glides; back, it glides, then fades off the menu's own */
#define DIVE_LIFT_MS ((double)DP_TOK_MS_FX_DIVE_LIFT)
#define DIVE_GLIDE_MS ((double)DP_TOK_MS_FX_DIVE_GLIDE)
#define DIVE_LAND_MS ((double)DP_TOK_MS_FX_DIVE_LAND)

uint32_t dp_transition_ms(dp_transition_kind kind, dp_fx_phase phase) {
  switch (kind) {
    case DP_TRANSITION_PIXELS: return DP_TOK_MS_FX_PIXELS;
    case DP_TRANSITION_POWER:
      return phase == DP_FX_COVER ? DP_TOK_MS_FX_POWER_COVER
        : (phase == DP_FX_REVEAL ? DP_TOK_MS_FX_POWER_REVEAL
          : (phase == DP_FX_HIDE ? DP_TOK_MS_FX_POWER_HIDE : DP_TOK_MS_FX_POWER_UNCOVER));
    case DP_TRANSITION_DIVE:
      return phase == DP_FX_COVER ? (uint32_t)(DP_TOK_MS_FX_DIVE_LIFT + DP_TOK_MS_FX_DIVE_GLIDE)
        : (phase == DP_FX_REVEAL ? DP_TOK_MS_FX_DIVE_REVEAL
          : (phase == DP_FX_HIDE ? DP_TOK_MS_FX_DIVE_HIDE : (uint32_t)(DP_TOK_MS_FX_DIVE_GLIDE + DP_TOK_MS_FX_DIVE_LAND)));
    default: return DP_TOK_MS_FX_FADE;
  }
}

static void fx_night(uint32_t *dst, size_t count, uint32_t night, double level) {
  uint8_t cov = (uint8_t)((level < 0.0 ? 0.0 : (level > 1.0 ? 1.0 : level)) * 255.0 + 0.5);
  if (cov == 0u) return;
  for (size_t i = 0u; i < count; i++) dst[i] = blend_pixel(dst[i], night, cov);
}

void dp_transition_render(
  uint32_t *dst,
  int width,
  int height,
  const uint32_t *menu_frame,
  const uint32_t *game_frame,
  const dp_media_frame *card_preview,
  int card_x,
  int card_y,
  int card_w,
  int card_h,
  uint32_t ground,
  dp_transition_kind kind,
  dp_fx_phase phase,
  float t
) {
  if (!dst || width <= 0 || height <= 0) return;
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;

  static const uint32_t NIGHT = DP_TOK_RGBA(DP_TOK_NIGHT);

  size_t tot = (size_t)width * (size_t)height;

  /* Delegate game-side REVEAL / HIDE directly to dp_transition_layer composited over game_frame. */
  if (phase == DP_FX_REVEAL || phase == DP_FX_HIDE) {
    if (game_frame) {
      memcpy(dst, game_frame, tot * sizeof(uint32_t));
    } else {
      for (size_t i = 0u; i < tot; i++) dst[i] = NIGHT;
    }
    uint32_t *layer = (uint32_t *)malloc(tot * sizeof(uint32_t));
    if (!layer) return;
    dp_transition_layer(layer, width, height, card_preview, kind, phase, t);
    for (size_t i = 0u; i < tot; i++) {
      uint32_t lp = layer[i];
      uint32_t la = (lp >> 24) & 0xFFu;
      if (la == 255u) dst[i] = lp;
      else if (la > 0u) dst[i] = blend_pixel(dst[i], lp, (uint8_t)la);
    }
    free(layer);
    return;
  }

  int covering = (phase == DP_FX_COVER);
  int reverse_corner = (phase == DP_FX_UNCOVER);

  if (menu_frame) {
    memcpy(dst, menu_frame, tot * sizeof(uint32_t));
  } else {
    for (size_t i = 0u; i < tot; i++) dst[i] = NIGHT;
  }

  /* Dive with no picture to fly fades, as Calm does (dive()'s `plain`) */
  if (kind == DP_TRANSITION_DIVE &&
      (!card_preview || !card_preview->pixels || card_preview->width <= 0 || card_preview->height <= 0 || card_w <= 0 || card_h <= 0)) {
    kind = DP_TRANSITION_FADE;
  }

  if (kind == DP_TRANSITION_FADE) {
    /* night in or out over 180 ms, ease-in-out (fade()) */
    double level = fx_ease_in_out((double)t);
    fx_night(dst, tot, NIGHT, covering ? level : 1.0 - level);
    return;
  }

  if (kind == DP_TRANSITION_PIXELS) {
    /* big squares from one corner, sky, then blue, then night, and off again the same way (pixels()): 30 across,
       14 in a narrow window, each taking 0.24 of the move to turn and straying up to 0.14 from the sweep */
    static const uint32_t SHADES[3] = {
      DP_TOK_RGBA(DP_TOK_FX_SKY), DP_TOK_RGBA(DP_TOK_FX_BLUE), DP_TOK_RGBA(DP_TOK_NIGHT)
    };
    const int cols = width < DP_TOK_BP_NARROW_W ? 14 : 30;
    const double cell = (double)width / (double)cols;
    const int rows = (int)ceil((double)height / cell);
    for (int y = 0; y < height; y++) {
      int r = (int)((double)y / cell);
      if (r >= rows) r = rows - 1;
      uint32_t *drow = dst + (size_t)y * (size_t)width;
      for (int x = 0; x < width; x++) {
        int c = (int)((double)x / cell);
        if (c >= cols) c = cols - 1;
        int shade = fx_pixel_shade(c, r, cols, rows, covering, reverse_corner, (double)t);
        if (shade >= 0) drow[x] = SHADES[shade];
      }
    }
    return;
  }

  if (kind == DP_TRANSITION_POWER) {
    /* the menu goes to night in 190 ms, ease-in, and night comes off it in 260, ease-out (power()) */
    fx_night(dst, tot, NIGHT, phase == DP_FX_COVER ? fx_ease_in((double)t) : 1.0 - fx_ease_out((double)t));
    return;
  }

  /* DP_TRANSITION_DIVE: the picture that was pressed glides to the middle, where the game's screen will be, and
     back to its place on the menu (dive()) */
  {
    double ms = (double)t * (double)dp_transition_ms(DP_TRANSITION_DIVE, phase);
    /* where it rests: the largest box of the picture's shape that fits the window, in its middle */
    double shape = (double)card_preview->width / (double)card_preview->height;
    double rw = (double)height * shape < (double)width ? (double)height * shape : (double)width;
    double rh = rw / shape;
    double rx = ((double)width - rw) / 2.0, ry = ((double)height - rh) / 2.0;
    double dim, night, glide, flyer = 1.0;
    int landed = 0;
    if (phase == DP_FX_COVER) {
      /* the menu dims in 220 ms, night comes over it in 300 from 60 on, and the picture holds 90 ms, then glides 500 */
      dim = 1.0 - fx_ease_out(fx_part(ms, 0.0, 220.0));
      night = fx_ease_in_out(fx_part(ms, 60.0, 300.0));
      glide = fx_bezier(0.5, 0.0, 0.12, 1.0, fx_part(ms, DIVE_LIFT_MS, DIVE_GLIDE_MS));
    } else {
      /* the picture glides back in 500 ms while night comes off in 320 from 200 on and the menu returns in 300
         from 240 on; landed, it fades off the menu's own picture in 180 */
      dim = fx_ease_out(fx_part(ms, 240.0, 300.0));
      night = 1.0 - fx_ease_in_out(fx_part(ms, 200.0, 320.0));
      glide = 1.0 - fx_bezier(0.5, 0.0, 0.12, 1.0, fx_part(ms, 0.0, DIVE_GLIDE_MS));
      landed = ms >= DIVE_GLIDE_MS;
      if (landed) flyer = 1.0 - fx_part(ms, DIVE_GLIDE_MS, DIVE_LAND_MS);
    }
    /* the menu's own picture is out of sight while its copy flies */
    if (!landed) {
      int hx0 = card_x < 0 ? 0 : card_x, hy0 = card_y < 0 ? 0 : card_y;
      int hx1 = card_x + card_w > width ? width : card_x + card_w, hy1 = card_y + card_h > height ? height : card_y + card_h;
      for (int y = hy0; y < hy1; y++) {
        uint32_t *drow = dst + (size_t)y * (size_t)width;
        for (int x = hx0; x < hx1; x++) drow[x] = NIGHT;
      }
    }
    uint8_t keep = (uint8_t)(dim * 255.0 + 0.5);
    if (keep != 255u) {
      for (size_t i = 0u; i < tot; i++) dst[i] = blend_pixel(ground | 0xFF000000u, dst[i], keep);
    }
    fx_night(dst, tot, NIGHT, night);

    double fx = (double)card_x + (rx - (double)card_x) * glide, fy = (double)card_y + (ry - (double)card_y) * glide;
    double fw = (double)card_w + (rw - (double)card_w) * glide, fh = (double)card_h + (rh - (double)card_h) * glide;
    int gx = (int)floor(fx + 0.5), gy = (int)floor(fy + 0.5);
    int gw = (int)floor(fx + fw + 0.5) - gx, gh = (int)floor(fy + fh + 0.5) - gy;
    if (gw <= 0 || gh <= 0 || flyer <= 0.0) return;
    if (flyer >= 1.0) {
      dp_media_blit_scaled(dst, width, height, gx, gy, gw, gh, card_preview, 0);
      return;
    }
    /* fading: drawn on a copy of what is under it, and laid back at its strength */
    int cx0 = gx < 0 ? 0 : gx, cy0 = gy < 0 ? 0 : gy;
    int cx1 = gx + gw > width ? width : gx + gw, cy1 = gy + gh > height ? height : gy + gh;
    if (cx1 <= cx0 || cy1 <= cy0) return;
    int cw = cx1 - cx0, chh = cy1 - cy0;
    uint32_t *under = (uint32_t *)malloc((size_t)cw * (size_t)chh * sizeof(uint32_t));
    if (!under) return;
    for (int y = 0; y < chh; y++) memcpy(under + (size_t)y * (size_t)cw, dst + (size_t)(cy0 + y) * (size_t)width + cx0, (size_t)cw * sizeof(uint32_t));
    dp_media_blit_scaled(dst, width, height, gx, gy, gw, gh, card_preview, 0);
    uint8_t cov = (uint8_t)(flyer * 255.0 + 0.5);
    for (int y = 0; y < chh; y++) {
      uint32_t *drow = dst + (size_t)(cy0 + y) * (size_t)width + cx0;
      const uint32_t *urow = under + (size_t)y * (size_t)cw;
      for (int x = 0; x < cw; x++) drow[x] = blend_pixel(urow[x], drow[x], cov);
    }
    free(under);
  }
}

void dp_transition_layer(
  uint32_t *dst,
  int width,
  int height,
  const dp_media_frame *picture,
  dp_transition_kind kind,
  dp_fx_phase phase,
  float t
) {
  if (!dst || width <= 0 || height <= 0) return;
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;
  int hiding = (phase == DP_FX_HIDE);
  size_t tot = (size_t)width * (size_t)height;
  const uint32_t night_rgb = DP_TOK_RGBA8888(DP_TOK_NIGHT_R, DP_TOK_NIGHT_G, DP_TOK_NIGHT_B, 0u);
  int has_picture = picture && picture->pixels && picture->width > 0 && picture->height > 0;
  if (kind == DP_TRANSITION_DIVE && !has_picture) kind = DP_TRANSITION_FADE;

  if (kind == DP_TRANSITION_FADE) {
    double level = fx_ease_in_out((double)t);
    uint32_t px = night_rgb | ((uint32_t)((hiding ? level : 1.0 - level) * 255.0 + 0.5) << 24);
    for (size_t i = 0u; i < tot; i++) dst[i] = px;
    return;
  }

  if (kind == DP_TRANSITION_PIXELS) {
    /* off the game from the near corner, and back over it from the far one (pixels()'s reveal and hide) */
    static const uint32_t SHADES[3] = {
      DP_TOK_RGBA(DP_TOK_FX_SKY), DP_TOK_RGBA(DP_TOK_FX_BLUE), DP_TOK_RGBA(DP_TOK_NIGHT)
    };
    const int cols = width < DP_TOK_BP_NARROW_W ? 14 : 30;
    const double cell = (double)width / (double)cols;
    const int rows = (int)ceil((double)height / cell);
    for (int y = 0; y < height; y++) {
      int r = (int)((double)y / cell);
      if (r >= rows) r = rows - 1;
      uint32_t *drow = dst + (size_t)y * (size_t)width;
      for (int x = 0; x < width; x++) {
        int c = (int)((double)x / cell);
        if (c >= cols) c = cols - 1;
        int shade = fx_pixel_shade(c, r, cols, rows, hiding, hiding, (double)t);
        drow[x] = shade < 0 ? 0u : SHADES[shade];
      }
    }
    return;
  }

  if (kind == DP_TRANSITION_POWER) {
    /* the game is a dot, then a line of light across the window, then opens, like a handheld switching on, and
       closes the other way (power()'s reveal and hide): night lies over all but that opening */
    double side, edge, glow, beam;
    if (!hiding) {
      /* 520 ms: dot to line by 0.3, line to whole by the end; the beam widens by 0.3 and then fades, ease-out */
      double p = (double)t;
      side = p < 0.3 ? 0.47 * (1.0 - fx_bezier(0.2, 0.8, 0.2, 1.0, p / 0.3)) : 0.0;
      edge = p < 0.3 ? 0.497 : 0.497 * (1.0 - fx_bezier(0.2, 0.7, 0.1, 1.0, (p - 0.3) / 0.7));
      double b = fx_ease_out(p);
      beam = b < 0.3 ? 0.06 + 0.94 * (b / 0.3) : 1.0;
      glow = b < 0.3 ? 1.0 : 1.0 - (b - 0.3) / 0.7;
    } else {
      /* 420 ms: whole to line by 0.62, line to dot by the end; the beam comes by 0.6 and narrows away, ease-in */
      double p = (double)t;
      edge = p < 0.62 ? 0.497 * fx_bezier(0.6, 0.0, 0.9, 0.4, p / 0.62) : 0.497;
      side = p < 0.62 ? 0.0 : 0.47 * fx_ease_in((p - 0.62) / 0.38);
      double b = fx_ease_in(p);
      beam = b < 0.6 ? 1.0 : 1.0 - 0.94 * ((b - 0.6) / 0.4);
      glow = b < 0.6 ? b / 0.6 : 1.0 - (b - 0.6) / 0.4;
      if (t >= 1.0f) side = 0.5; /* the dot gone: all night */
    }
    int x0 = (int)floor((double)width * side + 0.5), x1 = (int)floor((double)width * (1.0 - side) + 0.5);
    int y0 = (int)floor((double)height * edge + 0.5), y1 = (int)floor((double)height * (1.0 - edge) + 0.5);
    if (side < 0.5 && y1 <= y0) y1 = y0 + 1; /* the line is never thinner than one row */
    uint32_t night = night_rgb | 0xFF000000u;
    for (int y = 0; y < height; y++) {
      uint32_t *drow = dst + (size_t)y * (size_t)width;
      int open = (y >= y0 && y < y1);
      for (int x = 0; x < width; x++) drow[x] = (open && x >= x0 && x < x1) ? 0u : night;
    }
    /* the beam: 3 high across the middle, #bfe6ff (DP_TOK_DARK_ACT) */
    const uint32_t beam_rgb = DP_TOK_RGBA(DP_TOK_DARK_ACT) & 0x00FFFFFFu;
    uint8_t cov = (uint8_t)((glow < 0.0 ? 0.0 : (glow > 1.0 ? 1.0 : glow)) * 255.0 + 0.5);
    if (cov > 0u) {
      int bw = (int)floor((double)width * beam + 0.5);
      int bx0 = (width - bw) / 2, bx1 = bx0 + bw;
      int by0 = height / 2 - 1;
      for (int y = by0; y < by0 + 3; y++) {
        if (y < 0 || y >= height) continue;
        uint32_t *drow = dst + (size_t)y * (size_t)width;
        for (int x = bx0 < 0 ? 0 : bx0; x < bx1 && x < width; x++) {
          uint32_t under = drow[x];
          uint32_t ua = under >> 24;
          /* the beam over night is the two mixed, whole; over the game it is the beam alone at its strength */
          drow[x] = ua ? (blend_pixel(under, beam_rgb, cov) | 0xFF000000u) : (beam_rgb | ((uint32_t)cov << 24));
        }
      }
    }
    return;
  }

  /* Dive: the picture that glided to the middle fades off the game in 180 ms, ease-out; quitting, night comes
     over the game in 140 ms and the picture back over its screen in 110 (dive()'s reveal and hide) */
  {
    double shape = (double)picture->width / (double)picture->height;
    double rw = (double)height * shape < (double)width ? (double)height * shape : (double)width;
    double rh = rw / shape;
    int gx = (int)floor(((double)width - rw) / 2.0 + 0.5), gy = (int)floor(((double)height - rh) / 2.0 + 0.5);
    int gw = (int)floor(rw + 0.5), gh = (int)floor(rh + 0.5);
    double night = hiding ? (double)t : 0.0;
    double flyer = hiding ? fx_part((double)t * 140.0, 0.0, 110.0) : 1.0 - fx_ease_out((double)t);
    uint32_t px = night_rgb | ((uint32_t)(night * 255.0 + 0.5) << 24);
    for (size_t i = 0u; i < tot; i++) dst[i] = px;
    if (flyer <= 0.0 || gw <= 0 || gh <= 0) return;
    /* the picture over that night: where both show, the picture's part is what it covers of what is left */
    uint8_t fa = (uint8_t)(flyer * 255.0 + 0.5);
    uint8_t na = (uint8_t)(night * 255.0 + 0.5);
    uint32_t out_a = (uint32_t)fa + (uint32_t)na * (255u - fa) / 255u;
    uint8_t mix = out_a ? (uint8_t)(((uint32_t)fa * 255u + out_a / 2u) / out_a) : 0u;
    dp_media_blit_scaled(dst, width, height, gx, gy, gw, gh, picture, 0);
    int cx0 = gx < 0 ? 0 : gx, cy0 = gy < 0 ? 0 : gy;
    int cx1 = gx + gw > width ? width : gx + gw, cy1 = gy + gh > height ? height : gy + gh;
    for (int y = cy0; y < cy1; y++) {
      uint32_t *drow = dst + (size_t)y * (size_t)width;
      for (int x = cx0; x < cx1; x++) {
        drow[x] = (blend_pixel(night_rgb, drow[x], mix) & 0x00FFFFFFu) | (out_a << 24);
      }
    }
  }
}

enum {
  UI_WAVE_TRIANGLE = 0,
  UI_WAVE_SINE = 1,
  UI_WAVE_SQUARE = 2
};

typedef struct ui_tone_spec {
  double f;
  double f2;
  int wave;
  double start_s;
  double dur_s;
  double gain;
  double lp_hz;
} ui_tone_spec;

static double poly_blep(double t, double dt) {
  if (dt <= 0.0) return 0.0;
  if (t < dt) {
    t /= dt;
    return t + t - t * t - 1.0;
  }
  if (t > 1.0 - dt) {
    t = (t - 1.0) / dt;
    return t * t + t + t + 1.0;
  }
  return 0.0;
}

static void mix_ui_tone(
  float *out,
  int total_frames,
  double sample_rate,
  const ui_tone_spec *t
) {
  static const double PI2 = 6.28318530717958647692;
  static const double MASTER_GAIN = 0.6;
  static const double ENV_FLOOR = 0.0001;

  int i0 = (int)(t->start_s * sample_rate + 0.5);
  int len = (int)(t->dur_s * sample_rate + 0.5);
  if (i0 < 0) i0 = 0;
  if (len <= 0 || i0 >= total_frames) return;
  int i1 = i0 + len;
  if (i1 > total_frames) i1 = total_frames;

  /* Optional Web Audio BiquadFilterNode lowpass (Q = 1.0) when lp_hz > 0. */
  int use_lp = (t->lp_hz > 0.0 && t->lp_hz < sample_rate * 0.49);
  double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
  if (use_lp) {
    double w0 = PI2 * t->lp_hz / sample_rate;
    double cw = cos(w0);
    double alpha = sin(w0) * 0.5;
    double a0 = 1.0 + alpha;
    b0 = (1.0 - cw) * 0.5 / a0;
    b1 = (1.0 - cw) / a0;
    b2 = b0;
    a1 = (-2.0 * cw) / a0;
    a2 = (1.0 - alpha) / a0;
  }

  double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
  double phase = 0.0;
  double atk_s = t->dur_s * 0.5;
  if (atk_s > 0.006) atk_s = 0.006;
  double rel_s = t->dur_s - atk_s;
  double ratio_f = (t->f2 > 0.0 && t->f > 0.0) ? (t->f2 / t->f) : 1.0;

  for (int i = i0; i < i1; i++) {
    double local_s = (double)(i - i0) / sample_rate;
    double u = (t->dur_s > 0.0) ? (local_s / t->dur_s) : 1.0;
    if (u > 1.0) u = 1.0;
    double freq = (t->f2 > 0.0) ? (t->f * pow(ratio_f, u)) : t->f;
    double dt = freq / sample_rate;

    double osc = 0.0;
    double frac = phase - floor(phase);
    if (t->wave == UI_WAVE_SINE) {
      osc = sin(PI2 * frac);
    } else if (t->wave == UI_WAVE_SQUARE) {
      double raw = (frac < 0.5) ? 1.0 : -1.0;
      double frac2 = frac + 0.5;
      if (frac2 >= 1.0) frac2 -= 1.0;
      osc = raw + poly_blep(frac, dt) - poly_blep(frac2, dt);
    } else {
      /* Shift phase by +0.25 so triangle starts cleanly at zero crossing. */
      double tf = frac + 0.25;
      if (tf >= 1.0) tf -= 1.0;
      osc = 1.0 - 4.0 * fabs(tf - 0.5);
    }
    phase += dt;

    double filtered = osc;
    if (use_lp) {
      filtered = b0 * osc + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
      x2 = x1;
      x1 = osc;
      y2 = y1;
      y1 = filtered;
    }

    double env = ENV_FLOOR;
    if (local_s < atk_s && atk_s > 0.0) {
      env = ENV_FLOOR * pow(t->gain / ENV_FLOOR, local_s / atk_s);
    } else if (rel_s > 0.0) {
      double ru = (local_s - atk_s) / rel_s;
      if (ru > 1.0) ru = 1.0;
      env = t->gain * pow(ENV_FLOOR / t->gain, ru);
    }

    out[i] += (float)(filtered * env * MASTER_GAIN);
  }
}

int dp_ui_sound_synth(
  dp_ui_sound_kind kind,
  double sample_rate,
  float *out_l,
  float *out_r,
  int max_frames
) {
  if (!out_l || !out_r || max_frames <= 0 || sample_rate <= 0.0) return 0;

  /* Exact recipes from sound.play() in the site's first launcher, plus celebratory unlock chime. */
  ui_tone_spec tones[3];
  int tone_count = 0;

  switch (kind) {
    case DP_UI_SND_MOVE:
      tones[tone_count++] = (ui_tone_spec){ 659.25, 0.0, UI_WAVE_TRIANGLE, 0.0, 0.11, 0.09, 0.0 };
      tones[tone_count++] = (ui_tone_spec){ 1318.51, 0.0, UI_WAVE_SINE, 0.0, 0.06, 0.025, 0.0 };
      break;
    case DP_UI_SND_OPEN:
      tones[tone_count++] = (ui_tone_spec){ 659.25, 0.0, UI_WAVE_TRIANGLE, 0.0, 0.12, 0.07, 0.0 };
      tones[tone_count++] = (ui_tone_spec){ 987.77, 0.0, UI_WAVE_TRIANGLE, 0.06, 0.16, 0.07, 0.0 };
      break;
    case DP_UI_SND_CLOSE:
      tones[tone_count++] = (ui_tone_spec){ 987.77, 0.0, UI_WAVE_TRIANGLE, 0.0, 0.09, 0.06, 0.0 };
      tones[tone_count++] = (ui_tone_spec){ 659.25, 0.0, UI_WAVE_TRIANGLE, 0.05, 0.13, 0.06, 0.0 };
      break;
    case DP_UI_SND_TICK:
      tones[tone_count++] = (ui_tone_spec){ 1318.51, 0.0, UI_WAVE_SQUARE, 0.0, 0.04, 0.035, 3000.0 };
      break;
    case DP_UI_SND_EDGE:
      tones[tone_count++] = (ui_tone_spec){ 150.0, 92.0, UI_WAVE_SINE, 0.0, 0.14, 0.11, 0.0 };
      break;
    case DP_UI_SND_EMPTY:
      tones[tone_count++] = (ui_tone_spec){ 196.0, 130.0, UI_WAVE_SQUARE, 0.0, 0.11, 0.05, 900.0 };
      break;
    case DP_UI_SND_FILTER_NEXT:
      tones[tone_count++] = (ui_tone_spec){ 659.25, 0.0, UI_WAVE_SQUARE, 0.0, 0.07, 0.06, 2400.0 };
      tones[tone_count++] = (ui_tone_spec){ 987.77, 0.0, UI_WAVE_SQUARE, 0.055, 0.09, 0.06, 2400.0 };
      break;
    case DP_UI_SND_FILTER_PREV:
      tones[tone_count++] = (ui_tone_spec){ 987.77, 0.0, UI_WAVE_SQUARE, 0.0, 0.07, 0.06, 2400.0 };
      tones[tone_count++] = (ui_tone_spec){ 659.25, 0.0, UI_WAVE_SQUARE, 0.055, 0.09, 0.06, 2400.0 };
      break;
    case DP_UI_SND_ON:
      tones[tone_count++] = (ui_tone_spec){ 523.25, 0.0, UI_WAVE_TRIANGLE, 0.0, 0.15, 0.08, 0.0 };
      tones[tone_count++] = (ui_tone_spec){ 659.25, 0.0, UI_WAVE_TRIANGLE, 0.06, 0.15, 0.08, 0.0 };
      tones[tone_count++] = (ui_tone_spec){ 783.99, 0.0, UI_WAVE_TRIANGLE, 0.12, 0.15, 0.08, 0.0 };
      break;
    case DP_UI_SND_OFF:
      tones[tone_count++] = (ui_tone_spec){ 783.99, 0.0, UI_WAVE_TRIANGLE, 0.0, 0.13, 0.07, 0.0 };
      tones[tone_count++] = (ui_tone_spec){ 523.25, 0.0, UI_WAVE_TRIANGLE, 0.06, 0.13, 0.07, 0.0 };
      break;
    case DP_UI_SND_UNLOCK:
      tones[tone_count++] = (ui_tone_spec){ 987.77, 0.0, UI_WAVE_TRIANGLE, 0.0, 0.10, 0.075, 0.0 };
      tones[tone_count++] = (ui_tone_spec){ 1318.51, 0.0, UI_WAVE_TRIANGLE, 0.075, 0.22, 0.085, 0.0 };
      tones[tone_count++] = (ui_tone_spec){ 2637.02, 0.0, UI_WAVE_SINE, 0.075, 0.14, 0.022, 0.0 };
      break;
    default:
      tones[tone_count++] = (ui_tone_spec){ 659.25, 0.0, UI_WAVE_TRIANGLE, 0.0, 0.11, 0.09, 0.0 };
      break;
  }

  double total_s = 0.0;
  for (int k = 0; k < tone_count; k++) {
    double end_s = tones[k].start_s + tones[k].dur_s;
    if (end_s > total_s) total_s = end_s;
  }

  int count = (int)(sample_rate * total_s + 0.5);
  if (count > max_frames) count = max_frames;
  if (count <= 0) return 0;

  memset(out_l, 0, (size_t)count * sizeof(float));
  for (int k = 0; k < tone_count; k++) {
    mix_ui_tone(out_l, count, sample_rate, &tones[k]);
  }

  /* Soft -20 dB (0.10) / 4:1 envelope limiter for consistent headroom across overlapping chimes. */
  const double thresh = 0.10;
  const double atk_c = exp(-1.0 / (sample_rate * 0.0005));
  const double rel_c = exp(-1.0 / (sample_rate * 0.025));
  double env = 0.0;
  for (int i = 0; i < count; i++) {
    double x = (double)out_l[i];
    double ax = fabs(x);
    env = (ax > env) ? (atk_c * env + (1.0 - atk_c) * ax) : (rel_c * env + (1.0 - rel_c) * ax);
    double g = (env > thresh) ? pow(env / thresh, -0.75) : 1.0;
    float s = (float)(x * g);
    if (s > 0.95f) s = 0.95f;
    if (s < -0.95f) s = -0.95f;
    out_l[i] = s;
    out_r[i] = s;
  }
  return count;
}

/* --- Settings Dolphin Shape Morph & Colour Flow (the site's first launcher) ----------------- */

#define DP_MM_MOVE_MS DP_TOK_MS_MARK_MORPH
#define DP_MM_FADE_OUT_MS DP_TOK_MS_MARK_CALM_OUT
#define DP_MM_FADE_IN_MS DP_TOK_MS_MARK_CALM_IN
#define DP_MM_COLOUR_MS DP_TOK_MS_MARK_COLOUR_FLOW
#define DP_MM_PI 3.14159265358979323846

typedef struct mm_look {
  float body[DP_MM_BODY_N * 2];
  float belly[DP_MM_BELLY_N * 2];
  float soft[DP_MM_SOFT_N * 2];
  float smile[DP_MM_SMILE_N * 2];
  float eye[DP_MM_EYE_N * 2];
  float star[DP_MM_STAR_N * 2];
  float dot[3];
  float gb[4];
  float gw[4];
  float gs[4];
  float soft_w;
  float smile_w;
  float eye_w;
  float star_o;
  float props[3];
} mm_look;

typedef struct mm_holds {
  float belly_ox[DP_MM_BELLY_N * DP_MM_NEAR];
  float belly_oy[DP_MM_BELLY_N * DP_MM_NEAR];
  float soft_ox[DP_MM_SOFT_N * DP_MM_NEAR];
  float soft_oy[DP_MM_SOFT_N * DP_MM_NEAR];
  float smile_ox[DP_MM_SMILE_N * DP_MM_NEAR];
  float smile_oy[DP_MM_SMILE_N * DP_MM_NEAR];
  float eye_ox[DP_MM_EYE_N * DP_MM_NEAR];
  float eye_oy[DP_MM_EYE_N * DP_MM_NEAR];
  float dot_ox[DP_MM_NEAR];
  float dot_oy[DP_MM_NEAR];
} mm_holds;

typedef struct mm_turn {
  float a_len[DP_MM_BODY_N];
  float a_ang[DP_MM_BODY_N];
  float a_cx, a_cy;
  float b_len[DP_MM_BODY_N];
  float b_ang[DP_MM_BODY_N];
  float b_cx, b_cy;
  float by[DP_MM_BODY_N];
  float rot[DP_MM_BODY_N];
  float grow[DP_MM_BODY_N];
  mm_holds ha;
  mm_holds hb;
} mm_turn;

struct dp_mark_morph {
  dp_logo_pose target_pose;
  dp_logo_colour target_colour;
  dp_theme_mode target_mode;
  mm_look now;
  mm_look from;
  mm_look to;
  mm_turn turn;
  int pose_mode; /* 0 = idle, 1 = 760ms morph, 2 = 150ms calm fade-out, 3 = 140ms calm fade-in */
  uint32_t pose_ms;
  float calm_alpha;
  float calm_from;
  mark_palette pal_now;
  mark_palette pal_from;
  mark_palette pal_to;
  int col_anim;
  uint32_t col_ms;
  /* Reusable heap scratch buffers for 4x4 rasterization (zero large stack frames) */
  uint32_t *scratch;
  uint8_t *cov_buf;
  uint8_t *body_mask;
  int scratch_side;
  int scratch_valid;
  uint64_t canvas_key; /* the graphics card's name for the picture, and how often it was drawn anew (canvas.h) */
  uint32_t canvas_gen;
  dp_logo_pose cached_pose;
  dp_logo_colour cached_colour;
  dp_theme_mode cached_mode;
  float ac[DP_MM_BODY_N];
  float as[DP_MM_BODY_N];
  float bc[DP_MM_BODY_N];
  float bs[DP_MM_BODY_N];
  float fluke_pts[DP_MM_FLUKE_N * 2];
};

static void mm_unpack_pts(float *dst, const int16_t *src, int n2) {
  for (int i = 0; i < n2; i++) dst[i] = (float)src[i] * 0.1f;
}

static void mm_pose_to_look(dp_logo_pose pose, mm_look *out) {
  int pi = (pose == DP_LOGO_POSE_JUMP) ? 1 : ((pose == DP_LOGO_POSE_SLEEP) ? 2 : 0);
  const dp_mm_pose_raw *p = &DP_MM_POSES[pi];
  mm_unpack_pts(out->body, p->body, DP_MM_BODY_N * 2);
  mm_unpack_pts(out->belly, p->belly, DP_MM_BELLY_N * 2);
  mm_unpack_pts(out->soft, p->soft, DP_MM_SOFT_N * 2);
  mm_unpack_pts(out->smile, p->smile, DP_MM_SMILE_N * 2);
  mm_unpack_pts(out->eye, p->eye, DP_MM_EYE_N * 2);
  mm_unpack_pts(out->star, p->star, DP_MM_STAR_N * 2);
  memcpy(out->dot, p->dot, sizeof out->dot);
  memcpy(out->gb, p->gb, sizeof out->gb);
  memcpy(out->gw, p->gw, sizeof out->gw);
  memcpy(out->gs, p->gs, sizeof out->gs);
  out->soft_w = p->soft_w;
  out->smile_w = p->smile_w;
  out->eye_w = p->eye_w;
  out->star_o = p->star_o;
  out->props[0] = (pi == 0) ? 1.0f : 0.0f;
  out->props[1] = (pi == 1) ? 1.0f : 0.0f;
  out->props[2] = (pi == 2) ? 1.0f : 0.0f;
}

static void mm_edges(const float *p, float *len, float *ang, float *out_cx, float *out_cy) {
  double cx = 0.0, cy = 0.0;
  for (int i = 0; i < DP_MM_BODY_N; i++) {
    int j = (i + 1) % DP_MM_BODY_N;
    double dx = (double)p[2 * j] - (double)p[2 * i];
    double dy = (double)p[2 * j + 1] - (double)p[2 * i + 1];
    len[i] = (float)hypot(dx, dy);
    ang[i] = (float)atan2(dy, dx);
    cx += (double)p[2 * i] / (double)DP_MM_BODY_N;
    cy += (double)p[2 * i + 1] / (double)DP_MM_BODY_N;
  }
  *out_cx = (float)cx;
  *out_cy = (float)cy;
}

static void mm_hold_part(
  const float *pts,
  int m,
  const float *body,
  const uint16_t *idx,
  float *ox,
  float *oy
) {
  for (int p = 0; p < m; p++) {
    float px = pts[2 * p];
    float py = pts[2 * p + 1];
    int base = p * DP_MM_NEAR;
    for (int q = 0; q < DP_MM_NEAR; q++) {
      int v = (int)idx[base + q];
      ox[base + q] = px - body[2 * v];
      oy[base + q] = py - body[2 * v + 1];
    }
  }
}

static void mm_holds_build(const mm_look *s, mm_holds *h) {
  mm_hold_part(s->belly, DP_MM_BELLY_N, s->body, DP_MM_TIE_BELLY_IDX, h->belly_ox, h->belly_oy);
  mm_hold_part(s->soft, DP_MM_SOFT_N, s->body, DP_MM_TIE_SOFT_IDX, h->soft_ox, h->soft_oy);
  mm_hold_part(s->smile, DP_MM_SMILE_N, s->body, DP_MM_TIE_SMILE_IDX, h->smile_ox, h->smile_oy);
  mm_hold_part(s->eye, DP_MM_EYE_N, s->body, DP_MM_TIE_EYE_IDX, h->eye_ox, h->eye_oy);
  mm_hold_part(s->dot, 1, s->body, DP_MM_TIE_DOT_IDX, h->dot_ox, h->dot_oy);
}

static void mm_turn_build(const mm_look *a, const mm_look *b, mm_turn *t) {
  mm_edges(a->body, t->a_len, t->a_ang, &t->a_cx, &t->a_cy);
  mm_edges(b->body, t->b_len, t->b_ang, &t->b_cx, &t->b_cy);
  double sin_s = 0.0, cos_s = 0.0;
  for (int i = 0; i < DP_MM_BODY_N; i++) {
    double w = (double)t->a_len[i] + (double)t->b_len[i];
    double da = (double)t->b_ang[i] - (double)t->a_ang[i];
    sin_s += w * sin(da);
    cos_s += w * cos(da);
  }
  double whole = atan2(sin_s, cos_s);
  for (int i = 0; i < DP_MM_BODY_N; i++) {
    double rest = (double)t->b_ang[i] - (double)t->a_ang[i] - whole;
    t->by[i] = (float)(whole + rest - 2.0 * DP_MM_PI * floor(rest / (2.0 * DP_MM_PI) + 0.5));
  }
  for (int i = 0; i < DP_MM_BODY_N; i++) {
    double turned = 0.0, la = 0.0, lb = 0.0;
    for (int d = -4; d <= 3; d++) {
      int j = (i + d + DP_MM_BODY_N) % DP_MM_BODY_N;
      turned += ((double)t->a_len[j] + (double)t->b_len[j]) * (double)t->by[j];
      la += (double)t->a_len[j];
      lb += (double)t->b_len[j];
    }
    t->rot[i] = (la + lb > 1e-9) ? (float)(turned / (la + lb)) : 0.0f;
    t->grow[i] = (la > 1e-9) ? (float)(lb / la) : 1.0f;
  }
  mm_holds_build(a, &t->ha);
  mm_holds_build(b, &t->hb);
}

static float mm_step(float x, float from, float to) {
  float t = (x - from) / (to - from);
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;
  return t * t * (3.0f - 2.0f * t);
}

static void mm_ride_part(
  const float *body,
  const uint16_t *idx,
  const uint16_t *w_u16,
  const float *ha_ox,
  const float *ha_oy,
  const float *hb_ox,
  const float *hb_oy,
  const float *ac,
  const float *as,
  const float *bc,
  const float *bs,
  int m,
  float e,
  float *out
) {
  float inv_e = 1.0f - e;
  for (int p = 0; p < m; p++) {
    float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f, wsum = 0.0f;
    int base = p * DP_MM_NEAR;
    for (int q = 0; q < DP_MM_NEAR; q++) {
      int v = (int)idx[base + q];
      float w = (float)w_u16[base + q];
      float bvx = body[2 * v];
      float bvy = body[2 * v + 1];
      ax += w * (bvx + ha_ox[base + q] * ac[v] - ha_oy[base + q] * as[v]);
      ay += w * (bvy + ha_ox[base + q] * as[v] + ha_oy[base + q] * ac[v]);
      bx += w * (bvx + hb_ox[base + q] * bc[v] - hb_oy[base + q] * bs[v]);
      by += w * (bvy + hb_ox[base + q] * bs[v] + hb_oy[base + q] * bc[v]);
      wsum += w;
    }
    float inv_w = (wsum > 1e-6f) ? (1.0f / wsum) : 0.0f;
    out[2 * p] = (inv_e * ax + e * bx) * inv_w;
    out[2 * p + 1] = (inv_e * ay + e * by) * inv_w;
  }
}

static void mm_mix(dp_mark_morph *m, float e) {
  const mm_look *a = &m->from;
  const mm_look *b = &m->to;
  const mm_turn *t = &m->turn;
  mm_look *out = &m->now;

  /* Edge-angle body bend (the site's first launcher bent()) */
  double x = 0.0, y = 0.0;
  for (int i = 0; i < DP_MM_BODY_N; i++) {
    out->body[2 * i] = (float)x;
    out->body[2 * i + 1] = (float)y;
    double length = (double)t->a_len[i] + ((double)t->b_len[i] - (double)t->a_len[i]) * (double)e;
    double angle = (double)t->a_ang[i] + (double)t->by[i] * (double)e;
    x += length * cos(angle);
    y += length * sin(angle);
  }
  double cx = 0.0, cy = 0.0;
  for (int i = 0; i < DP_MM_BODY_N; i++) {
    out->body[2 * i] -= (float)((x * (double)i) / (double)DP_MM_BODY_N);
    out->body[2 * i + 1] -= (float)((y * (double)i) / (double)DP_MM_BODY_N);
    cx += (double)out->body[2 * i] / (double)DP_MM_BODY_N;
    cy += (double)out->body[2 * i + 1] / (double)DP_MM_BODY_N;
  }
  float mx = (float)((double)t->a_cx + ((double)t->b_cx - (double)t->a_cx) * (double)e - cx);
  float my = (float)((double)t->a_cy + ((double)t->b_cy - (double)t->a_cy) * (double)e - cy);
  for (int i = 0; i < DP_MM_BODY_N; i++) {
    out->body[2 * i] += mx;
    out->body[2 * i + 1] += my;
  }

  /* Local turn and stretch per outline vertex */
  for (int i = 0; i < DP_MM_BODY_N; i++) {
    double g = (double)t->grow[i];
    double sz = 1.0 + (g - 1.0) * (double)e;
    double ra = (double)t->rot[i] * (double)e;
    double rb = (double)t->rot[i] * ((double)e - 1.0);
    double sb = (g > 1e-6) ? (sz / g) : sz;
    m->ac[i] = (float)(sz * cos(ra));
    m->as[i] = (float)(sz * sin(ra));
    m->bc[i] = (float)(sb * cos(rb));
    m->bs[i] = (float)(sb * sin(rb));
  }

  /* Inner parts ride the bent outline */
  mm_ride_part(out->body, DP_MM_TIE_BELLY_IDX, DP_MM_TIE_BELLY_W,
               t->ha.belly_ox, t->ha.belly_oy, t->hb.belly_ox, t->hb.belly_oy,
               m->ac, m->as, m->bc, m->bs, DP_MM_BELLY_N, e, out->belly);
  mm_ride_part(out->body, DP_MM_TIE_SOFT_IDX, DP_MM_TIE_SOFT_W,
               t->ha.soft_ox, t->ha.soft_oy, t->hb.soft_ox, t->hb.soft_oy,
               m->ac, m->as, m->bc, m->bs, DP_MM_SOFT_N, e, out->soft);
  mm_ride_part(out->body, DP_MM_TIE_SMILE_IDX, DP_MM_TIE_SMILE_W,
               t->ha.smile_ox, t->ha.smile_oy, t->hb.smile_ox, t->hb.smile_oy,
               m->ac, m->as, m->bc, m->bs, DP_MM_SMILE_N, e, out->smile);
  mm_ride_part(out->body, DP_MM_TIE_EYE_IDX, DP_MM_TIE_EYE_W,
               t->ha.eye_ox, t->ha.eye_oy, t->hb.eye_ox, t->hb.eye_oy,
               m->ac, m->as, m->bc, m->bs, DP_MM_EYE_N, e, out->eye);
  float dot_xy[2];
  mm_ride_part(out->body, DP_MM_TIE_DOT_IDX, DP_MM_TIE_DOT_W,
               t->ha.dot_ox, t->ha.dot_oy, t->hb.dot_ox, t->hb.dot_oy,
               m->ac, m->as, m->bc, m->bs, 1, e, dot_xy);
  out->dot[0] = dot_xy[0];
  out->dot[1] = dot_xy[1];
  out->dot[2] = a->dot[2] + (b->dot[2] - a->dot[2]) * e;

  for (int i = 0; i < DP_MM_STAR_N * 2; i++) out->star[i] = a->star[i] + (b->star[i] - a->star[i]) * e;
  for (int i = 0; i < 4; i++) {
    out->gb[i] = a->gb[i] + (b->gb[i] - a->gb[i]) * e;
    out->gw[i] = a->gw[i] + (b->gw[i] - a->gw[i]) * e;
    out->gs[i] = a->gs[i] + (b->gs[i] - a->gs[i]) * e;
  }
  out->soft_w = a->soft_w + (b->soft_w - a->soft_w) * e;
  out->smile_w = a->smile_w + (b->smile_w - a->smile_w) * e;
  out->eye_w = a->eye_w + (b->eye_w - a->eye_w) * e;
  out->star_o = a->star_o + (b->star_o - a->star_o) * e;

  for (int k = 0; k < 3; k++) {
    if (b->props[k] >= a->props[k]) {
      float f = mm_step(e, (k == 2) ? 0.7f : 0.55f, 1.0f);
      out->props[k] = a->props[k] + (b->props[k] - a->props[k]) * f;
    } else {
      float f = mm_step(e, 0.0f, 0.4f);
      out->props[k] = a->props[k] + (b->props[k] - a->props[k]) * f;
    }
  }
}

static void mm_lerp_palette(const mark_palette *a, const mark_palette *b, float t, mark_palette *out) {
  out->b1 = lerp_rgba(a->b1, b->b1, t);
  out->b2 = lerp_rgba(a->b2, b->b2, t);
  out->b3 = lerp_rgba(a->b3, b->b3, t);
  out->w1 = lerp_rgba(a->w1, b->w1, t);
  out->w2 = lerp_rgba(a->w2, b->w2, t);
  out->line = lerp_rgba(a->line, b->line, t);
  out->eye = lerp_rgba(a->eye, b->eye, t);
  out->s1 = lerp_rgba(a->s1, b->s1, t);
  out->s2 = lerp_rgba(a->s2, b->s2, t);
  out->s3 = lerp_rgba(a->s3, b->s3, t);
}

dp_mark_morph *dp_mark_morph_create(dp_logo_pose pose, dp_logo_colour colour, dp_theme_mode mode) {
  dp_mark_morph *m = (dp_mark_morph *)calloc(1u, sizeof *m);
  if (!m) return NULL;
  m->target_pose = pose;
  m->target_colour = colour;
  m->target_mode = mode;
  mm_pose_to_look(pose, &m->now);
  m->from = m->now;
  m->to = m->now;
  m->pose_mode = 0;
  m->pose_ms = 0u;
  m->calm_alpha = 1.0f;
  m->calm_from = 1.0f;
  get_mark_palette(colour, mode, &m->pal_now);
  m->pal_from = m->pal_now;
  m->pal_to = m->pal_now;
  m->col_anim = 0;
  m->col_ms = 0u;
  return m;
}

void dp_mark_morph_destroy(dp_mark_morph *m) {
  if (!m) return;
  free(m->scratch);
  free(m->cov_buf);
  free(m->body_mask);
  free(m);
}

void dp_mark_morph_set(
  dp_mark_morph *m,
  dp_logo_pose pose,
  dp_logo_colour colour,
  dp_theme_mode mode,
  dp_motion_pref motion
) {
  if (!m) return;
  if (pose != m->target_pose) {
    m->target_pose = pose;
    m->scratch_valid = 0;
    mm_pose_to_look(pose, &m->to);
    if (motion == DP_MOTION_CALM) {
      m->calm_from = (m->pose_mode == 2 || m->pose_mode == 3) ? m->calm_alpha : 1.0f;
      m->pose_mode = 2;
      m->pose_ms = 0u;
    } else {
      m->from = m->now;
      mm_turn_build(&m->from, &m->to, &m->turn);
      m->pose_mode = 1;
      m->pose_ms = 0u;
      m->calm_alpha = 1.0f;
      m->calm_from = 1.0f;
    }
  }
  if (colour != m->target_colour || mode != m->target_mode) {
    m->target_colour = colour;
    m->target_mode = mode;
    m->scratch_valid = 0;
    get_mark_palette(colour, mode, &m->pal_to);
    if (motion == DP_MOTION_CALM) {
      m->pal_now = m->pal_to;
      m->col_anim = 0;
      m->col_ms = 0u;
    } else {
      m->pal_from = m->pal_now;
      m->col_anim = 1;
      m->col_ms = 0u;
    }
  }
}

void dp_mark_morph_tick(dp_mark_morph *m, uint32_t dt_ms) {
  if (!m || dt_ms == 0u) return;
  if (dt_ms > 100u) dt_ms = 100u;

  if (m->pose_mode == 1) {
    m->pose_ms += dt_ms;
    m->scratch_valid = 0;
    if (m->pose_ms >= DP_MM_MOVE_MS) {
      m->now = m->to;
      m->pose_mode = 0;
      m->pose_ms = DP_MM_MOVE_MS;
    } else {
      double t = (double)m->pose_ms / (double)DP_MM_MOVE_MS;
      double e = t * t * t * (t * (6.0 * t - 15.0) + 10.0);
      mm_mix(m, (float)e);
    }
  } else if (m->pose_mode == 2) {
    m->pose_ms += dt_ms;
    if (m->pose_ms >= DP_MM_FADE_OUT_MS) {
      uint32_t rem = m->pose_ms - DP_MM_FADE_OUT_MS;
      m->now = m->to;
      m->scratch_valid = 0;
      m->calm_from = 1.0f;
      if (rem >= DP_MM_FADE_IN_MS) {
        m->pose_mode = 0;
        m->pose_ms = DP_MM_FADE_IN_MS;
        m->calm_alpha = 1.0f;
      } else {
        m->pose_mode = 3;
        m->pose_ms = rem;
        double t = (double)rem / (double)DP_MM_FADE_IN_MS;
        m->calm_alpha = (float)fx_bezier(0.25, 0.1, 0.25, 1.0, t);
      }
    } else {
      double t = (double)m->pose_ms / (double)DP_MM_FADE_OUT_MS;
      m->calm_alpha = m->calm_from * (float)(1.0 - fx_bezier(0.25, 0.1, 0.25, 1.0, t));
    }
  } else if (m->pose_mode == 3) {
    m->pose_ms += dt_ms;
    if (m->pose_ms >= DP_MM_FADE_IN_MS) {
      m->pose_mode = 0;
      m->pose_ms = DP_MM_FADE_IN_MS;
      m->calm_alpha = 1.0f;
    } else {
      double t = (double)m->pose_ms / (double)DP_MM_FADE_IN_MS;
      m->calm_alpha = (float)fx_bezier(0.25, 0.1, 0.25, 1.0, t);
    }
  }

  if (m->col_anim) {
    m->col_ms += dt_ms;
    m->scratch_valid = 0;
    if (m->col_ms >= DP_MM_COLOUR_MS) {
      m->pal_now = m->pal_to;
      m->col_anim = 0;
      m->col_ms = DP_MM_COLOUR_MS;
    } else {
      double t = (double)m->col_ms / (double)DP_MM_COLOUR_MS;
      float e = (float)fx_bezier(0.25, 0.1, 0.25, 1.0, t);
      mm_lerp_palette(&m->pal_from, &m->pal_to, e, &m->pal_now);
    }
  }
}

int dp_mark_morph_active(const dp_mark_morph *m) {
  if (!m) return 0;
  return (m->pose_mode != 0 || m->col_anim != 0) ? 1 : 0;
}

/* Premultiplied-alpha Porter-Duff SRC_OVER into scratch canvas */
static inline uint32_t mm_over_premul(uint32_t dst, uint32_t rgb, uint8_t sa) {
  if (sa == 0u) return dst;
  uint32_t sr = rgb & 0xFFu;
  uint32_t sg = (rgb >> 8) & 0xFFu;
  uint32_t sb = (rgb >> 16) & 0xFFu;
  if (sa == 255u) return (0xFFu << 24) | (sb << 16) | (sg << 8) | sr;
  uint32_t dr = dst & 0xFFu;
  uint32_t dg = (dst >> 8) & 0xFFu;
  uint32_t db = (dst >> 16) & 0xFFu;
  uint32_t da = (dst >> 24) & 0xFFu;
  uint32_t inv = 255u - (uint32_t)sa;
  uint32_t or_ = (sr * sa + dr * inv + 127u) / 255u;
  uint32_t og = (sg * sa + dg * inv + 127u) / 255u;
  uint32_t ob = (sb * sa + db * inv + 127u) / 255u;
  uint32_t oa = (uint32_t)sa + (da * inv + 127u) / 255u;
  if (or_ > 255u) or_ = 255u;
  if (og > 255u) og = 255u;
  if (ob > 255u) ob = 255u;
  if (oa > 255u) oa = 255u;
  return (oa << 24) | (ob << 16) | (og << 8) | or_;
}

static inline uint32_t mm_eval_grad(
  float ux,
  float uy,
  const float g[4],
  uint32_t c0,
  uint32_t c1,
  uint32_t c2,
  int mode /* 0 = solid c0, 2 = 2-stop c0..c2, 3 = 3-stop c0..c1..c2 */
) {
  if (mode == 0) return c0;
  float dx = g[2] - g[0];
  float dy = g[3] - g[1];
  float d2 = dx * dx + dy * dy;
  float t = (d2 > 1e-6f) ? (((ux - g[0]) * dx + (uy - g[1]) * dy) / d2) : 0.0f;
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;
  return (mode == 3) ? grad3(c0, c1, c2, t) : lerp_rgba(c0, c2, t);
}

/* Fast 4x4 supersampled scanline polygon fill into premultiplied scratch canvas */
static void mm_fill_poly(
  uint32_t *scratch,
  uint8_t *row_cov,
  int size,
  const float *pts,
  int n,
  const float g[4],
  uint32_t c0,
  uint32_t c1,
  uint32_t c2,
  int grad_mode,
  float opacity
) {
  if (n < 3 || opacity <= 0.001f) return;
  float scale = (float)size * 0.001f;
  float inv_scale = 1000.0f / (float)size;
  float fy0 = 1e9f, fy1 = -1e9f;
  for (int i = 0; i < n; i++) {
    float py = pts[2 * i + 1] * scale;
    if (py < fy0) fy0 = py;
    if (py > fy1) fy1 = py;
  }
  int y0 = (int)floorf(fy0); if (y0 < 0) y0 = 0;
  int y1 = (int)ceilf(fy1); if (y1 >= size) y1 = size - 1;
  if (y0 > y1) return;

  float xs[128];
  for (int py = y0; py <= y1; py++) {
    memset(row_cov, 0, (size_t)size);
    for (int sy = 0; sy < 4; sy++) {
      float y = (float)py + ((float)sy + 0.5f) * 0.25f;
      int nx = 0;
      for (int i = 0, j = n - 1; i < n; j = i++) {
        float yj = pts[2 * j + 1] * scale;
        float yi = pts[2 * i + 1] * scale;
        if ((yi <= y && yj > y) || (yj <= y && yi > y)) {
          float xi = pts[2 * i] * scale;
          float xj = pts[2 * j] * scale;
          float ix = xi + (y - yi) * (xj - xi) / (yj - yi);
          if (nx < 128) xs[nx++] = ix;
        }
      }
      for (int i = 1; i < nx; i++) {
        float key = xs[i];
        int k = i - 1;
        while (k >= 0 && xs[k] > key) {
          xs[k + 1] = xs[k];
          k--;
        }
        xs[k + 1] = key;
      }
      for (int k = 0; k + 1 < nx; k += 2) {
        float xa = xs[k];
        float xb = xs[k + 1];
        int px0 = (int)floorf(xa); if (px0 < 0) px0 = 0;
        int px1 = (int)ceilf(xb); if (px1 >= size) px1 = size - 1;
        for (int px = px0; px <= px1; px++) {
          uint8_t hits = 0u;
          float base = (float)px;
          if (base + 0.125f >= xa && base + 0.125f < xb) hits++;
          if (base + 0.375f >= xa && base + 0.375f < xb) hits++;
          if (base + 0.625f >= xa && base + 0.625f < xb) hits++;
          if (base + 0.875f >= xa && base + 0.875f < xb) hits++;
          row_cov[px] = (uint8_t)(row_cov[px] + hits);
        }
      }
    }
    uint32_t *dst_row = scratch + (size_t)py * (size_t)size;
    float uy = ((float)py + 0.5f) * inv_scale;
    for (int px = 0; px < size; px++) {
      if (!row_cov[px]) continue;
      int cov_i = (int)((float)row_cov[px] * (255.0f / 16.0f) * opacity + 0.5f);
      if (cov_i <= 0) continue;
      if (cov_i > 255) cov_i = 255;
      float ux = ((float)px + 0.5f) * inv_scale;
      uint32_t rgb = mm_eval_grad(ux, uy, g, c0, c1, c2, grad_mode);
      dst_row[px] = mm_over_premul(dst_row[px], rgb, (uint8_t)cov_i);
    }
  }
}

/* Joint-artifact-free anti-aliased round-cap polyline stroke into premultiplied scratch canvas */
static void mm_stroke_polyline(
  uint32_t *scratch,
  uint8_t *cov_buf,
  const uint8_t *clip_mask,
  int size,
  const float *pts,
  int n,
  int closed,
  float stroke_w_units,
  const float g[4],
  uint32_t c0,
  uint32_t c1,
  uint32_t c2,
  int grad_mode,
  float opacity
) {
  if (n < 2 || stroke_w_units <= 0.01f || opacity <= 0.001f) return;
  float scale = (float)size * 0.001f;
  float inv_scale = 1000.0f / (float)size;
  float r = 0.5f * stroke_w_units * scale;
  if (r < 0.35f) r = 0.35f;

  int bminx = size, bminy = size, bmaxx = -1, bmaxy = -1;
  for (int i = 0; i < n; i++) {
    float px = pts[2 * i] * scale;
    float py = pts[2 * i + 1] * scale;
    int x0 = (int)floorf(px - r - 1.5f);
    int y0 = (int)floorf(py - r - 1.5f);
    int x1 = (int)ceilf(px + r + 1.5f);
    int y1 = (int)ceilf(py + r + 1.5f);
    if (x0 < bminx) bminx = x0;
    if (y0 < bminy) bminy = y0;
    if (x1 > bmaxx) bmaxx = x1;
    if (y1 > bmaxy) bmaxy = y1;
  }
  if (bminx < 0) bminx = 0;
  if (bminy < 0) bminy = 0;
  if (bmaxx >= size) bmaxx = size - 1;
  if (bmaxy >= size) bmaxy = size - 1;
  if (bminx > bmaxx || bminy > bmaxy) return;

  for (int y = bminy; y <= bmaxy; y++) {
    memset(cov_buf + (size_t)y * (size_t)size + (size_t)bminx, 0, (size_t)(bmaxx - bminx + 1));
  }

  int segs = closed ? n : (n - 1);
  for (int i = 0; i < segs; i++) {
    int j = (i + 1) % n;
    float ax = pts[2 * i] * scale;
    float ay = pts[2 * i + 1] * scale;
    float bx = pts[2 * j] * scale;
    float by = pts[2 * j + 1] * scale;
    int x0 = (int)floorf((ax < bx ? ax : bx) - r - 1.5f); if (x0 < bminx) x0 = bminx;
    int y0 = (int)floorf((ay < by ? ay : by) - r - 1.5f); if (y0 < bminy) y0 = bminy;
    int x1 = (int)ceilf((ax > bx ? ax : bx) + r + 1.5f); if (x1 > bmaxx) x1 = bmaxx;
    int y1 = (int)ceilf((ay > by ? ay : by) + r + 1.5f); if (y1 > bmaxy) y1 = bmaxy;
    float abx = bx - ax, aby = by - ay;
    float ab2 = abx * abx + aby * aby;
    for (int y = y0; y <= y1; y++) {
      uint8_t *crow = cov_buf + (size_t)y * (size_t)size;
      float py = (float)y + 0.5f;
      for (int x = x0; x <= x1; x++) {
        float apx = ((float)x + 0.5f) - ax;
        float apy = py - ay;
        float t = (ab2 > 1e-6f) ? ((apx * abx + apy * aby) / ab2) : 0.0f;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        float dx = apx - abx * t;
        float dy = apy - aby * t;
        float d = sqrtf(dx * dx + dy * dy);
        uint8_t c = 0u;
        if (d <= r - 0.5f) c = 255u;
        else if (d < r + 0.5f) c = (uint8_t)((r + 0.5f - d) * 255.0f + 0.5f);
        if (c > crow[x]) crow[x] = c;
      }
    }
  }

  for (int y = bminy; y <= bmaxy; y++) {
    uint8_t *crow = cov_buf + (size_t)y * (size_t)size;
    const uint8_t *mrow = clip_mask ? (clip_mask + (size_t)y * (size_t)size) : NULL;
    uint32_t *drow = scratch + (size_t)y * (size_t)size;
    float uy = ((float)y + 0.5f) * inv_scale;
    for (int x = bminx; x <= bmaxx; x++) {
      if (!crow[x]) continue;
      float cf = (float)crow[x] * opacity;
      if (mrow) cf *= (float)mrow[x] * (1.0f / 255.0f);
      int ci = (int)(cf + 0.5f);
      if (ci <= 0) continue;
      if (ci > 255) ci = 255;
      float ux = ((float)x + 0.5f) * inv_scale;
      uint32_t rgb = mm_eval_grad(ux, uy, g, c0, c1, c2, grad_mode);
      drow[x] = mm_over_premul(drow[x], rgb, (uint8_t)ci);
    }
  }
}

static void mm_fill_circle(
  uint32_t *scratch,
  int size,
  float cx_u,
  float cy_u,
  float r_u,
  const float g[4],
  uint32_t c0,
  uint32_t c1,
  uint32_t c2,
  int grad_mode,
  float opacity
) {
  if (r_u <= 0.01f || opacity <= 0.001f) return;
  float scale = (float)size * 0.001f;
  float inv_scale = 1000.0f / (float)size;
  float cx = cx_u * scale;
  float cy = cy_u * scale;
  float r = r_u * scale;
  int x0 = (int)floorf(cx - r - 1.5f); if (x0 < 0) x0 = 0;
  int y0 = (int)floorf(cy - r - 1.5f); if (y0 < 0) y0 = 0;
  int x1 = (int)ceilf(cx + r + 1.5f); if (x1 >= size) x1 = size - 1;
  int y1 = (int)ceilf(cy + r + 1.5f); if (y1 >= size) y1 = size - 1;
  for (int y = y0; y <= y1; y++) {
    uint32_t *drow = scratch + (size_t)y * (size_t)size;
    float dy = ((float)y + 0.5f) - cy;
    float uy = ((float)y + 0.5f) * inv_scale;
    for (int x = x0; x <= x1; x++) {
      float dx = ((float)x + 0.5f) - cx;
      float d = sqrtf(dx * dx + dy * dy);
      if (d >= r + 0.5f) continue;
      float cf = (d <= r - 0.5f) ? 255.0f : ((r + 0.5f - d) * 255.0f);
      int ci = (int)(cf * opacity + 0.5f);
      if (ci <= 0) continue;
      if (ci > 255) ci = 255;
      float ux = ((float)x + 0.5f) * inv_scale;
      uint32_t rgb = mm_eval_grad(ux, uy, g, c0, c1, c2, grad_mode);
      drow[x] = mm_over_premul(drow[x], rgb, (uint8_t)ci);
    }
  }
}

static void mm_tessellate_star(const float star_q[DP_MM_STAR_N * 2], float out_poly[32 * 2]) {
  int out_i = 0;
  for (int q = 0; q < 4; q++) {
    float p0x = star_q[2 * (2 * q)];
    float p0y = star_q[2 * (2 * q) + 1];
    float p1x = star_q[2 * (2 * q + 1)];
    float p1y = star_q[2 * (2 * q + 1) + 1];
    float p2x = star_q[2 * (2 * q + 2)];
    float p2y = star_q[2 * (2 * q + 2) + 1];
    for (int k = 0; k < 8; k++) {
      float t = (float)k * 0.125f;
      float u = 1.0f - t;
      out_poly[2 * out_i] = u * u * p0x + 2.0f * u * t * p1x + t * t * p2x;
      out_poly[2 * out_i + 1] = u * u * p0y + 2.0f * u * t * p1y + t * t * p2y;
      out_i++;
    }
  }
}

/* Rigid similarity fit matching Sleep's body vertices around the fluke to now.body (the site's first launcher flukeAt()) */
static void mm_fluke_fit(
  const float *cur_body,
  float *out_pts,
  float out_gb[4]
) {
  const int16_t *home = DP_MM_POSES[2].body;
  double cax = 0.0, cay = 0.0, cbx = 0.0, cby = 0.0;
  for (int k = 0; k < DP_MM_FLUKE_AROUND_N; k++) {
    int i = (int)DP_MM_FLUKE_AROUND[k];
    cax += (double)home[2 * i] * 0.1;
    cay += (double)home[2 * i + 1] * 0.1;
    cbx += (double)cur_body[2 * i];
    cby += (double)cur_body[2 * i + 1];
  }
  cax /= (double)DP_MM_FLUKE_AROUND_N;
  cay /= (double)DP_MM_FLUKE_AROUND_N;
  cbx /= (double)DP_MM_FLUKE_AROUND_N;
  cby /= (double)DP_MM_FLUKE_AROUND_N;

  double sin_s = 0.0, cos_s = 0.0, na = 0.0, nb = 0.0;
  for (int k = 0; k < DP_MM_FLUKE_AROUND_N; k++) {
    int i = (int)DP_MM_FLUKE_AROUND[k];
    double ax = (double)home[2 * i] * 0.1 - cax;
    double ay = (double)home[2 * i + 1] * 0.1 - cay;
    double bx = (double)cur_body[2 * i] - cbx;
    double by = (double)cur_body[2 * i + 1] - cby;
    sin_s += ax * by - ay * bx;
    cos_s += ax * bx + ay * by;
    na += ax * ax + ay * ay;
    nb += bx * bx + by * by;
  }
  double turn = atan2(sin_s, cos_s);
  double sz = (na > 1e-9) ? sqrt(nb / na) : 1.0;
  double sc = sz * cos(turn);
  double ss = sz * sin(turn);

  for (int i = 0; i < DP_MM_FLUKE_N; i++) {
    double px = (double)DP_MM_FLUKE_PTS[2 * i] * 0.1 - cax;
    double py = (double)DP_MM_FLUKE_PTS[2 * i + 1] * 0.1 - cay;
    out_pts[2 * i] = (float)(cbx + px * sc - py * ss);
    out_pts[2 * i + 1] = (float)(cby + px * ss + py * sc);
  }
  const float *sgb = DP_MM_POSES[2].gb;
  for (int end = 0; end < 2; end++) {
    double gx = (double)sgb[2 * end] - cax;
    double gy = (double)sgb[2 * end + 1] - cay;
    out_gb[2 * end] = (float)(cbx + gx * sc - gy * ss);
    out_gb[2 * end + 1] = (float)(cby + gx * ss + gy * sc);
  }
}

static void mm_rasterize_look(
  const mm_look *s,
  const mark_palette *mp,
  int alone,
  uint32_t *scratch,
  uint8_t *cov_buf,
  uint8_t *body_mask,
  float *fluke_pts,
  int size
) {
  size_t npx = (size_t)size * (size_t)size;
  memset(scratch, 0, npx * sizeof(uint32_t));
  uint8_t *row_cov = cov_buf; /* first `size` bytes reused per scanline in mm_fill_poly */

  /* 1. Body */
  mm_fill_poly(scratch, row_cov, size, s->body, DP_MM_BODY_N, s->gb, mp->b1, mp->b2, mp->b3, 3, 1.0f);
  if (!alone && s->props[2] > 0.001f) {
    for (size_t i = 0; i < npx; i++) body_mask[i] = (uint8_t)((scratch[i] >> 24) & 0xFFu);
  }

  /* 2. Belly */
  mm_fill_poly(scratch, row_cov, size, s->belly, DP_MM_BELLY_N, s->gw, mp->w1, mp->w1, mp->w2, 2, 1.0f);

  /* 3. Flipper line (mk-line mk-soft, 0.6 opacity) */
  if (!alone) {
    mm_stroke_polyline(scratch, cov_buf, NULL, size, s->soft, DP_MM_SOFT_N, 0,
                       s->soft_w, s->gb, mp->line, 0u, 0u, 0, 0.6f);
  }

  /* 4. Sleep tail fluke overlapping belly (line clipped to body when !alone, then fill) */
  if (s->props[2] > 0.001f) {
    float fluke_gb[4];
    mm_fluke_fit(s->body, fluke_pts, fluke_gb);
    if (!alone) {
      mm_stroke_polyline(scratch, cov_buf, body_mask, size, fluke_pts, DP_MM_FLUKE_N, 0,
                         DP_MM_FLUKE_LINE_W, fluke_gb, mp->line, 0u, 0u, 0, 0.6f * s->props[2]);
    }
    mm_fill_poly(scratch, row_cov, size, fluke_pts, DP_MM_FLUKE_N, fluke_gb,
                 mp->b1, mp->b2, mp->b3, 3, s->props[2]);
  }

  /* 5. Smile */
  if (!alone) {
    mm_stroke_polyline(scratch, cov_buf, NULL, size, s->smile, DP_MM_SMILE_N, 0,
                       s->smile_w, s->gb, mp->line, 0u, 0u, 0, 1.0f);
  }

  /* 6. Eye (filled polygon + closing eyelid stroke when eye_w > 0) */
  mm_fill_poly(scratch, row_cov, size, s->eye, DP_MM_EYE_N, s->gb, mp->eye, 0u, 0u, 0, 1.0f);
  if (s->eye_w > 0.01f) {
    float ew = alone ? (s->eye_w * 1.45f) : s->eye_w;
    mm_stroke_polyline(scratch, cov_buf, NULL, size, s->eye, DP_MM_EYE_N, 1,
                       ew, s->gb, mp->eye, 0u, 0u, 0, 1.0f);
  }

  /* 7. Eye white highlight dot (omitted when alone for crisp small-size marks) */
  if (!alone && s->dot[2] > 0.01f) {
    mm_fill_circle(scratch, size, s->dot[0], s->dot[1], s->dot[2], s->gb, RGBA(255, 255, 255), 0u, 0u, 0, 1.0f);
  }

  /* 8. Main 4-point star */
  if (!alone && s->star_o > 0.001f) {
    float star_poly[32 * 2];
    mm_tessellate_star(s->star, star_poly);
    mm_fill_poly(scratch, row_cov, size, star_poly, 32, s->gs, mp->s1, mp->s2, mp->s3, 3, s->star_o);
  }

  /* 9. Pose-specific props: Leap drops, Jump waves, Sleep extra stars */
  if (!alone && s->props[0] > 0.001f) {
    for (int i = 0; i < DP_MM_LEAP_DROPS_N; i++) {
      mm_fill_circle(scratch, size, DP_MM_LEAP_DROPS[i][0], DP_MM_LEAP_DROPS[i][1], DP_MM_LEAP_DROPS[i][2],
                     DP_MM_POSES[0].gb, mp->b1, mp->b2, mp->b3, 3, s->props[0]);
    }
  }
  if (!alone && s->props[1] > 0.001f) {
    float wave[DP_MM_JUMP_WAVE_N * 2];
    for (int wi = 0; wi < 2; wi++) {
      mm_unpack_pts(wave, DP_MM_JUMP_WAVES[wi], DP_MM_JUMP_WAVE_N * 2);
      mm_stroke_polyline(scratch, cov_buf, NULL, size, wave, DP_MM_JUMP_WAVE_N, 0,
                         DP_MM_JUMP_WAVE_W, DP_MM_POSES[1].gb, mp->b1, mp->b2, mp->b3, 3, s->props[1]);
    }
  }
  if (!alone && s->props[2] > 0.001f) {
    float sq[DP_MM_STAR_N * 2];
    float sp[32 * 2];
    for (int si = 0; si < DP_MM_SLEEP_STARS_N; si++) {
      mm_unpack_pts(sq, DP_MM_SLEEP_STARS[si], DP_MM_STAR_N * 2);
      mm_tessellate_star(sq, sp);
      mm_fill_poly(scratch, row_cov, size, sp, 32, DP_MM_POSES[2].gs, mp->s1, mp->s2, mp->s3, 3, s->props[2]);
    }
  }
}

/* Composite premultiplied scratch canvas onto dst with calm_alpha */
static void mm_composite_premul(
  uint64_t canvas_key,
  uint32_t canvas_gen,
  const uint32_t *scratch,
  int size,
  float calm_alpha,
  uint32_t *dst,
  int dst_w,
  int dst_h,
  int x,
  int y
) {
  uint32_t ca = (uint32_t)(calm_alpha * 255.0f + 0.5f);
  if (ca == 0u) return;
  if (ca > 255u) ca = 255u;
  const dp_canvas_pic pic = { canvas_key, canvas_gen, DP_CANVAS_PREMUL, size, size, size, scratch, NULL };
  if (dp_canvas_pic_at(dst, dst_w, dst_h, x, y, &pic, 0, 0, size, size, 0u, (int)ca)) return;
  int sy0 = (y < 0) ? -y : 0;
  int sx0 = (x < 0) ? -x : 0;
  int sy1 = (y + size > dst_h) ? (dst_h - y) : size;
  int sx1 = (x + size > dst_w) ? (dst_w - x) : size;
  if (sy0 >= sy1 || sx0 >= sx1) return;
  int span = sx1 - sx0;
  for (int py = sy0; py < sy1; py++) {
    const uint32_t *sp = scratch + (size_t)py * (size_t)size + (size_t)sx0;
    uint32_t *dp = dst + (size_t)(y + py) * (size_t)dst_w + (size_t)(x + sx0);
    for (int i = 0; i < span; i++) {
      uint32_t p = sp[i];
      uint32_t pa = (p >> 24) & 0xFFu;
      if (!pa) continue;
      uint32_t pr = p & 0xFFu;
      uint32_t pg = (p >> 8) & 0xFFu;
      uint32_t pb = (p >> 16) & 0xFFu;
      if (ca < 255u) {
        pr = (pr * ca + 127u) / 255u;
        pg = (pg * ca + 127u) / 255u;
        pb = (pb * ca + 127u) / 255u;
        pa = (pa * ca + 127u) / 255u;
      }
      if (pa >= 255u) {
        dp[i] = RGBA(pr, pg, pb);
      } else if (pa > 0u) {
        uint32_t bg = dp[i];
        uint32_t inv = 255u - pa;
        uint32_t r = pr + ((bg & 0xFFu) * inv + 127u) / 255u;
        uint32_t g = pg + (((bg >> 8) & 0xFFu) * inv + 127u) / 255u;
        uint32_t b = pb + (((bg >> 16) & 0xFFu) * inv + 127u) / 255u;
        if (r > 255u) r = 255u;
        if (g > 255u) g = 255u;
        if (b > 255u) b = 255u;
        dp[i] = RGBA(r, g, b);
      }
    }
  }
}

#define DP_MARK_CACHE_SLOTS 8
#define DP_MARK_CACHE_MAX_SIZE 512

typedef struct mark_cache_slot {
  uint32_t *pixels;
  int size;
  int pose;
  int colour;
  int mode;
  int alone;
  uint64_t use_tick;
  uint64_t canvas_key;
} mark_cache_slot;

static mark_cache_slot s_mark_cache[DP_MARK_CACHE_SLOTS];
static uint64_t s_mark_cache_tick = 0u;

static int mm_rasterize_into(
  const mm_look *look,
  const mark_palette *mp,
  int alone,
  uint32_t *out_premul,
  int size
) {
  if (size <= 48) {
    uint8_t cov_buf[48 * 48];
    uint8_t body_mask[48 * 48];
    float fluke_pts[DP_MM_FLUKE_N * 2];
    mm_rasterize_look(look, mp, alone, out_premul, cov_buf, body_mask, fluke_pts, size);
    return 1;
  }
  size_t npx = (size_t)size * (size_t)size;
  uint8_t *cov_buf = (uint8_t *)malloc(npx);
  uint8_t *body_mask = (uint8_t *)malloc(npx);
  float *fluke_pts = (float *)malloc((size_t)(DP_MM_FLUKE_N * 2) * sizeof(float));
  if (!cov_buf || !body_mask || !fluke_pts) {
    free(cov_buf);
    free(body_mask);
    free(fluke_pts);
    return 0;
  }
  mm_rasterize_look(look, mp, alone, out_premul, cov_buf, body_mask, fluke_pts, size);
  free(cov_buf);
  free(body_mask);
  free(fluke_pts);
  return 1;
}

void dp_mark_draw(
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
) {
  static mm_look s_pose_looks[3];
  static int s_pose_looks_init = 0;
  if (!dst || dst_w <= 0 || dst_h <= 0 || size < 10 || size > 4096) return;
  if (x >= dst_w || y >= dst_h || x + size <= 0 || y + size <= 0) return;
  if (!s_pose_looks_init) {
    mm_pose_to_look(DP_LOGO_POSE_LEAP, &s_pose_looks[0]);
    mm_pose_to_look(DP_LOGO_POSE_JUMP, &s_pose_looks[1]);
    mm_pose_to_look(DP_LOGO_POSE_SLEEP, &s_pose_looks[2]);
    s_pose_looks_init = 1;
  }
  int pi = (pose == DP_LOGO_POSE_JUMP) ? 1 : ((pose == DP_LOGO_POSE_SLEEP) ? 2 : 0);
  int ci = (colour == DP_LOGO_COLOUR_SOFT) ? 1 : ((colour == DP_LOGO_COLOUR_LAGOON) ? 2 : 0);
  int mi = (mode == DP_THEME_MODE_DARK) ? 1 : 0;
  int ai = alone ? 1 : 0;

  if (size <= DP_MARK_CACHE_MAX_SIZE) {
    int victim = 0;
    for (int i = 0; i < DP_MARK_CACHE_SLOTS; i++) {
      mark_cache_slot *e = &s_mark_cache[i];
      if (e->pixels && e->size == size && e->pose == pi && e->colour == ci && e->mode == mi && e->alone == ai) {
        e->use_tick = ++s_mark_cache_tick;
        mm_composite_premul(e->canvas_key, 0u, e->pixels, size, 1.0f, dst, dst_w, dst_h, x, y);
        return;
      }
      if (!e->pixels) {
        if (s_mark_cache[victim].pixels) victim = i;
      } else if (s_mark_cache[victim].pixels && e->use_tick < s_mark_cache[victim].use_tick) {
        victim = i;
      }
    }

    size_t npx = (size_t)size * (size_t)size;
    mark_cache_slot *slot = &s_mark_cache[victim];
    uint32_t *buf = (slot->pixels && slot->size == size) ? slot->pixels
                                                         : (uint32_t *)malloc(npx * sizeof(uint32_t));
    if (buf) {
      mark_palette mp;
      get_mark_palette(colour, mode, &mp);
      if (mm_rasterize_into(&s_pose_looks[pi], &mp, ai, buf, size)) {
        if (buf != slot->pixels) {
          free(slot->pixels);
          slot->pixels = buf;
        }
        slot->size = size;
        slot->pose = pi;
        slot->colour = ci;
        slot->mode = mi;
        slot->alone = ai;
        slot->use_tick = ++s_mark_cache_tick;
        slot->canvas_key = dp_canvas_key();
        mm_composite_premul(slot->canvas_key, 0u, slot->pixels, size, 1.0f, dst, dst_w, dst_h, x, y);
        return;
      }
      if (buf != slot->pixels) free(buf);
      else slot->size = 0; /* slot pixels were overwritten during failed attempt */
    }
  }

  mark_palette mp;
  get_mark_palette(colour, mode, &mp);
  size_t npx = (size_t)size * (size_t)size;
  uint32_t *scratch = (uint32_t *)malloc(npx * sizeof(uint32_t));
  if (scratch) {
    if (mm_rasterize_into(&s_pose_looks[pi], &mp, ai, scratch, size)) {
      mm_composite_premul(dp_canvas_key(), 0u, scratch, size, 1.0f, dst, dst_w, dst_h, x, y);
    }
    free(scratch);
  }
}

void dp_mark_morph_draw(
  dp_mark_morph *m,
  uint32_t *dst,
  int dst_w,
  int dst_h,
  int x,
  int y,
  int size
) {
  if (!m || !dst || dst_w <= 0 || dst_h <= 0 || size < 10 || size > 4096) return;
  if (m->calm_alpha <= 0.001f) return;
  if (x >= dst_w || y >= dst_h || x + size <= 0 || y + size <= 0) return;

  if (m->scratch_side != size || !m->scratch || !m->cov_buf || !m->body_mask) {
    free(m->scratch);
    free(m->cov_buf);
    free(m->body_mask);
    size_t npx = (size_t)size * (size_t)size;
    m->scratch = (uint32_t *)malloc(npx * sizeof(uint32_t));
    m->cov_buf = (uint8_t *)malloc(npx);
    m->body_mask = (uint8_t *)malloc(npx);
    if (!m->scratch || !m->cov_buf || !m->body_mask) {
      free(m->scratch); m->scratch = NULL;
      free(m->cov_buf); m->cov_buf = NULL;
      free(m->body_mask); m->body_mask = NULL;
      m->scratch_side = 0;
      m->scratch_valid = 0;
      return;
    }
    m->scratch_side = size;
    m->scratch_valid = 0;
  }

  int active = dp_mark_morph_active(m);
  int need_raster = active || !m->scratch_valid ||
                    m->cached_pose != m->target_pose ||
                    m->cached_colour != m->target_colour ||
                    m->cached_mode != m->target_mode;
  if (need_raster) {
    if (!m->canvas_key) m->canvas_key = dp_canvas_key();
    m->canvas_gen++;
    mm_rasterize_look(&m->now, &m->pal_now, 0,
                      m->scratch, m->cov_buf, m->body_mask, m->fluke_pts, size);
    if (!active) {
      m->scratch_valid = 1;
      m->cached_pose = m->target_pose;
      m->cached_colour = m->target_colour;
      m->cached_mode = m->target_mode;
    } else {
      m->scratch_valid = 0;
    }
  }

  mm_composite_premul(m->canvas_key, m->canvas_gen, m->scratch, size, m->calm_alpha, dst, dst_w, dst_h, x, y);
}

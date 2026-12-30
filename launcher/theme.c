/*
 * Dreamports light and dark palettes and theme resolution for the native
 * launcher. Derived directly from src/styles/global.css with zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "theme.h"
#include "tokens.h"

#include <ctype.h>
#include <stddef.h>
#include <stdint.h>

/* Exact tokens from launcher/tokens.h (master palette for native launcher and site CSS). */
static const dp_theme_palette PALETTE_LIGHT = {
  /* page      */ DP_TOK_RGBA(DP_TOK_LIGHT_PAGE),
  /* paper     */ DP_TOK_RGBA(DP_TOK_LIGHT_PAPER),
  /* hover     */ DP_TOK_RGBA(DP_TOK_LIGHT_HOVER),
  /* line      */ DP_TOK_RGBA(DP_TOK_LIGHT_LINE),
  /* sky       */ DP_TOK_RGBA(DP_TOK_LIGHT_SKY),
  /* blue      */ DP_TOK_RGBA(DP_TOK_LIGHT_BLUE),
  /* ink       */ DP_TOK_RGBA(DP_TOK_LIGHT_INK),
  /* dim       */ DP_TOK_RGBA(DP_TOK_LIGHT_DIM_SOLID),
  /* chip      */ DP_TOK_RGBA(DP_TOK_LIGHT_CHIP),
  /* on_chip   */ DP_TOK_RGBA(DP_TOK_LIGHT_ON_CHIP),
  /* act       */ DP_TOK_RGBA(DP_TOK_LIGHT_ACT),
  /* on_act    */ DP_TOK_RGBA(DP_TOK_LIGHT_ON_ACT),
  /* card      */ DP_TOK_RGBA(DP_TOK_LIGHT_PAPER),
  /* card_dim  */ DP_TOK_RGBA(DP_TOK_LIGHT_HOVER),
  /* focus     */ DP_TOK_RGBA(DP_TOK_LIGHT_BLUE),
  /* ok        */ DP_TOK_RGBA(DP_TOK_LIGHT_OK),
  /* warn      */ DP_TOK_RGBA(DP_TOK_LIGHT_WARN),
  /* err       */ DP_TOK_RGBA(DP_TOK_LIGHT_ERR),
  /* listen_bg */ DP_TOK_RGBA(DP_TOK_LIGHT_LISTEN_BG),
  /* listen_fg */ DP_TOK_RGBA(DP_TOK_LIGHT_LISTEN_FG),
  /* faint     */ DP_TOK_RGBA(DP_TOK_LIGHT_FAINT),
  /* tint      */ DP_TOK_RGBA(DP_TOK_LIGHT_TINT),
  /* hollow    */ DP_TOK_RGBA(DP_TOK_LIGHT_HOLLOW),
  /* page_glow */ DP_TOK_RGBA(DP_TOK_LIGHT_PAGE_GLOW),
  /* mk_b1     */ DP_TOK_RGBA(DP_TOK_MK_DEEP_L_B1),
  /* mk_b2     */ DP_TOK_RGBA(DP_TOK_MK_DEEP_L_B2),
  /* mk_b3     */ DP_TOK_RGBA(DP_TOK_MK_DEEP_L_B3),
  /* glow_o    */ (float)DP_TOK_LIGHT_GLOW_O_PM / 1000.0f
};

static const dp_theme_palette PALETTE_DARK = {
  /* page      */ DP_TOK_RGBA(DP_TOK_DARK_PAGE),
  /* paper     */ DP_TOK_RGBA(DP_TOK_DARK_PAPER),
  /* hover     */ DP_TOK_RGBA(DP_TOK_DARK_HOVER),
  /* line      */ DP_TOK_RGBA(DP_TOK_DARK_LINE),
  /* sky       */ DP_TOK_RGBA(DP_TOK_DARK_SKY),
  /* blue      */ DP_TOK_RGBA(DP_TOK_DARK_BLUE),
  /* ink       */ DP_TOK_RGBA(DP_TOK_DARK_INK),
  /* dim       */ DP_TOK_RGBA(DP_TOK_DARK_DIM),
  /* chip      */ DP_TOK_RGBA(DP_TOK_DARK_CHIP),
  /* on_chip   */ DP_TOK_RGBA(DP_TOK_DARK_ON_CHIP),
  /* act       */ DP_TOK_RGBA(DP_TOK_DARK_ACT),
  /* on_act    */ DP_TOK_RGBA(DP_TOK_DARK_ON_ACT),
  /* card      */ DP_TOK_RGBA(DP_TOK_DARK_HOVER),
  /* card_dim  */ DP_TOK_RGBA(DP_TOK_DARK_PAPER),
  /* focus     */ DP_TOK_RGBA(DP_TOK_DARK_BLUE),
  /* ok        */ DP_TOK_RGBA(DP_TOK_DARK_OK),
  /* warn      */ DP_TOK_RGBA(DP_TOK_DARK_WARN),
  /* err       */ DP_TOK_RGBA(DP_TOK_DARK_ERR),
  /* listen_bg */ DP_TOK_RGBA(DP_TOK_DARK_LISTEN_BG),
  /* listen_fg */ DP_TOK_RGBA(DP_TOK_DARK_LISTEN_FG),
  /* faint     */ DP_TOK_RGBA(DP_TOK_DARK_FAINT),
  /* tint      */ DP_TOK_RGBA(DP_TOK_DARK_TINT),
  /* hollow    */ DP_TOK_RGBA(DP_TOK_DARK_HOLLOW),
  /* page_glow */ DP_TOK_RGBA(DP_TOK_DARK_PAGE_GLOW),
  /* mk_b1     */ DP_TOK_RGBA(DP_TOK_MK_DEEP_D_B1),
  /* mk_b2     */ DP_TOK_RGBA(DP_TOK_MK_DEEP_D_B2),
  /* mk_b3     */ DP_TOK_RGBA(DP_TOK_MK_DEEP_D_B3),
  /* glow_o    */ (float)DP_TOK_DARK_GLOW_O_PM / 1000.0f
};

static const dp_theme_palette PALETTE_LIGHT_HC = {
  /* page      */ DP_TOK_RGBA(DP_TOK_LIGHT_PAGE),
  /* paper     */ DP_TOK_RGBA(DP_TOK_LIGHT_PAPER),
  /* hover     */ DP_TOK_RGBA(DP_TOK_LIGHT_HOVER),
  /* line      */ DP_TOK_RGBA(DP_TOK_HC_LIGHT_LINE),
  /* sky       */ DP_TOK_RGBA(DP_TOK_LIGHT_SKY),
  /* blue      */ DP_TOK_RGBA(DP_TOK_HC_LIGHT_BLUE),
  /* ink       */ DP_TOK_RGBA(DP_TOK_LIGHT_INK),
  /* dim       */ DP_TOK_RGBA(DP_TOK_HC_LIGHT_DIM_SOLID),
  /* chip      */ DP_TOK_RGBA(DP_TOK_LIGHT_CHIP),
  /* on_chip   */ DP_TOK_RGBA(DP_TOK_LIGHT_ON_CHIP),
  /* act       */ DP_TOK_RGBA(DP_TOK_HC_LIGHT_BLUE),
  /* on_act    */ DP_TOK_RGBA(DP_TOK_LIGHT_ON_ACT),
  /* card      */ DP_TOK_RGBA(DP_TOK_LIGHT_PAPER),
  /* card_dim  */ DP_TOK_RGBA(DP_TOK_LIGHT_HOVER),
  /* focus     */ DP_TOK_RGBA(DP_TOK_HC_LIGHT_BLUE),
  /* ok        */ DP_TOK_RGBA(DP_TOK_LIGHT_OK),
  /* warn      */ DP_TOK_RGBA(DP_TOK_LIGHT_WARN),
  /* err       */ DP_TOK_RGBA(DP_TOK_LIGHT_ERR),
  /* listen_bg */ DP_TOK_RGBA(DP_TOK_LIGHT_LISTEN_BG),
  /* listen_fg */ DP_TOK_RGBA(DP_TOK_LIGHT_LISTEN_FG),
  /* faint     */ DP_TOK_RGBA(DP_TOK_HC_LIGHT_FAINT),
  /* tint      */ DP_TOK_RGBA(DP_TOK_LIGHT_TINT),
  /* hollow    */ DP_TOK_RGBA(DP_TOK_LIGHT_HOLLOW),
  /* page_glow */ DP_TOK_RGBA(DP_TOK_LIGHT_PAGE_GLOW),
  /* mk_b1     */ DP_TOK_RGBA(DP_TOK_MK_DEEP_L_B1),
  /* mk_b2     */ DP_TOK_RGBA(DP_TOK_MK_DEEP_L_B2),
  /* mk_b3     */ DP_TOK_RGBA(DP_TOK_MK_DEEP_L_B3),
  /* glow_o    */ (float)DP_TOK_LIGHT_GLOW_O_PM / 1000.0f
};

static const dp_theme_palette PALETTE_DARK_HC = {
  /* page      */ DP_TOK_RGBA(DP_TOK_DARK_PAGE),
  /* paper     */ DP_TOK_RGBA(DP_TOK_DARK_PAPER),
  /* hover     */ DP_TOK_RGBA(DP_TOK_DARK_HOVER),
  /* line      */ DP_TOK_RGBA(DP_TOK_HC_DARK_LINE),
  /* sky       */ DP_TOK_RGBA(DP_TOK_DARK_SKY),
  /* blue      */ DP_TOK_RGBA(DP_TOK_HC_DARK_BLUE),
  /* ink       */ DP_TOK_RGBA(DP_TOK_DARK_INK),
  /* dim       */ DP_TOK_RGBA(DP_TOK_HC_DARK_DIM),
  /* chip      */ DP_TOK_RGBA(DP_TOK_DARK_CHIP),
  /* on_chip   */ DP_TOK_RGBA(DP_TOK_DARK_ON_CHIP),
  /* act       */ DP_TOK_RGBA(DP_TOK_DARK_ACT),
  /* on_act    */ DP_TOK_RGBA(DP_TOK_DARK_ON_ACT),
  /* card      */ DP_TOK_RGBA(DP_TOK_DARK_HOVER),
  /* card_dim  */ DP_TOK_RGBA(DP_TOK_DARK_PAPER),
  /* focus     */ DP_TOK_RGBA(DP_TOK_HC_DARK_BLUE),
  /* ok        */ DP_TOK_RGBA(DP_TOK_DARK_OK),
  /* warn      */ DP_TOK_RGBA(DP_TOK_DARK_WARN),
  /* err       */ DP_TOK_RGBA(DP_TOK_DARK_ERR),
  /* listen_bg */ DP_TOK_RGBA(DP_TOK_DARK_LISTEN_BG),
  /* listen_fg */ DP_TOK_RGBA(DP_TOK_DARK_LISTEN_FG),
  /* faint     */ DP_TOK_RGBA(DP_TOK_HC_DARK_FAINT),
  /* tint      */ DP_TOK_RGBA(DP_TOK_DARK_TINT),
  /* hollow    */ DP_TOK_RGBA(DP_TOK_DARK_HOLLOW),
  /* page_glow */ DP_TOK_RGBA(DP_TOK_DARK_PAGE_GLOW),
  /* mk_b1     */ DP_TOK_RGBA(DP_TOK_MK_DEEP_D_B1),
  /* mk_b2     */ DP_TOK_RGBA(DP_TOK_MK_DEEP_D_B2),
  /* mk_b3     */ DP_TOK_RGBA(DP_TOK_MK_DEEP_D_B3),
  /* glow_o    */ (float)DP_TOK_DARK_GLOW_O_PM / 1000.0f
};

static dp_contrast_mode s_contrast = DP_CONTRAST_NORMAL;

static int eq_nocase(const char *a, const char *b) {
  if (!a || !b) return 0;
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    a++;
    b++;
  }
  return *a == '\0' && *b == '\0';
}

dp_theme_pref dp_theme_pref_parse(const char *s, int *out_ok) {
  if (out_ok) *out_ok = 0;
  if (!s || !s[0]) return DP_THEME_SYSTEM;
  if (eq_nocase(s, "system")) {
    if (out_ok) *out_ok = 1;
    return DP_THEME_SYSTEM;
  }
  if (eq_nocase(s, "light")) {
    if (out_ok) *out_ok = 1;
    return DP_THEME_LIGHT;
  }
  if (eq_nocase(s, "dark")) {
    if (out_ok) *out_ok = 1;
    return DP_THEME_DARK;
  }
  return DP_THEME_SYSTEM;
}

const char *dp_theme_pref_id(dp_theme_pref pref) {
  switch (pref) {
    case DP_THEME_LIGHT: return "light";
    case DP_THEME_DARK: return "dark";
    case DP_THEME_SYSTEM:
    default: return "system";
  }
}

const char *dp_theme_pref_label(dp_theme_pref pref) {
  switch (pref) {
    case DP_THEME_LIGHT: return "Light";
    case DP_THEME_DARK: return "Dark";
    case DP_THEME_SYSTEM:
    default: return "System";
  }
}

dp_theme_pref dp_theme_pref_next(dp_theme_pref pref) {
  switch (pref) {
    case DP_THEME_SYSTEM: return DP_THEME_LIGHT;
    case DP_THEME_LIGHT: return DP_THEME_DARK;
    case DP_THEME_DARK:
    default: return DP_THEME_SYSTEM;
  }
}

dp_system_theme dp_system_theme_parse(const char *s, int *out_ok) {
  if (out_ok) *out_ok = 0;
  if (!s || !s[0]) return DP_SYSTEM_THEME_UNKNOWN;
  if (eq_nocase(s, "light")) {
    if (out_ok) *out_ok = 1;
    return DP_SYSTEM_THEME_LIGHT;
  }
  if (eq_nocase(s, "dark")) {
    if (out_ok) *out_ok = 1;
    return DP_SYSTEM_THEME_DARK;
  }
  if (eq_nocase(s, "unknown")) {
    if (out_ok) *out_ok = 1;
    return DP_SYSTEM_THEME_UNKNOWN;
  }
  return DP_SYSTEM_THEME_UNKNOWN;
}

dp_theme_mode dp_theme_resolve(dp_theme_pref pref, dp_system_theme sys_theme) {
  if (pref == DP_THEME_DARK) return DP_THEME_MODE_DARK;
  if (pref == DP_THEME_LIGHT) return DP_THEME_MODE_LIGHT;
  return sys_theme == DP_SYSTEM_THEME_DARK ? DP_THEME_MODE_DARK : DP_THEME_MODE_LIGHT;
}

void dp_theme_set_contrast(dp_contrast_mode contrast) {
  s_contrast = (contrast == DP_CONTRAST_MORE) ? DP_CONTRAST_MORE : DP_CONTRAST_NORMAL;
}

dp_contrast_mode dp_theme_get_contrast(void) {
  return s_contrast;
}

const dp_theme_palette *dp_theme_palette_ex(dp_theme_mode mode, dp_contrast_mode contrast) {
  if (contrast == DP_CONTRAST_MORE) {
    return mode == DP_THEME_MODE_DARK ? &PALETTE_DARK_HC : &PALETTE_LIGHT_HC;
  }
  return mode == DP_THEME_MODE_DARK ? &PALETTE_DARK : &PALETTE_LIGHT;
}

const dp_theme_palette *dp_theme_palette_for(dp_theme_mode mode) {
  return dp_theme_palette_ex(mode, s_contrast);
}

void dp_theme_rgba_to_rgb(uint32_t rgba, uint8_t *r, uint8_t *g, uint8_t *b) {
  if (r) *r = (uint8_t)(rgba & 0xFFu);
  if (g) *g = (uint8_t)((rgba >> 8) & 0xFFu);
  if (b) *b = (uint8_t)((rgba >> 16) & 0xFFu);
}

static int clamp_display_scale(int scale) {
  if (scale >= DP_DISPLAY_SCALE_1X && scale <= DP_DISPLAY_SCALE_FIT) return scale;
  return DP_DISPLAY_SCALE_1X;
}

const char *dp_display_scale_id(int scale) {
  switch (clamp_display_scale(scale)) {
    case DP_DISPLAY_SCALE_2X: return "2x";
    case DP_DISPLAY_SCALE_3X: return "3x";
    case DP_DISPLAY_SCALE_4X: return "4x";
    case DP_DISPLAY_SCALE_AUTO: return "auto";
    case DP_DISPLAY_SCALE_FIT: return "fit";
    case DP_DISPLAY_SCALE_1X:
    default: return "1x";
  }
}

const char *dp_display_scale_label(int scale) {
  switch (clamp_display_scale(scale)) {
    case DP_DISPLAY_SCALE_2X: return "2x";
    case DP_DISPLAY_SCALE_3X: return "3x";
    case DP_DISPLAY_SCALE_4X: return "4x";
    case DP_DISPLAY_SCALE_AUTO: return "Auto";
    case DP_DISPLAY_SCALE_FIT: return "Fit";
    case DP_DISPLAY_SCALE_1X:
    default: return "1x";
  }
}

int dp_display_scale_parse(const char *s, int *out_ok) {
  if (out_ok) *out_ok = 0;
  if (!s || !s[0]) return DP_DISPLAY_SCALE_1X;
  if (eq_nocase(s, "1x") || eq_nocase(s, "1") || eq_nocase(s, "original")) {
    if (out_ok) *out_ok = 1;
    return DP_DISPLAY_SCALE_1X;
  }
  if (eq_nocase(s, "2x") || eq_nocase(s, "2")) {
    if (out_ok) *out_ok = 1;
    return DP_DISPLAY_SCALE_2X;
  }
  if (eq_nocase(s, "3x") || eq_nocase(s, "3")) {
    if (out_ok) *out_ok = 1;
    return DP_DISPLAY_SCALE_3X;
  }
  if (eq_nocase(s, "4x") || eq_nocase(s, "4")) {
    if (out_ok) *out_ok = 1;
    return DP_DISPLAY_SCALE_4X;
  }
  if (eq_nocase(s, "auto") || eq_nocase(s, "integer")) {
    if (out_ok) *out_ok = 1;
    return DP_DISPLAY_SCALE_AUTO;
  }
  if (eq_nocase(s, "fit")) {
    if (out_ok) *out_ok = 1;
    return DP_DISPLAY_SCALE_FIT;
  }
  return DP_DISPLAY_SCALE_1X;
}

int dp_display_scale_next(int scale) {
  int cur = clamp_display_scale(scale);
  return (cur >= DP_DISPLAY_SCALE_FIT) ? DP_DISPLAY_SCALE_1X : (cur + 1);
}

int dp_display_scale_prev(int scale) {
  int cur = clamp_display_scale(scale);
  return (cur <= DP_DISPLAY_SCALE_1X) ? DP_DISPLAY_SCALE_FIT : (cur - 1);
}

/* A window that would show a menu at this many of its own pixels, or more, shows it twice as large, and so on. */
#define MENU_ROOMY_W 1600
#define MENU_ROOMY_H 900
/* The least a menu is laid out in, as wide as a phone held upright, and the most one is drawn at. */
#define MENU_LEAST_W 360
#define MENU_LEAST_H 400
#define MENU_MOST_W 3840
#define MENU_MOST_H 2160
/* Software menu canvas area cap (~10 MB RGBA) so 1440p and ultrawide windows do not rasterize 15-28 MB/frame. */
#define MENU_MAX_PIXELS 2500000LL

float dp_screen_scale_step(float system_scale) {
  if (!(system_scale > 1.0f && system_scale < 16.0f)) return 1.0f;
  return (float)(int)(system_scale * 4.0f + 0.5f) * 0.25f;
}

float dp_menu_scale_for(int win_w, int win_h, float system_scale) {
  float k = dp_screen_scale_step(system_scale);
  int across = win_w / MENU_ROOMY_W, down = win_h / MENU_ROOMY_H;
  int roomy = across < down ? across : down;
  if ((float)roomy > k) k = (float)roomy;
  while (k > 1.0f && ((float)win_w < (float)MENU_LEAST_W * k || (float)win_h < (float)MENU_LEAST_H * k)) k -= 0.25f;
  if (!(k > 1.0f)) k = 1.0f;
  while (win_w > 0 && win_h > 0 && k < 64.0f &&
         ((float)win_w > (float)MENU_MOST_W * k ||
          (float)win_h > (float)MENU_MOST_H * k ||
          (int64_t)dp_menu_side(win_w, k) * (int64_t)dp_menu_side(win_h, k) > MENU_MAX_PIXELS)) {
    k += 0.25f;
  }
  return k;
}

int dp_menu_side(int win_side, float menu_scale) {
  if (win_side <= 0 || !(menu_scale > 1.0f)) return win_side;
  int side = (int)((float)win_side / menu_scale);
  return (float)side * menu_scale < (float)win_side ? side + 1 : side;
}

static float scale_factor_for(int win_w, int win_h, int game_w, int game_h, int display_scale, int integer_scale, float screen_step, int *out_eff) {
  int eff = display_scale;
  if (eff == DP_DISPLAY_SCALE_LEGACY) {
    eff = integer_scale ? DP_DISPLAY_SCALE_AUTO : DP_DISPLAY_SCALE_FIT;
  } else {
    eff = clamp_display_scale(eff);
  }
  if (out_eff) *out_eff = eff;

  float sx = (float)win_w / (float)game_w;
  float sy = (float)win_h / (float)game_h;
  float fit = sx < sy ? sx : sy;
  if (eff == DP_DISPLAY_SCALE_FIT) return fit;

  float max_int = (fit >= 1.0f) ? (float)(int)fit : fit;
  if (eff == DP_DISPLAY_SCALE_AUTO) return max_int;

  float want = screen_step > 1.0f ? (float)(int)((float)eff * screen_step + 0.5f) : (float)eff;
  return (want <= max_int) ? want : max_int;
}

void dp_display_scale_rect(
  int win_w,
  int win_h,
  int game_w,
  int game_h,
  int display_scale,
  int integer_scale,
  float screen_step,
  float *out_x,
  float *out_y,
  float *out_w,
  float *out_h
) {
  if (win_w <= 0 || win_h <= 0 || game_w <= 0 || game_h <= 0) {
    if (out_x) *out_x = 0.0f;
    if (out_y) *out_y = 0.0f;
    if (out_w) *out_w = win_w > 0 ? (float)win_w : 0.0f;
    if (out_h) *out_h = win_h > 0 ? (float)win_h : 0.0f;
    return;
  }
  int eff = DP_DISPLAY_SCALE_1X;
  float k = scale_factor_for(win_w, win_h, game_w, game_h, display_scale, integer_scale, screen_step, &eff);
  float rw = (float)game_w * k;
  float rh = (float)game_h * k;
  float rx = ((float)win_w - rw) * 0.5f;
  float ry = ((float)win_h - rh) * 0.5f;
  if (eff != DP_DISPLAY_SCALE_FIT) {
    rx = (float)(int)(rx >= 0.0f ? rx : 0.0f);
    ry = (float)(int)(ry >= 0.0f ? ry : 0.0f);
  }
  if (out_x) *out_x = rx;
  if (out_y) *out_y = ry;
  if (out_w) *out_w = rw;
  if (out_h) *out_h = rh;
}

void dp_display_wideview_size(
  int win_w,
  int win_h,
  int base_w,
  int base_h,
  int max_w,
  int max_h,
  int display_scale,
  int integer_scale,
  float screen_step,
  int *out_w,
  int *out_h
) {
  if (base_w <= 0 || base_h <= 0) {
    if (out_w) *out_w = base_w;
    if (out_h) *out_h = base_h;
    return;
  }
  if (max_w < base_w) max_w = base_w;
  if (max_h < base_h) max_h = base_h;
  if (win_w <= 0 || win_h <= 0) {
    if (out_w) *out_w = base_w;
    if (out_h) *out_h = base_h;
    return;
  }
  float k = scale_factor_for(win_w, win_h, base_w, base_h, display_scale, integer_scale, screen_step, NULL);
  if (k <= 0.0f) k = 1.0f;
  int w = ((int)((float)win_w / k)) & ~1;
  int h = ((int)((float)win_h / k)) & ~1;
  if (w < base_w) w = base_w;
  if (w > max_w) w = max_w;
  if (h < base_h) h = base_h;
  if (h > max_h) h = max_h;
  if (out_w) *out_w = w;
  if (out_h) *out_h = h;
}

/* What has to stay in view of a window's top edge for a hand to take it by. */
#define PLACE_GRIP_W 120
#define PLACE_GRIP_H 40
/* No window is brought back smaller than this. */
#define PLACE_LEAST_W 320
#define PLACE_LEAST_H 240

static int side_within(int side, int least, int most) {
  if (side > most) side = most;
  return side < least ? least : side;
}

void dp_window_place_fit(dp_window_place *place, const dp_screen_room *screens, int count) {
  if (!place) return;
  if (place->width <= 0 || place->height <= 0) {
    place->width = 0;
    place->height = 0;
    place->has_place = 0;
    return;
  }
  const dp_screen_room *on = NULL;
  if (place->has_place) {
    int most = 0;
    for (int i = 0; screens && i < count; i++) {
      const dp_screen_room *s = &screens[i];
      int64_t left = place->x > s->x ? place->x : s->x;
      int64_t right = (int64_t)place->x + place->width, edge = (int64_t)s->x + s->w;
      if (edge < right) right = edge;
      int64_t seen = right - left;
      /* a frame's own shadow or border can stand a few pixels above the screen */
      int top_in_view = place->y >= s->y - 16 && (int64_t)place->y + PLACE_GRIP_H <= (int64_t)s->y + s->h;
      if (seen >= PLACE_GRIP_W && top_in_view && seen > most) {
        most = (int)seen;
        on = s;
      }
    }
    if (!on) place->has_place = 0;
  }
  if (!on && screens && count > 0) on = &screens[0];
  if (on && on->w > 0 && on->h > 0) {
    place->width = side_within(place->width, PLACE_LEAST_W, on->w);
    place->height = side_within(place->height, PLACE_LEAST_H, on->h);
  }
}

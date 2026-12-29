/*
 * On-screen Xbox touch controls drawn as dreamports.net draws them
 * (kit/gba/ui/touch.js, kit/gba/input.js, kit/gba/styles/kit.css).
 * Pure C11, MIT licensed, zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "touch_ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DP_PI 3.14159265358979323846
#define DP_TOUCH_COMBO_WAIT 4
/* Generous outer margins (in button pixels) before sliding off non-D-pad buttons releases them cleanly. */
#define DP_TOUCH_FACE_OUTER_MARGIN 22.0f
#define DP_TOUCH_BTN_OUTER_MARGIN 28.0f
/* The fewest of their own pixels the buttons need on a window's shorter side: upright, the pad, Select and the face
   buttons then stand side by side. */
#define DP_TOUCH_LEAST_SIDE 312
/* What stays free on each side of Select, upright, where a phone's own strips leave the buttons little room. */
#define DP_TOUCH_SELECT_GAP 8

/* How far a finger goes, in a menu's pixels, before it's a pull and no longer a tap: as far as on Android. */
#define DP_PULL_SLOP 8.0f
/* A pull at least this many times as far one way as the other goes only that way. */
#define DP_PULL_STRAIGHT 2.0f
/* How fast a finger went as it let go is read over its last moments, and is nothing when it stood still in them. */
#define DP_PULL_TRAIL_MS 100u
#define DP_PULL_STILL_MS 50u
/* A glide: the least and the most speed it starts with and the least it goes on with, in pixels per millisecond, and
   how many milliseconds it takes to lose nearly two thirds of it. */
#define DP_GLIDE_START 0.05f
#define DP_GLIDE_MOST 6.0f
#define DP_GLIDE_END 0.02f
#define DP_GLIDE_MS 325.0f

static int clamp_int(int v, int lo, int hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

static uint32_t pad_bit(dp_pad_code p) {
  if (p <= DP_PAD_NONE || p >= DP_PAD_COUNT || (int)p >= 31) return 0u;
  return 1u << (uint32_t)p;
}

static int point_in_rect(float x, float y, const dp_touch_rect *r) {
  return r->w > 0 && r->h > 0 &&
         x >= (float)r->x && x < (float)(r->x + r->w) &&
         y >= (float)r->y && y < (float)(r->y + r->h);
}

/* Whether buttons, in their own pixels, lie over the game's picture, in the window's. */
static int covers_game(const dp_touch_rect *a, const dp_touch_layout *layout) {
  const dp_touch_rect *b = &layout->game_rect;
  const float k = layout->scale;
  if (a->w <= 0 || a->h <= 0 || b->w <= 0 || b->h <= 0) return 0;
  return (float)a->x * k < (float)(b->x + b->w) && (float)(a->x + a->w) * k > (float)b->x &&
         (float)a->y * k < (float)(b->y + b->h) && (float)(a->y + a->h) * k > (float)b->y;
}

/* How many of the window's pixels one of the buttons' takes: what the screen asks for, or less in a small window. */
static float buttons_scale(int win_w, int win_h, float screen_step) {
  float k = screen_step > 1.0f && screen_step < 16.0f ? screen_step : 1.0f;
  float shorter = (float)(win_w < win_h ? win_w : win_h);
  while (k > 1.0f && shorter < (float)DP_TOUCH_LEAST_SIDE * k) k -= 0.25f;
  return k > 1.0f ? k : 1.0f;
}

/* A part of the screen to keep clear, from the window's pixels to the buttons': never less than all of it. */
static int inset_in_area(int inset, float k) {
  return inset > 0 ? (int)ceil((double)inset / (double)k) : 0;
}

static int ci_eq(const char *a, const char *b) {
  if (!a || !b) return 0;
  for (; *a && *b; a++, b++) {
    char ca = *a >= 'A' && *a <= 'Z' ? (char)(*a + ('a' - 'A')) : *a;
    char cb = *b >= 'A' && *b <= 'Z' ? (char)(*b + ('a' - 'A')) : *b;
    if (ca != cb) return 0;
  }
  return *a == '\0' && *b == '\0';
}

int dp_touch_parse_mode(const char *text, dp_touch_mode *out_mode) {
  if (!text || !out_mode) return 0;
  if (ci_eq(text, "auto")) { *out_mode = DP_TOUCH_MODE_AUTO; return 1; }
  if (ci_eq(text, "on")) { *out_mode = DP_TOUCH_MODE_ON; return 1; }
  if (ci_eq(text, "off")) { *out_mode = DP_TOUCH_MODE_OFF; return 1; }
  return 0;
}

const char *dp_touch_mode_name(dp_touch_mode mode) {
  switch (mode) {
    case DP_TOUCH_MODE_AUTO: return "auto";
    case DP_TOUCH_MODE_ON: return "on";
    case DP_TOUCH_MODE_OFF: return "off";
    default: return "auto";
  }
}

int dp_touch_clamp_opacity(int opacity) {
  if (opacity <= 0) return DP_TOUCH_OPACITY_DEFAULT;
  int clamped = clamp_int(opacity, DP_TOUCH_OPACITY_MIN, DP_TOUCH_OPACITY_MAX);
  int snapped = DP_TOUCH_OPACITY_MIN +
                ((clamped - DP_TOUCH_OPACITY_MIN + DP_TOUCH_OPACITY_STEP / 2) / DP_TOUCH_OPACITY_STEP) *
                  DP_TOUCH_OPACITY_STEP;
  return clamp_int(snapped, DP_TOUCH_OPACITY_MIN, DP_TOUCH_OPACITY_MAX);
}

int dp_touch_ui_should_show(
  dp_touch_mode mode,
  int is_android,
  int touch_seen,
  int gamepad_connected
) {
  if (mode == DP_TOUCH_MODE_OFF) return 0;
  if (mode == DP_TOUCH_MODE_ON) return 1;
  return ((is_android || touch_seen) && !gamepad_connected) ? 1 : 0;
}

uint32_t dp_touch_mask_for_console(const char *console_id) {
  if (!console_id || !console_id[0]) return DP_TOUCH_BTN_ALL_LEGACY;
  if (ci_eq(console_id, "nes") || ci_eq(console_id, "gb") || ci_eq(console_id, "gbc") ||
      ci_eq(console_id, "sms") || ci_eq(console_id, "gg")) {
    return DP_TOUCH_BTN_DPAD | DP_TOUCH_BTN_A | DP_TOUCH_BTN_B | DP_TOUCH_BTN_SELECT | DP_TOUCH_BTN_START;
  }
  if (ci_eq(console_id, "made-up")) {
    return DP_TOUCH_BTN_DPAD | DP_TOUCH_BTN_A | DP_TOUCH_BTN_B | DP_TOUCH_BTN_START;
  }
  if (ci_eq(console_id, "gba")) {
    return DP_TOUCH_BTN_DPAD | DP_TOUCH_BTN_A | DP_TOUCH_BTN_B |
           DP_TOUCH_BTN_LB | DP_TOUCH_BTN_RB | DP_TOUCH_BTN_SELECT | DP_TOUCH_BTN_START;
  }
  if (ci_eq(console_id, "snes") || ci_eq(console_id, "nds") || ci_eq(console_id, "md") || ci_eq(console_id, "genesis")) {
    return DP_TOUCH_BTN_DPAD | DP_TOUCH_BTN_A | DP_TOUCH_BTN_B | DP_TOUCH_BTN_X | DP_TOUCH_BTN_Y |
           DP_TOUCH_BTN_LB | DP_TOUCH_BTN_RB | DP_TOUCH_BTN_SELECT | DP_TOUCH_BTN_START;
  }
  if (ci_eq(console_id, "psp")) {
    return DP_TOUCH_BTN_DPAD | DP_TOUCH_BTN_A | DP_TOUCH_BTN_B | DP_TOUCH_BTN_X | DP_TOUCH_BTN_Y |
           DP_TOUCH_BTN_LB | DP_TOUCH_BTN_RB | DP_TOUCH_BTN_SELECT | DP_TOUCH_BTN_START | DP_TOUCH_BTN_LSTICK;
  }
  if (ci_eq(console_id, "n64") || ci_eq(console_id, "ps1") || ci_eq(console_id, "ps2") ||
      ci_eq(console_id, "gamecube") || ci_eq(console_id, "gc") || ci_eq(console_id, "dc") || ci_eq(console_id, "dreamcast")) {
    return DP_TOUCH_BTN_ALL_LEGACY | DP_TOUCH_BTN_LSTICK;
  }
  return DP_TOUCH_BTN_ALL_LEGACY;
}

void dp_touch_ui_set_console(dp_touch_ui *ui, const char *console_id) {
  if (!ui) return;
  snprintf(ui->console_id, sizeof ui->console_id, "%s", console_id ? console_id : "");
  ui->btn_mask = dp_touch_mask_for_console(console_id);
}

void dp_touch_ui_set_button_mask(dp_touch_ui *ui, uint32_t btn_mask) {
  if (!ui) return;
  ui->btn_mask = btn_mask ? btn_mask : DP_TOUCH_BTN_ALL_LEGACY;
}

void dp_touch_ui_init(dp_touch_ui *ui, int opacity) {
  if (!ui) return;
  memset(ui, 0, sizeof *ui);
  ui->opacity = dp_touch_clamp_opacity(opacity);
  ui->game_w = 240;
  ui->game_h = 160;
  ui->btn_mask = DP_TOUCH_BTN_ALL_LEGACY;
}

void dp_touch_ui_set_game(
  dp_touch_ui *ui,
  int game_w,
  int game_h,
  int has_touch,
  int touch_x,
  int touch_y,
  int touch_w,
  int touch_h
) {
  if (!ui) return;
  ui->game_w = game_w > 0 ? game_w : 240;
  ui->game_h = game_h > 0 ? game_h : 160;
  ui->has_game_touch = has_touch ? 1 : 0;
  ui->game_touch_x = touch_x;
  ui->game_touch_y = touch_y;
  ui->game_touch_w = touch_w > 0 ? touch_w : ui->game_w;
  ui->game_touch_h = touch_h > 0 ? touch_h : ui->game_h;
}

void dp_touch_ui_release_all(dp_touch_ui *ui) {
  if (!ui) return;
  memset(ui->fingers, 0, sizeof ui->fingers);
  ui->held_pad_mask = 0u;
  ui->menu_held = 0;
  ui->menu_pressed = 0;
  ui->combo_triggered = 0;
  ui->select_wait = 0;
  ui->start_wait = 0;
  ui->select_spent = 0;
  ui->start_spent = 0;
  ui->screen_touch_down = 0;
  ui->stick_x = 0.0f;
  ui->stick_y = 0.0f;
  ui->stick_held = 0;
}

uint32_t dp_touch_eval_dpad(float dx, float dy, float pad_size) {
  if (pad_size <= 0.0f) return 0u;
  float dist = hypotf(dx, dy);
  if (dist < pad_size * 0.1f) return 0u;
  double a = atan2((double)dy, (double)dx) * (180.0 / DP_PI);
  uint32_t mask = 0u;
  if (fabs(a) < 60.0) mask |= pad_bit(DP_PAD_DPAD_RIGHT);
  if (fabs(a) > 120.0) mask |= pad_bit(DP_PAD_DPAD_LEFT);
  if (a > 30.0 && a < 150.0) mask |= pad_bit(DP_PAD_DPAD_DOWN);
  if (a < -30.0 && a > -150.0) mask |= pad_bit(DP_PAD_DPAD_UP);
  return mask;
}

/* How many of the window's pixels each of a picture's takes to fit in `room`: as many whole ones as there's room for, or
   a part of one where there isn't room for that. */
static double scale_in_room(const dp_touch_rect *room, int w, int h) {
  double sx = (double)room->w / (double)w;
  double sy = (double)room->h / (double)h;
  double fits = sx < sy ? sx : sy;
  return fits >= 1.0 ? floor(fits) : fits;
}

/* A picture of `w` by `h` pixels in the middle of `room`, each of them `scale` of the window's. */
static dp_touch_rect picture_in_room(const dp_touch_rect *room, int w, int h, double scale) {
  int pw = (int)floor((double)w * scale + 0.5);
  int ph = (int)floor((double)h * scale + 0.5);
  if (pw < 1) pw = 1;
  if (ph < 1) ph = 1;
  return (dp_touch_rect){ room->x + (room->w - pw) / 2, room->y + (room->h - ph) / 2, pw, ph };
}

/* Which of the buttons shown lie over the game's picture. */
static void tell_covers(dp_touch_layout *layout) {
  if (!layout->controls_visible) return;
  layout->dpad_covers = covers_game(&layout->dpad, layout);
  layout->left_shoulders_covers = covers_game(&layout->shoulders_left, layout);
  layout->right_shoulders_covers = covers_game(&layout->shoulders_right, layout);
  layout->select_covers = covers_game(&layout->select_btn, layout);
  layout->start_covers = covers_game(&layout->start_btn, layout);
  layout->face_covers = covers_game(&layout->face, layout);
  layout->stick_covers = covers_game(&layout->stick, layout);
}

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
) {
  if (!out) return;
  memset(out, 0, sizeof *out);
  if (win_w <= 0) win_w = 1;
  if (win_h <= 0) win_h = 1;
  if (game_w <= 0) game_w = 240;
  if (game_h <= 0) game_h = 160;
  if (btn_mask == 0u) btn_mask = DP_TOUCH_BTN_ALL_LEGACY;

  /* The buttons are laid out in their own pixels, whole ones only, so the last of them never leaves the window. */
  const float k = buttons_scale(win_w, win_h, screen_step);
  const int area_w = (int)((float)win_w / k);
  const int area_h = (int)((float)win_h / k);

  dp_touch_safe_area sa = { 0, 0, 0, 0 };
  if (safe) {
    sa.top = inset_in_area(safe->top, k);
    sa.bottom = inset_in_area(safe->bottom, k);
    sa.left = inset_in_area(safe->left, k);
    sa.right = inset_in_area(safe->right, k);
  }

  int min_dim = area_w < area_h ? area_w : area_h;
  int pad = (int)(0.32 * (double)min_dim + 0.5);
  pad = clamp_int(pad, 104, 148);
  const int edge = 14;
  int edge_top = edge > sa.top ? edge : sa.top;
  int edge_bottom = edge > sa.bottom ? edge : sa.bottom;
  int edge_left = edge + sa.left;
  int edge_right = edge + sa.right;

  out->win_w = win_w;
  out->win_h = win_h;
  out->area_w = area_w;
  out->area_h = area_h;
  out->scale = k;
  out->portrait = win_h > win_w ? 1 : 0;
  out->controls_visible = controls_visible ? 1 : 0;
  out->pad_size = pad;
  out->btn_mask = btn_mask;

  /* Upright, always clamp pad_left/pad_right regardless of k so D-pad and Face never collide with Select/Start. */
  int pad_left = edge_left;
  int pad_right = edge_right;
  if (out->portrait) {
    int most = (area_w - 72) / 2 - DP_TOUCH_SELECT_GAP - pad;
    if (most < edge) most = edge;
    if (pad_left > most) pad_left = most;
    if (pad_right > most) pad_right = most;
  }

  /* Settings / Menu button (44x44 with 2px margin for outward 2px pixel frame):
     top-left in portrait (far from bottom Select/Start), top-center in landscape (far from top-left Select). */
  if (out->portrait) {
    out->menu_btn = (dp_touch_rect){ edge_left + 2, edge_top + 2, 44, 44 };
  } else {
    int mx = (area_w - 44) / 2;
    int min_mx = edge_left + 2;
    int max_mx = area_w - edge_right - 46;
    if (min_mx <= max_mx) mx = clamp_int(mx, min_mx, max_mx);
    out->menu_btn = (dp_touch_rect){ mx, edge_top + 2, 44, 44 };
  }

  /* D-pad (bottom left) and face cluster (bottom right). */
  if (btn_mask & DP_TOUCH_BTN_DPAD) {
    out->dpad = (dp_touch_rect){ pad_left, area_h - edge_bottom - pad, pad, pad };
  }
  uint32_t face_bits = btn_mask & (DP_TOUCH_BTN_A | DP_TOUCH_BTN_B | DP_TOUCH_BTN_X | DP_TOUCH_BTN_Y);
  int right_x = area_w - pad_right - pad;
  if (face_bits != 0u) {
    out->face = (dp_touch_rect){ right_x, area_h - edge_bottom - pad, pad, pad };
    if (face_bits == (DP_TOUCH_BTN_A | DP_TOUCH_BTN_B)) {
      int d2 = (int)(0.44 * (double)pad + 0.5);
      int inset2 = (int)(0.16 * (double)pad + 0.5);
      out->a_btn = (dp_touch_rect){ out->face.x + inset2, out->face.y + pad - d2, d2, d2 };
      out->b_btn = (dp_touch_rect){ out->face.x + pad - d2, out->face.y + inset2, d2, d2 };
    } else {
      int btn_d = (int)(0.38 * (double)pad + 0.5);
      int off31 = (int)(0.31 * (double)pad + 0.5);
      int off62 = pad - btn_d;
      if (btn_mask & DP_TOUCH_BTN_Y) out->y_btn = (dp_touch_rect){ out->face.x + off31, out->face.y, btn_d, btn_d };
      if (btn_mask & DP_TOUCH_BTN_X) out->x_btn = (dp_touch_rect){ out->face.x, out->face.y + off31, btn_d, btn_d };
      if (btn_mask & DP_TOUCH_BTN_B) out->b_btn = (dp_touch_rect){ out->face.x + off62, out->face.y + off31, btn_d, btn_d };
      if (btn_mask & DP_TOUCH_BTN_A) out->a_btn = (dp_touch_rect){ out->face.x + off31, out->face.y + off62, btn_d, btn_d };
    }
  }

  /* Shoulders above dpad and face: 2-shoulder consoles expand L/R to full-width 40px tall pills. */
  int has_lt_rt = (btn_mask & (DP_TOUCH_BTN_LT | DP_TOUCH_BTN_RT)) != 0u;
  int has_lb_rb = (btn_mask & (DP_TOUCH_BTN_LB | DP_TOUCH_BTN_RB)) != 0u;
  if (has_lb_rb && !has_lt_rt) {
    out->single_shoulders = 1;
    int sh_h = 44; /* 40px pill + 2px frame top/bottom */
    int sh_y = area_h - edge_bottom - pad - 16 - sh_h;
    if (btn_mask & DP_TOUCH_BTN_LB) {
      out->shoulders_left = (dp_touch_rect){ pad_left, sh_y, pad, sh_h };
      out->lb_btn = (dp_touch_rect){ pad_left + 2, sh_y + 2, pad - 4, sh_h - 4 };
      snprintf(out->lb_label, sizeof out->lb_label, "%s", "L");
    }
    if (btn_mask & DP_TOUCH_BTN_RB) {
      out->shoulders_right = (dp_touch_rect){ right_x, sh_y, pad, sh_h };
      out->rb_btn = (dp_touch_rect){ right_x + 2, sh_y + 2, pad - 4, sh_h - 4 };
      snprintf(out->rb_label, sizeof out->rb_label, "%s", "R");
    }
  } else if (has_lb_rb || has_lt_rt) {
    int sh_y = area_h - edge_bottom - pad - 16 - 30;
    int pill_w = (pad - 8) / 2;
    if (btn_mask & (DP_TOUCH_BTN_LT | DP_TOUCH_BTN_LB)) {
      out->shoulders_left = (dp_touch_rect){ pad_left, sh_y, pad, 30 };
      if (btn_mask & DP_TOUCH_BTN_LT) {
        out->lt_btn = (dp_touch_rect){ pad_left + 2, sh_y + 2, pill_w - 4, 26 };
        snprintf(out->lt_label, sizeof out->lt_label, "%s", "LT");
      }
      if (btn_mask & DP_TOUCH_BTN_LB) {
        out->lb_btn = (dp_touch_rect){ pad_left + pill_w + 8 + 2, sh_y + 2, pill_w - 4, 26 };
        snprintf(out->lb_label, sizeof out->lb_label, "%s", "LB");
      }
    }
    if (btn_mask & (DP_TOUCH_BTN_RB | DP_TOUCH_BTN_RT)) {
      out->shoulders_right = (dp_touch_rect){ right_x, sh_y, pad, 30 };
      if (btn_mask & DP_TOUCH_BTN_RB) {
        out->rb_btn = (dp_touch_rect){ right_x + 2, sh_y + 2, pill_w - 4, 26 };
        snprintf(out->rb_label, sizeof out->rb_label, "%s", "RB");
      }
      if (btn_mask & DP_TOUCH_BTN_RT) {
        out->rt_btn = (dp_touch_rect){ right_x + pill_w + 8 + 2, sh_y + 2, pill_w - 4, 26 };
        snprintf(out->rt_label, sizeof out->rt_label, "%s", "RT");
      }
    }
  }

  /* Virtual analog stick for stick-enabled consoles (N64, PS1, PS2, GameCube, PSP). */
  if (btn_mask & DP_TOUCH_BTN_LSTICK) {
    int stick_sz = (int)(0.78 * (double)pad + 0.5);
    if (stick_sz < 80) stick_sz = 80;
    if (out->portrait) {
      int top_ref = out->shoulders_left.h > 0 ? out->shoulders_left.y
        : (out->dpad.h > 0 ? out->dpad.y : (area_h - edge_bottom - pad));
      int sx = pad_left + (pad - stick_sz) / 2;
      int sy = top_ref - 12 - stick_sz;
      if (sy < edge_top + 60) sy = edge_top + 60;
      out->stick = (dp_touch_rect){ sx, sy, stick_sz, stick_sz };
    } else {
      int sx = pad_left + pad + 14;
      int max_right = (out->face.w > 0 ? out->face.x : (area_w - edge_right)) - 14;
      if (sx + stick_sz <= max_right) {
        out->stick = (dp_touch_rect){ sx, area_h - edge_bottom - stick_sz, stick_sz, stick_sz };
      } else {
        int fit_sz = max_right - sx;
        if (fit_sz >= 64) {
          out->stick = (dp_touch_rect){ sx, area_h - edge_bottom - fit_sz, fit_sz, fit_sz };
        } else {
          int top_ref = out->shoulders_left.h > 0 ? out->shoulders_left.y : out->dpad.y;
          int sy = top_ref - 10 - stick_sz;
          if (sy < edge_top + 40) sy = edge_top + 40;
          out->stick = (dp_touch_rect){ pad_left + (pad - stick_sz) / 2, sy, stick_sz, stick_sz };
        }
      }
    }
  }

  /* Select & Start pills (72x30). */
  if (out->portrait) {
    int cx = (area_w - 72) / 2;
    int sel_y = area_h - (edge_bottom + pad / 2 + 6) - 30;
    int st_y = area_h - (edge_bottom + pad / 2 - 40) - 30;
    if (btn_mask & DP_TOUCH_BTN_SELECT) out->select_btn = (dp_touch_rect){ cx, sel_y, 72, 30 };
    if (btn_mask & DP_TOUCH_BTN_START) out->start_btn = (dp_touch_rect){ cx, st_y, 72, 30 };
  } else {
    if (btn_mask & DP_TOUCH_BTN_SELECT) out->select_btn = (dp_touch_rect){ edge_left, edge_top, 72, 30 };
    if (btn_mask & DP_TOUCH_BTN_START) out->start_btn = (dp_touch_rect){ area_w - edge_right - 72, edge_top, 72, 30 };
  }

  /* Game room() and integer fit(), in the window's pixels: the room is what the buttons leave of them. */
  out->room = (dp_touch_rect){ 0, 0, win_w, win_h };
  if (out->controls_visible && out->portrait) {
    int room_top = (int)ceil((double)(edge_top + 60) * (double)k);
    int min_bot = area_h;
    if (out->dpad.h > 0 && out->dpad.y < min_bot) min_bot = out->dpad.y;
    if (out->face.h > 0 && out->face.y < min_bot) min_bot = out->face.y;
    if (out->shoulders_left.h > 0 && out->shoulders_left.y < min_bot) min_bot = out->shoulders_left.y;
    if (out->shoulders_right.h > 0 && out->shoulders_right.y < min_bot) min_bot = out->shoulders_right.y;
    if (out->select_btn.h > 0 && out->select_btn.y < min_bot) min_bot = out->select_btn.y;
    if (out->start_btn.h > 0 && out->start_btn.y < min_bot) min_bot = out->start_btn.y;
    if (out->stick.h > 0 && out->stick.y < min_bot) min_bot = out->stick.y;
    int bottom = (int)floor((double)(min_bot - 16) * (double)k);
    int least_h = (int)ceil((double)game_h * (double)k);
    int room_h = bottom - room_top;
    if (room_h < least_h) room_h = least_h;
    if (room_top + room_h > win_h) room_top = clamp_int(win_h - room_h, 0, win_h);
    out->room = (dp_touch_rect){ 0, room_top, win_w, room_h };
  }
  const double scale = scale_in_room(&out->room, game_w, game_h);
  out->game_scale = (float)scale;
  out->screen_rect = picture_in_room(&out->room, game_w, game_h, scale);
  out->game_rect = out->screen_rect;
  tell_covers(out);
}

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
) {
  dp_touch_ui_compute_layout_masked(win_w, win_h, screen_step, safe, game_w, game_h,
                                    controls_visible, dp_touch_mask_for_console(console_id), out);
}

void dp_touch_ui_compute_layout(
  int win_w,
  int win_h,
  float screen_step,
  const dp_touch_safe_area *safe,
  int game_w,
  int game_h,
  int controls_visible,
  dp_touch_layout *out
) {
  dp_touch_ui_compute_layout_masked(win_w, win_h, screen_step, safe, game_w, game_h,
                                    controls_visible, DP_TOUCH_BTN_ALL_LEGACY, out);
}

void dp_touch_ui_view_size(
  const dp_touch_layout *layout,
  int game_w,
  int game_h,
  int max_w,
  int max_h,
  int *out_w,
  int *out_h
) {
  if (!layout || !out_w || !out_h) return;
  *out_w = game_w;
  *out_h = game_h;
  if (!(layout->game_scale > 0.0f)) return;
  int w = (int)((double)layout->room.w / (double)layout->game_scale) & ~1;
  int h = (int)((double)layout->room.h / (double)layout->game_scale) & ~1;
  if (max_w > game_w) *out_w = clamp_int(w, game_w, max_w);
  if (max_h > game_h) *out_h = clamp_int(h, game_h, max_h);
}

void dp_touch_ui_place_view(dp_touch_layout *layout, int view_w, int view_h) {
  if (!layout || view_w <= 0 || view_h <= 0) return;
  layout->game_rect = picture_in_room(&layout->room, view_w, view_h, (double)layout->game_scale);
  tell_covers(layout);
}

static dp_pad_code pad_code_for_target(dp_touch_target t) {
  switch (t) {
    case DP_TOUCH_TGT_A: return DP_PAD_A;
    case DP_TOUCH_TGT_B: return DP_PAD_B;
    case DP_TOUCH_TGT_X: return DP_PAD_X;
    case DP_TOUCH_TGT_Y: return DP_PAD_Y;
    case DP_TOUCH_TGT_LB: return DP_PAD_LB;
    case DP_TOUCH_TGT_RB: return DP_PAD_RB;
    case DP_TOUCH_TGT_LT: return DP_PAD_LT;
    case DP_TOUCH_TGT_RT: return DP_PAD_RT;
    case DP_TOUCH_TGT_SELECT: return DP_PAD_BACK;
    case DP_TOUCH_TGT_START: return DP_PAD_START;
    default: return DP_PAD_NONE;
  }
}

static int is_face_target(dp_touch_target t) {
  return t == DP_TOUCH_TGT_A || t == DP_TOUCH_TGT_B ||
         t == DP_TOUCH_TGT_X || t == DP_TOUCH_TGT_Y;
}

static int point_in_expanded(float x, float y, const dp_touch_rect *r, float margin) {
  if (!r || r->w <= 0 || r->h <= 0) return 0;
  return x >= (float)r->x - margin && x < (float)(r->x + r->w) + margin &&
         y >= (float)r->y - margin && y < (float)(r->y + r->h) + margin;
}

static const dp_touch_rect *rect_for_single_target(const dp_touch_layout *layout, dp_touch_target t) {
  switch (t) {
    case DP_TOUCH_TGT_MENU: return &layout->menu_btn;
    case DP_TOUCH_TGT_LB: return &layout->lb_btn;
    case DP_TOUCH_TGT_RB: return &layout->rb_btn;
    case DP_TOUCH_TGT_LT: return &layout->lt_btn;
    case DP_TOUCH_TGT_RT: return &layout->rt_btn;
    case DP_TOUCH_TGT_SELECT: return &layout->select_btn;
    case DP_TOUCH_TGT_START: return &layout->start_btn;
    default: return NULL;
  }
}

/* Radial nearest-button + adjacent diagonal chord evaluation (enables B+A and Y+B thumb rolls). */
static uint32_t eval_face_buttons(const dp_touch_layout *layout, float bx, float by, dp_touch_target *out_primary) {
  static const dp_pad_code CODES[4] = { DP_PAD_Y, DP_PAD_X, DP_PAD_B, DP_PAD_A };
  static const dp_touch_target TGTS[4] = { DP_TOUCH_TGT_Y, DP_TOUCH_TGT_X, DP_TOUCH_TGT_B, DP_TOUCH_TGT_A };
  const dp_touch_rect *rects[4] = { &layout->y_btn, &layout->x_btn, &layout->b_btn, &layout->a_btn };
  float dist[4];
  float rad[4];
  int best = -1;

  for (int i = 0; i < 4; i++) {
    if (rects[i]->w <= 0 || rects[i]->h <= 0) {
      dist[i] = 1e9f;
      rad[i] = 0.0f;
      continue;
    }
    float cx = (float)rects[i]->x + (float)rects[i]->w * 0.5f;
    float cy = (float)rects[i]->y + (float)rects[i]->h * 0.5f;
    dist[i] = hypotf(bx - cx, by - cy);
    rad[i] = 0.5f * (float)rects[i]->w;
    if (best < 0 || dist[i] < dist[best]) best = i;
  }
  if (best < 0 || dist[best] > rad[best] * 1.32f) {
    if (out_primary) *out_primary = DP_TOUCH_TGT_NONE;
    return 0u;
  }
  if (out_primary) *out_primary = TGTS[best];
  uint32_t mask = pad_bit(CODES[best]);

  /* Check adjacent (non-opposite) face buttons for diagonal thumb-roll chords: (0,3) Y-A and (1,2) X-B are opposite. */
  int second = -1;
  for (int i = 0; i < 4; i++) {
    if (i == best || rad[i] <= 0.0f) continue;
    if ((best + i) == 3) continue; /* opposite pair */
    if (second < 0 || dist[i] < dist[second]) second = i;
  }
  if (second >= 0 && dist[second] <= rad[second] * 1.38f && dist[second] <= dist[best] * 1.35f) {
    mask |= pad_bit(CODES[second]);
  }
  return mask;
}

static void eval_virtual_stick(const dp_touch_layout *layout, float bx, float by, float *out_x, float *out_y) {
  *out_x = 0.0f;
  *out_y = 0.0f;
  if (!layout || layout->stick.w <= 0 || layout->stick.h <= 0) return;
  float cx = (float)layout->stick.x + (float)layout->stick.w * 0.5f;
  float cy = (float)layout->stick.y + (float)layout->stick.h * 0.5f;
  float r = (float)layout->stick.w * 0.42f;
  if (r <= 1.0f) return;
  float dx = bx - cx;
  float dy = by - cy;
  float dist = hypotf(dx, dy);
  float dead = r * 0.10f;
  if (dist <= dead) return;
  float mag = (dist - dead) / (r - dead);
  if (mag > 1.0f) mag = 1.0f;
  *out_x = (dx / dist) * mag;
  *out_y = (dy / dist) * mag;
}

static void recompute_held_state(dp_touch_ui *ui, const dp_touch_layout *layout) {
  uint32_t mask = 0u;
  int menu_held = 0;
  int screen_down = 0;
  int32_t sx = ui->screen_touch_x;
  int32_t sy = ui->screen_touch_y;
  float stick_x = 0.0f;
  float stick_y = 0.0f;
  int stick_held = 0;
  const float k = (layout && layout->scale > 0.0f) ? layout->scale : 1.0f;

  for (uint32_t i = 0u; i < DP_TOUCH_MAX_FINGERS; i++) {
    const dp_touch_finger *f = &ui->fingers[i];
    if (!f->active) continue;
    if (f->target == DP_TOUCH_TGT_MENU) {
      menu_held = 1;
    } else if (f->target == DP_TOUCH_TGT_DPAD) {
      mask |= f->dpad_mask;
    } else if (f->target == DP_TOUCH_TGT_LSTICK) {
      eval_virtual_stick(layout, f->last_x / k, f->last_y / k, &stick_x, &stick_y);
      stick_held = 1;
      if (stick_x < -0.35f) mask |= pad_bit(DP_PAD_LSTICK_LEFT);
      if (stick_x > 0.35f) mask |= pad_bit(DP_PAD_LSTICK_RIGHT);
      if (stick_y < -0.35f) mask |= pad_bit(DP_PAD_LSTICK_UP);
      if (stick_y > 0.35f) mask |= pad_bit(DP_PAD_LSTICK_DOWN);
    } else if (f->target == DP_TOUCH_TGT_GAME_SCREEN) {
      if (ui->has_game_touch && layout && layout->screen_rect.w > 0 && layout->screen_rect.h > 0) {
        int gx = (int)floorf((f->last_x - (float)layout->screen_rect.x) * (float)ui->game_w / (float)layout->screen_rect.w);
        int gy = (int)floorf((f->last_y - (float)layout->screen_rect.y) * (float)ui->game_h / (float)layout->screen_rect.h);
        sx = (int32_t)clamp_int(gx - ui->game_touch_x, 0, ui->game_touch_w - 1);
        sy = (int32_t)clamp_int(gy - ui->game_touch_y, 0, ui->game_touch_h - 1);
        screen_down = 1;
      }
    } else if (is_face_target(f->target)) {
      mask |= f->face_mask ? f->face_mask : pad_bit(pad_code_for_target(f->target));
    } else {
      mask |= pad_bit(pad_code_for_target(f->target));
    }
  }

  ui->held_pad_mask = mask;
  ui->menu_held = menu_held;
  ui->screen_touch_down = screen_down;
  ui->stick_x = stick_x;
  ui->stick_y = stick_y;
  ui->stick_held = stick_held;
  if (screen_down) {
    ui->screen_touch_x = sx;
    ui->screen_touch_y = sy;
  }
}

/* `x` and `y` in the buttons' own pixels. */
static dp_touch_target hit_test_controls(const dp_touch_layout *layout, float x, float y, uint32_t *out_face_mask) {
  if (out_face_mask) *out_face_mask = 0u;
  if (point_in_expanded(x, y, &layout->menu_btn, 2.0f)) return DP_TOUCH_TGT_MENU;
  if (!layout->controls_visible) return DP_TOUCH_TGT_NONE;

  /* Test Select/Start and shoulders first so nearby face radial halos never steal taps on adjacent pills. */
  if (point_in_expanded(x, y, &layout->select_btn, 2.0f)) return DP_TOUCH_TGT_SELECT;
  if (point_in_expanded(x, y, &layout->start_btn, 2.0f)) return DP_TOUCH_TGT_START;

  if (point_in_expanded(x, y, &layout->lt_btn, 2.0f)) return DP_TOUCH_TGT_LT;
  if (point_in_expanded(x, y, &layout->lb_btn, 2.0f)) return DP_TOUCH_TGT_LB;
  if (point_in_expanded(x, y, &layout->rb_btn, 2.0f)) return DP_TOUCH_TGT_RB;
  if (point_in_expanded(x, y, &layout->rt_btn, 2.0f)) return DP_TOUCH_TGT_RT;

  if (layout->stick.w > 0 && layout->stick.h > 0) {
    float cx = (float)layout->stick.x + (float)layout->stick.w * 0.5f;
    float cy = (float)layout->stick.y + (float)layout->stick.h * 0.5f;
    float r = (float)layout->stick.w * 0.5f * 1.15f;
    if (hypotf(x - cx, y - cy) <= r) return DP_TOUCH_TGT_LSTICK;
  }

  if (point_in_rect(x, y, &layout->dpad)) return DP_TOUCH_TGT_DPAD;

  if (layout->face.w > 0 && layout->face.h > 0 && point_in_expanded(x, y, &layout->face, 4.0f)) {
    dp_touch_target primary = DP_TOUCH_TGT_NONE;
    uint32_t fmask = eval_face_buttons(layout, x, y, &primary);
    if (fmask != 0u && primary != DP_TOUCH_TGT_NONE) {
      if (out_face_mask) *out_face_mask = fmask;
      return primary;
    }
  }
  return DP_TOUCH_TGT_NONE;
}

void dp_touch_ui_handle_pointer(
  dp_touch_ui *ui,
  const dp_touch_layout *layout,
  uint64_t finger_id,
  float x,
  float y,
  dp_touch_event_kind kind
) {
  if (!ui || !layout) return;
  /* the same place in the buttons' own pixels: `x` and `y` stay in the window's, as the game's picture is */
  const float k = layout->scale > 0.0f ? layout->scale : 1.0f;
  const float bx = x / k;
  const float by = y / k;

  int slot = -1;
  int free_slot = -1;
  for (uint32_t i = 0u; i < DP_TOUCH_MAX_FINGERS; i++) {
    if (ui->fingers[i].active && ui->fingers[i].finger_id == finger_id) {
      slot = (int)i;
      break;
    }
    if (!ui->fingers[i].active && free_slot < 0) free_slot = (int)i;
  }

  if (kind == DP_TOUCH_UP || kind == DP_TOUCH_CANCEL) {
    if (slot >= 0) {
      dp_touch_finger *f = &ui->fingers[slot];
      if (kind == DP_TOUCH_UP && f->target == DP_TOUCH_TGT_MENU) {
        dp_touch_rect menu_hit = {
          layout->menu_btn.x - 2, layout->menu_btn.y - 2,
          layout->menu_btn.w + 4, layout->menu_btn.h + 4
        };
        if (point_in_rect(bx, by, &menu_hit)) ui->menu_pressed = 1;
      }
      memset(f, 0, sizeof *f);
    }
    recompute_held_state(ui, layout);
    return;
  }

  if (kind == DP_TOUCH_DOWN) {
    if (slot < 0) slot = free_slot;
    if (slot < 0) return;

    uint32_t down_face_mask = 0u;
    dp_touch_target tgt = hit_test_controls(layout, bx, by, &down_face_mask);
    if (tgt == DP_TOUCH_TGT_NONE && ui->has_game_touch &&
        layout->screen_rect.w > 0 && layout->screen_rect.h > 0 &&
        point_in_rect(x, y, &layout->screen_rect)) {
      int gx = (int)floorf((x - (float)layout->screen_rect.x) * (float)ui->game_w / (float)layout->screen_rect.w);
      int gy = (int)floorf((y - (float)layout->screen_rect.y) * (float)ui->game_h / (float)layout->screen_rect.h);
      int tx = gx - ui->game_touch_x;
      int ty = gy - ui->game_touch_y;
      if (tx >= 0 && tx < ui->game_touch_w && ty >= 0 && ty < ui->game_touch_h) {
        int already = 0;
        for (uint32_t i = 0u; i < DP_TOUCH_MAX_FINGERS; i++) {
          if (ui->fingers[i].active && ui->fingers[i].target == DP_TOUCH_TGT_GAME_SCREEN) {
            already = 1;
            break;
          }
        }
        if (!already) tgt = DP_TOUCH_TGT_GAME_SCREEN;
      }
    }

    if (tgt == DP_TOUCH_TGT_NONE) return;
    dp_touch_finger *f = &ui->fingers[slot];
    memset(f, 0, sizeof *f);
    f->active = 1;
    f->finger_id = finger_id;
    f->target = tgt;
    f->last_x = x;
    f->last_y = y;
    if (tgt == DP_TOUCH_TGT_DPAD) {
      float cx = (float)layout->dpad.x + (float)layout->dpad.w * 0.5f;
      float cy = (float)layout->dpad.y + (float)layout->dpad.h * 0.5f;
      f->dpad_mask = dp_touch_eval_dpad(bx - cx, by - cy, (float)layout->dpad.w);
    } else if (is_face_target(tgt)) {
      f->face_mask = down_face_mask ? down_face_mask : pad_bit(pad_code_for_target(tgt));
    }
    recompute_held_state(ui, layout);
    return;
  }

  /* DP_TOUCH_MOVE */
  if (slot < 0) return;
  dp_touch_finger *f = &ui->fingers[slot];
  f->last_x = x;
  f->last_y = y;
  if (f->target == DP_TOUCH_TGT_DPAD) {
    float cx = (float)layout->dpad.x + (float)layout->dpad.w * 0.5f;
    float cy = (float)layout->dpad.y + (float)layout->dpad.h * 0.5f;
    f->dpad_mask = dp_touch_eval_dpad(bx - cx, by - cy, (float)layout->dpad.w);
  } else if (f->target == DP_TOUCH_TGT_LSTICK || f->target == DP_TOUCH_TGT_GAME_SCREEN) {
    /* Stick and game-screen touch stay tracked until finger lifts. */
  } else if (is_face_target(f->target)) {
    if (!layout->controls_visible || !point_in_expanded(bx, by, &layout->face, DP_TOUCH_FACE_OUTER_MARGIN)) {
      /* Sliding past the generous outer margin releases face buttons cleanly so none stick held. */
      memset(f, 0, sizeof *f);
    } else {
      dp_touch_target primary = DP_TOUCH_TGT_NONE;
      uint32_t hit = eval_face_buttons(layout, bx, by, &primary);
      if (hit != 0u) {
        f->face_mask = hit;
        if (primary != DP_TOUCH_TGT_NONE) f->target = primary;
      }
    }
  } else {
    /* Release non-D-pad pill buttons cleanly when sliding past their generous outer margin. */
    const dp_touch_rect *r = rect_for_single_target(layout, f->target);
    if (r && !point_in_expanded(bx, by, r, DP_TOUCH_BTN_OUTER_MARGIN)) {
      memset(f, 0, sizeof *f);
    }
  }
  recompute_held_state(ui, layout);
}

static void add_to_trail(dp_touch_pull *p, float x, float y, uint64_t now_ms) {
  if (p->trail_count == DP_TOUCH_PULL_TRAIL) {
    memmove(&p->trail[0], &p->trail[1], sizeof p->trail - sizeof p->trail[0]);
    p->trail_count--;
  }
  p->trail[p->trail_count].x = x;
  p->trail[p->trail_count].y = y;
  p->trail[p->trail_count].ms = now_ms;
  p->trail_count++;
}

/* The rows go on as fast as the finger went in its last moments. */
static void start_glide(dp_touch_pull *p, uint64_t now_ms) {
  const uint32_t n = p->trail_count;
  if (n < 2u || now_ms > p->trail[n - 1u].ms + DP_PULL_STILL_MS) return;
  uint32_t first = n - 1u;
  while (first > 0u && p->trail[first - 1u].ms + DP_PULL_TRAIL_MS >= p->trail[n - 1u].ms) first--;
  /* places told all at once say nothing of how fast it went from one to the other */
  const float ms = (float)(p->trail[n - 1u].ms - p->trail[first].ms);
  if (ms <= 0.0f) return;
  const float vx = p->along_x ? (p->trail[first].x - p->trail[n - 1u].x) / ms : 0.0f;
  const float vy = p->along_y ? (p->trail[first].y - p->trail[n - 1u].y) / ms : 0.0f;
  const float v = sqrtf(vx * vx + vy * vy);
  if (v < DP_GLIDE_START) return;
  const float k = v > DP_GLIDE_MOST ? DP_GLIDE_MOST / v : 1.0f;
  p->speed_x = vx * k;
  p->speed_y = vy * k;
  p->glide_ms = now_ms;
}

static int is_gliding(const dp_touch_pull *p) {
  return p->speed_x != 0.0f || p->speed_y != 0.0f;
}

void dp_touch_pull_stop(dp_touch_pull *pull) {
  if (!pull) return;
  pull->speed_x = pull->speed_y = 0.0f;
}

void dp_touch_pull_upright(dp_touch_pull *pull) {
  if (!pull) return;
  pull->along_x = 0;
  pull->due_x = pull->speed_x = 0.0f;
}

void dp_touch_pull_hold(dp_touch_pull *pull) {
  if (!pull) return;
  pull->held = pull->down;
  pull->due_x = pull->due_y = 0.0f;
  dp_touch_pull_stop(pull);
}

void dp_touch_pull_pointer(dp_touch_pull *pull, uint64_t finger_id, float x, float y, dp_touch_event_kind kind, uint64_t now_ms) {
  if (!pull) return;
  if (kind == DP_TOUCH_DOWN) {
    if (pull->down) {
      pull->no_tap = 1;
      return;
    }
    const int stops = is_gliding(pull), tapped = pull->tapped;
    const float due_x = pull->due_x, due_y = pull->due_y;
    memset(pull, 0, sizeof *pull);
    pull->tapped = tapped;
    pull->due_x = due_x;
    pull->due_y = due_y;
    pull->down = pull->landed = 1;
    pull->no_tap = stops;
    pull->finger_id = finger_id;
    pull->from_x = pull->x = x;
    pull->from_y = pull->y = y;
    add_to_trail(pull, x, y, now_ms);
    return;
  }
  if (!pull->down || pull->finger_id != finger_id) return;

  if (x != pull->x || y != pull->y) {
    float dx = pull->x - x, dy = pull->y - y;
    if (!pull->pulled) {
      const float fx = pull->from_x - x, fy = pull->from_y - y;
      const float far = sqrtf(fx * fx + fy * fy);
      dx = dy = 0.0f;
      if (far > DP_PULL_SLOP) {
        /* the rows start from under the finger, without a jump over what it took to tell */
        const float ax = fabsf(fx), ay = fabsf(fy), past = (far - DP_PULL_SLOP) / far;
        pull->pulled = 1;
        pull->along_x = ay < DP_PULL_STRAIGHT * ax;
        pull->along_y = ax < DP_PULL_STRAIGHT * ay;
        dx = fx * past;
        dy = fy * past;
      }
    }
    if (pull->pulled && !pull->held) {
      if (pull->along_x) pull->due_x += dx;
      if (pull->along_y) pull->due_y += dy;
    }
    pull->x = x;
    pull->y = y;
    add_to_trail(pull, x, y, now_ms);
  }

  if (kind == DP_TOUCH_UP || kind == DP_TOUCH_CANCEL) {
    pull->down = 0;
    if (kind == DP_TOUCH_UP && !pull->pulled && !pull->no_tap) pull->tapped = 1;
    if (kind == DP_TOUCH_UP && pull->pulled && !pull->held) start_glide(pull, now_ms);
  }
}

/* The whole pixels of `due`, which keeps the rest. */
static int take_whole(float *due) {
  const int whole = (int)*due;
  *due -= (float)whole;
  return whole;
}

void dp_touch_pull_step(dp_touch_pull *pull, uint64_t now_ms, dp_touch_pull_news *out) {
  if (out) memset(out, 0, sizeof *out);
  if (!pull) return;
  if (is_gliding(pull) && now_ms > pull->glide_ms) {
    const float left = expf(-(float)(now_ms - pull->glide_ms) / DP_GLIDE_MS);
    pull->due_x += pull->speed_x * DP_GLIDE_MS * (1.0f - left);
    pull->due_y += pull->speed_y * DP_GLIDE_MS * (1.0f - left);
    pull->speed_x *= left;
    pull->speed_y *= left;
    pull->glide_ms = now_ms;
    if (fabsf(pull->speed_x) < DP_GLIDE_END && fabsf(pull->speed_y) < DP_GLIDE_END) dp_touch_pull_stop(pull);
  }
  const int sx = take_whole(&pull->due_x), sy = take_whole(&pull->due_y);
  if (out) {
    out->landed = pull->landed;
    out->tapped = pull->tapped;
    out->scroll_x = sx;
    out->scroll_y = sy;
  }
  pull->landed = pull->tapped = 0;
}

int dp_touch_ui_step_input(
  dp_touch_ui *ui,
  const dp_console_controls *controls,
  dp_input *out_input
) {
  if (!ui) return 0;
  int menu_fire = ui->menu_pressed ? 1 : 0;
  ui->menu_pressed = 0;

  uint32_t raw = ui->held_pad_mask;
  int sel_raw = (raw & pad_bit(DP_PAD_BACK)) ? 1 : 0;
  int st_raw = (raw & pad_bit(DP_PAD_START)) ? 1 : 0;
  int a_raw = (raw & pad_bit(DP_PAD_A)) ? 1 : 0;
  int b_raw = (raw & pad_bit(DP_PAD_B)) ? 1 : 0;

  int combo = (sel_raw && st_raw && !(a_raw && b_raw));
  if (combo) {
    if (!ui->combo_triggered) {
      menu_fire = 1;
      ui->combo_triggered = 1;
    }
    ui->select_spent = 1;
    ui->start_spent = 1;
    ui->select_wait = 0;
    ui->start_wait = 0;
  } else {
    ui->combo_triggered = 0;
    if (!sel_raw) {
      ui->select_spent = 0;
      ui->select_wait = 0;
    }
    if (!st_raw) {
      ui->start_spent = 0;
      ui->start_wait = 0;
    }
  }

  int sel_emit = 0;
  int st_emit = 0;
  if (!ui->select_spent && sel_raw) {
    if (ui->select_wait < DP_TOUCH_COMBO_WAIT) ui->select_wait++;
    else sel_emit = 1;
  }
  if (!ui->start_spent && st_raw) {
    if (ui->start_wait < DP_TOUCH_COMBO_WAIT) ui->start_wait++;
    else st_emit = 1;
  }

  uint32_t eff = raw & ~(pad_bit(DP_PAD_BACK) | pad_bit(DP_PAD_START));
  if (sel_emit) eff |= pad_bit(DP_PAD_BACK);
  if (st_emit) eff |= pad_bit(DP_PAD_START);

  if (out_input) {
    if (controls) {
      uint32_t count = controls->button_count < DP_CONTROLS_MAX_BUTTONS ? controls->button_count : DP_CONTROLS_MAX_BUTTONS;
      for (uint32_t i = 0u; i < count && i < 31u; i++) {
        dp_pad_code p = controls->buttons[i].pad;
        if (p != DP_PAD_NONE && (eff & pad_bit(p))) {
          uint32_t bit = dp_controls_button_bit(controls->console_id, controls->buttons[i].name, i);
          if (bit < 32u) out_input->buttons |= (1u << bit);
        }
      }
    }
    if (eff & pad_bit(DP_PAD_LT)) out_input->trigger_l = 255u;
    if (eff & pad_bit(DP_PAD_RT)) out_input->trigger_r = 255u;
    if (ui->stick_held) {
      int lx = (int)lrintf(ui->stick_x * 32767.0f);
      int ly = (int)lrintf(ui->stick_y * 32767.0f);
      out_input->left_x = (int16_t)clamp_int(lx, -32767, 32767);
      out_input->left_y = (int16_t)clamp_int(ly, -32767, 32767);
    }
    if (ui->screen_touch_down) {
      out_input->touch_down = 1;
      out_input->touch_x = ui->screen_touch_x;
      out_input->touch_y = ui->screen_touch_y;
    }
  }

  return menu_fire;
}

/* ---------------- Pixel Rendering (Solid First, Single Alpha Composite) ---------------- */

static uint32_t blend_pixel(uint32_t dst, uint32_t src, uint32_t alpha255) {
  if (alpha255 == 0u) return dst;
  if ((dst >> 24) == 0u) return (src & 0x00FFFFFFu) | (alpha255 << 24);
  if (alpha255 >= 255u) return src | 0xFF000000u;
  uint32_t inv = 255u - alpha255;
  uint32_t r = (((src & 0xFFu) * alpha255) + ((dst & 0xFFu) * inv) + 127u) / 255u;
  uint32_t g = ((((src >> 8) & 0xFFu) * alpha255) + (((dst >> 8) & 0xFFu) * inv) + 127u) / 255u;
  uint32_t b = ((((src >> 16) & 0xFFu) * alpha255) + (((dst >> 16) & 0xFFu) * inv) + 127u) / 255u;
  return r | (g << 8) | (b << 16) | 0xFF000000u;
}

static uint32_t scale_alpha(int opacity_pct, double factor) {
  double v = ((double)clamp_int(opacity_pct, DP_TOUCH_OPACITY_MIN, DP_TOUCH_OPACITY_MAX) / 100.0) * factor * 255.0 + 0.5;
  return (uint32_t)clamp_int((int)v, 0, 255);
}

/* 5x7 uppercase/lowercase bitmap glyphs for touch labels: A B L R S T X Y a c e l r t */
static void glyph_bits_5x7(char ch, uint8_t cols[5]) {
  static const uint8_t A[5] = {0x7E, 0x11, 0x11, 0x11, 0x7E};
  static const uint8_t B[5] = {0x7F, 0x49, 0x49, 0x49, 0x36};
  static const uint8_t L[5] = {0x7F, 0x40, 0x40, 0x40, 0x40};
  static const uint8_t R[5] = {0x7F, 0x09, 0x19, 0x29, 0x46};
  static const uint8_t S[5] = {0x46, 0x49, 0x49, 0x49, 0x31};
  static const uint8_t T[5] = {0x01, 0x01, 0x7F, 0x01, 0x01};
  static const uint8_t X[5] = {0x63, 0x14, 0x08, 0x14, 0x63};
  static const uint8_t Y[5] = {0x03, 0x04, 0x78, 0x04, 0x03};
  static const uint8_t a[5] = {0x20, 0x54, 0x54, 0x54, 0x78};
  static const uint8_t c[5] = {0x38, 0x44, 0x44, 0x44, 0x20};
  static const uint8_t e[5] = {0x38, 0x54, 0x54, 0x54, 0x18};
  static const uint8_t l[5] = {0x00, 0x41, 0x7F, 0x40, 0x00};
  static const uint8_t r[5] = {0x7C, 0x08, 0x04, 0x04, 0x08};
  static const uint8_t t[5] = {0x04, 0x3F, 0x44, 0x40, 0x20};
  static const uint8_t sp[5] = {0, 0, 0, 0, 0};
  const uint8_t *src = sp;
  switch (ch) {
    case 'A': src = A; break; case 'B': src = B; break; case 'L': src = L; break;
    case 'R': src = R; break; case 'S': src = S; break; case 'T': src = T; break;
    case 'X': src = X; break; case 'Y': src = Y; break; case 'a': src = a; break;
    case 'c': src = c; break; case 'e': src = e; break; case 'l': src = l; break;
    case 'r': src = r; break; case 't': src = t; break;
    default: break;
  }
  memcpy(cols, src, 5u);
}

static int glyph_hit_centered(int lx, int ly, int bw, int bh, const char *label, int scale) {
  if (!label || !label[0] || scale < 1) return 0;
  int len = (int)strlen(label);
  int tw = (len * 6 - 1) * scale;
  int th = 7 * scale;
  int tx = (bw - tw) / 2;
  int ty = (bh - th) / 2;
  int rx = lx - tx;
  int ry = ly - ty;
  if (rx < 0 || ry < 0 || rx >= tw || ry >= th) return 0;
  int ci = rx / (6 * scale);
  int fx = rx % (6 * scale);
  if (ci < 0 || ci >= len || fx >= 5 * scale) return 0;
  uint8_t cols[5];
  glyph_bits_5x7(label[ci], cols);
  int col = fx / scale;
  int row = ry / scale;
  return (cols[col] >> row) & 1u;
}

static void render_notched_pill(
  uint32_t *rgba,
  int fb_w,
  int fb_h,
  const dp_touch_rect *box,
  const char *label,
  int is_menu,
  int held,
  uint32_t alpha255
) {
  int ox0 = box->x - 2;
  int oy0 = box->y - 2;
  int ow = box->w + 4;
  int oh = box->h + 4;

  int x0 = clamp_int(ox0, 0, fb_w);
  int y0 = clamp_int(oy0, 0, fb_h);
  int x1 = clamp_int(ox0 + ow, 0, fb_w);
  int y1 = clamp_int(oy0 + oh, 0, fb_h);

  uint32_t bg = held ? DP_TOUCH_COL_HELD : DP_TOUCH_COL_FILL;
  uint32_t ink = held ? DP_TOUCH_COL_HELD_INK : DP_TOUCH_COL_INK;

  for (int y = y0; y < y1; y++) {
    int ly = y - oy0;
    int in_y_inner = (ly >= 2 && ly < oh - 2);
    uint32_t *row = rgba + (size_t)y * (size_t)fb_w;
    for (int x = x0; x < x1; x++) {
      int lx = x - ox0;
      int in_x_inner = (lx >= 2 && lx < ow - 2);
      if (!in_x_inner && !in_y_inner) continue; /* notched 2x2 corners left empty */

      uint32_t solid = (in_x_inner && in_y_inner) ? bg : DP_TOUCH_COL_FRAME;
      if (in_x_inner && in_y_inner) {
        int ix = lx - 2;
        int iy = ly - 2;
        if (is_menu) {
          /* 18x18 three horizontal bars inside 44x44 */
          int mx = ix - 13;
          int my = iy - 13;
          if (mx >= 0 && mx < 18 &&
              ((my >= 2 && my < 4) || (my >= 8 && my < 10) || (my >= 14 && my < 16))) {
            solid = ink;
          }
        } else if (glyph_hit_centered(ix, iy, box->w, box->h, label, 2)) {
          solid = ink;
        }
      }
      row[x] = blend_pixel(row[x], solid, alpha255);
    }
  }
}

/* 5x3 pointing-up arrow scaled 3x -> 15x9 */
static int dpad_arrow_hit(int ax, int ay, int arm_w, int arm_h, int dir) {
  int gw = (dir == 0 || dir == 2) ? 15 : 9;
  int gh = (dir == 0 || dir == 2) ? 9 : 15;
  int ox = (arm_w - gw) / 2;
  int oy = (arm_h - gh) / 2;
  int rx = ax - ox;
  int ry = ay - oy;
  if (rx < 0 || ry < 0 || rx >= gw || ry >= gh) return 0;
  int sx = rx / 3;
  int sy = ry / 3;
  int ux = sx, uy = sy;
  if (dir == 1) { /* right = 90 CW of up */
    ux = sy; uy = 2 - sx;
  } else if (dir == 2) { /* down = 180 */
    ux = 4 - sx; uy = 2 - sy;
  } else if (dir == 3) { /* left = 270 CW */
    ux = 4 - sy; uy = sx;
  }
  /* Arrow row uy (0..2): tip ux==2, mid 1..3, base 0..4 */
  if (uy == 0) return ux == 2;
  if (uy == 1) return ux >= 1 && ux <= 3;
  if (uy == 2) return ux >= 0 && ux <= 4;
  return 0;
}

static int in_dpad_cross(int lx, int ly, int pad, int inset) {
  int c0 = (int)floor(0.334 * (double)pad) + inset;
  int c1 = (int)ceil(0.666 * (double)pad) - inset;
  int b0 = inset;
  int b1 = pad - inset;
  int vert = (lx >= c0 && lx < c1 && ly >= b0 && ly < b1);
  int horz = (ly >= c0 && ly < c1 && lx >= b0 && lx < b1);
  return vert || horz;
}

static void render_dpad(
  uint32_t *rgba,
  int fb_w,
  int fb_h,
  const dp_touch_layout *layout,
  uint32_t held_mask,
  uint32_t alpha255
) {
  const dp_touch_rect *r = &layout->dpad;
  int pad = r->w;
  int x0 = clamp_int(r->x, 0, fb_w);
  int y0 = clamp_int(r->y, 0, fb_h);
  int x1 = clamp_int(r->x + pad, 0, fb_w);
  int y1 = clamp_int(r->y + pad, 0, fb_h);
  int third = pad / 3;
  int two_thirds = (2 * pad) / 3;

  int held_up = (held_mask & pad_bit(DP_PAD_DPAD_UP)) ? 1 : 0;
  int held_rt = (held_mask & pad_bit(DP_PAD_DPAD_RIGHT)) ? 1 : 0;
  int held_dn = (held_mask & pad_bit(DP_PAD_DPAD_DOWN)) ? 1 : 0;
  int held_lf = (held_mask & pad_bit(DP_PAD_DPAD_LEFT)) ? 1 : 0;

  for (int y = y0; y < y1; y++) {
    int ly = y - r->y;
    uint32_t *row = rgba + (size_t)y * (size_t)fb_w;
    for (int x = x0; x < x1; x++) {
      int lx = x - r->x;
      if (!in_dpad_cross(lx, ly, pad, 0)) continue;

      uint32_t solid = DP_TOUCH_COL_FRAME;
      if (in_dpad_cross(lx, ly, pad, 2)) {
        solid = DP_TOUCH_COL_FILL;
        int col_cell = lx < third ? 0 : (lx < two_thirds ? 1 : 2);
        int row_cell = ly < third ? 0 : (ly < two_thirds ? 1 : 2);
        int dir = -1;
        int cell_x0 = 0, cell_y0 = 0, cell_w = third, cell_h = third;
        int arm_held = 0;

        if (col_cell == 1 && row_cell == 0) {
          dir = 0; cell_x0 = third; cell_y0 = 0; cell_w = two_thirds - third; cell_h = third; arm_held = held_up;
        } else if (col_cell == 2 && row_cell == 1) {
          dir = 1; cell_x0 = two_thirds; cell_y0 = third; cell_w = pad - two_thirds; cell_h = two_thirds - third; arm_held = held_rt;
        } else if (col_cell == 1 && row_cell == 2) {
          dir = 2; cell_x0 = third; cell_y0 = two_thirds; cell_w = two_thirds - third; cell_h = pad - two_thirds; arm_held = held_dn;
        } else if (col_cell == 0 && row_cell == 1) {
          dir = 3; cell_x0 = 0; cell_y0 = third; cell_w = third; cell_h = two_thirds - third; arm_held = held_lf;
        }

        if (dir >= 0) {
          int mx = lx - cell_x0;
          int my = ly - cell_y0;
          if (mx >= 4 && mx < cell_w - 4 && my >= 4 && my < cell_h - 4) {
            if (arm_held) solid = DP_TOUCH_COL_HELD;
            if (dpad_arrow_hit(mx - 4, my - 4, cell_w - 8, cell_h - 8, dir)) {
              solid = arm_held ? DP_TOUCH_COL_HELD_INK : DP_TOUCH_COL_INK;
            }
          }
        }
      }
      row[x] = blend_pixel(row[x], solid, alpha255);
    }
  }
}

/* Matches kit.css --circle 20-vertex stepped pixel circle polygon. */
static int in_stepped_circle(int lx, int ly, int size) {
  if (lx < 0 || ly < 0 || lx >= size || ly >= size) return 0;
  double u = ((double)lx + 0.5) / (double)size;
  double v = ((double)ly + 0.5) / (double)size;
  if (u > 0.5) u = 1.0 - u;
  if (v > 0.5) v = 1.0 - v;
  /* Quadrant corners trimmed by 3 steps: (0.25, 0), (0.125, 0.125), (0, 0.25) */
  if (u < 0.125 && v < 0.25) return 0;
  if (v < 0.125 && u < 0.25) return 0;
  return 1;
}

static void render_face_button(
  uint32_t *rgba,
  int fb_w,
  int fb_h,
  const dp_touch_rect *r,
  const char *label,
  uint32_t letter_col,
  int held,
  uint32_t alpha255
) {
  int x0 = clamp_int(r->x, 0, fb_w);
  int y0 = clamp_int(r->y, 0, fb_h);
  int x1 = clamp_int(r->x + r->w, 0, fb_w);
  int y1 = clamp_int(r->y + r->h, 0, fb_h);
  uint32_t bg = held ? DP_TOUCH_COL_HELD : DP_TOUCH_COL_FILL;
  uint32_t ink = held ? DP_TOUCH_COL_HELD_INK : letter_col;
  int inner_sz = r->w - 6;

  for (int y = y0; y < y1; y++) {
    int ly = y - r->y;
    uint32_t *row = rgba + (size_t)y * (size_t)fb_w;
    for (int x = x0; x < x1; x++) {
      int lx = x - r->x;
      if (!in_stepped_circle(lx, ly, r->w)) continue;
      uint32_t solid = DP_TOUCH_COL_FRAME;
      if (inner_sz > 0 && in_stepped_circle(lx - 3, ly - 3, inner_sz)) {
        solid = glyph_hit_centered(lx, ly, r->w, r->h, label, 2) ? ink : bg;
      }
      row[x] = blend_pixel(row[x], solid, alpha255);
    }
  }
}

static void render_virtual_stick(
  uint32_t *rgba,
  int fb_w,
  int fb_h,
  const dp_touch_rect *r,
  float stick_x,
  float stick_y,
  int held,
  uint32_t alpha255
) {
  if (!r || r->w <= 0 || r->h <= 0) return;
  int x0 = clamp_int(r->x, 0, fb_w);
  int y0 = clamp_int(r->y, 0, fb_h);
  int x1 = clamp_int(r->x + r->w, 0, fb_w);
  int y1 = clamp_int(r->y + r->h, 0, fb_h);
  int inner_sz = r->w - 6;
  int nub_sz = (int)(0.44 * (double)r->w + 0.5);
  if (nub_sz < 24) nub_sz = 24;
  float travel = (float)(r->w - nub_sz) * 0.42f;
  int nub_x = (r->w - nub_sz) / 2 + (int)lrintf(stick_x * travel);
  int nub_y = (r->h - nub_sz) / 2 + (int)lrintf(stick_y * travel);
  int nub_in = nub_sz - 6;
  uint32_t nub_col = held ? DP_TOUCH_COL_HELD : DP_TOUCH_COL_INK;

  for (int y = y0; y < y1; y++) {
    int ly = y - r->y;
    uint32_t *row = rgba + (size_t)y * (size_t)fb_w;
    for (int x = x0; x < x1; x++) {
      int lx = x - r->x;
      int in_ring = in_stepped_circle(lx, ly, r->w);
      int nx = lx - nub_x;
      int ny = ly - nub_y;
      int in_nub = in_stepped_circle(nx, ny, nub_sz);
      if (!in_ring && !in_nub) continue;

      uint32_t solid = DP_TOUCH_COL_FRAME;
      if (in_nub) {
        if (nub_in > 0 && in_stepped_circle(nx - 3, ny - 3, nub_in)) solid = nub_col;
      } else if (inner_sz > 0 && in_stepped_circle(lx - 3, ly - 3, inner_sz)) {
        solid = DP_TOUCH_COL_FILL;
        int mid = r->w / 2;
        if ((abs(lx - mid) <= 1 && abs(ly - mid) <= 5) || (abs(ly - mid) <= 1 && abs(lx - mid) <= 5)) {
          solid = DP_TOUCH_COL_FRAME;
        }
      }
      row[x] = blend_pixel(row[x], solid, alpha255);
    }
  }
}

void dp_touch_ui_render_rgba(
  const dp_touch_ui *ui,
  const dp_touch_layout *layout,
  uint32_t *rgba,
  int width,
  int height
) {
  if (!ui || !layout || !rgba || width <= 0 || height <= 0) return;

  int op = dp_touch_clamp_opacity(ui->opacity);
  uint32_t menu_alpha = scale_alpha(op, 0.70);
  render_notched_pill(rgba, width, height, &layout->menu_btn, NULL, 1, ui->menu_held, menu_alpha);

  if (!layout->controls_visible) return;

  uint32_t normal_alpha = scale_alpha(op, 1.0);
  uint32_t cover_alpha = scale_alpha(op, 0.65);

  if (layout->dpad.w > 0 && layout->dpad.h > 0) {
    render_dpad(rgba, width, height, layout, ui->held_pad_mask,
                layout->dpad_covers ? cover_alpha : normal_alpha);
  }

  if (layout->stick.w > 0 && layout->stick.h > 0) {
    render_virtual_stick(rgba, width, height, &layout->stick, ui->stick_x, ui->stick_y,
                         ui->stick_held, layout->stick_covers ? cover_alpha : normal_alpha);
  }

  uint32_t l_alpha = layout->left_shoulders_covers ? cover_alpha : normal_alpha;
  if (layout->lt_btn.w > 0 && layout->lt_btn.h > 0) {
    render_notched_pill(rgba, width, height, &layout->lt_btn,
                        layout->lt_label[0] ? layout->lt_label : "LT", 0,
                        (ui->held_pad_mask & pad_bit(DP_PAD_LT)) ? 1 : 0, l_alpha);
  }
  if (layout->lb_btn.w > 0 && layout->lb_btn.h > 0) {
    render_notched_pill(rgba, width, height, &layout->lb_btn,
                        layout->lb_label[0] ? layout->lb_label : "LB", 0,
                        (ui->held_pad_mask & pad_bit(DP_PAD_LB)) ? 1 : 0, l_alpha);
  }

  uint32_t r_alpha = layout->right_shoulders_covers ? cover_alpha : normal_alpha;
  if (layout->rb_btn.w > 0 && layout->rb_btn.h > 0) {
    render_notched_pill(rgba, width, height, &layout->rb_btn,
                        layout->rb_label[0] ? layout->rb_label : "RB", 0,
                        (ui->held_pad_mask & pad_bit(DP_PAD_RB)) ? 1 : 0, r_alpha);
  }
  if (layout->rt_btn.w > 0 && layout->rt_btn.h > 0) {
    render_notched_pill(rgba, width, height, &layout->rt_btn,
                        layout->rt_label[0] ? layout->rt_label : "RT", 0,
                        (ui->held_pad_mask & pad_bit(DP_PAD_RT)) ? 1 : 0, r_alpha);
  }

  if (layout->select_btn.w > 0 && layout->select_btn.h > 0) {
    render_notched_pill(rgba, width, height, &layout->select_btn, "Select", 0,
                        (ui->held_pad_mask & pad_bit(DP_PAD_BACK)) ? 1 : 0,
                        layout->select_covers ? cover_alpha : normal_alpha);
  }
  if (layout->start_btn.w > 0 && layout->start_btn.h > 0) {
    render_notched_pill(rgba, width, height, &layout->start_btn, "Start", 0,
                        (ui->held_pad_mask & pad_bit(DP_PAD_START)) ? 1 : 0,
                        layout->start_covers ? cover_alpha : normal_alpha);
  }

  uint32_t face_alpha = layout->face_covers ? cover_alpha : normal_alpha;
  if (layout->y_btn.w > 0 && layout->y_btn.h > 0) {
    render_face_button(rgba, width, height, &layout->y_btn, "Y", DP_TOUCH_COL_Y,
                       (ui->held_pad_mask & pad_bit(DP_PAD_Y)) ? 1 : 0, face_alpha);
  }
  if (layout->x_btn.w > 0 && layout->x_btn.h > 0) {
    render_face_button(rgba, width, height, &layout->x_btn, "X", DP_TOUCH_COL_X,
                       (ui->held_pad_mask & pad_bit(DP_PAD_X)) ? 1 : 0, face_alpha);
  }
  if (layout->b_btn.w > 0 && layout->b_btn.h > 0) {
    render_face_button(rgba, width, height, &layout->b_btn, "B", DP_TOUCH_COL_B,
                       (ui->held_pad_mask & pad_bit(DP_PAD_B)) ? 1 : 0, face_alpha);
  }
  if (layout->a_btn.w > 0 && layout->a_btn.h > 0) {
    render_face_button(rgba, width, height, &layout->a_btn, "A", DP_TOUCH_COL_A,
                       (ui->held_pad_mask & pad_bit(DP_PAD_A)) ? 1 : 0, face_alpha);
  }
}

/*
 * On-screen Xbox touch controls drawn as dreamports.net draws them
 * (kit/gba/ui/touch.js, kit/gba/input.js, kit/gba/styles/kit.css).
 * Pure C11, MIT licensed, zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "touch_ui.h"
#include "setup_ui.h"
#include "tokens.h"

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
  ui->stick_dir_was = 0;
  ui->press_pending = 0;
}

int dp_touch_ui_take_press(dp_touch_ui *ui) {
  if (!ui || !ui->press_pending) return 0;
  ui->press_pending = 0;
  return 1;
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
     top-left in portrait, directly below top-left Select in landscape so it never overlaps Select or the centered game. */
  if (out->portrait) {
    out->menu_btn = (dp_touch_rect){ edge_left + 2, edge_top + 2, 44, 44 };
  } else {
    out->menu_btn = (dp_touch_rect){ edge_left + 2, edge_top + 38, 44, 44 };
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

  /* A press is a button bit that wasn't held before, or the stick first leaving the middle; holding and letting go
     are not presses, and the stick moving between directions doesn't tick again until it goes back to the middle. */
  const uint32_t stick_dirs = pad_bit(DP_PAD_LSTICK_LEFT) | pad_bit(DP_PAD_LSTICK_RIGHT) |
                              pad_bit(DP_PAD_LSTICK_UP) | pad_bit(DP_PAD_LSTICK_DOWN);
  const uint32_t new_no_stick = mask & ~stick_dirs;
  const uint32_t old_no_stick = ui->held_pad_mask & ~stick_dirs;
  const int stick_now = (mask & stick_dirs) != 0u;
  if ((new_no_stick & ~old_no_stick) != 0u || (stick_now && !ui->stick_dir_was)) ui->press_pending = 1;
  ui->stick_dir_was = stick_now;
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

/* 5x7 bitmap glyphs for touch labels and editor HUD (ASCII + middle dot '\xB7'). */
static void glyph_bits_5x7(unsigned char ch, uint8_t cols[5]) {
  static const uint8_t A[5] = {0x7E, 0x11, 0x11, 0x11, 0x7E};
  static const uint8_t B[5] = {0x7F, 0x49, 0x49, 0x49, 0x36};
  static const uint8_t C[5] = {0x3E, 0x41, 0x41, 0x41, 0x22};
  static const uint8_t D[5] = {0x7F, 0x41, 0x41, 0x22, 0x1C};
  static const uint8_t E[5] = {0x7F, 0x49, 0x49, 0x49, 0x41};
  static const uint8_t F[5] = {0x7F, 0x09, 0x09, 0x09, 0x01};
  static const uint8_t G[5] = {0x3E, 0x41, 0x49, 0x49, 0x7A};
  static const uint8_t H[5] = {0x7F, 0x08, 0x08, 0x08, 0x7F};
  static const uint8_t I[5] = {0x00, 0x41, 0x7F, 0x41, 0x00};
  static const uint8_t J[5] = {0x20, 0x40, 0x41, 0x3F, 0x01};
  static const uint8_t K[5] = {0x7F, 0x08, 0x14, 0x22, 0x41};
  static const uint8_t L[5] = {0x7F, 0x40, 0x40, 0x40, 0x40};
  static const uint8_t M[5] = {0x7F, 0x02, 0x0C, 0x02, 0x7F};
  static const uint8_t N[5] = {0x7F, 0x04, 0x08, 0x10, 0x7F};
  static const uint8_t O[5] = {0x3E, 0x41, 0x41, 0x41, 0x3E};
  static const uint8_t P[5] = {0x7F, 0x09, 0x09, 0x09, 0x06};
  static const uint8_t Q[5] = {0x3E, 0x41, 0x51, 0x21, 0x5E};
  static const uint8_t R[5] = {0x7F, 0x09, 0x19, 0x29, 0x46};
  static const uint8_t S[5] = {0x46, 0x49, 0x49, 0x49, 0x31};
  static const uint8_t T[5] = {0x01, 0x01, 0x7F, 0x01, 0x01};
  static const uint8_t U[5] = {0x3F, 0x40, 0x40, 0x40, 0x3F};
  static const uint8_t V[5] = {0x1F, 0x20, 0x40, 0x20, 0x1F};
  static const uint8_t W[5] = {0x3F, 0x40, 0x38, 0x40, 0x3F};
  static const uint8_t X[5] = {0x63, 0x14, 0x08, 0x14, 0x63};
  static const uint8_t Y[5] = {0x03, 0x04, 0x78, 0x04, 0x03};
  static const uint8_t Z[5] = {0x61, 0x51, 0x49, 0x45, 0x43};
  static const uint8_t a[5] = {0x20, 0x54, 0x54, 0x54, 0x78};
  static const uint8_t b[5] = {0x7F, 0x48, 0x44, 0x44, 0x38};
  static const uint8_t c[5] = {0x38, 0x44, 0x44, 0x44, 0x20};
  static const uint8_t d[5] = {0x38, 0x44, 0x44, 0x48, 0x7F};
  static const uint8_t e[5] = {0x38, 0x54, 0x54, 0x54, 0x18};
  static const uint8_t f[5] = {0x08, 0x7E, 0x09, 0x01, 0x02};
  static const uint8_t g[5] = {0x0C, 0x52, 0x52, 0x52, 0x3E};
  static const uint8_t h[5] = {0x7F, 0x08, 0x04, 0x04, 0x78};
  static const uint8_t gi[5] = {0x00, 0x44, 0x7D, 0x40, 0x00};
  static const uint8_t j[5] = {0x20, 0x40, 0x44, 0x3D, 0x00};
  static const uint8_t k[5] = {0x7F, 0x10, 0x28, 0x44, 0x00};
  static const uint8_t l[5] = {0x00, 0x41, 0x7F, 0x40, 0x00};
  static const uint8_t m[5] = {0x7C, 0x04, 0x18, 0x04, 0x78};
  static const uint8_t n[5] = {0x7C, 0x08, 0x04, 0x04, 0x78};
  static const uint8_t o[5] = {0x38, 0x44, 0x44, 0x44, 0x38};
  static const uint8_t p[5] = {0x7C, 0x14, 0x14, 0x14, 0x08};
  static const uint8_t q[5] = {0x08, 0x14, 0x14, 0x18, 0x7C};
  static const uint8_t r[5] = {0x7C, 0x08, 0x04, 0x04, 0x08};
  static const uint8_t s[5] = {0x48, 0x54, 0x54, 0x54, 0x20};
  static const uint8_t t[5] = {0x04, 0x3F, 0x44, 0x40, 0x20};
  static const uint8_t u[5] = {0x3C, 0x40, 0x40, 0x20, 0x7C};
  static const uint8_t v[5] = {0x1C, 0x20, 0x40, 0x20, 0x1C};
  static const uint8_t w[5] = {0x3C, 0x40, 0x30, 0x40, 0x3C};
  static const uint8_t x[5] = {0x44, 0x28, 0x10, 0x28, 0x44};
  static const uint8_t y[5] = {0x0C, 0x50, 0x50, 0x50, 0x3C};
  static const uint8_t z[5] = {0x44, 0x64, 0x54, 0x4C, 0x44};
  static const uint8_t d0[5] = {0x3E, 0x51, 0x49, 0x45, 0x3E};
  static const uint8_t d1[5] = {0x00, 0x42, 0x7F, 0x40, 0x00};
  static const uint8_t d2[5] = {0x42, 0x61, 0x51, 0x49, 0x46};
  static const uint8_t d3[5] = {0x21, 0x41, 0x45, 0x4B, 0x31};
  static const uint8_t d4[5] = {0x18, 0x14, 0x12, 0x7F, 0x10};
  static const uint8_t d5[5] = {0x27, 0x45, 0x45, 0x45, 0x39};
  static const uint8_t d6[5] = {0x3C, 0x4A, 0x49, 0x49, 0x30};
  static const uint8_t d7[5] = {0x01, 0x71, 0x09, 0x05, 0x03};
  static const uint8_t d8[5] = {0x36, 0x49, 0x49, 0x49, 0x36};
  static const uint8_t d9[5] = {0x06, 0x49, 0x49, 0x29, 0x1E};
  static const uint8_t plus[5]  = {0x08, 0x08, 0x3E, 0x08, 0x08};
  static const uint8_t minus[5] = {0x08, 0x08, 0x08, 0x08, 0x08};
  static const uint8_t pct[5]   = {0x23, 0x13, 0x08, 0x64, 0x62};
  static const uint8_t comma[5] = {0x00, 0x50, 0x30, 0x00, 0x00};
  static const uint8_t dot[5]   = {0x00, 0x60, 0x60, 0x00, 0x00};
  static const uint8_t slash[5] = {0x20, 0x10, 0x08, 0x04, 0x02};
  static const uint8_t colon[5] = {0x00, 0x36, 0x36, 0x00, 0x00};
  static const uint8_t mdot[5]  = {0x00, 0x18, 0x18, 0x00, 0x00};
  static const uint8_t sp[5] = {0, 0, 0, 0, 0};
  const uint8_t *src = sp;
  switch (ch) {
    case 'A': src = A; break; case 'B': src = B; break; case 'C': src = C; break;
    case 'D': src = D; break; case 'E': src = E; break; case 'F': src = F; break;
    case 'G': src = G; break; case 'H': src = H; break; case 'I': src = I; break;
    case 'J': src = J; break; case 'K': src = K; break; case 'L': src = L; break;
    case 'M': src = M; break; case 'N': src = N; break; case 'O': src = O; break;
    case 'P': src = P; break; case 'Q': src = Q; break; case 'R': src = R; break;
    case 'S': src = S; break; case 'T': src = T; break; case 'U': src = U; break;
    case 'V': src = V; break; case 'W': src = W; break; case 'X': src = X; break;
    case 'Y': src = Y; break; case 'Z': src = Z; break;
    case 'a': src = a; break; case 'b': src = b; break; case 'c': src = c; break;
    case 'd': src = d; break; case 'e': src = e; break; case 'f': src = f; break;
    case 'g': src = g; break; case 'h': src = h; break; case 'i': src = gi; break;
    case 'j': src = j; break; case 'k': src = k; break; case 'l': src = l; break;
    case 'm': src = m; break; case 'n': src = n; break; case 'o': src = o; break;
    case 'p': src = p; break; case 'q': src = q; break; case 'r': src = r; break;
    case 's': src = s; break; case 't': src = t; break; case 'u': src = u; break;
    case 'v': src = v; break; case 'w': src = w; break; case 'x': src = x; break;
    case 'y': src = y; break; case 'z': src = z; break;
    case '0': src = d0; break; case '1': src = d1; break; case '2': src = d2; break;
    case '3': src = d3; break; case '4': src = d4; break; case '5': src = d5; break;
    case '6': src = d6; break; case '7': src = d7; break; case '8': src = d8; break;
    case '9': src = d9; break;
    case '+': src = plus; break; case '-': src = minus; break; case '%': src = pct; break;
    case ',': src = comma; break; case '.': src = dot; break; case '/': src = slash; break;
    case ':': src = colon; break; case 0xB7u: src = mdot; break;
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
  glyph_bits_5x7((unsigned char)label[ci], cols);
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

/* ---------------- Custom Touch Layout & Interactive Layout Editor ---------------- */

static int clamp_scale_pct(int scale_pct) {
  if (scale_pct <= 0) return DP_TOUCH_SCALE_DEFAULT;
  return clamp_int(scale_pct, DP_TOUCH_SCALE_MIN, DP_TOUCH_SCALE_MAX);
}

static int adj_is_identity(const dp_touch_group_adj *a) {
  if (!a) return 1;
  return a->dx == 0 && a->dy == 0 && (a->scale_pct == 0 || a->scale_pct == DP_TOUCH_SCALE_DEFAULT);
}

void dp_touch_custom_layout_reset(dp_touch_custom_layout *custom) {
  if (!custom) return;
  for (int i = 0; i < DP_TOUCH_GRP_COUNT; i++) {
    custom->portrait[i].dx = 0;
    custom->portrait[i].dy = 0;
    custom->portrait[i].scale_pct = DP_TOUCH_SCALE_DEFAULT;
    custom->landscape[i].dx = 0;
    custom->landscape[i].dy = 0;
    custom->landscape[i].scale_pct = DP_TOUCH_SCALE_DEFAULT;
  }
}

static void transform_rect_group(
  dp_touch_rect **rects,
  int count,
  int dx,
  int dy,
  int scale_pct,
  int min_x,
  int min_y,
  int max_x,
  int max_y
) {
  int has = 0, ux0 = 0, uy0 = 0, ux1 = 0, uy1 = 0;
  for (int i = 0; i < count; i++) {
    dp_touch_rect *r = rects[i];
    if (!r || r->w <= 0 || r->h <= 0) continue;
    if (!has) {
      ux0 = r->x; uy0 = r->y; ux1 = r->x + r->w; uy1 = r->y + r->h;
      has = 1;
    } else {
      if (r->x < ux0) ux0 = r->x;
      if (r->y < uy0) uy0 = r->y;
      if (r->x + r->w > ux1) ux1 = r->x + r->w;
      if (r->y + r->h > uy1) uy1 = r->y + r->h;
    }
  }
  if (!has) return;

  float s = (float)clamp_scale_pct(scale_pct) / 100.0f;
  int avail_w = max_x - min_x;
  int avail_h = max_y - min_y;
  int uw = ux1 - ux0;
  int uh = uy1 - uy0;
  if (uw > 0 && avail_w > 0 && (float)uw * s > (float)avail_w) s = (float)avail_w / (float)uw;
  if (uh > 0 && avail_h > 0 && (float)uh * s > (float)avail_h) s = (float)avail_h / (float)uh;
  if (s < 0.25f) s = 0.25f;

  float cx = 0.5f * (float)(ux0 + ux1);
  float cy = 0.5f * (float)(uy0 + uy1);

  int nx0 = 0, ny0 = 0, nx1 = 0, ny1 = 0, nhas = 0;
  for (int i = 0; i < count; i++) {
    dp_touch_rect *r = rects[i];
    if (!r || r->w <= 0 || r->h <= 0) continue;
    float rx0 = cx + ((float)r->x - cx) * s + (float)dx;
    float ry0 = cy + ((float)r->y - cy) * s + (float)dy;
    r->x = (int)lrintf(rx0);
    r->y = (int)lrintf(ry0);
    r->w = (int)lrintf((float)r->w * s);
    r->h = (int)lrintf((float)r->h * s);
    if (r->w < 16) r->w = 16;
    if (r->h < 16) r->h = 16;
    if (!nhas) {
      nx0 = r->x; ny0 = r->y; nx1 = r->x + r->w; ny1 = r->y + r->h;
      nhas = 1;
    } else {
      if (r->x < nx0) nx0 = r->x;
      if (r->y < ny0) ny0 = r->y;
      if (r->x + r->w > nx1) nx1 = r->x + r->w;
      if (r->y + r->h > ny1) ny1 = r->y + r->h;
    }
  }

  int fix_x = 0, fix_y = 0;
  if (nx0 < min_x) fix_x = min_x - nx0;
  else if (nx1 > max_x) fix_x = max_x - nx1;
  if (ny0 < min_y) fix_y = min_y - ny0;
  else if (ny1 > max_y) fix_y = max_y - ny1;
  if (fix_x != 0 || fix_y != 0) {
    for (int i = 0; i < count; i++) {
      dp_touch_rect *r = rects[i];
      if (!r || r->w <= 0 || r->h <= 0) continue;
      r->x += fix_x;
      r->y += fix_y;
    }
  }
}

void dp_touch_ui_compute_layout_custom(
  int win_w,
  int win_h,
  float screen_step,
  const dp_touch_safe_area *safe,
  int game_w,
  int game_h,
  int controls_visible,
  const char *console_id,
  const dp_touch_custom_layout *custom,
  dp_touch_layout *out
) {
  dp_touch_ui_compute_layout_for(win_w, win_h, screen_step, safe, game_w, game_h,
                                 controls_visible, console_id, out);
  if (!out || !custom) return;
  const dp_touch_group_adj *adjs = out->portrait ? custom->portrait : custom->landscape;

  int any = 0;
  for (int g = 0; g < DP_TOUCH_GRP_COUNT; g++) {
    if (!adj_is_identity(&adjs[g])) {
      any = 1;
      break;
    }
  }
  if (!any) return;

  const float k = out->scale > 0.0f ? out->scale : 1.0f;
  int min_x = 2 + (safe ? inset_in_area(safe->left, k) : 0);
  int min_y = 2 + (safe ? inset_in_area(safe->top, k) : 0);
  int max_x = out->area_w - 2 - (safe ? inset_in_area(safe->right, k) : 0);
  int max_y = out->area_h - 2 - (safe ? inset_in_area(safe->bottom, k) : 0);
  if (max_x < min_x + 24) { min_x = 2; max_x = out->area_w - 2; }
  if (max_y < min_y + 24) { min_y = 2; max_y = out->area_h - 2; }

  if (!adj_is_identity(&adjs[DP_TOUCH_GRP_DPAD])) {
    dp_touch_rect *r[2] = { &out->dpad, &out->stick };
    transform_rect_group(r, 2, adjs[DP_TOUCH_GRP_DPAD].dx, adjs[DP_TOUCH_GRP_DPAD].dy,
                         adjs[DP_TOUCH_GRP_DPAD].scale_pct, min_x, min_y, max_x, max_y);
  }
  if (!adj_is_identity(&adjs[DP_TOUCH_GRP_FACE])) {
    dp_touch_rect *r[5] = { &out->face, &out->y_btn, &out->x_btn, &out->b_btn, &out->a_btn };
    transform_rect_group(r, 5, adjs[DP_TOUCH_GRP_FACE].dx, adjs[DP_TOUCH_GRP_FACE].dy,
                         adjs[DP_TOUCH_GRP_FACE].scale_pct, min_x, min_y, max_x, max_y);
  }
  if (!adj_is_identity(&adjs[DP_TOUCH_GRP_SHOULDERS])) {
    dp_touch_rect *rl[3] = { &out->shoulders_left, &out->lt_btn, &out->lb_btn };
    dp_touch_rect *rr[3] = { &out->shoulders_right, &out->rb_btn, &out->rt_btn };
    transform_rect_group(rl, 3, adjs[DP_TOUCH_GRP_SHOULDERS].dx, adjs[DP_TOUCH_GRP_SHOULDERS].dy,
                         adjs[DP_TOUCH_GRP_SHOULDERS].scale_pct, min_x, min_y, max_x, max_y);
    transform_rect_group(rr, 3, adjs[DP_TOUCH_GRP_SHOULDERS].dx, adjs[DP_TOUCH_GRP_SHOULDERS].dy,
                         adjs[DP_TOUCH_GRP_SHOULDERS].scale_pct, min_x, min_y, max_x, max_y);
  }
  if (!adj_is_identity(&adjs[DP_TOUCH_GRP_SYS])) {
    if (out->portrait) {
      dp_touch_rect *rs[2] = { &out->select_btn, &out->start_btn };
      transform_rect_group(rs, 2, adjs[DP_TOUCH_GRP_SYS].dx, adjs[DP_TOUCH_GRP_SYS].dy,
                           adjs[DP_TOUCH_GRP_SYS].scale_pct, min_x, min_y, max_x, max_y);
    } else {
      dp_touch_rect *r0[1] = { &out->select_btn };
      dp_touch_rect *r1[1] = { &out->start_btn };
      transform_rect_group(r0, 1, adjs[DP_TOUCH_GRP_SYS].dx, adjs[DP_TOUCH_GRP_SYS].dy,
                           adjs[DP_TOUCH_GRP_SYS].scale_pct, min_x, min_y, max_x, max_y);
      transform_rect_group(r1, 1, adjs[DP_TOUCH_GRP_SYS].dx, adjs[DP_TOUCH_GRP_SYS].dy,
                           adjs[DP_TOUCH_GRP_SYS].scale_pct, min_x, min_y, max_x, max_y);
    }
  }
  if (!adj_is_identity(&adjs[DP_TOUCH_GRP_MENU])) {
    dp_touch_rect *rm[1] = { &out->menu_btn };
    transform_rect_group(rm, 1, adjs[DP_TOUCH_GRP_MENU].dx, adjs[DP_TOUCH_GRP_MENU].dy,
                         adjs[DP_TOUCH_GRP_MENU].scale_pct, min_x, min_y, max_x, max_y);
  }
  tell_covers(out);
}

static dp_touch_rect rect_union2(const dp_touch_rect *a, const dp_touch_rect *b) {
  int ha = (a && a->w > 0 && a->h > 0);
  int hb = (b && b->w > 0 && b->h > 0);
  if (!ha && !hb) return (dp_touch_rect){ 0, 0, 0, 0 };
  if (ha && !hb) return *a;
  if (!ha && hb) return *b;
  int x0 = a->x < b->x ? a->x : b->x;
  int y0 = a->y < b->y ? a->y : b->y;
  int x1 = (a->x + a->w) > (b->x + b->w) ? (a->x + a->w) : (b->x + b->w);
  int y1 = (a->y + a->h) > (b->y + b->h) ? (a->y + a->h) : (b->y + b->h);
  return (dp_touch_rect){ x0, y0, x1 - x0, y1 - y0 };
}

static int editor_group_boxes(const dp_touch_layout *layout, int g, dp_touch_rect boxes[2]) {
  if (!layout) return 0;
  int n = 0;
  switch (g) {
    case DP_TOUCH_GRP_DPAD: {
      dp_touch_rect u = rect_union2(&layout->dpad, &layout->stick);
      if (u.w > 0 && u.h > 0) boxes[n++] = u;
      break;
    }
    case DP_TOUCH_GRP_FACE:
      if (layout->face.w > 0 && layout->face.h > 0) boxes[n++] = layout->face;
      break;
    case DP_TOUCH_GRP_SHOULDERS:
      if (layout->shoulders_left.w > 0 && layout->shoulders_left.h > 0) boxes[n++] = layout->shoulders_left;
      if (layout->shoulders_right.w > 0 && layout->shoulders_right.h > 0) boxes[n++] = layout->shoulders_right;
      break;
    case DP_TOUCH_GRP_SYS:
      if (layout->portrait) {
        dp_touch_rect u = rect_union2(&layout->select_btn, &layout->start_btn);
        if (u.w > 0 && u.h > 0) boxes[n++] = u;
      } else {
        if (layout->select_btn.w > 0 && layout->select_btn.h > 0) boxes[n++] = layout->select_btn;
        if (layout->start_btn.w > 0 && layout->start_btn.h > 0) boxes[n++] = layout->start_btn;
      }
      break;
    case DP_TOUCH_GRP_MENU:
      if (layout->menu_btn.w > 0 && layout->menu_btn.h > 0) boxes[n++] = layout->menu_btn;
      break;
    default:
      break;
  }
  return n;
}

static const char *editor_group_name(int g) {
  switch (g) {
    case DP_TOUCH_GRP_DPAD: return "D-pad";
    case DP_TOUCH_GRP_FACE: return "Face";
    case DP_TOUCH_GRP_SHOULDERS: return "Shoulders";
    case DP_TOUCH_GRP_SYS: return "Select/Start";
    case DP_TOUCH_GRP_MENU: return "Menu";
    default: return "Group";
  }
}

typedef struct editor_toolbar {
  dp_touch_rect bar;
  dp_touch_rect badge;
  dp_touch_rect btn_minus;
  dp_touch_rect scale_lbl;
  dp_touch_rect btn_plus;
  dp_touch_rect btn_reset;
  dp_touch_rect btn_done;
  int show_badge;
  int short_badge;
} editor_toolbar;

static void editor_toolbar_layout(
  const dp_touch_editor *ed,
  const dp_touch_layout *layout,
  const dp_touch_safe_area *safe,
  editor_toolbar *tb
) {
  memset(tb, 0, sizeof *tb);
  if (!ed || !layout) return;
  const float k = layout->scale > 0.0f ? layout->scale : 1.0f;
  int sa_top = safe ? inset_in_area(safe->top, k) : 0;
  int sa_bot = safe ? inset_in_area(safe->bottom, k) : 0;
  int sa_left = safe ? inset_in_area(safe->left, k) : 0;
  int sa_right = safe ? inset_in_area(safe->right, k) : 0;

  int left_bound = sa_left + 8;
  int right_bound = layout->area_w - sa_right - 8;
  if (right_bound - left_bound < 220) {
    left_bound = 4;
    right_bound = layout->area_w - 4;
  }

  /* Keep top toolbar clear of top-left Menu button when room exists to its right */
  int tb_h = 44;
  int tb_y = ed->toolbar_at_bottom ? (layout->area_h - sa_bot - 56) : (sa_top + 12);
  if (tb_y < 4) tb_y = 4;
  if (tb_y + tb_h > layout->area_h - 4) tb_y = layout->area_h - 4 - tb_h;

  int min_x = left_bound;
  if (!ed->toolbar_at_bottom && layout->menu_btn.w > 0 && layout->menu_btn.h > 0) {
    int menu_bot = layout->menu_btn.y + layout->menu_btn.h + 4;
    int menu_right = layout->menu_btn.x + layout->menu_btn.w + 6;
    if (tb_y < menu_bot && right_bound - menu_right >= 232) {
      if (min_x < menu_right) min_x = menu_right;
    }
  }

  int max_w = right_bound - min_x;
  if (max_w > 460) max_w = 460;
  int compact = max_w < 380;
  int done_w = compact ? 54 : 64;
  int reset_w = compact ? 56 : 66;
  int step_w = compact ? 26 : 30;
  int pct_w = compact ? 44 : 50;
  int gap = compact ? 6 : 8;
  int controls_w = step_w + pct_w + step_w + gap + reset_w + gap + done_w + 16;

  int badge_w = 0;
  if (max_w >= controls_w + 114) {
    tb->show_badge = 1;
    tb->short_badge = 0;
    badge_w = 108;
  } else if (max_w >= controls_w + 54) {
    tb->show_badge = 1;
    tb->short_badge = 1;
    badge_w = 48;
  }

  int tb_w = controls_w + (tb->show_badge ? (badge_w + gap) : 0);
  if (tb_w > max_w) tb_w = max_w;
  if (tb_w < 220 && layout->area_w > 8) {
    tb_w = layout->area_w - 8;
    min_x = 4;
    right_bound = layout->area_w - 4;
  }

  int tb_x = min_x + ((right_bound - min_x) - tb_w) / 2;
  if (tb_x < min_x) tb_x = min_x;
  if (tb_x + tb_w > right_bound) tb_x = right_bound - tb_w;
  tb->bar = (dp_touch_rect){ tb_x, tb_y, tb_w, tb_h };

  int bh = 30;
  int by = tb_y + (tb_h - bh) / 2;
  tb->btn_done = (dp_touch_rect){ tb_x + tb_w - 8 - done_w, by, done_w, bh };
  tb->btn_reset = (dp_touch_rect){ tb->btn_done.x - gap - reset_w, by, reset_w, bh };
  tb->btn_plus = (dp_touch_rect){ tb->btn_reset.x - gap - step_w, by, step_w, bh };
  tb->scale_lbl = (dp_touch_rect){ tb->btn_plus.x - pct_w, by, pct_w, bh };
  tb->btn_minus = (dp_touch_rect){ tb->scale_lbl.x - step_w, by, step_w, bh };
  if (tb->show_badge) {
    tb->badge = (dp_touch_rect){ tb_x + 8, by, badge_w, bh };
  }
}

static dp_touch_group_adj *editor_active_adjs(dp_touch_editor *ed, const dp_touch_layout *layout) {
  return (layout && layout->portrait) ? ed->draft.portrait : ed->draft.landscape;
}

static const dp_touch_group_adj *editor_active_adjs_c(const dp_touch_editor *ed, const dp_touch_layout *layout) {
  return (layout && layout->portrait) ? ed->draft.portrait : ed->draft.landscape;
}

static void editor_update_toolbar_flip(
  dp_touch_editor *ed,
  const dp_touch_layout *layout,
  const dp_touch_safe_area *safe,
  int has_pointer,
  float ptr_by
) {
  if (!ed || !layout) return;
  const float k = layout->scale > 0.0f ? layout->scale : 1.0f;
  int sa_top = safe ? inset_in_area(safe->top, k) : 0;
  int threshold = sa_top + 80;
  dp_touch_rect boxes[2];
  int n = editor_group_boxes(layout, ed->selected_group, boxes);
  int in_top = 0;
  for (int i = 0; i < n; i++) {
    if (boxes[i].y < threshold) {
      in_top = 1;
      break;
    }
  }
  if (!in_top && ed->dragging && has_pointer && ptr_by < (float)threshold) {
    in_top = 1;
  }
  ed->toolbar_at_bottom = in_top ? 1 : 0;
}

static void editor_reset_orientation(dp_touch_editor *ed, const dp_touch_layout *layout) {
  if (!ed) return;
  dp_touch_group_adj *adjs = editor_active_adjs(ed, layout);
  for (int i = 0; i < DP_TOUCH_GRP_COUNT; i++) {
    adjs[i].dx = 0;
    adjs[i].dy = 0;
    adjs[i].scale_pct = DP_TOUCH_SCALE_DEFAULT;
  }
}

void dp_touch_editor_init(dp_touch_editor *ed, const dp_touch_custom_layout *initial) {
  if (!ed) return;
  memset(ed, 0, sizeof *ed);
  if (initial) {
    ed->draft = *initial;
    ed->backup = *initial;
  } else {
    dp_touch_custom_layout_reset(&ed->draft);
    dp_touch_custom_layout_reset(&ed->backup);
  }
  ed->selected_group = DP_TOUCH_GRP_DPAD;
  ed->last_sound = -1;
}

void dp_touch_editor_set_safe(dp_touch_editor *ed, const dp_touch_safe_area *safe) {
  if (!ed) return;
  if (safe) ed->last_safe = *safe;
  else memset(&ed->last_safe, 0, sizeof ed->last_safe);
}

dp_touch_ed_action dp_touch_editor_pointer(
  dp_touch_editor *ed,
  const dp_touch_layout *layout,
  const dp_touch_safe_area *safe,
  uint64_t finger_id,
  float x,
  float y,
  dp_touch_event_kind kind
) {
  if (!ed || !layout) return DP_TOUCH_ED_ACT_NONE;
  ed->last_sound = -1;
  if (safe) ed->last_safe = *safe;
  const dp_touch_safe_area *eff_safe = safe ? safe : &ed->last_safe;
  if (ed->selected_group < 0 || ed->selected_group >= DP_TOUCH_GRP_COUNT) {
    ed->selected_group = DP_TOUCH_GRP_DPAD;
  }
  const float k = layout->scale > 0.0f ? layout->scale : 1.0f;
  const float bx = x / k;
  const float by = y / k;

  editor_toolbar tb;
  editor_toolbar_layout(ed, layout, eff_safe, &tb);

  ed->hover_btn = 0;
  if (point_in_rect(bx, by, &tb.btn_minus)) ed->hover_btn = 1;
  else if (point_in_rect(bx, by, &tb.btn_plus)) ed->hover_btn = 2;
  else if (point_in_rect(bx, by, &tb.btn_reset)) ed->hover_btn = 3;
  else if (point_in_rect(bx, by, &tb.btn_done)) ed->hover_btn = 4;

  dp_touch_group_adj *adjs = editor_active_adjs(ed, layout);

  if (kind == DP_TOUCH_UP || kind == DP_TOUCH_CANCEL) {
    if (ed->dragging && ed->drag_finger == finger_id) {
      ed->dragging = 0;
      ed->last_sound = DP_UI_SND_TICK;
      editor_update_toolbar_flip(ed, layout, safe, 0, 0.0f);
    }
    return DP_TOUCH_ED_ACT_NONE;
  }

  if (kind == DP_TOUCH_DOWN) {
    if (point_in_rect(bx, by, &tb.bar)) {
      dp_touch_group_adj *sel = &adjs[ed->selected_group];
      int cur_s = clamp_scale_pct(sel->scale_pct);
      if (point_in_rect(bx, by, &tb.btn_minus)) {
        int ns = clamp_int(cur_s - DP_TOUCH_SCALE_STEP, DP_TOUCH_SCALE_MIN, DP_TOUCH_SCALE_MAX);
        sel->scale_pct = ns;
        ed->last_sound = (ns != cur_s) ? DP_UI_SND_TICK : DP_UI_SND_EDGE;
        return DP_TOUCH_ED_ACT_NONE;
      }
      if (point_in_rect(bx, by, &tb.btn_plus)) {
        int ns = clamp_int(cur_s + DP_TOUCH_SCALE_STEP, DP_TOUCH_SCALE_MIN, DP_TOUCH_SCALE_MAX);
        sel->scale_pct = ns;
        ed->last_sound = (ns != cur_s) ? DP_UI_SND_TICK : DP_UI_SND_EDGE;
        return DP_TOUCH_ED_ACT_NONE;
      }
      if (point_in_rect(bx, by, &tb.btn_reset)) {
        ed->dragging = 0;
        editor_reset_orientation(ed, layout);
        ed->last_sound = DP_UI_SND_TICK;
        editor_update_toolbar_flip(ed, layout, safe, 0, 0.0f);
        return DP_TOUCH_ED_ACT_RESET;
      }
      if (point_in_rect(bx, by, &tb.btn_done)) {
        ed->dragging = 0;
        ed->last_sound = DP_UI_SND_ON;
        return DP_TOUCH_ED_ACT_DONE;
      }
      return DP_TOUCH_ED_ACT_NONE;
    }

    /* Hit-test smaller controls first so overlapping Menu/Select/Shoulders are easy to select */
    static const int HIT_ORDER[DP_TOUCH_GRP_COUNT] = {
      DP_TOUCH_GRP_MENU, DP_TOUCH_GRP_SYS, DP_TOUCH_GRP_SHOULDERS, DP_TOUCH_GRP_DPAD, DP_TOUCH_GRP_FACE
    };
    for (int i = 0; i < DP_TOUCH_GRP_COUNT; i++) {
      int g = HIT_ORDER[i];
      dp_touch_rect boxes[2];
      int n = editor_group_boxes(layout, g, boxes);
      for (int b = 0; b < n; b++) {
        if (point_in_expanded(bx, by, &boxes[b], 4.0f)) {
          ed->selected_group = g;
          ed->dragging = 1;
          ed->drag_finger = finger_id;
          ed->drag_start_x = bx;
          ed->drag_start_y = by;
          ed->drag_orig_dx = adjs[g].dx;
          ed->drag_orig_dy = adjs[g].dy;
          ed->last_sound = DP_UI_SND_MOVE;
          editor_update_toolbar_flip(ed, layout, safe, 1, by);
          return DP_TOUCH_ED_ACT_NONE;
        }
      }
    }
    return DP_TOUCH_ED_ACT_NONE;
  }

  /* DP_TOUCH_MOVE */
  if (ed->dragging && ed->drag_finger == finger_id) {
    dp_touch_group_adj *sel = &adjs[ed->selected_group];
    int step_x = (int)lrintf((bx - ed->drag_start_x) / 4.0f) * 4;
    int step_y = (int)lrintf((by - ed->drag_start_y) / 4.0f) * 4;
    sel->dx = clamp_int(ed->drag_orig_dx + step_x, -layout->area_w, layout->area_w);
    sel->dy = clamp_int(ed->drag_orig_dy + step_y, -layout->area_h, layout->area_h);
    editor_update_toolbar_flip(ed, layout, safe, 1, by);
  }
  return DP_TOUCH_ED_ACT_NONE;
}

dp_touch_ed_action dp_touch_editor_step_keys(
  dp_touch_editor *ed,
  const dp_touch_layout *layout,
  uint32_t ui_keys
) {
  if (!ed || !layout) return DP_TOUCH_ED_ACT_NONE;
  ed->last_sound = -1;
  if (ed->selected_group < 0 || ed->selected_group >= DP_TOUCH_GRP_COUNT) {
    ed->selected_group = DP_TOUCH_GRP_DPAD;
  }
  if (ui_keys == 0u) return DP_TOUCH_ED_ACT_NONE;

  if (ui_keys & DP_UI_BACK) {
    ed->draft = ed->backup;
    ed->dragging = 0;
    ed->last_sound = DP_UI_SND_CLOSE;
    return DP_TOUCH_ED_ACT_CANCEL;
  }
  if (ui_keys & (DP_UI_ACTIVATE | DP_UI_PLAY)) {
    ed->dragging = 0;
    ed->last_sound = DP_UI_SND_ON;
    return DP_TOUCH_ED_ACT_DONE;
  }
  if (ui_keys & DP_UI_SECONDARY) {
    ed->dragging = 0;
    editor_reset_orientation(ed, layout);
    ed->last_sound = DP_UI_SND_TICK;
    editor_update_toolbar_flip(ed, layout, NULL, 0, 0.0f);
    return DP_TOUCH_ED_ACT_RESET;
  }

  dp_touch_group_adj *adjs = editor_active_adjs(ed, layout);
  if (ui_keys & (DP_UI_NEXT_PANE | DP_UI_TAB_NEXT | DP_UI_TAB_PREV)) {
    int dir = (ui_keys & DP_UI_TAB_PREV) ? -1 : 1;
    for (int step = 1; step <= DP_TOUCH_GRP_COUNT; step++) {
      int cand = (ed->selected_group + dir * step + DP_TOUCH_GRP_COUNT * 2) % DP_TOUCH_GRP_COUNT;
      dp_touch_rect boxes[2];
      if (editor_group_boxes(layout, cand, boxes) > 0) {
        ed->selected_group = cand;
        ed->last_sound = DP_UI_SND_MOVE;
        editor_update_toolbar_flip(ed, layout, NULL, 0, 0.0f);
        break;
      }
    }
    return DP_TOUCH_ED_ACT_NONE;
  }

  dp_touch_group_adj *sel = &adjs[ed->selected_group];
  int moved = 0;
  if (ui_keys & DP_UI_LEFT)  { sel->dx = clamp_int(sel->dx - 4, -layout->area_w, layout->area_w); moved = 1; }
  if (ui_keys & DP_UI_RIGHT) { sel->dx = clamp_int(sel->dx + 4, -layout->area_w, layout->area_w); moved = 1; }
  if (ui_keys & DP_UI_UP)    { sel->dy = clamp_int(sel->dy - 4, -layout->area_h, layout->area_h); moved = 1; }
  if (ui_keys & DP_UI_DOWN)  { sel->dy = clamp_int(sel->dy + 4, -layout->area_h, layout->area_h); moved = 1; }
  if (moved) {
    ed->last_sound = DP_UI_SND_MOVE;
    editor_update_toolbar_flip(ed, layout, NULL, 0, 0.0f);
    return DP_TOUCH_ED_ACT_NONE;
  }

  if (ui_keys & DP_UI_PREV_PART) {
    int cur = clamp_scale_pct(sel->scale_pct);
    int ns = clamp_int(cur - DP_TOUCH_SCALE_STEP, DP_TOUCH_SCALE_MIN, DP_TOUCH_SCALE_MAX);
    sel->scale_pct = ns;
    ed->last_sound = (ns != cur) ? DP_UI_SND_TICK : DP_UI_SND_EDGE;
    return DP_TOUCH_ED_ACT_NONE;
  }
  if (ui_keys & (DP_UI_NEXT_PART | DP_UI_ZOOM)) {
    int cur = clamp_scale_pct(sel->scale_pct);
    int ns = clamp_int(cur + DP_TOUCH_SCALE_STEP, DP_TOUCH_SCALE_MIN, DP_TOUCH_SCALE_MAX);
    sel->scale_pct = ns;
    ed->last_sound = (ns != cur) ? DP_UI_SND_TICK : DP_UI_SND_EDGE;
    return DP_TOUCH_ED_ACT_NONE;
  }
  return DP_TOUCH_ED_ACT_NONE;
}

/* ---------------- Self-Contained Editor Primitives (zero font.c / ui_draw.c deps) ---------------- */

static void ed_fill_rect(uint32_t *rgba, int w, int h, int x, int y, int rw, int rh, uint32_t col, uint32_t alpha255) {
  int x0 = clamp_int(x, 0, w);
  int y0 = clamp_int(y, 0, h);
  int x1 = clamp_int(x + rw, 0, w);
  int y1 = clamp_int(y + rh, 0, h);
  for (int py = y0; py < y1; py++) {
    uint32_t *row = rgba + (size_t)py * (size_t)w;
    for (int px = x0; px < x1; px++) {
      row[px] = blend_pixel(row[px], col, alpha255);
    }
  }
}

static void ed_notched_box(
  uint32_t *rgba,
  int w,
  int h,
  int x,
  int y,
  int bw,
  int bh,
  uint32_t fill,
  uint32_t border
) {
  if (bw < 6 || bh < 6) return;
  int x0 = clamp_int(x, 0, w);
  int y0 = clamp_int(y, 0, h);
  int x1 = clamp_int(x + bw, 0, w);
  int y1 = clamp_int(y + bh, 0, h);
  for (int py = y0; py < y1; py++) {
    int ly = py - y;
    int in_y = (ly >= 2 && ly < bh - 2);
    uint32_t *row = rgba + (size_t)py * (size_t)w;
    for (int px = x0; px < x1; px++) {
      int lx = px - x;
      int in_x = (lx >= 2 && lx < bw - 2);
      if (!in_x && !in_y) continue;
      row[px] = (in_x && in_y) ? fill : border;
    }
  }
}

static void ed_outline_rect(
  uint32_t *rgba,
  int w,
  int h,
  int x,
  int y,
  int bw,
  int bh,
  int thick,
  int dashed,
  uint32_t col
) {
  if (bw <= 0 || bh <= 0 || thick <= 0) return;
  int x0 = clamp_int(x, 0, w);
  int y0 = clamp_int(y, 0, h);
  int x1 = clamp_int(x + bw, 0, w);
  int y1 = clamp_int(y + bh, 0, h);
  for (int py = y0; py < y1; py++) {
    int ly = py - y;
    int on_top = (ly < thick);
    int on_bot = (ly >= bh - thick);
    uint32_t *row = rgba + (size_t)py * (size_t)w;
    for (int px = x0; px < x1; px++) {
      int lx = px - x;
      int on_left = (lx < thick);
      int on_right = (lx >= bw - thick);
      if (!on_top && !on_bot && !on_left && !on_right) continue;
      if (dashed) {
        int pos = (on_top || on_bot) ? lx : ly;
        if (((pos / 4) & 1) != 0) continue;
      }
      row[px] = col;
    }
  }
}

static int ed_text_width(const char *s, int scale) {
  if (!s || !s[0] || scale < 1) return 0;
  int n = 0;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    if (*p == 0xC2u && p[1] == 0xB7u) {
      p++;
    }
    n++;
  }
  return n > 0 ? (n * 6 - 1) * scale : 0;
}

static void ed_draw_text(
  uint32_t *rgba,
  int w,
  int h,
  int x,
  int y,
  int scale,
  uint32_t col,
  const char *s
) {
  if (!s || !s[0] || scale < 1) return;
  int cx = x;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    unsigned char ch = *p;
    if (ch == 0xC2u && p[1] == 0xB7u) {
      ch = 0xB7u;
      p++;
    }
    uint8_t cols[5];
    glyph_bits_5x7(ch, cols);
    for (int c = 0; c < 5; c++) {
      for (int r = 0; r < 7; r++) {
        if ((cols[c] >> r) & 1u) {
          ed_fill_rect(rgba, w, h, cx + c * scale, y + r * scale, scale, scale, col, 255u);
        }
      }
    }
    cx += 6 * scale;
  }
}

static void ed_draw_text_centered(
  uint32_t *rgba,
  int w,
  int h,
  const dp_touch_rect *r,
  int scale,
  uint32_t col,
  const char *s
) {
  int tw = ed_text_width(s, scale);
  int th = 7 * scale;
  int tx = r->x + (r->w - tw) / 2;
  int ty = r->y + (r->h - th) / 2;
  ed_draw_text(rgba, w, h, tx, ty, scale, col, s);
}

void dp_touch_editor_render_rgba(
  const dp_touch_editor *ed,
  const dp_touch_ui *ui,
  const dp_touch_layout *layout,
  const dp_theme_palette *pal,
  uint32_t *rgba,
  int width,
  int height
) {
  if (!ed || !ui || !layout || !rgba || width <= 0 || height <= 0) return;

  /* Safe fallback palette if caller passed NULL */
  dp_theme_palette fallback;
  if (!pal) {
    memset(&fallback, 0, sizeof fallback);
    fallback.paper = 0xFF3E190Eu;
    fallback.line = 0xFF723A24u;
    fallback.ink = 0xFFFFF4EEu;
    fallback.dim = 0xFFE6BCA6u;
    fallback.hover = 0xFF562516u;
    fallback.blue = 0xFFFFD18Fu;
    fallback.sky = 0xFFFFC064u;
    fallback.act = 0xFFFFD18Fu;
    fallback.on_act = 0xFF38170Au;
    fallback.err = 0xFF7C8BFFu;
    pal = &fallback;
  }

  /* 1. 60% night veil over dimmed game frame */
  uint32_t night_col = 0xFF000000u | ((uint32_t)DP_TOK_NIGHT_B << 16) |
                       ((uint32_t)DP_TOK_NIGHT_G << 8) | (uint32_t)DP_TOK_NIGHT_R;
  ed_fill_rect(rgba, width, height, 0, 0, width, height, night_col, 153u);

  /* 2. Subtle 8px snap grid dots (pal->line at 25% alpha) */
  for (int y = 4; y < height; y += 8) {
    uint32_t *row = rgba + (size_t)y * (size_t)width;
    for (int x = 4; x < width; x += 8) {
      row[x] = blend_pixel(row[x], pal->line, 64u);
    }
  }

  /* 3. Live touch controls rendered at their customized positions and scales */
  dp_touch_ui_render_rgba(ui, layout, rgba, width, height);

  /* 4. Group outlines: dashed 2px pal->sky for idle, solid 2px pal->blue + corner pips + live pill for active */
  int sel = ed->selected_group;
  if (sel < 0 || sel >= DP_TOUCH_GRP_COUNT) sel = DP_TOUCH_GRP_DPAD;
  for (int g = 0; g < DP_TOUCH_GRP_COUNT; g++) {
    dp_touch_rect boxes[2];
    int n = editor_group_boxes(layout, g, boxes);
    for (int b = 0; b < n; b++) {
      int ox = boxes[b].x - 3;
      int oy = boxes[b].y - 3;
      int ow = boxes[b].w + 6;
      int oh = boxes[b].h + 6;
      if (g == sel) {
        ed_outline_rect(rgba, width, height, ox, oy, ow, oh, 2, 0, pal->blue);
        if (b == 0) {
          int cx[4] = { ox - 2, ox + ow - 4, ox - 2, ox + ow - 4 };
          int cy[4] = { oy - 2, oy - 2, oy + oh - 4, oy + oh - 4 };
          for (int c = 0; c < 4; c++) {
            ed_fill_rect(rgba, width, height, cx[c], cy[c], 6, 6, pal->blue, 255u);
            ed_fill_rect(rgba, width, height, cx[c] + 2, cy[c] + 2, 2, 2, pal->paper, 255u);
          }
        }
      } else {
        ed_outline_rect(rgba, width, height, ox, oy, ow, oh, 2, 1, pal->sky);
      }
    }
  }

  /* 5. Auto-flipping floating toolbar (top-center or bottom-center) */
  editor_toolbar tb;
  editor_toolbar_layout(ed, layout, &ed->last_safe, &tb);
  ed_notched_box(rgba, width, height, tb.bar.x, tb.bar.y, tb.bar.w, tb.bar.h, pal->paper, pal->line);

  /* Live floating status pill anchored cleanly beside the toolbar ("D-pad · 110% · +12, -8") */
  {
    const dp_touch_group_adj *padjs = editor_active_adjs_c(ed, layout);
    int spct = clamp_scale_pct(padjs[sel].scale_pct);
    char pill[96];
    snprintf(pill, sizeof pill, "%s \xC2\xB7 %d%% \xC2\xB7 %+d, %+d",
             editor_group_name(sel), spct, padjs[sel].dx, padjs[sel].dy);
    int pscale = (width >= 480) ? 2 : 1;
    int pw = ed_text_width(pill, pscale) + 18;
    int ph = 7 * pscale + 14;
    int px = tb.bar.x + (tb.bar.w - pw) / 2;
    int py = ed->toolbar_at_bottom ? (tb.bar.y - ph - 8) : (tb.bar.y + tb.bar.h + 8);
    if (px < 6) px = 6;
    if (px + pw > width - 6) px = width - 6 - pw;
    if (py < 6) py = 6;
    if (py + ph > height - 6) py = height - 6 - ph;
    dp_touch_rect pr = { px, py, pw, ph };
    ed_notched_box(rgba, width, height, pr.x, pr.y, pr.w, pr.h, pal->paper, pal->blue);
    ed_draw_text_centered(rgba, width, height, &pr, pscale, pal->ink, pill);
  }

  if (tb.show_badge) {
    const char *orient = layout->portrait
      ? (tb.short_badge ? "PORT" : "PORTRAIT")
      : (tb.short_badge ? "LAND" : "LANDSCAPE");
    ed_draw_text_centered(rgba, width, height, &tb.badge, 1, pal->dim, orient);
  }

  ed_notched_box(rgba, width, height, tb.btn_minus.x, tb.btn_minus.y, tb.btn_minus.w, tb.btn_minus.h,
                 ed->hover_btn == 1 ? pal->hover : pal->paper,
                 ed->hover_btn == 1 ? pal->blue : pal->line);
  ed_draw_text_centered(rgba, width, height, &tb.btn_minus, 2, pal->ink, "-");

  const dp_touch_group_adj *adjs = editor_active_adjs_c(ed, layout);
  char slbl[16];
  snprintf(slbl, sizeof slbl, "%d%%", clamp_scale_pct(adjs[sel].scale_pct));
  ed_draw_text_centered(rgba, width, height, &tb.scale_lbl, 1, pal->ink, slbl);

  ed_notched_box(rgba, width, height, tb.btn_plus.x, tb.btn_plus.y, tb.btn_plus.w, tb.btn_plus.h,
                 ed->hover_btn == 2 ? pal->hover : pal->paper,
                 ed->hover_btn == 2 ? pal->blue : pal->line);
  ed_draw_text_centered(rgba, width, height, &tb.btn_plus, 2, pal->ink, "+");

  ed_notched_box(rgba, width, height, tb.btn_reset.x, tb.btn_reset.y, tb.btn_reset.w, tb.btn_reset.h,
                 ed->hover_btn == 3 ? pal->hover : pal->paper, pal->err);
  ed_draw_text_centered(rgba, width, height, &tb.btn_reset, 1, pal->ink, "Reset");

  ed_notched_box(rgba, width, height, tb.btn_done.x, tb.btn_done.y, tb.btn_done.w, tb.btn_done.h,
                 pal->act, pal->act);
  ed_draw_text_centered(rgba, width, height, &tb.btn_done, 1, pal->on_act, "Done");
}

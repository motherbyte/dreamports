/*
 * Interactive pixel-font Controls remapping screen for the Dreamports native
 * launcher, matching the newer Settings layout (760px column, 24px title, exact
 * notched list box, dolphin logo and sound button in the top bar, Back in the
 * bottom bar, keyed focus rings, and no Theme pill or scrollbar).
 * Renders at native window resolution with zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#include "controls_ui.h"
#include "font.h"
#include "tokens.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TITLE_LINE 32
#define SUB_LINE 20
#define LABEL_LINE 20
#define CELL_H 32
#define BTN_H 42
#define NOTE_LINE 20
#define WHEEL_STEP 48
#define LISTEN_TIMEOUT_MS 5000u

typedef struct controls_layout {
  int w, h;
  int top_h, bot_h;
  int band_y, band_h;
  int x0, cw;
  int list_x, list_w;
  int title_y;
  int sub_y;
  int sw_y, sw_h;
  int sw_prev_x, sw_prev_w;
  int sw_next_x, sw_next_w;
  int col_lbl_y;
  int list_y;
  int row_pad;
  int row_h;
  int cell_h;
  int list_h;
  int key_x, key_w;
  int pad_x, pad_w;
  int reset_x, reset_y, reset_w, reset_h;
  int confirm_h;
  int cancel_x, cancel_y, cancel_w, cancel_h;
  int ok_x, ok_y, ok_w, ok_h;
  int hint_x, hint_y, hint_below;
  int content_h;
  int max_scroll;
  int corner_y, corner_h, back_x, back_w;
  dp_ui_status_box status;
} controls_layout;

static uint32_t blend_err_hover(uint32_t err, dp_theme_mode mode) {
  uint32_t r = err & 0xFFu;
  uint32_t g = (err >> 8) & 0xFFu;
  uint32_t b = (err >> 16) & 0xFFu;
  if (mode == DP_THEME_MODE_DARK) {
    r = (r * 3u + 255u) / 4u;
    g = (g * 3u + 255u) / 4u;
    b = (b * 3u + 255u) / 4u;
  } else {
    r = (r * 4u) / 5u;
    g = (g * 4u) / 5u;
    b = (b * 4u) / 5u;
  }
  return 0xFF000000u | (b << 16) | (g << 8) | r;
}

static int point_in_box(int x, int y, int bx, int by, int bw, int bh) {
  return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

static int text_y(int line_y, int line_h, dp_font_style style) {
  return line_y + dp_font_line_top(style, line_h);
}

static uint32_t *controls_fb(dp_controls_ui *ui, int *out_w, int *out_h) {
  int w = (ui->vp_w > 0) ? ui->vp_w : DP_CONTROLS_WIDTH;
  int h = (ui->vp_h > 0) ? ui->vp_h : DP_CONTROLS_HEIGHT;
  if (w == DP_CONTROLS_WIDTH && h == DP_CONTROLS_HEIGHT) {
    *out_w = w;
    *out_h = h;
    return ui->pixels;
  }
  int need = w * h;
  if (!ui->dyn_pixels || ui->dyn_cap < need) {
    free(ui->dyn_pixels);
    ui->dyn_pixels = (uint32_t *)calloc((size_t)need, sizeof(uint32_t));
    if (!ui->dyn_pixels) {
      ui->dyn_cap = 0;
      *out_w = DP_CONTROLS_WIDTH;
      *out_h = DP_CONTROLS_HEIGHT;
      return ui->pixels;
    }
    ui->dyn_cap = need;
  }
  *out_w = w;
  *out_h = h;
  return ui->dyn_pixels;
}

static void controls_listen_prompt(const dp_controls_ui *ui, char *out, size_t out_size) {
  int secs = (int)((ui->listen_ms + 999u) / 1000u);
  if (secs < 1) secs = 1;
  if (secs > 5) secs = 5;
  int calm = (ui->motion == DP_MOTION_CALM);
  if (ui->focus_col == 0) {
    if (calm) {
      snprintf(out, out_size, "Press a key, or Esc / click to cancel \xC2\xB7 Cancels after 5s");
    } else {
      snprintf(out, out_size, "Press a key, or Esc / click to cancel (%ds)", secs);
    }
  } else {
    if (calm) {
      snprintf(out, out_size, "Press a controller button, or click to cancel \xC2\xB7 Cancels after 5s");
    } else {
      snprintf(out, out_size, "Press a controller button (%ds to cancel)", secs);
    }
  }
}

static void controls_reset_hint(const dp_controls_ui *ui, char *out, size_t out_size) {
  if (!out || out_size == 0u) return;
  if (ui && ui->input_mode == DP_UI_INPUT_TOUCH) {
    out[0] = '\0';
    return;
  }
  if (ui && ui->input_mode == DP_UI_INPUT_PAD) {
    snprintf(out, out_size, "%s resets one", dp_pad_label_for(DP_PAD_X, dp_ui_get_pad_style()));
    return;
  }
  snprintf(out, out_size, "Delete resets one");
}

/* The line under the title: the console and how to rebind, or active listening / status message. */
static void controls_sub(const dp_controls_ui *ui, const dp_console_controls *cc, char *out, size_t out_size) {
  if (ui && ui->listening) {
    controls_listen_prompt(ui, out, out_size);
    return;
  }
  if (ui && ui->note[0]) {
    snprintf(out, out_size, "%s", ui->note);
    return;
  }
  const char *cname = (cc && cc->console_name[0]) ? cc->console_name : "Console";
  snprintf(out, out_size, "%s \xC2\xB7 Select Keyboard or Controller to rebind", cname);
}

static int sub_gap(void) {
  int gap = SUB_LINE - dp_font_line_height(DP_FONT_13_5);
  return gap > 0 ? gap : 0;
}

/* How many lines of 20px the subtitle takes at `max_w`. */
static int sub_lines(const dp_controls_ui *ui, const dp_console_controls *cc, int max_w) {
  char sub[256];
  controls_sub(ui, cc, sub, sizeof sub);
  int hgt = dp_font_draw_wrapped(NULL, 0, 0, 0, 0, max_w, 0, sub_gap(), DP_FONT_13_5, 0, sub);
  int step = dp_font_line_height(DP_FONT_13_5) + sub_gap();
  int n = step > 0 ? (hgt + sub_gap() + step - 1) / step : 1;
  return n > 0 ? n : 1;
}

static void controls_confirm_text(const dp_console_controls *cc, char *out, size_t out_size) {
  const char *cname = (cc && cc->console_name[0]) ? cc->console_name : "console";
  snprintf(out, out_size, "Reset all %s controls?", cname);
}

static void compute_layout(const dp_controls_ui *ui, const dp_console_controls *cc, controls_layout *lay) {
  int w = (ui && ui->vp_w > 0) ? ui->vp_w : DP_CONTROLS_WIDTH;
  int h = (ui && ui->vp_h > 0) ? ui->vp_h : DP_CONTROLS_HEIGHT;
  memset(lay, 0, sizeof *lay);
  lay->w = w;
  lay->h = h;

  int narrow = w < DP_TOK_BP_NARROW_W;
  int phone = w <= DP_TOK_BP_PHONE_W;
  int compact = h < 500;
  lay->top_h = narrow ? DP_TOK_TOP_BAR_NARROW_H : DP_TOK_TOP_BAR_H;
  lay->bot_h = narrow ? DP_TOK_BOT_BAR_NARROW_H : DP_TOK_BOT_BAR_H;
  lay->band_y = lay->top_h;
  lay->band_h = h - lay->top_h - lay->bot_h;
  if (lay->band_h < 40) lay->band_h = 40;

  int col_w = w < DP_TOK_COL_MAX_W ? w : DP_TOK_COL_MAX_W;
  int pad = phone ? DP_TOK_COL_PAD_PHONE_X : DP_TOK_COL_PAD_X;
  lay->x0 = (w - col_w) / 2 + pad;
  lay->cw = col_w - 2 * pad;
  lay->list_x = lay->x0 + 2;
  lay->list_w = lay->cw - 4;

  lay->title_y = compact ? 14 : (phone ? 22 : 30);
  lay->sub_y = lay->title_y + TITLE_LINE + 6;
  int after_sub = lay->sub_y + sub_lines(ui, cc, lay->cw) * SUB_LINE;
  if (ui && ui->console_count > 1) {
    lay->sw_y = after_sub + (compact ? 8 : 12);
    lay->sw_h = 34;
    lay->sw_prev_w = 38;
    lay->sw_next_w = 38;
    lay->sw_prev_x = lay->list_x;
    lay->sw_next_x = lay->list_x + lay->list_w - lay->sw_next_w;
    lay->col_lbl_y = lay->sw_y + lay->sw_h + (compact ? 8 : 12);
  } else {
    lay->sw_y = 0;
    lay->sw_h = 0;
    lay->col_lbl_y = after_sub + (compact ? 10 : DP_TOK_SECTION_GAP);
  }
  lay->list_y = lay->col_lbl_y + SUB_LINE + 6;

  lay->row_pad = compact ? DP_TOK_ROW_PAD_Y_COMPACT
                         : ((w >= 700 && h <= 820) ? DP_TOK_ROW_PAD_Y_TIGHT : DP_TOK_ROW_PAD_Y);
  lay->cell_h = compact ? 28 : CELL_H;
  lay->row_h = lay->row_pad * 2 + lay->cell_h;

  int count = cc ? (int)cc->button_count : 0;
  lay->list_h = (count > 0) ? (count * lay->row_h + (count - 1) * 2) : (lay->row_pad * 2 + LABEL_LINE);

  /* The two binding columns share what the button names leave, each name whole and 12px from its cells. */
  int name_need = 0;
  for (int i = 0; cc && i < (int)cc->button_count; i++) {
    char blabel[64];
    dp_button_label(cc->buttons[i].name, blabel, sizeof blabel);
    int nw = dp_font_measure(DP_FONT_15, blabel);
    if (nw > name_need) name_need = nw;
  }
  int col_space = (lay->list_w - 38 - name_need) / 2;
  if (col_space > 200) col_space = 200;
  if (col_space < 96) col_space = 96;
  lay->pad_w = col_space - 8;
  lay->pad_x = lay->list_x + lay->list_w - DP_TOK_ROW_PAD_X - lay->pad_w;
  lay->key_w = col_space - 8;
  lay->key_x = lay->pad_x - 10 - lay->key_w;

  lay->reset_x = lay->list_x;
  lay->reset_y = lay->list_y + lay->list_h + DP_TOK_SECTION_GAP;
  lay->reset_w = dp_font_measure(DP_FONT_15, "Reset defaults") + 44;
  lay->reset_h = compact ? DP_TOK_TOUCH_BTN_MIN_H : BTN_H;

  /* Inline .pf-confirm geometry when confirming Reset defaults */
  int btn_h = lay->reset_h;
  lay->cancel_w = dp_font_measure(DP_FONT_15, "Cancel") + 36;
  lay->ok_w = dp_font_measure(DP_FONT_15, "Reset") + 36;
  lay->cancel_h = btn_h;
  lay->ok_h = btn_h;
  char cprompt[160];
  controls_confirm_text(cc, cprompt, sizeof cprompt);
  int pw = dp_font_measure(DP_FONT_15, cprompt);
  int btns_w = lay->cancel_w + 10 + lay->ok_w;
  int inner_w = lay->list_w - 32;
  if (pw + 16 + btns_w <= inner_w) {
    lay->confirm_h = lay->row_pad * 2 + btn_h;
    lay->ok_x = lay->list_x + lay->list_w - 16 - lay->ok_w;
    lay->cancel_x = lay->ok_x - 10 - lay->cancel_w;
    lay->cancel_y = lay->ok_y = lay->reset_y + (lay->confirm_h - btn_h) / 2;
  } else {
    lay->confirm_h = lay->row_pad + LABEL_LINE + 12 + btn_h + lay->row_pad;
    lay->cancel_x = lay->list_x + 16;
    lay->ok_x = lay->cancel_x + lay->cancel_w + 10;
    lay->cancel_y = lay->ok_y = lay->reset_y + lay->row_pad + LABEL_LINE + 12;
  }

  /* Dynamic single-button reset hint based on active input mode and controller style */
  char hint[64];
  controls_reset_hint(ui, hint, sizeof hint);
  int hw = hint[0] ? dp_font_measure(DP_FONT_13_5, hint) : 0;
  int footer_end = 0;
  if (ui && ui->confirm_reset) {
    lay->hint_below = 1;
    lay->hint_x = lay->list_x;
    lay->hint_y = lay->reset_y + lay->confirm_h + 10;
    footer_end = hint[0] ? (lay->hint_y + NOTE_LINE) : (lay->reset_y + lay->confirm_h);
  } else if (hint[0] && lay->reset_w + 16 + hw <= lay->list_w) {
    lay->hint_below = 0;
    lay->hint_x = lay->list_x + lay->list_w - hw;
    lay->hint_y = lay->reset_y + (lay->reset_h - NOTE_LINE) / 2;
    footer_end = lay->reset_y + lay->reset_h;
  } else if (hint[0]) {
    lay->hint_below = 1;
    lay->hint_x = lay->list_x;
    lay->hint_y = lay->reset_y + lay->reset_h + 10;
    footer_end = lay->hint_y + NOTE_LINE;
  } else {
    lay->hint_below = 0;
    footer_end = lay->reset_y + lay->reset_h;
  }

  int pad_bottom = DP_TOK_FADE_TROPHIES_BOT_PX;
  lay->content_h = footer_end + pad_bottom;
  lay->max_scroll = lay->content_h - lay->band_h;
  if (lay->max_scroll < 0) lay->max_scroll = 0;

  lay->corner_h = DP_TOK_CORNER_H;
  lay->corner_y = h - lay->bot_h + (lay->bot_h - lay->corner_h) / 2;
  lay->back_x = DP_TOK_COL_PAD_NARROW_X;
  dp_ui_input_mode imode = ui ? ui->input_mode : DP_UI_INPUT_KEYS;
  lay->back_w = dp_ui_corner_width_for(DP_HINT_BACK, imode);
  dp_ui_status_layout_for(w, lay->top_h, ui ? ui->pad_connected : 0, imode, &lay->status);
}

static void sync_scroll_vis(dp_controls_ui *ui, const controls_layout *lay) {
  if (ui->scroll_top < 0) ui->scroll_top = 0;
  if (ui->scroll_top > lay->max_scroll) ui->scroll_top = lay->max_scroll;
  if (!ui->scroll_ticked || ui->motion == DP_MOTION_CALM || ui->scroll_top != ui->last_scroll_target) {
    ui->scroll_vis = (double)ui->scroll_top;
    ui->last_scroll_target = ui->scroll_top;
  }
  if (ui->scroll_vis < 0.0) ui->scroll_vis = 0.0;
  if (ui->scroll_vis > (double)lay->max_scroll) ui->scroll_vis = (double)lay->max_scroll;
}

static void set_scroll_target(dp_controls_ui *ui, const controls_layout *lay, int target) {
  if (target < 0) target = 0;
  if (target > lay->max_scroll) target = lay->max_scroll;
  ui->scroll_top = target;
  ui->last_scroll_target = target;
  if (!ui->scroll_ticked || ui->motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)target;
  }
}

static int current_vis_scroll(const dp_controls_ui *ui) {
  int v = ui->scroll_ticked ? (int)floor(ui->scroll_vis + 0.5) : ui->scroll_top;
  if (v < 0) v = 0;
  if (v > ui->max_scroll) v = ui->max_scroll;
  return v;
}

static int pinned_banner_height(const dp_controls_ui *ui, const controls_layout *lay, int vis_scroll) {
  if (!ui || !lay) return 0;
  if ((ui->listening || ui->note[0]) && lay->sub_y - vis_scroll < 0 && lay->band_h > 96) {
    return 44;
  }
  return 0;
}

static void clamp_state(dp_controls_ui *ui, const dp_console_controls *cc, const controls_layout *lay) {
  int count = cc ? (int)cc->button_count : 0;
  int max_row = count + 1; /* 0..count-1 buttons, count = Reset defaults, count+1 = Back */
  if (ui->focus_row < 0) ui->focus_row = 0;
  if (ui->focus_row > max_row) ui->focus_row = max_row;
  if (ui->focus_col < 0) ui->focus_col = 0;
  if (ui->focus_col > 1) ui->focus_col = 1;
  ui->max_scroll = lay->max_scroll;
  sync_scroll_vis(ui, lay);
}

static void show_focus(dp_controls_ui *ui, const dp_console_controls *cc, const controls_layout *lay) {
  int count = cc ? (int)cc->button_count : 0;
  if (ui->focus_row == 0) {
    set_scroll_target(ui, lay, 0);
    return;
  }
  if (ui->focus_row == count) {
    set_scroll_target(ui, lay, lay->max_scroll);
    return;
  }
  if (ui->focus_row > count) {
    return;
  }
  int ban_h = ((ui->listening || ui->note[0]) && lay->band_h > 96) ? 44 : 0;
  int eff_band_h = lay->band_h - ban_h;
  if (eff_band_h < 40) eff_band_h = 40;
  int ry = lay->list_y + ui->focus_row * (lay->row_h + 2);
  int top_margin = (eff_band_h > DP_TOK_FADE_TROPHIES_TOP_PX + DP_TOK_FADE_TROPHIES_BOT_PX + lay->row_h + 24)
    ? (DP_TOK_FADE_TROPHIES_TOP_PX + 8) : 8;
  int bot_margin = (eff_band_h > DP_TOK_FADE_TROPHIES_TOP_PX + DP_TOK_FADE_TROPHIES_BOT_PX + lay->row_h + 24)
    ? (DP_TOK_FADE_TROPHIES_BOT_PX + 8) : 12;
  int top = ry - top_margin;
  int bot = ry + lay->row_h + bot_margin;
  int target = ui->scroll_top;
  if (top < target) target = top;
  if (bot > target + eff_band_h) target = bot - eff_band_h;
  set_scroll_target(ui, lay, target);
}

void dp_controls_ui_init(dp_controls_ui *ui, const dp_console_controls *cc) {
  if (!ui) return;
  memset(ui, 0, sizeof *ui);
  ui->prev_mouse_x = -1;
  ui->prev_mouse_y = -1;
  ui->hover_x = -1;
  ui->hover_y = -1;
  ui->last_sound = -1;
  ui->theme_pref = DP_THEME_SYSTEM;
  ui->theme_mode = DP_THEME_MODE_LIGHT;
  ui->motion = DP_MOTION_FULL;
  ui->logo_pose = DP_LOGO_POSE_LEAP;
  ui->logo_colour = DP_LOGO_COLOUR_DEEP;
  controls_layout lay;
  compute_layout(ui, cc, &lay);
  clamp_state(ui, cc, &lay);
}

void dp_controls_ui_free(dp_controls_ui *ui) {
  if (!ui) return;
  free(ui->dyn_pixels);
  ui->dyn_pixels = NULL;
  ui->dyn_cap = 0;
  dp_ui_bg_cache_free(&ui->bg_cache);
  dp_ui_view_anim_free(&ui->view_anim);
  dp_ui_fade_buf_free(&ui->fade_buf);
}

void dp_controls_ui_set_viewport(dp_controls_ui *ui, int w, int h) {
  if (!ui) return;
  if (w < 320) w = 320;
  if (h < 240) h = 240;
  ui->vp_w = w;
  ui->vp_h = h;
}

static int controls_scroll_by(dp_controls_ui *ui, const dp_console_controls *cc, int dy, int immediate) {
  if (!ui || !cc || ui->listening || dy == 0) return 0;
  controls_layout lay;
  compute_layout(ui, cc, &lay);
  clamp_state(ui, cc, &lay);
  if (lay.max_scroll <= 0) return 0;
  int next = ui->scroll_top + dy;
  if (next < 0) next = 0;
  if (next > lay.max_scroll) next = lay.max_scroll;
  if (next == ui->scroll_top) return 0;
  set_scroll_target(ui, &lay, next);
  if (immediate) {
    ui->scroll_vis = (double)ui->scroll_top;
    ui->last_scroll_target = ui->scroll_top;
  }
  return 1;
}

int dp_controls_ui_scroll_pixels(dp_controls_ui *ui, const dp_console_controls *cc, int dy) {
  return controls_scroll_by(ui, cc, dy, 1);
}

int dp_controls_ui_scroll_wheel(dp_controls_ui *ui, const dp_console_controls *cc, int wheel_y) {
  if (wheel_y == 0) return 0;
  return controls_scroll_by(ui, cc, wheel_y < 0 ? WHEEL_STEP : -WHEEL_STEP, 0);
}

void dp_controls_ui_set_theme(dp_controls_ui *ui, dp_theme_pref pref, dp_theme_mode mode) {
  if (!ui) return;
  ui->theme_pref = pref;
  ui->theme_mode = mode;
}

void dp_controls_ui_set_input_mode(dp_controls_ui *ui, dp_ui_input_mode mode) {
  if (!ui) return;
  ui->input_mode = mode;
}

void dp_controls_ui_set_keyed(dp_controls_ui *ui, int keyed) {
  if (!ui) return;
  ui->keyed = keyed ? 1 : 0;
}

void dp_controls_ui_set_motion(dp_controls_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  ui->motion = motion;
  if (motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)ui->scroll_top;
    ui->last_scroll_target = ui->scroll_top;
  }
}

int dp_controls_ui_last_sound(const dp_controls_ui *ui) {
  return ui ? ui->last_sound : -1;
}

void dp_controls_ui_set_bar(
  dp_controls_ui *ui,
  dp_logo_pose pose,
  dp_logo_colour colour,
  int menu_sounds,
  int pad_connected
) {
  if (!ui) return;
  ui->logo_pose = pose;
  ui->logo_colour = colour;
  ui->menu_sounds = menu_sounds ? 1 : 0;
  ui->pad_connected = pad_connected ? 1 : 0;
}

void dp_controls_ui_set_note(dp_controls_ui *ui, const char *note, int is_error) {
  if (!ui) return;
  snprintf(ui->note, sizeof ui->note, "%s", note ? note : "");
  ui->note_is_error = is_error ? 1 : 0;
}

void dp_controls_ui_set_mouse_down(dp_controls_ui *ui, int mouse_down) {
  if (!ui) return;
  ui->mouse_down = mouse_down ? 1 : 0;
}

void dp_controls_ui_begin_open(
  dp_controls_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
) {
  if (!ui) return;
  ui->motion = motion;
  dp_ui_view_anim_begin_open(&ui->view_anim, underlay, w, h, motion);
}

void dp_controls_ui_begin_replace(dp_controls_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  ui->motion = motion;
  dp_ui_view_anim_begin_replace(&ui->view_anim, motion);
}

void dp_controls_ui_begin_close(dp_controls_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  if (ui->view_anim.phase == 2 || ui->view_anim.phase == 3) return;
  ui->motion = motion;
  dp_ui_view_anim_begin_close(&ui->view_anim, motion);
}

void dp_controls_ui_tick(dp_controls_ui *ui, uint32_t dt_ms) {
  if (!ui) return;
  ui->scroll_ticked = 1;
  dp_ui_view_anim_tick(&ui->view_anim, dt_ms);
  if (ui->motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)ui->scroll_top;
  } else {
    uint32_t rem = dt_ms;
    do {
      uint32_t chunk = rem > 100u ? 100u : rem;
      rem -= chunk;
      if (!dp_ui_smooth_scroll_step(&ui->scroll_vis, (double)ui->scroll_top, chunk, 0)) break;
    } while (rem > 0u);
  }
  if (ui->listening && dt_ms > 0u) {
    if (dt_ms >= ui->listen_ms) {
      ui->listening = 0;
      ui->listen_ms = 0u;
      ui->last_sound = DP_UI_SND_CLOSE;
      dp_controls_ui_set_note(ui, "Rebind timed out.", 0);
    } else {
      ui->listen_ms -= dt_ms;
    }
  }
}

int dp_controls_ui_close_done(const dp_controls_ui *ui) {
  return ui ? dp_ui_view_anim_close_done(&ui->view_anim) : 1;
}

int dp_controls_ui_is_animating(const dp_controls_ui *ui) {
  if (!ui) return 0;
  if (dp_ui_view_anim_active(&ui->view_anim)) return 1;
  if (ui->listening) return 1;
  if (ui->scroll_ticked && ui->motion != DP_MOTION_CALM &&
      fabs(ui->scroll_vis - (double)ui->scroll_top) >= 0.5) {
    return 1;
  }
  return 0;
}

void dp_controls_ui_set_console_list(
  dp_controls_ui *ui,
  const char *const *console_ids,
  const char *const *console_names,
  int count,
  int active_index
) {
  if (!ui) return;
  int prev_idx = ui->console_index;
  int prev_cnt = ui->console_count;
  if (!console_ids || count <= 0) {
    ui->console_count = 0;
    ui->console_index = 0;
    return;
  }
  int n = count > DP_CONTROLS_MAX_CONSOLES ? DP_CONTROLS_MAX_CONSOLES : count;
  ui->console_count = n;
  for (int i = 0; i < n; i++) {
    const char *cid = console_ids[i] ? console_ids[i] : "";
    const char *cname = (console_names && console_names[i] && console_names[i][0])
      ? console_names[i] : dp_controls_console_name(cid);
    snprintf(ui->console_ids[i], sizeof ui->console_ids[i], "%s", cid);
    snprintf(ui->console_names[i], sizeof ui->console_names[i], "%s", cname);
  }
  if (active_index < 0) active_index = 0;
  if (active_index >= n) active_index = n - 1;
  ui->console_index = active_index;
  if (prev_cnt > 0 && active_index != prev_idx) {
    ui->listening = 0;
    ui->listen_ms = 0u;
    ui->confirm_reset = 0;
    ui->focus_row = 0;
    ui->scroll_top = 0;
    ui->scroll_vis = 0.0;
    ui->last_scroll_target = 0;
    dp_controls_ui_set_note(ui, "", 0);
  }
}

void dp_controls_ui_render(dp_controls_ui *ui, const dp_console_controls *cc, dp_frame *out_frame) {
  if (!ui) return;
  int W = 0, H = 0;
  uint32_t *fb = controls_fb(ui, &W, &H);
  controls_layout lay;
  compute_layout(ui, cc, &lay);
  clamp_state(ui, cc, &lay);

  const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);
  dp_ui_draw_page_bg(fb, W, H, pal, ui->theme_mode, (ui->vp_w > 0 && ui->vp_h > 0) ? &ui->bg_cache : NULL);

  int vis_scroll = current_vis_scroll(ui);
  int pad_style = dp_ui_get_pad_style();

  uint32_t *dst = dp_ui_view_anim_begin_frame(&ui->view_anim, fb, W, H);
  if (dst) {
    int pin_h = pinned_banner_height(ui, &lay, vis_scroll);
    int scroll_y = lay.band_y + pin_h;
    int BH = lay.band_h - pin_h;
    if (scroll_y + BH > H) BH = H - scroll_y;
    if (BH < 1) BH = 1;
    uint32_t *band = dst + (size_t)scroll_y * (size_t)W;
    int fade_top = (ui->vp_w > 0 && ui->vp_h > 0 && vis_scroll > 0) ? DP_TOK_FADE_TROPHIES_TOP_PX : 0;
    int fade_bot = (ui->vp_w > 0 && ui->vp_h > 0 && ui->max_scroll > 0 && vis_scroll < ui->max_scroll)
      ? DP_TOK_FADE_TROPHIES_BOT_PX : 0;
    if (fade_top > BH / 3) fade_top = BH / 3;
    if (fade_bot > BH / 3) fade_bot = BH / 3;
    dp_ui_fade_capture(&ui->fade_buf, dst, W, H, lay.x0 - 4, scroll_y, lay.cw + 8, BH, fade_top, fade_bot);

    int oy = -vis_scroll;
    int hx = ui->hover_x;
    int hy = (ui->hover_y >= scroll_y && ui->hover_y < scroll_y + BH)
      ? (ui->hover_y - scroll_y - oy) : -100000;
    int show_focus = ui->keyed;

    dp_font_draw(band, W, BH, lay.x0, text_y(lay.title_y + oy, TITLE_LINE, DP_FONT_24),
                 DP_FONT_24, pal->ink, "Controls");
    char sub[256];
    controls_sub(ui, cc, sub, sizeof sub);
    uint32_t sub_col = pal->dim;
    if (ui->listening) sub_col = pal->blue;
    else if (ui->note[0]) sub_col = ui->note_is_error ? pal->err : pal->ok;
    dp_font_draw_wrapped(band, W, BH, lay.x0, text_y(lay.sub_y + oy, SUB_LINE, DP_FONT_13_5), lay.cw, 0, sub_gap(),
                         DP_FONT_13_5, sub_col, sub);

    /* Console switcher strip when configured with multiple consoles */
    if (lay.sw_h > 0 && ui->console_count > 1) {
      int sy = lay.sw_y + oy;
      int prev_hov = !ui->listening && point_in_box(hx, hy, lay.sw_prev_x, lay.sw_y, lay.sw_prev_w, lay.sw_h);
      int next_hov = !ui->listening && point_in_box(hx, hy, lay.sw_next_x, lay.sw_y, lay.sw_next_w, lay.sw_h);
      int prev_dy = (prev_hov && ui->mouse_down) ? 2 : 0;
      int next_dy = (next_hov && ui->mouse_down) ? 2 : 0;

      dp_ui_draw_notched_box(band, W, BH, lay.sw_prev_x, sy + prev_dy, lay.sw_prev_w, lay.sw_h,
                             prev_hov ? pal->hover : pal->paper, prev_hov ? pal->blue : pal->line, 2);
      int lw = dp_font_measure(DP_FONT_15, "<");
      dp_font_draw(band, W, BH, lay.sw_prev_x + (lay.sw_prev_w - lw) / 2,
                   text_y(sy + prev_dy, lay.sw_h, DP_FONT_15), DP_FONT_15, pal->ink, "<");

      dp_ui_draw_notched_box(band, W, BH, lay.sw_next_x, sy + next_dy, lay.sw_next_w, lay.sw_h,
                             next_hov ? pal->hover : pal->paper, next_hov ? pal->blue : pal->line, 2);
      int rw = dp_font_measure(DP_FONT_15, ">");
      dp_font_draw(band, W, BH, lay.sw_next_x + (lay.sw_next_w - rw) / 2,
                   text_y(sy + next_dy, lay.sw_h, DP_FONT_15), DP_FONT_15, pal->ink, ">");

      int mid_x = lay.sw_prev_x + lay.sw_prev_w + 8;
      int mid_w = lay.sw_next_x - 8 - mid_x;
      if (mid_w > 40) {
        dp_ui_draw_notched_box(band, W, BH, mid_x, sy, mid_w, lay.sw_h, pal->paper, pal->line, 2);
        const char *cname = (ui->console_index >= 0 && ui->console_index < ui->console_count &&
                             ui->console_names[ui->console_index][0])
          ? ui->console_names[ui->console_index]
          : ((cc && cc->console_name[0]) ? cc->console_name : "Console");
        char sw_lbl[192];
        snprintf(sw_lbl, sizeof sw_lbl, "%.120s (%d / %d)", cname, ui->console_index + 1, ui->console_count);
        int inner_l = mid_x + 10;
        int inner_r = mid_x + mid_w - 10;
        if (ui->input_mode == DP_UI_INPUT_PAD && mid_w >= 240) {
          int lbw = dp_ui_pad_chip_width("LB");
          int rbw = dp_ui_pad_chip_width("RB");
          dp_ui_draw_pad_chip_raw(band, W, BH, inner_l, sy + (lay.sw_h - 20) / 2, "LB", 0u, pal);
          dp_ui_draw_pad_chip_raw(band, W, BH, inner_r - rbw, sy + (lay.sw_h - 20) / 2, "RB", 0u, pal);
          inner_l += lbw + 8;
          inner_r -= rbw + 8;
        } else if (ui->input_mode == DP_UI_INPUT_KEYS && mid_w >= 240) {
          int lw_k = dp_ui_key_width("L");
          int rw_k = dp_ui_key_width("R");
          (void)dp_ui_draw_keycap(band, W, BH, inner_l, sy + (lay.sw_h - 22) / 2, "L", pal, 0);
          (void)dp_ui_draw_keycap(band, W, BH, inner_r - rw_k, sy + (lay.sw_h - 22) / 2, "R", pal, 0);
          inner_l += lw_k + 8;
          inner_r -= rw_k + 8;
        }
        int max_sw_w = inner_r - inner_l;
        if (max_sw_w < 24) max_sw_w = 24;
        int stw = dp_font_measure(DP_FONT_13_5, sw_lbl);
        int stx = inner_l + (max_sw_w - stw) / 2;
        if (stx < inner_l) stx = inner_l;
        dp_font_draw_clipped(band, W, BH, stx, text_y(sy, lay.sw_h, DP_FONT_13_5),
                             max_sw_w, DP_FONT_13_5, pal->ink, sw_lbl);
      }
    }

    dp_font_draw(band, W, BH, lay.list_x + 16, text_y(lay.col_lbl_y + oy, SUB_LINE, DP_FONT_13_5),
                 DP_FONT_13_5, pal->dim, "Button");
    int khw = dp_font_measure(DP_FONT_13_5, "Keyboard");
    int phw = dp_font_measure(DP_FONT_13_5, "Controller");
    dp_font_draw(band, W, BH, lay.key_x + (lay.key_w - khw) / 2, text_y(lay.col_lbl_y + oy, SUB_LINE, DP_FONT_13_5),
                 DP_FONT_13_5, pal->dim, "Keyboard");
    dp_font_draw(band, W, BH, lay.pad_x + (lay.pad_w - phw) / 2, text_y(lay.col_lbl_y + oy, SUB_LINE, DP_FONT_13_5),
                 DP_FONT_13_5, pal->dim, "Controller");

    /* Exact-height .set-list notched box */
    dp_ui_draw_notched_box(band, W, BH, lay.list_x, lay.list_y + oy, lay.list_w, lay.list_h,
                           pal->paper, pal->line, 2);

    int bar_row = cc ? (int)cc->button_count : 0;
    if (!cc || cc->button_count == 0u) {
      dp_font_draw(band, W, BH, lay.list_x + 16, text_y(lay.list_y + lay.row_pad + oy, LABEL_LINE, DP_FONT_15),
                   DP_FONT_15, pal->dim, "No buttons declared.");
    } else {
      for (int idx = 0; idx < bar_row; idx++) {
        const dp_button_binding *b = &cc->buttons[idx];
        int ry = lay.list_y + idx * (lay.row_h + 2);
        if (idx > 0) dp_ui_fill_rect(band, W, BH, lay.list_x, ry - 2 + oy, lay.list_w, 2, pal->line);
        if (ry + lay.row_h + oy < 0 || ry + oy >= BH) continue;

        int row_foc = (ui->focus_row == idx);
        char blabel[64];
        dp_button_label(b->name, blabel, sizeof blabel);
        int max_bw = lay.key_x - (lay.list_x + 28);
        int ty = ry + (lay.row_h - LABEL_LINE) / 2 + oy;
        dp_font_draw_clipped(band, W, BH, lay.list_x + 16, text_y(ty, LABEL_LINE, DP_FONT_15),
                             max_bw > 40 ? max_bw : 40, DP_FONT_15, pal->ink, blabel);

        int cy = ry + (lay.row_h - lay.cell_h) / 2;
        int kf = (row_foc && ui->focus_col == 0);
        int kl = (kf && ui->listening);
        int khov = !ui->listening && point_in_box(hx, hy, lay.key_x, cy, lay.key_w, lay.cell_h);
        int kdy = (khov && ui->mouse_down) ? 2 : 0;
        int kmod = (b->key != b->default_key);
        uint32_t kbg = kl ? pal->listen_bg : (khov ? pal->hover : pal->paper);
        uint32_t kbd = kl ? pal->focus : (kmod ? pal->ok : (khov ? pal->blue : pal->line));
        dp_ui_draw_notched_box(band, W, BH, lay.key_x, cy + oy + kdy, lay.key_w, lay.cell_h, kbg, kbd, 2);
        if ((show_focus && kf) || kl) {
          dp_ui_draw_outline(band, W, BH, lay.key_x, cy + oy + kdy, lay.key_w, lay.cell_h,
                             DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->focus);
        }
        const char *ktxt = kl ? "Listening..." : dp_key_label(b->key);
        int ktw = dp_font_measure(DP_FONT_13_5, ktxt);
        int ktx = lay.key_x + (lay.key_w - ktw) / 2;
        if (ktx < lay.key_x + 8) ktx = lay.key_x + 8;
        dp_font_draw_clipped(band, W, BH, ktx, text_y(cy + oy + kdy, lay.cell_h, DP_FONT_13_5),
                             lay.key_w - 16, DP_FONT_13_5, kl ? pal->listen_fg : pal->ink, ktxt);

        int pf = (row_foc && ui->focus_col == 1);
        int pl = (pf && ui->listening);
        int phov = !ui->listening && point_in_box(hx, hy, lay.pad_x, cy, lay.pad_w, lay.cell_h);
        int pdy = (phov && ui->mouse_down) ? 2 : 0;
        int pmod = (b->pad != b->default_pad);
        uint32_t pbg = pl ? pal->listen_bg : (phov ? pal->hover : pal->paper);
        uint32_t pbd = pl ? pal->focus : (pmod ? pal->ok : (phov ? pal->blue : pal->line));
        dp_ui_draw_notched_box(band, W, BH, lay.pad_x, cy + oy + pdy, lay.pad_w, lay.cell_h, pbg, pbd, 2);
        if ((show_focus && pf) || pl) {
          dp_ui_draw_outline(band, W, BH, lay.pad_x, cy + oy + pdy, lay.pad_w, lay.cell_h,
                             DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->focus);
        }
        const char *ptxt = pl ? "Listening..." : dp_pad_label_for(b->pad, pad_style);
        int ptw = dp_font_measure(DP_FONT_13_5, ptxt);
        int ptx = lay.pad_x + (lay.pad_w - ptw) / 2;
        if (ptx < lay.pad_x + 8) ptx = lay.pad_x + 8;
        dp_font_draw_clipped(band, W, BH, ptx, text_y(cy + oy + pdy, lay.cell_h, DP_FONT_13_5),
                             lay.pad_w - 16, DP_FONT_13_5, pl ? pal->listen_fg : pal->ink, ptxt);
      }
    }

    /* Reset defaults button or inline .pf-confirm bar (destructive pal->err accent) */
    if (ui->confirm_reset) {
      dp_ui_draw_notched_box(band, W, BH, lay.list_x, lay.reset_y + oy, lay.list_w, lay.confirm_h,
                             pal->paper, pal->err, 2);
      char cprompt[160];
      controls_confirm_text(cc, cprompt, sizeof cprompt);
      int pty = (lay.cancel_y > lay.reset_y + lay.row_pad + LABEL_LINE)
        ? (lay.reset_y + lay.row_pad)
        : (lay.reset_y + (lay.confirm_h - LABEL_LINE) / 2);
      int pmax = (lay.cancel_y > lay.reset_y + lay.row_pad + LABEL_LINE)
        ? (lay.list_w - 32)
        : (lay.cancel_x - (lay.list_x + 16) - 12);
      if (pmax < 60) pmax = 60;
      dp_font_draw_clipped(band, W, BH, lay.list_x + 16, text_y(pty + oy, LABEL_LINE, DP_FONT_15),
                           pmax, DP_FONT_15, pal->ink, cprompt);

      int chov = point_in_box(hx, hy, lay.cancel_x, lay.cancel_y, lay.cancel_w, lay.cancel_h);
      int cdy = (chov && ui->mouse_down) ? 2 : 0;
      dp_ui_draw_notched_box(band, W, BH, lay.cancel_x, lay.cancel_y + oy + cdy, lay.cancel_w, lay.cancel_h,
                             chov ? pal->hover : pal->paper, chov ? pal->sky : pal->line, 2);
      if (show_focus && ui->confirm_choice == 0) {
        dp_ui_draw_outline(band, W, BH, lay.cancel_x, lay.cancel_y + oy + cdy, lay.cancel_w, lay.cancel_h,
                           DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
      }
      int clw = dp_font_measure(DP_FONT_15, "Cancel");
      dp_font_draw(band, W, BH, lay.cancel_x + (lay.cancel_w - clw) / 2,
                   text_y(lay.cancel_y + oy + cdy, lay.cancel_h, DP_FONT_15), DP_FONT_15, pal->ink, "Cancel");

      int ohov = point_in_box(hx, hy, lay.ok_x, lay.ok_y, lay.ok_w, lay.ok_h);
      int ody = (ohov && ui->mouse_down) ? 2 : 0;
      uint32_t obg = ohov ? blend_err_hover(pal->err, ui->theme_mode) : pal->err;
      uint32_t ofg = (ui->theme_mode == DP_THEME_MODE_DARK) ? DP_TOK_ON_SKY : 0xFFFFFFFFu;
      dp_ui_draw_notched_box(band, W, BH, lay.ok_x, lay.ok_y + oy + ody, lay.ok_w, lay.ok_h, obg, obg, 2);
      if (show_focus && ui->confirm_choice == 1) {
        dp_ui_draw_outline(band, W, BH, lay.ok_x, lay.ok_y + oy + ody, lay.ok_w, lay.ok_h,
                           DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
      }
      int olw = dp_font_measure(DP_FONT_15, "Reset");
      dp_font_draw(band, W, BH, lay.ok_x + (lay.ok_w - olw) / 2,
                   text_y(lay.ok_y + oy + ody, lay.ok_h, DP_FONT_15), DP_FONT_15, ofg, "Reset");
    } else {
      int reset_foc = (ui->focus_row == bar_row);
      int reset_hov = !ui->listening && point_in_box(hx, hy, lay.reset_x, lay.reset_y, lay.reset_w, lay.reset_h);
      int reset_dy = (reset_hov && ui->mouse_down) ? 2 : 0;
      dp_ui_draw_notched_box(band, W, BH, lay.reset_x, lay.reset_y + oy + reset_dy, lay.reset_w, lay.reset_h,
                             reset_hov ? pal->hover : pal->paper,
                             reset_hov ? pal->sky : pal->line, 2);
      if (show_focus && reset_foc) {
        dp_ui_draw_outline(band, W, BH, lay.reset_x, lay.reset_y + oy + reset_dy, lay.reset_w, lay.reset_h,
                           DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
      }
      const char *rlbl = "Reset defaults";
      int rlw = dp_font_measure(DP_FONT_15, rlbl);
      dp_font_draw(band, W, BH, lay.reset_x + (lay.reset_w - rlw) / 2,
                   text_y(lay.reset_y + oy + reset_dy, lay.reset_h, DP_FONT_15), DP_FONT_15, pal->ink, rlbl);
    }

    /* Dynamic single-button reset hint */
    char r_hint[64];
    controls_reset_hint(ui, r_hint, sizeof r_hint);
    if (r_hint[0]) {
      dp_font_draw_clipped(band, W, BH, lay.hint_x, text_y(lay.hint_y + oy, NOTE_LINE, DP_FONT_13_5),
                           lay.list_w, DP_FONT_13_5, pal->dim, r_hint);
    }

    dp_ui_fade_apply(&ui->fade_buf, dst, W, H, lay.x0 - 4, scroll_y, lay.cw + 8, BH, fade_top, fade_bot);

    /* Reserved header space above scrollable band when scrolled past subtitle during listen/status */
    if (pin_h > 0) {
      int ban_h = 34;
      int ban_y = lay.band_y + 4;
      uint32_t bbg = ui->listening ? pal->listen_bg : pal->paper;
      uint32_t bbd = ui->listening ? pal->focus : (ui->note_is_error ? pal->err : pal->ok);
      uint32_t bfg = ui->listening ? pal->listen_fg : (ui->note_is_error ? pal->err : pal->ok);
      dp_ui_draw_notched_box(dst, W, H, lay.list_x, ban_y, lay.list_w, ban_h, bbg, bbd, 2);
      dp_font_draw_clipped(dst, W, H, lay.list_x + 14, text_y(ban_y, ban_h, DP_FONT_13_5),
                           lay.list_w - 28, DP_FONT_13_5, bfg, sub);
    }

    /* Bottom-left ViewBar corner (distinct vertical stop bar_row + 1) */
    int back_foc = (!ui->confirm_reset && ui->focus_row == bar_row + 1);
    int back_hov = point_in_box(ui->hover_x, ui->hover_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h);
    int back_dy = (back_hov && ui->mouse_down) ? 2 : 0;
    dp_ui_draw_corner_for(dst, W, H, lay.back_x, lay.corner_y + back_dy, lay.back_w, lay.corner_h,
                          DP_HINT_BACK, ui->input_mode, DP_ICON_BACK, pal->ink, back_hov, pal->line, pal);
    if (show_focus && back_foc) {
      dp_ui_draw_outline(dst, W, H, lay.back_x + 2, lay.corner_y + back_dy + 2, lay.back_w - 4, lay.corner_h - 4,
                         DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
    }

    dp_ui_view_anim_end_frame(&ui->view_anim, fb, W, H, lay.top_h, lay.bot_h);
  }

  /* Pinned top-bar logo and sound status drawn after view_anim so they never double-fade */
  if (ui->view_anim.phase != 3) {
    dp_mark_draw(fb, W, H, DP_TOK_BAR_MARK_X, (lay.top_h - DP_TOK_BAR_MARK_PX) / 2, DP_TOK_BAR_MARK_PX,
                 ui->logo_pose, ui->logo_colour, ui->theme_mode, 1);
    dp_ui_status_box st = lay.status;
    int st_hov = point_in_box(ui->hover_x, ui->hover_y, st.x, st.y, st.w, st.h);
    if (st_hov && ui->mouse_down) st.y += 2;
    dp_ui_draw_status_for(fb, W, H, &st, lay.top_h, ui->menu_sounds, st_hov, ui->input_mode, pal);
  }

  if (out_frame) {
    out_frame->pixels = fb;
    out_frame->width = W;
    out_frame->height = H;
    out_frame->stride_pixels = W;
  }
}

static void persist_controls(dp_controls_ui *ui, const dp_controls_store *store, const char *controls_path) {
  if (!store || !controls_path || !controls_path[0]) return;
  char err[256];
  if (!dp_controls_save(store, controls_path, err, sizeof err)) {
    dp_controls_ui_set_note(ui, err, 1);
  }
}

static void start_listen(dp_controls_ui *ui) {
  ui->listening = 1;
  ui->listen_ms = LISTEN_TIMEOUT_MS;
  ui->confirm_reset = 0;
  ui->last_sound = DP_UI_SND_TICK;
  dp_controls_ui_set_note(ui, "", 0);
}

int dp_controls_ui_step_input(
  dp_controls_ui *ui,
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *controls_path,
  uint32_t ui_keys,
  dp_key_code captured_key,
  dp_pad_code captured_pad,
  int mouse_x,
  int mouse_y,
  int mouse_clicked
) {
  if (!ui || !cc) return DP_CONTROLS_ACT_NONE;
  ui->last_sound = -1;
  if (ui->view_anim.phase == 2 || ui->view_anim.phase == 3) return DP_CONTROLS_ACT_NONE;
  if (mouse_x >= 0 && mouse_y >= 0) {
    ui->hover_x = mouse_x;
    ui->hover_y = mouse_y;
  }
  controls_layout lay;
  compute_layout(ui, cc, &lay);
  clamp_state(ui, cc, &lay);
  int bar_row = (int)cc->button_count;
  int vis_scroll = current_vis_scroll(ui);
  int pin_h = pinned_banner_height(ui, &lay, vis_scroll);
  int scroll_y = lay.band_y + pin_h;
  int scroll_h = lay.band_h - pin_h;

  if (ui->listening) {
    /* Allow Esc, gamepad Back on Keyboard column, or synthetic Back with no pad input to cancel */
    if (captured_key == DP_KEY_ESCAPE ||
        (ui->focus_col == 0 && (ui_keys & DP_UI_BACK)) ||
        (ui->focus_col == 1 && captured_pad == DP_PAD_NONE && (ui_keys & DP_UI_BACK))) {
      ui->listening = 0;
      ui->listen_ms = 0u;
      ui->last_sound = DP_UI_SND_CLOSE;
      dp_controls_ui_set_note(ui, "Canceled rebind.", 0);
      return DP_CONTROLS_ACT_NONE;
    }
    /* Delete while listening unbinds the focused binding cleanly without capturing a key/pad */
    if (ui->focus_row >= 0 && ui->focus_row < bar_row && (ui_keys & DP_UI_SECONDARY) &&
        ((ui->focus_col == 0 && captured_key == DP_KEY_NONE) ||
         (ui->focus_col == 1 && captured_pad == DP_PAD_NONE))) {
      char msg[256];
      if (ui->focus_col == 0) {
        (void)dp_controls_unbind_key(store, cc, (uint32_t)ui->focus_row, msg, sizeof msg);
      } else {
        (void)dp_controls_unbind_pad(store, cc, (uint32_t)ui->focus_row, msg, sizeof msg);
      }
      ui->listening = 0;
      ui->listen_ms = 0u;
      ui->dirty = 1;
      ui->last_sound = DP_UI_SND_TICK;
      dp_controls_ui_set_note(ui, msg, 0);
      persist_controls(ui, store, controls_path);
      return DP_CONTROLS_ACT_NONE;
    }
    /* Clicking Back or anywhere outside the active listening cell cancels cleanly */
    if (mouse_clicked && mouse_x >= 0 && mouse_y >= 0) {
      int inside_cell = 0;
      if (ui->focus_row >= 0 && ui->focus_row < bar_row &&
          mouse_y >= scroll_y && mouse_y < scroll_y + scroll_h) {
        int py = mouse_y - scroll_y + vis_scroll;
        int ry = lay.list_y + ui->focus_row * (lay.row_h + 2);
        int cy = ry + (lay.row_h - lay.cell_h) / 2;
        int cx = (ui->focus_col == 0) ? lay.key_x : lay.pad_x;
        int cw = (ui->focus_col == 0) ? lay.key_w : lay.pad_w;
        inside_cell = point_in_box(mouse_x, py, cx, cy, cw, lay.cell_h);
      }
      if (!inside_cell) {
        ui->listening = 0;
        ui->listen_ms = 0u;
        ui->last_sound = DP_UI_SND_CLOSE;
        dp_controls_ui_set_note(ui, "Canceled rebind.", 0);
      }
      return DP_CONTROLS_ACT_NONE;
    }
    if (ui->focus_row >= 0 && ui->focus_row < bar_row) {
      char msg[256];
      if (ui->focus_col == 0 && captured_key != DP_KEY_NONE) {
        if (dp_controls_rebind_key(store, cc, (uint32_t)ui->focus_row, captured_key, msg, sizeof msg)) {
          ui->listening = 0;
          ui->listen_ms = 0u;
          ui->dirty = 1;
          ui->last_sound = DP_UI_SND_ON;
          dp_controls_ui_set_note(ui, msg, 0);
          persist_controls(ui, store, controls_path);
        } else {
          ui->last_sound = DP_UI_SND_EMPTY;
          dp_controls_ui_set_note(ui, msg[0] ? msg : "Key cannot be bound.", 1);
        }
        return DP_CONTROLS_ACT_NONE;
      }
      if (ui->focus_col == 1 && captured_pad != DP_PAD_NONE) {
        if (dp_controls_rebind_pad_styled(store, cc, (uint32_t)ui->focus_row, captured_pad,
                                          dp_ui_get_pad_style(), msg, sizeof msg)) {
          ui->listening = 0;
          ui->listen_ms = 0u;
          ui->dirty = 1;
          ui->last_sound = DP_UI_SND_ON;
          dp_controls_ui_set_note(ui, msg, 0);
          persist_controls(ui, store, controls_path);
        } else {
          ui->last_sound = DP_UI_SND_EMPTY;
          dp_controls_ui_set_note(ui, msg[0] ? msg : "Controller input cannot be bound.", 1);
        }
        return DP_CONTROLS_ACT_NONE;
      }
    }
    return DP_CONTROLS_ACT_NONE;
  }

  if (ui_keys) ui->keyed = 1;
  if (mouse_clicked) ui->keyed = 0;

  ui->prev_mouse_x = mouse_x;
  ui->prev_mouse_y = mouse_y;

  /* Inline Reset defaults confirmation handling */
  if (ui->confirm_reset) {
    if (ui_keys & DP_UI_BACK) {
      ui->confirm_reset = 0;
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_CONTROLS_ACT_NONE;
    }
    if (ui_keys & DP_UI_THEME) return DP_CONTROLS_ACT_THEME;
    if (ui_keys & DP_UI_SOUND) return DP_CONTROLS_ACT_SOUND;
    if (mouse_clicked && mouse_x >= 0 && mouse_y >= 0) {
      if (point_in_box(mouse_x, mouse_y, lay.status.x, lay.status.y, lay.status.w, lay.status.h)) {
        return DP_CONTROLS_ACT_SOUND;
      }
      if (point_in_box(mouse_x, mouse_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h)) {
        ui->confirm_reset = 0;
        ui->last_sound = DP_UI_SND_CLOSE;
        return DP_CONTROLS_ACT_BACK;
      }
      if (mouse_y >= scroll_y && mouse_y < scroll_y + scroll_h) {
        int py = mouse_y - scroll_y + vis_scroll;
        if (point_in_box(mouse_x, py, lay.ok_x, lay.ok_y, lay.ok_w, lay.ok_h)) {
          dp_controls_reset_console(store, cc);
          ui->dirty = 1;
          ui->confirm_reset = 0;
          ui->last_sound = DP_UI_SND_ON;
          dp_controls_ui_set_note(ui, "Restored console defaults.", 0);
          persist_controls(ui, store, controls_path);
          return DP_CONTROLS_ACT_NONE;
        }
        if (point_in_box(mouse_x, py, lay.cancel_x, lay.cancel_y, lay.cancel_w, lay.cancel_h)) {
          ui->confirm_reset = 0;
          ui->last_sound = DP_UI_SND_CLOSE;
          return DP_CONTROLS_ACT_NONE;
        }
      }
      ui->confirm_reset = 0;
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_CONTROLS_ACT_NONE;
    }
    if (ui_keys & DP_UI_LEFT) {
      if (ui->confirm_choice != 0) {
        ui->confirm_choice = 0;
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_CONTROLS_ACT_NONE;
    }
    if (ui_keys & DP_UI_RIGHT) {
      if (ui->confirm_choice != 1) {
        ui->confirm_choice = 1;
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_CONTROLS_ACT_NONE;
    }
    if (ui_keys & DP_UI_NEXT_PANE) {
      ui->confirm_choice = !ui->confirm_choice;
      ui->last_sound = DP_UI_SND_MOVE;
      return DP_CONTROLS_ACT_NONE;
    }
    if (ui_keys & DP_UI_ACTIVATE) {
      if (ui->confirm_choice == 1) {
        dp_controls_reset_console(store, cc);
        ui->dirty = 1;
        ui->confirm_reset = 0;
        ui->last_sound = DP_UI_SND_ON;
        dp_controls_ui_set_note(ui, "Restored console defaults.", 0);
        persist_controls(ui, store, controls_path);
      } else {
        ui->confirm_reset = 0;
        ui->last_sound = DP_UI_SND_CLOSE;
      }
      return DP_CONTROLS_ACT_NONE;
    }
    if (ui_keys & (DP_UI_UP | DP_UI_DOWN | DP_UI_HOME | DP_UI_END)) {
      ui->confirm_reset = 0;
    } else {
      return DP_CONTROLS_ACT_NONE;
    }
  }

  /* Mouse clicks update focus; mouse hover stays independent of keyboard focus. */
  if (mouse_clicked && mouse_x >= 0 && mouse_y >= 0) {
    if (point_in_box(mouse_x, mouse_y, lay.status.x, lay.status.y, lay.status.w, lay.status.h)) {
      return DP_CONTROLS_ACT_SOUND;
    }
    if (point_in_box(mouse_x, mouse_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h)) {
      ui->focus_row = bar_row + 1;
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_CONTROLS_ACT_BACK;
    }
    if (mouse_y >= scroll_y && mouse_y < scroll_y + scroll_h) {
      int py = mouse_y - scroll_y + vis_scroll;
      if (lay.sw_h > 0 && ui->console_count > 1) {
        if (point_in_box(mouse_x, py, lay.sw_prev_x, lay.sw_y, lay.sw_prev_w, lay.sw_h)) {
          ui->last_sound = DP_UI_SND_FILTER_PREV;
          return DP_CONTROLS_ACT_PREV_CONSOLE;
        }
        if (point_in_box(mouse_x, py, lay.sw_next_x, lay.sw_y, lay.sw_next_w, lay.sw_h)) {
          ui->last_sound = DP_UI_SND_FILTER_NEXT;
          return DP_CONTROLS_ACT_NEXT_CONSOLE;
        }
      }
      if (point_in_box(mouse_x, py, lay.reset_x, lay.reset_y, lay.reset_w, lay.reset_h)) {
        ui->focus_row = bar_row;
        ui->confirm_reset = 1;
        ui->confirm_choice = 0;
        ui->last_sound = DP_UI_SND_TICK;
        compute_layout(ui, cc, &lay);
        show_focus(ui, cc, &lay);
        return DP_CONTROLS_ACT_NONE;
      }
      for (int idx = 0; idx < bar_row; idx++) {
        int ry = lay.list_y + idx * (lay.row_h + 2);
        int cy = ry + (lay.row_h - lay.cell_h) / 2;
        if (point_in_box(mouse_x, py, lay.key_x, cy, lay.key_w, lay.cell_h)) {
          ui->focus_row = idx;
          ui->focus_col = 0;
          start_listen(ui);
          show_focus(ui, cc, &lay);
          return DP_CONTROLS_ACT_NONE;
        }
        if (point_in_box(mouse_x, py, lay.pad_x, cy, lay.pad_w, lay.cell_h)) {
          ui->focus_row = idx;
          ui->focus_col = 1;
          start_listen(ui);
          show_focus(ui, cc, &lay);
          return DP_CONTROLS_ACT_NONE;
        }
      }
    }
  }

  if (ui_keys & DP_UI_BACK) {
    ui->last_sound = DP_UI_SND_CLOSE;
    return DP_CONTROLS_ACT_BACK;
  }
  if (ui_keys & DP_UI_THEME) return DP_CONTROLS_ACT_THEME;
  if (ui_keys & DP_UI_SOUND) return DP_CONTROLS_ACT_SOUND;
  if (ui->console_count > 1) {
    if (ui_keys & DP_UI_TAB_PREV) {
      ui->last_sound = DP_UI_SND_FILTER_PREV;
      return DP_CONTROLS_ACT_PREV_CONSOLE;
    }
    if (ui_keys & DP_UI_TAB_NEXT) {
      ui->last_sound = DP_UI_SND_FILTER_NEXT;
      return DP_CONTROLS_ACT_NEXT_CONSOLE;
    }
  }

  int max_row = bar_row + 1;
  if (ui_keys & DP_UI_HOME) {
    if (ui->focus_row != 0) {
      ui->focus_row = 0;
      show_focus(ui, cc, &lay);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_CONTROLS_ACT_NONE;
  }
  if (ui_keys & DP_UI_END) {
    if (ui->focus_row != bar_row || ui->focus_col != 0) {
      ui->focus_row = bar_row;
      ui->focus_col = 0;
      show_focus(ui, cc, &lay);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_CONTROLS_ACT_NONE;
  }
  if (ui_keys & DP_UI_UP) {
    if (ui->focus_row > 0) {
      ui->focus_row--;
      show_focus(ui, cc, &lay);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_CONTROLS_ACT_NONE;
  }
  if (ui_keys & DP_UI_DOWN) {
    if (ui->focus_row < max_row) {
      ui->focus_row++;
      show_focus(ui, cc, &lay);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_CONTROLS_ACT_NONE;
  }
  if (ui_keys & DP_UI_LEFT) {
    if (ui->focus_row < bar_row && ui->focus_col > 0) {
      ui->focus_col = 0;
      show_focus(ui, cc, &lay);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_CONTROLS_ACT_NONE;
  }
  if (ui_keys & DP_UI_RIGHT) {
    if (ui->focus_row < bar_row && ui->focus_col < 1) {
      ui->focus_col = 1;
      show_focus(ui, cc, &lay);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_CONTROLS_ACT_NONE;
  }
  if (ui_keys & DP_UI_NEXT_PANE) {
    if (ui->focus_row < bar_row) {
      ui->focus_col = !ui->focus_col;
      show_focus(ui, cc, &lay);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_CONTROLS_ACT_NONE;
  }

  if ((ui_keys & DP_UI_SECONDARY) && ui->focus_row >= 0 && ui->focus_row < bar_row) {
    char blabel[64];
    char msg[128];
    dp_button_label(cc->buttons[ui->focus_row].name, blabel, sizeof blabel);
    if (ui->focus_col == 0) {
      dp_controls_reset_key(store, cc, (uint32_t)ui->focus_row);
      snprintf(msg, sizeof msg, "%s key restored to default.", blabel);
    } else {
      dp_controls_reset_pad(store, cc, (uint32_t)ui->focus_row);
      snprintf(msg, sizeof msg, "%s controller restored to default.", blabel);
    }
    ui->dirty = 1;
    ui->last_sound = DP_UI_SND_TICK;
    dp_controls_ui_set_note(ui, msg, 0);
    persist_controls(ui, store, controls_path);
    return DP_CONTROLS_ACT_NONE;
  }

  if (ui_keys & DP_UI_ACTIVATE) {
    if (ui->focus_row < bar_row) {
      start_listen(ui);
      show_focus(ui, cc, &lay);
      return DP_CONTROLS_ACT_NONE;
    }
    if (ui->focus_row == bar_row) {
      ui->confirm_reset = 1;
      ui->confirm_choice = 0;
      ui->last_sound = DP_UI_SND_TICK;
      compute_layout(ui, cc, &lay);
      show_focus(ui, cc, &lay);
      return DP_CONTROLS_ACT_NONE;
    }
    ui->last_sound = DP_UI_SND_CLOSE;
    return DP_CONTROLS_ACT_BACK;
  }
  return DP_CONTROLS_ACT_NONE;
}

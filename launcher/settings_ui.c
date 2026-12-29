/*
 * The native launcher's Settings screen, drawn as the site's Settings card (src/components/SettingsCard.astro and
 * its rules in src/styles/global.css): a column 760 wide in the middle, its title, then one box with a row for
 * each setting, its name on the left and its switch or choice on the right, with no line of description (#1328).
 * The logo's row shows the logo big with its pose and colour under it. The settings only the launcher has come
 * after the logo's row, drawn the same way, and under the box are the note and Forget my choices. The top bar
 * keeps the logo and the sound's button, and the bar along the bottom keeps Back, as the site's do while Settings
 * is open. The title, the box and the note move up and down as one, between the two bars.
 * Renders at the window's own size with zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#include "settings_ui.h"
#include "font.h"
#include "tokens.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* What focus moves through, in order: each setting, Forget my choices, Your privacy, then Back. */
enum {
  ROW_MENU_SOUNDS = 0,
  ROW_THEME = 1,
  ROW_MOTION = 2,
  ROW_EARLY = 3,
  ROW_TRANSITION = 4,
  ROW_LOGO_POSE = 5,
  ROW_LOGO_COLOUR = 6,
  ROW_VOLUME = 7,
  ROW_MUTE = 8,
  ROW_FULLSCREEN = 9,
  ROW_SCALE = 10,
  ROW_TOUCH_OPACITY = 11,
  ROW_CONTROLS = 12,
  ROW_FORGET = 13,
  ROW_PRIVACY = 14,
  ROW_BACK = 15,
  SETTINGS_FOCUS_COUNT = 16
};

/* The rows of the box: the logo's pose and colour share one. */
enum {
  BOX_LOGO = 5,
  BOX_COUNT = 12
};

/* what a row holds on its right */
enum { KIND_SWITCH, KIND_SEG, KIND_STEP, KIND_BTN, KIND_BTN_ALT, KIND_LOGO };

/* the site's sizes, by their rules */
#define TITLE_LINE 32   /* .card-title: 24px/32px */
#define LABEL_LINE 20   /* .set-label: 15px/20px */
#define DESC_GAP 4      /* .set-desc: 4px over 13.5px/20px */
#define DESC_LINE 20
#define SWITCH_W 40     /* .switch: 2px of padding each side of a 32px track with 2px of margin */
#define SWITCH_H 32     /* 6px of padding over and under a 16px track with 2px of margin */
#define SEG_H 32        /* .seg label: 6px over and under a 20px line */
#define SEG_PAD 12      /* .seg label: 12px each side */
#define BTN_H 42        /* .card-profile .set-row .btn: at least 42 high */
#define BTN_PAD 22      /* .btn: 22px each side */
#define MARK_SZ DP_TOK_SETTINGS_MARK_PX /* .set-mark */
#define PICK_W 228      /* .set-picks .seg: min(228px, 100%) */
#define NOTE_LINE 20    /* .card-note and .card-links: 13.5px/20px */
#define LINK_HIT_H 40   /* touch-friendly footer link hitbox height */
#define SEC_HEAD_H 26   /* inline visual section header height inside list box */
#define WHEEL_STEP 48

enum {
  SETTINGS_SEC_APPEARANCE = 0,
  SETTINGS_SEC_AUDIO_DISPLAY = 1,
  SETTINGS_SEC_CONTROLS_TOUCH = 2,
  SETTINGS_SEC_COUNT = 3
};

static const char *const SECTION_NAMES[SETTINGS_SEC_COUNT] = {
  "Appearance",
  "Audio & Display",
  "Controls & Touch"
};

static const int SECTION_START_ROW[SETTINGS_SEC_COUNT] = {
  ROW_MENU_SOUNDS,
  ROW_VOLUME,
  ROW_TOUCH_OPACITY
};

typedef struct set_box {
  int y, h;     /* in the page, before it moves */
  int sec_h;    /* optional inline section header height at the top of this box */
  int content_h; /* the tallest of its name and what it holds */
} set_box;

typedef struct settings_layout {
  int w, h;
  int top_h, bot_h;
  int band_y, band_h; /* the page's room, between the two bars */
  int x0, cw;         /* the column's insides */
  int title_y;
  int tab_shown;
  int tab_y, tab_h;
  int tab_x[SETTINGS_SEC_COUNT];
  int tab_w[SETTINGS_SEC_COUNT];
  int list_x, list_y, list_w, list_h;
  int row_pad;
  int content_x, content_r; /* a row's insides, left and right */
  int mark_margin;
  int picks_stacked;
  set_box box[BOX_COUNT];
  int note_y, links_y;
  int cf_h;
  int cf_cancel_x, cf_cancel_y, cf_cancel_w, cf_cancel_h;
  int cf_ok_x, cf_ok_y, cf_ok_w, cf_ok_h;
  int content_h;
  int max_scroll;
  int corner_y, corner_h, back_x, back_w;
  dp_ui_status_box status;
  int flow_y, flow_h, cancel_x, cancel_y, cancel_w, cancel_h;
} settings_layout;

static uint32_t settings_err_hover(uint32_t err, dp_theme_mode mode) {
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

static uint32_t *settings_fb(dp_settings_ui *ui, int *out_w, int *out_h) {
  int w = (ui->vp_w > 0) ? ui->vp_w : DP_SETTINGS_UI_WIDTH;
  int h = (ui->vp_h > 0) ? ui->vp_h : DP_SETTINGS_UI_HEIGHT;
  if (w == DP_SETTINGS_UI_WIDTH && h == DP_SETTINGS_UI_HEIGHT) {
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
      *out_w = DP_SETTINGS_UI_WIDTH;
      *out_h = DP_SETTINGS_UI_HEIGHT;
      return ui->pixels;
    }
    ui->dyn_cap = need;
  }
  *out_w = w;
  *out_h = h;
  return ui->dyn_pixels;
}

/* which row of the box a focus stop is in, or -1 for Forget my choices, Your privacy, and Back */
static int box_of(int focus) {
  if (focus < 0) return -1;
  if (focus <= ROW_TRANSITION) return focus;
  if (focus <= ROW_LOGO_COLOUR) return BOX_LOGO;
  if (focus <= ROW_CONTROLS) return focus - 1;
  return -1;
}

/* the first focus stop in a row of the box */
static int focus_of_box(int box) {
  if (box <= ROW_TRANSITION) return box;
  if (box == BOX_LOGO) return ROW_LOGO_POSE;
  return box + 1;
}

static int section_of_row(int row) {
  if (row >= ROW_TOUCH_OPACITY) return SETTINGS_SEC_CONTROLS_TOUCH;
  if (row >= ROW_VOLUME) return SETTINGS_SEC_AUDIO_DISPLAY;
  return SETTINGS_SEC_APPEARANCE;
}

static const char *box_section_header(int box) {
  int row = focus_of_box(box);
  if (row == ROW_VOLUME) return SECTION_NAMES[SETTINGS_SEC_AUDIO_DISPLAY];
  if (row == ROW_TOUCH_OPACITY) return SECTION_NAMES[SETTINGS_SEC_CONTROLS_TOUCH];
  return NULL;
}

static int box_kind(int box) {
  switch (focus_of_box(box)) {
    case ROW_MENU_SOUNDS:
    case ROW_EARLY:
    case ROW_MUTE:
    case ROW_FULLSCREEN:
    case ROW_SCALE:
      return KIND_SWITCH;
    case ROW_THEME:
    case ROW_MOTION:
    case ROW_TRANSITION:
      return KIND_SEG;
    case ROW_LOGO_POSE:
      return KIND_LOGO;
    case ROW_VOLUME:
    case ROW_TOUCH_OPACITY:
      return KIND_STEP;
    default:
      return KIND_BTN_ALT;
  }
}

/* Settings rows have no description lines (#1328); Profile and Sync rows live in Profile. */
static int box_has_desc(int box) {
  (void)box;
  return 0;
}

static int control_h(int kind) {
  switch (kind) {
    case KIND_SWITCH: return SWITCH_H;
    case KIND_SEG:
    case KIND_STEP: return SEG_H + 4;
    default: return BTN_H + 4;
  }
}

/* .card-note: as many lines of 20px as its words take at the column's width */
static int note_gap(void) {
  int gap = NOTE_LINE - dp_font_line_height(DP_FONT_13_5);
  return gap > 0 ? gap : 0;
}

static const char *note_words(const dp_settings_ui *ui) {
  if (!ui) return "";
  return ui->note[0] ? ui->note : ui->note_shown;
}

static int note_lines(const dp_settings_ui *ui, int max_w) {
  const char *words = note_words(ui);
  if (!words[0] || max_w <= 0) return 1;
  int hgt = dp_font_draw_wrapped(NULL, 0, 0, 0, 0, max_w, 0, note_gap(), DP_FONT_13_5, 0, words);
  int step = dp_font_line_height(DP_FONT_13_5) + note_gap();
  int n = step > 0 ? (hgt + note_gap() + step - 1) / step : 1;
  return n > 0 ? n : 1;
}

static void compute_layout(const dp_settings_ui *ui, settings_layout *lay) {
  int w = (ui && ui->vp_w > 0) ? ui->vp_w : DP_SETTINGS_UI_WIDTH;
  int h = (ui && ui->vp_h > 0) ? ui->vp_h : DP_SETTINGS_UI_HEIGHT;
  memset(lay, 0, sizeof *lay);
  lay->w = w;
  lay->h = h;
  /* the menu's bars, as the main screen has them (catalog_ui.c) */
  int narrow = w < DP_TOK_BP_NARROW_W;
  lay->top_h = narrow ? DP_TOK_TOP_BAR_NARROW_H : DP_TOK_TOP_BAR_H;
  lay->bot_h = narrow ? DP_TOK_BOT_BAR_NARROW_H : DP_TOK_BOT_BAR_H;
  lay->band_y = lay->top_h;
  lay->band_h = h - lay->top_h - lay->bot_h;
  if (lay->band_h < 40) lay->band_h = 40;

  /* .view.card-settings .card-body: at most 760 wide, 24px each side, 30 over and 16 under (24 on a narrow one) */
  int phone = w <= DP_TOK_BP_PHONE_W;
  int col_w = w < DP_TOK_COL_MAX_W ? w : DP_TOK_COL_MAX_W;
  int pad = phone ? DP_TOK_COL_PAD_PHONE_X : DP_TOK_COL_PAD_X;
  lay->x0 = (w - col_w) / 2 + pad;
  lay->cw = col_w - 2 * pad;
  lay->title_y = phone ? 22 : 30;
  int pad_bottom = DP_TOK_FADE_TROPHIES_BOT_PX;

  /* Quick-jump section pills aligned on the right of the Settings title row when space allows */
  {
    int title_w = dp_font_measure(DP_FONT_24, "Settings");
    int pills_tot = 0;
    for (int s = 0; s < SETTINGS_SEC_COUNT; s++) {
      lay->tab_w[s] = dp_font_measure(DP_FONT_12_5, SECTION_NAMES[s]) + 16;
      pills_tot += lay->tab_w[s];
      if (s > 0) pills_tot += 6;
    }
    if (title_w + 16 + pills_tot <= lay->cw) {
      lay->tab_shown = 1;
      lay->tab_h = 26;
      lay->tab_y = lay->title_y + (TITLE_LINE - lay->tab_h) / 2;
      int tx = lay->x0 + lay->cw - pills_tot;
      for (int s = 0; s < SETTINGS_SEC_COUNT; s++) {
        lay->tab_x[s] = tx;
        tx += lay->tab_w[s] + 6;
      }
    }
  }

  /* .set-list: 22px under the title, 2px in from each side */
  lay->list_x = lay->x0 + 2;
  lay->list_w = lay->cw - 4;
  lay->list_y = lay->title_y + TITLE_LINE + 22;
  /* .set-row: 14px over and under, 10 on a wide screen that isn't tall, and 16 each side */
  lay->row_pad = (w >= 700 && h <= 820) ? DP_TOK_ROW_PAD_Y_TIGHT : DP_TOK_ROW_PAD_Y;
  lay->content_x = lay->list_x + DP_TOK_ROW_PAD_X;
  lay->content_r = lay->list_x + lay->list_w - DP_TOK_ROW_PAD_X;
  lay->mark_margin = (w >= 700) ? 6 : 14;
  int inner = lay->content_r - lay->content_x;
  lay->picks_stacked = (2 * (PICK_W + 4) + 12) > inner;

  int y = lay->list_y;
  for (int b = 0; b < BOX_COUNT; b++) {
    int kind = box_kind(b);
    if (ui && ui->no_fullscreen && focus_of_box(b) == ROW_FULLSCREEN) {
      lay->box[b] = (set_box){ y, 0, 0, 0 };
      continue;
    }
    int sec_h = box_section_header(b) ? SEC_HEAD_H : 0;
    lay->box[b].sec_h = sec_h;
    if (kind == KIND_LOGO) {
      int picks_h = lay->picks_stacked ? (SEG_H + 4) * 2 + 8 : SEG_H + 4;
      lay->box[b].content_h = 0;
      lay->box[b].h = sec_h + lay->row_pad + LABEL_LINE + 14 + MARK_SZ + 2 * lay->mark_margin + 14 + picks_h + 16;
    } else {
      int text_h = LABEL_LINE + (box_has_desc(b) ? DESC_GAP + DESC_LINE : 0);
      int ch = control_h(kind);
      lay->box[b].content_h = ch > text_h ? ch : text_h;
      lay->box[b].h = sec_h + lay->row_pad * 2 + lay->box[b].content_h;
    }
    lay->box[b].y = y;
    y += lay->box[b].h + 2;
  }
  lay->list_h = y - 2 - lay->list_y;

  /* .card-settings .card-note: 14px under the box; .card-links 6px under that with >=40px hitbox height */
  lay->note_y = lay->list_y + lay->list_h + 14;
  lay->links_y = lay->note_y + note_lines(ui, lay->cw - 4) * NOTE_LINE + 6;
  int footer_h = LINK_HIT_H;
  if (ui && ui->confirm_forget) {
    int cbtn_h = (h < 500) ? DP_TOK_TOUCH_BTN_MIN_H : BTN_H;
    lay->cf_cancel_w = dp_font_measure(DP_FONT_15, "Cancel") + 36;
    lay->cf_ok_w = dp_font_measure(DP_FONT_15, "Forget") + 36;
    lay->cf_cancel_h = cbtn_h;
    lay->cf_ok_h = cbtn_h;
    int pw = dp_font_measure(DP_FONT_15, "Forget remembered choices?");
    int btns_w = lay->cf_cancel_w + 10 + lay->cf_ok_w;
    int inner_w = lay->list_w - 32;
    if (pw + 16 + btns_w <= inner_w) {
      lay->cf_h = lay->row_pad * 2 + cbtn_h;
      lay->cf_ok_x = lay->list_x + lay->list_w - 16 - lay->cf_ok_w;
      lay->cf_cancel_x = lay->cf_ok_x - 10 - lay->cf_cancel_w;
      lay->cf_cancel_y = lay->cf_ok_y = lay->links_y + (lay->cf_h - cbtn_h) / 2;
    } else {
      lay->cf_h = lay->row_pad + LABEL_LINE + 12 + cbtn_h + lay->row_pad;
      lay->cf_cancel_x = lay->list_x + 16;
      lay->cf_ok_x = lay->cf_cancel_x + lay->cf_cancel_w + 10;
      lay->cf_cancel_y = lay->cf_ok_y = lay->links_y + lay->row_pad + LABEL_LINE + 12;
    }
    footer_h = lay->cf_h;
  }
  lay->content_h = lay->links_y + footer_h + 4 + pad_bottom;
  lay->max_scroll = lay->content_h - lay->band_h;
  if (lay->max_scroll < 0) lay->max_scroll = 0;

  /* Back, in the bottom bar, as on the main screen */
  lay->corner_h = DP_TOK_CORNER_H;
  lay->corner_y = h - lay->bot_h + (lay->bot_h - lay->corner_h) / 2;
  lay->back_x = DP_TOK_COL_PAD_NARROW_X;
  dp_ui_input_mode imode = ui ? ui->input_mode : DP_UI_INPUT_KEYS;
  lay->back_w = dp_ui_corner_width_for(DP_HINT_BACK, imode);
  dp_ui_status_layout_for(w, lay->top_h, ui ? ui->last_pad : 0, imode, &lay->status);

  /* a sign-in's card, in the box's place */
  lay->flow_h = (h >= 520) ? 260 : 226;
  lay->flow_y = lay->list_y;
  lay->cancel_w = 136;
  lay->cancel_h = BTN_H;
  lay->cancel_x = lay->x0 + (lay->cw - lay->cancel_w) / 2;
  lay->cancel_y = lay->flow_y + lay->flow_h - lay->cancel_h - 18;
}

#define VIEW_OPEN_DUR_MS DP_TOK_MS_VIEW_PART_IN
#define VIEW_OPEN_STEP_MS DP_TOK_MS_VIEW_PART_WAIT
#define VIEW_OPEN_TOTAL_MS 720u
#define VIEW_OPEN_CALM_MS DP_TOK_MS_VIEW_CALM_IN
#define VIEW_CLOSE_DUR_MS DP_TOK_MS_VIEW_PART_OUT
#define VIEW_CLOSE_TOTAL_MS 200u
#define VIEW_CLOSE_ROW_BACK_MS 110u
#define VIEW_CLOSE_CALM_MS DP_TOK_MS_VIEW_CALM_OUT
#define VIEW_CLOSE_CALM_BACK_MS DP_TOK_MS_VIEW_CALM_ROW
#define VIEW_UNDERLAY_OUT_MS DP_TOK_MS_VIEW_MENU_FADE_CARD

static double ease_bezier(double x1, double y1, double x2, double y2, double x) {
  if (x <= 0.0) return 0.0;
  if (x >= 1.0) return 1.0;
  double t = x;
  for (int i = 0; i < 6; i++) {
    double u = 1.0 - t;
    double bx = 3.0 * u * u * t * x1 + 3.0 * u * t * t * x2 + t * t * t;
    double dx = 3.0 * u * u * x1 + 6.0 * u * t * (x2 - x1) + 3.0 * t * t * (1.0 - x2);
    if (fabs(dx) < 1e-6) break;
    t -= (bx - x) / dx;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
  }
  double u = 1.0 - t;
  return 3.0 * u * u * t * y1 + 3.0 * u * t * t * y2 + t * t * t;
}

static double ease_view_in(double t) { return ease_bezier(0.2, 0.9, 0.25, 1.0, t); }
static double ease_view_out(double t) { return ease_bezier(0.4, 0.0, 1.0, 1.0, t); }
static double ease_out(double t) { return ease_bezier(0.0, 0.0, 0.58, 1.0, t); }

static int clamp_int(int v, int lo, int hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

static uint32_t blend_rgba(uint32_t dst, uint32_t src, int alpha) {
  if (alpha <= 0) return dst;
  if (alpha >= 255) return src | 0xFF000000u;
  int inv = 255 - alpha;
  uint32_t dr = dst & 0xFFu, dg = (dst >> 8) & 0xFFu, db = (dst >> 16) & 0xFFu;
  uint32_t sr = src & 0xFFu, sg = (src >> 8) & 0xFFu, sb = (src >> 16) & 0xFFu;
  uint32_t r = (sr * (uint32_t)alpha + dr * (uint32_t)inv + 127u) / 255u;
  uint32_t g = (sg * (uint32_t)alpha + dg * (uint32_t)inv + 127u) / 255u;
  uint32_t b = (sb * (uint32_t)alpha + db * (uint32_t)inv + 127u) / 255u;
  return 0xFF000000u | (b << 16) | (g << 8) | r;
}

static void clear_layer_rect(uint32_t *layer, int lw, int lh, int rx, int ry, int rw, int rh) {
  if (!layer || lw <= 0 || lh <= 0 || rw <= 0 || rh <= 0) return;
  int x0 = clamp_int(rx, 0, lw);
  int y0 = clamp_int(ry, 0, lh);
  int x1 = clamp_int(rx + rw, 0, lw);
  int y1 = clamp_int(ry + rh, 0, lh);
  if (x1 <= x0 || y1 <= y0) return;
  size_t row_bytes = (size_t)(x1 - x0) * sizeof(uint32_t);
  for (int y = y0; y < y1; y++) {
    memset(layer + (size_t)y * (size_t)lw + (size_t)x0, 0, row_bytes);
  }
}

static void composite_layer_rect(
  uint32_t *dst,
  int W,
  int H,
  const uint32_t *layer,
  int lw,
  int lh,
  int rx,
  int ry,
  int rw,
  int rh,
  int dy,
  double opacity
) {
  int op = (int)(opacity * 255.0 + 0.5);
  if (op <= 0 || lw != W || rw <= 0 || rh <= 0) return;
  if (op > 255) op = 255;
  int x0 = clamp_int(rx, 0, W);
  int x1 = clamp_int(rx + rw, 0, W);
  int y0 = clamp_int(ry, 0, lh);
  int y1 = clamp_int(ry + rh, 0, lh);
  if (x1 <= x0 || y1 <= y0) return;
  for (int y = y0; y < y1; y++) {
    int out_y = y + dy;
    if (out_y < 0 || out_y >= H) continue;
    const uint32_t *srow = layer + (size_t)y * (size_t)lw;
    uint32_t *drow = dst + (size_t)out_y * (size_t)W;
    for (int x = x0; x < x1; x++) {
      uint32_t sp = srow[x];
      uint32_t sa = sp >> 24;
      if (sa == 0u) continue;
      int a = (int)((sa * (uint32_t)op + 127u) / 255u);
      if (a <= 0) continue;
      drow[x] = blend_rgba(drow[x], sp, a);
    }
  }
}

static void format_memory_note(const dp_settings_ui *ui, const dp_settings_view *v, char *out, size_t out_size) {
  const char *items[7];
  int n = 0;
  if (v->menu_sounds) items[n++] = "menu sounds on";
  if (ui->theme_pref == DP_THEME_LIGHT) items[n++] = "light appearance";
  else if (ui->theme_pref == DP_THEME_DARK) items[n++] = "dark appearance";
  if (v->motion == DP_MOTION_CALM) items[n++] = "calm motion";
  if (v->early_dreamports) items[n++] = "early Dreamports shown";
  if (v->transition != DP_TRANSITION_PIXELS) items[n++] = "your transition";
  if (v->logo_pose != DP_LOGO_POSE_LEAP || v->logo_colour != DP_LOGO_COLOUR_DEEP) items[n++] = "your logo";
  if (v->touch_opacity > 0 && v->touch_opacity != 60) items[n++] = "button opacity";
  if (n == 0) {
    snprintf(out, out_size, "What you change here stays in this profile.");
    return;
  }
  size_t pos = (size_t)snprintf(out, out_size, "This profile remembers: ");
  for (int i = 0; i < n && pos < out_size; i++) {
    pos += (size_t)snprintf(out + pos, out_size - pos, "%s%s", i > 0 ? ", " : "", items[i]);
  }
  if (pos < out_size) snprintf(out + pos, out_size - pos, ". It never leaves your device.");
}

static void part_open_pose(const dp_settings_ui *ui, int W, int H, int part_idx, uint32_t ms, int *out_dy, double *out_alpha) {
  if (ui->anim_motion == DP_MOTION_CALM) {
    double t = (double)ms / (double)VIEW_OPEN_CALM_MS;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    *out_dy = 0;
    *out_alpha = t;
    return;
  }
  int d = clamp_int((int)((double)(W < H ? W : H) * 0.04 + 0.5), 12, 32);
  uint32_t delay = VIEW_OPEN_STEP_MS + (uint32_t)part_idx * VIEW_OPEN_STEP_MS;
  if (ms <= delay) {
    *out_dy = d;
    *out_alpha = 0.0;
    return;
  }
  double t = (double)(ms - delay) / (double)VIEW_OPEN_DUR_MS;
  if (t >= 1.0) {
    *out_dy = 0;
    *out_alpha = 1.0;
    return;
  }
  double e = ease_view_in(t);
  *out_dy = (int)((double)d * (1.0 - e) + 0.5);
  *out_alpha = e;
}

static void part_anim_pose(const dp_settings_ui *ui, int W, int H, int part_idx, int *out_dy, double *out_alpha) {
  if (ui->view_phase == 0) {
    *out_dy = 0;
    *out_alpha = 1.0;
    return;
  }
  if (ui->view_phase == 1) {
    part_open_pose(ui, W, H, part_idx, ui->view_ms, out_dy, out_alpha);
    return;
  }
  if (ui->view_phase == 2) {
    int from_dy = 0;
    double from_a = 1.0;
    if (ui->open_ms < VIEW_OPEN_TOTAL_MS) {
      part_open_pose(ui, W, H, part_idx, ui->open_ms, &from_dy, &from_a);
    }
    if (ui->anim_motion == DP_MOTION_CALM) {
      double t = (double)ui->view_ms / (double)VIEW_CLOSE_CALM_MS;
      if (t > 1.0) t = 1.0;
      *out_dy = 0;
      *out_alpha = from_a * (1.0 - t);
      return;
    }
    int to_d = clamp_int((int)((double)(W < H ? W : H) * 0.02 + 0.5), 6, 16);
    double t = (double)ui->view_ms / (double)VIEW_CLOSE_DUR_MS;
    if (t > 1.0) t = 1.0;
    double e = ease_view_out(t);
    *out_dy = (int)((double)from_dy + ((double)to_d - (double)from_dy) * e + 0.5);
    *out_alpha = from_a * (1.0 - e);
    return;
  }
  *out_dy = 0;
  *out_alpha = 0.0;
}

void dp_settings_ui_init(dp_settings_ui *ui) {
  if (!ui) return;
  memset(ui, 0, sizeof *ui);
  ui->prev_mouse_x = -1;
  ui->prev_mouse_y = -1;
  ui->hover_x = -1;
  ui->hover_y = -1;
  ui->last_sound = -1;
  ui->theme_pref = DP_THEME_SYSTEM;
  ui->theme_mode = DP_THEME_MODE_LIGHT;
  ui->last_motion = DP_MOTION_FULL;
  ui->last_transition = DP_TRANSITION_PIXELS;
  ui->last_pose = DP_LOGO_POSE_LEAP;
  ui->last_colour = DP_LOGO_COLOUR_DEEP;
  ui->last_vol_pct = 100;
  ui->last_touch_opacity = 60;
}

void dp_settings_ui_free(dp_settings_ui *ui) {
  if (!ui) return;
  free(ui->dyn_pixels);
  ui->dyn_pixels = NULL;
  ui->dyn_cap = 0;
  free(ui->bare_pixels);
  ui->bare_pixels = NULL;
  free(ui->underlay_pixels);
  ui->underlay_pixels = NULL;
  ui->underlay_w = 0;
  ui->underlay_h = 0;
  free(ui->layer_pixels);
  ui->layer_pixels = NULL;
  ui->layer_cap = 0;
  dp_mark_morph_destroy(ui->mark_morph);
  ui->mark_morph = NULL;
  dp_ui_bg_cache_free(&ui->bg_cache);
  dp_ui_fade_buf_free(&ui->fade_buf);
}

void dp_settings_ui_set_underlay(dp_settings_ui *ui, const uint32_t *underlay, int w, int h) {
  if (!ui) return;
  free(ui->underlay_pixels);
  ui->underlay_pixels = NULL;
  ui->underlay_w = 0;
  ui->underlay_h = 0;
  if (underlay && w > 0 && h > 0) {
    size_t n = (size_t)w * (size_t)h;
    ui->underlay_pixels = (uint32_t *)malloc(n * sizeof(uint32_t));
    if (ui->underlay_pixels) {
      memcpy(ui->underlay_pixels, underlay, n * sizeof(uint32_t));
      ui->underlay_w = w;
      ui->underlay_h = h;
    }
  }
}

void dp_settings_ui_set_underlay_refresh(
  dp_settings_ui *ui,
  dp_settings_underlay_refresh_fn fn,
  void *ctx
) {
  if (!ui) return;
  ui->underlay_refresh_fn = fn;
  ui->underlay_refresh_ctx = ctx;
}

void dp_settings_ui_begin_open(
  dp_settings_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
) {
  if (!ui) return;
  ui->view_phase = 1;
  ui->view_ms = 0u;
  ui->open_ms = 0u;
  ui->anim_motion = motion;
  dp_settings_ui_set_underlay(ui, underlay, w, h);
}

void dp_settings_ui_set_bare_underlay(dp_settings_ui *ui, const uint32_t *bare, int w, int h) {
  if (!ui) return;
  free(ui->bare_pixels);
  ui->bare_pixels = NULL;
  if (!bare || w <= 0 || h <= 0 || w != ui->underlay_w || h != ui->underlay_h) return;
  size_t n = (size_t)w * (size_t)h;
  ui->bare_pixels = (uint32_t *)malloc(n * sizeof(uint32_t));
  if (ui->bare_pixels) memcpy(ui->bare_pixels, bare, n * sizeof(uint32_t));
}

void dp_settings_ui_begin_close(dp_settings_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  if (ui->view_phase == 2 || ui->view_phase == 3) return;
  if (!ui->underlay_pixels && ui->underlay_refresh_fn) {
    int w = (ui->vp_w > 0) ? ui->vp_w : DP_SETTINGS_UI_WIDTH;
    int h = (ui->vp_h > 0) ? ui->vp_h : DP_SETTINGS_UI_HEIGHT;
    size_t n = (size_t)w * (size_t)h;
    uint32_t *up = (uint32_t *)calloc(n, sizeof(uint32_t));
    uint32_t *bp = (uint32_t *)calloc(n, sizeof(uint32_t));
    if (up) {
      ui->underlay_refresh_fn(ui->underlay_refresh_ctx, up, bp, w, h);
      ui->underlay_pixels = up;
      ui->underlay_w = w;
      ui->underlay_h = h;
      free(ui->bare_pixels);
      ui->bare_pixels = bp;
    } else {
      free(bp);
    }
  }
  ui->labels_from = (ui->view_phase == 1) ? dp_ui_labels_open_level(ui->view_ms) : 0.0;
  ui->open_ms = (ui->view_phase == 1) ? ui->view_ms : VIEW_OPEN_TOTAL_MS;
  ui->view_phase = 2;
  ui->view_ms = 0u;
  ui->anim_motion = motion;
}

void dp_settings_ui_drop_underlay(dp_settings_ui *ui) {
  if (!ui) return;
  free(ui->bare_pixels);
  ui->bare_pixels = NULL;
  free(ui->underlay_pixels);
  ui->underlay_pixels = NULL;
  ui->underlay_w = 0;
  ui->underlay_h = 0;
}

static void free_layer_buf(dp_settings_ui *ui) {
  if (!ui) return;
  free(ui->layer_pixels);
  ui->layer_pixels = NULL;
  ui->layer_cap = 0;
}

void dp_settings_ui_tick(dp_settings_ui *ui, uint32_t dt_ms) {
  if (!ui || dt_ms == 0u) return;
  if (dt_ms > 100u) dt_ms = 100u;
  ui->scroll_ticked = 1;
  (void)dp_ui_smooth_scroll_step(&ui->scroll_vis, (double)ui->scroll_px, dt_ms, ui->last_motion == DP_MOTION_CALM);
  if (ui->switch_anim_ms > 0u) {
    ui->switch_anim_ms = (dt_ms >= ui->switch_anim_ms) ? 0u : (ui->switch_anim_ms - dt_ms);
  }
  if (ui->view_phase == 1) {
    ui->view_ms += dt_ms;
    uint32_t total = (ui->anim_motion == DP_MOTION_CALM) ? VIEW_OPEN_CALM_MS : VIEW_OPEN_TOTAL_MS;
    if (ui->view_ms >= total) {
      ui->view_phase = 0;
      ui->view_ms = total;
      free_layer_buf(ui);
      if (ui->underlay_refresh_fn) dp_settings_ui_drop_underlay(ui);
    }
  } else if (ui->view_phase == 2) {
    ui->view_ms += dt_ms;
    uint32_t total = (ui->anim_motion == DP_MOTION_CALM) ? VIEW_CLOSE_CALM_MS : VIEW_CLOSE_TOTAL_MS;
    if (ui->view_ms >= total) {
      ui->view_phase = 3;
      ui->view_ms = total;
      free_layer_buf(ui);
      dp_settings_ui_drop_underlay(ui);
    }
  }
  dp_mark_morph_tick(ui->mark_morph, dt_ms);
}

int dp_settings_ui_close_done(const dp_settings_ui *ui) {
  return (ui && ui->view_phase == 3) ? 1 : 0;
}

int dp_settings_ui_is_animating(const dp_settings_ui *ui) {
  if (!ui) return 0;
  if (ui->view_phase == 1 || ui->view_phase == 2) return 1;
  if (ui->mark_morph && dp_mark_morph_active(ui->mark_morph)) return 1;
  if (ui->switch_anim_ms > 0u) return 1;
  if (ui->scroll_ticked && ui->last_motion != DP_MOTION_CALM &&
      fabs(ui->scroll_vis - (double)ui->scroll_px) >= 0.5) {
    return 1;
  }
  return 0;
}

void dp_settings_ui_set_confirm_forget(dp_settings_ui *ui, int enable) {
  if (!ui) return;
  ui->confirm_forget_on_key = enable ? 1 : 0;
}

void dp_settings_ui_set_viewport(dp_settings_ui *ui, int w, int h) {
  if (!ui) return;
  if (w < 320) w = 320;
  if (h < 240) h = 240;
  ui->vp_w = w;
  ui->vp_h = h;
}

void dp_settings_ui_set_mouse_down(dp_settings_ui *ui, int mouse_down) {
  if (!ui) return;
  ui->mouse_down = mouse_down ? 1 : 0;
}

void dp_settings_ui_set_opened_by_key(dp_settings_ui *ui, int keyed) {
  if (!ui) return;
  ui->keyed = keyed ? 1 : 0;
}

void dp_settings_ui_set_keyed(dp_settings_ui *ui, int keyed) {
  dp_settings_ui_set_opened_by_key(ui, keyed);
}

int dp_settings_ui_last_sound(const dp_settings_ui *ui) {
  return ui ? ui->last_sound : -1;
}

void dp_settings_ui_set_undo_available(dp_settings_ui *ui, int available) {
  if (!ui) return;
  ui->undo_available = available ? 1 : 0;
}

void dp_settings_ui_set_theme(dp_settings_ui *ui, dp_theme_pref pref, dp_theme_mode mode) {
  if (!ui) return;
  ui->theme_pref = pref;
  ui->theme_mode = mode;
}

void dp_settings_ui_set_can_fullscreen(dp_settings_ui *ui, int can) {
  if (ui) ui->no_fullscreen = !can;
}

void dp_settings_ui_set_note(dp_settings_ui *ui, const char *note, int is_error) {
  if (!ui) return;
  snprintf(ui->note, sizeof ui->note, "%s", note ? note : "");
  ui->note_is_error = is_error ? 1 : 0;
}

static void sync_scroll_vis(dp_settings_ui *ui, const settings_layout *lay) {
  if (ui->scroll_px > lay->max_scroll) ui->scroll_px = lay->max_scroll;
  if (ui->scroll_px < 0) ui->scroll_px = 0;
  if (!ui->scroll_ticked || ui->last_motion == DP_MOTION_CALM || ui->scroll_px != ui->last_scroll_target) {
    ui->scroll_vis = (double)ui->scroll_px;
    ui->last_scroll_target = ui->scroll_px;
  }
  if (ui->scroll_vis < 0.0) ui->scroll_vis = 0.0;
  if (ui->scroll_vis > (double)lay->max_scroll) ui->scroll_vis = (double)lay->max_scroll;
}

static void set_scroll_target(dp_settings_ui *ui, const settings_layout *lay, int target) {
  if (target < 0) target = 0;
  if (target > lay->max_scroll) target = lay->max_scroll;
  ui->scroll_px = target;
  ui->last_scroll_target = target;
  if (!ui->scroll_ticked || ui->last_motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)target;
  }
}

static int current_vis_scroll(const dp_settings_ui *ui, const settings_layout *lay) {
  int v = ui->scroll_ticked ? (int)floor(ui->scroll_vis + 0.5) : ui->scroll_px;
  if (v < 0) v = 0;
  if (v > lay->max_scroll) v = lay->max_scroll;
  return v;
}

static void clamp_scroll(dp_settings_ui *ui, const settings_layout *lay) {
  sync_scroll_vis(ui, lay);
}

/* moves the page so the focused setting shows whole, a little in from the bars */
static void show_focus(dp_settings_ui *ui, const settings_layout *lay) {
  if (ui->focus == ROW_BACK) return;
  if (ui->focus == ROW_MENU_SOUNDS) {
    set_scroll_target(ui, lay, 0);
    return;
  }
  if (ui->focus == ROW_FORGET || ui->focus == ROW_PRIVACY) {
    set_scroll_target(ui, lay, lay->max_scroll);
    return;
  }
  int b = box_of(ui->focus);
  if (b < 0) return;
  int top = lay->box[b].y - 2, bottom = lay->box[b].y + lay->box[b].h + 2;
  int target = ui->scroll_px;
  if (top - 8 < target) target = top - 8;
  if (bottom + 8 > target + lay->band_h) target = bottom + 8 - lay->band_h;
  set_scroll_target(ui, lay, target);
}

int dp_settings_ui_scroll_pixels(dp_settings_ui *ui, int dy) {
  if (!ui || ui->flow_active || dy == 0) return 0;
  settings_layout lay;
  compute_layout(ui, &lay);
  sync_scroll_vis(ui, &lay);
  int was = ui->scroll_px;
  set_scroll_target(ui, &lay, ui->scroll_px + dy);
  /* Direct pixel drags (touch pull/flick, analog stick) track 1:1 without damping lag */
  ui->scroll_vis = (double)ui->scroll_px;
  ui->last_scroll_target = ui->scroll_px;
  return ui->scroll_px != was;
}

int dp_settings_ui_scroll_wheel(dp_settings_ui *ui, int wheel_y) {
  if (!ui || ui->flow_active || wheel_y == 0) return 0;
  settings_layout lay;
  compute_layout(ui, &lay);
  sync_scroll_vis(ui, &lay);
  int was = ui->scroll_px;
  set_scroll_target(ui, &lay, ui->scroll_px + (wheel_y < 0 ? 1 : -1) * WHEEL_STEP);
  return ui->scroll_px != was;
}

/* ---- the controls, at the site's measures ---- */

/* a line of text in a line box `line` high whose top is `y`, where the site's would stand */
static int text_y(int y, int line, dp_font_style style) {
  return y + dp_font_line_top(style, line);
}

/* .seg: its labels' widths, each 12px either side of its words, every one after the first with a 2px line before it */
static int seg_width(const char *const *labels, int count, int *widths, int value_idx) {
  int total = 0;
  for (int i = 0; i < count; i++) {
    int tw = dp_font_measure(DP_FONT_13_5, labels[i]);
    /* a value keeps the width of its longest, so its buttons stay where they are as it changes */
    if (i == value_idx) {
      int most = dp_font_measure(DP_FONT_13_5, "100%");
      if (tw < most) tw = most;
    }
    int lw = tw + 2 * SEG_PAD + (i > 0 ? 2 : 0);
    if (widths) widths[i] = lw;
    total += lw;
  }
  return total;
}

/* which label of a seg at `x` the point is over, or -1 */
static int seg_hit(int px, int py, int x, int y, const int *widths, int count) {
  if (py < y || py >= y + SEG_H) return -1;
  int lx = x;
  for (int i = 0; i < count; i++) {
    if (px >= lx && px < lx + widths[i]) return i;
    lx += widths[i];
  }
  return -1;
}

/* a .btn's box, 22px each side of its 15px words, at least 42 high */
static int btn_width(const char *label) {
  return dp_font_measure(DP_FONT_15, label) + 2 * BTN_PAD;
}

static void draw_btn(uint32_t *fb, int fw, int fh, int x, int y, int w, const char *label, int alt, int hover,
                     int pressed, const dp_theme_palette *pal) {
  int dy = (hover && pressed) ? 2 : 0;
  uint32_t bg, frame, fg;
  if (alt) {
    bg = hover ? pal->hover : 0u;
    frame = hover ? pal->sky : pal->line;
    fg = pal->ink;
  } else {
    bg = hover ? pal->act : pal->sky;
    frame = bg;
    fg = hover ? pal->on_act : DP_TOK_ON_SKY;
  }
  dp_ui_draw_notched_box(fb, fw, fh, x, y + dy, w, BTN_H, bg, frame, 2);
  int tw = dp_font_measure(DP_FONT_15, label);
  dp_font_draw(fb, fw, fh, x + (w - tw) / 2, y + dy + (BTN_H - dp_font_line_height(DP_FONT_15)) / 2, DP_FONT_15, fg, label);
}

/* ---- what each row says and holds ---- */

static const char *const THEME_LABS[3] = { "System", "Light", "Dark" };
static const char *const MOTION_LABS[2] = { "Full", "Calm" };
static const char *const TRANS_LABS[3] = { "Pixels", "Power", "Dive" };
static const char *const POSE_LABS[3] = { "Leap", "Jump", "Sleep" };
static const char *const COL_LABS[3] = { "Deep", "Soft", "Lagoon" };

typedef struct row_text {
  const char *label;
  char desc[192];
  const char *labels[3]; /* a seg's or a step's labels, or a button's word in [0] */
  char value[16];
  int count;
  int active;
  int on;
} row_text;

static void row_text_of(const dp_settings_ui *ui, const dp_settings_view *v, int box, row_text *t) {
  memset(t, 0, sizeof *t);
  t->active = -1;
  switch (focus_of_box(box)) {
    case ROW_MENU_SOUNDS: t->label = "Menu sounds"; t->on = v->menu_sounds; break;
    case ROW_THEME:
      t->label = "Appearance";
      memcpy(t->labels, THEME_LABS, sizeof THEME_LABS);
      t->count = 3;
      t->active = (ui->theme_pref == DP_THEME_LIGHT) ? 1 : ((ui->theme_pref == DP_THEME_DARK) ? 2 : 0);
      break;
    case ROW_MOTION:
      t->label = "Motion";
      memcpy(t->labels, MOTION_LABS, sizeof MOTION_LABS);
      t->count = 2;
      t->active = (v->motion == DP_MOTION_CALM) ? 1 : 0;
      break;
    case ROW_EARLY: t->label = "Early Dreamports"; t->on = v->early_dreamports; break;
    case ROW_TRANSITION:
      t->label = "Transition";
      memcpy(t->labels, TRANS_LABS, sizeof TRANS_LABS);
      t->count = 3;
      t->active = (v->transition == DP_TRANSITION_POWER) ? 1 : ((v->transition == DP_TRANSITION_DIVE) ? 2 : 0);
      break;
    case ROW_LOGO_POSE: t->label = "Logo"; break;
    case ROW_VOLUME: {
      float vol = isfinite(v->volume) ? v->volume : 1.0f;
      if (vol < 0.0f) vol = 0.0f;
      if (vol > 2.0f) vol = 2.0f;
      t->label = "Sound volume";
      snprintf(t->value, sizeof t->value, "%d%%", (int)(vol * 100.0f + 0.5f));
      break;
    }
    case ROW_MUTE: t->label = "Mute sound"; t->on = v->muted; break;
    case ROW_FULLSCREEN: t->label = "Full screen"; t->on = v->fullscreen; break;
    case ROW_SCALE: t->label = "Integer pixel scaling"; t->on = v->integer_scale; break;
    case ROW_TOUCH_OPACITY: {
      int pct = v->touch_opacity;
      if (pct < 20) pct = 60;
      if (pct > 100) pct = 100;
      t->label = "Touch button opacity";
      snprintf(t->value, sizeof t->value, "%d%%", pct);
      break;
    }
    case ROW_CONTROLS: t->label = "Controls"; t->labels[0] = "Customize"; break;
    default: t->label = ""; break;
  }
  if (box_kind(box) == KIND_STEP) {
    t->labels[0] = "-";
    t->labels[1] = t->value;
    t->labels[2] = "+";
    t->count = 3;
  }
}

/*
 * The logo's choices' three columns (.set-picks .seg: repeat(3, 1fr)), `w` between them: one width each, but a
 * column whose word and padding need more than that keeps what it needs and the others share the rest, as a
 * browser's grid does. Each of the two lays its own out.
 */
static void pick_columns(int w, const char *const *labels, int *widths) {
  int need[3];
  for (int i = 0; i < 3; i++) need[i] = dp_font_measure(DP_FONT_13_5, labels[i]) + 2 * SEG_PAD + (i > 0 ? 2 : 0);
  int fixed[3] = { 0, 0, 0 };
  for (int round = 0; round < 3; round++) {
    int left = w, n = 0;
    for (int i = 0; i < 3; i++) {
      if (fixed[i]) left -= need[i];
      else n++;
    }
    if (!n) break;
    int grew = 0;
    for (int i = 0; i < 3; i++) {
      if (!fixed[i] && need[i] * n > left) {
        fixed[i] = 1;
        grew = 1;
      }
    }
    if (grew) continue;
    int k = 0;
    for (int i = 0; i < 3; i++) {
      if (fixed[i]) {
        widths[i] = need[i];
      } else {
        widths[i] = ((k + 1) * left) / n - (k * left) / n;
        k++;
      }
    }
    return;
  }
  for (int i = 0; i < 3; i++) widths[i] = need[i];
}

/* Where a row's control is, in the page before it moves: its box, without its frame or margin. */
typedef struct row_control {
  int x, y, w, h;
  int widths[3];
  /* the logo's row: its mark and its two choices */
  int mark_x, mark_y;
  int pose_x, pose_y, col_x, col_y;
  int pose_widths[3], col_widths[3];
} row_control;

static void row_control_of(const settings_layout *lay, int box, const row_text *t, row_control *c) {
  memset(c, 0, sizeof *c);
  const set_box *sb = &lay->box[box];
  int kind = box_kind(box);
  int row_top = sb->y + sb->sec_h;
  int mid = row_top + lay->row_pad + sb->content_h / 2;
  switch (kind) {
    case KIND_SWITCH:
      /* .card-settings .switch: its right edge 2px past the row's, so its frame ends where a choice's does */
      c->w = SWITCH_W;
      c->h = SWITCH_H;
      c->x = lay->content_r + 2 - SWITCH_W;
      c->y = mid - SWITCH_H / 2;
      break;
    case KIND_SEG:
    case KIND_STEP:
      c->w = seg_width(t->labels, t->count, c->widths, kind == KIND_STEP ? 1 : -1);
      /* on a narrow screen the choices give up some of their 12px each side, down to 6, before the name would be
         cut: the name stays whole and 18px from them */
      if (t->label && t->count > 0) {
        int over = dp_font_measure(DP_FONT_15, t->label) + 18 + c->w + 2 - (lay->content_r - lay->content_x);
        if (over > 0) {
          int each = (over + t->count - 1) / t->count;
          if (each > 2 * (SEG_PAD - 6)) each = 2 * (SEG_PAD - 6);
          c->w = 0;
          for (int i = 0; i < t->count; i++) {
            c->widths[i] -= each;
            c->w += c->widths[i];
          }
        }
      }
      c->h = SEG_H;
      c->x = lay->content_r - 2 - c->w;
      c->y = mid - SEG_H / 2;
      break;
    case KIND_BTN:
    case KIND_BTN_ALT:
      c->w = btn_width(t->labels[0] ? t->labels[0] : "");
      c->h = BTN_H;
      c->x = lay->content_r - 2 - c->w;
      c->y = mid - BTN_H / 2;
      break;
    case KIND_LOGO: {
      int inner_l = lay->content_x, inner_r = lay->content_r;
      int y = row_top + lay->row_pad + LABEL_LINE + 14;
      c->mark_x = inner_l + (inner_r - inner_l - MARK_SZ) / 2;
      c->mark_y = y + lay->mark_margin;
      y += MARK_SZ + 2 * lay->mark_margin + 14;
      int pw = PICK_W;
      if (pw > inner_r - inner_l - 4) pw = inner_r - inner_l - 4;
      pick_columns(pw, POSE_LABS, c->pose_widths);
      pick_columns(pw, COL_LABS, c->col_widths);
      if (lay->picks_stacked) {
        c->pose_x = c->col_x = inner_l + (inner_r - inner_l - pw) / 2;
        c->pose_y = y + 2;
        c->col_y = y + SEG_H + 4 + 8 + 2;
      } else {
        int total = 2 * (pw + 4) + 12;
        int left = inner_l + (inner_r - inner_l - total) / 2;
        c->pose_x = left + 2;
        c->col_x = left + pw + 4 + 12 + 2;
        c->pose_y = c->col_y = y + 2;
      }
      c->w = pw;
      c->h = SEG_H;
      break;
    }
  }
}

static void render_flow_card(
  const dp_settings_ui *ui,
  const settings_layout *lay,
  const dp_theme_palette *pal,
  const dp_settings_view *v,
  uint32_t *fb,
  int fw,
  int fh,
  int oy
) {
  int fy = lay->flow_y + oy;
  dp_ui_draw_notched_box(fb, fw, fh, lay->list_x, fy, lay->list_w, lay->flow_h, pal->paper, pal->line, 2);
  int tx = lay->content_x;
  int mw = lay->content_r - lay->content_x;
  int cy = fy + 20;

  if (v->flow_kind == 1) {
    dp_font_draw_clipped(fb, fw, fh, tx, cy, mw, DP_FONT_24, pal->ink, "Waiting for browser sign-in");
    cy += TITLE_LINE + 10;
    dp_font_draw_wrapped(fb, fw, fh, tx, cy, mw, 2, 4, DP_FONT_15, pal->dim,
                         "Approve this app in your browser, then return here.");
    cy += 48;
    if (v->server_url && v->server_url[0]) {
      char srv_line[128];
      snprintf(srv_line, sizeof srv_line, "Server: %.96s", v->server_url);
      dp_font_draw_clipped(fb, fw, fh, tx, cy, mw, DP_FONT_13_5, pal->dim, srv_line);
    }
  } else {
    dp_font_draw_clipped(fb, fw, fh, tx, cy, mw, DP_FONT_24, pal->ink, "Sign in with device code");
    cy += TITLE_LINE + 8;
    if (v->flow_url && v->flow_url[0]) {
      char url_line[160];
      snprintf(url_line, sizeof url_line, "Open: %.110s", v->flow_url);
      dp_font_draw_clipped(fb, fw, fh, tx, cy, mw, DP_FONT_13_5, pal->dim, url_line);
      cy += NOTE_LINE + 8;
    }
    if (v->flow_code && v->flow_code[0]) {
      int bw = 280;
      if (bw > mw) bw = mw;
      int bx = lay->x0 + (lay->cw - bw) / 2;
      int bh = 48;
      dp_ui_draw_notched_box(fb, fw, fh, bx, cy, bw, bh, pal->hover, pal->line, 2);
      int cw = dp_font_measure(DP_FONT_24, v->flow_code);
      int cx = bx + (bw - cw) / 2;
      if (cx < bx + 8) cx = bx + 8;
      dp_font_draw_clipped(fb, fw, fh, cx, cy + (bh - dp_font_line_height(DP_FONT_24)) / 2, bw - 16, DP_FONT_24,
                           pal->ink, v->flow_code);
      cy += bh + 12;
    }
    dp_font_draw_clipped(fb, fw, fh, tx, cy, mw, DP_FONT_13_5, pal->dim,
                         "Checking automatically until you allow or cancel...");
  }

  int hov = (ui->hover_y >= lay->band_y && ui->hover_y < lay->band_y + lay->band_h) &&
            point_in_box(ui->hover_x, ui->hover_y - lay->band_y, lay->cancel_x, lay->cancel_y + oy, lay->cancel_w,
                         lay->cancel_h);
  draw_btn(fb, fw, fh, lay->cancel_x, lay->cancel_y + oy, lay->cancel_w, "Cancel", 0, hov, ui->mouse_down, pal);
}

static void draw_mark_with_morph(
  dp_settings_ui *ui,
  uint32_t *fb,
  int fw,
  int fh,
  int x,
  int y,
  const dp_settings_view *v
) {
  if (ui->mark_morph) {
    dp_mark_morph_draw(ui->mark_morph, fb, fw, fh, x, y, MARK_SZ);
  } else {
    dp_mark_draw(fb, fw, fh, x, y, MARK_SZ, v->logo_pose, v->logo_colour, ui->theme_mode, 0);
  }
}

static void draw_part_title(
  const dp_settings_ui *ui,
  uint32_t *band,
  int W,
  int BH,
  const settings_layout *lay,
  int oy,
  int hx,
  int hy,
  const dp_theme_palette *pal
) {
  dp_font_draw(band, W, BH, lay->x0, text_y(lay->title_y + oy, TITLE_LINE, DP_FONT_24), DP_FONT_24, pal->ink,
               "Settings");
  if (lay->tab_shown && ui && !ui->flow_active) {
    int cur_sec = section_of_row(ui->focus);
    for (int s = 0; s < SETTINGS_SEC_COUNT; s++) {
      int tx = lay->tab_x[s];
      int ty = lay->tab_y + oy;
      int tw = lay->tab_w[s];
      int th = lay->tab_h;
      int active = (s == cur_sec);
      int hov = point_in_box(hx, hy, tx, lay->tab_y, tw, th);
      int pdy = (hov && ui->mouse_down) ? 1 : 0;
      uint32_t bg = active ? pal->sky : (hov ? pal->hover : pal->paper);
      uint32_t bd = active ? pal->sky : (hov ? pal->blue : pal->line);
      uint32_t fg = active ? DP_TOK_ON_SKY : (hov ? pal->ink : pal->dim);
      dp_ui_draw_notched_box(band, W, BH, tx, ty + pdy, tw, th, bg, bd, 2);
      int lw = dp_font_measure(DP_FONT_12_5, SECTION_NAMES[s]);
      dp_font_draw(band, W, BH, tx + (tw - lw) / 2, text_y(ty + pdy, th, DP_FONT_12_5),
                   DP_FONT_12_5, fg, SECTION_NAMES[s]);
    }
  }
}

static void draw_part_box(
  dp_settings_ui *ui,
  uint32_t *band,
  int W,
  int BH,
  const settings_layout *lay,
  const dp_settings_view *v,
  int oy,
  int hx,
  int hy,
  const dp_theme_palette *pal
) {
  uint32_t focus_col = pal->blue;
  int show_focus_ring = ui->keyed;

  if (ui->flow_active) {
    render_flow_card(ui, lay, pal, v, band, W, BH, oy);
    return;
  }

  /* .set-list: one box, a line between its rows */
  dp_ui_draw_notched_box(band, W, BH, lay->list_x, lay->list_y + oy, lay->list_w, lay->list_h, pal->paper, pal->line, 2);
  for (int b = 0; b < BOX_COUNT; b++) {
    const set_box *sb = &lay->box[b];
    if (!sb->h || sb->y + sb->h + oy < 0 || sb->y + oy > BH) continue;
    if (b > 0) dp_ui_fill_rect(band, W, BH, lay->list_x, sb->y - 2 + oy, lay->list_w, 2, pal->line);
    int kind = box_kind(b);
    row_text t;
    row_text_of(ui, v, b, &t);
    row_control c;
    row_control_of(lay, b, &t, &c);
    int focus_here = box_of(ui->focus) == b;
    int row_top = sb->y + sb->sec_h;
    int row_h_body = sb->h - sb->sec_h;

    /* Inline visual section header at the top of Audio & Display and Controls & Touch */
    if (sb->sec_h > 0) {
      const char *shdr = box_section_header(b);
      if (shdr) {
        dp_font_draw(band, W, BH, lay->content_x, text_y(sb->y + 4 + oy, sb->sec_h - 4, DP_FONT_12_5),
                     DP_FONT_12_5, pal->blue, shdr);
      }
    }

    if (kind == KIND_LOGO) {
      dp_font_draw(band, W, BH, lay->content_x, text_y(row_top + lay->row_pad + oy, LABEL_LINE, DP_FONT_15), DP_FONT_15,
                   pal->ink, t.label);
      draw_mark_with_morph(ui, band, W, BH, c.mark_x, c.mark_y + oy, v);
      int pi = (v->logo_pose == DP_LOGO_POSE_JUMP) ? 1 : ((v->logo_pose == DP_LOGO_POSE_SLEEP) ? 2 : 0);
      int ci = (v->logo_colour == DP_LOGO_COLOUR_SOFT) ? 1 : ((v->logo_colour == DP_LOGO_COLOUR_LAGOON) ? 2 : 0);
      int phit = seg_hit(hx, hy, c.pose_x, c.pose_y, c.pose_widths, 3);
      int chit = seg_hit(hx, hy, c.col_x, c.col_y, c.col_widths, 3);
      int pw_sum = c.pose_widths[0] + c.pose_widths[1] + c.pose_widths[2];
      int cw_sum = c.col_widths[0] + c.col_widths[1] + c.col_widths[2];
      dp_ui_draw_seg_ex(band, W, BH, c.pose_x - 2, c.pose_y + oy - 2, pw_sum + 4, SEG_H + 4,
                        POSE_LABS, c.pose_widths, 3, pi, phit,
                        (show_focus_ring && ui->focus == ROW_LOGO_POSE) ? pi : -1,
                        (phit >= 0 && ui->mouse_down) ? phit : -1, -1, DP_FONT_13_5, pal);
      dp_ui_draw_seg_ex(band, W, BH, c.col_x - 2, c.col_y + oy - 2, cw_sum + 4, SEG_H + 4,
                        COL_LABS, c.col_widths, 3, ci, chit,
                        (show_focus_ring && ui->focus == ROW_LOGO_COLOUR) ? ci : -1,
                        (chit >= 0 && ui->mouse_down) ? chit : -1, -1, DP_FONT_13_5, pal);
      continue;
    }

    int row_over = point_in_box(hx, hy, lay->list_x, row_top, lay->list_w, row_h_body);
    if (kind == KIND_SWITCH && row_over) {
      dp_ui_fill_rect(band, W, BH, lay->list_x, row_top + oy, lay->list_w, row_h_body, pal->hover);
    }

    /* the name, and under it what changes, in the middle of the row's height */
    int text_h = LABEL_LINE + (t.desc[0] ? DESC_GAP + DESC_LINE : 0);
    int ty = row_top + lay->row_pad + (sb->content_h - text_h) / 2 + oy;
    int name_w = c.x - 18 - lay->content_x;
    dp_font_draw_clipped(band, W, BH, lay->content_x, text_y(ty, LABEL_LINE, DP_FONT_15), name_w, DP_FONT_15, pal->ink,
                         t.label);
    if (t.desc[0]) {
      dp_font_draw_clipped(band, W, BH, lay->content_x, text_y(ty + LABEL_LINE + DESC_GAP, DESC_LINE, DP_FONT_13_5),
                           name_w, DP_FONT_13_5, pal->dim, t.desc);
    }

    int over = (kind == KIND_SWITCH || kind == KIND_BTN || kind == KIND_BTN_ALT)
      ? row_over
      : point_in_box(hx, hy, c.x, c.y, c.w, c.h);
    if (kind == KIND_SWITCH) {
      int pdy = (over && ui->mouse_down) ? 2 : 0;
      uint32_t wid = 0x53455400u | (uint32_t)focus_of_box(b);
      /* .switch-track sits in the button's 2px and 6px of padding; stable wid prevents scroll ghosting */
      dp_ui_draw_switch_ex(band, W, BH, c.x + 2, c.y + oy + 6 + pdy, t.on, over, 0, wid, pal);
      if (show_focus_ring && focus_here) {
        dp_ui_draw_outline(band, W, BH, c.x, c.y + oy + pdy, c.w, c.h,
                           DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, focus_col);
      }
    } else if (kind == KIND_SEG) {
      int hit = seg_hit(hx, hy, c.x, c.y, c.widths, t.count);
      dp_ui_draw_seg_ex(band, W, BH, c.x - 2, c.y + oy - 2, c.w + 4, SEG_H + 4,
                        t.labels, c.widths, t.count, t.active, hit,
                        (show_focus_ring && focus_here) ? t.active : -1,
                        (hit >= 0 && ui->mouse_down) ? hit : -1, -1, DP_FONT_13_5, pal);
    } else if (kind == KIND_STEP) {
      int row = focus_of_box(b);
      int at_min = 0, at_max = 0;
      if (row == ROW_VOLUME) {
        float vol = isfinite(v->volume) ? v->volume : 1.0f;
        int vp = (int)(vol * 100.0f + 0.5f);
        at_min = (vp <= 0);
        at_max = (vp >= 200);
      } else if (row == ROW_TOUCH_OPACITY) {
        int op = v->touch_opacity;
        if (op < 20) op = 60;
        if (op > 100) op = 100;
        at_min = (op <= 20);
        at_max = (op >= 100);
      }
      int hit = seg_hit(hx, hy, c.x, c.y, c.widths, 3);
      int eff_hov = (hit == 0 && !at_min) ? 0 : ((hit == 2 && !at_max) ? 2 : -1);
      int eff_prs = (eff_hov >= 0 && ui->mouse_down) ? eff_hov : -1;
      const char *step_labs[3] = { at_min ? "" : "-", t.value, at_max ? "" : "+" };
      dp_ui_draw_seg_ex(band, W, BH, c.x - 2, c.y + oy - 2, c.w + 4, SEG_H + 4,
                        step_labs, c.widths, 3, -1, eff_hov, -1, eff_prs, 1, DP_FONT_13_5, pal);
      if (at_min) {
        int mw = dp_font_measure(DP_FONT_13_5, "-");
        dp_font_draw(band, W, BH, c.x + (c.widths[0] - mw + 1) / 2,
                     c.y + oy + dp_font_line_top(DP_FONT_13_5, SEG_H), DP_FONT_13_5, pal->faint, "-");
      }
      if (at_max) {
        int sx2 = c.x + c.widths[0] + c.widths[1] + 2;
        int sw2 = c.widths[2] - 2;
        int pw = dp_font_measure(DP_FONT_13_5, "+");
        dp_font_draw(band, W, BH, sx2 + (sw2 - pw + 1) / 2,
                     c.y + oy + dp_font_line_top(DP_FONT_13_5, SEG_H), DP_FONT_13_5, pal->faint, "+");
      }
      if (show_focus_ring && focus_here) {
        dp_ui_draw_outline(band, W, BH, c.x, c.y + oy, c.w, SEG_H,
                           DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, focus_col);
      }
    } else {
      int pdy = (over && ui->mouse_down) ? 2 : 0;
      draw_btn(band, W, BH, c.x, c.y + oy, c.w, t.labels[0] ? t.labels[0] : "", kind == KIND_BTN_ALT, over,
               ui->mouse_down, pal);
      if (show_focus_ring && focus_here) {
        dp_ui_draw_outline(band, W, BH, c.x, c.y + oy + pdy, c.w, BTN_H,
                           DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, focus_col);
      }
    }
  }
}

static int settings_has_choices(const dp_settings_ui *ui, const dp_settings_view *v) {
  if (!ui || !v) return 0;
  if (ui->theme_pref != DP_THEME_SYSTEM) return 1;
  if (v->menu_sounds != 0) return 1;
  if (v->motion != DP_MOTION_FULL) return 1;
  if (v->early_dreamports != 0) return 1;
  if (v->transition != DP_TRANSITION_PIXELS) return 1;
  if (v->logo_pose != DP_LOGO_POSE_LEAP) return 1;
  if (v->logo_colour != DP_LOGO_COLOUR_DEEP) return 1;
  if (v->touch_opacity > 0 && v->touch_opacity != 60) return 1;
  return 0;
}

static int settings_forget_visible(const dp_settings_ui *ui);

/* whether focus stops at a row: Forget my choices only shows with something to forget, and Full screen only where
   there's a window to put in it */
static int row_shown(const dp_settings_ui *ui, int row) {
  if (row == ROW_FORGET) return settings_forget_visible(ui);
  return row != ROW_FULLSCREEN || !ui->no_fullscreen;
}

static int settings_undo_active(const dp_settings_ui *ui) {
  return ui && ui->undo_available && ui->view_synced && !ui->has_choices;
}

static int settings_forget_visible(const dp_settings_ui *ui) {
  return !ui || !ui->view_synced || ui->has_choices || ui->undo_available;
}

static void draw_part_note(
  const dp_settings_ui *ui,
  uint32_t *band,
  int W,
  int BH,
  const settings_layout *lay,
  const dp_settings_view *v,
  int oy,
  int hx,
  int hy,
  const dp_theme_palette *pal
) {
  if (ui->flow_active) return;
  (void)v;
  dp_font_draw_wrapped(band, W, BH, lay->x0 + 2, text_y(lay->note_y + oy, NOTE_LINE, DP_FONT_13_5), lay->cw - 4, 0,
                       note_gap(), DP_FONT_13_5,
                       ui->note[0] ? (ui->note_is_error ? pal->err : pal->ok) : pal->dim, note_words(ui));

  if (ui->confirm_forget) {
    dp_ui_draw_notched_box(band, W, BH, lay->list_x, lay->links_y + oy, lay->list_w, lay->cf_h,
                           pal->paper, pal->err, 2);
    const char *cprompt = "Forget remembered choices?";
    int stacked = (lay->cf_cancel_y > lay->links_y + lay->row_pad + LABEL_LINE);
    int pty = stacked ? (lay->links_y + lay->row_pad) : (lay->links_y + (lay->cf_h - LABEL_LINE) / 2);
    int pmax = stacked ? (lay->list_w - 32) : (lay->cf_cancel_x - (lay->list_x + 16) - 12);
    if (pmax < 60) pmax = 60;
    dp_font_draw_clipped(band, W, BH, lay->list_x + 16, text_y(pty + oy, LABEL_LINE, DP_FONT_15),
                         pmax, DP_FONT_15, pal->ink, cprompt);

    int chov = point_in_box(hx, hy, lay->cf_cancel_x, lay->cf_cancel_y, lay->cf_cancel_w, lay->cf_cancel_h);
    int cdy = (chov && ui->mouse_down) ? 2 : 0;
    dp_ui_draw_notched_box(band, W, BH, lay->cf_cancel_x, lay->cf_cancel_y + oy + cdy, lay->cf_cancel_w, lay->cf_cancel_h,
                           chov ? pal->hover : pal->paper, chov ? pal->sky : pal->line, 2);
    if (ui->keyed && ui->confirm_forget_choice == 0) {
      dp_ui_draw_outline(band, W, BH, lay->cf_cancel_x, lay->cf_cancel_y + oy + cdy, lay->cf_cancel_w, lay->cf_cancel_h,
                         DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
    }
    int clw = dp_font_measure(DP_FONT_15, "Cancel");
    dp_font_draw(band, W, BH, lay->cf_cancel_x + (lay->cf_cancel_w - clw) / 2,
                 text_y(lay->cf_cancel_y + oy + cdy, lay->cf_cancel_h, DP_FONT_15), DP_FONT_15, pal->ink, "Cancel");

    int ohov = point_in_box(hx, hy, lay->cf_ok_x, lay->cf_ok_y, lay->cf_ok_w, lay->cf_ok_h);
    int ody = (ohov && ui->mouse_down) ? 2 : 0;
    uint32_t obg = ohov ? settings_err_hover(pal->err, ui->theme_mode) : pal->err;
    uint32_t ofg = (ui->theme_mode == DP_THEME_MODE_DARK) ? DP_TOK_ON_SKY : 0xFFFFFFFFu;
    dp_ui_draw_notched_box(band, W, BH, lay->cf_ok_x, lay->cf_ok_y + oy + ody, lay->cf_ok_w, lay->cf_ok_h, obg, obg, 2);
    if (ui->keyed && ui->confirm_forget_choice == 1) {
      dp_ui_draw_outline(band, W, BH, lay->cf_ok_x, lay->cf_ok_y + oy + ody, lay->cf_ok_w, lay->cf_ok_h,
                         DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
    }
    int olw = dp_font_measure(DP_FONT_15, "Forget");
    dp_font_draw(band, W, BH, lay->cf_ok_x + (lay->cf_ok_w - olw) / 2,
                 text_y(lay->cf_ok_y + oy + ody, lay->cf_ok_h, DP_FONT_15), DP_FONT_15, ofg, "Forget");
    return;
  }

  int undo_mode = settings_undo_active(ui);
  const char *forget = undo_mode ? "Undo" : "Forget my choices";
  const char *sep = " \xC2\xB7 ";
  const char *priv = "Your privacy";
  int show_forget = settings_forget_visible(ui);
  int fw_ = dp_font_measure(DP_FONT_13_5, forget);
  int sw_ = dp_font_measure(DP_FONT_13_5, sep);
  int pw_ = dp_font_measure(DP_FONT_13_5, priv);
  int text_box_y = lay->links_y + (LINK_HIT_H - NOTE_LINE) / 2;
  int fy = text_y(text_box_y + oy, NOTE_LINE, DP_FONT_13_5);
  int fx = lay->x0 + 2;
  int px = show_forget ? (fx + fw_ + sw_) : fx;
  int fhov = show_forget && point_in_box(hx, hy, fx - 6, lay->links_y, fw_ + 12, LINK_HIT_H);
  int phov = point_in_box(hx, hy, px - 6, lay->links_y, pw_ + 12, LINK_HIT_H);
  if (show_forget) {
    int fdy = (fhov && ui->mouse_down) ? 1 : 0;
    if (fhov) {
      dp_ui_fill_rect(band, W, BH, fx - 6, lay->links_y + oy + 4, fw_ + 12, LINK_HIT_H - 8, pal->hover);
    }
    dp_font_draw(band, W, BH, fx, fy + fdy, DP_FONT_13_5, fhov ? pal->ink : pal->blue, forget);
    /* .linkish: underlined 3px under the words */
    dp_ui_fill_rect(band, W, BH, fx, fy + fdy + dp_font_line_height(DP_FONT_13_5) + 1, fw_, fhov ? 2 : 1, pal->blue);
    dp_font_draw(band, W, BH, fx + fw_, fy, DP_FONT_13_5, pal->dim, sep);
  }
  {
    int pdy = (phov && ui->mouse_down) ? 1 : 0;
    if (phov) {
      dp_ui_fill_rect(band, W, BH, px - 6, lay->links_y + oy + 4, pw_ + 12, LINK_HIT_H - 8, pal->hover);
    }
    dp_font_draw(band, W, BH, px, fy + pdy, DP_FONT_13_5, phov ? pal->ink : pal->blue, priv);
    dp_ui_fill_rect(band, W, BH, px, fy + pdy + dp_font_line_height(DP_FONT_13_5) + 1, pw_, phov ? 2 : 1, pal->blue);
  }
  if (ui->keyed && show_forget && ui->focus == ROW_FORGET) {
    dp_ui_draw_outline(band, W, BH, fx - 4, lay->links_y + oy + 4, fw_ + 8, LINK_HIT_H - 8,
                       DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
  } else if (ui->keyed && ui->focus == ROW_PRIVACY) {
    dp_ui_draw_outline(band, W, BH, px - 4, lay->links_y + oy + 4, pw_ + 8, LINK_HIT_H - 8,
                       DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
  }
}

static void draw_part_back(
  const dp_settings_ui *ui,
  uint32_t *fb,
  int W,
  int H,
  const settings_layout *lay,
  const dp_theme_palette *pal
) {
  if (ui->flow_active) return;
  int back_hov = point_in_box(ui->hover_x, ui->hover_y, lay->back_x, lay->corner_y, lay->back_w, lay->corner_h);
  int bdy = (back_hov && ui->mouse_down) ? 2 : 0;
  dp_ui_draw_corner_for(fb, W, H, lay->back_x, lay->corner_y + bdy, lay->back_w, lay->corner_h,
                        DP_HINT_BACK, ui->input_mode, DP_ICON_BACK, pal->ink, back_hov, pal->line, pal);
  if (ui->keyed && ui->focus == ROW_BACK) {
    dp_ui_draw_outline(fb, W, H, lay->back_x + 2, lay->corner_y + bdy + 2, lay->back_w - 4, lay->corner_h - 4, 4, 2, pal->blue);
  }
}

static uint32_t *ensure_layer_buf(dp_settings_ui *ui, int need) {
  if (need <= 0) return NULL;
  if (!ui->layer_pixels || ui->layer_cap < need) {
    free(ui->layer_pixels);
    ui->layer_pixels = (uint32_t *)calloc((size_t)need, sizeof(uint32_t));
    if (!ui->layer_pixels) {
      ui->layer_cap = 0;
      return NULL;
    }
    ui->layer_cap = need;
  }
  return ui->layer_pixels;
}

void dp_settings_ui_render(
  dp_settings_ui *ui,
  const dp_settings_view *view,
  dp_frame *out_frame
) {
  if (!ui) return;
  int W = 0, H = 0;
  uint32_t *fb = settings_fb(ui, &W, &H);
  const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);
  dp_ui_draw_page_bg(fb, W, H, pal, ui->theme_mode, (ui->vp_w > 0 && ui->vp_h > 0) ? &ui->bg_cache : NULL);

  dp_settings_view def_view;
  memset(&def_view, 0, sizeof def_view);
  def_view.volume = 1.0f;
  def_view.touch_opacity = 60;
  const dp_settings_view *v = view ? view : &def_view;
  ui->flow_active = (v->flow_kind != 0) ? 1 : 0;
  ui->last_pad = v->pad_connected ? 1 : 0;
  ui->input_mode = v->input_mode;

  /* Track logo pose/colour/theme changes for shape morph (760 ms) and colour flow (500 ms) */
  if (!ui->mark_morph) {
    ui->mark_morph = dp_mark_morph_create(v->logo_pose, v->logo_colour, ui->theme_mode);
  } else {
    dp_mark_morph_set(ui->mark_morph, v->logo_pose, v->logo_colour, ui->theme_mode, v->motion);
  }
  if (ui->view_synced && v->motion != DP_MOTION_CALM) {
    int sw_changed = ((v->menu_sounds ? 1 : 0) != ui->last_menu_sounds) ||
                     ((v->early_dreamports ? 1 : 0) != ui->last_early) ||
                     ((v->muted ? 1 : 0) != ui->last_muted) ||
                     ((v->fullscreen ? 1 : 0) != ui->last_fullscreen) ||
                     ((v->integer_scale ? 1 : 0) != ui->last_scale);
    if (sw_changed) ui->switch_anim_ms = (uint32_t)DP_TOK_MS_SWITCH_KNOB + 20u;
  }
  ui->last_motion = v->motion;
  ui->last_transition = v->transition;
  ui->last_pose = v->logo_pose;
  ui->last_colour = v->logo_colour;
  ui->last_menu_sounds = v->menu_sounds ? 1 : 0;
  ui->last_early = v->early_dreamports ? 1 : 0;
  ui->last_muted = v->muted ? 1 : 0;
  ui->last_fullscreen = v->fullscreen ? 1 : 0;
  ui->last_scale = v->integer_scale ? 1 : 0;
  {
    float vol = isfinite(v->volume) ? v->volume : 1.0f;
    if (vol < 0.0f) vol = 0.0f;
    if (vol > 2.0f) vol = 2.0f;
    ui->last_vol_pct = (int)(vol * 100.0f + 0.5f);
  }
  {
    int op = v->touch_opacity;
    if (op < 20) op = 60;
    if (op > 100) op = 100;
    ui->last_touch_opacity = op;
  }
  ui->has_choices = settings_has_choices(ui, v);
  if (ui->has_choices) ui->undo_available = 0;
  ui->view_synced = 1;
  format_memory_note(ui, v, ui->note_shown, sizeof ui->note_shown);
  if (!settings_forget_visible(ui) && ui->focus == ROW_FORGET) ui->focus = ROW_PRIVACY;

  settings_layout lay;
  compute_layout(ui, &lay);
  if (ui->flow_active) {
    ui->scroll_px = 0;
    ui->scroll_vis = 0.0;
    ui->last_scroll_target = 0;
  }
  clamp_scroll(ui, &lay);

  /* Blend menu underlay during open/close transitions (.labels fade + .row drop) */
  if (ui->view_phase != 0 && ui->underlay_pixels && ui->underlay_w == W && ui->underlay_h == H) {
    double u_alpha = 0.0;
    int u_drop = 0;
    if (ui->view_phase == 1) {
      uint32_t dur = (ui->anim_motion == DP_MOTION_CALM) ? VIEW_OPEN_CALM_MS : VIEW_UNDERLAY_OUT_MS;
      if (ui->view_ms < dur) {
        double t = ease_out((double)ui->view_ms / (double)dur);
        u_alpha = 1.0 - t;
        if (ui->anim_motion != DP_MOTION_CALM) u_drop = (int)((double)lay.band_h * 0.04 * t + 0.5);
      }
    } else if (ui->view_phase == 2) {
      uint32_t start = (ui->anim_motion == DP_MOTION_CALM) ? VIEW_CLOSE_CALM_BACK_MS : VIEW_CLOSE_ROW_BACK_MS;
      uint32_t end = (ui->anim_motion == DP_MOTION_CALM) ? VIEW_CLOSE_CALM_MS : VIEW_CLOSE_TOTAL_MS;
      if (ui->view_ms > start && end > start) {
        double t = (double)(ui->view_ms - start) / (double)(end - start);
        if (t > 1.0) t = 1.0;
        u_alpha = ease_out(t);
        if (ui->anim_motion != DP_MOTION_CALM) u_drop = (int)((double)lay.band_h * 0.04 * (1.0 - u_alpha) + 0.5);
      }
    } else if (ui->view_phase == 3) {
      u_alpha = 1.0;
    }
    int ua = (int)(u_alpha * 255.0 + 0.5);
    /* the labels behind the menu go over 0.3 s and come back once the menu does, as the site's .labels do, in
       place while the row drops */
    const uint32_t *bare = ui->bare_pixels;
    double labels = ui->view_phase == 1 ? dp_ui_labels_open_level(ui->view_ms)
      : dp_ui_labels_close_level(ui->view_ms, ui->anim_motion, ui->labels_from);
    int la = bare ? (int)(labels * 255.0 + 0.5) : 0;
    if (ua > 0 || la > 0) {
      for (int y = 0; y < H; y++) {
        uint32_t *drow = fb + (size_t)y * (size_t)W;
        int src_y = y;
        int menu_row = 1;
        if (u_drop != 0 && y >= lay.band_y && y < lay.band_y + lay.band_h) {
          src_y = y - u_drop;
          if (src_y < lay.band_y) menu_row = 0;
        }
        if (ua > 0 && menu_row) {
          const uint32_t *urow = (bare ? bare : ui->underlay_pixels) + (size_t)src_y * (size_t)W;
          for (int x = 0; x < W; x++) drow[x] = blend_rgba(drow[x], urow[x], ua);
        }
        if (la > 0) {
          const uint32_t *frow = ui->underlay_pixels + (size_t)y * (size_t)W;
          const uint32_t *brow = bare + (size_t)y * (size_t)W;
          for (int x = 0; x < W; x++) {
            if (frow[x] != brow[x]) drow[x] = blend_rgba(drow[x], frow[x], la);
          }
        }
      }
    }
  }

  /* the page, drawn in its room between the bars, so what moves past them is cut where they start */
  uint32_t *band = fb + (size_t)lay.band_y * (size_t)W;
  int BH = lay.band_h;
  if (lay.band_y + BH > H) BH = H - lay.band_y;
  int vis_scroll = current_vis_scroll(ui, &lay);
  int oy = -vis_scroll;
  int hx = ui->hover_x;
  int hy = (ui->hover_y >= lay.band_y && ui->hover_y < lay.band_y + BH) ? ui->hover_y - lay.band_y - oy : -100000;

  if (ui->view_phase == 0) {
    int fade_top = (ui->vp_w > 0 && ui->vp_h > 0 && vis_scroll > 0) ? DP_TOK_FADE_TROPHIES_TOP_PX : 0;
    int fade_bot = (ui->vp_w > 0 && ui->vp_h > 0 && lay.max_scroll > 0 && vis_scroll < lay.max_scroll)
      ? DP_TOK_FADE_TROPHIES_BOT_PX : 0;
    if (fade_top > 0 || fade_bot > 0) {
      dp_ui_fade_capture(&ui->fade_buf, fb, W, H, lay.x0 - 4, lay.band_y, lay.cw + 8, BH, fade_top, fade_bot);
    }
    draw_part_title(ui, band, W, BH, &lay, oy, hx, hy, pal);
    draw_part_box(ui, band, W, BH, &lay, v, oy, hx, hy, pal);
    draw_part_note(ui, band, W, BH, &lay, v, oy, hx, hy, pal);
    if (v->drag_hover) {
      int dy = lay.title_y + TITLE_LINE + 1 + oy;
      dp_ui_draw_notched_box(band, W, BH, lay.x0 + 2, dy, lay.cw - 4, 18, pal->hover, pal->blue, 2);
      dp_font_draw_clipped(band, W, BH, lay.x0 + 10, dy + (18 - dp_font_line_height(DP_FONT_11_5)) / 2, lay.cw - 20,
                           DP_FONT_11_5, pal->ink, "Drop .dpprofile file to import saves, settings, controls, and trophies");
    }
    if (fade_top > 0 || fade_bot > 0) {
      dp_ui_fade_apply(&ui->fade_buf, fb, W, H, lay.x0 - 4, lay.band_y, lay.cw + 8, BH, fade_top, fade_bot);
    }
    draw_part_back(ui, fb, W, H, &lay, pal);
  } else if (ui->view_phase == 1 || ui->view_phase == 2) {
    int dy = 0;
    double alpha = 0.0;
    uint32_t *layer = ensure_layer_buf(ui, W * H);
    if (layer) {
      part_anim_pose(ui, W, H, 0, &dy, &alpha);
      if (alpha > 0.004) {
        int rx = lay.x0 - 6, ry = lay.title_y + oy - 6, rw = lay.cw + 12, rh = TITLE_LINE + 14;
        clear_layer_rect(layer, W, BH, rx, ry, rw, rh);
        draw_part_title(ui, layer, W, BH, &lay, oy, hx, hy, pal);
        composite_layer_rect(band, W, BH, layer, W, BH, rx, ry, rw, rh, dy, alpha);
        clear_layer_rect(layer, W, BH, rx, ry, rw, rh);
      }

      part_anim_pose(ui, W, H, 1, &dy, &alpha);
      if (alpha > 0.004) {
        int bh_part = ui->flow_active ? lay.flow_h : lay.list_h;
        int rx = lay.list_x - 10, ry = lay.list_y + oy - 10, rw = lay.list_w + 20, rh = bh_part + 20;
        clear_layer_rect(layer, W, BH, rx, ry, rw, rh);
        draw_part_box(ui, layer, W, BH, &lay, v, oy, hx, hy, pal);
        composite_layer_rect(band, W, BH, layer, W, BH, rx, ry, rw, rh, dy, alpha);
        clear_layer_rect(layer, W, BH, rx, ry, rw, rh);
      }

      part_anim_pose(ui, W, H, 2, &dy, &alpha);
      if (alpha > 0.004) {
        int foot_h = ui->confirm_forget ? lay.cf_h : LINK_HIT_H;
        int rx = lay.x0 - 10, ry = lay.note_y + oy - 10, rw = lay.cw + 20;
        int rh = (lay.links_y + foot_h - lay.note_y) + 20;
        clear_layer_rect(layer, W, BH, rx, ry, rw, rh);
        draw_part_note(ui, layer, W, BH, &lay, v, oy, hx, hy, pal);
        composite_layer_rect(band, W, BH, layer, W, BH, rx, ry, rw, rh, dy, alpha);
        clear_layer_rect(layer, W, BH, rx, ry, rw, rh);
      }

      part_anim_pose(ui, W, H, 3, &dy, &alpha);
      if (alpha > 0.004) {
        int rx = lay.back_x - 10, ry = lay.corner_y - 10, rw = lay.back_w + 20, rh = lay.corner_h + 20;
        clear_layer_rect(layer, W, H, rx, ry, rw, rh);
        draw_part_back(ui, layer, W, H, &lay, pal);
        composite_layer_rect(fb, W, H, layer, W, H, rx, ry, rw, rh, dy, alpha);
        clear_layer_rect(layer, W, H, rx, ry, rw, rh);
      }
    }
  }

  /* the top bar's corners: the logo, and the sound's button (stay fixed across transitions) */
  dp_mark_draw(fb, W, H, DP_TOK_BAR_MARK_X, (lay.top_h - DP_TOK_BAR_MARK_PX) / 2, DP_TOK_BAR_MARK_PX, v->logo_pose, v->logo_colour, ui->theme_mode, 1);
  dp_ui_status_box st = lay.status;
  int st_hov = point_in_box(ui->hover_x, ui->hover_y, st.x, st.y, st.w, st.h);
  if (st_hov && ui->mouse_down) st.y += 2;
  dp_ui_draw_status_for(fb, W, H, &st, lay.top_h, v->menu_sounds, st_hov, ui->input_mode, pal);

  if (out_frame) {
    out_frame->pixels = fb;
    out_frame->width = W;
    out_frame->height = H;
    out_frame->stride_pixels = W;
  }
}

static int action_for_row(int row, int delta) {
  switch (row) {
    case ROW_MENU_SOUNDS: return DP_SETTINGS_ACT_MENU_SOUNDS_TOGGLE;
    case ROW_THEME: return delta < 0 ? DP_SETTINGS_ACT_THEME_PREV : DP_SETTINGS_ACT_THEME;
    case ROW_MOTION: return DP_SETTINGS_ACT_MOTION_TOGGLE;
    case ROW_EARLY: return DP_SETTINGS_ACT_EARLY_TOGGLE;
    case ROW_TRANSITION: return delta < 0 ? DP_SETTINGS_ACT_TRANSITION_PREV : DP_SETTINGS_ACT_TRANSITION_NEXT;
    case ROW_LOGO_POSE: return delta < 0 ? DP_SETTINGS_ACT_POSE_PREV : DP_SETTINGS_ACT_POSE_NEXT;
    case ROW_LOGO_COLOUR: return delta < 0 ? DP_SETTINGS_ACT_COLOUR_PREV : DP_SETTINGS_ACT_COLOUR_NEXT;
    case ROW_FORGET: return DP_SETTINGS_ACT_FORGET_CHOICES;
    case ROW_PRIVACY: return DP_SETTINGS_ACT_PRIVACY;
    case ROW_VOLUME: return delta < 0 ? DP_SETTINGS_ACT_VOLUME_DOWN : DP_SETTINGS_ACT_VOLUME_UP;
    case ROW_MUTE: return DP_SETTINGS_ACT_MUTE_TOGGLE;
    case ROW_FULLSCREEN: return DP_SETTINGS_ACT_FULLSCREEN_TOGGLE;
    case ROW_SCALE: return DP_SETTINGS_ACT_SCALE_TOGGLE;
    case ROW_CONTROLS: return DP_SETTINGS_ACT_CONTROLS;
    case ROW_TOUCH_OPACITY: return delta < 0 ? DP_SETTINGS_ACT_TOUCH_OPACITY_DOWN : DP_SETTINGS_ACT_TOUCH_OPACITY_UP;
    case ROW_BACK: return DP_SETTINGS_ACT_BACK;
    default: return DP_SETTINGS_ACT_NONE;
  }
}

static int row_accepts_lr(int row) {
  return row == ROW_MENU_SOUNDS || row == ROW_THEME || row == ROW_MOTION || row == ROW_EARLY ||
         row == ROW_TRANSITION || row == ROW_LOGO_POSE || row == ROW_LOGO_COLOUR ||
         row == ROW_VOLUME || row == ROW_MUTE || row == ROW_FULLSCREEN || row == ROW_SCALE ||
         row == ROW_TOUCH_OPACITY;
}

static int switch_val_for_row(const dp_settings_ui *ui, int row) {
  if (!ui || !ui->view_synced) return -1;
  switch (row) {
    case ROW_MENU_SOUNDS: return ui->last_menu_sounds;
    case ROW_EARLY: return ui->last_early;
    case ROW_MUTE: return ui->last_muted;
    case ROW_FULLSCREEN: return ui->last_fullscreen;
    case ROW_SCALE: return ui->last_scale;
    default: return -1;
  }
}

static int is_switch_row(int row) {
  return row == ROW_MENU_SOUNDS || row == ROW_EARLY || row == ROW_MUTE ||
         row == ROW_FULLSCREEN || row == ROW_SCALE;
}

/*
 * What the pointer is over: only the actual interactive control (switch, exact radio label,
 * stepper -/+, button, Forget my choices / Undo / Your privacy links, Back corner, or top-right sound button).
 * Clicking an already-picked radio label or bounded stepper end is a no-op.
 */
static int pointer_target(const dp_settings_ui *ui, const settings_layout *lay, int mx, int my,
                          int *out_click, int *out_edge) {
  *out_click = DP_SETTINGS_ACT_NONE;
  *out_edge = 0;
  if (point_in_box(mx, my, lay->back_x, lay->corner_y, lay->back_w, lay->corner_h)) {
    *out_click = DP_SETTINGS_ACT_BACK;
    return ROW_BACK;
  }
  if (point_in_box(mx, my, lay->status.x, lay->status.y, lay->status.w, lay->status.h)) {
    *out_click = DP_SETTINGS_ACT_MENU_SOUNDS_TOGGLE;
    return -1;
  }
  if (my < lay->band_y || my >= lay->band_y + lay->band_h) return -1;
  int vis_scroll = current_vis_scroll(ui, lay);
  int py = my - lay->band_y + vis_scroll;
  int show_forget = settings_forget_visible(ui);
  int undo_mode = settings_undo_active(ui);
  const char *forget_lbl = undo_mode ? "Undo" : "Forget my choices";
  int fw = dp_font_measure(DP_FONT_13_5, forget_lbl);
  int sw = dp_font_measure(DP_FONT_13_5, " \xC2\xB7 ");
  int pw = dp_font_measure(DP_FONT_13_5, "Your privacy");
  int px = show_forget ? (lay->x0 + 2 + fw + sw) : (lay->x0 + 2);
  if (show_forget && point_in_box(mx, py, lay->x0 - 4, lay->links_y, fw + 12, LINK_HIT_H)) {
    *out_click = undo_mode ? DP_SETTINGS_ACT_UNDO_FORGET : DP_SETTINGS_ACT_FORGET_CHOICES;
    return ROW_FORGET;
  }
  if (point_in_box(mx, py, px - 6, lay->links_y, pw + 12, LINK_HIT_H)) {
    *out_click = DP_SETTINGS_ACT_PRIVACY;
    return ROW_PRIVACY;
  }
  dp_settings_view cur;
  memset(&cur, 0, sizeof cur);
  cur.volume = 1.0f;
  cur.touch_opacity = 100;
  cur.motion = ui->last_motion;
  cur.transition = ui->last_transition;
  cur.logo_pose = ui->last_pose;
  cur.logo_colour = ui->last_colour;

  for (int b = 0; b < BOX_COUNT; b++) {
    const set_box *sb = &lay->box[b];
    int row_top = sb->y + sb->sec_h;
    int row_h_body = sb->h - sb->sec_h;
    if (row_h_body <= 0 || !point_in_box(mx, py, lay->list_x, row_top, lay->list_w, row_h_body)) continue;
    int row = focus_of_box(b);
    int kind = box_kind(b);
    row_text t;
    row_text_of(ui, &cur, b, &t);
    row_control c;
    row_control_of(lay, b, &t, &c);

    if (kind == KIND_LOGO) {
      int phit = seg_hit(mx, py, c.pose_x, c.pose_y, c.pose_widths, 3);
      if (phit >= 0) {
        int cur_p = (ui->last_pose == DP_LOGO_POSE_JUMP) ? 1 : ((ui->last_pose == DP_LOGO_POSE_SLEEP) ? 2 : 0);
        if (!ui->view_synced || phit != cur_p) {
          static const int POSE_ACTS[3] = {
            DP_SETTINGS_ACT_POSE_LEAP, DP_SETTINGS_ACT_POSE_JUMP, DP_SETTINGS_ACT_POSE_SLEEP
          };
          *out_click = POSE_ACTS[phit];
        }
        return ROW_LOGO_POSE;
      }
      int chit = seg_hit(mx, py, c.col_x, c.col_y, c.col_widths, 3);
      if (chit >= 0) {
        int cur_c = (ui->last_colour == DP_LOGO_COLOUR_SOFT) ? 1 : ((ui->last_colour == DP_LOGO_COLOUR_LAGOON) ? 2 : 0);
        if (!ui->view_synced || chit != cur_c) {
          static const int COL_ACTS[3] = {
            DP_SETTINGS_ACT_COLOUR_DEEP, DP_SETTINGS_ACT_COLOUR_SOFT, DP_SETTINGS_ACT_COLOUR_LAGOON
          };
          *out_click = COL_ACTS[chit];
        }
        return ROW_LOGO_COLOUR;
      }
      return -1;
    }

    if (kind == KIND_SEG) {
      int hit = seg_hit(mx, py, c.x, c.y, c.widths, t.count);
      if (hit < 0) return -1;
      if (row == ROW_THEME) {
        int cur_t = (ui->theme_pref == DP_THEME_LIGHT) ? 1 : ((ui->theme_pref == DP_THEME_DARK) ? 2 : 0);
        if (hit != cur_t) {
          static const int THEME_ACTS[3] = {
            DP_SETTINGS_ACT_THEME_SYSTEM, DP_SETTINGS_ACT_THEME_LIGHT, DP_SETTINGS_ACT_THEME_DARK
          };
          *out_click = THEME_ACTS[hit];
        }
        return ROW_THEME;
      }
      if (row == ROW_MOTION) {
        int cur_m = (ui->last_motion == DP_MOTION_CALM) ? 1 : 0;
        if (!ui->view_synced || hit != cur_m) {
          *out_click = (hit == 1) ? DP_SETTINGS_ACT_MOTION_CALM : DP_SETTINGS_ACT_MOTION_FULL;
        }
        return ROW_MOTION;
      }
      if (row == ROW_TRANSITION) {
        int cur_tr = (ui->last_transition == DP_TRANSITION_POWER) ? 1 : ((ui->last_transition == DP_TRANSITION_DIVE) ? 2 : 0);
        if (!ui->view_synced || hit != cur_tr) {
          static const int TR_ACTS[3] = {
            DP_SETTINGS_ACT_TRANSITION_PIXELS, DP_SETTINGS_ACT_TRANSITION_POWER, DP_SETTINGS_ACT_TRANSITION_DIVE
          };
          *out_click = TR_ACTS[hit];
        }
        return ROW_TRANSITION;
      }
      return -1;
    }

    if (kind == KIND_STEP) {
      int hit = seg_hit(mx, py, c.x, c.y, c.widths, 3);
      if (hit == 0) {
        if (ui->view_synced &&
            ((row == ROW_VOLUME && ui->last_vol_pct <= 0) ||
             (row == ROW_TOUCH_OPACITY && ui->last_touch_opacity <= 20))) {
          *out_edge = 1;
          return row;
        }
        *out_click = action_for_row(row, -1);
        return row;
      }
      if (hit == 2) {
        if (ui->view_synced &&
            ((row == ROW_VOLUME && ui->last_vol_pct >= 200) ||
             (row == ROW_TOUCH_OPACITY && ui->last_touch_opacity >= 100))) {
          *out_edge = 1;
          return row;
        }
        *out_click = action_for_row(row, 1);
        return row;
      }
      return -1;
    }

    /* Switches and buttons are clickable across their entire row body */
    if (kind == KIND_SWITCH || kind == KIND_BTN || kind == KIND_BTN_ALT) {
      *out_click = action_for_row(row, 1);
      return row;
    }
    if (point_in_box(mx, py, c.x, c.y, c.w, c.h)) {
      *out_click = action_for_row(row, 1);
      return row;
    }
    return -1;
  }
  return -1;
}

int dp_settings_ui_step_input(
  dp_settings_ui *ui,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked
) {
  if (!ui) return DP_SETTINGS_ACT_NONE;
  ui->last_sound = -1;
  if (ui->view_phase == 2 || ui->view_phase == 3) return DP_SETTINGS_ACT_NONE;
  if (mouse_x >= 0 && mouse_y >= 0) {
    ui->hover_x = mouse_x;
    ui->hover_y = mouse_y;
  }
  if (ui_keys) ui->keyed = 1;
  if (mouse_clicked) ui->keyed = 0;

  settings_layout lay;
  compute_layout(ui, &lay);
  sync_scroll_vis(ui, &lay);

  if (ui->flow_active) {
    int cy = lay.band_y + lay.cancel_y - current_vis_scroll(ui, &lay);
    if ((ui_keys & (DP_UI_BACK | DP_UI_ACTIVATE)) ||
        (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.cancel_x, cy, lay.cancel_w, lay.cancel_h))) {
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_SETTINGS_ACT_FLOW_CANCEL;
    }
    return DP_SETTINGS_ACT_NONE;
  }

  /* Inline Forget my choices confirmation bar handling */
  if (ui->confirm_forget) {
    if (ui_keys & DP_UI_BACK) {
      ui->confirm_forget = 0;
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_SETTINGS_ACT_NONE;
    }
    if (ui_keys & DP_UI_THEME) {
      ui->last_sound = DP_UI_SND_TICK;
      return DP_SETTINGS_ACT_THEME;
    }
    if (ui_keys & DP_UI_SOUND) {
      ui->last_sound = DP_UI_SND_TICK;
      return DP_SETTINGS_ACT_MENU_SOUNDS_TOGGLE;
    }
    if (mouse_clicked && mouse_x >= 0 && mouse_y >= 0) {
      if (point_in_box(mouse_x, mouse_y, lay.status.x, lay.status.y, lay.status.w, lay.status.h)) {
        ui->last_sound = DP_UI_SND_TICK;
        return DP_SETTINGS_ACT_MENU_SOUNDS_TOGGLE;
      }
      if (point_in_box(mouse_x, mouse_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h)) {
        ui->confirm_forget = 0;
        ui->last_sound = DP_UI_SND_CLOSE;
        return DP_SETTINGS_ACT_BACK;
      }
      if (mouse_y >= lay.band_y && mouse_y < lay.band_y + lay.band_h) {
        int py = mouse_y - lay.band_y + current_vis_scroll(ui, &lay);
        if (point_in_box(mouse_x, py, lay.cf_ok_x, lay.cf_ok_y, lay.cf_ok_w, lay.cf_ok_h)) {
          ui->confirm_forget = 0;
          ui->last_sound = DP_UI_SND_TICK;
          return DP_SETTINGS_ACT_FORGET_CHOICES;
        }
        if (point_in_box(mouse_x, py, lay.cf_cancel_x, lay.cf_cancel_y, lay.cf_cancel_w, lay.cf_cancel_h)) {
          ui->confirm_forget = 0;
          ui->last_sound = DP_UI_SND_CLOSE;
          return DP_SETTINGS_ACT_NONE;
        }
      }
      ui->confirm_forget = 0;
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_SETTINGS_ACT_NONE;
    }
    if (ui_keys & DP_UI_LEFT) {
      if (ui->confirm_forget_choice != 0) {
        ui->confirm_forget_choice = 0;
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_SETTINGS_ACT_NONE;
    }
    if (ui_keys & DP_UI_RIGHT) {
      if (ui->confirm_forget_choice != 1) {
        ui->confirm_forget_choice = 1;
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_SETTINGS_ACT_NONE;
    }
    if (ui_keys & DP_UI_NEXT_PANE) {
      ui->confirm_forget_choice = !ui->confirm_forget_choice;
      ui->last_sound = DP_UI_SND_MOVE;
      return DP_SETTINGS_ACT_NONE;
    }
    if (ui_keys & DP_UI_ACTIVATE) {
      int do_forget = (ui->confirm_forget_choice == 1);
      ui->confirm_forget = 0;
      if (do_forget) {
        ui->last_sound = DP_UI_SND_TICK;
        return DP_SETTINGS_ACT_FORGET_CHOICES;
      }
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_SETTINGS_ACT_NONE;
    }
    if (ui_keys & (DP_UI_UP | DP_UI_DOWN | DP_UI_HOME | DP_UI_END | DP_UI_TAB_PREV | DP_UI_TAB_NEXT)) {
      ui->confirm_forget = 0;
    } else {
      return DP_SETTINGS_ACT_NONE;
    }
  }

  if (ui_keys & DP_UI_BACK) {
    ui->last_sound = DP_UI_SND_CLOSE;
    return DP_SETTINGS_ACT_BACK;
  }
  if (ui_keys & DP_UI_THEME) {
    ui->last_sound = DP_UI_SND_TICK;
    return DP_SETTINGS_ACT_THEME;
  }
  if (ui_keys & DP_UI_SOUND) {
    ui->last_sound = DP_UI_SND_TICK;
    return DP_SETTINGS_ACT_MENU_SOUNDS_TOGGLE;
  }

  /* LB/RB section quick-jump across Appearance, Audio & Display, and Controls & Touch */
  if (ui_keys & (DP_UI_TAB_PREV | DP_UI_TAB_NEXT)) {
    int cur_sec = section_of_row(ui->focus);
    int next_sec = (ui_keys & DP_UI_TAB_NEXT) ? (cur_sec + 1) : (cur_sec - 1);
    if (next_sec >= 0 && next_sec < SETTINGS_SEC_COUNT) {
      ui->focus = SECTION_START_ROW[next_sec];
      show_focus(ui, &lay);
      ui->last_sound = (ui_keys & DP_UI_TAB_NEXT) ? DP_UI_SND_FILTER_NEXT : DP_UI_SND_FILTER_PREV;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_SETTINGS_ACT_NONE;
  }

  ui->prev_mouse_x = mouse_x;
  ui->prev_mouse_y = mouse_y;

  if (mouse_clicked && mouse_x >= 0 && mouse_y >= 0) {
    /* Click on title-row section quick-jump pills */
    if (lay.tab_shown && mouse_y >= lay.band_y && mouse_y < lay.band_y + lay.band_h) {
      int py = mouse_y - lay.band_y + current_vis_scroll(ui, &lay);
      for (int s = 0; s < SETTINGS_SEC_COUNT; s++) {
        if (point_in_box(mouse_x, py, lay.tab_x[s], lay.tab_y, lay.tab_w[s], lay.tab_h)) {
          ui->focus = SECTION_START_ROW[s];
          show_focus(ui, &lay);
          ui->last_sound = DP_UI_SND_MOVE;
          return DP_SETTINGS_ACT_NONE;
        }
      }
    }
    int click = DP_SETTINGS_ACT_NONE;
    int edge = 0;
    int target = pointer_target(ui, &lay, mouse_x, mouse_y, &click, &edge);
    if (target >= 0) ui->focus = target;
    if (edge) {
      ui->last_sound = DP_UI_SND_EDGE;
      return DP_SETTINGS_ACT_NONE;
    }
    if (click == DP_SETTINGS_ACT_UNDO_FORGET) {
      ui->undo_available = 0;
      ui->last_sound = DP_UI_SND_ON;
      return click;
    }
    if (click == DP_SETTINGS_ACT_FORGET_CHOICES) {
      ui->confirm_forget = 1;
      ui->confirm_forget_choice = 0;
      ui->last_sound = DP_UI_SND_TICK;
      compute_layout(ui, &lay);
      set_scroll_target(ui, &lay, lay.max_scroll);
      return DP_SETTINGS_ACT_NONE;
    }
    if (click != DP_SETTINGS_ACT_NONE) {
      ui->last_sound = (click == DP_SETTINGS_ACT_BACK) ? DP_UI_SND_CLOSE : DP_UI_SND_TICK;
      return click;
    }
  }

  if (ui_keys & DP_UI_HOME) {
    int first = 0;
    while (first < SETTINGS_FOCUS_COUNT && !row_shown(ui, first)) first++;
    if (first < SETTINGS_FOCUS_COUNT && ui->focus != first) {
      ui->focus = first;
      show_focus(ui, &lay);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_SETTINGS_ACT_NONE;
  }
  if (ui_keys & DP_UI_END) {
    int last = SETTINGS_FOCUS_COUNT - 1;
    while (last >= 0 && !row_shown(ui, last)) last--;
    if (last >= 0 && ui->focus != last) {
      ui->focus = last;
      set_scroll_target(ui, &lay, lay.max_scroll);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_SETTINGS_ACT_NONE;
  }
  if (ui_keys & DP_UI_UP) {
    int prev = ui->focus - 1;
    while (prev >= 0 && !row_shown(ui, prev)) prev--;
    if (prev >= 0) {
      ui->focus = prev;
      show_focus(ui, &lay);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_SETTINGS_ACT_NONE;
  }
  if (ui_keys & DP_UI_DOWN) {
    int next = ui->focus + 1;
    while (next < SETTINGS_FOCUS_COUNT && !row_shown(ui, next)) next++;
    if (next < SETTINGS_FOCUS_COUNT) {
      ui->focus = next;
      show_focus(ui, &lay);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_SETTINGS_ACT_NONE;
  }
  if (ui_keys & DP_UI_NEXT_PANE) {
    do ui->focus = (ui->focus + 1) % SETTINGS_FOCUS_COUNT;
    while (!row_shown(ui, ui->focus));
    show_focus(ui, &lay);
    ui->last_sound = DP_UI_SND_MOVE;
    return DP_SETTINGS_ACT_NONE;
  }
  if (ui_keys & DP_UI_LEFT) {
    if (ui->focus == ROW_MOTION) {
      if (!ui->view_synced || ui->last_motion != DP_MOTION_FULL) {
        ui->last_sound = DP_UI_SND_TICK;
        return DP_SETTINGS_ACT_MOTION_FULL;
      }
      ui->last_sound = DP_UI_SND_EDGE;
      return DP_SETTINGS_ACT_NONE;
    }
    if (is_switch_row(ui->focus)) {
      int cur = switch_val_for_row(ui, ui->focus);
      if (cur == 0) {
        ui->last_sound = DP_UI_SND_EDGE;
        return DP_SETTINGS_ACT_NONE;
      }
      ui->last_sound = DP_UI_SND_OFF;
      return action_for_row(ui->focus, -1);
    }
    if (ui->focus == ROW_VOLUME) {
      if (ui->view_synced && ui->last_vol_pct <= 0) {
        ui->last_sound = DP_UI_SND_EDGE;
        return DP_SETTINGS_ACT_NONE;
      }
      ui->last_sound = DP_UI_SND_TICK;
      return DP_SETTINGS_ACT_VOLUME_DOWN;
    }
    if (ui->focus == ROW_TOUCH_OPACITY) {
      if (ui->view_synced && ui->last_touch_opacity <= 20) {
        ui->last_sound = DP_UI_SND_EDGE;
        return DP_SETTINGS_ACT_NONE;
      }
      ui->last_sound = DP_UI_SND_TICK;
      return DP_SETTINGS_ACT_TOUCH_OPACITY_DOWN;
    }
    if (row_accepts_lr(ui->focus)) {
      ui->last_sound = DP_UI_SND_TICK;
      return action_for_row(ui->focus, -1);
    }
    return DP_SETTINGS_ACT_NONE;
  }
  if (ui_keys & DP_UI_RIGHT) {
    if (ui->focus == ROW_MOTION) {
      if (!ui->view_synced || ui->last_motion != DP_MOTION_CALM) {
        ui->last_sound = DP_UI_SND_TICK;
        return DP_SETTINGS_ACT_MOTION_CALM;
      }
      ui->last_sound = DP_UI_SND_EDGE;
      return DP_SETTINGS_ACT_NONE;
    }
    if (is_switch_row(ui->focus)) {
      int cur = switch_val_for_row(ui, ui->focus);
      if (cur == 1) {
        ui->last_sound = DP_UI_SND_EDGE;
        return DP_SETTINGS_ACT_NONE;
      }
      ui->last_sound = DP_UI_SND_ON;
      return action_for_row(ui->focus, 1);
    }
    if (ui->focus == ROW_VOLUME) {
      if (ui->view_synced && ui->last_vol_pct >= 200) {
        ui->last_sound = DP_UI_SND_EDGE;
        return DP_SETTINGS_ACT_NONE;
      }
      ui->last_sound = DP_UI_SND_TICK;
      return DP_SETTINGS_ACT_VOLUME_UP;
    }
    if (ui->focus == ROW_TOUCH_OPACITY) {
      if (ui->view_synced && ui->last_touch_opacity >= 100) {
        ui->last_sound = DP_UI_SND_EDGE;
        return DP_SETTINGS_ACT_NONE;
      }
      ui->last_sound = DP_UI_SND_TICK;
      return DP_SETTINGS_ACT_TOUCH_OPACITY_UP;
    }
    if (row_accepts_lr(ui->focus)) {
      ui->last_sound = DP_UI_SND_TICK;
      return action_for_row(ui->focus, 1);
    }
    return DP_SETTINGS_ACT_NONE;
  }
  if (ui_keys & DP_UI_ACTIVATE) {
    if (ui->focus == ROW_FORGET && settings_undo_active(ui)) {
      ui->undo_available = 0;
      ui->last_sound = DP_UI_SND_ON;
      return DP_SETTINGS_ACT_UNDO_FORGET;
    }
    if (ui->focus == ROW_FORGET && ui->confirm_forget_on_key) {
      ui->confirm_forget = 1;
      ui->confirm_forget_choice = 0;
      ui->last_sound = DP_UI_SND_TICK;
      compute_layout(ui, &lay);
      set_scroll_target(ui, &lay, lay.max_scroll);
      return DP_SETTINGS_ACT_NONE;
    }
    int act = action_for_row(ui->focus, 1);
    ui->last_sound = (act == DP_SETTINGS_ACT_BACK) ? DP_UI_SND_CLOSE : DP_UI_SND_TICK;
    return act;
  }

  return DP_SETTINGS_ACT_NONE;
}

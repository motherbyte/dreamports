/*
 * Interactive pixel-font Trophies / Achievements screen and toast banner renderer
 * for the Dreamports native launcher, matching src/components/AchievementsCard.astro
 * and src/styles/global.css: a 760px column with the game's name and summary meter
 * fixed at the top, Earned (newest first) and Locked boxes scrolling between it
 * and Back, the dolphin logo and sound button in the top bar, and no Theme pill
 * or scrollbar. Renders at native window resolution with zero SDL3.
 *
 * SPDX-License-Identifier: MIT
 */

#include "achievements_ui.h"
#include "canvas.h"
#include "font.h"
#include "tokens.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RGBA_COL(r, g, b) \
  (0xFF000000u | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))

#define TROPHY_GOLD_LIGHT RGBA_COL(212, 146, 0)
#define TROPHY_GOLD_TEXT_LIGHT RGBA_COL(138, 91, 0) /* #8a5b00: >= 6.0:1 WCAG AA contrast on white */
#define TROPHY_GOLD_HIGHLIGHT RGBA_COL(255, 210, 63)

#define TITLE_LINE 32
#define LABEL_LINE 20
#define DESC_GAP 4
#define DESC_LINE 20
#define WHEEL_STEP 48
#define MAX_ORDERED DP_ACHIEVEMENTS_UI_MAX_ORDERED

typedef dp_ach_cached_entry ach_entry;

typedef struct ach_layout {
  int w, h;
  int top_h, bot_h;
  int band_y, band_h;
  int x0, cw;
  int list_x, list_w;
  int title_y;
  int sum_y, sum_h;
  int sum_pad_top;
  int pill_stacked;
  int list_band_y, list_band_h;
  int group_gap;
  int head_h;
  int row_pad;
  int date_below; /* 560 wide or less: the day it was earned goes under the words (.pf-ach on a narrow screen) */
  int corner_y, corner_h, back_x, back_w;
  dp_ui_status_box status;
} ach_layout;

static int point_in_box(int x, int y, int bx, int by, int bw, int bh) {
  return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

static int text_y(int line_y, int line_h, dp_font_style style) {
  return line_y + dp_font_line_top(style, line_h);
}

static uint32_t *ach_fb(dp_achievements_ui *ui, int *out_w, int *out_h) {
  int w = (ui->vp_w > 0) ? ui->vp_w : DP_ACHIEVEMENTS_UI_WIDTH;
  int h = (ui->vp_h > 0) ? ui->vp_h : DP_ACHIEVEMENTS_UI_HEIGHT;
  if (w == DP_ACHIEVEMENTS_UI_WIDTH && h == DP_ACHIEVEMENTS_UI_HEIGHT) {
    *out_w = w;
    *out_h = h;
    return ui->pixels;
  }
  int need = w * h;
  if (!ui->dyn_pixels || ui->dyn_cap < need) {
    dp_canvas_close(ui->dyn_pixels);
    free(ui->dyn_pixels);
    ui->dyn_pixels = (uint32_t *)calloc((size_t)need, sizeof(uint32_t));
    if (!ui->dyn_pixels) {
      ui->dyn_cap = 0;
      *out_w = DP_ACHIEVEMENTS_UI_WIDTH;
      *out_h = DP_ACHIEVEMENTS_UI_HEIGHT;
      return ui->pixels;
    }
    ui->dyn_cap = need;
  }
  *out_w = w;
  *out_h = h;
  return ui->dyn_pixels;
}

static void compute_layout(const dp_achievements_ui *ui, int has_status_pill, ach_layout *lay) {
  int w = (ui && ui->vp_w > 0) ? ui->vp_w : DP_ACHIEVEMENTS_UI_WIDTH;
  int h = (ui && ui->vp_h > 0) ? ui->vp_h : DP_ACHIEVEMENTS_UI_HEIGHT;
  memset(lay, 0, sizeof *lay);
  lay->w = w;
  lay->h = h;

  int narrow = w < DP_TOK_BP_NARROW_W;
  int phone = w <= DP_TOK_BP_PHONE_W;
  int compact = h < 500;
  int ultra = h <= 280;
  lay->top_h = narrow ? DP_TOK_TOP_BAR_NARROW_H : DP_TOK_TOP_BAR_H;
  lay->bot_h = narrow ? DP_TOK_BOT_BAR_NARROW_H : DP_TOK_BOT_BAR_H;
  lay->band_y = lay->top_h;
  lay->band_h = h - lay->top_h - lay->bot_h;
  if (lay->band_h < 0) lay->band_h = 0;

  int col_w = w < DP_TOK_COL_MAX_W ? w : DP_TOK_COL_MAX_W;
  int pad = phone ? DP_TOK_COL_PAD_PHONE_X : DP_TOK_COL_PAD_X;
  lay->x0 = (w - col_w) / 2 + pad;
  lay->cw = col_w - 2 * pad;
  lay->list_x = lay->x0 + 2;
  lay->list_w = lay->cw - 4;

  lay->pill_stacked = (has_status_pill && w <= 360) ? 1 : 0;
  lay->title_y = ultra ? 4 : (compact ? 12 : (phone ? 22 : 30));
  lay->sum_y = lay->title_y + TITLE_LINE + (ultra ? 4 : (compact ? 12 : 24));
  lay->sum_pad_top = ultra ? 8 : 14;
  int sum_pad_bot = ultra ? 10 : 16;
  int pill_extra = lay->pill_stacked ? 24 : 0;
  lay->sum_h = lay->sum_pad_top + LABEL_LINE + pill_extra + 8 + 10 + sum_pad_bot;

  lay->list_band_y = lay->band_y + lay->sum_y + lay->sum_h + 2;
  int avail = (h - lay->bot_h) - lay->list_band_y;
  lay->list_band_h = (avail > 0) ? avail : 0;

  lay->group_gap = ultra ? 8 : (compact ? 14 : 22);
  lay->row_pad = compact ? DP_TOK_ROW_PAD_Y_COMPACT
                         : ((w >= 700 && h <= 820) ? DP_TOK_ROW_PAD_Y_TIGHT : DP_TOK_ROW_PAD_Y);
  lay->head_h = lay->row_pad * 2 + LABEL_LINE;
  lay->date_below = w <= DP_TOK_BP_NARROW_W;

  lay->corner_h = DP_TOK_CORNER_H;
  lay->corner_y = h - lay->bot_h + (lay->bot_h - lay->corner_h) / 2;
  lay->back_x = DP_TOK_COL_PAD_NARROW_X;
  dp_ui_input_mode imode = ui ? ui->input_mode : DP_UI_INPUT_KEYS;
  lay->back_w = dp_ui_corner_width_for(DP_HINT_BACK, imode);
  dp_ui_status_layout_for(w, lay->top_h, ui ? ui->pad_connected : 0, imode, &lay->status);
}

/* Groups achievements into Earned (newest first) then Locked, matching src/scripts/profile.ts. */
static int build_order(
  const dp_catalog_game *game,
  const dp_achievements_store *store,
  ach_entry *out,
  int max_out,
  int *out_earned_n,
  int *out_locked_n
) {
  int earned_n = 0, locked_n = 0;
  if (!game || !game->achievements || game->achievement_count == 0u || max_out <= 0) {
    if (out_earned_n) *out_earned_n = 0;
    if (out_locked_n) *out_locked_n = 0;
    return 0;
  }
  int total = (int)game->achievement_count;
  if (total > max_out) total = max_out;

  /* First pass: collect earned entries at the front of `out`. */
  for (int i = 0; i < total; i++) {
    const dp_catalog_achievement *a = &game->achievements[i];
    int64_t ts = a->timestamp_ms;
    int is_earned = a->earned;
    if (store) is_earned = dp_achievements_earned_at(store, game->game_id, a->id, &ts);
    if (!is_earned) continue;
    ach_entry e;
    e.orig_idx = i;
    e.earned = 1;
    e.ts = ts;
    out[earned_n++] = e;
  }
  /* Insertion sort earned newest-first (stable on equal timestamps). */
  for (int i = 1; i < earned_n; i++) {
    ach_entry key = out[i];
    int j = i - 1;
    while (j >= 0 && out[j].ts < key.ts) {
      out[j + 1] = out[j];
      j--;
    }
    out[j + 1] = key;
  }
  /* Second pass: append locked entries in declaration order. */
  for (int i = 0; i < total; i++) {
    const dp_catalog_achievement *a = &game->achievements[i];
    int64_t ts = a->timestamp_ms;
    int is_earned = a->earned;
    if (store) is_earned = dp_achievements_earned_at(store, game->game_id, a->id, &ts);
    if (is_earned) continue;
    ach_entry e;
    e.orig_idx = i;
    e.earned = 0;
    e.ts = 0;
    out[earned_n + locked_n++] = e;
  }
  if (out_earned_n) *out_earned_n = earned_n;
  if (out_locked_n) *out_locked_n = locked_n;
  return earned_n + locked_n;
}

static int resolve_cached_order(
  const dp_achievements_ui *ui,
  const dp_catalog_game *game,
  ach_entry *out,
  int *out_earned_n,
  int *out_locked_n
) {
  if (ui && ui->cached_valid && game &&
      ui->cached_ach_count == game->achievement_count &&
      strcmp(ui->cached_game_id, game->game_id) == 0) {
    if (ui->cached_total > 0) {
      memcpy(out, ui->cached_order, (size_t)ui->cached_total * sizeof(ach_entry));
    }
    if (out_earned_n) *out_earned_n = ui->cached_earned_n;
    if (out_locked_n) *out_locked_n = ui->cached_locked_n;
    return ui->cached_total;
  }
  return build_order(game, NULL, out, MAX_ORDERED, out_earned_n, out_locked_n);
}

/* How high a run of words stands in lines `line` high, as the site wraps it in a box `max_w` wide. */
static int words_h(dp_font_style style, int line, int max_w, const char *words) {
  if (!words || !words[0]) return 0;
  int gap = line - dp_font_line_height(style);
  if (gap < 0) gap = 0;
  int h = dp_font_draw_wrapped(NULL, 0, 0, 0, 0, max_w, 0, gap, style, 0, words);
  return h > 0 ? h + gap : 0;
}

/* One trophy's row, as the site's grid lays it out (.pf-ach): its trophy 24 wide, 18 to its words, and the day it
   was earned in a column of its own 18 after them, or on a narrow screen under the description, 4 below it. The
   name and what it asks for wrap in what that leaves, and the row is as high as its words. */
typedef struct ach_row {
  int text_x, text_w;
  int label_h, desc_h;
  int words_h; /* the name and description, without a day under them */
  int date_w;
  char date[24];
  int h;
} ach_row;

static void measure_row(const ach_layout *lay, const dp_catalog_achievement *a, const ach_entry *e, ach_row *r) {
  memset(r, 0, sizeof *r);
  if (e->earned && e->ts > 0) {
    char iso[16];
    dp_achievements_format_date(e->ts, iso, sizeof iso);
    dp_ui_format_date(iso, r->date, sizeof r->date);
    r->date_w = dp_font_measure(DP_FONT_13_5, r->date);
  }
  r->text_x = lay->list_x + 16 + DP_UI_TROPHY_W * 2 + 18;
  /* the grid keeps its third column, and the gap before it, even on a row with no day to show */
  r->text_w = (lay->list_x + lay->list_w - 16) - r->text_x - (lay->date_below ? 0 : 18 + r->date_w);
  if (r->text_w < 40) r->text_w = 40;
  r->label_h = words_h(DP_FONT_15, LABEL_LINE, r->text_w, a->title);
  if (r->label_h < LABEL_LINE) r->label_h = LABEL_LINE;
  r->desc_h = words_h(DP_FONT_13_5, DESC_LINE, r->text_w, a->description);
  r->words_h = r->label_h + (r->desc_h > 0 ? DESC_GAP + r->desc_h : 0);
  int inner = r->words_h;
  if (lay->date_below && r->date_w > 0) inner += 4 + DESC_LINE;
  if (inner < DP_UI_TROPHY_H * 2) inner = DP_UI_TROPHY_H * 2;
  r->h = lay->row_pad * 2 + inner;
}

/* Every row's height, in the order shown. */
static void measure_rows(const ach_layout *lay, const dp_catalog_game *game, const ach_entry *order, int total,
                         int *heights) {
  for (int i = 0; i < total; i++) {
    ach_row r;
    measure_row(lay, &game->achievements[order[i].orig_idx], &order[i], &r);
    heights[i] = r.h;
  }
}

static int rows_h(const int *heights, int from, int count) {
  int y = 0;
  for (int i = 0; i < count; i++) y += heights[from + i] + (i > 0 ? 2 : 0);
  return y;
}

static int compute_content_height(const ach_layout *lay, const int *heights, int earned_n, int locked_n) {
  int y = 0;
  if (earned_n == 0 && locked_n == 0) {
    y = lay->group_gap + lay->head_h + DP_TOK_FADE_TROPHIES_BOT_PX;
    return y;
  }
  if (earned_n > 0) {
    y += lay->group_gap;
    y += lay->head_h + 2 + rows_h(heights, 0, earned_n);
  }
  if (locked_n > 0) {
    y += lay->group_gap;
    y += lay->head_h + 2 + rows_h(heights, earned_n, locked_n);
  }
  y += DP_TOK_FADE_TROPHIES_BOT_PX;
  return y;
}

static int row_y_for_index(const ach_layout *lay, const int *heights, int earned_n, int idx) {
  if (earned_n > 0 && idx < earned_n) {
    int group_y = lay->group_gap;
    return group_y + lay->head_h + 2 + rows_h(heights, 0, idx) + (idx > 0 ? 2 : 0);
  }
  int li = idx - earned_n;
  int group_y = lay->group_gap;
  if (earned_n > 0) {
    group_y += lay->head_h + 2 + rows_h(heights, 0, earned_n) + lay->group_gap;
  }
  return group_y + lay->head_h + 2 + rows_h(heights, earned_n, li) + (li > 0 ? 2 : 0);
}

static void sync_scroll_vis(dp_achievements_ui *ui) {
  if (ui->scroll < 0) ui->scroll = 0;
  if (ui->scroll > ui->max_scroll) ui->scroll = ui->max_scroll;
  if (!ui->scroll_ticked || ui->motion == DP_MOTION_CALM || ui->scroll != ui->last_scroll_target) {
    ui->scroll_vis = (double)ui->scroll;
    ui->last_scroll_target = ui->scroll;
  }
  if (ui->scroll_vis < 0.0) ui->scroll_vis = 0.0;
  if (ui->scroll_vis > (double)ui->max_scroll) ui->scroll_vis = (double)ui->max_scroll;
}

static void set_scroll_target(dp_achievements_ui *ui, int target) {
  if (target < 0) target = 0;
  if (target > ui->max_scroll) target = ui->max_scroll;
  ui->scroll = target;
  ui->last_scroll_target = target;
  if (!ui->scroll_ticked || ui->motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)target;
  }
}

static int current_vis_scroll(const dp_achievements_ui *ui) {
  int v = ui->scroll_ticked ? (int)floor(ui->scroll_vis + 0.5) : ui->scroll;
  if (v < 0) v = 0;
  if (v > ui->max_scroll) v = ui->max_scroll;
  return v;
}

static void clamp_state(dp_achievements_ui *ui, const ach_layout *lay, const int *heights, int total, int earned_n,
                        int locked_n) {
  if (!ui) return;
  int content_h = compute_content_height(lay, heights, earned_n, locked_n);
  int max_scroll = content_h - lay->list_band_h;
  if (max_scroll < 0) max_scroll = 0;
  ui->max_scroll = max_scroll;
  if (total <= 0) {
    ui->selected = 0;
    ui->focus_back = 1;
    set_scroll_target(ui, 0);
    return;
  }
  if (ui->selected < 0) ui->selected = 0;
  if (ui->selected >= total) ui->selected = total - 1;
  sync_scroll_vis(ui);
}

static void ensure_selected_visible(dp_achievements_ui *ui, const ach_layout *lay, const int *heights, int total,
                                    int earned_n) {
  if (!ui || total <= 0 || ui->focus_back) return;
  if (ui->selected == 0) {
    set_scroll_target(ui, 0);
    return;
  }
  int ry = row_y_for_index(lay, heights, earned_n, ui->selected);
  int rh = heights[ui->selected];
  int pad_top = (lay->list_band_h > DP_TOK_FADE_TROPHIES_TOP_PX + DP_TOK_FADE_TROPHIES_BOT_PX + rh + 24)
    ? (DP_TOK_FADE_TROPHIES_TOP_PX + 8) : 8;
  int pad_bot = (lay->list_band_h > DP_TOK_FADE_TROPHIES_TOP_PX + DP_TOK_FADE_TROPHIES_BOT_PX + rh + 24)
    ? (DP_TOK_FADE_TROPHIES_BOT_PX + 8) : 12;
  int top = ry - pad_top;
  int bot = ry + rh + pad_bot;
  int target = ui->scroll;
  if (top < target) target = top;
  if (bot > target + lay->list_band_h) target = bot - lay->list_band_h;
  set_scroll_target(ui, target);
}

void dp_achievements_ui_init(dp_achievements_ui *ui) {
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
}

void dp_achievements_ui_free(dp_achievements_ui *ui) {
  if (!ui) return;
  dp_canvas_close(ui->dyn_pixels);
  dp_canvas_close(ui->pixels);
  free(ui->dyn_pixels);
  ui->dyn_pixels = NULL;
  ui->dyn_cap = 0;
  dp_ui_bg_cache_free(&ui->bg_cache);
  dp_ui_view_anim_free(&ui->view_anim);
  dp_ui_fade_buf_free(&ui->fade_buf);
}

void dp_achievements_ui_set_viewport(dp_achievements_ui *ui, int w, int h) {
  if (!ui) return;
  if (w < 320) w = 320;
  if (h < 240) h = 240;
  ui->vp_w = w;
  ui->vp_h = h;
}

static int ach_has_status(const dp_catalog_game *game, const dp_achievements_store *store, int total) {
  if (!game || !game->achievements || total <= 0) return 0;
  dp_game_status status = store && game->module_achievements
    ? dp_achievements_game_status(store, game->game_id, game->module_achievements, (uint32_t)total)
    : game->achievement_status;
  return (status == DP_GAME_STATUS_MASTERED || status == DP_GAME_STATUS_BEATEN) ? 1 : 0;
}

static int ach_scroll_by(dp_achievements_ui *ui, const dp_catalog_game *game, int dy, int immediate) {
  if (!ui || !game || dy == 0) return 0;
  ach_entry order[MAX_ORDERED];
  int earned_n = 0, locked_n = 0;
  int total = resolve_cached_order(ui, game, order, &earned_n, &locked_n);
  ach_layout lay;
  compute_layout(ui, ach_has_status(game, NULL, total), &lay);
  int heights[MAX_ORDERED];
  measure_rows(&lay, game, order, total, heights);
  clamp_state(ui, &lay, heights, total, earned_n, locked_n);
  if (ui->max_scroll <= 0) return 0;
  int next = ui->scroll + dy;
  if (next < 0) next = 0;
  if (next > ui->max_scroll) next = ui->max_scroll;
  if (next == ui->scroll) return 0;
  set_scroll_target(ui, next);
  if (immediate) {
    ui->scroll_vis = (double)ui->scroll;
    ui->last_scroll_target = ui->scroll;
  }
  return 1;
}

int dp_achievements_ui_scroll_pixels(dp_achievements_ui *ui, const dp_catalog_game *game, int dy) {
  return ach_scroll_by(ui, game, dy, 1);
}

int dp_achievements_ui_scroll_wheel(dp_achievements_ui *ui, const dp_catalog_game *game, int wheel_y) {
  if (wheel_y == 0) return 0;
  return ach_scroll_by(ui, game, wheel_y < 0 ? WHEEL_STEP : -WHEEL_STEP, 0);
}

void dp_achievements_ui_set_theme(dp_achievements_ui *ui, dp_theme_pref pref, dp_theme_mode mode) {
  if (!ui) return;
  ui->theme_pref = pref;
  ui->theme_mode = mode;
}

void dp_achievements_ui_set_input_mode(dp_achievements_ui *ui, dp_ui_input_mode mode) {
  if (!ui) return;
  ui->input_mode = mode;
}

void dp_achievements_ui_set_keyed(dp_achievements_ui *ui, int keyed) {
  if (!ui) return;
  ui->keyed = keyed ? 1 : 0;
}

int dp_achievements_ui_last_sound(const dp_achievements_ui *ui) {
  return ui ? ui->last_sound : -1;
}

void dp_achievements_ui_set_bar(
  dp_achievements_ui *ui,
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

void dp_achievements_ui_set_labels(
  dp_achievements_ui *ui,
  dp_achievements_labels_fn draw_fn,
  dp_labels_bg *labels_bg,
  dp_motion_pref motion,
  uint64_t anim_ms,
  int card_w,
  int row_y
) {
  if (!ui) return;
  ui->labels_draw = draw_fn;
  ui->labels_bg = labels_bg;
  ui->motion = motion;
  ui->anim_ms = anim_ms;
  ui->labels_card_w = card_w;
  ui->labels_row_y = row_y;
}

void dp_achievements_ui_set_mouse_down(dp_achievements_ui *ui, int mouse_down) {
  if (!ui) return;
  ui->mouse_down = mouse_down ? 1 : 0;
}

void dp_achievements_ui_begin_open(
  dp_achievements_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
) {
  if (!ui) return;
  ui->motion = motion;
  dp_ui_view_anim_begin_open(&ui->view_anim, underlay, w, h, motion);
}

void dp_achievements_ui_begin_close(dp_achievements_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  if (ui->view_anim.phase == 2 || ui->view_anim.phase == 3) return;
  ui->motion = motion;
  dp_ui_view_anim_begin_close(&ui->view_anim, motion);
}

void dp_achievements_ui_tick(dp_achievements_ui *ui, uint32_t dt_ms) {
  if (!ui) return;
  ui->scroll_ticked = 1;
  ui->anim_ms += (uint64_t)dt_ms;
  dp_ui_view_anim_tick(&ui->view_anim, dt_ms);
  (void)dp_ui_smooth_scroll_step(&ui->scroll_vis, (double)ui->scroll, dt_ms, ui->motion == DP_MOTION_CALM);
}

int dp_achievements_ui_close_done(const dp_achievements_ui *ui) {
  return ui ? dp_ui_view_anim_close_done(&ui->view_anim) : 1;
}

int dp_achievements_ui_is_animating(const dp_achievements_ui *ui) {
  if (!ui) return 0;
  if (ui->view_anim.phase == 1 || ui->view_anim.phase == 2) return 1;
  if (ui->motion != DP_MOTION_CALM && ui->scroll_ticked &&
      fabs(ui->scroll_vis - (double)ui->scroll) > 0.5) {
    return 1;
  }
  if (ui->labels_bg && ui->labels_draw && ui->motion != DP_MOTION_CALM) return 1;
  return 0;
}

static void draw_group(
  uint32_t *lband,
  int W,
  int LH,
  const ach_layout *lay,
  const dp_achievements_ui *ui,
  const dp_catalog_game *game,
  const ach_entry *entries,
  const int *heights,
  int count,
  int flat_offset,
  const char *heading,
  int group_y,
  int oy,
  int hx,
  int hy,
  const dp_theme_palette *pal
) {
  if (count <= 0) return;
  int box_h = lay->head_h + 2 + rows_h(heights, 0, count);
  dp_ui_draw_notched_box(lband, W, LH, lay->list_x, group_y + oy, lay->list_w, box_h, pal->paper, pal->line, 2);

  /* Group header row (.pf-game-head) */
  int hy0 = group_y + oy;
  if (hy0 + lay->head_h >= 0 && hy0 < LH) {
    dp_font_draw(lband, W, LH, lay->list_x + 16, text_y(hy0 + lay->row_pad, LABEL_LINE, DP_FONT_15),
                 DP_FONT_15, pal->ink, heading);
    char cnt_str[24];
    snprintf(cnt_str, sizeof cnt_str, "%d", count);
    int cw = dp_font_measure(DP_FONT_13_5, cnt_str);
    dp_font_draw(lband, W, LH, lay->list_x + lay->list_w - 16 - cw,
                 text_y(hy0 + lay->row_pad, LABEL_LINE, DP_FONT_13_5), DP_FONT_13_5, pal->dim, cnt_str);
  }

  /* 2px divider below header (.pf-list border-top) */
  int y = group_y + lay->head_h;
  dp_ui_fill_rect(lband, W, LH, lay->list_x, y + oy, lay->list_w, 2, pal->line);
  y += 2;

  int ry = y;
  for (int i = 0; i < count; i++) {
    if (i > 0) {
      dp_ui_fill_rect(lband, W, LH, lay->list_x, ry + oy, lay->list_w, 2, pal->line);
      ry += 2;
    }
    int row_h = heights[i];
    int at = ry;
    ry += row_h;
    if (at + row_h + oy < 0 || at + oy >= LH) continue;

    const ach_entry *e = &entries[i];
    const dp_catalog_achievement *a = &game->achievements[e->orig_idx];
    ach_row r;
    measure_row(lay, a, e, &r);
    int flat_idx = flat_offset + i;
    int is_sel = (!ui->focus_back && flat_idx == ui->selected);
    int hov = point_in_box(hx, hy, lay->list_x, at, lay->list_w, row_h);

    if (hov) {
      dp_ui_fill_rect(lband, W, LH, lay->list_x, at + oy, lay->list_w, row_h, pal->hover);
    }
    if (ui->keyed && is_sel) {
      dp_ui_draw_outline(lband, W, LH, lay->list_x + 2, at + oy + 2, lay->list_w - 4, row_h - 4,
                         0, DP_TOK_FOCUS_THICK, pal->focus);
    }

    /* The trophy stands centered beside its words; on narrow screens the date sits below the description. */
    int top = at + lay->row_pad;
    int beside = lay->date_below ? r.words_h : row_h - lay->row_pad * 2;
    dp_ui_draw_trophy(lband, W, LH, lay->list_x + 16, top + oy + (beside - DP_UI_TROPHY_H * 2) / 2, 2, e->earned);

    int words_top = top + (lay->date_below ? 0 : (beside - r.words_h) / 2);
    int lgap = LABEL_LINE - dp_font_line_height(DP_FONT_15);
    int dgap = DESC_LINE - dp_font_line_height(DP_FONT_13_5);
    dp_font_draw_wrapped(lband, W, LH, r.text_x, text_y(words_top + oy, LABEL_LINE, DP_FONT_15), r.text_w, 0,
                         lgap > 0 ? lgap : 0, DP_FONT_15, e->earned ? pal->ink : pal->dim, a->title);
    if (r.desc_h > 0) {
      dp_font_draw_wrapped(lband, W, LH, r.text_x, text_y(words_top + r.label_h + DESC_GAP + oy, DESC_LINE, DP_FONT_13_5),
                           r.text_w, 0, dgap > 0 ? dgap : 0, DP_FONT_13_5, pal->dim, a->description);
    }

    if (r.date_w > 0) {
      int dx = lay->date_below ? r.text_x : lay->list_x + lay->list_w - 16 - r.date_w;
      int dy = lay->date_below ? top + r.words_h + 4 : top + (beside - DESC_LINE) / 2;
      dp_font_draw(lband, W, LH, dx, text_y(dy + oy, DESC_LINE, DP_FONT_13_5), DP_FONT_13_5, pal->dim, r.date);
    }
  }
}

static void draw_title_scrim(
  uint32_t *band,
  int W,
  int BH,
  int x0,
  int cw,
  int title_y,
  uint32_t page_rgba
) {
  int pad_y = 8;
  int y0 = title_y - pad_y;
  int y1 = title_y + TITLE_LINE + pad_y;
  int sx = x0 - 10;
  int sw = cw + 20;
  uint32_t base_rgb = page_rgba & 0x00FFFFFFu;
  for (int y = y0; y < y1; y++) {
    if (y < 0 || y >= BH) continue;
    int dist_top = y - y0;
    int dist_bot = (y1 - 1) - y;
    int edge = dist_top < dist_bot ? dist_top : dist_bot;
    uint32_t a = (edge < pad_y) ? (uint32_t)((195 * (edge + 1)) / pad_y) : 195u;
    dp_ui_blend_rect(band, W, BH, sx, y, sw, 1, (a << 24) | base_rgb);
  }
}

void dp_achievements_ui_render(
  dp_achievements_ui *ui,
  const dp_catalog_game *game,
  const dp_achievements_store *store,
  dp_frame *out_frame
) {
  if (!ui) return;
  int W = 0, H = 0;
  uint32_t *fb = ach_fb(ui, &W, &H);
  (void)dp_canvas_begin(fb, W, H);

  ach_entry order[MAX_ORDERED];
  int earned_n = 0, locked_n = 0;
  int total = build_order(game, store, order, MAX_ORDERED, &earned_n, &locked_n);

  /* Cache resolved live order so step_input() and scroll_pixels() stay in lockstep with render(). */
  ui->cached_valid = (game != NULL) ? 1 : 0;
  if (game) {
    snprintf(ui->cached_game_id, sizeof ui->cached_game_id, "%s", game->game_id);
    ui->cached_ach_count = game->achievement_count;
  } else {
    ui->cached_game_id[0] = '\0';
    ui->cached_ach_count = 0u;
  }
  ui->cached_total = total;
  ui->cached_earned_n = earned_n;
  ui->cached_locked_n = locked_n;
  if (total > 0) {
    memcpy(ui->cached_order, order, (size_t)total * sizeof(ach_entry));
  }

  dp_game_status status = DP_GAME_STATUS_NONE;
  if (game && game->achievements && total > 0) {
    status = store && game->module_achievements
      ? dp_achievements_game_status(store, game->game_id, game->module_achievements, (uint32_t)total)
      : game->achievement_status;
  }
  int has_pill = (status == DP_GAME_STATUS_MASTERED || status == DP_GAME_STATUS_BEATEN) ? 1 : 0;

  ach_layout lay;
  compute_layout(ui, has_pill, &lay);
  int heights[MAX_ORDERED];
  measure_rows(&lay, game, order, total, heights);
  clamp_state(ui, &lay, heights, total, earned_n, locked_n);

  const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);
  if (ui->labels_bg && ui->labels_draw) {
    int cw = ui->labels_card_w > 0 ? ui->labels_card_w : (W * 44) / 100;
    int ry = ui->labels_row_y > 0 ? ui->labels_row_y : H / 2;
    ui->labels_draw(ui->labels_bg, fb, W, H, cw, ry, pal, ui->theme_mode,
                    ui->motion, ui->anim_ms, 1,
                    ((ui->vp_w > 0 && ui->vp_h > 0) || dp_canvas_on(fb)) ? &ui->bg_cache : NULL);
  } else {
    dp_ui_draw_page_bg(fb, W, H, pal, ui->theme_mode,
                       ((ui->vp_w > 0 && ui->vp_h > 0) || dp_canvas_on(fb)) ? &ui->bg_cache : NULL);
  }

  int vis_scroll = current_vis_scroll(ui);

  uint32_t *dst = dp_ui_view_anim_begin_frame(&ui->view_anim, fb, W, H);
  if (dst) {
    /* Fixed header (.ach-top) inside band */
    uint32_t *band = dst + (size_t)lay.band_y * (size_t)W;
    int BH = lay.band_h;
    if (lay.band_y + BH > H) BH = H - lay.band_y;

    /* Subtle soft backdrop behind .ach-top title when drifting labels are drawn behind */
    if (ui->labels_bg && ui->labels_draw && BH > 0) {
      draw_title_scrim(band, W, BH, lay.x0, lay.cw, lay.title_y, pal->page);
    }

    const char *title = (game && game->title[0]) ? game->title : "Trophies";
    dp_font_draw_clipped(band, W, BH, lay.x0, text_y(lay.title_y, TITLE_LINE, DP_FONT_24),
                         lay.cw, DP_FONT_24, pal->ink, title);

    /* Summary card (.achievements) */
    dp_ui_draw_notched_box(band, W, BH, lay.list_x, lay.sum_y, lay.list_w, lay.sum_h, pal->paper, pal->line, 2);
    int head_y = lay.sum_y + lay.sum_pad_top;
    dp_font_draw(band, W, BH, lay.list_x + 16, text_y(head_y, LABEL_LINE, DP_FONT_15),
                 DP_FONT_15, pal->ink, "Achievements");
    char cnt[48];
    snprintf(cnt, sizeof cnt, "%d / %d", earned_n, total);
    int cnt_w = dp_font_measure(DP_FONT_13_5, cnt);
    int cnt_x = lay.list_x + lay.list_w - 16 - cnt_w;
    dp_font_draw(band, W, BH, cnt_x, text_y(head_y, LABEL_LINE, DP_FONT_13_5), DP_FONT_13_5, pal->dim, cnt);

    int bar_y = head_y + LABEL_LINE + 8;
    if (has_pill) {
      const char *lbl = status == DP_GAME_STATUS_MASTERED ? "Mastered" : "Beaten";
      uint32_t bg = status == DP_GAME_STATUS_MASTERED ? TROPHY_GOLD_HIGHLIGHT : pal->ok;
      uint32_t fg = status == DP_GAME_STATUS_MASTERED ? DP_TOK_ON_SKY : pal->on_act;
      int bw = dp_font_measure(DP_FONT_13_5, lbl) + 14;
      int bx = lay.list_x + 16 + dp_font_measure(DP_FONT_15, "Achievements") + 12;
      int by = head_y;
      if (lay.pill_stacked || bx + bw + 8 > cnt_x) {
        bx = lay.list_x + 16;
        by = head_y + LABEL_LINE + 4;
        bar_y = by + 20 + 8;
      }
      dp_ui_draw_notched_box(band, W, BH, bx, by, bw, 20, bg, bg, 1);
      dp_font_draw(band, W, BH, bx + 7, text_y(by, 20, DP_FONT_13_5), DP_FONT_13_5, fg, lbl);
    }

    /* 10px .meter-bar.ach-bar */
    int bar_x = lay.list_x + 16;
    int bar_w = lay.list_w - 32;
    dp_ui_fill_rect(band, W, BH, bar_x, bar_y, bar_w, 10, pal->line);
    if (total > 0 && earned_n > 0) {
      int fill_w = (int)(((uint64_t)bar_w * (uint64_t)earned_n) / (uint64_t)total);
      if (fill_w < 2) fill_w = 2;
      dp_ui_fill_rect(band, W, BH, bar_x, bar_y, fill_w, 10, pal->blue);
    }

    /* Scrollable list band below .ach-top, with conditional 20px top / 36px bottom soft mask */
    int LH = lay.list_band_h;
    if (lay.list_band_y + LH > H) LH = H - lay.list_band_y;
    if (LH > 0 && lay.list_band_y < H) {
      uint32_t *lband = dst + (size_t)lay.list_band_y * (size_t)W;
      int fade_x = lay.list_x - 2;
      int fade_w = lay.list_w + 4;
      int fade_top = (ui->vp_w > 0 && ui->vp_h > 0 && vis_scroll > 0) ? DP_TOK_FADE_TROPHIES_TOP_PX : 0;
      int fade_bot = (ui->vp_w > 0 && ui->vp_h > 0 && ui->max_scroll > 0 && vis_scroll < ui->max_scroll)
        ? DP_TOK_FADE_TROPHIES_BOT_PX : 0;
      if (fade_top > 0 || fade_bot > 0) {
        dp_ui_fade_capture(&ui->fade_buf, dst, W, H, fade_x, lay.list_band_y, fade_w, LH, fade_top, fade_bot);
      }

      int oy = -vis_scroll;
      int hx = ui->hover_x;
      int hy = (ui->hover_y >= lay.list_band_y && ui->hover_y < lay.list_band_y + LH)
        ? (ui->hover_y - lay.list_band_y - oy) : -100000;

      if (total == 0) {
        dp_ui_draw_notched_box(lband, W, LH, lay.list_x, lay.group_gap + oy, lay.list_w, lay.head_h,
                               pal->paper, pal->line, 2);
        dp_font_draw_clipped(lband, W, LH, lay.list_x + 16,
                             text_y(lay.group_gap + lay.row_pad + oy, LABEL_LINE, DP_FONT_15),
                             lay.list_w - 32, DP_FONT_15, pal->dim, "This game declares no achievements.");
      } else {
        int gy = lay.group_gap;
        if (earned_n > 0) {
          draw_group(lband, W, LH, &lay, ui, game, order, heights, earned_n, 0, "Earned", gy, oy, hx, hy, pal);
          gy += lay.head_h + 2 + rows_h(heights, 0, earned_n) + lay.group_gap;
        }
        if (locked_n > 0) {
          draw_group(lband, W, LH, &lay, ui, game, order + earned_n, heights + earned_n, locked_n, earned_n, "Locked", gy,
                     oy, hx, hy, pal);
        }
      }
      if (fade_top > 0 || fade_bot > 0) {
        dp_ui_fade_apply(&ui->fade_buf, dst, W, H, fade_x, lay.list_band_y, fade_w, LH, fade_top, fade_bot);
      }
    }

    /* Bottom-left ViewBar corner (animates with view bar) */
    int back_hov = point_in_box(ui->hover_x, ui->hover_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h);
    int back_dy = (back_hov && ui->mouse_down) ? 2 : 0;
    dp_ui_draw_corner_for(dst, W, H, lay.back_x, lay.corner_y + back_dy, lay.back_w, lay.corner_h,
                          DP_HINT_BACK, ui->input_mode, DP_ICON_BACK, pal->ink, back_hov, pal->line, pal);
    if (ui->keyed && ui->focus_back) {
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

int dp_achievements_ui_step_input(
  dp_achievements_ui *ui,
  const dp_catalog_game *game,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked
) {
  if (!ui) return DP_ACHIEVEMENTS_ACT_NONE;
  ui->last_sound = -1;
  if (ui->view_anim.phase == 2 || ui->view_anim.phase == 3) return DP_ACHIEVEMENTS_ACT_NONE;
  if (mouse_x >= 0 && mouse_y >= 0) {
    ui->hover_x = mouse_x;
    ui->hover_y = mouse_y;
  }
  if (ui_keys) ui->keyed = 1;
  if (mouse_clicked) ui->keyed = 0;

  ach_entry order[MAX_ORDERED];
  int earned_n = 0, locked_n = 0;
  int total = resolve_cached_order(ui, game, order, &earned_n, &locked_n);
  ach_layout lay;
  compute_layout(ui, ach_has_status(game, NULL, total), &lay);
  int heights[MAX_ORDERED];
  measure_rows(&lay, game, order, total, heights);
  clamp_state(ui, &lay, heights, total, earned_n, locked_n);

  ui->prev_mouse_x = mouse_x;
  ui->prev_mouse_y = mouse_y;

  if (ui_keys & DP_UI_THEME) {
    ui->last_sound = DP_UI_SND_TICK;
    return DP_ACHIEVEMENTS_ACT_THEME;
  }
  if (ui_keys & DP_UI_SOUND) {
    ui->last_sound = DP_UI_SND_TICK;
    return DP_ACHIEVEMENTS_ACT_SOUND;
  }
  if (ui_keys & DP_UI_BACK) {
    ui->last_sound = DP_UI_SND_CLOSE;
    return DP_ACHIEVEMENTS_ACT_BACK;
  }

  /* Mouse clicks update focus; mouse hover stays independent of keyboard focus. */
  if (mouse_clicked && mouse_x >= 0 && mouse_y >= 0) {
    if (point_in_box(mouse_x, mouse_y, lay.status.x, lay.status.y, lay.status.w, lay.status.h)) {
      ui->last_sound = DP_UI_SND_TICK;
      return DP_ACHIEVEMENTS_ACT_SOUND;
    }
    if (point_in_box(mouse_x, mouse_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h)) {
      ui->focus_back = 1;
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_ACHIEVEMENTS_ACT_BACK;
    }
    if (total > 0 && mouse_y >= lay.list_band_y && mouse_y < lay.list_band_y + lay.list_band_h) {
      int py = mouse_y - lay.list_band_y + current_vis_scroll(ui);
      for (int i = 0; i < total; i++) {
        int ry = row_y_for_index(&lay, heights, earned_n, i);
        if (point_in_box(mouse_x, py, lay.list_x, ry, lay.list_w, heights[i])) {
          ui->focus_back = 0;
          ui->selected = i;
          break;
        }
      }
    }
  }

  if (ui_keys & DP_UI_UP) {
    if (total <= 0) {
      ui->focus_back = 1;
      ui->last_sound = DP_UI_SND_EDGE;
    } else if (ui->focus_back) {
      ui->focus_back = 0;
      ui->selected = total - 1;
      ensure_selected_visible(ui, &lay, heights, total, earned_n);
      ui->last_sound = DP_UI_SND_MOVE;
    } else if (ui->selected > 0) {
      ui->selected--;
      ensure_selected_visible(ui, &lay, heights, total, earned_n);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->focus_back = 1;
      ui->last_sound = DP_UI_SND_MOVE;
    }
  } else if (ui_keys & DP_UI_DOWN) {
    if (total <= 0) {
      ui->focus_back = 1;
      ui->last_sound = DP_UI_SND_EDGE;
    } else if (ui->focus_back) {
      ui->focus_back = 0;
      ui->selected = 0;
      ensure_selected_visible(ui, &lay, heights, total, earned_n);
      ui->last_sound = DP_UI_SND_MOVE;
    } else if (ui->selected + 1 < total) {
      ui->selected++;
      ensure_selected_visible(ui, &lay, heights, total, earned_n);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->focus_back = 1;
      ui->last_sound = DP_UI_SND_MOVE;
    }
  } else if (ui_keys & DP_UI_HOME) {
    if (total <= 0) {
      ui->focus_back = 1;
      ui->last_sound = DP_UI_SND_EDGE;
    } else if (!ui->focus_back && ui->selected == 0 && ui->scroll == 0) {
      ui->last_sound = DP_UI_SND_EDGE;
    } else {
      ui->focus_back = 0;
      ui->selected = 0;
      set_scroll_target(ui, 0);
      ui->last_sound = DP_UI_SND_MOVE;
    }
  } else if (ui_keys & DP_UI_END) {
    if (total <= 0) {
      ui->focus_back = 1;
      ui->last_sound = DP_UI_SND_EDGE;
    } else if (!ui->focus_back && ui->selected == total - 1) {
      ui->last_sound = DP_UI_SND_EDGE;
    } else {
      ui->focus_back = 0;
      ui->selected = total - 1;
      ensure_selected_visible(ui, &lay, heights, total, earned_n);
      ui->last_sound = DP_UI_SND_MOVE;
    }
  } else if (ui_keys & DP_UI_ACTIVATE) {
    if (ui->focus_back) {
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_ACHIEVEMENTS_ACT_BACK;
    }
  }
  return DP_ACHIEVEMENTS_ACT_NONE;
}

void dp_achievements_render_toast_ex(
  const dp_achievement_toast_opts *opts,
  dp_theme_mode mode,
  uint32_t *pixels,
  int width,
  int height,
  dp_frame *out_frame
) {
  if (!pixels || width <= 0 || height <= 0) return;
  const dp_theme_palette *pal = dp_theme_palette_for(mode);
  memset(pixels, 0, (size_t)width * (size_t)height * sizeof(uint32_t));

  dp_toast_accent accent = opts ? opts->accent : DP_TOAST_ACCENT_DEFAULT;
  const char *title = (opts && opts->title) ? opts->title : "";
  const char *desc = (opts && opts->description && opts->description[0]) ? opts->description : NULL;
  int overflow = (opts && opts->overflow_count > 0) ? opts->overflow_count : 0;

  uint32_t border_col = TROPHY_GOLD_LIGHT;
  uint32_t hdr_col = (mode == DP_THEME_MODE_DARK) ? TROPHY_GOLD_HIGHLIGHT : TROPHY_GOLD_TEXT_LIGHT;
  const char *default_kicker = "Achievement unlocked";
  if (accent == DP_TOAST_ACCENT_BEATEN) {
    border_col = pal->ok;
    hdr_col = pal->ok;
    default_kicker = "Game beaten";
  } else if (accent == DP_TOAST_ACCENT_MASTERED) {
    border_col = (mode == DP_THEME_MODE_DARK) ? TROPHY_GOLD_HIGHLIGHT : TROPHY_GOLD_LIGHT;
    hdr_col = (mode == DP_THEME_MODE_DARK) ? TROPHY_GOLD_HIGHLIGHT : TROPHY_GOLD_TEXT_LIGHT;
    default_kicker = "Game mastered";
  }
  const char *kicker = (opts && opts->kicker && opts->kicker[0]) ? opts->kicker : default_kicker;

  if (width > 4 && height > 4) {
    dp_ui_draw_notched_box(pixels, width, height, 2, 2, width - 4, height - 4, pal->paper, border_col, 2);
  } else {
    dp_ui_fill_rect(pixels, width, height, 0, 0, width, height, pal->paper);
  }

  /* Subtle inner accent bar for milestone Beaten/Mastered banners while keeping (2,2) == pal->paper */
  if ((accent == DP_TOAST_ACCENT_BEATEN || accent == DP_TOAST_ACCENT_MASTERED) && width > 12 && height > 12) {
    dp_ui_fill_rect(pixels, width, height, 4, 6, 3, height - 12, border_col);
  }

  int trophy_x = (accent == DP_TOAST_ACCENT_BEATEN || accent == DP_TOAST_ACCENT_MASTERED) ? 13 : 12;
  dp_ui_draw_trophy(pixels, width, height, trophy_x, (height - DP_UI_TROPHY_H * 2) / 2, 2, 1);

  int tx = trophy_x + DP_UI_TROPHY_W * 2 + 10;
  int right_pad = 10;
  int avail_w = width - tx - right_pad;
  if (avail_w < 20) avail_w = 20;

  int hdr_max_w = avail_w;
  int hdr_y = desc ? 5 : (height >= 52 ? 10 : 6);
  int hdr_lh = desc ? 14 : 16;
  if (overflow > 0) {
    char ov[24];
    snprintf(ov, sizeof ov, "+%d more", overflow);
    int ov_tw = dp_font_measure(DP_FONT_12_5, ov);
    int pill_w = ov_tw + 10;
    int pill_h = 15;
    int pill_x = width - right_pad - pill_w;
    if (pill_x > tx + 40) {
      int pill_y = hdr_y + (hdr_lh - pill_h) / 2;
      dp_ui_draw_notched_box(pixels, width, height, pill_x + 1, pill_y + 1, pill_w - 2, pill_h - 2,
                             pal->chip, pal->chip, 1);
      dp_font_draw(pixels, width, height, pill_x + 5, text_y(pill_y, pill_h, DP_FONT_12_5),
                   DP_FONT_12_5, pal->on_chip, ov);
      hdr_max_w = pill_x - tx - 6;
    }
  }

  dp_font_draw_clipped(pixels, width, height, tx, text_y(hdr_y, hdr_lh, DP_FONT_12_5),
                       hdr_max_w, DP_FONT_12_5, hdr_col, kicker);

  if (desc) {
    dp_font_draw_clipped(pixels, width, height, tx, text_y(hdr_y + hdr_lh + 1, 18, DP_FONT_14_BOLD),
                         avail_w, DP_FONT_14_BOLD, pal->ink, title);
    dp_font_draw_clipped(pixels, width, height, tx, text_y(hdr_y + hdr_lh + 19, 14, DP_FONT_12_5),
                         avail_w, DP_FONT_12_5, pal->dim, desc);
  } else {
    int title_y = (height >= 52) ? 28 : 22;
    dp_font_draw_clipped(pixels, width, height, tx, text_y(title_y, 20, DP_FONT_14_BOLD),
                         avail_w, DP_FONT_14_BOLD, pal->ink, title);
  }

  if (out_frame) {
    out_frame->pixels = pixels;
    out_frame->width = width;
    out_frame->height = height;
    out_frame->stride_pixels = width;
  }
}

void dp_achievements_render_toast(
  const char *title,
  dp_theme_mode mode,
  uint32_t *pixels,
  int width,
  int height,
  dp_frame *out_frame
) {
  dp_achievement_toast_opts opts;
  memset(&opts, 0, sizeof opts);
  opts.title = title;
  opts.accent = DP_TOAST_ACCENT_DEFAULT;
  dp_achievements_render_toast_ex(&opts, mode, pixels, width, height, out_frame);
}

/* ---- Generalized In-Game HUD Toast Queue & Performance HUD Pill ---- */

#define HUD_TOAST_IN_MS 220u
#define HUD_TOAST_DWELL_MS 3200u
#define HUD_TOAST_OUT_MS 180u
#define HUD_TOAST_TOTAL_MS (HUD_TOAST_IN_MS + HUD_TOAST_DWELL_MS + HUD_TOAST_OUT_MS)
#define HUD_TOAST_SLIDE_PX 28

static void draw_toast_camera_icon(uint32_t *fb, int fw, int fh, int x, int y, uint32_t col, uint32_t bg) {
  /* 16x16 pixel camera icon */
  dp_ui_fill_rect(fb, fw, fh, x + 5, y + 2, 6, 2, col);
  dp_ui_fill_rect(fb, fw, fh, x + 1, y + 4, 14, 10, col);
  dp_ui_fill_rect(fb, fw, fh, x + 3, y + 6, 10, 6, bg);
  dp_ui_fill_rect(fb, fw, fh, x + 6, y + 6, 4, 6, col);
  dp_ui_fill_rect(fb, fw, fh, x + 5, y + 7, 6, 4, col);
  dp_ui_fill_rect(fb, fw, fh, x + 7, y + 8, 2, 2, bg);
  dp_ui_fill_rect(fb, fw, fh, x + 11, y + 5, 2, 1, bg);
}

static void draw_toast_slot_icon(uint32_t *fb, int fw, int fh, int x, int y, uint32_t col, uint32_t bg) {
  /* 16x16 pixel save-state disk/slot icon */
  dp_ui_fill_rect(fb, fw, fh, x + 2, y + 1, 10, 2, col);
  dp_ui_fill_rect(fb, fw, fh, x + 2, y + 3, 12, 12, col);
  dp_ui_fill_rect(fb, fw, fh, x + 4, y + 2, 6, 4, bg);
  dp_ui_fill_rect(fb, fw, fh, x + 8, y + 2, 1, 3, col);
  dp_ui_fill_rect(fb, fw, fh, x + 4, y + 9, 8, 5, bg);
  dp_ui_fill_rect(fb, fw, fh, x + 5, y + 11, 6, 1, col);
}

static void draw_toast_warn_icon(uint32_t *fb, int fw, int fh, int x, int y, uint32_t col, uint32_t bg) {
  /* 16x16 pixel warning triangle with exclamation mark */
  dp_ui_fill_rect(fb, fw, fh, x + 7, y + 2, 2, 2, col);
  dp_ui_fill_rect(fb, fw, fh, x + 6, y + 4, 4, 2, col);
  dp_ui_fill_rect(fb, fw, fh, x + 5, y + 6, 6, 2, col);
  dp_ui_fill_rect(fb, fw, fh, x + 4, y + 8, 8, 2, col);
  dp_ui_fill_rect(fb, fw, fh, x + 3, y + 10, 10, 2, col);
  dp_ui_fill_rect(fb, fw, fh, x + 2, y + 12, 12, 2, col);
  dp_ui_fill_rect(fb, fw, fh, x + 7, y + 6, 2, 4, bg);
  dp_ui_fill_rect(fb, fw, fh, x + 7, y + 11, 2, 2, bg);
}

void dp_hud_toast_queue_init(dp_hud_toast_queue *q) {
  if (!q) return;
  memset(q, 0, sizeof *q);
}

int dp_hud_toast_queue_push(dp_hud_toast_queue *q, const dp_hud_toast_item *item) {
  if (!q || !item) return 0;
  if (q->count >= DP_HUD_TOAST_QUEUE_MAX) return 0;
  q->items[q->count] = *item;
  q->items[q->count].kicker[sizeof(q->items[0].kicker) - 1u] = '\0';
  q->items[q->count].title[sizeof(q->items[0].title) - 1u] = '\0';
  q->items[q->count].detail[sizeof(q->items[0].detail) - 1u] = '\0';
  if (q->count == 0) q->elapsed_ms = 0u;
  q->count++;
  return 1;
}

int dp_hud_toast_queue_active(const dp_hud_toast_queue *q) {
  return (q && q->count > 0) ? 1 : 0;
}

int dp_hud_toast_queue_tick(
  dp_hud_toast_queue *q,
  uint32_t dt_ms,
  dp_motion_pref motion,
  uint8_t *out_alpha,
  int *out_offset_x
) {
  if (!q || q->count <= 0) {
    if (out_alpha) *out_alpha = 0u;
    if (out_offset_x) *out_offset_x = 0;
    return 0;
  }
  q->elapsed_ms += dt_ms;
  while (q->count > 0 && q->elapsed_ms >= HUD_TOAST_TOTAL_MS) {
    q->elapsed_ms -= HUD_TOAST_TOTAL_MS;
    if (q->count > 1) {
      memmove(&q->items[0], &q->items[1], (size_t)(q->count - 1) * sizeof(q->items[0]));
    }
    q->count--;
  }
  if (q->count <= 0) {
    q->elapsed_ms = 0u;
    if (out_alpha) *out_alpha = 0u;
    if (out_offset_x) *out_offset_x = 0;
    return 0;
  }

  uint8_t alpha = 255u;
  int offset_x = 0;
  if (motion != DP_MOTION_CALM) {
    if (q->elapsed_ms < HUD_TOAST_IN_MS) {
      double t = (double)q->elapsed_ms / (double)HUD_TOAST_IN_MS;
      double inv = 1.0 - t;
      double ease = 1.0 - inv * inv * inv;
      int a = (int)(ease * 255.0 + 0.5);
      if (a < 0) a = 0;
      if (a > 255) a = 255;
      alpha = (uint8_t)a;
      offset_x = (int)((1.0 - ease) * (double)HUD_TOAST_SLIDE_PX + 0.5);
    } else if (q->elapsed_ms >= HUD_TOAST_IN_MS + HUD_TOAST_DWELL_MS) {
      uint32_t out_elapsed = q->elapsed_ms - (HUD_TOAST_IN_MS + HUD_TOAST_DWELL_MS);
      double t = (double)out_elapsed / (double)HUD_TOAST_OUT_MS;
      if (t > 1.0) t = 1.0;
      int a = (int)((1.0 - t) * 255.0 + 0.5);
      if (a < 0) a = 0;
      if (a > 255) a = 255;
      alpha = (uint8_t)a;
      offset_x = 0;
    }
  }
  if (out_alpha) *out_alpha = alpha;
  if (out_offset_x) *out_offset_x = offset_x;
  return 1;
}

int dp_hud_toast_queue_render(dp_hud_toast_queue *q, dp_theme_mode mode, dp_frame *out_frame) {
  if (!q || q->count <= 0) {
    if (out_frame) memset(out_frame, 0, sizeof *out_frame);
    return 0;
  }
  const int W = DP_ACHIEVEMENT_TOAST_WIDTH;
  const int H = DP_ACHIEVEMENT_TOAST_HEIGHT;
  const dp_theme_palette *pal = dp_theme_palette_for(mode);
  const dp_hud_toast_item *it = &q->items[0];
  int overflow = q->count > 1 ? (q->count - 1) : 0;

  memset(q->pixels, 0, (size_t)W * (size_t)H * sizeof(uint32_t));

  /* Semantic accent bar, border, and WCAG AA (>= 4.5:1) kicker text colors for Light & Dark */
  uint32_t bar_col = TROPHY_GOLD_LIGHT;
  uint32_t border_col = TROPHY_GOLD_LIGHT;
  uint32_t kicker_col = (mode == DP_THEME_MODE_DARK) ? TROPHY_GOLD_HIGHLIGHT : TROPHY_GOLD_TEXT_LIGHT;
  uint32_t icon_col = pal->blue;
  const char *def_kicker = "Achievement unlocked";

  switch (it->kind) {
    case DP_TOAST_TROPHY:
      if (it->accent == DP_TOAST_ACCENT_BEATEN) {
        bar_col = border_col = kicker_col = pal->ok;
        def_kicker = "Game beaten";
      } else if (it->accent == DP_TOAST_ACCENT_MASTERED) {
        bar_col = border_col = (mode == DP_THEME_MODE_DARK) ? TROPHY_GOLD_HIGHLIGHT : TROPHY_GOLD_LIGHT;
        kicker_col = (mode == DP_THEME_MODE_DARK) ? TROPHY_GOLD_HIGHLIGHT : TROPHY_GOLD_TEXT_LIGHT;
        def_kicker = "Game mastered";
      } else {
        bar_col = border_col = (mode == DP_THEME_MODE_DARK) ? TROPHY_GOLD_HIGHLIGHT : TROPHY_GOLD_LIGHT;
        kicker_col = (mode == DP_THEME_MODE_DARK) ? TROPHY_GOLD_HIGHLIGHT : TROPHY_GOLD_TEXT_LIGHT;
        def_kicker = "Achievement unlocked";
      }
      break;
    case DP_TOAST_SCREENSHOT:
      bar_col = pal->sky;
      border_col = pal->sky;
      kicker_col = pal->blue;
      icon_col = pal->blue;
      def_kicker = "Screenshot";
      break;
    case DP_TOAST_SAVE_STATE:
      bar_col = border_col = kicker_col = icon_col = pal->ok;
      def_kicker = "Save state";
      break;
    case DP_TOAST_SAVE_WARN:
      bar_col = border_col = kicker_col = icon_col = it->is_error ? pal->err : pal->warn;
      def_kicker = it->is_error ? "Save error" : "Save notice";
      break;
    case DP_TOAST_CONTROLLER:
      bar_col = border_col = kicker_col = icon_col = pal->blue;
      def_kicker = "Controller";
      break;
    case DP_TOAST_SYNC:
      bar_col = border_col = kicker_col = icon_col = it->is_error ? pal->err : pal->warn;
      def_kicker = "Profile sync";
      break;
  }

  dp_ui_draw_notched_box(q->pixels, W, H, 2, 2, W - 4, H - 4, pal->paper, border_col, 2);
  /* 4px semantic left accent bar inside frame */
  dp_ui_fill_rect(q->pixels, W, H, 4, 4, 4, H - 8, bar_col);

  int icon_x = 14;
  int icon_w = 16;
  if (it->kind == DP_TOAST_TROPHY) {
    icon_w = DP_UI_TROPHY_W * 2;
    dp_ui_draw_trophy(q->pixels, W, H, icon_x, (H - DP_UI_TROPHY_H * 2) / 2, 2, 1);
  } else if (it->kind == DP_TOAST_SCREENSHOT) {
    draw_toast_camera_icon(q->pixels, W, H, icon_x, (H - 16) / 2, icon_col, pal->paper);
  } else if (it->kind == DP_TOAST_SAVE_STATE) {
    draw_toast_slot_icon(q->pixels, W, H, icon_x, (H - 16) / 2, icon_col, pal->paper);
  } else if (it->kind == DP_TOAST_SAVE_WARN) {
    if (it->is_error) {
      draw_toast_warn_icon(q->pixels, W, H, icon_x, (H - 16) / 2, icon_col, pal->paper);
    } else {
      dp_ui_draw_pixel_icon_fit(q->pixels, W, H, icon_x, (H - 16) / 2, 16, 16, DP_ICON_LOCK, icon_col);
    }
  } else if (it->kind == DP_TOAST_CONTROLLER) {
    dp_ui_draw_pixel_icon_fit(q->pixels, W, H, icon_x, (H - 16) / 2, 16, 16, DP_ICON_PAD, icon_col);
  } else {
    dp_ui_draw_pixel_icon_fit(q->pixels, W, H, icon_x, (H - 16) / 2, 16, 16, DP_ICON_PROFILE, icon_col);
  }

  int tx = icon_x + icon_w + 10;
  int right_pad = 10;
  int avail_w = W - tx - right_pad;
  if (avail_w < 20) avail_w = 20;

  const char *kicker = it->kicker[0] ? it->kicker : def_kicker;
  const char *title = it->title;
  const char *detail = it->detail[0] ? it->detail : NULL;

  int hdr_max_w = avail_w;
  int hdr_y = detail ? 5 : 10;
  int hdr_lh = detail ? 14 : 15;
  if (overflow > 0) {
    char ov[24];
    snprintf(ov, sizeof ov, "+%d more", overflow);
    int ov_tw = dp_font_measure(DP_FONT_11, ov);
    int pill_w = ov_tw + 10;
    int pill_h = 15;
    int pill_x = W - right_pad - pill_w;
    if (pill_x > tx + 40) {
      int pill_y = hdr_y + (hdr_lh - pill_h) / 2;
      dp_ui_draw_notched_box(q->pixels, W, H, pill_x + 1, pill_y + 1, pill_w - 2, pill_h - 2,
                             pal->chip, pal->chip, 1);
      dp_font_draw(q->pixels, W, H, pill_x + 5, text_y(pill_y, pill_h, DP_FONT_11),
                   DP_FONT_11, pal->on_chip, ov);
      hdr_max_w = pill_x - tx - 6;
    }
  }

  dp_font_draw_clipped(q->pixels, W, H, tx, text_y(hdr_y, hdr_lh, DP_FONT_11),
                       hdr_max_w, DP_FONT_11, kicker_col, kicker);
  if (detail) {
    dp_font_draw_clipped(q->pixels, W, H, tx, text_y(hdr_y + hdr_lh + 1, 17, DP_FONT_13_5_BOLD),
                         avail_w, DP_FONT_13_5_BOLD, pal->ink, title);
    dp_font_draw_clipped(q->pixels, W, H, tx, text_y(hdr_y + hdr_lh + 19, 13, DP_FONT_11),
                         avail_w, DP_FONT_11, pal->dim, detail);
  } else {
    dp_font_draw_clipped(q->pixels, W, H, tx, text_y(27, 19, DP_FONT_13_5_BOLD),
                         avail_w, DP_FONT_13_5_BOLD, pal->ink, title);
  }

  if (out_frame) {
    out_frame->pixels = q->pixels;
    out_frame->width = W;
    out_frame->height = H;
    out_frame->stride_pixels = W;
  }
  return 1;
}

int dp_hud_render_perf(
  dp_perf_hud_mode mode,
  const dp_perf_hud_stats *stats,
  int compact,
  uint32_t *pixels,
  int cap_w,
  int cap_h,
  dp_frame *out_frame
) {
  if (mode == DP_PERF_HUD_OFF || !stats || !pixels || cap_w < 32 || cap_h < 18) {
    if (out_frame) memset(out_frame, 0, sizeof *out_frame);
    return 0;
  }

  float fps = stats->fps >= 0.0f ? stats->fps : 0.0f;
  float target = stats->target_fps > 1.0f ? stats->target_fps : 60.0f;
  float frame_ms = stats->frame_ms >= 0.0f ? stats->frame_ms : (fps > 0.1f ? (1000.0f / fps) : 0.0f);

  char fps_str[24], ms_str[24], aud_str[32], tail_str[24];
  snprintf(fps_str, sizeof fps_str, "%.1f FPS", (double)fps);
  snprintf(ms_str, sizeof ms_str, "%.1f ms", (double)frame_ms);
  snprintf(aud_str, sizeof aud_str, "Audio %+.1f%%", (double)stats->audio_skew_pct);
  if (stats->scale_label[0]) {
    snprintf(tail_str, sizeof tail_str, "%s", stats->scale_label);
  } else if (stats->speed_pct > 0 && stats->speed_pct != 100) {
    if ((stats->speed_pct % 100) == 0) snprintf(tail_str, sizeof tail_str, "%dx", stats->speed_pct / 100);
    else snprintf(tail_str, sizeof tail_str, "%.1fx", (double)stats->speed_pct / 100.0);
  } else {
    snprintf(tail_str, sizeof tail_str, "1x");
  }

  const char *sep = " \xC2\xB7 ";
  int w = 88;
  int h = 26;
  char rest_line[96];
  rest_line[0] = '\0';

  if (mode == DP_PERF_HUD_FPS) {
    w = 88;
    h = 26;
  } else if (compact) {
    w = 216;
    h = 42;
  } else {
    snprintf(rest_line, sizeof rest_line, "%s%s%s%s%s%s", sep, ms_str, sep, aud_str, sep, tail_str);
    int full_tw = dp_font_measure(DP_FONT_11, fps_str) + dp_font_measure(DP_FONT_11, rest_line);
    w = full_tw + 16;
    if (w < 248) w = 248;
    if (w > DP_PERF_HUD_MAX_W) w = DP_PERF_HUD_MAX_W;
    h = 26;
  }
  if (w > cap_w) w = cap_w;
  if (h > cap_h) h = cap_h;

  /* Direct straight-alpha scrim (#050a24 at 82% = alpha 209) + 1px notched border */
  uint32_t scrim = DP_TOK_RGBA8888(DP_TOK_NIGHT_R, DP_TOK_NIGHT_G, DP_TOK_NIGHT_B, 209u);
  uint32_t border = DP_TOK_RGBA(DP_TOK_DARK_LINE);
  uint32_t ink = DP_TOK_RGBA(DP_TOK_DARK_INK); /* #eef4ff: >12:1 contrast over any game pixel */
  int healthy = (fps >= target * 0.975f) ? 1 : 0;
  uint32_t fps_col = healthy ? DP_TOK_RGBA(DP_TOK_DARK_OK) : DP_TOK_RGBA(DP_TOK_DARK_WARN);

  memset(pixels, 0, (size_t)w * (size_t)h * sizeof(uint32_t));
  for (int y = 1; y < h - 1; y++) {
    uint32_t *row = pixels + (size_t)y * (size_t)w;
    row[0] = border;
    for (int x = 1; x < w - 1; x++) row[x] = scrim;
    row[w - 1] = border;
  }
  for (int x = 1; x < w - 1; x++) {
    pixels[x] = border;
    pixels[(size_t)(h - 1) * (size_t)w + (size_t)x] = border;
  }

  if (mode == DP_PERF_HUD_FPS) {
    int fw = dp_font_measure(DP_FONT_11, fps_str);
    int fx = (w > fw) ? (w - fw) / 2 : 4;
    dp_font_draw_clipped(pixels, w, h, fx, text_y(0, h, DP_FONT_11), w - 8, DP_FONT_11, fps_col, fps_str);
  } else if (!compact) {
    int x = 8;
    int ty = text_y(0, h, DP_FONT_11);
    dp_font_draw_clipped(pixels, w, h, x, ty, w - 16, DP_FONT_11, fps_col, fps_str);
    x += dp_font_measure(DP_FONT_11, fps_str);
    if (x < w - 8) {
      dp_font_draw_clipped(pixels, w, h, x, ty, (w - 8) - x, DP_FONT_11, ink, rest_line);
    }
  } else {
    char row1_rest[40], row2[72];
    snprintf(row1_rest, sizeof row1_rest, "%s%s", sep, ms_str);
    snprintf(row2, sizeof row2, "%s%s%s", aud_str, sep, tail_str);
    int x = 8;
    int ty1 = text_y(4, 16, DP_FONT_11);
    dp_font_draw_clipped(pixels, w, h, x, ty1, w - 16, DP_FONT_11, fps_col, fps_str);
    x += dp_font_measure(DP_FONT_11, fps_str);
    if (x < w - 8) {
      dp_font_draw_clipped(pixels, w, h, x, ty1, (w - 8) - x, DP_FONT_11, ink, row1_rest);
    }
    dp_font_draw_clipped(pixels, w, h, 8, text_y(22, 16, DP_FONT_11), w - 16, DP_FONT_11, ink, row2);
  }

  if (out_frame) {
    out_frame->pixels = pixels;
    out_frame->width = w;
    out_frame->height = h;
    out_frame->stride_pixels = w;
  }
  return 1;
}

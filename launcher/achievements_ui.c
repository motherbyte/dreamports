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
#include "font.h"
#include "tokens.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RGBA_COL(r, g, b) \
  (0xFF000000u | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))

#define TROPHY_GOLD_LIGHT RGBA_COL(212, 146, 0)
#define TROPHY_GOLD_HIGHLIGHT RGBA_COL(255, 210, 63)

#define TITLE_LINE 32
#define LABEL_LINE 20
#define DESC_GAP 4
#define DESC_LINE 20
#define WHEEL_STEP 48
#define MAX_ORDERED 512

typedef struct ach_entry {
  int orig_idx;
  int earned;
  int64_t ts;
} ach_entry;

typedef struct ach_layout {
  int w, h;
  int top_h, bot_h;
  int band_y, band_h;
  int x0, cw;
  int list_x, list_w;
  int title_y;
  int sum_y, sum_h;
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

static void compute_layout(const dp_achievements_ui *ui, ach_layout *lay) {
  int w = (ui && ui->vp_w > 0) ? ui->vp_w : DP_ACHIEVEMENTS_UI_WIDTH;
  int h = (ui && ui->vp_h > 0) ? ui->vp_h : DP_ACHIEVEMENTS_UI_HEIGHT;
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
  if (lay->band_h < 60) lay->band_h = 60;

  int col_w = w < DP_TOK_COL_MAX_W ? w : DP_TOK_COL_MAX_W;
  int pad = phone ? DP_TOK_COL_PAD_PHONE_X : DP_TOK_COL_PAD_X;
  lay->x0 = (w - col_w) / 2 + pad;
  lay->cw = col_w - 2 * pad;
  lay->list_x = lay->x0 + 2;
  lay->list_w = lay->cw - 4;

  lay->title_y = compact ? 12 : (phone ? 22 : 30);
  lay->sum_y = lay->title_y + TITLE_LINE + (compact ? 12 : 24);
  lay->sum_h = 14 + LABEL_LINE + 8 + 10 + 16; /* .achievements: padding 14 16 16, head 20, gap 8, bar 10 */

  lay->list_band_y = lay->band_y + lay->sum_y + lay->sum_h + 2;
  lay->list_band_h = (h - lay->bot_h) - lay->list_band_y;
  if (lay->list_band_h < 40) lay->list_band_h = 40;

  lay->group_gap = compact ? 14 : 22;
  lay->row_pad = compact ? DP_TOK_ROW_PAD_Y_COMPACT : ((w >= 700 && h <= 820) ? DP_TOK_ROW_PAD_Y_TIGHT : DP_TOK_ROW_PAD_Y);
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
    dp_achievements_format_date(e->ts, r->date, sizeof r->date);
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
    y = lay->group_gap + lay->head_h + 24;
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
  y += 28;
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

static void clamp_state(dp_achievements_ui *ui, const ach_layout *lay, const int *heights, int total, int earned_n,
                        int locked_n) {
  if (!ui) return;
  int content_h = compute_content_height(lay, heights, earned_n, locked_n);
  int max_scroll = content_h - lay->list_band_h;
  if (max_scroll < 0) max_scroll = 0;
  ui->max_scroll = max_scroll;
  if (total <= 0) {
    ui->selected = 0;
    ui->scroll = 0;
    return;
  }
  if (ui->selected < 0) ui->selected = 0;
  if (ui->selected >= total) ui->selected = total - 1;
  if (ui->scroll < 0) ui->scroll = 0;
  if (ui->scroll > max_scroll) ui->scroll = max_scroll;
}

static void ensure_selected_visible(dp_achievements_ui *ui, const ach_layout *lay, const int *heights, int total,
                                    int earned_n) {
  if (!ui || total <= 0 || ui->focus_back) return;
  if (ui->selected == 0) {
    ui->scroll = 0;
    return;
  }
  int ry = row_y_for_index(lay, heights, earned_n, ui->selected);
  int top = ry - 8;
  int bot = ry + heights[ui->selected] + 12;
  if (top < ui->scroll) ui->scroll = top;
  if (bot > ui->scroll + lay->list_band_h) ui->scroll = bot - lay->list_band_h;
  if (ui->scroll < 0) ui->scroll = 0;
  if (ui->scroll > ui->max_scroll) ui->scroll = ui->max_scroll;
}

void dp_achievements_ui_init(dp_achievements_ui *ui) {
  if (!ui) return;
  memset(ui, 0, sizeof *ui);
  ui->prev_mouse_x = -1;
  ui->prev_mouse_y = -1;
  ui->hover_x = -1;
  ui->hover_y = -1;
  ui->theme_pref = DP_THEME_SYSTEM;
  ui->theme_mode = DP_THEME_MODE_LIGHT;
  ui->logo_pose = DP_LOGO_POSE_LEAP;
  ui->logo_colour = DP_LOGO_COLOUR_DEEP;
}

void dp_achievements_ui_free(dp_achievements_ui *ui) {
  if (!ui) return;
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

int dp_achievements_ui_scroll_pixels(dp_achievements_ui *ui, const dp_catalog_game *game, int dy) {
  if (!ui || !game || dy == 0) return 0;
  ach_layout lay;
  compute_layout(ui, &lay);
  ach_entry order[MAX_ORDERED];
  int earned_n = 0, locked_n = 0;
  int total = build_order(game, NULL, order, MAX_ORDERED, &earned_n, &locked_n);
  int heights[MAX_ORDERED];
  measure_rows(&lay, game, order, total, heights);
  clamp_state(ui, &lay, heights, total, earned_n, locked_n);
  if (ui->max_scroll <= 0) return 0;
  int next = ui->scroll + dy;
  if (next < 0) next = 0;
  if (next > ui->max_scroll) next = ui->max_scroll;
  if (next == ui->scroll) return 0;
  ui->scroll = next;
  return 1;
}

int dp_achievements_ui_scroll_wheel(dp_achievements_ui *ui, const dp_catalog_game *game, int wheel_y) {
  if (wheel_y == 0) return 0;
  return dp_achievements_ui_scroll_pixels(ui, game, wheel_y < 0 ? WHEEL_STEP : -WHEEL_STEP);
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
  dp_ui_view_anim_begin_open(&ui->view_anim, underlay, w, h, motion);
}

void dp_achievements_ui_begin_close(dp_achievements_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  dp_ui_view_anim_begin_close(&ui->view_anim, motion);
}

void dp_achievements_ui_tick(dp_achievements_ui *ui, uint32_t dt_ms) {
  if (!ui) return;
  ui->anim_ms += (uint64_t)dt_ms;
  dp_ui_view_anim_tick(&ui->view_anim, dt_ms);
}

int dp_achievements_ui_close_done(const dp_achievements_ui *ui) {
  return ui ? dp_ui_view_anim_close_done(&ui->view_anim) : 1;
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
      dp_ui_draw_outline(lband, W, LH, lay->list_x + 2, at + oy + 2, lay->list_w - 4, row_h - 4, 0, 2, pal->blue);
    }

    /* the trophy stands in the middle of the words beside it, and on a narrow screen the day goes in a line of its
       own under them, so the trophy stays beside the name and description */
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

void dp_achievements_ui_render(
  dp_achievements_ui *ui,
  const dp_catalog_game *game,
  const dp_achievements_store *store,
  dp_frame *out_frame
) {
  if (!ui) return;
  int W = 0, H = 0;
  uint32_t *fb = ach_fb(ui, &W, &H);
  ach_layout lay;
  compute_layout(ui, &lay);

  ach_entry order[MAX_ORDERED];
  int earned_n = 0, locked_n = 0;
  int total = build_order(game, store, order, MAX_ORDERED, &earned_n, &locked_n);
  int heights[MAX_ORDERED];
  measure_rows(&lay, game, order, total, heights);
  clamp_state(ui, &lay, heights, total, earned_n, locked_n);

  const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);
  if (ui->labels_bg && ui->labels_draw) {
    int cw = ui->labels_card_w > 0 ? ui->labels_card_w : (W * 44) / 100;
    int ry = ui->labels_row_y > 0 ? ui->labels_row_y : H / 2;
    ui->labels_draw(ui->labels_bg, fb, W, H, cw, ry, pal, ui->theme_mode,
                    ui->motion, ui->anim_ms, 1,
                    (ui->vp_w > 0 && ui->vp_h > 0) ? &ui->bg_cache : NULL);
  } else {
    dp_ui_draw_page_bg(fb, W, H, pal, ui->theme_mode, (ui->vp_w > 0 && ui->vp_h > 0) ? &ui->bg_cache : NULL);
  }

  uint32_t *dst = dp_ui_view_anim_begin_frame(&ui->view_anim, fb, W, H);
  if (dst) {
    /* Fixed header (.ach-top) inside band */
    uint32_t *band = dst + (size_t)lay.band_y * (size_t)W;
    int BH = lay.band_h;
    if (lay.band_y + BH > H) BH = H - lay.band_y;

    const char *title = (game && game->title[0]) ? game->title : "Trophies";
    dp_font_draw_clipped(band, W, BH, lay.x0, text_y(lay.title_y, TITLE_LINE, DP_FONT_24),
                         lay.cw, DP_FONT_24, pal->ink, title);

    dp_game_status status = DP_GAME_STATUS_NONE;
    if (game && game->achievements && total > 0) {
      status = store && game->module_achievements
        ? dp_achievements_game_status(store, game->game_id, game->module_achievements, (uint32_t)total)
        : game->achievement_status;
    }

    /* Summary card (.achievements) */
    dp_ui_draw_notched_box(band, W, BH, lay.list_x, lay.sum_y, lay.list_w, lay.sum_h, pal->paper, pal->line, 2);
    int head_y = lay.sum_y + 14;
    dp_font_draw(band, W, BH, lay.list_x + 16, text_y(head_y, LABEL_LINE, DP_FONT_15),
                 DP_FONT_15, pal->ink, "Achievements");
    if (status == DP_GAME_STATUS_MASTERED || status == DP_GAME_STATUS_BEATEN) {
      const char *lbl = status == DP_GAME_STATUS_MASTERED ? "Mastered" : "Beaten";
      uint32_t bg = status == DP_GAME_STATUS_MASTERED ? TROPHY_GOLD_HIGHLIGHT : pal->ok;
      uint32_t fg = status == DP_GAME_STATUS_MASTERED ? 0xFF38170Au : pal->on_act;
      int bw = dp_font_measure(DP_FONT_13_5, lbl) + 14;
      int bx = lay.list_x + 16 + dp_font_measure(DP_FONT_15, "Achievements") + 12;
      dp_ui_draw_notched_box(band, W, BH, bx, head_y, bw, 20, bg, bg, 1);
      dp_font_draw(band, W, BH, bx + 7, text_y(head_y, 20, DP_FONT_13_5), DP_FONT_13_5, fg, lbl);
    }
    char cnt[48];
    snprintf(cnt, sizeof cnt, "%d / %d", earned_n, total);
    int cnt_w = dp_font_measure(DP_FONT_13_5, cnt);
    dp_font_draw(band, W, BH, lay.list_x + lay.list_w - 16 - cnt_w,
                 text_y(head_y, LABEL_LINE, DP_FONT_13_5), DP_FONT_13_5, pal->dim, cnt);

    /* 10px .meter-bar.ach-bar */
    int bar_x = lay.list_x + 16;
    int bar_y = head_y + LABEL_LINE + 8;
    int bar_w = lay.list_w - 32;
    dp_ui_fill_rect(band, W, BH, bar_x, bar_y, bar_w, 10, pal->line);
    if (total > 0 && earned_n > 0) {
      int fill_w = (int)(((uint64_t)bar_w * (uint64_t)earned_n) / (uint64_t)total);
      if (fill_w < 2) fill_w = 2;
      dp_ui_fill_rect(band, W, BH, bar_x, bar_y, fill_w, 10, pal->blue);
    }

    /* Scrollable list band below .ach-top, with 20px top / 36px bottom soft mask (.card-achievements .card-body) */
    uint32_t *lband = dst + (size_t)lay.list_band_y * (size_t)W;
    int LH = lay.list_band_h;
    if (lay.list_band_y + LH > H) LH = H - lay.list_band_y;
    int fade_x = lay.list_x - 2;
    int fade_w = lay.list_w + 4;
    int use_fade = (ui->vp_w > 0 && ui->vp_h > 0);
    if (use_fade) dp_ui_fade_capture(&ui->fade_buf, dst, W, H, fade_x, lay.list_band_y, fade_w, LH,
                                     DP_TOK_FADE_TROPHIES_TOP_PX, DP_TOK_FADE_TROPHIES_BOT_PX);

    int oy = -ui->scroll;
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
    if (use_fade) dp_ui_fade_apply(&ui->fade_buf, dst, W, H, fade_x, lay.list_band_y, fade_w, LH,
                                   DP_TOK_FADE_TROPHIES_TOP_PX, DP_TOK_FADE_TROPHIES_BOT_PX);

    /* Top bar corners: dolphin logo and sound status button */
    dp_mark_draw(dst, W, H, DP_TOK_BAR_MARK_X, (lay.top_h - DP_TOK_BAR_MARK_PX) / 2, DP_TOK_BAR_MARK_PX,
                 ui->logo_pose, ui->logo_colour, ui->theme_mode, 1);
    dp_ui_status_box st = lay.status;
    int st_hov = point_in_box(ui->hover_x, ui->hover_y, st.x, st.y, st.w, st.h);
    if (st_hov && ui->mouse_down) st.y += 2;
    dp_ui_draw_status_for(dst, W, H, &st, lay.top_h, ui->menu_sounds, st_hov, ui->input_mode, pal);

    /* Bottom-left ViewBar corner */
    int back_hov = point_in_box(ui->hover_x, ui->hover_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h);
    int back_dy = (back_hov && ui->mouse_down) ? 2 : 0;
    dp_ui_draw_corner_for(dst, W, H, lay.back_x, lay.corner_y + back_dy, lay.back_w, lay.corner_h,
                          DP_HINT_BACK, ui->input_mode, DP_ICON_BACK, pal->ink, back_hov, pal->line, pal);
    if (ui->keyed && ui->focus_back) {
      dp_ui_draw_outline(dst, W, H, lay.back_x + 2, lay.corner_y + back_dy + 2, lay.back_w - 4, lay.corner_h - 4, 4, 2, pal->blue);
    }

    dp_ui_view_anim_end_frame(&ui->view_anim, fb, W, H, lay.top_h, lay.bot_h);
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
  if (mouse_x >= 0 && mouse_y >= 0) {
    ui->hover_x = mouse_x;
    ui->hover_y = mouse_y;
  }
  if (ui_keys) ui->keyed = 1;
  if (mouse_clicked) ui->keyed = 0;

  ach_layout lay;
  compute_layout(ui, &lay);
  ach_entry order[MAX_ORDERED];
  int earned_n = 0, locked_n = 0;
  int total = build_order(game, NULL, order, MAX_ORDERED, &earned_n, &locked_n);
  int heights[MAX_ORDERED];
  measure_rows(&lay, game, order, total, heights);
  clamp_state(ui, &lay, heights, total, earned_n, locked_n);

  int mouse_moved = (mouse_x != ui->prev_mouse_x || mouse_y != ui->prev_mouse_y);
  ui->prev_mouse_x = mouse_x;
  ui->prev_mouse_y = mouse_y;

  if (ui_keys & DP_UI_THEME) return DP_ACHIEVEMENTS_ACT_THEME;
  if (ui_keys & DP_UI_SOUND) return DP_ACHIEVEMENTS_ACT_SOUND;
  if (ui_keys & DP_UI_BACK) return DP_ACHIEVEMENTS_ACT_BACK;

  if ((mouse_moved || mouse_clicked) && mouse_x >= 0 && mouse_y >= 0) {
    if (point_in_box(mouse_x, mouse_y, lay.status.x, lay.status.y, lay.status.w, lay.status.h)) {
      if (mouse_clicked) return DP_ACHIEVEMENTS_ACT_SOUND;
    } else if (point_in_box(mouse_x, mouse_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h)) {
      ui->focus_back = 1;
      if (mouse_clicked) return DP_ACHIEVEMENTS_ACT_BACK;
    } else if (total > 0 && mouse_y >= lay.list_band_y && mouse_y < lay.list_band_y + lay.list_band_h) {
      int py = mouse_y - lay.list_band_y + ui->scroll;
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
    if (ui->focus_back) {
      ui->focus_back = 0;
    } else if (ui->selected > 0) {
      ui->selected--;
    } else {
      ui->focus_back = 1;
    }
    ensure_selected_visible(ui, &lay, heights, total, earned_n);
  } else if (ui_keys & DP_UI_DOWN) {
    if (ui->focus_back) {
      ui->focus_back = 0;
      ui->selected = 0;
    } else if (total > 0 && ui->selected + 1 < total) {
      ui->selected++;
    } else {
      ui->focus_back = 1;
    }
    ensure_selected_visible(ui, &lay, heights, total, earned_n);
  } else if (ui_keys & DP_UI_HOME) {
    ui->focus_back = 0;
    ui->selected = 0;
    ui->scroll = 0;
  } else if (ui_keys & DP_UI_END) {
    if (total > 0) {
      ui->focus_back = 0;
      ui->selected = total - 1;
      ensure_selected_visible(ui, &lay, heights, total, earned_n);
    }
  } else if (ui_keys & DP_UI_ACTIVATE) {
    if (ui->focus_back) return DP_ACHIEVEMENTS_ACT_BACK;
  }
  return DP_ACHIEVEMENTS_ACT_NONE;
}

void dp_achievements_render_toast(
  const char *title,
  dp_theme_mode mode,
  uint32_t *pixels,
  int width,
  int height,
  dp_frame *out_frame
) {
  if (!pixels || width <= 0 || height <= 0) return;
  const dp_theme_palette *pal = dp_theme_palette_for(mode);
  dp_ui_fill_rect(pixels, width, height, 0, 0, width, height, pal->paper);
  dp_ui_draw_notched_box(pixels, width, height, 0, 0, width, height, pal->paper, TROPHY_GOLD_LIGHT, 2);
  dp_ui_draw_trophy(pixels, width, height, 10, (height - DP_UI_TROPHY_H * 2) / 2, 2, 1);
  dp_font_draw_clipped(pixels, width, height, 42, 6, width - 50, DP_FONT_SM,
                       TROPHY_GOLD_LIGHT, "Achievement unlocked");
  dp_font_draw_clipped(pixels, width, height, 42, 22, width - 50, DP_FONT_MD,
                       pal->ink, title ? title : "");
  if (out_frame) {
    out_frame->pixels = pixels;
    out_frame->width = width;
    out_frame->height = height;
    out_frame->stride_pixels = width;
  }
}

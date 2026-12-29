/*
 * Interactive pixel-font split-pane Asset Viewer UI for the Dreamports native
 * launcher, matching the newer layout (24px title, dolphin logo and sound button
 * in the top bar, Back in the bottom bar, keyed focus rings, and no Theme pill
 * or scrollbar). Renders at native window resolution with zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "viewer_ui.h"
#include "font.h"
#include "tokens.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TITLE_LINE 32
#define SUB_LINE 20
#define LABEL_LINE 20

typedef struct viewer_layout {
  int w, h;
  int top_h, bot_h;
  int col_x, col_w;
  int title_y, sub_y;
  int body_y, body_h;
  int rail_x, rail_w;
  int part_row_h, vis_parts;
  int det_x, det_w;
  int fact_row_h;
  int snd_row_h, vis_sounds;
  int zoom_x, zoom_y, zoom_w, zoom_h;
  int pal_x, pal_w;
  int pg_prev_x, pg_next_x, pg_btn_w;
  int canvas_x, canvas_y, canvas_w, canvas_h;
  int pick_x, pick_y, pick_w, pick_h;
  int note_y;
  int corner_y, corner_h, back_x, back_w;
  dp_ui_status_box status;
  /* on a phone the list of parts stands above the details, each panel with its own top and height */
  int stacked;
  int rail_y, rail_h;
  int det_y, det_h;
  /* a fact's name over its value at 520 px or less (.assets-facts) */
  int facts_one_col;
  /* the picture's buttons on a line of their own, under its name, when the name doesn't fit beside them */
  int pic_row2;
} viewer_layout;

static int point_in_box(int x, int y, int bx, int by, int bw, int bh) {
  return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

static int text_y(int line_y, int line_h, dp_font_style style) {
  return line_y + dp_font_line_top(style, line_h);
}

/* How high a run of words stands in lines `line` high, wrapped to `max_w`; one long word breaks where it must. */
static int words_h(dp_font_style style, int line, int max_w, const char *words) {
  if (!words || !words[0] || max_w <= 0) return 0;
  int gap = line - dp_font_line_height(style);
  if (gap < 0) gap = 0;
  int h = dp_font_draw_wrapped(NULL, 0, 0, 0, 0, max_w, 0, gap, style, 0, words);
  return h > 0 ? h + gap : 0;
}

static int draw_words(uint32_t *fb, int W, int H, int x, int line_y, int line, int max_w, dp_font_style style,
                      uint32_t rgba, const char *words) {
  int gap = line - dp_font_line_height(style);
  if (gap < 0) gap = 0;
  int h = dp_font_draw_wrapped(fb, W, H, x, text_y(line_y, line, style), max_w, 0, gap, style, rgba, words);
  return h > 0 ? h + gap : 0;
}

static const dp_viewer_picture *current_picture(const dp_viewer_ui *ui, const dp_viewer_doc *doc) {
  if (!ui || !doc || ui->part_idx < 0 || (uint32_t)ui->part_idx >= doc->part_count) return NULL;
  const dp_viewer_part *cur = &doc->parts[ui->part_idx];
  if (cur->kind != DP_VIEWER_PART_PICTURE || cur->pic_index >= doc->picture_count) return NULL;
  return &doc->pictures[cur->pic_index];
}

static void picture_info(const dp_viewer_picture *pic, char *out, size_t size) {
  snprintf(out, size, "%s (%dx%d)", pic->title, pic->width, pic->height);
}

static uint32_t *viewer_fb(dp_viewer_ui *ui, int *out_w, int *out_h) {
  int w = (ui->vp_w > 0) ? ui->vp_w : DP_VIEWER_UI_WIDTH;
  int h = (ui->vp_h > 0) ? ui->vp_h : DP_VIEWER_UI_HEIGHT;
  if (w == DP_VIEWER_UI_WIDTH && h == DP_VIEWER_UI_HEIGHT) {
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
      *out_w = DP_VIEWER_UI_WIDTH;
      *out_h = DP_VIEWER_UI_HEIGHT;
      return ui->pixels;
    }
    ui->dyn_cap = need;
  }
  *out_w = w;
  *out_h = h;
  return ui->dyn_pixels;
}

static void compute_layout(const dp_viewer_ui *ui, const dp_viewer_doc *doc, viewer_layout *lay) {
  int w = (ui && ui->vp_w > 0) ? ui->vp_w : DP_VIEWER_UI_WIDTH;
  int h = (ui && ui->vp_h > 0) ? ui->vp_h : DP_VIEWER_UI_HEIGHT;
  memset(lay, 0, sizeof *lay);
  lay->w = w;
  lay->h = h;

  int narrow = w < DP_TOK_BP_NARROW_W;
  int phone = w <= DP_TOK_BP_PHONE_W;
  int compact = h < 500;
  lay->top_h = narrow ? DP_TOK_TOP_BAR_NARROW_H : DP_TOK_TOP_BAR_H;
  lay->bot_h = narrow ? DP_TOK_BOT_BAR_NARROW_H : DP_TOK_BOT_BAR_H;
  lay->corner_h = DP_TOK_CORNER_H;
  lay->corner_y = h - lay->bot_h + (lay->bot_h - lay->corner_h) / 2;
  lay->back_x = DP_TOK_COL_PAD_NARROW_X;
  dp_ui_input_mode imode = ui ? ui->input_mode : DP_UI_INPUT_KEYS;
  lay->back_w = dp_ui_corner_width_for(DP_HINT_BACK, imode);
  dp_ui_status_layout_for(w, lay->top_h, ui ? ui->pad_connected : 0, imode, &lay->status);

  int pad = phone ? DP_TOK_COL_PAD_PHONE_X : DP_TOK_COL_PAD_X;
  int outer_w = w < 1088 ? w : 1088;
  lay->col_w = outer_w - 2 * pad;
  if (lay->col_w < 280) lay->col_w = 280;
  lay->col_x = (w - lay->col_w) / 2;

  lay->title_y = lay->top_h + (compact ? 10 : 22);
  lay->sub_y = lay->title_y + TITLE_LINE + 4;
  lay->body_y = lay->sub_y + SUB_LINE + (compact ? 10 : 18);
  lay->body_h = (h - lay->bot_h) - DP_TOK_COL_PAD_X - lay->body_y;
  if (lay->body_h < 140) lay->body_h = 140;
  lay->note_y = lay->body_y + lay->body_h + 6;

  lay->rail_x = lay->col_x + 2;
  lay->rail_w = (w >= 900) ? 216 : 156;
  lay->part_row_h = compact ? 34 : 42;
  lay->stacked = w < DP_TOK_BP_NARROW_W;
  if (lay->stacked) {
    /* the list takes the column's width and as many rows as it has parts, keeping 200 px for the details under
       it, and scrolls past what fits */
    int parts = (doc && doc->part_count > 0u) ? (int)doc->part_count : 1;
    int fit = (lay->body_h - 16 - 200 - 10) / lay->part_row_h;
    if (fit < 2) fit = 2;
    lay->rail_w = lay->col_w - 4;
    lay->vis_parts = parts < fit ? parts : fit;
    lay->rail_y = lay->body_y;
    lay->rail_h = lay->vis_parts * lay->part_row_h + 10;
    lay->det_x = lay->rail_x;
    lay->det_w = lay->rail_w;
    lay->det_y = lay->rail_y + lay->rail_h + 16;
    lay->det_h = lay->body_y + lay->body_h - lay->det_y;
    if (lay->det_h < 120) lay->det_h = 120;
  } else {
    lay->vis_parts = (lay->body_h - 16) / lay->part_row_h;
    if (lay->vis_parts < 3) lay->vis_parts = 3;
    lay->rail_y = lay->body_y;
    lay->rail_h = lay->body_h;
    lay->det_x = lay->rail_x + lay->rail_w + 16;
    lay->det_w = (lay->col_x + lay->col_w - 2) - lay->det_x;
    if (lay->det_w < 180) lay->det_w = 180;
    lay->det_y = lay->body_y;
    lay->det_h = lay->body_h;
  }

  lay->fact_row_h = compact ? 30 : 40;
  lay->facts_one_col = w <= 520;

  lay->snd_row_h = compact ? 44 : 54;
  lay->vis_sounds = (lay->det_h - 46) / lay->snd_row_h;
  if (lay->vis_sounds < 2) lay->vis_sounds = 2;

  lay->zoom_y = lay->det_y + 12;
  lay->zoom_h = 28;
  lay->zoom_w = 102;
  lay->pg_btn_w = 26;
  lay->pg_next_x = lay->det_x + lay->det_w - 16 - lay->pg_btn_w;
  lay->pg_prev_x = lay->pg_next_x - 44 - lay->pg_btn_w;
  lay->pal_w = 116;
  lay->pal_x = lay->pg_prev_x - 8 - lay->pal_w;
  lay->zoom_x = lay->pal_x - 8 - lay->zoom_w;
  const dp_viewer_picture *pic = current_picture(ui, doc);
  char info[80] = "";
  if (pic) picture_info(pic, info, sizeof info);
  int beside = lay->zoom_x - (lay->det_x + 22);
  lay->pic_row2 = beside < 160 || dp_font_measure(DP_FONT_13_5, info) > beside;
  if (lay->pic_row2) {
    /* the name wraps across the panel, and the zoom starts the line under it, the palette after it and the pages
       at its end, the palette giving up width before anything leaves the panel */
    int title_h = LABEL_LINE;
    int th = words_h(DP_FONT_13_5, LABEL_LINE, lay->det_w - 32, info);
    if (th > title_h) title_h = th;
    lay->zoom_y = lay->det_y + 12 + title_h + 8;
    lay->zoom_x = lay->det_x + 16;
    lay->pal_x = lay->zoom_x + lay->zoom_w + 8;
    if (lay->pal_x + lay->pal_w > lay->pg_prev_x - 8) lay->pal_w = lay->pg_prev_x - 8 - lay->pal_x;
    if (lay->pal_w < 0) lay->pal_w = 0;
  }

  lay->canvas_x = lay->det_x + DP_TOK_ROW_PAD_X;
  lay->canvas_y = lay->zoom_y + lay->zoom_h + DP_TOK_ITEM_GAP;
  lay->canvas_w = lay->det_w - DP_TOK_ROW_PAD_X * 2;
  lay->canvas_h = lay->det_y + lay->det_h - DP_TOK_ROW_PAD_X - lay->canvas_y;
  if (lay->canvas_h < 60) lay->canvas_h = 60;

  lay->pick_w = 188;
  lay->pick_h = compact ? 34 : 40;
  lay->pick_x = lay->col_x + 24;
  lay->pick_y = lay->body_y + (compact ? 86 : 108);
}

/* A fact's name and value side by side, or its name over its value at 520 px or less; the value wraps, a long one
   breaking anywhere (.assets-facts dd), and the row grows 20 px for each line after the first. */
static int fact_key_w(const viewer_layout *lay) {
  return (lay->det_w > 460) ? 156 : 112;
}

static int fact_val_x(const viewer_layout *lay) {
  return lay->facts_one_col ? lay->det_x + 16 : lay->det_x + 24 + fact_key_w(lay);
}

static int fact_val_w(const viewer_layout *lay) {
  return lay->facts_one_col ? lay->det_w - 32 : lay->det_w - fact_key_w(lay) - 40;
}

static int fact_h(const viewer_layout *lay, const dp_viewer_fact *f) {
  int vh = words_h(DP_FONT_13_5, LABEL_LINE, fact_val_w(lay), f->value);
  if (vh < LABEL_LINE) vh = LABEL_LINE;
  return (lay->fact_row_h - LABEL_LINE) + (lay->facts_one_col ? LABEL_LINE : 0) + vh;
}

/* the facts stand from 36 px under the panel's top to 8 px above its bottom */
static int facts_room(const viewer_layout *lay) {
  return lay->det_h - 36 - 8;
}

/* the furthest the facts scroll: the first fact from which every one after it fits */
static int fact_scroll_max(const dp_viewer_doc *doc, const viewer_layout *lay) {
  int used = 0;
  for (int i = (int)doc->fact_count - 1; i >= 0; i--) {
    used += fact_h(lay, &doc->facts[i]);
    if (used > facts_room(lay)) return (i + 1 < (int)doc->fact_count) ? i + 1 : i;
  }
  return 0;
}

static void clamp_state(dp_viewer_ui *ui, const dp_viewer_doc *doc, const viewer_layout *lay) {
  if (!ui) return;
  if (ui->zoom != 1 && ui->zoom != 2 && ui->zoom != 4) ui->zoom = 2;
  if (!doc || doc->part_count == 0u) {
    ui->part_idx = 0;
    ui->part_scroll = 0;
    ui->fact_scroll = 0;
    ui->sound_idx = 0;
    ui->sound_scroll = 0;
    return;
  }
  int cnt = (int)doc->part_count;
  if (ui->part_idx < 0) ui->part_idx = 0;
  if (ui->part_idx >= cnt) ui->part_idx = cnt - 1;
  if (ui->lists_free) {
    if (ui->part_scroll > cnt - lay->vis_parts) ui->part_scroll = cnt - lay->vis_parts;
  } else {
    if (ui->part_idx < ui->part_scroll) ui->part_scroll = ui->part_idx;
    if (ui->part_idx >= ui->part_scroll + lay->vis_parts) ui->part_scroll = ui->part_idx - lay->vis_parts + 1;
  }
  if (ui->part_scroll < 0) ui->part_scroll = 0;

  int max_facts = fact_scroll_max(doc, lay);
  if (ui->fact_scroll < 0) ui->fact_scroll = 0;
  if (ui->fact_scroll > max_facts) ui->fact_scroll = max_facts;

  if (doc->sound_count == 0u) {
    ui->sound_idx = 0;
    ui->sound_scroll = 0;
  } else {
    int scnt = (int)doc->sound_count;
    if (ui->sound_idx < 0) ui->sound_idx = 0;
    if (ui->sound_idx >= scnt) ui->sound_idx = scnt - 1;
    if (ui->lists_free) {
      if (ui->sound_scroll > scnt - lay->vis_sounds) ui->sound_scroll = scnt - lay->vis_sounds;
    } else {
      if (ui->sound_idx < ui->sound_scroll) ui->sound_scroll = ui->sound_idx;
      if (ui->sound_idx >= ui->sound_scroll + lay->vis_sounds) ui->sound_scroll = ui->sound_idx - lay->vis_sounds + 1;
    }
    if (ui->sound_scroll < 0) ui->sound_scroll = 0;
  }
}

/* The picture goes no further than its edges. */
static void clamp_picture(dp_viewer_ui *ui, const dp_viewer_picture *pic, const viewer_layout *lay) {
  int max_x = pic->width * ui->zoom - (lay->canvas_w - 8);
  int max_y = pic->height * ui->zoom - (lay->canvas_h - 8);
  if (ui->pic_scroll_x > max_x) ui->pic_scroll_x = max_x;
  if (ui->pic_scroll_y > max_y) ui->pic_scroll_y = max_y;
  if (ui->pic_scroll_x < 0) ui->pic_scroll_x = 0;
  if (ui->pic_scroll_y < 0) ui->pic_scroll_y = 0;
}

int dp_viewer_ui_pull(dp_viewer_ui *ui, const dp_viewer_doc *doc, int landed, int from_x, int from_y, int dx, int dy) {
  if (!ui || !doc || doc->part_count == 0u) return 0;
  viewer_layout lay;
  compute_layout(ui, doc, &lay);
  if (landed) {
    ui->pull_rest = 0;
    ui->pull_on = point_in_box(from_x, from_y, lay.rail_x, lay.rail_y, lay.rail_w, lay.rail_h) ? 1
      : point_in_box(from_x, from_y, lay.det_x, lay.det_y, lay.det_w, lay.det_h) ? 2 : 0;
  }
  if (!ui->pull_on) return 0;
  if (dx == 0 && dy == 0) return 1;
  clamp_state(ui, doc, &lay);

  const int kind = doc->parts[ui->part_idx].kind;
  if (ui->pull_on == 2 && kind == DP_VIEWER_PART_PICTURE) {
    const dp_viewer_picture *pic = current_picture(ui, doc);
    if (!pic) return 0;
    const int was_x = ui->pic_scroll_x, was_y = ui->pic_scroll_y;
    ui->pic_scroll_x += dx;
    ui->pic_scroll_y += dy;
    clamp_picture(ui, pic, &lay);
    return ui->pic_scroll_x != was_x || ui->pic_scroll_y != was_y;
  }

  /* the lists go by whole rows, and a finger is owed what is left over */
  int *top, most, row_h = 0;
  if (ui->pull_on == 1) {
    top = &ui->part_scroll;
    most = (int)doc->part_count - lay.vis_parts;
    row_h = lay.part_row_h;
  } else if (kind == DP_VIEWER_PART_SOUNDS) {
    top = &ui->sound_scroll;
    most = (int)doc->sound_count - lay.vis_sounds;
    row_h = lay.snd_row_h;
  } else if (kind == DP_VIEWER_PART_FACTS) {
    top = &ui->fact_scroll;
    most = fact_scroll_max(doc, &lay);
  } else {
    return 0;
  }
  if (dy == 0) return 0;
  if (row_h) ui->lists_free = 1;
  ui->pull_rest += dy;
  while (*top < most) {
    const int h = row_h ? row_h : fact_h(&lay, &doc->facts[*top]);
    if (ui->pull_rest < h) break;
    ui->pull_rest -= h;
    ++*top;
  }
  while (*top > 0) {
    const int h = row_h ? row_h : fact_h(&lay, &doc->facts[*top - 1]);
    if (-ui->pull_rest < h) break;
    ui->pull_rest += h;
    --*top;
  }
  if ((*top >= most && ui->pull_rest > 0) || (*top == 0 && ui->pull_rest < 0)) {
    ui->pull_rest = 0; /* past either end nothing is owed: the way back starts at once */
    return 0;
  }
  return 1;
}

void dp_viewer_ui_init(dp_viewer_ui *ui, const dp_viewer_doc *doc) {
  if (!ui) return;
  memset(ui, 0, sizeof *ui);
  ui->zoom = 2;
  ui->playing_sound = -1;
  ui->palette_idx = doc ? doc->palette_idx : 2;
  ui->bpp_mode = doc ? doc->bpp_mode : 0;
  ui->offset_page = doc ? doc->offset_page : 0u;
  ui->prev_mouse_x = -1;
  ui->prev_mouse_y = -1;
  ui->hover_x = -1;
  ui->hover_y = -1;
  ui->theme_pref = DP_THEME_SYSTEM;
  ui->theme_mode = DP_THEME_MODE_LIGHT;
  ui->logo_pose = DP_LOGO_POSE_LEAP;
  ui->logo_colour = DP_LOGO_COLOUR_DEEP;
  viewer_layout lay;
  compute_layout(ui, doc, &lay);
  clamp_state(ui, doc, &lay);
}

void dp_viewer_ui_free(dp_viewer_ui *ui) {
  if (!ui) return;
  free(ui->dyn_pixels);
  ui->dyn_pixels = NULL;
  ui->dyn_cap = 0;
  dp_ui_bg_cache_free(&ui->bg_cache);
  dp_ui_view_anim_free(&ui->view_anim);
}

void dp_viewer_ui_set_viewport(dp_viewer_ui *ui, int w, int h) {
  if (!ui) return;
  if (w < 320) w = 320;
  if (h < 240) h = 240;
  ui->vp_w = w;
  ui->vp_h = h;
}

void dp_viewer_ui_set_theme(dp_viewer_ui *ui, dp_theme_pref pref, dp_theme_mode mode) {
  if (!ui) return;
  ui->theme_pref = pref;
  ui->theme_mode = mode;
}

void dp_viewer_ui_set_input_mode(dp_viewer_ui *ui, dp_ui_input_mode mode) {
  if (!ui) return;
  ui->input_mode = mode;
}

void dp_viewer_ui_set_bar(
  dp_viewer_ui *ui,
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

void dp_viewer_ui_set_note(dp_viewer_ui *ui, const char *note, int is_error) {
  if (!ui) return;
  snprintf(ui->note, sizeof ui->note, "%s", note ? note : "");
  ui->note_is_error = is_error ? 1 : 0;
}

void dp_viewer_ui_set_playing(dp_viewer_ui *ui, int sound_index) {
  if (!ui) return;
  ui->playing_sound = sound_index;
}

void dp_viewer_ui_set_mouse_down(dp_viewer_ui *ui, int mouse_down) {
  if (!ui) return;
  ui->mouse_down = mouse_down ? 1 : 0;
}

void dp_viewer_ui_begin_open(
  dp_viewer_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
) {
  if (!ui) return;
  dp_ui_view_anim_begin_open(&ui->view_anim, underlay, w, h, motion);
}

void dp_viewer_ui_begin_replace(dp_viewer_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  dp_ui_view_anim_begin_replace(&ui->view_anim, motion);
}

void dp_viewer_ui_begin_close(dp_viewer_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  dp_ui_view_anim_begin_close(&ui->view_anim, motion);
}

void dp_viewer_ui_tick(dp_viewer_ui *ui, uint32_t dt_ms) {
  if (!ui) return;
  dp_ui_view_anim_tick(&ui->view_anim, dt_ms);
}

int dp_viewer_ui_close_done(const dp_viewer_ui *ui) {
  return ui ? dp_ui_view_anim_close_done(&ui->view_anim) : 1;
}

static void render_picture_canvas(
  dp_viewer_ui *ui,
  const viewer_layout *lay,
  const dp_viewer_picture *pic,
  const dp_theme_palette *pal,
  uint32_t *fb
) {
  int vx = lay->canvas_x, vy = lay->canvas_y, vw = lay->canvas_w, vh = lay->canvas_h;
  dp_ui_draw_notched_box(fb, lay->w, lay->h, vx, vy, vw, vh, pal->card_dim, pal->line, 2);
  if (!pic || !pic->pixels || pic->width <= 0 || pic->height <= 0) {
    dp_font_draw(fb, lay->w, lay->h, vx + 16, text_y(vy + 16, LABEL_LINE, DP_FONT_15),
                 DP_FONT_15, pal->dim, "No picture decoded.");
    return;
  }

  int zoom = ui->zoom;
  int scaled_w = pic->width * zoom;
  int scaled_h = pic->height * zoom;
  clamp_picture(ui, pic, lay);

  int dst_x0 = (scaled_w < (vw - 8)) ? (vx + (vw - scaled_w) / 2) : (vx + 4);
  int dst_y0 = (scaled_h < (vh - 8)) ? (vy + (vh - scaled_h) / 2) : (vy + 4);
  int draw_w = scaled_w < (vw - 8) ? scaled_w : (vw - 8);
  int draw_h = scaled_h < (vh - 8) ? scaled_h : (vh - 8);

  for (int dy = 0; dy < draw_h; dy++) {
    int sy = (ui->pic_scroll_y + dy) / zoom;
    if (sy >= pic->height) break;
    uint32_t *out_row = fb + (dst_y0 + dy) * lay->w + dst_x0;
    const uint32_t *in_row = pic->pixels + (size_t)sy * (size_t)pic->width;
    for (int dx = 0; dx < draw_w; dx++) {
      int sx = (ui->pic_scroll_x + dx) / zoom;
      if (sx >= pic->width) break;
      out_row[dx] = in_row[sx];
    }
  }
}

void dp_viewer_ui_render(
  dp_viewer_ui *ui,
  const dp_viewer_doc *doc,
  dp_frame *out_frame
) {
  if (!ui) return;
  int W = 0, H = 0;
  uint32_t *fb = viewer_fb(ui, &W, &H);
  viewer_layout lay;
  compute_layout(ui, doc, &lay);
  clamp_state(ui, doc, &lay);

  const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);
  dp_ui_draw_page_bg(fb, W, H, pal, ui->theme_mode, (ui->vp_w > 0 && ui->vp_h > 0) ? &ui->bg_cache : NULL);

  uint32_t *dst = dp_ui_view_anim_begin_frame(&ui->view_anim, fb, W, H);
  if (dst) {
    dp_font_draw(dst, W, H, lay.col_x, text_y(lay.title_y, TITLE_LINE, DP_FONT_24),
                 DP_FONT_24, pal->ink, "Assets");
    const char *subtitle = (doc && doc->game_title[0]) ? doc->game_title : "Decoded in memory from your copy";
    dp_font_draw_clipped(dst, W, H, lay.col_x, text_y(lay.sub_y, SUB_LINE, DP_FONT_13_5),
                         lay.col_w, DP_FONT_13_5, pal->dim, subtitle);

    if (!doc || !doc->has_copy) {
      dp_ui_draw_notched_box(dst, W, H, lay.col_x + 2, lay.body_y, lay.col_w - 4, lay.body_h,
                             pal->paper, pal->line, 2);
      char hdr[320];
      snprintf(hdr, sizeof hdr, "Choose your %s file", (doc && doc->copy_label[0]) ? doc->copy_label : "game copy");
      dp_font_draw_clipped(dst, W, H, lay.col_x + 24, text_y(lay.body_y + 24, LABEL_LINE, DP_FONT_15),
                           lay.col_w - 48, DP_FONT_15, pal->ink, hdr);
      dp_font_draw_wrapped(dst, W, H, lay.col_x + 24, lay.body_y + 52, lay.col_w - 48, 2, 4,
                           DP_FONT_13_5, pal->dim,
                           "Pick a copy below or drop it onto this window. Nothing is extracted to disk.");

      int phov = point_in_box(ui->hover_x, ui->hover_y, lay.pick_x, lay.pick_y, lay.pick_w, lay.pick_h);
      int pdy = (phov && ui->mouse_down) ? 2 : 0;
      uint32_t pbg = phov ? pal->act : pal->sky;
      dp_ui_draw_notched_box(dst, W, H, lay.pick_x, lay.pick_y + pdy, lay.pick_w, lay.pick_h, pbg, pbg, 2);
      if (ui->keyed) {
        dp_ui_draw_outline(dst, W, H, lay.pick_x, lay.pick_y + pdy, lay.pick_w, lay.pick_h, 4, 2, pal->blue);
      }
      const char *plbl = "Choose copy";
      int plw = dp_font_measure(DP_FONT_15, plbl);
      dp_font_draw(dst, W, H, lay.pick_x + (lay.pick_w - plw) / 2,
                   text_y(lay.pick_y + pdy, lay.pick_h, DP_FONT_15),
                   DP_FONT_15, phov ? pal->on_act : 0xFF38170Au, plbl);
    } else {
      dp_ui_draw_notched_box(dst, W, H, lay.rail_x, lay.rail_y, lay.rail_w, lay.rail_h,
                             pal->paper, pal->line, 2);
      for (int row = 0; row < lay.vis_parts; row++) {
        int idx = ui->part_scroll + row;
        if (idx >= (int)doc->part_count) break;
        int ry = lay.rail_y + 8 + row * lay.part_row_h;
        int rh = lay.part_row_h - 6;
        int active = (idx == ui->part_idx);
        int hov = point_in_box(ui->hover_x, ui->hover_y, lay.rail_x + 8, ry, lay.rail_w - 16, rh);
        int rdy = (hov && ui->mouse_down) ? 2 : 0;
        uint32_t pbg = active ? pal->sky : (hov ? pal->hover : pal->paper);
        uint32_t pbd = active ? pal->sky : (hov ? pal->blue : pal->line);
        uint32_t pfg = active ? 0xFF38170Au : pal->ink;
        dp_ui_draw_notched_box(dst, W, H, lay.rail_x + 8, ry + rdy, lay.rail_w - 16, rh, pbg, pbd, 2);
        dp_font_draw_clipped(dst, W, H, lay.rail_x + 18, text_y(ry + rdy, rh, DP_FONT_13_5),
                             lay.rail_w - 36, DP_FONT_13_5, pfg, doc->parts[idx].title);
      }

      dp_ui_draw_notched_box(dst, W, H, lay.det_x, lay.det_y, lay.det_w, lay.det_h,
                             pal->paper, pal->line, 2);

      const dp_viewer_part *cur = (ui->part_idx >= 0 && (uint32_t)ui->part_idx < doc->part_count)
        ? &doc->parts[ui->part_idx] : NULL;
      if (cur && cur->kind == DP_VIEWER_PART_FACTS) {
        dp_font_draw_clipped(dst, W, H, lay.det_x + 16, text_y(lay.det_y + 10, SUB_LINE, DP_FONT_13_5),
                             lay.det_w - 32, DP_FONT_13_5, pal->dim, "Decoded in memory from your copy");
        int fy = lay.det_y + 36;
        int fbot = fy + facts_room(&lay);
        int kw = lay.facts_one_col ? lay.det_w - 32 : fact_key_w(&lay);
        for (uint32_t fi = (uint32_t)ui->fact_scroll; fi < doc->fact_count; fi++) {
          int fh = fact_h(&lay, &doc->facts[fi]);
          int first = (fi == (uint32_t)ui->fact_scroll);
          if (!first && fy + fh > fbot) break;
          if (!first) dp_ui_fill_rect(dst, W, H, lay.det_x + DP_TOK_ROW_PAD_X, fy, lay.det_w - DP_TOK_ROW_PAD_X * 2, 2, pal->line);
          int ly = fy + (lay.fact_row_h - LABEL_LINE) / 2;
          dp_font_draw_clipped(dst, W, H, lay.det_x + 16, text_y(ly, LABEL_LINE, DP_FONT_13_5),
                               kw, DP_FONT_13_5, pal->dim, doc->facts[fi].label);
          draw_words(dst, W, H, fact_val_x(&lay), ly + (lay.facts_one_col ? LABEL_LINE : 0), LABEL_LINE,
                     fact_val_w(&lay), DP_FONT_13_5, pal->ink, doc->facts[fi].value);
          fy += fh;
        }
      } else if (cur && cur->kind == DP_VIEWER_PART_PICTURE && cur->pic_index < doc->picture_count) {
        const dp_viewer_picture *pic = &doc->pictures[cur->pic_index];
        char pinfo[80];
        picture_info(pic, pinfo, sizeof pinfo);
        if (lay.pic_row2) {
          draw_words(dst, W, H, lay.det_x + 16, lay.det_y + 12, LABEL_LINE, lay.det_w - 32, DP_FONT_13_5, pal->ink, pinfo);
        } else {
          dp_font_draw_clipped(dst, W, H, lay.det_x + 16, text_y(lay.zoom_y, lay.zoom_h, DP_FONT_13_5),
                               lay.zoom_x - (lay.det_x + 22), DP_FONT_13_5, pal->ink, pinfo);
        }

        static const char *const ZOOM_LABS[3] = { "1x", "2x", "4x" };
        int zi = (ui->zoom == 4) ? 2 : ((ui->zoom == 2) ? 1 : 0);
        dp_ui_draw_seg(dst, W, H, lay.zoom_x, lay.zoom_y, lay.zoom_w, lay.zoom_h, ZOOM_LABS, 3, zi, pal);

        if (pic->is_builtin_sheet) {
          char plbl[32];
          snprintf(plbl, sizeof plbl, "Pal:%s", dp_viewer_palette_name(ui->palette_idx));
          int pal_hov = point_in_box(ui->hover_x, ui->hover_y, lay.pal_x, lay.zoom_y, lay.pal_w, lay.zoom_h);
          int pal_dy = (pal_hov && ui->mouse_down) ? 2 : 0;
          dp_ui_draw_notched_box(dst, W, H, lay.pal_x, lay.zoom_y + pal_dy, lay.pal_w, lay.zoom_h,
                                 pal_hov ? pal->hover : pal->paper, pal_hov ? pal->blue : pal->line, 2);
          dp_font_draw_clipped(dst, W, H, lay.pal_x + 8, text_y(lay.zoom_y + pal_dy, lay.zoom_h, DP_FONT_13_5),
                               lay.pal_w - 16, DP_FONT_13_5, pal->ink, plbl);

          int prev_hov = point_in_box(ui->hover_x, ui->hover_y, lay.pg_prev_x, lay.zoom_y, lay.pg_btn_w, lay.zoom_h);
          int prev_dy = (prev_hov && ui->mouse_down) ? 2 : 0;
          dp_ui_draw_notched_box(dst, W, H, lay.pg_prev_x, lay.zoom_y + prev_dy, lay.pg_btn_w, lay.zoom_h,
                                 prev_hov ? pal->hover : pal->paper, prev_hov ? pal->blue : pal->line, 2);
          dp_font_draw(dst, W, H, lay.pg_prev_x + 8, text_y(lay.zoom_y + prev_dy, lay.zoom_h, DP_FONT_13_5),
                       DP_FONT_13_5, pal->ink, "<");

          char pg[16];
          snprintf(pg, sizeof pg, "%u/%u", (unsigned)(ui->offset_page + 1u),
                   (unsigned)(doc->max_pages ? doc->max_pages : 1u));
          dp_font_draw_clipped(dst, W, H, lay.pg_prev_x + lay.pg_btn_w + 4, text_y(lay.zoom_y, lay.zoom_h, DP_FONT_13_5),
                               38, DP_FONT_13_5, pal->dim, pg);

          int next_hov = point_in_box(ui->hover_x, ui->hover_y, lay.pg_next_x, lay.zoom_y, lay.pg_btn_w, lay.zoom_h);
          int next_dy = (next_hov && ui->mouse_down) ? 2 : 0;
          dp_ui_draw_notched_box(dst, W, H, lay.pg_next_x, lay.zoom_y + next_dy, lay.pg_btn_w, lay.zoom_h,
                                 next_hov ? pal->hover : pal->paper, next_hov ? pal->blue : pal->line, 2);
          dp_font_draw(dst, W, H, lay.pg_next_x + 8, text_y(lay.zoom_y + next_dy, lay.zoom_h, DP_FONT_13_5),
                       DP_FONT_13_5, pal->ink, ">");
        }

        render_picture_canvas(ui, &lay, pic, pal, dst);
      } else if (cur && cur->kind == DP_VIEWER_PART_SOUNDS) {
        dp_font_draw_clipped(dst, W, H, lay.det_x + 16, text_y(lay.det_y + 10, SUB_LINE, DP_FONT_13_5),
                             lay.det_w - 32, DP_FONT_13_5, pal->dim, "Playable sounds decoded in memory");
        if (doc->sound_count == 0u) {
          draw_words(dst, W, H, lay.det_x + 16, lay.det_y + 42, LABEL_LINE, lay.det_w - 32, DP_FONT_15, pal->dim,
                     "No sound banks or audio tracks found in this copy window.");
        } else {
          int sy0 = lay.det_y + 36;
          for (int r = 0; r < lay.vis_sounds; r++) {
            int si = ui->sound_scroll + r;
            if (si >= (int)doc->sound_count) break;
            const dp_viewer_sound *snd = &doc->sounds[si];
            int sy = sy0 + r * lay.snd_row_h;
            int rh = lay.snd_row_h - 6;
            int foc = (si == ui->sound_idx);
            int playing = (si == ui->playing_sound);
            int hov = point_in_box(ui->hover_x, ui->hover_y, lay.det_x + DP_TOK_ROW_PAD_X, sy, lay.det_w - DP_TOK_ROW_PAD_X * 2, rh);
            dp_ui_draw_notched_box(dst, W, H, lay.det_x + DP_TOK_ROW_PAD_X, sy, lay.det_w - DP_TOK_ROW_PAD_X * 2, rh,
                                   hov ? pal->hover : pal->paper, pal->line, 2);
            if (ui->keyed && foc) {
              dp_ui_draw_outline(dst, W, H, lay.det_x + DP_TOK_ROW_PAD_X, sy, lay.det_w - DP_TOK_ROW_PAD_X * 2, rh, 2, 2, pal->blue);
            }

            int pbw = 76;
            int pbx = lay.det_x + lay.det_w - 24 - pbw;
            int wx = pbx - 88;
            int max_sw = wx - (lay.det_x + 30);
            if (max_sw < 80) max_sw = 80;
            dp_font_draw_clipped(dst, W, H, lay.det_x + 24, text_y(sy + 4, 20, DP_FONT_13_5),
                                 max_sw, DP_FONT_13_5, pal->ink, snd->title);
            double secs = snd->sample_rate > 0u ? (double)snd->sample_count / (double)snd->sample_rate : 0.0;
            char meta[48];
            snprintf(meta, sizeof meta, "%.2fs  \xC2\xB7  %u Hz", secs, (unsigned)snd->sample_rate);
            dp_font_draw_clipped(dst, W, H, lay.det_x + 24, text_y(sy + 22, 18, DP_FONT_13_5),
                                 max_sw, DP_FONT_13_5, pal->dim, meta);

            int wy = sy + (rh - 22) / 2;
            dp_ui_draw_notched_box(dst, W, H, wx, wy, 78, 22, pal->page, pal->line, 1);
            if (snd->left && snd->sample_count > 0u) {
              for (int bx = 0; bx < 72; bx += 2) {
                uint32_t sidx = (uint32_t)(((uint64_t)bx * snd->sample_count) / 72u);
                if (sidx >= snd->sample_count) sidx = snd->sample_count - 1u;
                float amp = snd->left[sidx];
                if (amp < 0.0f) amp = -amp;
                int bh = (int)(amp * 16.0f);
                if (bh < 2) bh = 2;
                if (bh > 16) bh = 16;
                dp_ui_fill_rect(dst, W, H, wx + 3 + bx, wy + (22 - bh) / 2, 1, bh, playing ? pal->blue : pal->ok);
              }
            }

            int pby = sy + (rh - 28) / 2;
            int pbhov = point_in_box(ui->hover_x, ui->hover_y, pbx, pby, pbw, 28);
            if (pbhov && ui->mouse_down) pby += 2;
            uint32_t pbg = playing ? pal->act : pal->sky;
            dp_ui_draw_notched_box(dst, W, H, pbx, pby, pbw, 28, pbg, pbg, 2);
            const char *pl = playing ? "Stop" : "Play";
            int plw = dp_font_measure(DP_FONT_13_5, pl);
            dp_font_draw(dst, W, H, pbx + (pbw - plw) / 2, text_y(pby, 28, DP_FONT_13_5),
                         DP_FONT_13_5, playing ? pal->on_act : 0xFF38170Au, pl);
          }
        }
      }
    }

    if (ui->note[0]) {
      dp_font_draw_clipped(dst, W, H, lay.col_x, text_y(lay.note_y, SUB_LINE, DP_FONT_13_5),
                           lay.col_w, DP_FONT_13_5, ui->note_is_error ? pal->err : pal->ok, ui->note);
    }

    /* Top bar corners: dolphin logo and sound status button */
    dp_mark_draw(dst, W, H, DP_TOK_BAR_MARK_X, (lay.top_h - DP_TOK_BAR_MARK_PX) / 2, DP_TOK_BAR_MARK_PX, ui->logo_pose, ui->logo_colour, ui->theme_mode, 1);
    dp_ui_status_box st = lay.status;
    int st_hov = point_in_box(ui->hover_x, ui->hover_y, st.x, st.y, st.w, st.h);
    if (st_hov && ui->mouse_down) st.y += 2;
    dp_ui_draw_status_for(dst, W, H, &st, lay.top_h, ui->menu_sounds, st_hov, ui->input_mode, pal);

    /* Bottom-left ViewBar corner */
    int back_hov = point_in_box(ui->hover_x, ui->hover_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h);
    int back_dy = (back_hov && ui->mouse_down) ? 2 : 0;
    dp_ui_draw_corner_for(dst, W, H, lay.back_x, lay.corner_y + back_dy, lay.back_w, lay.corner_h,
                          DP_HINT_BACK, ui->input_mode, DP_ICON_BACK, pal->ink, back_hov, pal->line, pal);

    dp_ui_view_anim_end_frame(&ui->view_anim, fb, W, H, lay.top_h, lay.bot_h);
  }

  if (out_frame) {
    out_frame->pixels = fb;
    out_frame->width = W;
    out_frame->height = H;
    out_frame->stride_pixels = W;
  }
}

int dp_viewer_ui_step_input(
  dp_viewer_ui *ui,
  const dp_viewer_doc *doc,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  int mouse_wheel_y
) {
  if (!ui) return DP_VIEWER_ACT_NONE;
  if (mouse_x >= 0 && mouse_y >= 0) {
    ui->hover_x = mouse_x;
    ui->hover_y = mouse_y;
  }
  if (ui_keys) ui->keyed = 1;
  if (mouse_clicked) ui->keyed = 0;
  if (ui_keys || mouse_wheel_y) ui->lists_free = 0;

  viewer_layout lay;
  compute_layout(ui, doc, &lay);
  clamp_state(ui, doc, &lay);

  int mouse_moved = (mouse_x != ui->prev_mouse_x || mouse_y != ui->prev_mouse_y);
  ui->prev_mouse_x = mouse_x;
  ui->prev_mouse_y = mouse_y;

  if (ui_keys & DP_UI_BACK) return DP_VIEWER_ACT_BACK;
  if (ui_keys & DP_UI_THEME) return DP_VIEWER_ACT_THEME;
  if (ui_keys & DP_UI_SOUND) return DP_VIEWER_ACT_SOUND;

  if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.status.x, lay.status.y, lay.status.w, lay.status.h)) {
    return DP_VIEWER_ACT_SOUND;
  }
  if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h)) {
    return DP_VIEWER_ACT_BACK;
  }

  if (!doc || !doc->has_copy) {
    if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.pick_x, lay.pick_y, lay.pick_w, lay.pick_h)) {
      return DP_VIEWER_ACT_PICK_FILE;
    }
    if (ui_keys & DP_UI_ACTIVATE) return DP_VIEWER_ACT_PICK_FILE;
    return DP_VIEWER_ACT_NONE;
  }

  /* Left rail clicks */
  if (mouse_clicked) {
    for (int row = 0; row < lay.vis_parts; row++) {
      int idx = ui->part_scroll + row;
      if (idx >= (int)doc->part_count) break;
      int ry = lay.rail_y + 8 + row * lay.part_row_h;
      if (point_in_box(mouse_x, mouse_y, lay.rail_x + 8, ry, lay.rail_w - 16, lay.part_row_h - 6)) {
        ui->part_idx = idx;
        ui->pic_scroll_x = 0;
        ui->pic_scroll_y = 0;
        clamp_state(ui, doc, &lay);
        return DP_VIEWER_ACT_NONE;
      }
    }
  }

  if (ui_keys & (DP_UI_PREV_PART | DP_UI_NEXT_PART | DP_UI_NEXT_PANE)) {
    if (doc->part_count > 0u) {
      int dir = (ui_keys & DP_UI_PREV_PART) ? -1 : 1;
      ui->part_idx = (ui->part_idx + (int)doc->part_count + dir) % (int)doc->part_count;
      ui->pic_scroll_x = 0;
      ui->pic_scroll_y = 0;
      clamp_state(ui, doc, &lay);
    }
    return DP_VIEWER_ACT_NONE;
  }

  const dp_viewer_part *cur = (ui->part_idx >= 0 && (uint32_t)ui->part_idx < doc->part_count)
    ? &doc->parts[ui->part_idx] : NULL;

  if (cur && cur->kind == DP_VIEWER_PART_FACTS) {
    if ((ui_keys & DP_UI_UP) || mouse_wheel_y > 0) ui->fact_scroll--;
    if ((ui_keys & DP_UI_DOWN) || mouse_wheel_y < 0) ui->fact_scroll++;
    clamp_state(ui, doc, &lay);
    return DP_VIEWER_ACT_NONE;
  }

  if (cur && cur->kind == DP_VIEWER_PART_PICTURE && cur->pic_index < doc->picture_count) {
    const dp_viewer_picture *pic = &doc->pictures[cur->pic_index];
    if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.zoom_x, lay.zoom_y, lay.zoom_w, lay.zoom_h)) {
      int seg = ((mouse_x - lay.zoom_x) * 3) / lay.zoom_w;
      ui->zoom = (seg == 0) ? 1 : ((seg == 1) ? 2 : 4);
      ui->pic_scroll_x = 0;
      ui->pic_scroll_y = 0;
      return DP_VIEWER_ACT_NONE;
    }
    if (pic->is_builtin_sheet) {
      if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.pal_x, lay.zoom_y, lay.pal_w, lay.zoom_h)) {
        ui_keys |= DP_UI_PLAY;
      }
      if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.pg_prev_x, lay.zoom_y, lay.pg_btn_w, lay.zoom_h)) {
        ui_keys |= DP_UI_PAGE_PREV;
      }
      if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.pg_next_x, lay.zoom_y, lay.pg_btn_w, lay.zoom_h)) {
        ui_keys |= DP_UI_PAGE_NEXT;
      }
    }

    if (ui_keys & DP_UI_ZOOM) {
      ui->zoom = (ui->zoom == 1) ? 2 : (ui->zoom == 2 ? 4 : 1);
      ui->pic_scroll_x = 0;
      ui->pic_scroll_y = 0;
      return DP_VIEWER_ACT_NONE;
    }
    if (pic->is_builtin_sheet && (ui_keys & DP_UI_PLAY)) {
      ui->palette_idx = (ui->palette_idx + 1) % DP_VIEWER_PALETTE_COUNT;
      return DP_VIEWER_ACT_UPDATE_SHEET;
    }
    if (pic->is_builtin_sheet && (ui_keys & DP_UI_SECONDARY)) {
      ui->bpp_mode = !ui->bpp_mode;
      return DP_VIEWER_ACT_UPDATE_SHEET;
    }
    if (pic->is_builtin_sheet && (ui_keys & (DP_UI_PAGE_PREV | DP_UI_PAGE_NEXT))) {
      uint32_t mp = doc->max_pages ? doc->max_pages : 1u;
      if (ui_keys & DP_UI_PAGE_PREV) ui->offset_page = (ui->offset_page + mp - 1u) % mp;
      else ui->offset_page = (ui->offset_page + 1u) % mp;
      return DP_VIEWER_ACT_UPDATE_SHEET;
    }

    if ((ui_keys & DP_UI_UP) || mouse_wheel_y > 0) ui->pic_scroll_y -= 24;
    if ((ui_keys & DP_UI_DOWN) || mouse_wheel_y < 0) ui->pic_scroll_y += 24;
    if (ui_keys & DP_UI_LEFT) ui->pic_scroll_x -= 24;
    if (ui_keys & DP_UI_RIGHT) ui->pic_scroll_x += 24;
    if (ui->pic_scroll_x < 0) ui->pic_scroll_x = 0;
    if (ui->pic_scroll_y < 0) ui->pic_scroll_y = 0;
    return DP_VIEWER_ACT_NONE;
  }

  if (cur && cur->kind == DP_VIEWER_PART_SOUNDS && doc->sound_count > 0u) {
    if (mouse_moved || mouse_clicked) {
      int sy0 = lay.det_y + 36;
      for (int r = 0; r < lay.vis_sounds; r++) {
        int si = ui->sound_scroll + r;
        if (si >= (int)doc->sound_count) break;
        int sy = sy0 + r * lay.snd_row_h;
        int rh = lay.snd_row_h - 6;
        if (point_in_box(mouse_x, mouse_y, lay.det_x + DP_TOK_ROW_PAD_X, sy, lay.det_w - DP_TOK_ROW_PAD_X * 2, rh)) {
          ui->sound_idx = si;
          int pbw = 76;
          int pbx = lay.det_x + lay.det_w - 24 - pbw;
          int pby = sy + (rh - 28) / 2;
          if (mouse_clicked && point_in_box(mouse_x, mouse_y, pbx, pby, pbw, 28)) {
            return DP_VIEWER_ACT_TOGGLE_PLAY;
          }
          break;
        }
      }
    }
    if ((ui_keys & DP_UI_UP) || mouse_wheel_y > 0) ui->sound_idx--;
    if ((ui_keys & DP_UI_DOWN) || mouse_wheel_y < 0) ui->sound_idx++;
    clamp_state(ui, doc, &lay);
    if (ui_keys & (DP_UI_ACTIVATE | DP_UI_PLAY)) return DP_VIEWER_ACT_TOGGLE_PLAY;
    if (ui_keys & DP_UI_SECONDARY) return DP_VIEWER_ACT_STOP_AUDIO;
  }

  return DP_VIEWER_ACT_NONE;
}

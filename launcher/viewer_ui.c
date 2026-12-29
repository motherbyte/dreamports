/*
 * Interactive pixel-font split-pane Asset Viewer UI for the Dreamports native
 * launcher, matching launcher/settings_ui.c and src/styles/global.css. Renders
 * at native window resolution with zero SDL3 headers.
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
  int pad_x;
  int rail_x, rail_w, rail_head_h, rail_list_y;
  int part_row_h, part_gap, vis_parts;
  int det_x, det_w, det_head_h;
  int fact_row_h, facts_y;
  int snd_row_h, snd_gap, snd_y, vis_sounds;
  int zoom_x, zoom_y, zoom_w, zoom_h;
  int tb_row2_y;
  int pal_x, pal_w;
  int bpp_x, bpp_w;
  int pg_prev_x, pg_next_x, pg_btn_w, pg_lbl_w;
  int canvas_x, canvas_y, canvas_w, canvas_h;
  int pick_x, pick_y, pick_w, pick_h;
  int note_y, note_h;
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

/* Draws a 2px-bordered notched box whose outer edges sit strictly inside [x, x + w) x [y, y + h). */
static void draw_outer_notched(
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
  if (w <= 4 || h <= 4) return;
  dp_ui_draw_notched_box(fb, W, H, x + 2, y + 2, w - 4, h - 4, fill, border, 2);
}

static int point_in_box(int x, int y, int bx, int by, int bw, int bh) {
  return bw > 0 && bh > 0 && x >= bx && x < bx + bw && y >= by && y < by + bh;
}

static int text_y(int line_y, int line_h, dp_font_style style) {
  return line_y + dp_font_line_top(style, line_h);
}

static void emit_sound(dp_viewer_ui *ui, int sound_kind) {
  if (ui) ui->last_sound = sound_kind;
}

static int is_closing(const dp_viewer_ui *ui) {
  return ui && (ui->view_anim.phase == 2 || ui->view_anim.phase == 3);
}

/* How high a run of words stands in lines `line` high, wrapped to `max_w`; one long word breaks where it must. */
static int words_h(dp_font_style style, int line, int max_w, const char *words) {
  if (!words || !words[0] || max_w <= 0) return 0;
  int gap = line - dp_font_line_height(style);
  if (gap < 0) gap = 0;
  int h = dp_font_draw_wrapped(NULL, 0, 0, 0, 0, max_w, 0, gap, style, 0, words);
  return h > 0 ? h + gap : 0;
}

static int draw_words_bounded(
  uint32_t *fb,
  int W,
  int H,
  int x,
  int line_y,
  int line,
  int max_w,
  int max_lines,
  dp_font_style style,
  uint32_t rgba,
  const char *words
) {
  if (!words || !words[0] || max_w <= 0) return 0;
  int gap = line - dp_font_line_height(style);
  if (gap < 0) gap = 0;
  int h = dp_font_draw_wrapped(fb, W, H, x, text_y(line_y, line, style), max_w, max_lines, gap, style, rgba, words);
  return h > 0 ? h + gap : 0;
}

static int draw_words(uint32_t *fb, int W, int H, int x, int line_y, int line, int max_w, dp_font_style style,
                      uint32_t rgba, const char *words) {
  return draw_words_bounded(fb, W, H, x, line_y, line, max_w, 0, style, rgba, words);
}

static const dp_viewer_picture *current_picture(const dp_viewer_ui *ui, const dp_viewer_doc *doc) {
  if (!ui || !doc || ui->part_idx < 0 || (uint32_t)ui->part_idx >= doc->part_count) return NULL;
  const dp_viewer_part *cur = &doc->parts[ui->part_idx];
  if (cur->kind != DP_VIEWER_PART_PICTURE || cur->pic_index >= doc->picture_count) return NULL;
  return &doc->pictures[cur->pic_index];
}

static int has_toolbar(const dp_viewer_ui *ui, const dp_viewer_doc *doc) {
  return doc && doc->has_copy && current_picture(ui, doc) != NULL;
}

static int toolbar_max_ctrl(const dp_viewer_ui *ui, const dp_viewer_doc *doc) {
  const dp_viewer_picture *pic = current_picture(ui, doc);
  return (pic && pic->is_builtin_sheet) ? DP_VIEWER_TB_PAGE_NEXT : DP_VIEWER_TB_ZOOM;
}

static void picture_info(const dp_viewer_picture *pic, char *out, size_t size) {
  snprintf(out, size, "%s (%dx%d)", pic->title, pic->width, pic->height);
}

static void snap_pic_scroll(dp_viewer_ui *ui) {
  if (!ui) return;
  ui->pic_vis_x = (double)ui->pic_scroll_x;
  ui->pic_vis_y = (double)ui->pic_scroll_y;
  ui->pic_last_x = ui->pic_scroll_x;
  ui->pic_last_y = ui->pic_scroll_y;
}

static void reset_pic_scroll(dp_viewer_ui *ui) {
  if (!ui) return;
  ui->pic_scroll_x = 0;
  ui->pic_scroll_y = 0;
  ui->pic_dragging = 0;
  snap_pic_scroll(ui);
}

static void sync_pic_scroll(dp_viewer_ui *ui) {
  if (!ui) return;
  if (!ui->animate_scroll || ui->pic_scroll_x != ui->pic_last_x || ui->pic_scroll_y != ui->pic_last_y) {
    snap_pic_scroll(ui);
  }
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
  int compact = h < DP_TOK_BP_LANDSCAPE_H;
  dp_ui_input_mode imode = ui ? ui->input_mode : DP_UI_INPUT_KEYS;

  lay->top_h = narrow ? DP_TOK_TOP_BAR_NARROW_H : DP_TOK_TOP_BAR_H;
  lay->bot_h = narrow ? DP_TOK_BOT_BAR_NARROW_H : DP_TOK_BOT_BAR_H;
  lay->corner_h = DP_TOK_CORNER_H;
  lay->corner_y = h - lay->bot_h + (lay->bot_h - lay->corner_h) / 2;
  lay->back_x = DP_TOK_COL_PAD_NARROW_X;
  lay->back_w = dp_ui_corner_width_for(DP_HINT_BACK, imode);
  dp_ui_status_layout_for(w, lay->top_h, ui ? ui->pad_connected : 0, imode, &lay->status);

  int pad = phone ? DP_TOK_COL_PAD_PHONE_X : DP_TOK_COL_PAD_X;
  int outer_w = w < 1088 ? w : 1088;
  lay->col_w = outer_w - 2 * pad;
  if (lay->col_w < 280) lay->col_w = 280;
  lay->col_x = (w - lay->col_w) / 2;

  lay->title_y = lay->top_h + (compact ? 10 : (phone ? 22 : 30));
  lay->sub_y = lay->title_y + TITLE_LINE + (compact ? 2 : 6);
  lay->body_y = lay->sub_y + SUB_LINE + (compact ? 10 : 20);

  lay->note_h = 0;
  if (ui && ui->note[0]) {
    int nh = words_h(DP_FONT_13_5, SUB_LINE, lay->col_w, ui->note);
    if (nh < SUB_LINE) nh = SUB_LINE;
    if (nh > SUB_LINE * 3) nh = SUB_LINE * 3;
    lay->note_h = nh;
  }

  int bot_reserve = (lay->note_h > 0) ? (lay->note_h + 16) : (compact ? 16 : DP_TOK_COL_PAD_X);
  lay->body_h = (h - lay->bot_h) - bot_reserve - lay->body_y;
  if (lay->body_h < 140) lay->body_h = 140;
  lay->note_y = lay->body_y + lay->body_h + 8;

  int pad_x = compact ? DP_TOK_ITEM_GAP : DP_TOK_ROW_PAD_X;
  lay->pad_x = pad_x;
  lay->rail_x = lay->col_x + 2;
  lay->rail_w = (w >= 900) ? 244 : 176;
  lay->rail_head_h = compact ? 32 : 52;
  lay->part_gap = compact ? 6 : 10;
  lay->part_row_h = (compact ? 28 : 40) + lay->part_gap;
  if (phone && !compact && lay->part_row_h < DP_TOK_TOUCH_BTN_MIN_H + lay->part_gap) {
    lay->part_row_h = DP_TOK_TOUCH_BTN_MIN_H + lay->part_gap;
  }

  int list_pad_top = compact ? 8 : DP_TOK_ROW_PAD_X;
  int list_pad_bot = compact ? 8 : DP_TOK_ROW_PAD_X;

  lay->stacked = w < DP_TOK_BP_NARROW_W;
  if (lay->stacked) {
    /* the list takes the column's width and as many rows as it has parts, keeping room for the details under
       it, and scrolls past what fits */
    int stack_gap = compact ? 10 : 16;
    int det_reserve = compact ? 200 : 280;
    int parts = (doc && doc->part_count > 0u) ? (int)doc->part_count : 1;
    int fit = (lay->body_h - stack_gap - det_reserve - lay->rail_head_h - list_pad_top - list_pad_bot + lay->part_gap) /
              lay->part_row_h;
    if (fit < 2) fit = 2;
    lay->rail_w = lay->col_w - 4;
    lay->vis_parts = parts < fit ? parts : fit;
    lay->rail_y = lay->body_y;
    lay->rail_list_y = lay->rail_y + lay->rail_head_h + list_pad_top;
    lay->rail_h = lay->rail_head_h + list_pad_top + lay->vis_parts * lay->part_row_h - lay->part_gap + list_pad_bot;
    lay->det_x = lay->rail_x;
    lay->det_w = lay->rail_w;
    lay->det_y = lay->rail_y + lay->rail_h + stack_gap;
    lay->det_h = lay->body_y + lay->body_h - lay->det_y;
    if (lay->det_h < 120) lay->det_h = 120;
  } else {
    int pane_gap = compact ? 12 : 20;
    lay->rail_y = lay->body_y;
    lay->rail_h = lay->body_h;
    lay->rail_list_y = lay->rail_y + lay->rail_head_h + list_pad_top;
    lay->vis_parts = (lay->rail_h - lay->rail_head_h - list_pad_top - list_pad_bot + lay->part_gap) / lay->part_row_h;
    if (lay->vis_parts < 2) lay->vis_parts = 2;
    lay->det_x = lay->rail_x + lay->rail_w + pane_gap;
    lay->det_w = (lay->col_x + lay->col_w - 2) - lay->det_x;
    if (lay->det_w < 180) lay->det_w = 180;
    lay->det_y = lay->body_y;
    lay->det_h = lay->body_h;
  }

  lay->det_head_h = lay->rail_head_h;
  lay->fact_row_h = compact ? 30 : 40;
  lay->facts_one_col = w <= 520;
  lay->facts_y = lay->det_y + lay->det_head_h + (compact ? 4 : 12);

  lay->snd_gap = compact ? 8 : 10;
  lay->snd_row_h = (compact ? 42 : 54) + lay->snd_gap;
  if (phone && lay->snd_row_h < DP_TOK_TOUCH_BTN_MIN_H + 12 + lay->snd_gap) {
    lay->snd_row_h = DP_TOK_TOUCH_BTN_MIN_H + 12 + lay->snd_gap;
  }
  lay->snd_y = lay->det_y + lay->det_head_h + list_pad_top;
  lay->vis_sounds = (lay->det_h - lay->det_head_h - list_pad_top - list_pad_bot + lay->snd_gap) / lay->snd_row_h;
  if (lay->vis_sounds < 2) lay->vis_sounds = 2;

  /* Picture toolbar: only reserve palette/bpp/page width when viewing a built-in tile sheet. */
  const dp_viewer_picture *pic = current_picture(ui, doc);
  int is_sheet = (pic && pic->is_builtin_sheet) ? 1 : 0;
  char info[80] = "";
  if (pic) picture_info(pic, info, sizeof info);

  int touch_tall = (!compact) && (phone || imode == DP_UI_INPUT_TOUCH);
  lay->zoom_h = touch_tall ? DP_TOK_TOUCH_BTN_MIN_H : (compact ? 26 : 32);
  lay->zoom_y = lay->det_y + ((lay->det_head_h - 2) - lay->zoom_h) / 2;
  lay->tb_row2_y = lay->zoom_y;
  int right_edge = lay->det_x + lay->det_w - pad_x;
  int avail_w = lay->det_w - pad_x * 2;
  int row2_pad_y = compact ? 8 : pad_x;

  if (!is_sheet) {
    lay->zoom_w = 108;
    lay->zoom_x = right_edge - lay->zoom_w;
    int beside = lay->zoom_x - (lay->det_x + pad_x + 16);
    lay->pic_row2 = beside < 100 || dp_font_measure(DP_FONT_15, info) > beside;
    if (lay->pic_row2) {
      int title_h = LABEL_LINE;
      int th = words_h(DP_FONT_13_5, LABEL_LINE, avail_w, info);
      if (th > title_h) title_h = th;
      lay->zoom_y = lay->det_y + row2_pad_y + title_h + 8;
      lay->zoom_x = lay->det_x + pad_x;
      lay->det_head_h = (lay->zoom_y - lay->det_y) + lay->zoom_h + row2_pad_y + 2;
    }
    lay->tb_row2_y = lay->zoom_y;
  } else {
    int tight_tb = (!touch_tall && avail_w < 480);
    int gap = tight_tb ? 8 : DP_TOK_ITEM_GAP;
    lay->zoom_w = tight_tb ? 90 : 108;
    lay->bpp_w = tight_tb ? 48 : 56;
    lay->pg_btn_w = touch_tall ? DP_TOK_TOUCH_BTN_MIN_H : (tight_tb ? 26 : 30);
    lay->pg_lbl_w = tight_tb ? 36 : 44;
    int pg_total = lay->pg_btn_w + lay->pg_lbl_w + lay->pg_btn_w;
    int pal_ideal = tight_tb ? 104 : 148;
    int all_w = lay->zoom_w + gap + pal_ideal + gap + lay->bpp_w + gap + pg_total;
    int row1_zoom_x = right_edge - all_w;
    int beside = row1_zoom_x - (lay->det_x + pad_x + 16);
    lay->pic_row2 = beside < 120 || dp_font_measure(DP_FONT_15, info) > beside;

    if (!lay->pic_row2) {
      lay->zoom_x = row1_zoom_x;
      lay->pal_x = lay->zoom_x + lay->zoom_w + gap;
      lay->pal_w = pal_ideal;
      lay->bpp_x = lay->pal_x + lay->pal_w + gap;
      lay->pg_prev_x = lay->bpp_x + lay->bpp_w + gap;
      lay->pg_next_x = lay->pg_prev_x + lay->pg_btn_w + lay->pg_lbl_w;
      lay->tb_row2_y = lay->zoom_y;
    } else {
      int title_h = LABEL_LINE;
      int th = words_h(DP_FONT_13_5, LABEL_LINE, avail_w, info);
      if (th > title_h) title_h = th;
      lay->zoom_y = lay->det_y + row2_pad_y + title_h + 8;
      int min_pal = 76;
      int min_one_row = lay->zoom_w + gap + min_pal + gap + lay->bpp_w + gap + pg_total;
      if (avail_w >= min_one_row) {
        lay->zoom_x = lay->det_x + pad_x;
        lay->pg_next_x = right_edge - lay->pg_btn_w;
        lay->pg_prev_x = lay->pg_next_x - lay->pg_lbl_w - lay->pg_btn_w;
        lay->bpp_x = lay->pg_prev_x - gap - lay->bpp_w;
        lay->pal_x = lay->zoom_x + lay->zoom_w + gap;
        lay->pal_w = lay->bpp_x - gap - lay->pal_x;
        if (lay->pal_w > 152) lay->pal_w = 152;
        lay->tb_row2_y = lay->zoom_y;
      } else {
        /* Wrap palette + bpp onto a clean second toolbar row on very tight touch widths. */
        lay->zoom_x = lay->det_x + pad_x;
        lay->pg_next_x = right_edge - lay->pg_btn_w;
        lay->pg_prev_x = lay->pg_next_x - lay->pg_lbl_w - lay->pg_btn_w;
        lay->tb_row2_y = lay->zoom_y + lay->zoom_h + 8;
        lay->pal_x = lay->det_x + pad_x;
        lay->pal_w = avail_w - lay->bpp_w - gap;
        if (lay->pal_w > 152) lay->pal_w = 152;
        if (lay->pal_w < 72) lay->pal_w = 72;
        lay->bpp_x = lay->pal_x + lay->pal_w + gap;
      }
      lay->det_head_h = (lay->tb_row2_y - lay->det_y) + lay->zoom_h + row2_pad_y + 2;
    }
  }

  int cpad = pad_x;
  lay->canvas_x = lay->det_x + cpad;
  lay->canvas_y = lay->det_y + lay->det_head_h + cpad;
  lay->canvas_w = lay->det_w - cpad * 2;
  lay->canvas_h = lay->det_y + lay->det_h - cpad - lay->canvas_y;
  if (lay->canvas_h < 48) lay->canvas_h = 48;

  lay->pick_w = 188;
  lay->pick_h = compact ? 36 : 42;
  if (phone && lay->pick_h < DP_TOK_TOUCH_BTN_MIN_H) lay->pick_h = DP_TOK_TOUCH_BTN_MIN_H;
  lay->pick_x = lay->col_x + DP_TOK_SHEET_PAD_X;
  lay->pick_y = lay->body_y + (compact ? 92 : 114);
}

/* A fact's name and value side by side, or its name over its value at 520 px or less; the value wraps, a long one
   breaking anywhere (.assets-facts dd), and the row grows 20 px for each line after the first. */
static int fact_key_w(const viewer_layout *lay) {
  return (lay->det_w > 460) ? 168 : 116;
}

static int fact_val_x(const viewer_layout *lay) {
  return lay->facts_one_col ? lay->det_x + lay->pad_x : lay->det_x + lay->pad_x + 12 + fact_key_w(lay);
}

static int fact_val_w(const viewer_layout *lay) {
  return lay->facts_one_col ? lay->det_w - lay->pad_x * 2 : lay->det_w - fact_key_w(lay) - lay->pad_x * 2 - 12;
}

static int fact_h(const viewer_layout *lay, const dp_viewer_fact *f) {
  int vh = words_h(DP_FONT_13_5, LABEL_LINE, fact_val_w(lay), f->value);
  if (vh < LABEL_LINE) vh = LABEL_LINE;
  return (lay->fact_row_h - LABEL_LINE) + (lay->facts_one_col ? LABEL_LINE : 0) + vh;
}

/* the facts stand from lay->facts_y to pad_x above the panel's bottom */
static int facts_room(const viewer_layout *lay) {
  int room = (lay->det_y + lay->det_h - lay->pad_x) - lay->facts_y;
  return room > 40 ? room : 40;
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
  if (!doc || !doc->has_copy || doc->part_count == 0u) {
    ui->part_idx = 0;
    ui->part_scroll = 0;
    ui->fact_scroll = 0;
    ui->sound_idx = 0;
    ui->sound_scroll = 0;
    if (ui->focus_pane != DP_VIEWER_PANE_BACK) ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
    ui->toolbar_focus = DP_VIEWER_TB_ZOOM;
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

  if (ui->focus_pane < DP_VIEWER_PANE_PARTS || ui->focus_pane > DP_VIEWER_PANE_BACK) {
    ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
  }
  if (ui->focus_pane == DP_VIEWER_PANE_DETAIL_TOOLBAR && !has_toolbar(ui, doc)) {
    ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
  }
  int max_tb = toolbar_max_ctrl(ui, doc);
  if (ui->toolbar_focus < DP_VIEWER_TB_ZOOM) ui->toolbar_focus = DP_VIEWER_TB_ZOOM;
  if (ui->toolbar_focus > max_tb) ui->toolbar_focus = max_tb;
}

static void pic_scroll_bounds(
  const dp_viewer_ui *ui,
  const dp_viewer_picture *pic,
  const viewer_layout *lay,
  int *out_max_x,
  int *out_max_y
) {
  int max_x = pic->width * ui->zoom - (lay->canvas_w - 8);
  int max_y = pic->height * ui->zoom - (lay->canvas_h - 8);
  if (max_x < 0) max_x = 0;
  if (max_y < 0) max_y = 0;
  if (out_max_x) *out_max_x = max_x;
  if (out_max_y) *out_max_y = max_y;
}

/* The picture goes no further than its edges. */
static void clamp_picture(dp_viewer_ui *ui, const dp_viewer_picture *pic, const viewer_layout *lay) {
  int max_x = 0, max_y = 0;
  pic_scroll_bounds(ui, pic, lay, &max_x, &max_y);
  if (ui->pic_scroll_x > max_x) ui->pic_scroll_x = max_x;
  if (ui->pic_scroll_y > max_y) ui->pic_scroll_y = max_y;
  if (ui->pic_scroll_x < 0) ui->pic_scroll_x = 0;
  if (ui->pic_scroll_y < 0) ui->pic_scroll_y = 0;
}

int dp_viewer_ui_pull(dp_viewer_ui *ui, const dp_viewer_doc *doc, int landed, int from_x, int from_y, int dx, int dy) {
  if (!ui || !doc || doc->part_count == 0u || is_closing(ui)) return 0;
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
    snap_pic_scroll(ui);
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
  ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
  ui->toolbar_focus = DP_VIEWER_TB_ZOOM;
  ui->prev_mouse_x = -1;
  ui->prev_mouse_y = -1;
  ui->hover_x = -1;
  ui->hover_y = -1;
  ui->last_sound = -1;
  ui->theme_pref = DP_THEME_SYSTEM;
  ui->theme_mode = DP_THEME_MODE_LIGHT;
  ui->logo_pose = DP_LOGO_POSE_LEAP;
  ui->logo_colour = DP_LOGO_COLOUR_DEEP;
  viewer_layout lay;
  compute_layout(ui, doc, &lay);
  clamp_state(ui, doc, &lay);
  snap_pic_scroll(ui);
}

void dp_viewer_ui_free(dp_viewer_ui *ui) {
  if (!ui) return;
  free(ui->dyn_pixels);
  ui->dyn_pixels = NULL;
  ui->dyn_cap = 0;
  dp_ui_bg_cache_free(&ui->bg_cache);
  dp_ui_view_anim_free(&ui->view_anim);
  dp_ui_fade_buf_free(&ui->fade_buf);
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
  if (ui->playing_sound != sound_index) {
    ui->play_phase = 0.0f;
    ui->play_duration_s = 0.0f;
  }
  ui->playing_sound = sound_index;
}

void dp_viewer_ui_set_playback(dp_viewer_ui *ui, int playing_idx, float phase, float duration_s) {
  if (!ui) return;
  ui->playing_sound = playing_idx;
  if (playing_idx < 0) {
    ui->play_phase = 0.0f;
    ui->play_duration_s = 0.0f;
    return;
  }
  if (phase < 0.0f) phase = 0.0f;
  if (phase > 1.0f) phase = 1.0f;
  ui->play_phase = phase;
  ui->play_duration_s = (duration_s > 0.0f) ? duration_s : 0.0f;
}

void dp_viewer_ui_set_drag_hover(dp_viewer_ui *ui, int hover) {
  if (!ui) return;
  ui->drag_hover = hover ? 1 : 0;
}

void dp_viewer_ui_set_keyed(dp_viewer_ui *ui, int keyed) {
  if (!ui) return;
  ui->keyed = keyed ? 1 : 0;
}

int dp_viewer_ui_take_sound(dp_viewer_ui *ui) {
  if (!ui) return -1;
  int s = ui->last_sound;
  ui->last_sound = -1;
  return s;
}

void dp_viewer_ui_set_mouse_down(dp_viewer_ui *ui, int mouse_down) {
  if (!ui) return;
  ui->mouse_down = mouse_down ? 1 : 0;
  if (!ui->mouse_down) ui->pic_dragging = 0;
}

void dp_viewer_ui_begin_open(
  dp_viewer_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
) {
  if (!ui) return;
  ui->animate_scroll = (motion != DP_MOTION_CALM) ? 1 : 0;
  snap_pic_scroll(ui);
  dp_ui_view_anim_begin_open(&ui->view_anim, underlay, w, h, motion);
}

void dp_viewer_ui_begin_replace(dp_viewer_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  ui->animate_scroll = (motion != DP_MOTION_CALM) ? 1 : 0;
  snap_pic_scroll(ui);
  dp_ui_view_anim_begin_replace(&ui->view_anim, motion);
}

void dp_viewer_ui_begin_close(dp_viewer_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  ui->pic_dragging = 0;
  dp_ui_view_anim_begin_close(&ui->view_anim, motion);
}

void dp_viewer_ui_tick(dp_viewer_ui *ui, uint32_t dt_ms) {
  if (!ui) return;
  dp_ui_view_anim_tick(&ui->view_anim, dt_ms);
  if (!ui->animate_scroll || ui->pic_dragging) {
    snap_pic_scroll(ui);
    return;
  }
  sync_pic_scroll(ui);
  int calm = (ui->view_anim.motion == DP_MOTION_CALM);
  uint32_t rem = dt_ms;
  while (rem > 0u) {
    uint32_t step = rem > 100u ? 100u : rem;
    dp_ui_smooth_scroll_step(&ui->pic_vis_x, (double)ui->pic_scroll_x, step, calm);
    dp_ui_smooth_scroll_step(&ui->pic_vis_y, (double)ui->pic_scroll_y, step, calm);
    rem -= step;
  }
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
  draw_outer_notched(fb, lay->w, lay->h, vx, vy, vw, vh, pal->card_dim, pal->line);
  if (!pic || !pic->pixels || pic->width <= 0 || pic->height <= 0) {
    dp_font_draw(fb, lay->w, lay->h, vx + 16, text_y(vy + 16, LABEL_LINE, DP_FONT_15),
                 DP_FONT_15, pal->dim, "No picture decoded.");
    return;
  }

  int zoom = ui->zoom;
  int scaled_w = pic->width * zoom;
  int scaled_h = pic->height * zoom;
  clamp_picture(ui, pic, lay);
  sync_pic_scroll(ui);

  int max_x = 0, max_y = 0;
  pic_scroll_bounds(ui, pic, lay, &max_x, &max_y);
  int sx0 = (int)(ui->pic_vis_x + 0.5);
  int sy0 = (int)(ui->pic_vis_y + 0.5);
  if (sx0 < 0) sx0 = 0;
  if (sy0 < 0) sy0 = 0;
  if (sx0 > max_x) sx0 = max_x;
  if (sy0 > max_y) sy0 = max_y;

  int dst_x0 = (scaled_w < (vw - 8)) ? (vx + (vw - scaled_w) / 2) : (vx + 4);
  int dst_y0 = (scaled_h < (vh - 8)) ? (vy + (vh - scaled_h) / 2) : (vy + 4);
  int draw_w = scaled_w < (vw - 8) ? scaled_w : (vw - 8);
  int draw_h = scaled_h < (vh - 8) ? scaled_h : (vh - 8);

  for (int dy = 0; dy < draw_h; dy++) {
    int sy = (sy0 + dy) / zoom;
    if (sy >= pic->height) break;
    uint32_t *out_row = fb + (dst_y0 + dy) * lay->w + dst_x0;
    const uint32_t *in_row = pic->pixels + (size_t)sy * (size_t)pic->width;
    for (int dx = 0; dx < draw_w; dx++) {
      int sx = (sx0 + dx) / zoom;
      if (sx >= pic->width) break;
      out_row[dx] = in_row[sx];
    }
  }
}

static void draw_parts_header(
  uint32_t *dst,
  int W,
  int H,
  const dp_viewer_ui *ui,
  const viewer_layout *lay,
  const dp_theme_palette *pal
) {
  int hh = lay->rail_head_h - 2;
  int hx = lay->rail_x + lay->pad_x;
  int parts_foc = (ui->keyed && ui->focus_pane == DP_VIEWER_PANE_PARTS);
  dp_font_draw(dst, W, H, hx, text_y(lay->rail_y, hh, DP_FONT_15),
               DP_FONT_15, parts_foc ? pal->blue : pal->ink, "Parts");
  int title_end = hx + dp_font_measure(DP_FONT_15, "Parts") + 10;

  if (ui->input_mode == DP_UI_INPUT_KEYS) {
    int qw = dp_ui_key_width("Q");
    int ew = dp_ui_key_width("E");
    int total_w = qw + 6 + ew;
    int rx = lay->rail_x + lay->rail_w - lay->pad_x - total_w;
    if (rx >= title_end) {
      int ky = lay->rail_y + (hh - (DP_TOK_KEYCAP_H + 4)) / 2;
      int wq = dp_ui_draw_keycap(dst, W, H, rx, ky, "Q", pal, 0);
      (void)dp_ui_draw_keycap(dst, W, H, rx + wq + 6, ky, "E", pal, 0);
    }
  } else if (ui->input_mode == DP_UI_INPUT_PAD) {
    int lw = dp_ui_pad_chip_width("LB");
    int rw = dp_ui_pad_chip_width("RB");
    int total_w = lw + 6 + rw;
    int rx = lay->rail_x + lay->rail_w - lay->pad_x - total_w;
    if (rx >= title_end) {
      int py = lay->rail_y + (hh - 20) / 2;
      dp_ui_draw_pad_chip_raw(dst, W, H, rx, py, "LB", 0, pal);
      dp_ui_draw_pad_chip_raw(dst, W, H, rx + lw + 6, py, "RB", 0, pal);
    }
  }
  dp_ui_fill_rect(dst, W, H, lay->rail_x, lay->rail_y + lay->rail_head_h - 2, lay->rail_w, 2, pal->line);
}

static int clamp_fade_px(int px, int pane_h) {
  if (px <= 0 || pane_h < 160) return 0;
  int max_px = pane_h / 3;
  return px > max_px ? max_px : px;
}

static int zoom_seg_at_x(const viewer_layout *lay, int mouse_x) {
  int iw = lay->zoom_w - DP_TOK_FRAME_PX * 2;
  if (iw <= 4) return 0;
  int rx = mouse_x - (lay->zoom_x + DP_TOK_FRAME_PX);
  if (rx < 0) rx = 0;
  if (rx >= iw) rx = iw - 1;
  int avail = iw - 4;
  int s1 = (1 * avail) / 3 + 2;
  int s2 = (2 * avail) / 3 + 4;
  return (rx < s1) ? 0 : ((rx < s2) ? 1 : 2);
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
      draw_outer_notched(dst, W, H, lay.pick_x, lay.pick_y + pdy, lay.pick_w, lay.pick_h, pbg, pbg);
      if (ui->keyed && ui->focus_pane == DP_VIEWER_PANE_DETAIL_CONTENT) {
        dp_ui_draw_outline(dst, W, H, lay.pick_x, lay.pick_y + pdy, lay.pick_w, lay.pick_h,
                           DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->blue);
      }
      const char *plbl = "Choose copy";
      int plw = dp_font_measure(DP_FONT_15, plbl);
      dp_font_draw(dst, W, H, lay.pick_x + (lay.pick_w - plw) / 2,
                   text_y(lay.pick_y + pdy, lay.pick_h, DP_FONT_15),
                   DP_FONT_15, phov ? pal->on_act : DP_TOK_ON_SKY, plbl);
    } else {
      /* Parts rail */
      int parts_pane_foc = (ui->keyed && ui->focus_pane == DP_VIEWER_PANE_PARTS);
      dp_ui_draw_notched_box(dst, W, H, lay.rail_x, lay.rail_y, lay.rail_w, lay.rail_h,
                             pal->paper, parts_pane_foc ? pal->blue : pal->line, 2);
      draw_parts_header(dst, W, H, ui, &lay, pal);

      int r_in_x = lay.rail_x + 4;
      int r_in_y = lay.rail_y + lay.rail_head_h;
      int r_in_w = lay.rail_w - 8;
      int r_in_h = lay.rail_h - lay.rail_head_h - 4;
      int r_top_fade = (ui->part_scroll > 0) ? clamp_fade_px(DP_TOK_FADE_TROPHIES_TOP_PX, r_in_h) : 0;
      int r_bot_fade = (ui->part_scroll + lay.vis_parts < (int)doc->part_count)
        ? clamp_fade_px(DP_TOK_FADE_TROPHIES_BOT_PX, r_in_h) : 0;
      if (r_top_fade > 0 || r_bot_fade > 0) {
        dp_ui_fade_capture(&ui->fade_buf, dst, W, H, r_in_x, r_in_y, r_in_w, r_in_h, r_top_fade, r_bot_fade);
      }

      int foc_part_ry = -1, foc_part_rh = 0;
      int rx = lay.rail_x + lay.pad_x;
      int rw = lay.rail_w - lay.pad_x * 2;
      int rh = lay.part_row_h - lay.part_gap;
      for (int row = 0; row < lay.vis_parts; row++) {
        int idx = ui->part_scroll + row;
        if (idx >= (int)doc->part_count) break;
        int ry = lay.rail_list_y + row * lay.part_row_h;
        int active = (idx == ui->part_idx);
        int hov = point_in_box(ui->hover_x, ui->hover_y, rx, ry, rw, rh);
        int rdy = (hov && ui->mouse_down) ? 2 : 0;
        uint32_t pbg = active ? pal->sky : (hov ? pal->hover : pal->paper);
        uint32_t pbd = active ? pal->sky : (hov ? pal->blue : pal->line);
        uint32_t pfg = active ? DP_TOK_ON_SKY : pal->ink;
        draw_outer_notched(dst, W, H, rx, ry + rdy, rw, rh, pbg, pbd);
        dp_font_draw_clipped(dst, W, H, rx + 14, text_y(ry + rdy, rh, DP_FONT_13_5),
                             rw - 28, DP_FONT_13_5, pfg, doc->parts[idx].title);
        if (active && parts_pane_foc) {
          foc_part_ry = ry + rdy;
          foc_part_rh = rh;
        }
      }
      if (r_top_fade > 0 || r_bot_fade > 0) {
        dp_ui_fade_apply(&ui->fade_buf, dst, W, H, r_in_x, r_in_y, r_in_w, r_in_h, r_top_fade, r_bot_fade);
      }
      if (foc_part_ry >= 0) {
        dp_ui_draw_outline(dst, W, H, rx, foc_part_ry, rw, foc_part_rh,
                           DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->blue);
      } else if (parts_pane_foc) {
        dp_ui_draw_outline(dst, W, H, lay.rail_x, lay.rail_y, lay.rail_w, lay.rail_h,
                           DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->blue);
      }

      /* Detail panel */
      const dp_viewer_part *cur = (ui->part_idx >= 0 && (uint32_t)ui->part_idx < doc->part_count)
        ? &doc->parts[ui->part_idx] : NULL;
      int det_content_foc = (ui->keyed && ui->focus_pane == DP_VIEWER_PANE_DETAIL_CONTENT);
      int det_panel_foc = det_content_foc && cur &&
        (cur->kind == DP_VIEWER_PART_FACTS || (cur->kind == DP_VIEWER_PART_SOUNDS && doc->sound_count == 0u));
      dp_ui_draw_notched_box(dst, W, H, lay.det_x, lay.det_y, lay.det_w, lay.det_h,
                             pal->paper, det_panel_foc ? pal->blue : pal->line, 2);

      if (cur && cur->kind == DP_VIEWER_PART_FACTS) {
        dp_font_draw_clipped(dst, W, H, lay.det_x + lay.pad_x, text_y(lay.det_y, lay.det_head_h - 2, DP_FONT_13_5),
                             lay.det_w - lay.pad_x * 2, DP_FONT_13_5, pal->dim, "Decoded in memory from your copy");
        dp_ui_fill_rect(dst, W, H, lay.det_x, lay.det_y + lay.det_head_h - 2, lay.det_w, 2, pal->line);
        int fy = lay.facts_y;
        int fbot = fy + facts_room(&lay);
        int kw = lay.facts_one_col ? lay.det_w - lay.pad_x * 2 : fact_key_w(&lay);

        int max_f = fact_scroll_max(doc, &lay);
        int f_in_x = lay.det_x + 4;
        int f_in_y = lay.det_y + lay.det_head_h;
        int f_in_w = lay.det_w - 8;
        int f_in_h = lay.det_h - lay.det_head_h - 4;
        int f_top_fade = (ui->fact_scroll > 0) ? clamp_fade_px(DP_TOK_FADE_TROPHIES_TOP_PX, f_in_h) : 0;
        int f_bot_fade = (ui->fact_scroll < max_f) ? clamp_fade_px(DP_TOK_FADE_TROPHIES_BOT_PX, f_in_h) : 0;
        if (f_top_fade > 0 || f_bot_fade > 0) {
          dp_ui_fade_capture(&ui->fade_buf, dst, W, H, f_in_x, f_in_y, f_in_w, f_in_h, f_top_fade, f_bot_fade);
        }

        for (uint32_t fi = (uint32_t)ui->fact_scroll; fi < doc->fact_count; fi++) {
          int fh = fact_h(&lay, &doc->facts[fi]);
          int first = (fi == (uint32_t)ui->fact_scroll);
          if (!first && fy + fh > fbot) break;
          if (!first) {
            dp_ui_fill_rect(dst, W, H, lay.det_x + lay.pad_x, fy,
                            lay.det_w - lay.pad_x * 2, 2, pal->line);
          }
          int ly = fy + (lay.fact_row_h - LABEL_LINE) / 2;
          dp_font_draw_clipped(dst, W, H, lay.det_x + lay.pad_x, text_y(ly, LABEL_LINE, DP_FONT_13_5),
                               kw, DP_FONT_13_5, pal->dim, doc->facts[fi].label);
          int val_y = ly + (lay.facts_one_col ? LABEL_LINE : 0);
          int avail_h = fbot - val_y;
          int max_lines = (avail_h > 0) ? (avail_h / LABEL_LINE) : 1;
          if (max_lines < 1) max_lines = 1;
          draw_words_bounded(dst, W, H, fact_val_x(&lay), val_y, LABEL_LINE,
                             fact_val_w(&lay), max_lines, DP_FONT_13_5, pal->ink, doc->facts[fi].value);
          fy += fh;
        }
        if (f_top_fade > 0 || f_bot_fade > 0) {
          dp_ui_fade_apply(&ui->fade_buf, dst, W, H, f_in_x, f_in_y, f_in_w, f_in_h, f_top_fade, f_bot_fade);
        }
        if (det_content_foc) {
          dp_ui_draw_outline(dst, W, H, lay.det_x, lay.det_y, lay.det_w, lay.det_h,
                             DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->blue);
        }
      } else if (cur && cur->kind == DP_VIEWER_PART_PICTURE && cur->pic_index < doc->picture_count) {
        const dp_viewer_picture *pic = &doc->pictures[cur->pic_index];
        char pinfo[80];
        picture_info(pic, pinfo, sizeof pinfo);
        if (lay.pic_row2) {
          int r2_top = (lay.h < DP_TOK_BP_LANDSCAPE_H) ? 8 : lay.pad_x;
          draw_words(dst, W, H, lay.det_x + lay.pad_x, lay.det_y + r2_top, LABEL_LINE,
                     lay.det_w - lay.pad_x * 2, DP_FONT_13_5, pal->ink, pinfo);
        } else {
          dp_font_draw_clipped(dst, W, H, lay.det_x + lay.pad_x, text_y(lay.det_y, lay.det_head_h - 2, DP_FONT_15),
                               lay.zoom_x - (lay.det_x + lay.pad_x + 16), DP_FONT_15, pal->ink, pinfo);
        }
        dp_ui_fill_rect(dst, W, H, lay.det_x, lay.det_y + lay.det_head_h - 2, lay.det_w, 2, pal->line);

        int tb_foc = (ui->keyed && ui->focus_pane == DP_VIEWER_PANE_DETAIL_TOOLBAR);
        static const char *const ZOOM_LABS[3] = { "1x", "2x", "4x" };
        int zi = (ui->zoom == 4) ? 2 : ((ui->zoom == 2) ? 1 : 0);
        int z_hov = point_in_box(ui->hover_x, ui->hover_y, lay.zoom_x, lay.zoom_y, lay.zoom_w, lay.zoom_h)
          ? zoom_seg_at_x(&lay, ui->hover_x) : -1;
        int z_prs = (z_hov >= 0 && ui->mouse_down) ? z_hov : -1;
        int z_foc = (tb_foc && ui->toolbar_focus == DP_VIEWER_TB_ZOOM) ? zi : -1;
        dp_ui_draw_seg_ex(dst, W, H, lay.zoom_x, lay.zoom_y, lay.zoom_w, lay.zoom_h,
                          ZOOM_LABS, NULL, 3, zi, z_hov, z_foc, z_prs, -1, DP_FONT_13_5, pal);
        if (tb_foc && ui->toolbar_focus == DP_VIEWER_TB_ZOOM) {
          dp_ui_draw_outline(dst, W, H, lay.zoom_x, lay.zoom_y, lay.zoom_w, lay.zoom_h,
                             DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->blue);
        }

        if (pic->is_builtin_sheet) {
          char plbl[32];
          snprintf(plbl, sizeof plbl, "Pal: %s", dp_viewer_palette_name(ui->palette_idx));
          int pal_hov = point_in_box(ui->hover_x, ui->hover_y, lay.pal_x, lay.tb_row2_y, lay.pal_w, lay.zoom_h);
          int pal_dy = (pal_hov && ui->mouse_down) ? 2 : 0;
          draw_outer_notched(dst, W, H, lay.pal_x, lay.tb_row2_y + pal_dy, lay.pal_w, lay.zoom_h,
                             pal_hov ? pal->hover : pal->paper, pal_hov ? pal->blue : pal->line);
          int pal_tw = dp_font_measure(DP_FONT_13_5, plbl);
          int pal_tx = (pal_tw <= lay.pal_w - 20) ? (lay.pal_x + (lay.pal_w - pal_tw) / 2) : (lay.pal_x + 10);
          dp_font_draw_clipped(dst, W, H, pal_tx, text_y(lay.tb_row2_y + pal_dy, lay.zoom_h, DP_FONT_13_5),
                               lay.pal_w - 20, DP_FONT_13_5, pal->ink, plbl);
          if (tb_foc && ui->toolbar_focus == DP_VIEWER_TB_PALETTE) {
            dp_ui_draw_outline(dst, W, H, lay.pal_x, lay.tb_row2_y + pal_dy, lay.pal_w, lay.zoom_h,
                               DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->blue);
          }

          /* Visible 4bpp / 8bpp badge control */
          const char *bpp_lbl = ui->bpp_mode ? "8bpp" : "4bpp";
          int bpp_hov = point_in_box(ui->hover_x, ui->hover_y, lay.bpp_x, lay.tb_row2_y, lay.bpp_w, lay.zoom_h);
          int bpp_dy = (bpp_hov && ui->mouse_down) ? 2 : 0;
          uint32_t bpp_bg = ui->bpp_mode ? (bpp_hov ? pal->act : pal->sky) : (bpp_hov ? pal->hover : pal->paper);
          uint32_t bpp_bd = ui->bpp_mode ? bpp_bg : (bpp_hov ? pal->blue : pal->line);
          uint32_t bpp_fg = ui->bpp_mode ? (bpp_hov ? pal->on_act : DP_TOK_ON_SKY) : pal->ink;
          draw_outer_notched(dst, W, H, lay.bpp_x, lay.tb_row2_y + bpp_dy, lay.bpp_w, lay.zoom_h,
                             bpp_bg, bpp_bd);
          int blw = dp_font_measure(DP_FONT_13_5, bpp_lbl);
          dp_font_draw(dst, W, H, lay.bpp_x + (lay.bpp_w - blw) / 2,
                       text_y(lay.tb_row2_y + bpp_dy, lay.zoom_h, DP_FONT_13_5),
                       DP_FONT_13_5, bpp_fg, bpp_lbl);
          if (tb_foc && ui->toolbar_focus == DP_VIEWER_TB_BPP) {
            dp_ui_draw_outline(dst, W, H, lay.bpp_x, lay.tb_row2_y + bpp_dy, lay.bpp_w, lay.zoom_h,
                               DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->blue);
          }

          int prev_hov = point_in_box(ui->hover_x, ui->hover_y, lay.pg_prev_x, lay.zoom_y, lay.pg_btn_w, lay.zoom_h);
          int prev_dy = (prev_hov && ui->mouse_down) ? 2 : 0;
          draw_outer_notched(dst, W, H, lay.pg_prev_x, lay.zoom_y + prev_dy, lay.pg_btn_w, lay.zoom_h,
                             prev_hov ? pal->hover : pal->paper, prev_hov ? pal->blue : pal->line);
          int lw_lt = dp_font_measure(DP_FONT_13_5, "<");
          dp_font_draw(dst, W, H, lay.pg_prev_x + (lay.pg_btn_w - lw_lt) / 2,
                       text_y(lay.zoom_y + prev_dy, lay.zoom_h, DP_FONT_13_5),
                       DP_FONT_13_5, pal->ink, "<");
          if (tb_foc && ui->toolbar_focus == DP_VIEWER_TB_PAGE_PREV) {
            dp_ui_draw_outline(dst, W, H, lay.pg_prev_x, lay.zoom_y + prev_dy, lay.pg_btn_w, lay.zoom_h,
                               DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->blue);
          }

          char pg[16];
          snprintf(pg, sizeof pg, "%u/%u", (unsigned)(ui->offset_page + 1u),
                   (unsigned)(doc->max_pages ? doc->max_pages : 1u));
          int pgw = dp_font_measure(DP_FONT_13_5, pg);
          int pg_tx = lay.pg_prev_x + lay.pg_btn_w + (lay.pg_lbl_w - pgw) / 2;
          if (pg_tx < lay.pg_prev_x + lay.pg_btn_w + 2) pg_tx = lay.pg_prev_x + lay.pg_btn_w + 2;
          dp_font_draw_clipped(dst, W, H, pg_tx, text_y(lay.zoom_y, lay.zoom_h, DP_FONT_13_5),
                               lay.pg_lbl_w - 2, DP_FONT_13_5, pal->dim, pg);

          int next_hov = point_in_box(ui->hover_x, ui->hover_y, lay.pg_next_x, lay.zoom_y, lay.pg_btn_w, lay.zoom_h);
          int next_dy = (next_hov && ui->mouse_down) ? 2 : 0;
          draw_outer_notched(dst, W, H, lay.pg_next_x, lay.zoom_y + next_dy, lay.pg_btn_w, lay.zoom_h,
                             next_hov ? pal->hover : pal->paper, next_hov ? pal->blue : pal->line);
          int lw_gt = dp_font_measure(DP_FONT_13_5, ">");
          dp_font_draw(dst, W, H, lay.pg_next_x + (lay.pg_btn_w - lw_gt) / 2,
                       text_y(lay.zoom_y + next_dy, lay.zoom_h, DP_FONT_13_5),
                       DP_FONT_13_5, pal->ink, ">");
          if (tb_foc && ui->toolbar_focus == DP_VIEWER_TB_PAGE_NEXT) {
            dp_ui_draw_outline(dst, W, H, lay.pg_next_x, lay.zoom_y + next_dy, lay.pg_btn_w, lay.zoom_h,
                               DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->blue);
          }
        }

        render_picture_canvas(ui, &lay, pic, pal, dst);
        if (det_content_foc) {
          dp_ui_draw_outline(dst, W, H, lay.canvas_x, lay.canvas_y, lay.canvas_w, lay.canvas_h,
                             DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->blue);
        }
      } else if (cur && cur->kind == DP_VIEWER_PART_SOUNDS) {
        dp_font_draw_clipped(dst, W, H, lay.det_x + lay.pad_x, text_y(lay.det_y, lay.det_head_h - 2, DP_FONT_13_5),
                             lay.det_w - lay.pad_x * 2, DP_FONT_13_5, pal->dim, "Playable sounds decoded in memory");
        dp_ui_fill_rect(dst, W, H, lay.det_x, lay.det_y + lay.det_head_h - 2, lay.det_w, 2, pal->line);
        if (doc->sound_count == 0u) {
          draw_words(dst, W, H, lay.det_x + lay.pad_x, lay.snd_y, LABEL_LINE, lay.det_w - lay.pad_x * 2,
                     DP_FONT_15, pal->dim, "No sound banks or audio tracks found in this copy window.");
          if (det_content_foc) {
            dp_ui_draw_outline(dst, W, H, lay.det_x, lay.det_y, lay.det_w, lay.det_h,
                               DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->blue);
          }
        } else {
          int s_in_x = lay.det_x + 4;
          int s_in_y = lay.det_y + lay.det_head_h;
          int s_in_w = lay.det_w - 8;
          int s_in_h = lay.det_h - lay.det_head_h - 4;
          int s_top_fade = (ui->sound_scroll > 0) ? clamp_fade_px(DP_TOK_FADE_TROPHIES_TOP_PX, s_in_h) : 0;
          int s_bot_fade = (ui->sound_scroll + lay.vis_sounds < (int)doc->sound_count)
            ? clamp_fade_px(DP_TOK_FADE_TROPHIES_BOT_PX, s_in_h) : 0;
          if (s_top_fade > 0 || s_bot_fade > 0) {
            dp_ui_fade_capture(&ui->fade_buf, dst, W, H, s_in_x, s_in_y, s_in_w, s_in_h, s_top_fade, s_bot_fade);
          }

          int show_wave = (lay.det_w >= 340);
          int phone_w = (lay.w <= DP_TOK_BP_PHONE_W);
          int sy0 = lay.snd_y;
          int sx = lay.det_x + lay.pad_x;
          int sw = lay.det_w - lay.pad_x * 2;
          int foc_sy = -1, foc_rh = 0;

          for (int r = 0; r < lay.vis_sounds; r++) {
            int si = ui->sound_scroll + r;
            if (si >= (int)doc->sound_count) break;
            const dp_viewer_sound *snd = &doc->sounds[si];
            int sy = sy0 + r * lay.snd_row_h;
            int rh = lay.snd_row_h - lay.snd_gap;
            int foc = (si == ui->sound_idx);
            int playing = (si == ui->playing_sound);
            int hov = point_in_box(ui->hover_x, ui->hover_y, sx, sy, sw, rh);
            draw_outer_notched(dst, W, H, sx, sy, sw, rh, hov ? pal->hover : pal->paper, pal->line);
            if (det_content_foc && foc) {
              foc_sy = sy;
              foc_rh = rh;
            }

            int pbw = 78;
            int pbh = phone_w ? DP_TOK_TOUCH_BTN_MIN_H : 30;
            if (pbh > rh - 8) pbh = rh - 8;
            int pbx = sx + sw - 14 - pbw;
            int wx = pbx - 12 - 78;
            int max_sw = (show_wave ? (wx - 12) : (pbx - 12)) - (sx + 16);
            if (max_sw < 64) max_sw = 64;

            int text_top = sy + (rh - 40) / 2;
            dp_font_draw_clipped(dst, W, H, sx + 16, text_y(text_top, 20, DP_FONT_13_5),
                                 max_sw, DP_FONT_13_5, pal->ink, snd->title);
            double secs = snd->sample_rate > 0u ? (double)snd->sample_count / (double)snd->sample_rate : 0.0;
            char meta[64];
            double total_s = (playing && ui->play_duration_s > 0.0f) ? (double)ui->play_duration_s : secs;
            if (playing && total_s > 0.0) {
              double elapsed_s = (double)ui->play_phase * total_s;
              snprintf(meta, sizeof meta, "%.2fs / %.2fs  \xC2\xB7  %u Hz",
                       elapsed_s, total_s, (unsigned)snd->sample_rate);
            } else {
              snprintf(meta, sizeof meta, "%.2fs  \xC2\xB7  %u Hz", secs, (unsigned)snd->sample_rate);
            }
            dp_font_draw_clipped(dst, W, H, sx + 16, text_y(text_top + 22, 18, DP_FONT_13_5),
                                 max_sw, DP_FONT_13_5, pal->dim, meta);

            if (show_wave) {
              int wy = sy + (rh - 22) / 2;
              dp_ui_draw_notched_box(dst, W, H, wx, wy, 78, 22, pal->page, pal->line, 1);
              int play_px = playing ? (int)(ui->play_phase * 72.0f + 0.5f) : -1;
              if (play_px > 71) play_px = 71;
              if (snd->left && snd->sample_count > 0u) {
                for (int bx = 0; bx < 72; bx += 2) {
                  uint32_t sidx = (uint32_t)(((uint64_t)bx * snd->sample_count) / 72u);
                  if (sidx >= snd->sample_count) sidx = snd->sample_count - 1u;
                  float amp = snd->left[sidx];
                  if (amp < 0.0f) amp = -amp;
                  int bh = (int)(amp * 16.0f);
                  if (bh < 2) bh = 2;
                  if (bh > 16) bh = 16;
                  uint32_t bar_col = pal->ok;
                  if (playing) bar_col = (bx <= play_px) ? pal->blue : pal->dim;
                  dp_ui_fill_rect(dst, W, H, wx + 3 + bx, wy + (22 - bh) / 2, 1, bh, bar_col);
                }
              }
              if (playing && play_px >= 0) {
                dp_ui_fill_rect(dst, W, H, wx + 3 + play_px, wy + 2, 2, 18, pal->ink);
              }
            }

            int pby = sy + (rh - pbh) / 2;
            int pbhov = point_in_box(ui->hover_x, ui->hover_y, pbx, pby, pbw, pbh);
            if (pbhov && ui->mouse_down) pby += 2;
            uint32_t pbg;
            if (playing) {
              pbg = pbhov ? (ui->theme_mode == DP_THEME_MODE_DARK ? pal->blue : pal->ink) : pal->act;
            } else {
              pbg = pbhov ? pal->act : pal->sky;
            }
            uint32_t pfg = (playing || pbhov) ? pal->on_act : DP_TOK_ON_SKY;
            draw_outer_notched(dst, W, H, pbx, pby, pbw, pbh, pbg, pbg);
            const char *pl = playing ? "Stop" : "Play";
            int plw = dp_font_measure(DP_FONT_13_5, pl);
            dp_font_draw(dst, W, H, pbx + (pbw - plw) / 2, text_y(pby, pbh, DP_FONT_13_5),
                         DP_FONT_13_5, pfg, pl);
          }

          if (s_top_fade > 0 || s_bot_fade > 0) {
            dp_ui_fade_apply(&ui->fade_buf, dst, W, H, s_in_x, s_in_y, s_in_w, s_in_h, s_top_fade, s_bot_fade);
          }
          if (foc_sy >= 0) {
            dp_ui_draw_outline(dst, W, H, sx, foc_sy, sw, foc_rh,
                               DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->blue);
          }
        }
      }
    }

    /* Drag-and-drop overlay scrim + dashed frame */
    if (ui->drag_hover) {
      int dx = lay.col_x + 2, dy = lay.body_y, dw = lay.col_w - 4, dh = lay.body_h;
      uint32_t scrim = 0xC4000000u | (pal->page & 0x00FFFFFFu);
      dp_ui_blend_rect(dst, W, H, dx, dy, dw, dh, scrim);
      dp_ui_draw_dashed_rect(dst, W, H, dx + 6, dy + 6, dw - 12, dh - 12, 2, 8, pal->blue);
      const char *drop_msg = "Drop your game copy to inspect";
      int mw = dp_font_measure(DP_FONT_15, drop_msg);
      int pw = mw + 32;
      if (pw > dw - 24) pw = dw - 24;
      int ph = 42;
      int px = dx + (dw - pw) / 2;
      int py = dy + (dh - ph) / 2;
      dp_ui_draw_notched_box(dst, W, H, px, py, pw, ph, pal->paper, pal->blue, 2);
      dp_font_draw_clipped(dst, W, H, px + 16, text_y(py, ph, DP_FONT_15),
                           pw - 32, DP_FONT_15, pal->ink, drop_msg);
    }

    if (ui->note[0]) {
      draw_words_bounded(dst, W, H, lay.col_x, lay.note_y, SUB_LINE, lay.col_w, 3,
                         DP_FONT_13_5, ui->note_is_error ? pal->err : pal->ok, ui->note);
    }

    /* Top bar corners: dolphin logo and sound status button */
    dp_mark_draw(dst, W, H, DP_TOK_BAR_MARK_X, (lay.top_h - DP_TOK_BAR_MARK_PX) / 2,
                 DP_TOK_BAR_MARK_PX, ui->logo_pose, ui->logo_colour, ui->theme_mode, 1);
    dp_ui_status_box st = lay.status;
    int st_hov = point_in_box(ui->hover_x, ui->hover_y, st.x, st.y, st.w, st.h);
    if (st_hov && ui->mouse_down) st.y += 2;
    dp_ui_draw_status_for(dst, W, H, &st, lay.top_h, ui->menu_sounds, st_hov, ui->input_mode, pal);

    /* Bottom-left ViewBar corner */
    int back_hov = point_in_box(ui->hover_x, ui->hover_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h);
    int back_dy = (back_hov && ui->mouse_down) ? 2 : 0;
    dp_ui_draw_corner_for(dst, W, H, lay.back_x, lay.corner_y + back_dy, lay.back_w, lay.corner_h,
                          DP_HINT_BACK, ui->input_mode, DP_ICON_BACK, pal->ink, back_hov, pal->line, pal);
    if (ui->keyed && ui->focus_pane == DP_VIEWER_PANE_BACK) {
      dp_ui_draw_outline(dst, W, H, lay.back_x, lay.corner_y + back_dy, lay.back_w, lay.corner_h,
                         DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->blue);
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

static void cycle_focus_pane(dp_viewer_ui *ui, const dp_viewer_doc *doc) {
  if (!doc || !doc->has_copy) {
    ui->focus_pane = (ui->focus_pane == DP_VIEWER_PANE_BACK)
      ? DP_VIEWER_PANE_DETAIL_CONTENT : DP_VIEWER_PANE_BACK;
    return;
  }
  if (ui->focus_pane == DP_VIEWER_PANE_PARTS) {
    ui->focus_pane = has_toolbar(ui, doc) ? DP_VIEWER_PANE_DETAIL_TOOLBAR : DP_VIEWER_PANE_DETAIL_CONTENT;
  } else if (ui->focus_pane == DP_VIEWER_PANE_DETAIL_TOOLBAR) {
    ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
  } else if (ui->focus_pane == DP_VIEWER_PANE_DETAIL_CONTENT) {
    ui->focus_pane = DP_VIEWER_PANE_BACK;
  } else {
    ui->focus_pane = DP_VIEWER_PANE_PARTS;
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
  if (!ui || is_closing(ui)) return DP_VIEWER_ACT_NONE;

  int mouse_moved = (ui->mouse_seen && mouse_x >= 0 && mouse_y >= 0 &&
                     (mouse_x != ui->prev_mouse_x || mouse_y != ui->prev_mouse_y));
  if (mouse_x >= 0 && mouse_y >= 0) {
    ui->hover_x = mouse_x;
    ui->hover_y = mouse_y;
    ui->prev_mouse_x = mouse_x;
    ui->prev_mouse_y = mouse_y;
    ui->mouse_seen = 1;
  }
  if (ui_keys) ui->keyed = 1;
  if (mouse_clicked) ui->keyed = 0;
  if (ui_keys || mouse_wheel_y) ui->lists_free = 0;

  viewer_layout lay;
  compute_layout(ui, doc, &lay);
  clamp_state(ui, doc, &lay);

  if (ui_keys & DP_UI_BACK) {
    emit_sound(ui, DP_UI_SND_CLOSE);
    return DP_VIEWER_ACT_BACK;
  }
  if (ui_keys & DP_UI_THEME) {
    emit_sound(ui, DP_UI_SND_TICK);
    return DP_VIEWER_ACT_THEME;
  }
  if (ui_keys & DP_UI_SOUND) {
    emit_sound(ui, DP_UI_SND_TICK);
    return DP_VIEWER_ACT_SOUND;
  }

  if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.status.x, lay.status.y, lay.status.w, lay.status.h)) {
    emit_sound(ui, DP_UI_SND_TICK);
    return DP_VIEWER_ACT_SOUND;
  }
  if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h)) {
    emit_sound(ui, DP_UI_SND_CLOSE);
    return DP_VIEWER_ACT_BACK;
  }

  if (!doc || !doc->has_copy) {
    ui->pic_dragging = 0;
    if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.pick_x, lay.pick_y, lay.pick_w, lay.pick_h)) {
      emit_sound(ui, DP_UI_SND_OPEN);
      return DP_VIEWER_ACT_PICK_FILE;
    }
    if (ui_keys & DP_UI_NEXT_PANE) {
      cycle_focus_pane(ui, doc);
      emit_sound(ui, DP_UI_SND_MOVE);
      return DP_VIEWER_ACT_NONE;
    }
    if (ui_keys & (DP_UI_UP | DP_UI_HOME)) {
      if (ui->focus_pane != DP_VIEWER_PANE_DETAIL_CONTENT) {
        ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
      return DP_VIEWER_ACT_NONE;
    }
    if (ui_keys & (DP_UI_DOWN | DP_UI_END)) {
      if (ui->focus_pane != DP_VIEWER_PANE_BACK) {
        ui->focus_pane = DP_VIEWER_PANE_BACK;
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
      return DP_VIEWER_ACT_NONE;
    }
    if (ui_keys & DP_UI_ACTIVATE) {
      if (ui->focus_pane == DP_VIEWER_PANE_BACK) {
        emit_sound(ui, DP_UI_SND_CLOSE);
        return DP_VIEWER_ACT_BACK;
      }
      emit_sound(ui, DP_UI_SND_OPEN);
      return DP_VIEWER_ACT_PICK_FILE;
    }
    return DP_VIEWER_ACT_NONE;
  }

  /* Mouse wheel over Parts rail scrolls part list independently */
  if (mouse_wheel_y != 0 && point_in_box(mouse_x, mouse_y, lay.rail_x, lay.rail_y, lay.rail_w, lay.rail_h)) {
    int max_ps = (int)doc->part_count - lay.vis_parts;
    if (max_ps < 0) max_ps = 0;
    int prev_ps = ui->part_scroll;
    ui->part_scroll += (mouse_wheel_y > 0) ? -1 : 1;
    if (ui->part_scroll < 0) ui->part_scroll = 0;
    if (ui->part_scroll > max_ps) ui->part_scroll = max_ps;
    ui->lists_free = 1;
    emit_sound(ui, (ui->part_scroll != prev_ps) ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
    return DP_VIEWER_ACT_NONE;
  }

  /* Left rail clicks */
  if (mouse_clicked) {
    int rx = lay.rail_x + lay.pad_x;
    int rw = lay.rail_w - lay.pad_x * 2;
    int rh = lay.part_row_h - lay.part_gap;
    for (int row = 0; row < lay.vis_parts; row++) {
      int idx = ui->part_scroll + row;
      if (idx >= (int)doc->part_count) break;
      int ry = lay.rail_list_y + row * lay.part_row_h;
      if (point_in_box(mouse_x, mouse_y, rx, ry, rw, rh)) {
        int changed = (ui->part_idx != idx);
        ui->part_idx = idx;
        ui->lists_free = 0;
        ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
        reset_pic_scroll(ui);
        clamp_state(ui, doc, &lay);
        emit_sound(ui, changed ? DP_UI_SND_MOVE : DP_UI_SND_TICK);
        return DP_VIEWER_ACT_NONE;
      }
    }
  }

  /* Direct part switch shortcuts (Q/E or LB/RB) */
  if (ui_keys & (DP_UI_PREV_PART | DP_UI_NEXT_PART)) {
    if (doc->part_count > 0u) {
      int dir = (ui_keys & DP_UI_PREV_PART) ? -1 : 1;
      ui->part_idx = (ui->part_idx + (int)doc->part_count + dir) % (int)doc->part_count;
      ui->lists_free = 0;
      if (ui->focus_pane != DP_VIEWER_PANE_PARTS) ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
      reset_pic_scroll(ui);
      clamp_state(ui, doc, &lay);
      emit_sound(ui, DP_UI_SND_MOVE);
    }
    return DP_VIEWER_ACT_NONE;
  }

  /* Tab pane cycle */
  if (ui_keys & DP_UI_NEXT_PANE) {
    cycle_focus_pane(ui, doc);
    clamp_state(ui, doc, &lay);
    emit_sound(ui, DP_UI_SND_MOVE);
    return DP_VIEWER_ACT_NONE;
  }

  const dp_viewer_part *cur = (ui->part_idx >= 0 && (uint32_t)ui->part_idx < doc->part_count)
    ? &doc->parts[ui->part_idx] : NULL;

  /* Direct pointer & shortcut handling for active detail content */
  if (cur && cur->kind == DP_VIEWER_PART_PICTURE && cur->pic_index < doc->picture_count) {
    const dp_viewer_picture *pic = &doc->pictures[cur->pic_index];

    if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.zoom_x, lay.zoom_y, lay.zoom_w, lay.zoom_h)) {
      int seg = zoom_seg_at_x(&lay, mouse_x);
      ui->zoom = (seg == 0) ? 1 : ((seg == 1) ? 2 : 4);
      reset_pic_scroll(ui);
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_VIEWER_ACT_NONE;
    }
    if (pic->is_builtin_sheet) {
      if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.pal_x, lay.tb_row2_y, lay.pal_w, lay.zoom_h)) {
        ui->palette_idx = (ui->palette_idx + 1) % DP_VIEWER_PALETTE_COUNT;
        emit_sound(ui, DP_UI_SND_TICK);
        return DP_VIEWER_ACT_UPDATE_SHEET;
      }
      if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.bpp_x, lay.tb_row2_y, lay.bpp_w, lay.zoom_h)) {
        ui->bpp_mode = !ui->bpp_mode;
        emit_sound(ui, DP_UI_SND_TICK);
        return DP_VIEWER_ACT_UPDATE_SHEET;
      }
      if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.pg_prev_x, lay.zoom_y, lay.pg_btn_w, lay.zoom_h)) {
        uint32_t mp = doc->max_pages ? doc->max_pages : 1u;
        ui->offset_page = (ui->offset_page + mp - 1u) % mp;
        emit_sound(ui, DP_UI_SND_TICK);
        return DP_VIEWER_ACT_UPDATE_SHEET;
      }
      if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.pg_next_x, lay.zoom_y, lay.pg_btn_w, lay.zoom_h)) {
        uint32_t mp = doc->max_pages ? doc->max_pages : 1u;
        ui->offset_page = (ui->offset_page + 1u) % mp;
        emit_sound(ui, DP_UI_SND_TICK);
        return DP_VIEWER_ACT_UPDATE_SHEET;
      }
    }

    /* Mouse click-drag panning on zoomed Picture canvas */
    if (!ui->mouse_down) {
      ui->pic_dragging = 0;
    } else if (!ui->pic_dragging) {
      if (point_in_box(mouse_x, mouse_y, lay.canvas_x, lay.canvas_y, lay.canvas_w, lay.canvas_h)) {
        ui->pic_dragging = 1;
        ui->drag_last_x = mouse_x;
        ui->drag_last_y = mouse_y;
        ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
      }
    } else {
      int dx = ui->drag_last_x - mouse_x;
      int dy = ui->drag_last_y - mouse_y;
      if (dx != 0 || dy != 0) {
        ui->pic_scroll_x += dx;
        ui->pic_scroll_y += dy;
        clamp_picture(ui, pic, &lay);
        snap_pic_scroll(ui);
        ui->drag_last_x = mouse_x;
        ui->drag_last_y = mouse_y;
      }
    }

    /* Direct keyboard/gamepad picture shortcuts (work across any focused pane) */
    if (ui_keys & DP_UI_ZOOM) {
      ui->zoom = (ui->zoom == 1) ? 2 : (ui->zoom == 2 ? 4 : 1);
      reset_pic_scroll(ui);
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_VIEWER_ACT_NONE;
    }
    if (pic->is_builtin_sheet && (ui_keys & DP_UI_PLAY)) {
      ui->palette_idx = (ui->palette_idx + 1) % DP_VIEWER_PALETTE_COUNT;
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_VIEWER_ACT_UPDATE_SHEET;
    }
    if (pic->is_builtin_sheet && (ui_keys & DP_UI_SECONDARY)) {
      ui->bpp_mode = !ui->bpp_mode;
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_VIEWER_ACT_UPDATE_SHEET;
    }
    if (pic->is_builtin_sheet && (ui_keys & (DP_UI_PAGE_PREV | DP_UI_PAGE_NEXT))) {
      uint32_t mp = doc->max_pages ? doc->max_pages : 1u;
      if (ui_keys & DP_UI_PAGE_PREV) ui->offset_page = (ui->offset_page + mp - 1u) % mp;
      else ui->offset_page = (ui->offset_page + 1u) % mp;
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_VIEWER_ACT_UPDATE_SHEET;
    }

    if (mouse_wheel_y != 0) {
      int prev_y = ui->pic_scroll_y;
      ui->pic_scroll_y += (mouse_wheel_y > 0) ? -24 : 24;
      clamp_picture(ui, pic, &lay);
      ui->pic_last_y = ui->pic_scroll_y;
      if (!ui->animate_scroll) snap_pic_scroll(ui);
      emit_sound(ui, (ui->pic_scroll_y != prev_y) ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
      return DP_VIEWER_ACT_NONE;
    }
  } else {
    ui->pic_dragging = 0;
  }

  if (cur && cur->kind == DP_VIEWER_PART_SOUNDS && doc->sound_count > 0u) {
    if (mouse_moved || mouse_clicked) {
      int sy0 = lay.snd_y;
      int sx = lay.det_x + lay.pad_x;
      int sw = lay.det_w - lay.pad_x * 2;
      int rh = lay.snd_row_h - lay.snd_gap;
      int phone_w = (lay.w <= DP_TOK_BP_PHONE_W);
      for (int r = 0; r < lay.vis_sounds; r++) {
        int si = ui->sound_scroll + r;
        if (si >= (int)doc->sound_count) break;
        int sy = sy0 + r * lay.snd_row_h;
        if (point_in_box(mouse_x, mouse_y, sx, sy, sw, rh)) {
          ui->sound_idx = si;
          if (mouse_clicked) ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
          int pbw = 78;
          int pbh = phone_w ? DP_TOK_TOUCH_BTN_MIN_H : 30;
          if (pbh > rh - 8) pbh = rh - 8;
          int pbx = sx + sw - 14 - pbw;
          int pby = sy + (rh - pbh) / 2;
          if (mouse_clicked && point_in_box(mouse_x, mouse_y, pbx, pby, pbw, pbh)) {
            emit_sound(ui, DP_UI_SND_TICK);
            return DP_VIEWER_ACT_TOGGLE_PLAY;
          }
          break;
        }
      }
    }
    if (ui_keys & DP_UI_PLAY) {
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_VIEWER_ACT_TOGGLE_PLAY;
    }
    if (ui_keys & DP_UI_SECONDARY) {
      emit_sound(ui, DP_UI_SND_CLOSE);
      return DP_VIEWER_ACT_STOP_AUDIO;
    }
    if (mouse_wheel_y != 0) {
      int prev_s = ui->sound_idx;
      ui->sound_idx += (mouse_wheel_y > 0) ? -1 : 1;
      clamp_state(ui, doc, &lay);
      emit_sound(ui, (ui->sound_idx != prev_s) ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
      return DP_VIEWER_ACT_NONE;
    }
  }

  if (cur && cur->kind == DP_VIEWER_PART_FACTS && mouse_wheel_y != 0) {
    int prev_f = ui->fact_scroll;
    ui->fact_scroll += (mouse_wheel_y > 0) ? -1 : 1;
    clamp_state(ui, doc, &lay);
    emit_sound(ui, (ui->fact_scroll != prev_f) ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
    return DP_VIEWER_ACT_NONE;
  }

  /* Pane-scoped keyboard & gamepad navigation */
  if (ui->focus_pane == DP_VIEWER_PANE_BACK) {
    if (ui_keys & DP_UI_ACTIVATE) {
      emit_sound(ui, DP_UI_SND_CLOSE);
      return DP_VIEWER_ACT_BACK;
    }
    if (ui_keys & (DP_UI_UP | DP_UI_RIGHT)) {
      ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
      emit_sound(ui, DP_UI_SND_MOVE);
    } else if (ui_keys & (DP_UI_LEFT | DP_UI_HOME)) {
      ui->focus_pane = DP_VIEWER_PANE_PARTS;
      emit_sound(ui, DP_UI_SND_MOVE);
    } else if (ui_keys & (DP_UI_DOWN | DP_UI_END)) {
      emit_sound(ui, DP_UI_SND_EDGE);
    }
    return DP_VIEWER_ACT_NONE;
  }

  if (ui->focus_pane == DP_VIEWER_PANE_PARTS) {
    int cnt = (int)doc->part_count;
    if (ui_keys & DP_UI_UP) {
      if (ui->part_idx > 0) {
        ui->part_idx--;
        reset_pic_scroll(ui);
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_DOWN) {
      if (ui->part_idx + 1 < cnt) {
        ui->part_idx++;
        reset_pic_scroll(ui);
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        ui->focus_pane = DP_VIEWER_PANE_BACK;
        emit_sound(ui, DP_UI_SND_MOVE);
      }
    } else if (ui_keys & DP_UI_HOME) {
      if (ui->part_idx != 0) {
        ui->part_idx = 0;
        reset_pic_scroll(ui);
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_END) {
      if (cnt > 0 && ui->part_idx != cnt - 1) {
        ui->part_idx = cnt - 1;
        reset_pic_scroll(ui);
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & (DP_UI_RIGHT | DP_UI_ACTIVATE)) {
      ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
      emit_sound(ui, DP_UI_SND_MOVE);
    } else if (ui_keys & DP_UI_LEFT) {
      emit_sound(ui, DP_UI_SND_EDGE);
    }
    return DP_VIEWER_ACT_NONE;
  }

  if (ui->focus_pane == DP_VIEWER_PANE_DETAIL_TOOLBAR) {
    const dp_viewer_picture *pic = current_picture(ui, doc);
    if (!pic) {
      ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
      return DP_VIEWER_ACT_NONE;
    }
    int max_tb = toolbar_max_ctrl(ui, doc);
    if (ui_keys & DP_UI_LEFT) {
      if (ui->toolbar_focus > DP_VIEWER_TB_ZOOM) {
        ui->toolbar_focus--;
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        ui->focus_pane = DP_VIEWER_PANE_PARTS;
        emit_sound(ui, DP_UI_SND_MOVE);
      }
    } else if (ui_keys & DP_UI_RIGHT) {
      if (ui->toolbar_focus < max_tb) {
        ui->toolbar_focus++;
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_HOME) {
      if (ui->toolbar_focus != DP_VIEWER_TB_ZOOM) {
        ui->toolbar_focus = DP_VIEWER_TB_ZOOM;
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_END) {
      if (ui->toolbar_focus != max_tb) {
        ui->toolbar_focus = max_tb;
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_UP) {
      ui->focus_pane = DP_VIEWER_PANE_PARTS;
      emit_sound(ui, DP_UI_SND_MOVE);
    } else if (ui_keys & DP_UI_DOWN) {
      ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
      emit_sound(ui, DP_UI_SND_MOVE);
    } else if (ui_keys & DP_UI_ACTIVATE) {
      if (ui->toolbar_focus == DP_VIEWER_TB_ZOOM) {
        ui->zoom = (ui->zoom == 1) ? 2 : (ui->zoom == 2 ? 4 : 1);
        reset_pic_scroll(ui);
        emit_sound(ui, DP_UI_SND_TICK);
        return DP_VIEWER_ACT_NONE;
      }
      if (pic->is_builtin_sheet) {
        if (ui->toolbar_focus == DP_VIEWER_TB_PALETTE) {
          ui->palette_idx = (ui->palette_idx + 1) % DP_VIEWER_PALETTE_COUNT;
          emit_sound(ui, DP_UI_SND_TICK);
          return DP_VIEWER_ACT_UPDATE_SHEET;
        }
        if (ui->toolbar_focus == DP_VIEWER_TB_BPP) {
          ui->bpp_mode = !ui->bpp_mode;
          emit_sound(ui, DP_UI_SND_TICK);
          return DP_VIEWER_ACT_UPDATE_SHEET;
        }
        if (ui->toolbar_focus == DP_VIEWER_TB_PAGE_PREV) {
          uint32_t mp = doc->max_pages ? doc->max_pages : 1u;
          ui->offset_page = (ui->offset_page + mp - 1u) % mp;
          emit_sound(ui, DP_UI_SND_TICK);
          return DP_VIEWER_ACT_UPDATE_SHEET;
        }
        if (ui->toolbar_focus == DP_VIEWER_TB_PAGE_NEXT) {
          uint32_t mp = doc->max_pages ? doc->max_pages : 1u;
          ui->offset_page = (ui->offset_page + 1u) % mp;
          emit_sound(ui, DP_UI_SND_TICK);
          return DP_VIEWER_ACT_UPDATE_SHEET;
        }
      }
    }
    return DP_VIEWER_ACT_NONE;
  }

  /* DP_VIEWER_PANE_DETAIL_CONTENT */
  if (cur && cur->kind == DP_VIEWER_PART_FACTS) {
    int max_f = fact_scroll_max(doc, &lay);
    if (ui_keys & DP_UI_HOME) {
      if (ui->fact_scroll > 0) {
        ui->fact_scroll = 0;
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_END) {
      if (ui->fact_scroll < max_f) {
        ui->fact_scroll = max_f;
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_UP) {
      if (ui->fact_scroll > 0) {
        ui->fact_scroll--;
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        ui->focus_pane = DP_VIEWER_PANE_PARTS;
        emit_sound(ui, DP_UI_SND_MOVE);
      }
    } else if (ui_keys & DP_UI_DOWN) {
      if (ui->fact_scroll < max_f) {
        ui->fact_scroll++;
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        ui->focus_pane = DP_VIEWER_PANE_BACK;
        emit_sound(ui, DP_UI_SND_MOVE);
      }
    } else if (ui_keys & DP_UI_LEFT) {
      ui->focus_pane = DP_VIEWER_PANE_PARTS;
      emit_sound(ui, DP_UI_SND_MOVE);
    } else if (ui_keys & DP_UI_RIGHT) {
      emit_sound(ui, DP_UI_SND_EDGE);
    }
    clamp_state(ui, doc, &lay);
    return DP_VIEWER_ACT_NONE;
  }

  if (cur && cur->kind == DP_VIEWER_PART_PICTURE && cur->pic_index < doc->picture_count) {
    const dp_viewer_picture *pic = &doc->pictures[cur->pic_index];
    int max_x = 0, max_y = 0;
    pic_scroll_bounds(ui, pic, &lay, &max_x, &max_y);
    if (ui_keys & DP_UI_HOME) {
      if (ui->pic_scroll_x != 0 || ui->pic_scroll_y != 0) {
        ui->pic_scroll_x = 0;
        ui->pic_scroll_y = 0;
        ui->pic_last_x = 0;
        ui->pic_last_y = 0;
        if (!ui->animate_scroll) snap_pic_scroll(ui);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_END) {
      if (ui->pic_scroll_x != max_x || ui->pic_scroll_y != max_y) {
        ui->pic_scroll_x = max_x;
        ui->pic_scroll_y = max_y;
        ui->pic_last_x = max_x;
        ui->pic_last_y = max_y;
        if (!ui->animate_scroll) snap_pic_scroll(ui);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_UP) {
      if (ui->pic_scroll_y > 0) {
        ui->pic_scroll_y -= 24;
        clamp_picture(ui, pic, &lay);
        ui->pic_last_y = ui->pic_scroll_y;
        if (!ui->animate_scroll) snap_pic_scroll(ui);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        ui->focus_pane = DP_VIEWER_PANE_DETAIL_TOOLBAR;
        emit_sound(ui, DP_UI_SND_MOVE);
      }
    } else if (ui_keys & DP_UI_DOWN) {
      if (ui->pic_scroll_y < max_y) {
        ui->pic_scroll_y += 24;
        clamp_picture(ui, pic, &lay);
        ui->pic_last_y = ui->pic_scroll_y;
        if (!ui->animate_scroll) snap_pic_scroll(ui);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        ui->focus_pane = DP_VIEWER_PANE_BACK;
        emit_sound(ui, DP_UI_SND_MOVE);
      }
    } else if (ui_keys & DP_UI_LEFT) {
      if (ui->pic_scroll_x > 0) {
        ui->pic_scroll_x -= 24;
        clamp_picture(ui, pic, &lay);
        ui->pic_last_x = ui->pic_scroll_x;
        if (!ui->animate_scroll) snap_pic_scroll(ui);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        ui->focus_pane = DP_VIEWER_PANE_PARTS;
        emit_sound(ui, DP_UI_SND_MOVE);
      }
    } else if (ui_keys & DP_UI_RIGHT) {
      if (ui->pic_scroll_x < max_x) {
        ui->pic_scroll_x += 24;
        clamp_picture(ui, pic, &lay);
        ui->pic_last_x = ui->pic_scroll_x;
        if (!ui->animate_scroll) snap_pic_scroll(ui);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_ACTIVATE) {
      ui->focus_pane = DP_VIEWER_PANE_DETAIL_TOOLBAR;
      emit_sound(ui, DP_UI_SND_MOVE);
    }
    return DP_VIEWER_ACT_NONE;
  }

  if (cur && cur->kind == DP_VIEWER_PART_SOUNDS) {
    if (doc->sound_count == 0u) {
      if (ui_keys & (DP_UI_UP | DP_UI_LEFT)) {
        ui->focus_pane = DP_VIEWER_PANE_PARTS;
        emit_sound(ui, DP_UI_SND_MOVE);
      } else if (ui_keys & DP_UI_DOWN) {
        ui->focus_pane = DP_VIEWER_PANE_BACK;
        emit_sound(ui, DP_UI_SND_MOVE);
      } else if (ui_keys & DP_UI_ACTIVATE) {
        emit_sound(ui, DP_UI_SND_EMPTY);
      }
      return DP_VIEWER_ACT_NONE;
    }
    int scnt = (int)doc->sound_count;
    if (ui_keys & DP_UI_HOME) {
      if (ui->sound_idx > 0) {
        ui->sound_idx = 0;
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_END) {
      if (ui->sound_idx < scnt - 1) {
        ui->sound_idx = scnt - 1;
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_UP) {
      if (ui->sound_idx > 0) {
        ui->sound_idx--;
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        ui->focus_pane = DP_VIEWER_PANE_PARTS;
        emit_sound(ui, DP_UI_SND_MOVE);
      }
    } else if (ui_keys & DP_UI_DOWN) {
      if (ui->sound_idx + 1 < scnt) {
        ui->sound_idx++;
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        ui->focus_pane = DP_VIEWER_PANE_BACK;
        emit_sound(ui, DP_UI_SND_MOVE);
      }
    } else if (ui_keys & DP_UI_LEFT) {
      ui->focus_pane = DP_VIEWER_PANE_PARTS;
      emit_sound(ui, DP_UI_SND_MOVE);
    } else if (ui_keys & DP_UI_RIGHT) {
      emit_sound(ui, DP_UI_SND_EDGE);
    } else if (ui_keys & DP_UI_ACTIVATE) {
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_VIEWER_ACT_TOGGLE_PLAY;
    }
  }

  return DP_VIEWER_ACT_NONE;
}

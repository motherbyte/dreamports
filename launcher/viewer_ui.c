/*
 * Interactive pixel-font split-pane Asset Viewer UI for the Dreamports native
 * launcher, matching launcher/settings_ui.c and src/styles/global.css. Renders
 * at native window resolution with zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "viewer_ui.h"
#include "canvas.h"
#include "font.h"
#include "tokens.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void viewer_picture_forget(void);

#define TITLE_LINE 32
#define SUB_LINE 20
#define LABEL_LINE 20
#define V_RGBA(r, g, b) (0xFF000000u | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))

static const uint32_t VIEWER_FALLBACK_PALETTES[DP_VIEWER_PALETTE_COUNT][16] = {
  /* 0: DMG Green */
  {
    V_RGBA(224, 248, 208), V_RGBA(136, 192, 112), V_RGBA(52, 104, 86), V_RGBA(8, 24, 32),
    V_RGBA(224, 248, 208), V_RGBA(180, 220, 160), V_RGBA(136, 192, 112), V_RGBA(94, 148, 99),
    V_RGBA(52, 104, 86), V_RGBA(30, 64, 59), V_RGBA(8, 24, 32), V_RGBA(168, 210, 140),
    V_RGBA(110, 170, 100), V_RGBA(72, 128, 92), V_RGBA(28, 48, 42), V_RGBA(242, 255, 232)
  },
  /* 1: Crisp Grayscale */
  {
    V_RGBA(16, 18, 24), V_RGBA(88, 92, 102), V_RGBA(168, 174, 184), V_RGBA(246, 248, 252),
    V_RGBA(32, 34, 40), V_RGBA(48, 52, 60), V_RGBA(68, 72, 82), V_RGBA(104, 110, 120),
    V_RGBA(124, 130, 142), V_RGBA(146, 152, 164), V_RGBA(186, 192, 202), V_RGBA(204, 210, 218),
    V_RGBA(222, 226, 234), V_RGBA(236, 240, 246), V_RGBA(60, 64, 72), V_RGBA(255, 255, 255)
  },
  /* 2: Vibrant Pixel */
  {
    V_RGBA(18, 24, 48), V_RGBA(255, 208, 64), V_RGBA(58, 152, 248), V_RGBA(242, 76, 88),
    V_RGBA(76, 212, 118), V_RGBA(250, 134, 56), V_RGBA(186, 114, 246), V_RGBA(255, 255, 255),
    V_RGBA(110, 134, 178), V_RGBA(248, 174, 198), V_RGBA(92, 224, 224), V_RGBA(180, 118, 72),
    V_RGBA(56, 84, 140), V_RGBA(208, 220, 242), V_RGBA(38, 122, 84), V_RGBA(140, 44, 62)
  },
  /* 3: Warm Amber fallback */
  {
    V_RGBA(24, 18, 14), V_RGBA(184, 124, 72), V_RGBA(232, 190, 134), V_RGBA(255, 242, 214),
    V_RGBA(64, 42, 28), V_RGBA(104, 68, 42), V_RGBA(144, 96, 56), V_RGBA(210, 156, 98),
    V_RGBA(246, 218, 168), V_RGBA(88, 128, 96), V_RGBA(128, 172, 134), V_RGBA(168, 78, 58),
    V_RGBA(218, 108, 82), V_RGBA(92, 104, 138), V_RGBA(148, 164, 198), V_RGBA(255, 250, 236)
  },
  /* 4: Cool Slate fallback */
  {
    V_RGBA(12, 20, 38), V_RGBA(56, 102, 168), V_RGBA(132, 188, 240), V_RGBA(236, 246, 255),
    V_RGBA(26, 42, 74), V_RGBA(40, 68, 118), V_RGBA(84, 142, 208), V_RGBA(176, 218, 252),
    V_RGBA(248, 198, 84), V_RGBA(218, 86, 106), V_RGBA(84, 198, 148), V_RGBA(166, 134, 224),
    V_RGBA(48, 84, 96), V_RGBA(102, 154, 168), V_RGBA(182, 202, 218), V_RGBA(255, 255, 255)
  }
};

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
  int inline_pick_x, inline_pick_y, inline_pick_w, inline_pick_h;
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
  /* Hidden-until-'/' search filter bar inside Parts rail */
  int search_x, search_y, search_w, search_h;
  /* Pictures 24px telemetry strip (palette swatches + hex ROM offset, desktop built-in sheets) */
  int has_sheet_telemetry;
  int telem_y, telem_h;
  /* Sounds header right compact 110px Preview Volume slider */
  int vol_x, vol_y, vol_w, vol_h;
  int vol_icon_x, vol_icon_w;
  int vol_track_x, vol_track_w;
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

static void set_vol_internal(dp_viewer_ui *ui, int pct) {
  if (!ui) return;
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  ui->preview_volume = pct;
  ui->preview_volume_pct = pct;
  if (pct > 0) ui->vol_saved = pct;
}

static int str_contains_ci(const char *hay, const char *needle) {
  if (!needle || !needle[0]) return 1;
  if (!hay || !hay[0]) return 0;
  size_t nlen = strlen(needle);
  for (const char *p = hay; *p; p++) {
    size_t k = 0u;
    while (k < nlen && p[k] &&
           tolower((unsigned char)p[k]) == tolower((unsigned char)needle[k])) {
      k++;
    }
    if (k == nlen) return 1;
  }
  return 0;
}

static int filter_active(const dp_viewer_ui *ui) {
  return ui && ui->search_active && ui->search_query[0] != '\0';
}

static int part_matches_filter(const dp_viewer_ui *ui, const dp_viewer_doc *doc, uint32_t pi) {
  if (!doc || pi >= doc->part_count) return 0;
  if (!filter_active(ui)) return 1;
  const char *q = ui->search_query;
  const dp_viewer_part *p = &doc->parts[pi];
  if (str_contains_ci(p->title, q)) return 1;
  if (p->kind == DP_VIEWER_PART_FACTS) {
    for (uint32_t fi = 0u; fi < doc->fact_count; fi++) {
      if (str_contains_ci(doc->facts[fi].label, q) || str_contains_ci(doc->facts[fi].value, q)) {
        return 1;
      }
    }
  } else if (p->kind == DP_VIEWER_PART_PICTURE && p->pic_index < doc->picture_count) {
    if (str_contains_ci(doc->pictures[p->pic_index].title, q)) return 1;
  } else if (p->kind == DP_VIEWER_PART_SOUNDS) {
    for (uint32_t si = 0u; si < doc->sound_count; si++) {
      if (str_contains_ci(doc->sounds[si].title, q)) return 1;
    }
  }
  return 0;
}

static int collect_filtered_parts(const dp_viewer_ui *ui, const dp_viewer_doc *doc, int out[DP_VIEWER_MAX_PARTS]) {
  if (!doc) return 0;
  int n = 0;
  for (uint32_t i = 0u; i < doc->part_count && i < DP_VIEWER_MAX_PARTS; i++) {
    if (part_matches_filter(ui, doc, i)) out[n++] = (int)i;
  }
  return n;
}

static int collect_filtered_facts(const dp_viewer_ui *ui, const dp_viewer_doc *doc, int out[DP_VIEWER_MAX_FACTS]) {
  if (!doc) return 0;
  int filt = filter_active(ui);
  int n = 0;
  for (uint32_t i = 0u; i < doc->fact_count && i < DP_VIEWER_MAX_FACTS; i++) {
    if (!filt || str_contains_ci(doc->facts[i].label, ui->search_query) ||
        str_contains_ci(doc->facts[i].value, ui->search_query)) {
      out[n++] = (int)i;
    }
  }
  return n;
}

static int collect_filtered_sounds(const dp_viewer_ui *ui, const dp_viewer_doc *doc, int out[DP_VIEWER_MAX_SOUNDS]) {
  if (!doc) return 0;
  int filt = filter_active(ui);
  int n = 0;
  for (uint32_t i = 0u; i < doc->sound_count && i < DP_VIEWER_MAX_SOUNDS; i++) {
    if (!filt || str_contains_ci(doc->sounds[i].title, ui->search_query)) {
      out[n++] = (int)i;
    }
  }
  return n;
}

static int find_in_list(const int *list, int count, int target) {
  for (int i = 0; i < count; i++) {
    if (list[i] == target) return i;
  }
  return -1;
}

static void resolve_ui_palette16(const dp_viewer_ui *ui, const dp_viewer_doc *doc, uint32_t out_pal[16]) {
  if (ui && ui->has_active_palette) {
    memcpy(out_pal, ui->active_palette, 16u * sizeof(uint32_t));
    return;
  }
  int idx = ui ? ((ui->palette_idx % DP_VIEWER_PALETTE_COUNT + DP_VIEWER_PALETTE_COUNT) % DP_VIEWER_PALETTE_COUNT) : 2;
  if (doc && (idx == 3 || idx == 4) && doc->scanned_palette_count > (uint32_t)(idx - 3)) {
    memcpy(out_pal, doc->scanned_palettes[idx - 3], 16u * sizeof(uint32_t));
    return;
  }
  memcpy(out_pal, VIEWER_FALLBACK_PALETTES[idx], 16u * sizeof(uint32_t));
}

static uint64_t resolve_ui_sheet_offset(const dp_viewer_ui *ui, const dp_viewer_doc *doc) {
  if (ui && ui->has_sheet_offset) return ui->sheet_byte_offset;
  if (!doc || !doc->raw_data || doc->raw_size == 0u) {
    return ui ? ((uint64_t)ui->offset_page * 4096ULL) : 0ULL;
  }
  size_t len = doc->raw_size;
  size_t base_off = 0u;
  if (strcmp(doc->console_id, "nes") == 0 && len > 16u && memcmp(doc->raw_data, "NES\x1a", 4u) == 0) {
    size_t prg_bytes = (size_t)doc->raw_data[4] * 16384u;
    size_t chr_off = 16u + ((doc->raw_data[6] & 4u) ? 512u : 0u) + prg_bytes;
    base_off = (chr_off + 256u <= len) ? chr_off : 16u;
  } else if (strcmp(doc->console_id, "gb") == 0 || strcmp(doc->console_id, "gbc") == 0) {
    base_off = (len > 0x4200u) ? 0x4000u : 0u;
  } else if (strcmp(doc->console_id, "snes") == 0) {
    size_t smc = (len >= 512u && (len % 1024u) == 512u) ? 512u : 0u;
    base_off = smc + (len > smc + 0x8000u ? 0x8000u : 0u);
  } else if (strcmp(doc->console_id, "gba") == 0) {
    base_off = (len > 0x1000u) ? 0x1000u : 0u;
  }
  uint32_t mp = doc->max_pages ? doc->max_pages : 1u;
  uint32_t page = ui ? (ui->offset_page % mp) : 0u;
  size_t off = base_off + (size_t)page * 4096u;
  if (off >= len) off = base_off;
  return (uint64_t)off;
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

static double abs_d(double v) {
  return v < 0.0 ? -v : v;
}

static int viewer_has_content(const dp_viewer_doc *doc) {
  return doc && (doc->has_copy || doc->part_count > 0u);
}

static const char *viewer_bpp_label(const dp_viewer_doc *doc, int bpp_mode) {
  const char *cid = (doc && doc->console_id[0]) ? doc->console_id : "";
  if (strcmp(cid, "nes") == 0 || strcmp(cid, "gb") == 0 || strcmp(cid, "gbc") == 0) {
    return bpp_mode ? "1bpp" : "2bpp";
  }
  if (strcmp(cid, "snes") == 0) {
    return bpp_mode ? "2bpp" : "4bpp";
  }
  return bpp_mode ? "8bpp" : "4bpp";
}

static int has_toolbar(const dp_viewer_ui *ui, const dp_viewer_doc *doc) {
  return viewer_has_content(doc) && current_picture(ui, doc) != NULL;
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
    dp_canvas_close(ui->dyn_pixels);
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
  int search_extra = (ui && ui->search_active) ? (32 + 8) : 0;
  if (lay->stacked) {
    /* the list takes the column's width and as many rows as it has parts, keeping room for the details under
       it, and scrolls past what fits */
    int stack_gap = compact ? 10 : 16;
    int det_reserve = compact ? 200 : 280;
    int parts = (doc && doc->part_count > 0u) ? (int)doc->part_count : 1;
    int fit = (lay->body_h - stack_gap - det_reserve - lay->rail_head_h - search_extra - list_pad_top - list_pad_bot + lay->part_gap) /
              lay->part_row_h;
    if (fit < 2) fit = 2;
    lay->rail_w = lay->col_w - 4;
    lay->vis_parts = parts < fit ? parts : fit;
    lay->rail_y = lay->body_y;
    lay->rail_list_y = lay->rail_y + lay->rail_head_h + search_extra + list_pad_top;
    lay->rail_h = lay->rail_head_h + search_extra + list_pad_top + lay->vis_parts * lay->part_row_h - lay->part_gap + list_pad_bot;
    lay->det_x = lay->rail_x;
    lay->det_w = lay->rail_w;
    lay->det_y = lay->rail_y + lay->rail_h + stack_gap;
    lay->det_h = lay->body_y + lay->body_h - lay->det_y;
    if (lay->det_h < 120) lay->det_h = 120;
  } else {
    int pane_gap = compact ? 12 : 20;
    lay->rail_y = lay->body_y;
    lay->rail_h = lay->body_h;
    lay->rail_list_y = lay->rail_y + lay->rail_head_h + search_extra + list_pad_top;
    lay->vis_parts = (lay->rail_h - lay->rail_head_h - search_extra - list_pad_top - list_pad_bot + lay->part_gap) / lay->part_row_h;
    if (lay->vis_parts < 1) lay->vis_parts = 1;
    lay->det_x = lay->rail_x + lay->rail_w + pane_gap;
    lay->det_w = (lay->col_x + lay->col_w - 2) - lay->det_x;
    if (lay->det_w < 180) lay->det_w = 180;
    lay->det_y = lay->body_y;
    lay->det_h = lay->body_h;
  }

  if (ui && ui->search_active) {
    lay->search_x = lay->rail_x + pad_x;
    lay->search_y = lay->rail_y + lay->rail_head_h + 8;
    lay->search_w = lay->rail_w - pad_x * 2;
    lay->search_h = 32;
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

  /* Sounds header right compact 110px Preview Volume slider (above row 0, zero row geometry shift) */
  if (lay->det_w >= 220) {
    int shh = lay->det_head_h - 2;
    lay->vol_w = 110;
    lay->vol_h = shh < 32 ? shh : 32;
    lay->vol_x = lay->det_x + lay->det_w - pad_x - lay->vol_w;
    lay->vol_y = lay->det_y + (shh - lay->vol_h) / 2;
    lay->vol_icon_x = lay->vol_x;
    lay->vol_icon_w = 16;
    lay->vol_track_x = lay->vol_x + 20;
    lay->vol_track_w = 54;
  }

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
  /* 24px hairline telemetry sub-header (palette swatches + hex offset) on built-in sheets in desktop/non-compact views */
  lay->has_sheet_telemetry = (is_sheet && !compact && lay->det_h >= 220) ? 1 : 0;
  lay->telem_y = lay->det_y + lay->det_head_h;
  lay->telem_h = lay->has_sheet_telemetry ? 24 : 0;
  lay->canvas_x = lay->det_x + cpad;
  lay->canvas_y = lay->det_y + lay->det_head_h + lay->telem_h + cpad;
  lay->canvas_w = lay->det_w - cpad * 2;
  lay->canvas_h = lay->det_y + lay->det_h - cpad - lay->canvas_y;
  if (lay->canvas_h < 48) lay->canvas_h = 48;

  lay->pick_w = 188;
  lay->pick_h = compact ? 36 : 42;
  if (phone && lay->pick_h < DP_TOK_TOUCH_BTN_MIN_H) lay->pick_h = DP_TOK_TOUCH_BTN_MIN_H;
  lay->pick_x = lay->col_x + DP_TOK_SHEET_PAD_X;
  lay->pick_y = lay->body_y + (compact ? 92 : 114);

  /* Inline "Choose copy" button in header when showing copy-free module assets */
  if (doc && !doc->has_copy && doc->part_count > 0u) {
    const char *ilbl = (lay->col_w >= 360) ? "Choose copy" : "Add copy";
    lay->inline_pick_w = dp_font_measure(DP_FONT_13_5, ilbl) + 24;
    lay->inline_pick_h = (phone && !compact) ? DP_TOK_TOUCH_BTN_MIN_H : 32;
    lay->inline_pick_x = lay->col_x + lay->col_w - lay->inline_pick_w;
    lay->inline_pick_y = lay->title_y + (TITLE_LINE - lay->inline_pick_h) / 2;
    if (lay->inline_pick_y < lay->top_h + 4) lay->inline_pick_y = lay->top_h + 4;
  }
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
static int fact_scroll_max_filtered(const dp_viewer_doc *doc, const viewer_layout *lay, const int *ffacts, int fcount) {
  int used = 0;
  for (int i = fcount - 1; i >= 0; i--) {
    used += fact_h(lay, &doc->facts[ffacts[i]]);
    if (used > facts_room(lay)) return (i + 1 < fcount) ? i + 1 : i;
  }
  return 0;
}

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
  if (ui->preview_volume < 0) ui->preview_volume = 0;
  if (ui->preview_volume > 100) ui->preview_volume = 100;
  ui->preview_volume_pct = ui->preview_volume;
  if (!viewer_has_content(doc) || doc->part_count == 0u) {
    ui->part_idx = 0;
    ui->part_scroll = 0;
    ui->fact_scroll = 0;
    ui->sound_idx = 0;
    ui->sound_scroll = 0;
    if (ui->focus_pane != DP_VIEWER_PANE_BACK) ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
    ui->toolbar_focus = DP_VIEWER_TB_ZOOM;
    return;
  }

  int fparts[DP_VIEWER_MAX_PARTS];
  int fpc = collect_filtered_parts(ui, doc, fparts);
  if (fpc <= 0) {
    ui->part_idx = -1;
    ui->part_scroll = 0;
  } else {
    int ppos = find_in_list(fparts, fpc, ui->part_idx);
    if (ppos < 0) {
      ppos = 0;
      ui->part_idx = fparts[0];
    }
    if (ui->lists_free) {
      if (ui->part_scroll > fpc - lay->vis_parts) ui->part_scroll = fpc - lay->vis_parts;
    } else {
      if (ppos < ui->part_scroll) ui->part_scroll = ppos;
      if (ppos >= ui->part_scroll + lay->vis_parts) ui->part_scroll = ppos - lay->vis_parts + 1;
    }
    if (ui->part_scroll < 0) ui->part_scroll = 0;
  }

  int ffacts[DP_VIEWER_MAX_FACTS];
  int ffc = collect_filtered_facts(ui, doc, ffacts);
  int max_facts = fact_scroll_max_filtered(doc, lay, ffacts, ffc);
  if (ui->fact_scroll < 0) ui->fact_scroll = 0;
  if (ui->fact_scroll > max_facts) ui->fact_scroll = max_facts;

  int fsounds[DP_VIEWER_MAX_SOUNDS];
  int fsc = collect_filtered_sounds(ui, doc, fsounds);
  if (fsc <= 0) {
    ui->sound_idx = 0;
    ui->sound_scroll = 0;
  } else {
    int spos = find_in_list(fsounds, fsc, ui->sound_idx);
    if (spos < 0) {
      spos = 0;
      ui->sound_idx = fsounds[0];
    }
    if (ui->lists_free) {
      if (ui->sound_scroll > fsc - lay->vis_sounds) ui->sound_scroll = fsc - lay->vis_sounds;
    } else {
      if (spos < ui->sound_scroll) ui->sound_scroll = spos;
      if (spos >= ui->sound_scroll + lay->vis_sounds) ui->sound_scroll = spos - lay->vis_sounds + 1;
    }
    if (ui->sound_scroll < 0) ui->sound_scroll = 0;
  }

  int has_inline_pick = (!doc->has_copy && doc->part_count > 0u);
  if (ui->focus_pane < DP_VIEWER_PANE_PARTS || ui->focus_pane > DP_VIEWER_PANE_PICK) {
    ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
  }
  if (ui->focus_pane == DP_VIEWER_PANE_PICK && !has_inline_pick) {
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
  ui->preview_volume = 100;
  ui->preview_volume_pct = 100;
  ui->vol_saved = 100;
  ui->playing_sound = -1;
  ui->wave_drag_sound = -1;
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
  dp_canvas_close(ui->dyn_pixels);
  dp_canvas_close(ui->pixels);
  viewer_picture_forget();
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

void dp_viewer_ui_set_volume(dp_viewer_ui *ui, int volume_pct) {
  set_vol_internal(ui, volume_pct);
}

int dp_viewer_ui_volume(const dp_viewer_ui *ui) {
  if (!ui) return 100;
  int v = ui->preview_volume;
  if (v < 0) v = 0;
  if (v > 100) v = 100;
  return v;
}

void dp_viewer_ui_set_sheet_meta(
  dp_viewer_ui *ui,
  const uint32_t *palette16,
  int count,
  uint64_t byte_offset
) {
  if (!ui) return;
  if (palette16 && count > 0) {
    int n = count < 16 ? count : 16;
    for (int i = 0; i < 16; i++) {
      ui->active_palette[i] = (i < n) ? palette16[i] : palette16[n - 1];
    }
    ui->has_active_palette = 1;
  } else {
    ui->has_active_palette = 0;
  }
  ui->sheet_byte_offset = byte_offset;
  ui->has_sheet_offset = 1;
}

void dp_viewer_ui_text_input(dp_viewer_ui *ui, const char *utf8, int backspace) {
  if (!ui || !ui->search_active) return;
  size_t len = strlen(ui->search_query);
  int changed = 0;
  if (backspace && len > 0u) {
    /* Step back one UTF-8 codepoint */
    size_t pos = len - 1u;
    while (pos > 0u && ((unsigned char)ui->search_query[pos] & 0xC0u) == 0x80u) pos--;
    ui->search_query[pos] = '\0';
    len = pos;
    changed = 1;
  }
  if (utf8) {
    for (const char *p = utf8; *p && len + 1u < sizeof(ui->search_query); p++) {
      unsigned char c = (unsigned char)*p;
      if (c >= 0x20u && c != 0x7Fu) {
        ui->search_query[len++] = (char)c;
        ui->search_query[len] = '\0';
        changed = 1;
      }
    }
  }
  if (changed) {
    ui->part_scroll = 0;
    ui->fact_scroll = 0;
    ui->sound_scroll = 0;
    ui->lists_free = 0;
  }
}

void dp_viewer_ui_handle_text(dp_viewer_ui *ui, const char *utf8, int backspace) {
  dp_viewer_ui_text_input(ui, utf8, backspace);
}

int dp_viewer_ui_wants_text_input(const dp_viewer_ui *ui) {
  return (ui && ui->search_active) ? 1 : 0;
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
  if (!ui->mouse_down) {
    ui->pic_dragging = 0;
    ui->wave_dragging = 0;
    ui->wave_drag_sound = -1;
    ui->vol_dragging = 0;
  }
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
  ui->wave_dragging = 0;
  ui->wave_drag_sound = -1;
  ui->vol_dragging = 0;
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

int dp_viewer_ui_is_animating(const dp_viewer_ui *ui) {
  if (!ui) return 0;
  if (ui->view_anim.phase == 1 || ui->view_anim.phase == 2) return 1;
  if (ui->animate_scroll && !ui->pic_dragging && ui->view_anim.motion != DP_MOTION_CALM &&
      (abs_d(ui->pic_vis_x - (double)ui->pic_scroll_x) > 0.5 ||
       abs_d(ui->pic_vis_y - (double)ui->pic_scroll_y) > 0.5)) {
    return 1;
  }
  if (ui->playing_sound >= 0) return 1;
  return 0;
}

static void render_sheet_telemetry(
  const dp_viewer_ui *ui,
  const dp_viewer_doc *doc,
  const viewer_layout *lay,
  const dp_theme_palette *pal,
  uint32_t *dst
) {
  if (!lay->has_sheet_telemetry) return;
  int ty = lay->telem_y;
  int inner_h = lay->telem_h - 2; /* 22px content + 2px bottom hairline */
  dp_ui_fill_rect(dst, lay->w, lay->h, lay->det_x, ty, lay->det_w, inner_h, pal->hover);

  uint32_t pal16[16];
  resolve_ui_palette16(ui, doc, pal16);
  uint64_t off = resolve_ui_sheet_offset(ui, doc);
  char hex_buf[24];
  snprintf(hex_buf, sizeof hex_buf, "0x%08llX", (unsigned long long)off);
  int hex_w = dp_font_measure(DP_FONT_12_5, hex_buf);
  int hex_x = lay->det_x + lay->det_w - lay->pad_x - hex_w;
  dp_font_draw(dst, lay->w, lay->h, hex_x, text_y(ty, inner_h, DP_FONT_12_5), DP_FONT_12_5, pal->dim, hex_buf);

  int sx = lay->det_x + lay->pad_x;
  int max_left = hex_x - 10 - sx;
  if (lay->det_w >= 420 && max_left >= 224) {
    const char *plbl = "Pal";
    int plw = dp_font_measure(DP_FONT_11, plbl);
    dp_font_draw(dst, lay->w, lay->h, sx, text_y(ty, inner_h, DP_FONT_11), DP_FONT_11, pal->dim, plbl);
    sx += plw + 6;
    max_left -= (plw + 6);
  }
  int sw_px = (max_left >= 194) ? 12 : ((max_left >= 130) ? 8 : 0);
  if (sw_px > 0) {
    int strip_w = sw_px * 16 + 2;
    int strip_h = 12 + 2;
    int sy = ty + (inner_h - strip_h) / 2;
    /* 1px pal->line frame around 16 crisp swatches */
    dp_ui_fill_rect(dst, lay->w, lay->h, sx, sy, strip_w, strip_h, pal->line);
    for (int i = 0; i < 16; i++) {
      dp_ui_fill_rect(dst, lay->w, lay->h, sx + 1 + i * sw_px, sy + 1, sw_px, 12, pal16[i]);
    }
  }
  dp_ui_fill_rect(dst, lay->w, lay->h, lay->det_x, ty + inner_h, lay->det_w, 2, pal->line);
}

static void render_sounds_volume(
  const dp_viewer_ui *ui,
  const viewer_layout *lay,
  const dp_theme_palette *pal,
  uint32_t *dst
) {
  if (lay->vol_w <= 0) return;
  int vx = lay->vol_x;
  int vy = lay->vol_y;
  int vh = lay->vol_h;
  int vol = dp_viewer_ui_volume(ui);
  int hov = point_in_box(ui->hover_x, ui->hover_y, vx, vy, lay->vol_w, vh) || ui->vol_dragging;

  /* Left speaker micro-icon */
  dp_ui_icon_id ic = (vol > 0) ? DP_ICON_SOUND_ON : DP_ICON_SOUND_OFF;
  int ic_hov = point_in_box(ui->hover_x, ui->hover_y, lay->vol_icon_x, vy, lay->vol_icon_w, vh);
  dp_ui_draw_pixel_icon_fit(dst, lay->w, lay->h, lay->vol_icon_x + 2, vy + (vh - 12) / 2,
                            12, 12, ic, ic_hov ? pal->blue : (vol > 0 ? pal->ink : pal->dim));

  /* Tactile pixel slider track */
  int tx = lay->vol_track_x;
  int tw = lay->vol_track_w;
  int th = 8;
  int ty = vy + (vh - th) / 2;
  draw_outer_notched(dst, lay->w, lay->h, tx, ty, tw, th, pal->hollow, hov ? pal->blue : pal->line);
  int inner_w = tw - 4;
  int fill_w = (inner_w * vol + 50) / 100;
  if (fill_w > 0) {
    dp_ui_fill_rect(dst, lay->w, lay->h, tx + 2, ty + 2, fill_w, th - 4, pal->blue);
  }
  int knob_w = 10, knob_h = 14;
  int knob_x = tx + 2 + ((inner_w - knob_w) * vol + 50) / 100;
  if (knob_x < tx) knob_x = tx;
  if (knob_x + knob_w > tx + tw) knob_x = tx + tw - knob_w;
  int knob_y = vy + (vh - knob_h) / 2;
  uint32_t kbg = ui->vol_dragging ? pal->act : (hov ? pal->sky : pal->paper);
  uint32_t kbd = (ui->vol_dragging || hov) ? pal->blue : pal->line;
  draw_outer_notched(dst, lay->w, lay->h, knob_x, knob_y, knob_w, knob_h, kbg, kbd);

  /* Right percentage label */
  char vbuf[12];
  snprintf(vbuf, sizeof vbuf, "%d%%", vol);
  int px = tx + tw + 6;
  int max_pw = (vx + lay->vol_w) - px;
  if (max_pw > 8) {
    dp_font_draw_clipped(dst, lay->w, lay->h, px, text_y(vy, vh, DP_FONT_11), max_pw, DP_FONT_11, pal->dim, vbuf);
  }
}

static int volume_pct_for_x(const viewer_layout *lay, int mouse_x) {
  int inner_x = lay->vol_track_x + 2;
  int inner_w = lay->vol_track_w - 4;
  if (inner_w <= 1) return 100;
  int rx = mouse_x - inner_x;
  if (rx < 0) rx = 0;
  if (rx > inner_w) rx = inner_w;
  int raw = (rx * 100 + inner_w / 2) / inner_w;
  int snapped = ((raw + 2) / 5) * 5;
  if (snapped < 0) snapped = 0;
  if (snapped > 100) snapped = 100;
  return snapped;
}

/* What shows of the picture, at the size it is shown, for the graphics card: made again only when the picture, its zoom,
   the part that shows, or a tile sheet's palette, depth or page changes. */
static struct {
  const uint32_t *src;
  int sw, sh, zoom;
  int x, y, w, h;
  const dp_viewer_doc *doc;
  int palette_idx, bpp_mode;
  uint32_t offset_page;
  uint64_t key;
  uint32_t gen;
  uint32_t *pixels;
  size_t cap;
} s_viewer_pic;

static void viewer_picture_forget(void) {
  dp_canvas_forget(s_viewer_pic.key);
  free(s_viewer_pic.pixels);
  memset(&s_viewer_pic, 0, sizeof s_viewer_pic);
}

static void render_picture_canvas(
  dp_viewer_ui *ui,
  const dp_viewer_doc *doc,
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

  if (dp_canvas_on(fb)) {
    int is_sheet = pic->is_builtin_sheet ? 1 : 0;
    int palette_idx = is_sheet ? ui->palette_idx : 0;
    int bpp_mode = is_sheet ? ui->bpp_mode : 0;
    uint32_t offset_page = is_sheet ? ui->offset_page : 0u;
    if (s_viewer_pic.src != pic->pixels || s_viewer_pic.sw != pic->width || s_viewer_pic.sh != pic->height ||
        s_viewer_pic.zoom != zoom || s_viewer_pic.doc != doc || s_viewer_pic.palette_idx != palette_idx ||
        s_viewer_pic.bpp_mode != bpp_mode || s_viewer_pic.offset_page != offset_page || s_viewer_pic.x != sx0 ||
        s_viewer_pic.y != sy0 || s_viewer_pic.w != draw_w || s_viewer_pic.h != draw_h) {
      if (draw_w <= 0 || draw_h <= 0) return;
      size_t n = (size_t)draw_w * (size_t)draw_h;
      dp_canvas_forget(s_viewer_pic.key);
      if (n > s_viewer_pic.cap) {
        uint32_t *grown = (uint32_t *)realloc(s_viewer_pic.pixels, n * sizeof(uint32_t));
        if (!grown) return;
        s_viewer_pic.pixels = grown;
        s_viewer_pic.cap = n;
      }
      for (int y = 0; y < draw_h; y++) {
        const uint32_t *in_row = pic->pixels + (size_t)((sy0 + y) / zoom) * (size_t)pic->width;
        uint32_t *out_row = s_viewer_pic.pixels + (size_t)y * (size_t)draw_w;
        for (int x = 0; x < draw_w; x++) out_row[x] = in_row[(sx0 + x) / zoom];
      }
      if (!s_viewer_pic.key) s_viewer_pic.key = dp_canvas_key();
      s_viewer_pic.gen++;
      s_viewer_pic.src = pic->pixels;
      s_viewer_pic.sw = pic->width;
      s_viewer_pic.sh = pic->height;
      s_viewer_pic.zoom = zoom;
      s_viewer_pic.doc = doc;
      s_viewer_pic.palette_idx = palette_idx;
      s_viewer_pic.bpp_mode = bpp_mode;
      s_viewer_pic.offset_page = offset_page;
      s_viewer_pic.x = sx0;
      s_viewer_pic.y = sy0;
      s_viewer_pic.w = draw_w;
      s_viewer_pic.h = draw_h;
    }
    const dp_canvas_pic shown = { s_viewer_pic.key, s_viewer_pic.gen, DP_CANVAS_KEPT,
                                  draw_w, draw_h, draw_w, s_viewer_pic.pixels, NULL };
    (void)dp_canvas_pic_at(fb, lay->w, lay->h, dst_x0, dst_y0, &shown, 0, 0, draw_w, draw_h, 0u, 255);
  } else {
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

  /* Thin proportional pan scrollbar thumbs when the zoomed picture overflows the canvas */
  int view_w = vw - 8;
  int view_h = vh - 8;
  uint32_t track_col = (0x44u << 24) | (pal->ink & 0x00FFFFFFu);
  if (max_x > 0 && view_w >= 24 && scaled_w > view_w) {
    int tx = vx + 6;
    int ty = vy + vh - 7;
    int tw = vw - 12 - (max_y > 0 ? 6 : 0);
    if (tw >= 18) {
      dp_ui_blend_rect(fb, lay->w, lay->h, tx, ty, tw, 3, track_col);
      int thumb_w = (int)(((uint64_t)tw * (uint64_t)view_w) / (uint64_t)scaled_w);
      if (thumb_w < 16) thumb_w = 16;
      if (thumb_w > tw) thumb_w = tw;
      int thumb_x = tx + (int)(((uint64_t)(tw - thumb_w) * (uint64_t)sx0) / (uint64_t)max_x);
      dp_ui_fill_rect(fb, lay->w, lay->h, thumb_x, ty, thumb_w, 3, pal->blue);
    }
  }
  if (max_y > 0 && view_h >= 24 && scaled_h > view_h) {
    int tx = vx + vw - 7;
    int ty = vy + 6;
    int th = vh - 12 - (max_x > 0 ? 6 : 0);
    if (th >= 18) {
      dp_ui_blend_rect(fb, lay->w, lay->h, tx, ty, 3, th, track_col);
      int thumb_h = (int)(((uint64_t)th * (uint64_t)view_h) / (uint64_t)scaled_h);
      if (thumb_h < 16) thumb_h = 16;
      if (thumb_h > th) thumb_h = th;
      int thumb_y = ty + (int)(((uint64_t)(th - thumb_h) * (uint64_t)sy0) / (uint64_t)max_y);
      dp_ui_fill_rect(fb, lay->w, lay->h, tx, thumb_y, 3, thumb_h, pal->blue);
    }
  }
}

typedef struct sound_row_geom {
  int sx, sy, sw, rh;
  int pbx, pby, pbw, pbh;
  int show_wave, wx, wy, ww, wh;
} sound_row_geom;

static void compute_sound_row_geom(const viewer_layout *lay, int row, sound_row_geom *g) {
  int phone_w = (lay->w <= DP_TOK_BP_PHONE_W);
  g->sx = lay->det_x + lay->pad_x;
  g->sw = lay->det_w - lay->pad_x * 2;
  g->rh = lay->snd_row_h - lay->snd_gap;
  g->sy = lay->snd_y + row * lay->snd_row_h;
  g->pbw = 78;
  g->pbh = phone_w ? DP_TOK_TOUCH_BTN_MIN_H : 30;
  if (g->pbh > g->rh - 8) g->pbh = g->rh - 8;
  g->pbx = g->sx + g->sw - 14 - g->pbw;
  g->pby = g->sy + (g->rh - g->pbh) / 2;
  g->show_wave = (lay->det_w >= 340) ? 1 : 0;
  g->ww = 78;
  g->wh = 22;
  g->wx = g->pbx - 12 - g->ww;
  g->wy = g->sy + (g->rh - g->wh) / 2;
}

static float wave_phase_for_x(const sound_row_geom *g, int mouse_x) {
  float ph = (float)(mouse_x - (g->wx + 3)) / 72.0f;
  if (ph < 0.0f) ph = 0.0f;
  if (ph > 1.0f) ph = 1.0f;
  return ph;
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
  (void)dp_canvas_begin(fb, W, H);
  viewer_layout lay;
  compute_layout(ui, doc, &lay);
  clamp_state(ui, doc, &lay);

  const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);
  dp_ui_draw_page_bg(fb, W, H, pal, ui->theme_mode,
                     ((ui->vp_w > 0 && ui->vp_h > 0) || dp_canvas_on(fb)) ? &ui->bg_cache : NULL);

  uint32_t *dst = dp_ui_view_anim_begin_frame(&ui->view_anim, fb, W, H);
  if (dst) {
    int has_content = viewer_has_content(doc);
    int has_inline_pick = (has_content && doc && !doc->has_copy && lay.inline_pick_w > 0);
    int title_max_w = has_inline_pick ? (lay.inline_pick_x - lay.col_x - 12) : lay.col_w;
    if (title_max_w < 80) title_max_w = 80;
    dp_font_draw_clipped(dst, W, H, lay.col_x, text_y(lay.title_y, TITLE_LINE, DP_FONT_24),
                         title_max_w, DP_FONT_24, pal->ink, "Assets");
    char subtitle_buf[320];
    const char *subtitle;
    if (has_inline_pick) {
      if (doc->game_title[0]) {
        snprintf(subtitle_buf, sizeof subtitle_buf, "%s  \xC2\xB7  Module assets (choose copy for ROM/disc data)", doc->game_title);
      } else {
        snprintf(subtitle_buf, sizeof subtitle_buf, "Module assets  \xC2\xB7  Choose copy to inspect ROM/disc data");
      }
      subtitle = subtitle_buf;
    } else {
      subtitle = (doc && doc->game_title[0]) ? doc->game_title : "Decoded in memory from your copy";
    }
    dp_font_draw_clipped(dst, W, H, lay.col_x, text_y(lay.sub_y, SUB_LINE, DP_FONT_13_5),
                         lay.col_w, DP_FONT_13_5, pal->dim, subtitle);

    if (has_inline_pick) {
      const char *ilbl = (lay.col_w >= 360) ? "Choose copy" : "Add copy";
      int ihov = point_in_box(ui->hover_x, ui->hover_y, lay.inline_pick_x, lay.inline_pick_y,
                              lay.inline_pick_w, lay.inline_pick_h);
      int idy = (ihov && ui->mouse_down) ? 2 : 0;
      uint32_t ibg = ihov ? pal->act : pal->sky;
      draw_outer_notched(dst, W, H, lay.inline_pick_x, lay.inline_pick_y + idy,
                         lay.inline_pick_w, lay.inline_pick_h, ibg, ibg);
      if (ui->keyed && ui->focus_pane == DP_VIEWER_PANE_PICK) {
        dp_ui_draw_outline(dst, W, H, lay.inline_pick_x, lay.inline_pick_y + idy,
                           lay.inline_pick_w, lay.inline_pick_h,
                           DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->blue);
      }
      int itw = dp_font_measure(DP_FONT_13_5, ilbl);
      dp_font_draw(dst, W, H, lay.inline_pick_x + (lay.inline_pick_w - itw) / 2,
                   text_y(lay.inline_pick_y + idy, lay.inline_pick_h, DP_FONT_13_5),
                   DP_FONT_13_5, ihov ? pal->on_act : DP_TOK_ON_SKY, ilbl);
    }

    if (!has_content) {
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

      /* Hidden-until-'/' live Search filter bar at top of Parts rail */
      if (ui->search_active && lay.search_h > 0) {
        draw_outer_notched(dst, W, H, lay.search_x, lay.search_y, lay.search_w, lay.search_h,
                           pal->hollow, pal->blue);
        dp_ui_draw_pixel_icon_fit(dst, W, H, lay.search_x + 8, lay.search_y + (lay.search_h - 12) / 2,
                                  12, 12, DP_ICON_SEARCH, pal->dim);
        int clr_x = lay.search_x + lay.search_w - 24;
        int clr_y = lay.search_y + (lay.search_h - 20) / 2;
        int clr_hov = point_in_box(ui->hover_x, ui->hover_y, clr_x, clr_y, 20, 20);
        if (clr_hov) dp_ui_fill_rect(dst, W, H, clr_x, clr_y, 20, 20, pal->hover);
        dp_ui_draw_pixel_icon_fit(dst, W, H, clr_x + 5, clr_y + 5, 10, 10, DP_ICON_CLOSE,
                                  clr_hov ? pal->ink : pal->dim);
        int qx = lay.search_x + 26;
        int qw = clr_x - 4 - qx;
        if (qw > 16) {
          char qshown[72];
          uint32_t qcol;
          if (ui->search_query[0]) {
            snprintf(qshown, sizeof qshown, "%s_", ui->search_query);
            qcol = pal->ink;
          } else {
            snprintf(qshown, sizeof qshown, "Filter...");
            qcol = pal->dim;
          }
          dp_font_draw_clipped(dst, W, H, qx, text_y(lay.search_y, lay.search_h, DP_FONT_12_5),
                               qw, DP_FONT_12_5, qcol, qshown);
        }
      }

      int fparts[DP_VIEWER_MAX_PARTS];
      int fpc = collect_filtered_parts(ui, doc, fparts);

      int r_in_x = lay.rail_x + 4;
      int r_in_y = lay.rail_list_y - 4;
      int r_in_w = lay.rail_w - 8;
      int r_in_h = (lay.rail_y + lay.rail_h - 4) - r_in_y;
      if (r_in_h < 0) r_in_h = 0;
      int r_top_fade = (ui->part_scroll > 0) ? clamp_fade_px(DP_TOK_FADE_TROPHIES_TOP_PX, r_in_h) : 0;
      int r_bot_fade = (ui->part_scroll + lay.vis_parts < fpc)
        ? clamp_fade_px(DP_TOK_FADE_TROPHIES_BOT_PX, r_in_h) : 0;
      if (r_top_fade > 0 || r_bot_fade > 0) {
        dp_ui_fade_capture(&ui->fade_buf, dst, W, H, r_in_x, r_in_y, r_in_w, r_in_h, r_top_fade, r_bot_fade);
      }

      int foc_part_ry = -1, foc_part_rh = 0;
      int rx = lay.rail_x + lay.pad_x;
      int rw = lay.rail_w - lay.pad_x * 2;
      int rh = lay.part_row_h - lay.part_gap;
      if (fpc == 0) {
        dp_font_draw_clipped(dst, W, H, rx + 4, text_y(lay.rail_list_y, LABEL_LINE, DP_FONT_12_5),
                             rw - 8, DP_FONT_12_5, pal->dim, "No matching parts.");
      } else {
        for (int row = 0; row < lay.vis_parts; row++) {
          int fpos = ui->part_scroll + row;
          if (fpos >= fpc) break;
          int idx = fparts[fpos];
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

        int ffacts[DP_VIEWER_MAX_FACTS];
        int ffc = collect_filtered_facts(ui, doc, ffacts);
        int max_f = fact_scroll_max_filtered(doc, &lay, ffacts, ffc);
        int f_in_x = lay.det_x + 4;
        int f_in_y = lay.det_y + lay.det_head_h;
        int f_in_w = lay.det_w - 8;
        int f_in_h = lay.det_h - lay.det_head_h - 4;
        int f_top_fade = (ui->fact_scroll > 0) ? clamp_fade_px(DP_TOK_FADE_TROPHIES_TOP_PX, f_in_h) : 0;
        int f_bot_fade = (ui->fact_scroll < max_f) ? clamp_fade_px(DP_TOK_FADE_TROPHIES_BOT_PX, f_in_h) : 0;
        if (f_top_fade > 0 || f_bot_fade > 0) {
          dp_ui_fade_capture(&ui->fade_buf, dst, W, H, f_in_x, f_in_y, f_in_w, f_in_h, f_top_fade, f_bot_fade);
        }

        if (ffc == 0) {
          dp_font_draw_clipped(dst, W, H, lay.det_x + lay.pad_x, text_y(fy, LABEL_LINE, DP_FONT_13_5),
                               lay.det_w - lay.pad_x * 2, DP_FONT_13_5, pal->dim, "No matching facts.");
        }
        for (int fpos = ui->fact_scroll; fpos < ffc; fpos++) {
          int fi = ffacts[fpos];
          int fh = fact_h(&lay, &doc->facts[fi]);
          int first = (fpos == ui->fact_scroll);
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
          int pinfo_x = lay.det_x + lay.pad_x;
          int pinfo_max = lay.zoom_x - (pinfo_x + 16);
          dp_font_draw_clipped(dst, W, H, pinfo_x, text_y(lay.det_y, lay.det_head_h - 2, DP_FONT_15),
                               pinfo_max, DP_FONT_15, pal->ink, pinfo);
          /* Subtle shortcut hint beside toolbar when wide header leaves clean free space */
          if (ui->input_mode != DP_UI_INPUT_TOUCH) {
            int pinfo_end = pinfo_x + dp_font_measure(DP_FONT_15, pinfo) + 14;
            int free_w = (lay.zoom_x - 10) - pinfo_end;
            int hh = lay.det_head_h - 2;
            if (ui->input_mode == DP_UI_INPUT_KEYS) {
              int zw = dp_ui_key_width("Z");
              int zlw = dp_font_measure(DP_FONT_12_5, "Zoom");
              int need_z = zw + 4 + zlw;
              if (pic->is_builtin_sheet) {
                int pw = dp_ui_key_width("P");
                int plw = dp_font_measure(DP_FONT_12_5, "Pal");
                int bw = dp_ui_key_width("[");
                int bw2 = dp_ui_key_width("]");
                int need_all = need_z + 10 + pw + 4 + plw + 10 + bw + 2 + bw2;
                int ky = lay.det_y + (hh - (DP_TOK_KEYCAP_H + 4)) / 2;
                if (free_w >= need_all) {
                  int hx = lay.zoom_x - 10 - need_all;
                  hx += dp_ui_draw_keycap(dst, W, H, hx, ky, "Z", pal, 0) + 4;
                  dp_font_draw(dst, W, H, hx, text_y(lay.det_y, hh, DP_FONT_12_5), DP_FONT_12_5, pal->dim, "Zoom");
                  hx += zlw + 10;
                  hx += dp_ui_draw_keycap(dst, W, H, hx, ky, "P", pal, 0) + 4;
                  dp_font_draw(dst, W, H, hx, text_y(lay.det_y, hh, DP_FONT_12_5), DP_FONT_12_5, pal->dim, "Pal");
                  hx += plw + 10;
                  hx += dp_ui_draw_keycap(dst, W, H, hx, ky, "[", pal, 0) + 2;
                  (void)dp_ui_draw_keycap(dst, W, H, hx, ky, "]", pal, 0);
                } else if (free_w >= need_z) {
                  int hx = lay.zoom_x - 10 - need_z;
                  hx += dp_ui_draw_keycap(dst, W, H, hx, ky, "Z", pal, 0) + 4;
                  dp_font_draw(dst, W, H, hx, text_y(lay.det_y, hh, DP_FONT_12_5), DP_FONT_12_5, pal->dim, "Zoom");
                }
              } else if (free_w >= need_z) {
                int ky = lay.det_y + (hh - (DP_TOK_KEYCAP_H + 4)) / 2;
                int hx = lay.zoom_x - 10 - need_z;
                hx += dp_ui_draw_keycap(dst, W, H, hx, ky, "Z", pal, 0) + 4;
                dp_font_draw(dst, W, H, hx, text_y(lay.det_y, hh, DP_FONT_12_5), DP_FONT_12_5, pal->dim, "Zoom");
              }
            } else if (ui->input_mode == DP_UI_INPUT_PAD) {
              int lsw = dp_ui_pad_chip_width("LS");
              int zlw = dp_font_measure(DP_FONT_12_5, "Zoom");
              int need_z = lsw + 4 + zlw;
              int py = lay.det_y + (hh - 20) / 2;
              if (pic->is_builtin_sheet) {
                int ltw = dp_ui_pad_chip_width("LT");
                int rtw = dp_ui_pad_chip_width("RT");
                int need_all = need_z + 10 + ltw + 4 + rtw;
                if (free_w >= need_all) {
                  int hx = lay.zoom_x - 10 - need_all;
                  dp_ui_draw_pad_chip_raw(dst, W, H, hx, py, "LS", 0, pal);
                  hx += lsw + 4;
                  dp_font_draw(dst, W, H, hx, text_y(lay.det_y, hh, DP_FONT_12_5), DP_FONT_12_5, pal->dim, "Zoom");
                  hx += zlw + 10;
                  dp_ui_draw_pad_chip_raw(dst, W, H, hx, py, "LT", 0, pal);
                  hx += ltw + 4;
                  dp_ui_draw_pad_chip_raw(dst, W, H, hx, py, "RT", 0, pal);
                } else if (free_w >= need_z) {
                  int hx = lay.zoom_x - 10 - need_z;
                  dp_ui_draw_pad_chip_raw(dst, W, H, hx, py, "LS", 0, pal);
                  hx += lsw + 4;
                  dp_font_draw(dst, W, H, hx, text_y(lay.det_y, hh, DP_FONT_12_5), DP_FONT_12_5, pal->dim, "Zoom");
                }
              } else if (free_w >= need_z) {
                int hx = lay.zoom_x - 10 - need_z;
                dp_ui_draw_pad_chip_raw(dst, W, H, hx, py, "LS", 0, pal);
                hx += lsw + 4;
                dp_font_draw(dst, W, H, hx, text_y(lay.det_y, hh, DP_FONT_12_5), DP_FONT_12_5, pal->dim, "Zoom");
              }
            }
          }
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

          /* Console-accurate bit-depth toggle label */
          const char *bpp_lbl = viewer_bpp_label(doc, ui->bpp_mode);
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

        render_sheet_telemetry(ui, doc, &lay, pal, dst);
        render_picture_canvas(ui, doc, &lay, pic, pal, dst);
        if (det_content_foc) {
          dp_ui_draw_outline(dst, W, H, lay.canvas_x, lay.canvas_y, lay.canvas_w, lay.canvas_h,
                             DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->blue);
        }
      } else if (cur && cur->kind == DP_VIEWER_PART_SOUNDS) {
        int shh = lay.det_head_h - 2;
        const char *shdr = "Playable sounds decoded in memory";
        int shdr_x = lay.det_x + lay.pad_x;
        int shdr_end = shdr_x + dp_font_measure(DP_FONT_13_5, shdr) + 14;
        int s_right = (lay.vol_w > 0) ? (lay.vol_x - 12) : (lay.det_x + lay.det_w - lay.pad_x);
        int shdr_max = s_right - shdr_x;
        if (ui->input_mode != DP_UI_INPUT_TOUCH && doc->sound_count > 0u) {
          if (ui->input_mode == DP_UI_INPUT_KEYS) {
            int pw = dp_ui_key_width("P");
            int plw = dp_font_measure(DP_FONT_12_5, "Play");
            int sw_k = dp_ui_key_width("Del");
            int slw = dp_font_measure(DP_FONT_12_5, "Stop");
            int need = pw + 4 + plw + 10 + sw_k + 4 + slw;
            if (s_right - need >= shdr_end) {
              int ky = lay.det_y + (shh - (DP_TOK_KEYCAP_H + 4)) / 2;
              int hx = s_right - need;
              hx += dp_ui_draw_keycap(dst, W, H, hx, ky, "P", pal, 0) + 4;
              dp_font_draw(dst, W, H, hx, text_y(lay.det_y, shh, DP_FONT_12_5), DP_FONT_12_5, pal->dim, "Play");
              hx += plw + 10;
              hx += dp_ui_draw_keycap(dst, W, H, hx, ky, "Del", pal, 0) + 4;
              dp_font_draw(dst, W, H, hx, text_y(lay.det_y, shh, DP_FONT_12_5), DP_FONT_12_5, pal->dim, "Stop");
              shdr_max = (s_right - need) - shdr_x - 10;
            }
          } else if (ui->input_mode == DP_UI_INPUT_PAD) {
            int aw = dp_ui_hint_width(DP_HINT_ACTIVATE, DP_UI_INPUT_PAD);
            int plw = dp_font_measure(DP_FONT_12_5, "Play");
            int xw = dp_ui_pad_chip_width("X");
            int slw = dp_font_measure(DP_FONT_12_5, "Stop");
            int need = aw + 4 + plw + 10 + xw + 4 + slw;
            if (s_right - need >= shdr_end) {
              int py = lay.det_y + (shh - 20) / 2;
              int hx = s_right - need;
              hx += dp_ui_draw_hint(dst, W, H, hx, lay.det_y, shh, DP_HINT_ACTIVATE, DP_UI_INPUT_PAD, pal, 0) + 4;
              dp_font_draw(dst, W, H, hx, text_y(lay.det_y, shh, DP_FONT_12_5), DP_FONT_12_5, pal->dim, "Play");
              hx += plw + 10;
              dp_ui_draw_pad_chip_raw(dst, W, H, hx, py, "X", 0, pal);
              hx += xw + 4;
              dp_font_draw(dst, W, H, hx, text_y(lay.det_y, shh, DP_FONT_12_5), DP_FONT_12_5, pal->dim, "Stop");
              shdr_max = (s_right - need) - shdr_x - 10;
            }
          }
        }
        if (shdr_max > 24) {
          dp_font_draw_clipped(dst, W, H, shdr_x, text_y(lay.det_y, shh, DP_FONT_13_5),
                               shdr_max, DP_FONT_13_5, pal->dim, shdr);
        }
        render_sounds_volume(ui, &lay, pal, dst);
        dp_ui_fill_rect(dst, W, H, lay.det_x, lay.det_y + lay.det_head_h - 2, lay.det_w, 2, pal->line);

        int fsounds[DP_VIEWER_MAX_SOUNDS];
        int fsc = collect_filtered_sounds(ui, doc, fsounds);
        if (doc->sound_count == 0u || fsc == 0) {
          const char *empty_snd = (doc->sound_count == 0u)
            ? "No sound banks or audio tracks found in this copy window."
            : "No matching sounds.";
          draw_words(dst, W, H, lay.det_x + lay.pad_x, lay.snd_y, LABEL_LINE, lay.det_w - lay.pad_x * 2,
                     DP_FONT_15, pal->dim, empty_snd);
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
          int s_bot_fade = (ui->sound_scroll + lay.vis_sounds < fsc)
            ? clamp_fade_px(DP_TOK_FADE_TROPHIES_BOT_PX, s_in_h) : 0;
          if (s_top_fade > 0 || s_bot_fade > 0) {
            dp_ui_fade_capture(&ui->fade_buf, dst, W, H, s_in_x, s_in_y, s_in_w, s_in_h, s_top_fade, s_bot_fade);
          }

          int sx = lay.det_x + lay.pad_x;
          int sw = lay.det_w - lay.pad_x * 2;
          int foc_sy = -1, foc_rh = 0;

          for (int r = 0; r < lay.vis_sounds; r++) {
            int spos = ui->sound_scroll + r;
            if (spos >= fsc) break;
            int si = fsounds[spos];
            const dp_viewer_sound *snd = &doc->sounds[si];
            sound_row_geom rg;
            compute_sound_row_geom(&lay, r, &rg);
            int sy = rg.sy;
            int rh = rg.rh;
            int foc = (si == ui->sound_idx);
            int playing = (si == ui->playing_sound);
            int hov = point_in_box(ui->hover_x, ui->hover_y, rg.sx, sy, rg.sw, rh);
            draw_outer_notched(dst, W, H, rg.sx, sy, rg.sw, rh, hov ? pal->hover : pal->paper, pal->line);
            if (det_content_foc && foc) {
              foc_sy = sy;
              foc_rh = rh;
            }

            int max_sw = (rg.show_wave ? (rg.wx - 12) : (rg.pbx - 12)) - (rg.sx + 16);
            if (max_sw < 64) max_sw = 64;

            int text_top = sy + (rh - 40) / 2;
            dp_font_draw_clipped(dst, W, H, rg.sx + 16, text_y(text_top, 20, DP_FONT_13_5),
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
            dp_font_draw_clipped(dst, W, H, rg.sx + 16, text_y(text_top + 22, 18, DP_FONT_13_5),
                                 max_sw, DP_FONT_13_5, pal->dim, meta);

            if (rg.show_wave) {
              int whov = point_in_box(ui->hover_x, ui->hover_y, rg.wx, rg.wy, rg.ww, rg.wh) ||
                         (ui->wave_dragging && ui->wave_drag_sound == si);
              dp_ui_draw_notched_box(dst, W, H, rg.wx, rg.wy, rg.ww, rg.wh, pal->page,
                                     whov ? pal->blue : pal->line, 1);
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
                  dp_ui_fill_rect(dst, W, H, rg.wx + 3 + bx, rg.wy + (rg.wh - bh) / 2, 1, bh, bar_col);
                }
              }
              if (playing && play_px >= 0) {
                dp_ui_fill_rect(dst, W, H, rg.wx + 3 + play_px, rg.wy + 2, 2, 18, pal->ink);
              }
            }

            int pby = rg.pby;
            int pbhov = point_in_box(ui->hover_x, ui->hover_y, rg.pbx, pby, rg.pbw, rg.pbh);
            if (pbhov && ui->mouse_down) pby += 2;
            uint32_t pbg;
            if (playing) {
              pbg = pbhov ? (ui->theme_mode == DP_THEME_MODE_DARK ? pal->blue : pal->ink) : pal->act;
            } else {
              pbg = pbhov ? pal->act : pal->sky;
            }
            uint32_t pfg = (playing || pbhov) ? pal->on_act : DP_TOK_ON_SKY;
            draw_outer_notched(dst, W, H, rg.pbx, pby, rg.pbw, rg.pbh, pbg, pbg);
            const char *pl = playing ? "Stop" : "Play";
            int plw = dp_font_measure(DP_FONT_13_5, pl);
            dp_font_draw(dst, W, H, rg.pbx + (rg.pbw - plw) / 2, text_y(pby, rg.pbh, DP_FONT_13_5),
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

  /* Pinned top-bar dolphin mark and sound status drawn after view_anim so they never double-fade */
  if (ui->view_anim.phase != 3) {
    dp_mark_draw(fb, W, H, DP_TOK_BAR_MARK_X, (lay.top_h - DP_TOK_BAR_MARK_PX) / 2,
                 DP_TOK_BAR_MARK_PX, ui->logo_pose, ui->logo_colour, ui->theme_mode, 1);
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

static void cycle_focus_pane(dp_viewer_ui *ui, const dp_viewer_doc *doc) {
  if (!viewer_has_content(doc)) {
    ui->focus_pane = (ui->focus_pane == DP_VIEWER_PANE_BACK)
      ? DP_VIEWER_PANE_DETAIL_CONTENT : DP_VIEWER_PANE_BACK;
    return;
  }
  int has_inline_pick = (!doc->has_copy && doc->part_count > 0u);
  if (ui->focus_pane == DP_VIEWER_PANE_PARTS) {
    ui->focus_pane = has_toolbar(ui, doc) ? DP_VIEWER_PANE_DETAIL_TOOLBAR : DP_VIEWER_PANE_DETAIL_CONTENT;
  } else if (ui->focus_pane == DP_VIEWER_PANE_DETAIL_TOOLBAR) {
    ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
  } else if (ui->focus_pane == DP_VIEWER_PANE_DETAIL_CONTENT) {
    ui->focus_pane = DP_VIEWER_PANE_BACK;
  } else if (ui->focus_pane == DP_VIEWER_PANE_BACK) {
    ui->focus_pane = has_inline_pick ? DP_VIEWER_PANE_PICK : DP_VIEWER_PANE_PARTS;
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
    if (ui->search_active) {
      if (ui->search_query[0]) {
        ui->search_query[0] = '\0';
        ui->part_scroll = 0;
        ui->fact_scroll = 0;
        ui->sound_scroll = 0;
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_TICK);
      } else {
        ui->search_active = 0;
        ui->part_scroll = 0;
        ui->fact_scroll = 0;
        ui->sound_scroll = 0;
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_CLOSE);
      }
      return DP_VIEWER_ACT_NONE;
    }
    emit_sound(ui, DP_UI_SND_CLOSE);
    return DP_VIEWER_ACT_BACK;
  }
  if ((ui_keys & DP_UI_SEARCH) && viewer_has_content(doc)) {
    if (!ui->search_active) {
      ui->search_active = 1;
      ui->focus_pane = DP_VIEWER_PANE_PARTS;
      emit_sound(ui, DP_UI_SND_OPEN);
    }
    return DP_VIEWER_ACT_NONE;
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

  if (!viewer_has_content(doc)) {
    ui->pic_dragging = 0;
    ui->wave_dragging = 0;
    ui->wave_drag_sound = -1;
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

  /* Inline "Choose copy" button click when inspecting copy-free module assets */
  if (!doc->has_copy && lay.inline_pick_w > 0 && mouse_clicked &&
      point_in_box(mouse_x, mouse_y, lay.inline_pick_x, lay.inline_pick_y, lay.inline_pick_w, lay.inline_pick_h)) {
    emit_sound(ui, DP_UI_SND_OPEN);
    return DP_VIEWER_ACT_PICK_FILE;
  }

  /* Search bar click (clear/close X button or focus input) when open */
  if (ui->search_active && lay.search_h > 0 && mouse_clicked &&
      point_in_box(mouse_x, mouse_y, lay.search_x, lay.search_y, lay.search_w, lay.search_h)) {
    int clr_x = lay.search_x + lay.search_w - 24;
    if (mouse_x >= clr_x) {
      if (ui->search_query[0]) {
        ui->search_query[0] = '\0';
        ui->part_scroll = 0;
        ui->fact_scroll = 0;
        ui->sound_scroll = 0;
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_TICK);
      } else {
        ui->search_active = 0;
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_CLOSE);
      }
    } else {
      ui->focus_pane = DP_VIEWER_PANE_PARTS;
    }
    return DP_VIEWER_ACT_NONE;
  }

  int fparts[DP_VIEWER_MAX_PARTS];
  int fpc = collect_filtered_parts(ui, doc, fparts);

  /* Mouse wheel over Parts rail scrolls part list independently */
  if (mouse_wheel_y != 0 && point_in_box(mouse_x, mouse_y, lay.rail_x, lay.rail_y, lay.rail_w, lay.rail_h)) {
    int max_ps = fpc - lay.vis_parts;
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
      int fpos = ui->part_scroll + row;
      if (fpos >= fpc) break;
      int idx = fparts[fpos];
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
    if (fpc > 0) {
      int dir = (ui_keys & DP_UI_PREV_PART) ? -1 : 1;
      int cur_pos = find_in_list(fparts, fpc, ui->part_idx);
      if (cur_pos < 0) cur_pos = 0;
      int next_pos = (cur_pos + fpc + dir) % fpc;
      ui->part_idx = fparts[next_pos];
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
        ui->has_active_palette = 0;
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
        ui->has_sheet_offset = 0;
        emit_sound(ui, DP_UI_SND_TICK);
        return DP_VIEWER_ACT_UPDATE_SHEET;
      }
      if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.pg_next_x, lay.zoom_y, lay.pg_btn_w, lay.zoom_h)) {
        uint32_t mp = doc->max_pages ? doc->max_pages : 1u;
        ui->offset_page = (ui->offset_page + 1u) % mp;
        ui->has_sheet_offset = 0;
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
      ui->has_active_palette = 0;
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
      ui->has_sheet_offset = 0;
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

  if (cur && cur->kind == DP_VIEWER_PART_SOUNDS) {
    if (!ui->mouse_down) {
      ui->wave_dragging = 0;
      ui->wave_drag_sound = -1;
      ui->vol_dragging = 0;
    }

    /* Sounds Preview Volume slider (header right, works even with 0 sounds or filtered sounds) */
    if (lay.vol_w > 0) {
      if (ui->mouse_down && ui->vol_dragging) {
        int np = volume_pct_for_x(&lay, mouse_x);
        if (np != ui->preview_volume) {
          set_vol_internal(ui, np);
          return DP_VIEWER_ACT_VOLUME;
        }
        return DP_VIEWER_ACT_NONE;
      }
      if ((mouse_clicked || (ui->mouse_down && !ui->vol_dragging && !ui->wave_dragging)) &&
          point_in_box(mouse_x, mouse_y, lay.vol_x, lay.vol_y, lay.vol_w, lay.vol_h)) {
        if (mouse_clicked && point_in_box(mouse_x, mouse_y, lay.vol_icon_x, lay.vol_y, lay.vol_icon_w, lay.vol_h)) {
          int next_v = (ui->preview_volume > 0) ? 0 : (ui->vol_saved > 0 ? ui->vol_saved : 100);
          set_vol_internal(ui, next_v);
          emit_sound(ui, DP_UI_SND_TICK);
          return DP_VIEWER_ACT_VOLUME;
        }
        if (mouse_x >= lay.vol_track_x - 4) {
          int np = volume_pct_for_x(&lay, mouse_x);
          int changed = (np != ui->preview_volume);
          set_vol_internal(ui, np);
          if (ui->mouse_down) ui->vol_dragging = 1;
          emit_sound(ui, DP_UI_SND_TICK);
          return changed || mouse_clicked ? DP_VIEWER_ACT_VOLUME : DP_VIEWER_ACT_NONE;
        }
      }
    }
    if (ui_keys & (DP_UI_PAGE_PREV | DP_UI_PAGE_NEXT)) {
      int delta = (ui_keys & DP_UI_PAGE_PREV) ? -5 : 5;
      int next_v = ui->preview_volume + delta;
      if (next_v < 0) next_v = 0;
      if (next_v > 100) next_v = 100;
      if (next_v != ui->preview_volume) {
        set_vol_internal(ui, next_v);
        emit_sound(ui, DP_UI_SND_TICK);
        return DP_VIEWER_ACT_VOLUME;
      }
      emit_sound(ui, DP_UI_SND_EDGE);
      return DP_VIEWER_ACT_NONE;
    }

    int fsounds[DP_VIEWER_MAX_SOUNDS];
    int fsc = collect_filtered_sounds(ui, doc, fsounds);
    if (fsc > 0) {
      /* Click-drag waveform scrubbing */
      if (ui->mouse_down && ui->wave_dragging && ui->wave_drag_sound >= 0 &&
          ui->wave_drag_sound < (int)doc->sound_count) {
        sound_row_geom rg;
        compute_sound_row_geom(&lay, 0, &rg);
        if (rg.show_wave) {
          float ph = wave_phase_for_x(&rg, mouse_x);
          if (abs_d((double)ph - (double)ui->seek_phase) > 0.004) {
            ui->sound_idx = ui->wave_drag_sound;
            ui->seek_phase = ph;
            ui->play_phase = ph;
            return DP_VIEWER_ACT_SEEK;
          }
        }
      }

      if (mouse_clicked || (ui->mouse_down && !ui->wave_dragging)) {
        for (int r = 0; r < lay.vis_sounds; r++) {
          int spos = ui->sound_scroll + r;
          if (spos >= fsc) break;
          int si = fsounds[spos];
          sound_row_geom rg;
          compute_sound_row_geom(&lay, r, &rg);
          if (rg.show_wave && point_in_box(mouse_x, mouse_y, rg.wx, rg.wy, rg.ww, rg.wh)) {
            float ph = wave_phase_for_x(&rg, mouse_x);
            ui->sound_idx = si;
            ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
            ui->seek_phase = ph;
            ui->play_phase = ph;
            if (ui->mouse_down) {
              ui->wave_dragging = 1;
              ui->wave_drag_sound = si;
            }
            emit_sound(ui, DP_UI_SND_TICK);
            return DP_VIEWER_ACT_SEEK;
          }
          if (mouse_clicked && point_in_box(mouse_x, mouse_y, rg.sx, rg.sy, rg.sw, rg.rh)) {
            ui->sound_idx = si;
            ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
            if (point_in_box(mouse_x, mouse_y, rg.pbx, rg.pby, rg.pbw, rg.pbh)) {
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
        int cur_spos = find_in_list(fsounds, fsc, ui->sound_idx);
        if (cur_spos < 0) cur_spos = 0;
        int next_spos = cur_spos + ((mouse_wheel_y > 0) ? -1 : 1);
        if (next_spos < 0) next_spos = 0;
        if (next_spos >= fsc) next_spos = fsc - 1;
        int changed = (next_spos != cur_spos);
        ui->sound_idx = fsounds[next_spos];
        clamp_state(ui, doc, &lay);
        emit_sound(ui, changed ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
        return DP_VIEWER_ACT_NONE;
      }
    }
  } else {
    ui->wave_dragging = 0;
    ui->wave_drag_sound = -1;
    ui->vol_dragging = 0;
  }

  if (cur && cur->kind == DP_VIEWER_PART_FACTS && mouse_wheel_y != 0) {
    int prev_f = ui->fact_scroll;
    ui->fact_scroll += (mouse_wheel_y > 0) ? -1 : 1;
    clamp_state(ui, doc, &lay);
    emit_sound(ui, (ui->fact_scroll != prev_f) ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
    return DP_VIEWER_ACT_NONE;
  }

  /* Pane-scoped keyboard & gamepad navigation */
  if (ui->focus_pane == DP_VIEWER_PANE_PICK) {
    if (ui_keys & DP_UI_ACTIVATE) {
      emit_sound(ui, DP_UI_SND_OPEN);
      return DP_VIEWER_ACT_PICK_FILE;
    }
    if (ui_keys & (DP_UI_DOWN | DP_UI_RIGHT)) {
      ui->focus_pane = DP_VIEWER_PANE_PARTS;
      emit_sound(ui, DP_UI_SND_MOVE);
    } else if (ui_keys & (DP_UI_UP | DP_UI_LEFT | DP_UI_HOME | DP_UI_END)) {
      emit_sound(ui, DP_UI_SND_EDGE);
    }
    return DP_VIEWER_ACT_NONE;
  }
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
    int ppos = find_in_list(fparts, fpc, ui->part_idx);
    if (ui_keys & DP_UI_UP) {
      if (ppos > 0) {
        ui->part_idx = fparts[ppos - 1];
        reset_pic_scroll(ui);
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_DOWN) {
      if (ppos >= 0 && ppos + 1 < fpc) {
        ui->part_idx = fparts[ppos + 1];
        reset_pic_scroll(ui);
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        ui->focus_pane = DP_VIEWER_PANE_BACK;
        emit_sound(ui, DP_UI_SND_MOVE);
      }
    } else if (ui_keys & DP_UI_HOME) {
      if (fpc > 0 && ppos != 0) {
        ui->part_idx = fparts[0];
        reset_pic_scroll(ui);
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_END) {
      if (fpc > 0 && ppos != fpc - 1) {
        ui->part_idx = fparts[fpc - 1];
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
          ui->has_active_palette = 0;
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
          ui->has_sheet_offset = 0;
          emit_sound(ui, DP_UI_SND_TICK);
          return DP_VIEWER_ACT_UPDATE_SHEET;
        }
        if (ui->toolbar_focus == DP_VIEWER_TB_PAGE_NEXT) {
          uint32_t mp = doc->max_pages ? doc->max_pages : 1u;
          ui->offset_page = (ui->offset_page + 1u) % mp;
          ui->has_sheet_offset = 0;
          emit_sound(ui, DP_UI_SND_TICK);
          return DP_VIEWER_ACT_UPDATE_SHEET;
        }
      }
    }
    return DP_VIEWER_ACT_NONE;
  }

  /* DP_VIEWER_PANE_DETAIL_CONTENT */
  if (cur && cur->kind == DP_VIEWER_PART_FACTS) {
    int ffacts[DP_VIEWER_MAX_FACTS];
    int ffc = collect_filtered_facts(ui, doc, ffacts);
    int max_f = fact_scroll_max_filtered(doc, &lay, ffacts, ffc);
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
    int fsounds[DP_VIEWER_MAX_SOUNDS];
    int fsc = collect_filtered_sounds(ui, doc, fsounds);
    if (fsc == 0) {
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
    int spos = find_in_list(fsounds, fsc, ui->sound_idx);
    if (spos < 0) spos = 0;
    if (ui_keys & DP_UI_HOME) {
      if (spos > 0) {
        ui->sound_idx = fsounds[0];
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_END) {
      if (spos < fsc - 1) {
        ui->sound_idx = fsounds[fsc - 1];
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    } else if (ui_keys & DP_UI_UP) {
      if (spos > 0) {
        ui->sound_idx = fsounds[spos - 1];
        clamp_state(ui, doc, &lay);
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        ui->focus_pane = DP_VIEWER_PANE_PARTS;
        emit_sound(ui, DP_UI_SND_MOVE);
      }
    } else if (ui_keys & DP_UI_DOWN) {
      if (spos + 1 < fsc) {
        ui->sound_idx = fsounds[spos + 1];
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

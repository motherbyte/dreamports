/*
 * Interactive pixel-font copy setup screen for the Dreamports native launcher,
 * matching the newer Settings layout (760px column, 24px title, notched list box,
 * dolphin logo and sound button in the top bar, Back in the bottom bar, keyed
 * focus rings, and no Theme pill or scrollbar). Renders at native window
 * resolution with zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#include "setup_ui.h"
#include "canvas.h"
#include "font.h"
#include "tokens.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  ITEM_PICK_SLOT = 1,
  ITEM_REMOVE_SLOT = 2,
  ITEM_TOGGLE_EXTRA = 3,
  ITEM_TOGGLE_REMEMBER = 4,
  ITEM_FORGET = 5,
  ITEM_CONTROLS = 6,
  ITEM_PLAY = 7,
  ITEM_VIEWER = 8,
  ITEM_BACK = 9,
  ITEM_CANCEL_HASH = 10
};

#define TITLE_LINE 32
#define SUB_LINE 20
#define LABEL_LINE 20
#define DESC_LINE 20
#define NOTE_LINE 20
#define WHEEL_STEP 48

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

static double abs_d(double v) {
  return v < 0.0 ? -v : v;
}

static void format_bytes_short(uint64_t bytes, char *out, size_t out_sz) {
  if (bytes >= 1024u * 1024u * 1024u) {
    snprintf(out, out_sz, "%.1f GiB", (double)bytes / (1024.0 * 1024.0 * 1024.0));
  } else if (bytes >= 1024u * 1024u) {
    snprintf(out, out_sz, "%.1f MiB", (double)bytes / (1024.0 * 1024.0));
  } else if (bytes >= 1024u) {
    snprintf(out, out_sz, "%.0f KiB", (double)bytes / 1024.0);
  } else {
    snprintf(out, out_sz, "%llu B", (unsigned long long)bytes);
  }
}

static void strip_trailing_dots(const char *src, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  snprintf(out, out_sz, "%s", src ? src : "");
  size_t len = strlen(out);
  while (len > 0u && out[len - 1u] == '.') out[--len] = '\0';
}

static int point_in_box(int x, int y, int bx, int by, int bw, int bh) {
  return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

static int text_y(int line_y, int line_h, dp_font_style style) {
  return line_y + dp_font_line_top(style, line_h);
}

static uint32_t *setup_fb(dp_setup_ui *ui, int *out_w, int *out_h) {
  int w = (ui->vp_w > 0) ? ui->vp_w : DP_SETUP_WIDTH;
  int h = (ui->vp_h > 0) ? ui->vp_h : DP_SETUP_HEIGHT;
  if (w == DP_SETUP_WIDTH && h == DP_SETUP_HEIGHT) {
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
      *out_w = DP_SETUP_WIDTH;
      *out_h = DP_SETUP_HEIGHT;
      return ui->pixels;
    }
    ui->dyn_cap = need;
  }
  *out_w = w;
  *out_h = h;
  return ui->dyn_pixels;
}

static void add_item(dp_setup_ui *ui, int x, int y, int w, int h, int kind, int index) {
  if (ui->item_count >= (int)(sizeof ui->items / sizeof ui->items[0])) return;
  dp_setup_rect *r = &ui->items[ui->item_count++];
  r->x = x;
  r->y = y;
  r->w = w;
  r->h = h;
  r->kind = kind;
  r->index = index;
}

static void emit_sound(dp_setup_ui *ui, int snd) {
  if (ui) ui->last_sound = snd;
}

static void sync_scroll_external(dp_setup_ui *ui) {
  if (!ui) return;
  if (ui->scroll_top != ui->scroll_last_top) {
    ui->scroll_vis = (double)ui->scroll_top;
    ui->scroll_last_top = ui->scroll_top;
  }
}

static void set_scroll_target(dp_setup_ui *ui, int next, int instant) {
  if (!ui) return;
  ui->scroll_top = next;
  ui->scroll_last_top = next;
  if (instant || !ui->animate_scroll || ui->view_anim.motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)next;
  }
}

static int current_draw_scroll(dp_setup_ui *ui) {
  sync_scroll_external(ui);
  if (ui->scroll_top < 0) set_scroll_target(ui, 0, 1);
  if (ui->scroll_top > ui->max_scroll) set_scroll_target(ui, ui->max_scroll, 1);
  if (!ui->animate_scroll || ui->view_anim.motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)ui->scroll_top;
    return ui->scroll_top;
  }
  int v = (int)(ui->scroll_vis + 0.5);
  if (v < 0) v = 0;
  if (v > ui->max_scroll) v = ui->max_scroll;
  return v;
}

static void step_smooth_scroll(double *vis, int target, uint32_t dt_ms, int calm) {
  if (calm) {
    *vis = (double)target;
    return;
  }
  if (dt_ms == 0u) {
    (void)dp_ui_smooth_scroll_step(vis, (double)target, 0u, 0);
    return;
  }
  uint32_t rem = dt_ms;
  while (rem > 0u) {
    uint32_t chunk = rem > 100u ? 100u : rem;
    rem -= chunk;
    if (!dp_ui_smooth_scroll_step(vis, (double)target, chunk, 0)) break;
  }
}

static void draw_ok_check(uint32_t *fb, int w, int h, int x, int y, uint32_t rgba) {
  /* Crisp 12x12 pixel checkmark */
  dp_ui_fill_rect(fb, w, h, x + 1, y + 6, 2, 2, rgba);
  dp_ui_fill_rect(fb, w, h, x + 3, y + 8, 2, 2, rgba);
  dp_ui_fill_rect(fb, w, h, x + 5, y + 6, 2, 2, rgba);
  dp_ui_fill_rect(fb, w, h, x + 7, y + 4, 2, 2, rgba);
  dp_ui_fill_rect(fb, w, h, x + 9, y + 2, 2, 2, rgba);
}

typedef struct setup_metrics {
  int w, h;
  int stacked;
  int top_h, bot_h;
  int band_y, band_h;
  int x0, cw;
  int list_x, list_w;
  int title_y;
  int hdr_h;
  int slot_h;
  int extra_h;
  int play_h;
  int btn_h;
  int action_btn_h;
  int corner_h, corner_y, back_x, back_w;
  dp_ui_status_box status;
  int base_y;
  int hash_y, hash_h;
  int card_y, card_h;
  int note_y;
  /* each copy's and each extra's row, as high as its words once they wrap */
  int slot_hs[DP_COPIES_MAX_SLOTS];
  int slot_text_w[DP_COPIES_MAX_SLOTS];
  int slot_btn_y_off[DP_COPIES_MAX_SLOTS];
  int extra_hs[DP_COPIES_MAX_EXTRAS];
  int extra_text_w[DP_COPIES_MAX_EXTRAS];
  int item_row[DP_SETUP_MAX_ITEMS];
  int row_count;
} setup_metrics;

/* How high a run of words stands in lines `line` high, wrapped to `max_w`. */
static int words_h(dp_font_style style, int line, int max_w, const char *words) {
  if (!words || !words[0]) return 0;
  int gap = line - dp_font_line_height(style);
  if (gap < 0) gap = 0;
  int h = dp_font_draw_wrapped(NULL, 0, 0, 0, 0, max_w, 0, gap, style, 0, words);
  return h > 0 ? h + gap : 0;
}

static void draw_words(uint32_t *band, int W, int BH, int x, int line_y, int line, int max_w, dp_font_style style,
                       uint32_t rgba, const char *words) {
  int gap = line - dp_font_line_height(style);
  if (gap < 0) gap = 0;
  dp_font_draw_wrapped(band, W, BH, x, text_y(line_y, line, style), max_w, 0, gap, style, rgba, words);
}

static void format_extensions(const char *exts, char *out, size_t size) {
  if (!out || size == 0u) return;
  out[0] = '\0';
  if (!exts || !exts[0]) return;
  size_t pos = 0u;
  for (const char *p = exts; *p && pos + 2u < size; p++) {
    if (*p == ',') {
      if (pos + 2u < size) {
        out[pos++] = ',';
        out[pos++] = ' ';
      }
      while (p[1] == ' ') p++;
    } else {
      out[pos++] = *p;
    }
  }
  out[pos] = '\0';
}

static void format_versions(const dp_copy_slot *desc, char *out, size_t size) {
  if (!out || size == 0u) return;
  out[0] = '\0';
  if (!desc || !desc->versions || desc->version_count == 0u) return;
  size_t pos = 0u;
  int shown = 0;
  int extra = 0;
  for (uint32_t v = 0u; v < desc->version_count; v++) {
    const char *nm = (desc->versions[v].name && desc->versions[v].name[0])
      ? desc->versions[v].name
      : ((desc->versions[v].title && desc->versions[v].title[0]) ? desc->versions[v].title : NULL);
    if (!nm || !nm[0]) continue;
    int dup = 0;
    for (uint32_t prev = 0u; prev < v; prev++) {
      const char *pnm = (desc->versions[prev].name && desc->versions[prev].name[0])
        ? desc->versions[prev].name : desc->versions[prev].title;
      if (pnm && strcmp(pnm, nm) == 0) {
        dup = 1;
        break;
      }
    }
    if (dup) continue;
    if (shown < 3) {
      int n = snprintf(out + pos, size - pos, "%s%s", shown > 0 ? ", " : "", nm);
      if (n > 0 && (size_t)n < size - pos) pos += (size_t)n;
      shown++;
    } else {
      extra++;
    }
  }
  if (extra > 0 && pos + 12u < size) {
    snprintf(out + pos, size - pos, " +%d more", extra);
  }
}

/* What the line under a copy's name says, keeping Required/Optional, extensions, and supported versions clear. */
static void slot_detail(const dp_copies_state *copies, uint32_t slot_idx, dp_ui_input_mode imode, char *out, size_t size) {
  const dp_copy_slot_state *s = &copies->slots[slot_idx];
  const dp_copy_slot *desc = (copies && copies->info && copies->info->copies && slot_idx < copies->info->copy_count)
    ? &copies->info->copies[slot_idx] : NULL;
  const char *req_lbl = s->required ? "Required" : "Optional";
  if (s->ready) {
    char sh[9];
    snprintf(sh, sizeof sh, "%.8s", s->sha1);
    if (s->version_name[0]) {
      snprintf(out, size, "%s - %s  SHA-1 %s", req_lbl, s->version_name, sh);
    } else {
      snprintf(out, size, "%s - SHA-1 %s", req_lbl, sh);
    }
    return;
  }
  if (s->status_is_error && s->status[0]) {
    snprintf(out, size, "! %s", s->status);
    return;
  }

  char exts[96];
  char vers[144];
  format_extensions(desc ? desc->extensions : NULL, exts, sizeof exts);
  format_versions(desc, vers, sizeof vers);

  char hint[224];
  hint[0] = '\0';
  if (exts[0] && vers[0]) {
    snprintf(hint, sizeof hint, "%s (%s)", exts, vers);
  } else if (exts[0]) {
    snprintf(hint, sizeof hint, "%s", exts);
  } else if (vers[0]) {
    snprintf(hint, sizeof hint, "%s", vers);
  }

  if (!s->required && s->disabled_extras[0]) {
    if (hint[0]) snprintf(out, size, "Optional - %s - Off: %s", hint, s->disabled_extras);
    else snprintf(out, size, "Optional - Off: %s", s->disabled_extras);
  } else if (s->required) {
    const char *act_txt = (imode == DP_UI_INPUT_TOUCH) ? "tap Add"
      : ((imode == DP_UI_INPUT_PAD) ? "select Add" : "click Add or drop file");
    if (hint[0]) snprintf(out, size, "Required - %s - %s", hint, act_txt);
    else snprintf(out, size, "Required - %s", act_txt);
  } else {
    if (hint[0]) snprintf(out, size, "Optional - %s", hint);
    else snprintf(out, size, "Optional");
  }
}

/* An extra's title line (name) and wrapped subtitle (description + optional copy lock hint). */
static void extra_title_and_desc(
  const dp_copies_state *copies,
  uint32_t i,
  char *out_name,
  size_t name_size,
  char *out_desc,
  size_t desc_size
) {
  const dp_extra_desc *ex = &copies->info->extras[i];
  const char *name = (ex->name && ex->name[0]) ? ex->name : (ex->id ? ex->id : "");
  const char *desc = (ex->description && ex->description[0]) ? ex->description : "";
  snprintf(out_name, name_size, "%s", name);
  if (!dp_copies_extra_available(copies, i) && ex->needs_copy && ex->needs_copy[0]) {
    int sidx = dp_copies_find_slot(copies, ex->needs_copy);
    const char *need_lbl = sidx >= 0 ? copies->slots[sidx].label : ex->needs_copy;
    if (desc[0] && strstr(desc, need_lbl) == NULL) {
      snprintf(out_desc, desc_size, "%s (Needs %s)", desc, need_lbl);
    } else if (desc[0]) {
      snprintf(out_desc, desc_size, "%s", desc);
    } else {
      snprintf(out_desc, desc_size, "Needs %s", need_lbl);
    }
  } else {
    snprintf(out_desc, desc_size, "%s", desc);
  }
}

/* The left of a copy's words: after its ready mark when it has one. */
static int slot_text_x(const setup_metrics *m, const dp_copy_slot_state *s) {
  return m->list_x + DP_TOK_ROW_PAD_X + (s->ready ? 22 : 0);
}

static void compute_metrics(const dp_setup_ui *ui, const dp_copies_state *copies, setup_metrics *m) {
  int w = (ui && ui->vp_w > 0) ? ui->vp_w : DP_SETUP_WIDTH;
  int h = (ui && ui->vp_h > 0) ? ui->vp_h : DP_SETUP_HEIGHT;
  memset(m, 0, sizeof *m);
  m->w = w;
  m->h = h;
  m->stacked = (w <= 380) ? 1 : 0;

  int narrow = w < DP_TOK_BP_NARROW_W;
  int phone = w <= DP_TOK_BP_PHONE_W;
  int compact = h < DP_TOK_BP_LANDSCAPE_H;
  dp_ui_input_mode imode = ui ? ui->input_mode : DP_UI_INPUT_KEYS;

  m->top_h = narrow ? DP_TOK_TOP_BAR_NARROW_H : DP_TOK_TOP_BAR_H;
  m->bot_h = narrow ? DP_TOK_BOT_BAR_NARROW_H : DP_TOK_BOT_BAR_H;
  m->band_y = m->top_h;
  m->band_h = h - m->top_h - m->bot_h;
  if (m->band_h < 40) m->band_h = 40;

  int col_w = w < DP_TOK_COL_MAX_W ? w : DP_TOK_COL_MAX_W;
  int pad = phone ? DP_TOK_COL_PAD_PHONE_X : DP_TOK_COL_PAD_X;
  m->x0 = (w - col_w) / 2 + pad;
  m->cw = col_w - 2 * pad;
  m->list_x = m->x0 + 2;
  m->list_w = m->cw - 4;

  m->title_y = compact ? 12 : (phone ? 22 : 30);
  m->hdr_h = SUB_LINE + 4 + TITLE_LINE + (compact ? 12 : 20);
  m->slot_h = compact ? 54 : 68;
  m->extra_h = compact ? 44 : 52;
  m->play_h = compact ? 36 : 44;
  m->btn_h = compact ? 28 : 32;
  m->action_btn_h = compact ? 32 : 36;
  if (phone) {
    if (m->btn_h < DP_TOK_TOUCH_BTN_MIN_H) m->btn_h = DP_TOK_TOUCH_BTN_MIN_H;
    if (m->action_btn_h < DP_TOK_TOUCH_BTN_MIN_H) m->action_btn_h = DP_TOK_TOUCH_BTN_MIN_H;
    if (m->play_h < DP_TOK_TOUCH_BTN_MIN_H) m->play_h = DP_TOK_TOUCH_BTN_MIN_H;
  }

  m->corner_h = DP_TOK_CORNER_H;
  m->corner_y = h - m->bot_h + (m->bot_h - m->corner_h) / 2;
  m->back_x = DP_TOK_COL_PAD_NARROW_X;
  m->back_w = dp_ui_corner_width_for(DP_HINT_BACK, imode);
  dp_ui_status_layout_for(w, m->top_h, ui ? ui->pad_connected : 0, imode, &m->status);

  uint32_t shown_slots = copies ? copies->slot_count : 0u;
  if (shown_slots > DP_COPIES_MAX_SLOTS) shown_slots = DP_COPIES_MAX_SLOTS;
  uint32_t shown_extras = (copies && copies->extra_count > 0u) ? copies->extra_count : 0u;
  if (shown_extras > DP_COPIES_MAX_EXTRAS) shown_extras = DP_COPIES_MAX_EXTRAS;

  /* Each copy's name and detail wrap beside its buttons (or above them when stacked on narrow viewports <= 380px). */
  int slots_h = 0;
  for (uint32_t i = 0u; i < shown_slots; i++) {
    const dp_copy_slot_state *s = &copies->slots[i];
    int tx = slot_text_x(m, s);
    int max_lw = m->stacked
      ? ((m->list_x + m->list_w - DP_TOK_ROW_PAD_X) - tx)
      : ((m->list_x + m->list_w - (s->ready ? 188 : 112)) - tx);
    if (max_lw < 80) max_lw = 80;
    m->slot_text_w[i] = max_lw;
    char detail[384];
    slot_detail(copies, i, imode, detail, sizeof detail);
    int lh = words_h(DP_FONT_15, LABEL_LINE, max_lw, s->label);
    if (lh < LABEL_LINE) lh = LABEL_LINE;
    int dh = words_h(DP_FONT_13_5, DESC_LINE, max_lw, detail);
    if (dh < DESC_LINE) dh = DESC_LINE;
    int row_pad = (m->slot_h - (LABEL_LINE + 4 + DESC_LINE)) / 2;
    if (row_pad < 8) row_pad = 8;
    int rh = row_pad * 2 + lh + 4 + dh;
    if (m->stacked) {
      m->slot_btn_y_off[i] = row_pad + lh + 4 + dh + 10;
      rh = m->slot_btn_y_off[i] + m->btn_h + row_pad;
    } else {
      m->slot_btn_y_off[i] = 0;
    }
    m->slot_hs[i] = rh > m->slot_h ? rh : m->slot_h;
    slots_h += m->slot_hs[i] + (i > 0u ? 2 : 0);
  }
  int extras_h = 0;
  if (shown_extras > 0u) {
    extras_h = (shown_slots > 0u ? 2 : 0) + 32;
    for (uint32_t i = 0u; i < shown_extras; i++) {
      int avail = dp_copies_extra_available(copies, i);
      int right_ctrl = DP_TOK_ROW_PAD_X + 36 + 16 + (!avail ? 22 : 0);
      int etw = m->list_w - DP_TOK_ROW_PAD_X - right_ctrl;
      if (etw < 80) etw = 80;
      m->extra_text_w[i] = etw;
      char ename[128], edesc[320];
      extra_title_and_desc(copies, i, ename, sizeof ename, edesc, sizeof edesc);
      int nl = words_h(DP_FONT_15, LABEL_LINE, etw, ename);
      if (nl < LABEL_LINE) nl = LABEL_LINE;
      int dl = edesc[0] ? words_h(DP_FONT_13_5, DESC_LINE, etw, edesc) : 0;
      int row_pad = 10;
      int rh = row_pad * 2 + nl + (dl > 0 ? (4 + dl) : 0);
      m->extra_hs[i] = rh > m->extra_h ? rh : m->extra_h;
      extras_h += 2 + m->extra_hs[i];
    }
  }
  m->card_h = slots_h + extras_h;
  if (m->card_h < 48 && shown_slots == 0u) m->card_h = 48;

  m->base_y = m->title_y;
  int after_hdr = m->base_y + m->hdr_h;
  if (ui && ui->hash_active) {
    m->hash_y = after_hdr;
    m->hash_h = compact ? 58 : 64;
    m->card_y = m->hash_y + m->hash_h + 12;
  } else {
    m->hash_y = 0;
    m->hash_h = 0;
    m->card_y = after_hdr;
  }
}

static void add_item_row(dp_setup_ui *ui, setup_metrics *m, int x, int y, int w, int h, int kind, int index, int row) {
  int idx = ui->item_count;
  add_item(ui, x, y, w, h, kind, index);
  if (idx < ui->item_count && idx < DP_SETUP_MAX_ITEMS) {
    m->item_row[idx] = row;
    if (row + 1 > m->row_count) m->row_count = row + 1;
  }
}

static void build_layout(dp_setup_ui *ui, const dp_copies_state *copies, setup_metrics *out_m) {
  setup_metrics m;
  compute_metrics(ui, copies, &m);
  ui->item_count = 0;

  uint32_t shown_slots = copies ? copies->slot_count : 0u;
  if (shown_slots > DP_COPIES_MAX_SLOTS) shown_slots = DP_COPIES_MAX_SLOTS;
  uint32_t shown_extras = (copies && copies->extra_count > 0u) ? copies->extra_count : 0u;
  if (shown_extras > DP_COPIES_MAX_EXTRAS) shown_extras = DP_COPIES_MAX_EXTRAS;

  /* First pass: figure out footer row height (1 or 2 lines) to compute max_scroll accurately */
  int rem_w = 132;
  int forget_w = dp_copies_any_saved(copies) ? 132 : 0;
  int ctrl_w = 104;
  int assets_w = 96;
  int footer_x = 0;
  int footer_rows = 1;
  int widths[4] = { rem_w, forget_w, ctrl_w, assets_w };
  for (int i = 0; i < 4; i++) {
    if (widths[i] <= 0) continue;
    if (footer_x > 0 && footer_x + widths[i] > m.list_w) {
      footer_rows++;
      footer_x = 0;
    }
    footer_x += widths[i] + 10;
  }
  int footer_h = footer_rows * m.action_btn_h + (footer_rows - 1) * 8;
  int note_h = ui->note[0] ? (12 + words_h(DP_FONT_13_5, NOTE_LINE, m.list_w, ui->note)) : 0;
  int pad_bottom = (m.w >= 700) ? 16 : 24;
  int content_h = m.card_y + m.card_h + 16 + m.play_h + 14 + footer_h + note_h + pad_bottom;
  ui->max_scroll = (content_h > m.band_h) ? (content_h - m.band_h) : 0;
  int draw_scroll = current_draw_scroll(ui);

  int screen_oy = m.band_y - draw_scroll;
  int cur_row = 0;
  if (ui->hash_active && m.hash_h > 0) {
    int cw = dp_font_measure(DP_FONT_13_5, "Cancel") + 24;
    int ch = (m.w <= DP_TOK_BP_PHONE_W) ? DP_TOK_TOUCH_BTN_MIN_H : 30;
    int cx = m.list_x + m.list_w - 14 - cw;
    int cy = screen_oy + m.hash_y + 10;
    if (cy + ch > screen_oy + m.hash_y + m.hash_h - 6) cy = screen_oy + m.hash_y + (m.hash_h - ch) / 2;
    add_item_row(ui, &m, cx, cy, cw, ch, ITEM_CANCEL_HASH, 0, cur_row);
    cur_row++;
  }
  int y = m.card_y;
  for (uint32_t i = 0u; i < shown_slots; i++) {
    const dp_copy_slot_state *s = &copies->slots[i];
    if (i > 0u) y += 2;
    if (m.stacked) {
      int by = screen_oy + y + m.slot_btn_y_off[i];
      if (s->ready) {
        int bw = (m.list_w - DP_TOK_ROW_PAD_X * 2 - 8) / 2;
        if (bw < 64) bw = 64;
        int bx1 = m.list_x + DP_TOK_ROW_PAD_X;
        add_item_row(ui, &m, bx1, by, bw, m.btn_h, ITEM_PICK_SLOT, (int)i, cur_row);
        add_item_row(ui, &m, bx1 + bw + 8, by, bw, m.btn_h, ITEM_REMOVE_SLOT, (int)i, cur_row);
      } else {
        add_item_row(ui, &m, m.list_x + DP_TOK_ROW_PAD_X, by, 96, m.btn_h, ITEM_PICK_SLOT, (int)i, cur_row);
      }
    } else {
      int by = screen_oy + y + (m.slot_hs[i] - m.btn_h) / 2;
      if (s->ready) {
        add_item_row(ui, &m, m.list_x + m.list_w - 172, by, 76, m.btn_h, ITEM_PICK_SLOT, (int)i, cur_row);
        add_item_row(ui, &m, m.list_x + m.list_w - 88, by, 72, m.btn_h, ITEM_REMOVE_SLOT, (int)i, cur_row);
      } else {
        add_item_row(ui, &m, m.list_x + m.list_w - 96, by, 80, m.btn_h, ITEM_PICK_SLOT, (int)i, cur_row);
      }
    }
    cur_row++;
    y += m.slot_hs[i];
  }

  if (shown_extras > 0u) {
    if (shown_slots > 0u) y += 2;
    y += 32;
    for (uint32_t i = 0u; i < shown_extras; i++) {
      y += 2;
      add_item_row(ui, &m, m.list_x, screen_oy + y, m.list_w, m.extra_hs[i], ITEM_TOGGLE_EXTRA, (int)i, cur_row);
      cur_row++;
      y += m.extra_hs[i];
    }
  }

  int play_y = m.card_y + m.card_h + 16;
  add_item_row(ui, &m, m.list_x, screen_oy + play_y, m.list_w, m.play_h, ITEM_PLAY, 0, cur_row);
  cur_row++;

  int fy = play_y + m.play_h + 14;
  int fx = m.list_x;
  int kinds[4] = { ITEM_TOGGLE_REMEMBER, ITEM_FORGET, ITEM_CONTROLS, ITEM_VIEWER };
  int started_footer = 0;
  for (int i = 0; i < 4; i++) {
    if (widths[i] <= 0) continue;
    if (fx > m.list_x && (fx - m.list_x) + widths[i] > m.list_w) {
      fx = m.list_x;
      fy += m.action_btn_h + 8;
      cur_row++;
    }
    add_item_row(ui, &m, fx, screen_oy + fy, widths[i], m.action_btn_h, kinds[i], 0, cur_row);
    started_footer = 1;
    fx += widths[i] + 10;
  }
  if (started_footer) cur_row++;
  m.note_y = fy + m.action_btn_h + 12;

  /* Bottom-left ViewBar corner */
  add_item_row(ui, &m, m.back_x, m.corner_y, m.back_w, m.corner_h, ITEM_BACK, 0, cur_row);

  if (ui->focus >= ui->item_count) ui->focus = ui->item_count > 0 ? ui->item_count - 1 : 0;
  if (ui->focus < 0) ui->focus = 0;
  if (out_m) *out_m = m;
}

static void show_focus(dp_setup_ui *ui, const setup_metrics *m, int instant) {
  if (!ui || ui->focus < 0 || ui->focus >= ui->item_count) return;
  sync_scroll_external(ui);
  if (ui->focus == 0) {
    set_scroll_target(ui, 0, instant);
    return;
  }
  const dp_setup_rect *r = &ui->items[ui->focus];
  if (r->kind == ITEM_BACK) return;
  int draw_scroll = current_draw_scroll(ui);
  int item_band_y = r->y - m->band_y + draw_scroll;
  int next = ui->scroll_top;
  if (item_band_y - 12 < next) next = item_band_y - 12;
  if (item_band_y + r->h + 16 > next + m->band_h) {
    next = item_band_y + r->h + 16 - m->band_h;
  }
  if (next < 0) next = 0;
  if (next > ui->max_scroll) next = ui->max_scroll;
  set_scroll_target(ui, next, instant);
}

void dp_setup_ui_init(dp_setup_ui *ui, const dp_copies_state *copies) {
  if (!ui) return;
  memset(ui, 0, sizeof *ui);
  ui->hover_x = -1;
  ui->hover_y = -1;
  ui->prev_mouse_x = -1;
  ui->prev_mouse_y = -1;
  ui->mouse_seen = 0;
  ui->last_sound = -1;
  ui->theme_pref = DP_THEME_SYSTEM;
  ui->theme_mode = DP_THEME_MODE_LIGHT;
  ui->logo_pose = DP_LOGO_POSE_LEAP;
  ui->logo_colour = DP_LOGO_COLOUR_DEEP;
  setup_metrics m;
  build_layout(ui, copies, &m);
  if (copies && dp_copies_ready(copies)) {
    for (int i = 0; i < ui->item_count; i++) {
      if (ui->items[i].kind == ITEM_PLAY) {
        ui->focus = i;
        show_focus(ui, &m, 1);
        break;
      }
    }
  }
}

void dp_setup_ui_free(dp_setup_ui *ui) {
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

void dp_setup_ui_set_viewport(dp_setup_ui *ui, int w, int h) {
  if (!ui) return;
  if (w < 320) w = 320;
  if (h < 240) h = 240;
  ui->vp_w = w;
  ui->vp_h = h;
}

int dp_setup_ui_scroll_pixels(dp_setup_ui *ui, int dy) {
  if (!ui || dy == 0 || ui->max_scroll <= 0) return 0;
  sync_scroll_external(ui);
  int next = ui->scroll_top + dy;
  if (next < 0) next = 0;
  if (next > ui->max_scroll) next = ui->max_scroll;
  if (next == ui->scroll_top) return 0;
  set_scroll_target(ui, next, 1);
  return 1;
}

int dp_setup_ui_scroll_wheel(dp_setup_ui *ui, int wheel_y) {
  if (!ui || wheel_y == 0 || ui->max_scroll <= 0) return 0;
  sync_scroll_external(ui);
  int dy = wheel_y < 0 ? WHEEL_STEP : -WHEEL_STEP;
  int next = ui->scroll_top + dy;
  if (next < 0) next = 0;
  if (next > ui->max_scroll) next = ui->max_scroll;
  if (next == ui->scroll_top) return 0;
  set_scroll_target(ui, next, 0);
  return 1;
}

void dp_setup_ui_set_theme(dp_setup_ui *ui, dp_theme_pref pref, dp_theme_mode mode) {
  if (!ui) return;
  ui->theme_pref = pref;
  ui->theme_mode = mode;
}

void dp_setup_ui_set_input_mode(dp_setup_ui *ui, dp_ui_input_mode mode) {
  if (!ui) return;
  ui->input_mode = mode;
}

void dp_setup_ui_set_bar(
  dp_setup_ui *ui,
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

void dp_setup_ui_set_note(dp_setup_ui *ui, const char *note, int is_error) {
  if (!ui) return;
  snprintf(ui->note, sizeof ui->note, "%s", note ? note : "");
  ui->note_is_error = is_error ? 1 : 0;
}

void dp_setup_ui_set_progress(
  dp_setup_ui *ui,
  int active,
  int pct,
  uint64_t done,
  uint64_t total,
  const char *label
) {
  if (!ui) return;
  ui->hash_active = active ? 1 : 0;
  if (!ui->hash_active) {
    ui->hash_pct = -1;
    ui->hash_done = 0u;
    ui->hash_total = 0u;
    ui->hash_label[0] = '\0';
    return;
  }
  if (pct < -1) pct = -1;
  if (pct > 100) pct = 100;
  ui->hash_pct = pct;
  ui->hash_done = done;
  ui->hash_total = total;
  strip_trailing_dots((label && label[0]) ? label : "Verifying copy", ui->hash_label, sizeof ui->hash_label);
}

int dp_setup_ui_is_animating(const dp_setup_ui *ui) {
  if (!ui) return 0;
  if (ui->view_anim.phase == 1 || ui->view_anim.phase == 2) return 1;
  if (ui->animate_scroll && ui->view_anim.motion != DP_MOTION_CALM &&
      abs_d(ui->scroll_vis - (double)ui->scroll_top) > 0.5) {
    return 1;
  }
  if (ui->hash_active && ui->view_anim.motion != DP_MOTION_CALM) return 1;
  return 0;
}

void dp_setup_ui_set_mouse_down(dp_setup_ui *ui, int mouse_down) {
  if (!ui) return;
  ui->mouse_down = mouse_down ? 1 : 0;
}

void dp_setup_ui_set_keyed(dp_setup_ui *ui, int keyed) {
  if (!ui) return;
  ui->keyed = keyed ? 1 : 0;
}

int dp_setup_ui_take_sound(dp_setup_ui *ui) {
  if (!ui) return -1;
  int snd = ui->last_sound;
  ui->last_sound = -1;
  return snd;
}

void dp_setup_ui_begin_open(
  dp_setup_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
) {
  if (!ui) return;
  ui->animate_scroll = (motion != DP_MOTION_CALM) ? 1 : 0;
  dp_ui_view_anim_begin_open(&ui->view_anim, underlay, w, h, motion);
}

void dp_setup_ui_begin_replace(dp_setup_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  ui->animate_scroll = (motion != DP_MOTION_CALM) ? 1 : 0;
  dp_ui_view_anim_begin_replace(&ui->view_anim, motion);
}

void dp_setup_ui_begin_close(dp_setup_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  dp_ui_view_anim_begin_close(&ui->view_anim, motion);
}

void dp_setup_ui_tick(dp_setup_ui *ui, uint32_t dt_ms) {
  if (!ui) return;
  ui->anim_ms += dt_ms;
  dp_ui_view_anim_tick(&ui->view_anim, dt_ms);
  sync_scroll_external(ui);
  step_smooth_scroll(&ui->scroll_vis, ui->scroll_top, dt_ms, !ui->animate_scroll || ui->view_anim.motion == DP_MOTION_CALM);
}

int dp_setup_ui_close_done(const dp_setup_ui *ui) {
  return ui ? dp_ui_view_anim_close_done(&ui->view_anim) : 1;
}

static void draw_band_btn(
  const dp_setup_ui *ui,
  uint32_t *band,
  int W,
  int BH,
  int band_y,
  const dp_theme_palette *pal,
  const dp_setup_rect *r,
  int focused,
  uint32_t fill,
  uint32_t border,
  uint32_t fg,
  const char *label,
  dp_font_style font
) {
  int ry = r->y - band_y;
  int hov = (ui->hover_y >= band_y && ui->hover_y < band_y + BH) &&
            point_in_box(ui->hover_x, ui->hover_y, r->x, r->y, r->w, r->h);
  if (hov && ui->mouse_down) ry += 2;
  uint32_t bg = (hov && fill == pal->paper) ? pal->hover : fill;
  uint32_t bd = hov ? pal->blue : border;
  draw_outer_notched(band, W, BH, r->x, ry, r->w, r->h, bg, bd);
  if (ui->keyed && focused) {
    dp_ui_draw_outline(band, W, BH, r->x, ry, r->w, r->h, DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
  }
  int tw = dp_font_measure(font, label);
  int tx = r->x + (r->w - tw) / 2;
  if (tx < r->x + 6) tx = r->x + 6;
  dp_font_draw_clipped(band, W, BH, tx, text_y(ry, r->h, font), r->w - 12, font, fg, label);
}

void dp_setup_ui_render(dp_setup_ui *ui, const dp_copies_state *copies, int drag_hover, dp_frame *out_frame) {
  if (!ui) return;
  int W = 0, H = 0;
  uint32_t *fb = setup_fb(ui, &W, &H);
  (void)dp_canvas_begin(fb, W, H);
  setup_metrics m;
  build_layout(ui, copies, &m);

  const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);
  dp_ui_draw_page_bg(fb, W, H, pal, ui->theme_mode,
                     ((ui->vp_w > 0 && ui->vp_h > 0) || dp_canvas_on(fb)) ? &ui->bg_cache : NULL);

  uint32_t *dst = dp_ui_view_anim_begin_frame(&ui->view_anim, fb, W, H);
  if (dst) {
    int draw_scroll = current_draw_scroll(ui);
    uint32_t *band = dst + (size_t)m.band_y * (size_t)W;
    int BH = m.band_h;
    if (m.band_y + BH > H) BH = H - m.band_y;
    int fade_top = (ui->vp_w > 0 && ui->vp_h > 0 && draw_scroll > 0) ? DP_TOK_FADE_TROPHIES_TOP_PX : 0;
    int fade_bot = (ui->vp_w > 0 && ui->vp_h > 0 && ui->max_scroll > 0 && draw_scroll < ui->max_scroll)
      ? DP_TOK_FADE_TROPHIES_BOT_PX : 0;
    dp_ui_fade_capture(&ui->fade_buf, dst, W, H, m.x0 - 4, m.band_y, m.cw + 8, BH, fade_top, fade_bot);

    int oy = -draw_scroll;
    int in_band = (ui->hover_y >= m.band_y && ui->hover_y < m.band_y + BH);

    const dp_module_info *info = copies ? copies->info : NULL;
    const char *title = (info && info->title && info->title[0]) ? info->title : "Dreamports Launcher";
    const char *con = (info && info->console_name && info->console_name[0]) ? info->console_name : "Console";

    dp_font_draw_clipped(band, W, BH, m.x0, text_y(m.base_y + oy, SUB_LINE, DP_FONT_13_5),
                         m.cw, DP_FONT_13_5, pal->blue, con);
    dp_font_draw_clipped(band, W, BH, m.x0, text_y(m.base_y + SUB_LINE + 4 + oy, TITLE_LINE, DP_FONT_24),
                         m.cw, DP_FONT_24, pal->ink, title);

    uint32_t shown_slots = copies ? copies->slot_count : 0u;
    if (shown_slots > DP_COPIES_MAX_SLOTS) shown_slots = DP_COPIES_MAX_SLOTS;
    uint32_t shown_extras = (copies && copies->extra_count > 0u) ? copies->extra_count : 0u;
    if (shown_extras > DP_COPIES_MAX_EXTRAS) shown_extras = DP_COPIES_MAX_EXTRAS;

    int item_cursor = 0;
    if (ui->hash_active && m.hash_h > 0 && item_cursor < ui->item_count && ui->items[item_cursor].kind == ITEM_CANCEL_HASH) {
      const dp_setup_rect *cr = &ui->items[item_cursor];
      int cfoc = (ui->focus == item_cursor++);
      dp_ui_draw_notched_box(band, W, BH, m.list_x, m.hash_y + oy, m.list_w, m.hash_h, pal->hover, pal->blue, 2);

      static const char *const DOTS[4] = { "", ".", "..", "..." };
      int dot_idx = (ui->view_anim.motion == DP_MOTION_CALM) ? 3 : (int)((ui->anim_ms / 300u) % 4u);
      char hmsg[160];
      snprintf(hmsg, sizeof hmsg, "%s%s", ui->hash_label[0] ? ui->hash_label : "Verifying copy", DOTS[dot_idx]);
      int lbl_max_w = cr->x - (m.list_x + 14) - 12;
      if (lbl_max_w < 60) lbl_max_w = 60;
      dp_font_draw_clipped(band, W, BH, m.list_x + 14, text_y(m.hash_y + 10 + oy, 20, DP_FONT_13_5),
                           lbl_max_w, DP_FONT_13_5, pal->ink, hmsg);

      draw_band_btn(ui, band, W, BH, m.band_y, pal, cr, cfoc, pal->paper, pal->line, pal->ink, "Cancel", DP_FONT_13_5);

      int eff_pct = ui->hash_pct;
      if (eff_pct < 0 && ui->hash_total > 0u) {
        eff_pct = (int)((ui->hash_done * 100u) / ui->hash_total);
        if (eff_pct > 100) eff_pct = 100;
      }
      char stats[96];
      stats[0] = '\0';
      if (eff_pct >= 0 && ui->hash_total > 0u) {
        char d_str[32], t_str[32];
        format_bytes_short(ui->hash_done, d_str, sizeof d_str);
        format_bytes_short(ui->hash_total, t_str, sizeof t_str);
        snprintf(stats, sizeof stats, "%d%%  \xC2\xB7  %s / %s", eff_pct, d_str, t_str);
      } else if (eff_pct >= 0) {
        snprintf(stats, sizeof stats, "%d%%", eff_pct);
      } else if (ui->hash_done > 0u) {
        char d_str[32];
        format_bytes_short(ui->hash_done, d_str, sizeof d_str);
        snprintf(stats, sizeof stats, "%s read", d_str);
      }

      int bar_x = m.list_x + 14;
      int bar_y = m.hash_y + m.hash_h - 18 + oy;
      int stats_w = stats[0] ? (dp_font_measure(DP_FONT_12_5, stats) + 12) : 0;
      int bar_w = (cr->x - bar_x - 12) - stats_w;
      if (bar_w < 60) {
        bar_w = m.list_w - 28 - stats_w;
        if (bar_w < 48) bar_w = 48;
      }
      dp_ui_fill_rect(band, W, BH, bar_x, bar_y, bar_w, 8, pal->line);
      if (eff_pct >= 0) {
        int fw = (bar_w * eff_pct) / 100;
        if (eff_pct > 0 && fw < 2) fw = 2;
        if (fw > bar_w) fw = bar_w;
        dp_ui_fill_rect(band, W, BH, bar_x, bar_y, fw, 8, pal->blue);
      } else {
        int sw = bar_w / 3;
        if (sw < 16) sw = 16;
        int travel = bar_w - sw;
        int pos = (ui->view_anim.motion == DP_MOTION_CALM || travel <= 0)
          ? (travel / 2)
          : (int)(((ui->anim_ms / 16u) % (uint32_t)(travel * 2)));
        if (pos > travel) pos = travel * 2 - pos;
        dp_ui_fill_rect(band, W, BH, bar_x + pos, bar_y, sw, 8, pal->blue);
      }
      if (stats[0]) {
        dp_font_draw(band, W, BH, bar_x + bar_w + 10, text_y(bar_y - 4, 16, DP_FONT_12_5),
                     DP_FONT_12_5, pal->dim, stats);
      }
    }

    dp_ui_draw_notched_box(band, W, BH, m.list_x, m.card_y + oy, m.list_w, m.card_h, pal->paper, pal->line, 2);

    int y = m.card_y;
    for (uint32_t i = 0u; i < shown_slots; i++) {
      const dp_copy_slot_state *s = &copies->slots[i];
      if (i > 0u) {
        dp_ui_fill_rect(band, W, BH, m.list_x, y + oy, m.list_w, 2, pal->line);
        y += 2;
      }

      int slot_h = m.slot_hs[i];
      int row_hov = in_band && point_in_box(ui->hover_x, ui->hover_y - m.band_y, m.list_x, y + oy, m.list_w, slot_h);
      if (row_hov) {
        dp_ui_fill_rect(band, W, BH, m.list_x, y + oy, m.list_w, slot_h, pal->hover);
      }

      int tx = slot_text_x(&m, s);
      int max_lw = m.slot_text_w[i];
      int row_pad = (m.slot_h - (LABEL_LINE + 4 + DESC_LINE)) / 2;
      if (row_pad < 8) row_pad = 8;
      int text_top = y + row_pad + oy;
      if (s->ready) {
        int chk_y = m.stacked ? (text_top + (LABEL_LINE - 12) / 2) : (y + oy + (slot_h - 12) / 2);
        draw_ok_check(band, W, BH, m.list_x + DP_TOK_ROW_PAD_X, chk_y, pal->ok);
      }

      int lh = words_h(DP_FONT_15, LABEL_LINE, max_lw, s->label);
      if (lh < LABEL_LINE) lh = LABEL_LINE;
      draw_words(band, W, BH, tx, text_top, LABEL_LINE, max_lw, DP_FONT_15, pal->ink, s->label);

      char detail[384];
      slot_detail(copies, i, ui->input_mode, detail, sizeof detail);
      draw_words(band, W, BH, tx, text_top + lh + 4, DESC_LINE, max_lw, DP_FONT_13_5,
                 s->status_is_error ? pal->err : pal->dim, detail);

      if (s->ready) {
        const dp_setup_rect *r1 = &ui->items[item_cursor];
        int foc1 = (ui->focus == item_cursor++);
        draw_band_btn(ui, band, W, BH, m.band_y, pal, r1, foc1, pal->paper, pal->line, pal->ink, "Change", DP_FONT_13_5);

        const dp_setup_rect *r2 = &ui->items[item_cursor];
        int foc2 = (ui->focus == item_cursor++);
        draw_band_btn(ui, band, W, BH, m.band_y, pal, r2, foc2, pal->paper, pal->line, pal->ink, "Remove", DP_FONT_13_5);
      } else {
        const dp_setup_rect *r1 = &ui->items[item_cursor];
        int foc1 = (ui->focus == item_cursor++);
        uint32_t abg = s->required ? pal->sky : pal->paper;
        uint32_t abd = s->required ? pal->sky : pal->line;
        uint32_t afg = s->required ? DP_TOK_ON_SKY : pal->ink;
        draw_band_btn(ui, band, W, BH, m.band_y, pal, r1, foc1, abg, abd, afg, "Add", DP_FONT_13_5);
      }
      y += slot_h;
    }

    if (shown_extras > 0u) {
      if (shown_slots > 0u) {
        dp_ui_fill_rect(band, W, BH, m.list_x, y + oy, m.list_w, 2, pal->line);
        y += 2;
      }
      dp_font_draw(band, W, BH, m.list_x + DP_TOK_ROW_PAD_X, text_y(y + 6 + oy, SUB_LINE, DP_FONT_13_5),
                   DP_FONT_13_5, pal->dim, "Extras");
      y += 32;
      for (uint32_t i = 0u; i < shown_extras; i++) {
        dp_ui_fill_rect(band, W, BH, m.list_x, y + oy, m.list_w, 2, pal->line);
        y += 2;
        int avail = dp_copies_extra_available(copies, i);
        int on = avail && copies->extra_enabled[i];
        const dp_setup_rect *r = &ui->items[item_cursor];
        int foc = (ui->focus == item_cursor++);
        int ry = r->y - m.band_y;
        int hov = in_band && point_in_box(ui->hover_x, ui->hover_y, r->x, r->y, r->w, r->h);
        if (hov && avail) dp_ui_fill_rect(band, W, BH, r->x, ry, r->w, r->h, pal->hover);
        if (ui->keyed && foc) {
          dp_ui_draw_outline(band, W, BH, r->x, ry, r->w, r->h, DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->focus);
        }

        char ename[128], edesc[320];
        extra_title_and_desc(copies, i, ename, sizeof ename, edesc, sizeof edesc);
        int extra_h = m.extra_hs[i];
        int etw = m.extra_text_w[i];
        int nl = words_h(DP_FONT_15, LABEL_LINE, etw, ename);
        if (nl < LABEL_LINE) nl = LABEL_LINE;
        int dl = edesc[0] ? words_h(DP_FONT_13_5, DESC_LINE, etw, edesc) : 0;
        int block_h = nl + (dl > 0 ? (4 + dl) : 0);
        int ty0 = y + oy + (extra_h - block_h) / 2;
        draw_words(band, W, BH, m.list_x + DP_TOK_ROW_PAD_X, ty0, LABEL_LINE, etw,
                   DP_FONT_15, avail ? pal->ink : pal->dim, ename);
        if (edesc[0]) {
          draw_words(band, W, BH, m.list_x + DP_TOK_ROW_PAD_X, ty0 + nl + 4, DESC_LINE, etw,
                     DP_FONT_13_5, avail ? pal->dim : pal->faint, edesc);
        }

        int sw_x = m.list_x + m.list_w - DP_TOK_ROW_PAD_X - 36;
        int sw_y = y + oy + (extra_h - 20) / 2;
        if (!avail) {
          dp_ui_draw_pixel_icon(band, W, BH, sw_x - 20, sw_y + 3, 2, DP_ICON_LOCK, pal->warn);
        }
        dp_ui_draw_switch_ex(band, W, BH, sw_x, sw_y, on, hov && avail, !avail,
                             (uint32_t)(0x300u + i), pal);
        y += extra_h;
      }
    } else if (shown_slots == 0u) {
      dp_font_draw(band, W, BH, m.list_x + 16, text_y(m.card_y + oy, m.card_h, DP_FONT_15),
                   DP_FONT_15, pal->dim, "No copies required for this game.");
    }

    const dp_setup_rect *back_r = NULL;
    int back_foc = 0;
    while (item_cursor < ui->item_count) {
      const dp_setup_rect *r = &ui->items[item_cursor];
      int foc = (ui->focus == item_cursor++);
      if (r->kind == ITEM_PLAY) {
        int can_play = copies && dp_copies_ready(copies);
        int ry = r->y - m.band_y;
        int hov = in_band && point_in_box(ui->hover_x, ui->hover_y, r->x, r->y, r->w, r->h);
        if (hov && can_play && ui->mouse_down) ry += 2;
        uint32_t pbg = can_play ? (hov ? pal->act : pal->sky) : pal->hover;
        uint32_t pbd = can_play ? (hov ? pal->act : pal->sky) : pal->line;
        uint32_t pfg = can_play ? (hov ? pal->on_act : DP_TOK_ON_SKY) : pal->dim;
        draw_outer_notched(band, W, BH, r->x, ry, r->w, r->h, pbg, pbd);
        if (ui->keyed && foc) {
          dp_ui_draw_outline(band, W, BH, r->x, ry, r->w, r->h, DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
        }
        const char *plab = can_play ? "Play" : "Add required copy to play";
        int pw = dp_font_measure(DP_FONT_15, plab);
        int tx = r->x + (r->w - pw) / 2;
        if (tx < r->x + 8) tx = r->x + 8;
        dp_font_draw_clipped(band, W, BH, tx, text_y(ry, r->h, DP_FONT_15), r->w - 16, DP_FONT_15, pfg, plab);
      } else if (r->kind == ITEM_TOGGLE_REMEMBER) {
        int ry = r->y - m.band_y;
        int hov = in_band && point_in_box(ui->hover_x, ui->hover_y, r->x, r->y, r->w, r->h);
        if (hov && ui->mouse_down) ry += 2;
        draw_outer_notched(band, W, BH, r->x, ry, r->w, r->h, hov ? pal->hover : pal->paper,
                           hov ? pal->blue : pal->line);
        if (ui->keyed && foc) {
          dp_ui_draw_outline(band, W, BH, r->x, ry, r->w, r->h, DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
        }
        int cbx = r->x + 12;
        int cby = ry + (r->h - 14) / 2;
        int rem = (copies && copies->remember) ? 1 : 0;
        draw_outer_notched(band, W, BH, cbx, cby, 14, 14, rem ? pal->blue : pal->paper,
                           rem ? pal->blue : pal->dim);
        if (rem) dp_ui_fill_rect(band, W, BH, cbx + 4, cby + 4, 6, 6, pal->paper);
        dp_font_draw_clipped(band, W, BH, cbx + 22, text_y(ry, r->h, DP_FONT_13_5),
                             r->w - 38, DP_FONT_13_5, pal->ink, "Remember");
      } else if (r->kind == ITEM_FORGET) {
        draw_band_btn(ui, band, W, BH, m.band_y, pal, r, foc, pal->paper, pal->line, pal->ink, "Forget saved", DP_FONT_13_5);
      } else if (r->kind == ITEM_CONTROLS) {
        draw_band_btn(ui, band, W, BH, m.band_y, pal, r, foc, pal->paper, pal->line, pal->ink, "Controls", DP_FONT_13_5);
      } else if (r->kind == ITEM_VIEWER) {
        draw_band_btn(ui, band, W, BH, m.band_y, pal, r, foc, pal->paper, pal->line, pal->ink, "Assets", DP_FONT_13_5);
      } else if (r->kind == ITEM_BACK) {
        back_r = r;
        back_foc = foc;
      }
    }

    if (ui->note[0]) {
      draw_words(band, W, BH, m.list_x, m.note_y + oy, NOTE_LINE, m.list_w, DP_FONT_13_5,
                 ui->note_is_error ? pal->err : pal->dim, ui->note);
    }

    dp_ui_fade_apply(&ui->fade_buf, dst, W, H, m.x0 - 4, m.band_y, m.cw + 8, BH, fade_top, fade_bot);

    if (back_r) {
      int hov = point_in_box(ui->hover_x, ui->hover_y, back_r->x, back_r->y, back_r->w, back_r->h);
      int bdy = (hov && ui->mouse_down) ? 2 : 0;
      dp_ui_draw_corner_for(dst, W, H, back_r->x, back_r->y + bdy, back_r->w, back_r->h,
                            DP_HINT_BACK, ui->input_mode, DP_ICON_BACK, pal->ink, hov, pal->line, pal);
      if (ui->keyed && back_foc) {
        dp_ui_draw_outline(dst, W, H, back_r->x + 2, back_r->y + bdy + 2, back_r->w - 4, back_r->h - 4,
                           DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
      }
    }

    dp_ui_view_anim_end_frame(&ui->view_anim, fb, W, H, m.top_h, m.bot_h);
  }

  /* Pinned top-bar dolphin mark and sound status drawn after view_anim so they never double-fade */
  if (ui->view_anim.phase != 3) {
    dp_mark_draw(fb, W, H, DP_TOK_BAR_MARK_X, (m.top_h - DP_TOK_BAR_MARK_PX) / 2, DP_TOK_BAR_MARK_PX,
                 ui->logo_pose, ui->logo_colour, ui->theme_mode, 1);
    dp_ui_status_box st = m.status;
    int st_hov = point_in_box(ui->hover_x, ui->hover_y, st.x, st.y, st.w, st.h);
    if (st_hov && ui->mouse_down) st.y += 2;
    dp_ui_draw_status_for(fb, W, H, &st, m.top_h, ui->menu_sounds, st_hov, ui->input_mode, pal);

    if (drag_hover) {
      dp_ui_blend_rect(fb, W, H, 0, 0, W, H, DP_TOK_RGBA8888(5, 10, 36, 130));
      dp_ui_draw_dashed_rect(fb, W, H, 12, 12, W - 24, H - 24, 2, 10, pal->blue);
      int dw = 320;
      if (dw > W - 40) dw = W - 40;
      int dh = 60;
      int dx = (W - dw) / 2;
      int dy = (H - dh) / 2;
      dp_ui_draw_notched_box(fb, W, H, dx, dy, dw, dh, pal->paper, pal->blue, 2);
      const char *dmsg = "Drop copy files here";
      int dmw = dp_font_measure(DP_FONT_15, dmsg);
      dp_font_draw(fb, W, H, dx + (dw - dmw) / 2, text_y(dy, dh, DP_FONT_15), DP_FONT_15, pal->ink, dmsg);
    }
  }

  if (out_frame) {
    out_frame->pixels = fb;
    out_frame->width = W;
    out_frame->height = H;
    out_frame->stride_pixels = W;
  }
}

static int point_in_rect(const dp_setup_rect *r, int x, int y) {
  return x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h;
}

static int first_in_row(const dp_setup_ui *ui, const setup_metrics *m, int row) {
  for (int i = 0; i < ui->item_count; i++) {
    if (m->item_row[i] == row) return i;
  }
  return -1;
}

int dp_setup_ui_step_input(
  dp_setup_ui *ui,
  dp_copies_state *copies,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  int *out_pick_slot
) {
  if (out_pick_slot) *out_pick_slot = -1;
  if (!ui || !copies) return DP_SETUP_ACT_NONE;
  if (ui->view_anim.phase == 2 || ui->view_anim.phase == 3) return DP_SETUP_ACT_NONE;

  int mouse_valid = (mouse_x >= 0 && mouse_y >= 0);
  if (mouse_valid) {
    ui->prev_mouse_x = mouse_x;
    ui->prev_mouse_y = mouse_y;
    ui->mouse_seen = 1;
    ui->hover_x = mouse_x;
    ui->hover_y = mouse_y;
  }
  if (ui_keys) ui->keyed = 1;
  if (mouse_clicked) ui->keyed = 0;

  setup_metrics m;
  build_layout(ui, copies, &m);

  if (ui_keys & DP_UI_BACK) return DP_SETUP_ACT_QUIT;
  if (ui_keys & DP_UI_THEME) return DP_SETUP_ACT_THEME;
  if (ui_keys & DP_UI_SOUND) return DP_SETUP_ACT_SOUND;
  if (ui_keys & DP_UI_VIEWER) return DP_SETUP_ACT_VIEWER;

  if (mouse_clicked && mouse_valid &&
      point_in_box(mouse_x, mouse_y, m.status.x, m.status.y, m.status.w, m.status.h)) {
    return DP_SETUP_ACT_SOUND;
  }

  int hit_item = -1;
  if (mouse_valid) {
    for (int i = 0; i < ui->item_count; i++) {
      const dp_setup_rect *r = &ui->items[i];
      if (r->kind != ITEM_BACK && (mouse_y < m.band_y || mouse_y >= m.band_y + m.band_h)) continue;
      if (point_in_rect(r, mouse_x, mouse_y)) {
        hit_item = i;
        break;
      }
    }
  }
  if (hit_item >= 0 && mouse_clicked) {
    ui->focus = hit_item;
  }

  if (ui->item_count > 0) {
    if (ui_keys & DP_UI_HOME) {
      if (ui->focus != 0) {
        ui->focus = 0;
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
      show_focus(ui, &m, 0);
    } else if (ui_keys & DP_UI_END) {
      int last = ui->item_count - 1;
      if (ui->focus != last) {
        ui->focus = last;
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
      show_focus(ui, &m, 0);
    } else if (ui_keys & (DP_UI_UP | DP_UI_DOWN)) {
      int cur_row = m.item_row[ui->focus];
      int target_row = (ui_keys & DP_UI_UP)
        ? ((cur_row - 1 + m.row_count) % m.row_count)
        : ((cur_row + 1) % m.row_count);
      int next = first_in_row(ui, &m, target_row);
      if (next >= 0 && next != ui->focus) {
        ui->focus = next;
        emit_sound(ui, DP_UI_SND_MOVE);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
      show_focus(ui, &m, 0);
    } else if (ui_keys & (DP_UI_LEFT | DP_UI_RIGHT)) {
      int cur_row = m.item_row[ui->focus];
      int dir = (ui_keys & DP_UI_LEFT) ? -1 : 1;
      int cand = ui->focus + dir;
      if (cand >= 0 && cand < ui->item_count && m.item_row[cand] == cur_row) {
        ui->focus = cand;
        emit_sound(ui, DP_UI_SND_MOVE);
        show_focus(ui, &m, 0);
      } else {
        emit_sound(ui, DP_UI_SND_EDGE);
      }
    }
  }

  if (ui_keys & DP_UI_PLAY) {
    if (dp_copies_ready(copies)) return DP_SETUP_ACT_PLAY;
    dp_setup_ui_set_note(ui, "Attach required copies before playing.", 1);
    emit_sound(ui, DP_UI_SND_EMPTY);
    return DP_SETUP_ACT_NONE;
  }

  if ((ui_keys & DP_UI_SECONDARY) && ui->focus >= 0 && ui->focus < ui->item_count) {
    const dp_setup_rect *cur = &ui->items[ui->focus];
    if (cur->kind == ITEM_PICK_SLOT || cur->kind == ITEM_REMOVE_SLOT) {
      int sidx = cur->index;
      if (sidx >= 0 && (uint32_t)sidx < copies->slot_count && copies->slots[sidx].ready) {
        char msg[256];
        dp_copies_remove_slot(copies, copies->slots[sidx].id, copies->remember, msg, sizeof msg);
        dp_setup_ui_set_note(ui, msg, 0);
        emit_sound(ui, DP_UI_SND_OFF);
      }
      return DP_SETUP_ACT_NONE;
    }
  }

  int activate = ((ui_keys & DP_UI_ACTIVATE) != 0u) || (mouse_clicked && hit_item >= 0);
  if (!activate || ui->focus < 0 || ui->focus >= ui->item_count) return DP_SETUP_ACT_NONE;

  const dp_setup_rect *sel = &ui->items[ui->focus];
  if (sel->kind == ITEM_CANCEL_HASH) {
    emit_sound(ui, DP_UI_SND_CLOSE);
    return DP_SETUP_ACT_CANCEL;
  }
  if (sel->kind == ITEM_PICK_SLOT) {
    if (out_pick_slot) *out_pick_slot = sel->index;
    return DP_SETUP_ACT_PICK_FILE;
  }
  if (sel->kind == ITEM_REMOVE_SLOT) {
    int sidx = sel->index;
    if (sidx >= 0 && (uint32_t)sidx < copies->slot_count) {
      char msg[256];
      dp_copies_remove_slot(copies, copies->slots[sidx].id, copies->remember, msg, sizeof msg);
      dp_setup_ui_set_note(ui, msg, 0);
      emit_sound(ui, DP_UI_SND_OFF);
    }
    return DP_SETUP_ACT_NONE;
  }
  if (sel->kind == ITEM_TOGGLE_EXTRA) {
    int eidx = sel->index;
    if (eidx >= 0 && (uint32_t)eidx < copies->extra_count && copies->info && copies->info->extras) {
      const dp_extra_desc *ex = &copies->info->extras[eidx];
      char err[256];
      int want = !copies->extra_enabled[eidx];
      if (!dp_copies_set_extra(copies, ex->id, want, err, sizeof err)) {
        dp_setup_ui_set_note(ui, err, 1);
        emit_sound(ui, DP_UI_SND_EMPTY);
      } else {
        ui->extras_dirty = 1;
        dp_setup_ui_set_note(ui, "", 0);
        emit_sound(ui, want ? DP_UI_SND_ON : DP_UI_SND_OFF);
      }
    }
    return DP_SETUP_ACT_NONE;
  }
  if (sel->kind == ITEM_TOGGLE_REMEMBER) {
    copies->remember = !copies->remember;
    if (copies->remember) {
      char err[256];
      for (uint32_t i = 0; i < copies->slot_count; i++) {
        if (copies->slots[i].ready) copies->slots[i].saved = 1;
      }
      if (!dp_copies_save(copies, err, sizeof err)) {
        dp_setup_ui_set_note(ui, err, 1);
        emit_sound(ui, DP_UI_SND_EMPTY);
      } else {
        dp_setup_ui_set_note(ui, "Remembered copies enabled.", 0);
        emit_sound(ui, DP_UI_SND_ON);
      }
    } else {
      dp_setup_ui_set_note(ui, "Copies will not be saved on this device.", 0);
      emit_sound(ui, DP_UI_SND_OFF);
    }
    return DP_SETUP_ACT_NONE;
  }
  if (sel->kind == ITEM_FORGET) {
    char err[256];
    if (dp_copies_forget_all(copies, err, sizeof err)) {
      dp_setup_ui_set_note(ui, "Forgot saved copies on this device.", 0);
      emit_sound(ui, DP_UI_SND_OFF);
    } else {
      dp_setup_ui_set_note(ui, err, 1);
      emit_sound(ui, DP_UI_SND_EMPTY);
    }
    return DP_SETUP_ACT_NONE;
  }
  if (sel->kind == ITEM_CONTROLS) return DP_SETUP_ACT_CONTROLS;
  if (sel->kind == ITEM_VIEWER) return DP_SETUP_ACT_VIEWER;
  if (sel->kind == ITEM_BACK) return DP_SETUP_ACT_QUIT;
  if (sel->kind == ITEM_PLAY) {
    if (dp_copies_ready(copies)) return DP_SETUP_ACT_PLAY;
    dp_setup_ui_set_note(ui, "Attach required copies before playing.", 1);
    emit_sound(ui, DP_UI_SND_EMPTY);
    return DP_SETUP_ACT_NONE;
  }
  return DP_SETUP_ACT_NONE;
}

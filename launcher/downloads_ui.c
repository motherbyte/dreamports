/*
 * Interactive pixel-font Get Games screen for downloading Ed25519-verified
 * Dreamport release modules without an account, matching the newer Settings
 * layout (760px column, 24px title, exact notched list box, dolphin logo and
 * sound button in the top bar, Back in the bottom bar, keyed focus rings, and
 * no Theme pill or scrollbar). Pure C11, MIT licensed, zero SDL3.
 *
 * SPDX-License-Identifier: MIT
 */

#include "downloads_ui.h"
#include "canvas.h"
#include "font.h"
#include "profile.h"
#include "tokens.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TITLE_LINE 32
#define SUB_LINE 20
#define LABEL_LINE 20
#define DESC_GAP 4
#define DESC_LINE 20
#define NOTE_LINE 20
#define WHEEL_STEP 48

enum {
  DL_FOC_ROW = 0,
  DL_FOC_SOURCES = 1,
  DL_FOC_REFRESH = 2,
  DL_FOC_BACK = 3,
  DL_FOC_CANCEL = 4
};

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

static void strip_trailing_dots(const char *src, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  snprintf(out, out_sz, "%s", src ? src : "");
  size_t len = strlen(out);
  while (len > 0u && out[len - 1u] == '.') out[--len] = '\0';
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

static void format_eta_short(uint64_t rem_bytes, uint64_t bps, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  out[0] = '\0';
  if (bps == 0u || rem_bytes == 0u) return;
  uint64_t secs = (rem_bytes + bps - 1u) / bps;
  if (secs < 60u) {
    snprintf(out, out_sz, "%llus left", (unsigned long long)secs);
  } else if (secs < 3600u) {
    snprintf(out, out_sz, "%llum %02llus left", (unsigned long long)(secs / 60u), (unsigned long long)(secs % 60u));
  } else {
    snprintf(out, out_sz, "%lluh %02llum left", (unsigned long long)(secs / 3600u), (unsigned long long)((secs % 3600u) / 60u));
  }
}

typedef struct dl_layout {
  int w, h;
  int stacked_input;
  int top_h, bot_h;
  int band_y, band_h;
  int x0, cw;
  int list_x, list_w;
  int title_y;
  int sub_y;
  int src_x, src_y, src_w, src_h;
  int ref_x, ref_y, ref_w, ref_h;
  int reset_x, reset_y, reset_w, reset_h;
  int add_y, add_h;
  int in_x, in_y, in_w, in_h;
  int add_bx, add_by, add_bw, add_bh;
  int fld_bx, fld_by, fld_bw, fld_bh;
  int hint_y;
  int busy_y, busy_h;
  int cancel_x, cancel_y, cancel_w, cancel_h;
  int list_y;
  int row_pad;
  int row_h;
  int list_h;
  int note_y;
  int content_h;
  int max_scroll;
  int corner_y, corner_h, back_x, back_w;
  dp_ui_status_box status;
  /* Get Dreamports' rows, each as high as its name and details once they wrap */
  int rows_y[DP_DOWNLOADS_MAX + 1];
  int rows_h[DP_DOWNLOADS_MAX + 1];
} dl_layout;

static void emit_sound(dp_downloads_ui *ui, int snd) {
  if (ui) ui->last_sound = snd;
}

static void sync_scroll_external(dp_downloads_ui *ui) {
  if (!ui) return;
  if (ui->scroll != ui->scroll_last_top) {
    ui->scroll_vis = (double)ui->scroll;
    ui->scroll_last_top = ui->scroll;
  }
}

static void set_scroll_target(dp_downloads_ui *ui, int next, int instant) {
  if (!ui) return;
  ui->scroll = next;
  ui->scroll_last_top = next;
  if (instant || !ui->animate_scroll || ui->view_anim.motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)next;
  }
}

static int current_draw_scroll(dp_downloads_ui *ui, int max_scroll) {
  sync_scroll_external(ui);
  if (ui->scroll < 0) set_scroll_target(ui, 0, 1);
  if (ui->scroll > max_scroll) set_scroll_target(ui, max_scroll, 1);
  if (!ui->animate_scroll || ui->view_anim.motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)ui->scroll;
    return ui->scroll;
  }
  int v = (int)(ui->scroll_vis + 0.5);
  if (v < 0) v = 0;
  if (v > max_scroll) v = max_scroll;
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

static int effective_games_zone(const dp_downloads_ui *ui, int cnt) {
  if (!ui) return DL_FOC_ROW;
  if (ui->focus_zone == DL_FOC_CANCEL && !ui->busy) {
    return (cnt > 0) ? DL_FOC_ROW : DL_FOC_REFRESH;
  }
  if (cnt <= 0 && ui->focus_zone == DL_FOC_ROW) return DL_FOC_REFRESH;
  return ui->focus_zone;
}

static void sync_legacy_focus_flags(dp_downloads_ui *ui, int cnt) {
  if (!ui) return;
  if (ui->view_mode == DP_DOWNLOADS_VIEW_SOURCES) {
    ui->focus_sources = 0;
    ui->focus_refresh = 0;
    ui->focus_back = (ui->source_selected == ui->source_count) ? 1 : 0;
    return;
  }
  int ez = effective_games_zone(ui, cnt);
  ui->focus_sources = (ez == DL_FOC_SOURCES) ? 1 : 0;
  ui->focus_refresh = (ez == DL_FOC_REFRESH) ? 1 : 0;
  ui->focus_back = (ez == DL_FOC_BACK) ? 1 : 0;
}

static int point_in_box(int x, int y, int bx, int by, int bw, int bh) {
  return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

static int dl_has_launcher(const dp_download_list *list) {
  return (list && list->launcher.present) ? 1 : 0;
}

static int dl_row_count(const dp_download_list *list) {
  return (list ? (int)list->count : 0) + dl_has_launcher(list);
}

static int text_y(int line_y, int line_h, dp_font_style style) {
  return line_y + dp_font_line_top(style, line_h);
}

/* How high a run of words stands in lines `line` high, wrapped to `max_w`. */
static int words_h(dp_font_style style, int line, int max_w, const char *words) {
  if (!words || !words[0]) return 0;
  int gap = line - dp_font_line_height(style);
  if (gap < 0) gap = 0;
  int h = dp_font_draw_wrapped(NULL, 0, 0, 0, 0, max_w, 0, gap, style, 0, words);
  return h > 0 ? h + gap : 0;
}

static int draw_words(uint32_t *band, int W, int BH, int x, int line_y, int line, int max_w, dp_font_style style,
                      uint32_t rgba, const char *words) {
  int gap = line - dp_font_line_height(style);
  if (gap < 0) gap = 0;
  int h = dp_font_draw_wrapped(band, W, BH, x, text_y(line_y, line, style), max_w, 0, gap, style, rgba, words);
  return h > 0 ? h + gap : 0;
}

static const char *chip_label(dp_dl_state state, int is_launcher, int active_hover) {
  if (state == DP_DL_STATE_INSTALLED) {
    if (is_launcher) return "Up to date";
    return active_hover ? "Reinstall" : "Installed";
  }
  if (state == DP_DL_STATE_UPDATE) return "Update";
  return "Get";
}

/* A row of Get Dreamports: its name, the line of details under it, and what its button says. */
static const char *row_words(const dp_download_list *list, int row, char *sub, size_t sub_size, dp_dl_state *state,
                             int *is_launcher) {
  if (dl_has_launcher(list) && row == 0) {
    const dp_launcher_release *lr = &list->launcher;
    unsigned kb = (unsigned)((lr->size_bytes + 1023u) / 1024u);
    if (lr->state == DP_DL_STATE_UPDATE) {
      snprintf(sub, sub_size, "Version %s (current %s)  \xC2\xB7  %u KiB  \xC2\xB7  Ed25519 verified",
               lr->version, DP_LAUNCHER_VERSION, kb);
    } else if (!kb) {
      snprintf(sub, sub_size, "Version %s  \xC2\xB7  On dreamports.net", lr->version);
    } else {
      snprintf(sub, sub_size, "Version %s  \xC2\xB7  %u KiB  \xC2\xB7  Ed25519 verified", lr->version, kb);
    }
    *state = lr->state;
    *is_launcher = 1;
    return "Dreamports Launcher";
  }
  const dp_download_item *it = &list->items[row - dl_has_launcher(list)];
  /* one that came with the launcher, as all of them do on dreamports.net, was never downloaded or verified apart */
  unsigned kb = (unsigned)((it->size_bytes + 1023u) / 1024u);
  if (!kb) snprintf(sub, sub_size, "%s  \xC2\xB7  On dreamports.net", it->platform[0] ? it->platform : it->game_id);
  else snprintf(sub, sub_size, "%s  \xC2\xB7  %u KiB  \xC2\xB7  Ed25519 verified", it->platform[0] ? it->platform : it->game_id, kb);
  *state = it->state;
  *is_launcher = 0;
  return it->title[0] ? it->title : it->game_id;
}

/* Where a row's button stands, and how wide its words may run beside it. */
static void row_chip(const dp_downloads_ui *ui, const dl_layout *lay, dp_dl_state state, int is_launcher, int *cx, int *cw, int *max_tw) {
  const char *lbl = (is_launcher && ui && ui->restart_ready) ? "Restart to update" : chip_label(state, is_launcher, 0);
  int clw = dp_font_measure(DP_FONT_13_5, lbl);
  if (state == DP_DL_STATE_INSTALLED && !is_launcher) {
    int rlw = dp_font_measure(DP_FONT_13_5, "Reinstall");
    if (rlw > clw) clw = rlw;
  }
  *cw = (clw + 24 > 104) ? (clw + 24) : 104;
  *cx = lay->list_x + lay->list_w - 16 - *cw;
  *max_tw = *cx - (lay->list_x + 28);
}

/* What the empty list says, while the sources are checked and once nothing came. */
static void empty_words(const dp_downloads_ui *ui, char *head_buf, size_t head_size, const char **sub) {
  int loading = ui && ui->loading;
  if (loading) {
    static const char *const DOTS[4] = { "", ".", "..", "..." };
    int dot_idx = (ui->view_anim.motion == DP_MOTION_CALM) ? 3 : (int)((ui->anim_ms / 300u) % 4u);
    snprintf(head_buf, head_size, "Checking release sources%s", DOTS[dot_idx]);
    *sub = "Looking for signed Dreamports without an account.";
    return;
  }
  snprintf(head_buf, head_size, "No verified release modules loaded.");
  dp_ui_input_mode imode = ui ? ui->input_mode : DP_UI_INPUT_KEYS;
  if (imode == DP_UI_INPUT_TOUCH) {
    *sub = "Tap Refresh to check releases again, or tap Sources.";
  } else if (imode == DP_UI_INPUT_PAD) {
    *sub = "Select Refresh to check releases again, or open Sources.";
  } else {
    *sub = "Press R or Refresh to check releases again, or S for Sources.";
  }
}

static int header_btn_width(const char *label, int hint_w) {
  int tw = dp_font_measure(DP_FONT_13_5, label);
  return 10 + (hint_w > 0 ? (hint_w + 8) : 0) + tw + 10;
}

static uint32_t *dl_fb(dp_downloads_ui *ui, int *out_w, int *out_h) {
  int w = (ui->vp_w > 0) ? ui->vp_w : DP_DOWNLOADS_UI_WIDTH;
  int h = (ui->vp_h > 0) ? ui->vp_h : DP_DOWNLOADS_UI_HEIGHT;
  if (w == DP_DOWNLOADS_UI_WIDTH && h == DP_DOWNLOADS_UI_HEIGHT) {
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
      *out_w = DP_DOWNLOADS_UI_WIDTH;
      *out_h = DP_DOWNLOADS_UI_HEIGHT;
      return ui->pixels;
    }
    ui->dyn_cap = need;
  }
  *out_w = w;
  *out_h = h;
  return ui->dyn_pixels;
}

static void compute_layout(const dp_downloads_ui *ui, const dp_download_list *list, dl_layout *lay) {
  int w = (ui && ui->vp_w > 0) ? ui->vp_w : DP_DOWNLOADS_UI_WIDTH;
  int h = (ui && ui->vp_h > 0) ? ui->vp_h : DP_DOWNLOADS_UI_HEIGHT;
  memset(lay, 0, sizeof *lay);
  lay->w = w;
  lay->h = h;

  int narrow = w < DP_TOK_BP_NARROW_W;
  int phone = w <= DP_TOK_BP_PHONE_W;
  int compact = h < DP_TOK_BP_LANDSCAPE_H;
  dp_ui_input_mode imode = ui ? ui->input_mode : DP_UI_INPUT_KEYS;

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

  lay->title_y = compact ? 12 : (phone ? 22 : 30);
  lay->sub_y = lay->title_y + TITLE_LINE + 6;
  lay->ref_h = compact ? 30 : 32;
  if (phone && lay->ref_h < DP_TOK_TOUCH_BTN_MIN_H) lay->ref_h = DP_TOK_TOUCH_BTN_MIN_H;
  lay->row_pad = compact ? DP_TOK_ROW_PAD_Y_COMPACT : ((w >= 700 && h <= 820) ? DP_TOK_ROW_PAD_Y_TIGHT : DP_TOK_ITEM_GAP);
  lay->row_h = lay->row_pad * 2 + LABEL_LINE + DESC_GAP + DESC_LINE;
  if (phone && lay->row_h < DP_TOK_TOUCH_BTN_MIN_H + 16) lay->row_h = DP_TOK_TOUCH_BTN_MIN_H + 16;

  if (ui && ui->view_mode == DP_DOWNLOADS_VIEW_SOURCES) {
    lay->stacked_input = (w <= 380) ? 1 : 0;
    lay->reset_w = dp_font_measure(DP_FONT_13_5, "Reset defaults") + 24;
    lay->reset_h = lay->ref_h;
    lay->reset_x = lay->list_x + lay->list_w - lay->reset_w;
    lay->reset_y = lay->title_y + (TITLE_LINE - lay->reset_h) / 2;
    /* a window too narrow for the title and its button side by side puts the button on a line of its own under it */
    if (lay->x0 + dp_font_measure(DP_FONT_24, "Release sources") + 16 > lay->reset_x) {
      lay->reset_y = lay->title_y + TITLE_LINE + 8;
      lay->sub_y = lay->reset_y + lay->reset_h + 8;
    }

    lay->add_y = lay->sub_y + SUB_LINE + (compact ? DP_TOK_ITEM_GAP : DP_TOK_SECTION_GAP);
    int btn_h = phone ? DP_TOK_TOUCH_BTN_MIN_H : 34;
    lay->in_x = lay->list_x + DP_TOK_ROW_PAD_X;
    lay->in_y = lay->add_y + DP_TOK_ITEM_GAP;
    lay->in_h = btn_h;
    if (lay->stacked_input) {
      lay->in_w = lay->list_w - DP_TOK_ROW_PAD_X * 2;
      if (lay->in_w < 120) lay->in_w = 120;
      int half_w = (lay->in_w - 8) / 2;
      if (half_w < 64) half_w = 64;
      lay->add_bx = lay->in_x;
      lay->add_by = lay->in_y + lay->in_h + 8;
      lay->add_bw = half_w;
      lay->add_bh = btn_h;
      lay->fld_bx = lay->add_bx + half_w + 8;
      lay->fld_by = lay->add_by;
      lay->fld_bw = lay->in_w - half_w - 8;
      lay->fld_bh = btn_h;
      lay->hint_y = lay->add_by + btn_h + 6;
      lay->add_h = (lay->hint_y + 24) - lay->add_y;
    } else {
      lay->fld_bw = dp_font_measure(DP_FONT_13_5, "Folder") + 22;
      lay->add_bw = dp_font_measure(DP_FONT_13_5, "Add") + 24;
      lay->fld_bx = lay->list_x + lay->list_w - DP_TOK_ROW_PAD_X - lay->fld_bw;
      lay->add_bx = lay->fld_bx - 8 - lay->add_bw;
      lay->in_w = lay->add_bx - 8 - lay->in_x;
      if (lay->in_w < 120) lay->in_w = 120;
      lay->add_by = lay->in_y;
      lay->add_bh = btn_h;
      lay->fld_by = lay->in_y;
      lay->fld_bh = btn_h;
      lay->hint_y = lay->in_y + lay->in_h + 6;
      lay->add_h = (lay->hint_y + 24) - lay->add_y;
    }

    lay->list_y = lay->add_y + lay->add_h + DP_TOK_ITEM_GAP;
    int cnt = ui->source_count;
    lay->list_h = (cnt > 0) ? (cnt * lay->row_h + (cnt - 1) * 2) : (lay->row_pad * 2 + LABEL_LINE + DESC_GAP + DESC_LINE);
    lay->note_y = lay->list_y + lay->list_h + 14;
  } else {
    int ref_hint_w = (imode == DP_UI_INPUT_KEYS) ? dp_ui_key_width("R") : 0;
    int src_hint_w = dp_ui_hint_width(DP_HINT_SETTINGS, imode);
    lay->ref_w = header_btn_width("Refresh", ref_hint_w);
    lay->ref_x = lay->list_x + lay->list_w - lay->ref_w;
    lay->ref_y = lay->title_y + (TITLE_LINE - lay->ref_h) / 2;

    lay->src_h = lay->ref_h;
    lay->src_w = header_btn_width("Sources", src_hint_w);
    lay->src_x = lay->ref_x - 10 - lay->src_w;
    lay->src_y = lay->ref_y;
    /* on a phone the title and the two buttons don't fit on one line: the buttons go on a line of their own under it */
    if (lay->x0 + dp_font_measure(DP_FONT_24, "Get Dreamports") + 16 > lay->src_x) {
      lay->ref_y = lay->src_y = lay->title_y + TITLE_LINE + 8;
      lay->sub_y = lay->ref_y + lay->ref_h + 8;
    }

    int after_sub = lay->sub_y + SUB_LINE + (compact ? 14 : 20);
    if (ui && ui->busy) {
      lay->busy_y = after_sub;
      lay->busy_h = compact ? 58 : 64;
      lay->cancel_w = dp_font_measure(DP_FONT_13_5, "Cancel") + 24;
      lay->cancel_h = phone ? DP_TOK_TOUCH_BTN_MIN_H : 30;
      lay->cancel_x = lay->list_x + lay->list_w - 14 - lay->cancel_w;
      lay->cancel_y = lay->busy_y + 8;
      if (lay->cancel_y + lay->cancel_h > lay->busy_y + lay->busy_h - 6) {
        lay->cancel_y = lay->busy_y + (lay->busy_h - lay->cancel_h) / 2;
      }
      lay->list_y = lay->busy_y + lay->busy_h + 12;
    } else {
      lay->list_y = after_sub;
    }

    int cnt = dl_row_count(list);
    /* a game's name and its details wrap beside its button, so each row is as high as its words, and the empty
       list's two lines wrap in the box */
    if (cnt > 0) {
      int y = lay->list_y;
      for (int row = 0; row < cnt; row++) {
        char sub[192];
        dp_dl_state state;
        int is_launcher;
        const char *title = row_words(list, row, sub, sizeof sub, &state, &is_launcher);
        int cx, cw, max_tw;
        row_chip(ui, lay, state, is_launcher, &cx, &cw, &max_tw);
        int th = words_h(DP_FONT_15, LABEL_LINE, max_tw, title);
        if (th < LABEL_LINE) th = LABEL_LINE;
        int dh = words_h(DP_FONT_13_5, DESC_LINE, max_tw, sub);
        if (dh < DESC_LINE) dh = DESC_LINE;
        int rh = lay->row_pad * 2 + th + DESC_GAP + dh;
        if (row > 0) y += 2;
        lay->rows_y[row] = y;
        lay->rows_h[row] = rh > lay->row_h ? rh : lay->row_h;
        y += lay->rows_h[row];
      }
      lay->list_h = y - lay->list_y;
    } else {
      char head[96];
      const char *sub;
      empty_words(ui, head, sizeof head, &sub);
      int th = words_h(DP_FONT_15, LABEL_LINE, lay->list_w - 32, head);
      int dh = words_h(DP_FONT_13_5, DESC_LINE, lay->list_w - 32, sub);
      lay->list_h = lay->row_pad * 2 + (th > LABEL_LINE ? th : LABEL_LINE) + DESC_GAP + (dh > DESC_LINE ? dh : DESC_LINE);
    }
    lay->note_y = lay->list_y + lay->list_h + 14;
  }

  int pad_bottom = (w >= 700) ? DP_TOK_COL_PAD_PHONE_X : DP_TOK_COL_PAD_X;
  int note_h = (ui && ui->note[0]) ? words_h(DP_FONT_13_5, NOTE_LINE, lay->list_w, ui->note) : 0;
  lay->content_h = lay->note_y + (note_h > NOTE_LINE ? note_h : NOTE_LINE) + pad_bottom;
  lay->max_scroll = lay->content_h - lay->band_h;
  if (lay->max_scroll < 0) lay->max_scroll = 0;

  lay->corner_h = DP_TOK_CORNER_H;
  lay->corner_y = h - lay->bot_h + (lay->bot_h - lay->corner_h) / 2;
  lay->back_x = DP_TOK_COL_PAD_NARROW_X;
  lay->back_w = dp_ui_corner_width_for(DP_HINT_BACK, imode);
  dp_ui_status_layout_for(w, lay->top_h, ui ? ui->pad_connected : 0, imode, &lay->status);
}

static void clamp_state(dp_downloads_ui *ui, const dp_download_list *list, const dl_layout *lay) {
  sync_scroll_external(ui);
  ui->max_scroll = lay->max_scroll;
  if (ui->scroll < 0) set_scroll_target(ui, 0, 1);
  if (ui->scroll > lay->max_scroll) set_scroll_target(ui, lay->max_scroll, 1);

  if (ui->view_mode == DP_DOWNLOADS_VIEW_SOURCES) {
    int min_sel = ui->sources_are_default ? -2 : -3;
    int max_sel = ui->source_count; /* ui->source_count represents the Back button */
    if (ui->source_selected < min_sel) ui->source_selected = min_sel;
    if (ui->source_selected == -1) ui->source_selected = -2;
    if (ui->source_selected > max_sel) ui->source_selected = max_sel;
    if (ui->source_subbtn < 0) ui->source_subbtn = 0;
    if (ui->source_subbtn > 2) ui->source_subbtn = 2;
    sync_legacy_focus_flags(ui, 0);
    return;
  }

  int cnt = dl_row_count(list);
  if (ui->focus_zone < DL_FOC_ROW || ui->focus_zone > DL_FOC_CANCEL) ui->focus_zone = DL_FOC_ROW;
  if (ui->focus_zone == DL_FOC_CANCEL && !ui->busy) {
    ui->focus_zone = (cnt > 0) ? DL_FOC_ROW : DL_FOC_REFRESH;
  }
  if (cnt <= 0) {
    ui->selected = 0;
  } else {
    if (ui->selected < 0) ui->selected = 0;
    if (ui->selected >= cnt) ui->selected = cnt - 1;
  }
  sync_legacy_focus_flags(ui, cnt);
}

static void show_selected(dp_downloads_ui *ui, const dl_layout *lay) {
  if (!ui) return;
  sync_scroll_external(ui);
  if (ui->view_mode == DP_DOWNLOADS_VIEW_SOURCES) {
    if (ui->source_selected < 0) {
      set_scroll_target(ui, 0, 0);
      return;
    }
    if (ui->source_selected >= ui->source_count) return; /* Back corner */
    int ry = lay->list_y + ui->source_selected * (lay->row_h + 2);
    int next = ui->scroll;
    if (ry - 8 < next) next = ry - 8;
    if (ry + lay->row_h + 12 > next + lay->band_h) next = ry + lay->row_h + 12 - lay->band_h;
    if (next < 0) next = 0;
    if (next > lay->max_scroll) next = lay->max_scroll;
    set_scroll_target(ui, next, 0);
    return;
  }
  if (ui->focus_zone == DL_FOC_SOURCES || ui->focus_zone == DL_FOC_REFRESH || ui->focus_zone == DL_FOC_CANCEL) {
    set_scroll_target(ui, 0, 0);
    return;
  }
  if (ui->focus_zone == DL_FOC_BACK) return;
  if (ui->selected == 0) {
    set_scroll_target(ui, 0, 0);
    return;
  }
  int ry = lay->rows_y[ui->selected];
  int rh = lay->rows_h[ui->selected];
  int next = ui->scroll;
  if (ry - 8 < next) next = ry - 8;
  if (ry + rh + 12 > next + lay->band_h) next = ry + rh + 12 - lay->band_h;
  if (next < 0) next = 0;
  if (next > lay->max_scroll) next = lay->max_scroll;
  set_scroll_target(ui, next, 0);
}

void dp_downloads_ui_init(dp_downloads_ui *ui) {
  if (!ui) return;
  memset(ui, 0, sizeof *ui);
  ui->hover_x = -1;
  ui->hover_y = -1;
  ui->prev_mouse_x = -1;
  ui->prev_mouse_y = -1;
  ui->mouse_seen = 0;
  ui->last_sound = -1;
  ui->progress_pct = -1;
  ui->focus_zone = DL_FOC_ROW;
  ui->source_selected = -2;
  ui->theme_pref = DP_THEME_SYSTEM;
  ui->theme_mode = DP_THEME_MODE_LIGHT;
  ui->logo_pose = DP_LOGO_POSE_LEAP;
  ui->logo_colour = DP_LOGO_COLOUR_DEEP;
}

void dp_downloads_ui_free(dp_downloads_ui *ui) {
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

void dp_downloads_ui_set_viewport(dp_downloads_ui *ui, int w, int h) {
  if (!ui) return;
  if (w < 320) w = 320;
  if (h < 240) h = 240;
  ui->vp_w = w;
  ui->vp_h = h;
}

int dp_downloads_ui_scroll_pixels(dp_downloads_ui *ui, const dp_download_list *list, int dy) {
  if (!ui || !list || dy == 0) return 0;
  dl_layout lay;
  compute_layout(ui, list, &lay);
  clamp_state(ui, list, &lay);
  if (lay.max_scroll <= 0) return 0;
  int next = ui->scroll + dy;
  if (next < 0) next = 0;
  if (next > lay.max_scroll) next = lay.max_scroll;
  if (next == ui->scroll) return 0;
  set_scroll_target(ui, next, 1);
  return 1;
}

int dp_downloads_ui_scroll_wheel(dp_downloads_ui *ui, const dp_download_list *list, int wheel_y) {
  if (!ui || !list || wheel_y == 0) return 0;
  dl_layout lay;
  compute_layout(ui, list, &lay);
  clamp_state(ui, list, &lay);
  if (lay.max_scroll <= 0) return 0;
  int dy = wheel_y < 0 ? WHEEL_STEP : -WHEEL_STEP;
  int next = ui->scroll + dy;
  if (next < 0) next = 0;
  if (next > lay.max_scroll) next = lay.max_scroll;
  if (next == ui->scroll) return 0;
  set_scroll_target(ui, next, 0);
  return 1;
}

void dp_downloads_ui_set_theme(dp_downloads_ui *ui, dp_theme_pref pref, dp_theme_mode mode) {
  if (!ui) return;
  ui->theme_pref = pref;
  ui->theme_mode = mode;
}

void dp_downloads_ui_set_input_mode(dp_downloads_ui *ui, dp_ui_input_mode mode) {
  if (!ui) return;
  ui->input_mode = mode;
}

void dp_downloads_ui_set_bar(
  dp_downloads_ui *ui,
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

void dp_downloads_ui_set_note(dp_downloads_ui *ui, const char *note, int is_error) {
  if (!ui) return;
  snprintf(ui->note, sizeof ui->note, "%s", note ? note : "");
  ui->note_is_error = is_error ? 1 : 0;
}

void dp_downloads_ui_set_loading(dp_downloads_ui *ui, int loading) {
  if (!ui) return;
  ui->loading = loading ? 1 : 0;
}

void dp_downloads_ui_set_busy(dp_downloads_ui *ui, int busy, const char *label) {
  if (!ui) return;
  ui->busy = busy ? 1 : 0;
  if (ui->busy) {
    strip_trailing_dots((label && label[0]) ? label : "", ui->busy_label, sizeof ui->busy_label);
    ui->failed_id[0] = '\0';
    ui->failed_reason[0] = '\0';
  } else {
    ui->busy_label[0] = '\0';
    ui->progress_pct = -1;
    ui->progress_done = 0u;
    ui->progress_total = 0u;
    ui->progress_bps = 0u;
    ui->progress_phase[0] = '\0';
  }
}

void dp_downloads_ui_set_progress(
  dp_downloads_ui *ui,
  int pct,
  uint64_t done,
  uint64_t total,
  uint64_t bps,
  const char *phase
) {
  if (!ui) return;
  if (pct < -1) pct = -1;
  if (pct > 100) pct = 100;
  ui->progress_pct = pct;
  ui->progress_done = done;
  ui->progress_total = total;
  ui->progress_bps = bps;
  strip_trailing_dots(phase ? phase : "", ui->progress_phase, sizeof ui->progress_phase);
}

void dp_downloads_ui_set_failed(dp_downloads_ui *ui, const char *failed_id, const char *reason) {
  if (!ui) return;
  snprintf(ui->failed_id, sizeof ui->failed_id, "%s", failed_id ? failed_id : "");
  snprintf(ui->failed_reason, sizeof ui->failed_reason, "%s", reason ? reason : "");
}

void dp_downloads_ui_set_active_source(dp_downloads_ui *ui, const char *raw_source) {
  if (!ui) return;
  snprintf(ui->active_source, sizeof ui->active_source, "%s", raw_source ? raw_source : "");
}

void dp_downloads_ui_set_restart_ready(dp_downloads_ui *ui, int ready) {
  if (!ui) return;
  ui->restart_ready = ready ? 1 : 0;
}

int dp_downloads_ui_is_animating(const dp_downloads_ui *ui) {
  if (!ui) return 0;
  if (ui->view_anim.phase == 1 || ui->view_anim.phase == 2) return 1;
  if (ui->animate_scroll && ui->view_anim.motion != DP_MOTION_CALM &&
      abs_d(ui->scroll_vis - (double)ui->scroll) > 0.5) {
    return 1;
  }
  if ((ui->loading || ui->busy) && ui->view_anim.motion != DP_MOTION_CALM) return 1;
  if (ui->source_editing && ui->view_anim.motion != DP_MOTION_CALM) return 1;
  return 0;
}

void dp_downloads_ui_set_drag_hover(dp_downloads_ui *ui, int hover) {
  if (!ui) return;
  ui->drag_hover = hover ? 1 : 0;
}

void dp_downloads_ui_set_keyed(dp_downloads_ui *ui, int keyed) {
  if (!ui) return;
  ui->keyed = keyed ? 1 : 0;
}

int dp_downloads_ui_take_sound(dp_downloads_ui *ui) {
  if (!ui) return -1;
  int snd = ui->last_sound;
  ui->last_sound = -1;
  return snd;
}

void dp_downloads_ui_set_mouse_down(dp_downloads_ui *ui, int mouse_down) {
  if (!ui) return;
  ui->mouse_down = mouse_down ? 1 : 0;
}

void dp_downloads_ui_set_sources(dp_downloads_ui *ui, const char *sources_spec, int using_defaults) {
  if (!ui) return;
  ui->source_count = 0;
  ui->sources_are_default = using_defaults ? 1 : 0;
  const char *spec = (sources_spec && sources_spec[0]) ? sources_spec : DP_DOWNLOADS_DEFAULT_SOURCES;
  for (const char *p = spec; *p && ui->source_count < (int)DP_DOWNLOADS_MAX_SOURCES;) {
    const char *nl = strchr(p, '\n');
    size_t len = nl ? (size_t)(nl - p) : strlen(p);
    if (len > 0u) {
      size_t cp = len < sizeof ui->sources[0] - 1u ? len : sizeof ui->sources[0] - 1u;
      memcpy(ui->sources[ui->source_count], p, cp);
      ui->sources[ui->source_count][cp] = '\0';
      ui->source_count++;
    }
    p = nl ? nl + 1 : p + len;
  }
}

static size_t valid_utf8_seq_len(const unsigned char *s) {
  unsigned char b0 = s[0];
  if (b0 >= 0x20u && b0 <= 0x7Eu) return 1u;
  if (b0 >= 0xC2u && b0 <= 0xDFu) {
    unsigned char b1 = s[1];
    if ((b1 & 0xC0u) == 0x80u) return 2u;
    return 0u;
  }
  if (b0 >= 0xE0u && b0 <= 0xEFu) {
    unsigned char b1 = s[1];
    if (!b1) return 0u;
    unsigned char b2 = s[2];
    if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u) return 0u;
    if (b0 == 0xE0u && b1 < 0xA0u) return 0u; /* overlong */
    if (b0 == 0xEDu && b1 >= 0xA0u) return 0u; /* UTF-16 surrogate */
    return 3u;
  }
  if (b0 >= 0xF0u && b0 <= 0xF4u) {
    unsigned char b1 = s[1];
    if (!b1) return 0u;
    unsigned char b2 = s[2];
    if (!b2) return 0u;
    unsigned char b3 = s[3];
    if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u || (b3 & 0xC0u) != 0x80u) return 0u;
    if (b0 == 0xF0u && b1 < 0x90u) return 0u; /* overlong */
    if (b0 == 0xF4u && b1 > 0x8Fu) return 0u; /* > U+10FFFF */
    return 4u;
  }
  return 0u;
}

void dp_downloads_ui_text_input(dp_downloads_ui *ui, const char *utf8, int backspace) {
  if (!ui || !ui->source_editing) return;
  size_t len = strlen(ui->source_input);
  if (backspace && len > 0u) {
    size_t i = len - 1u;
    while (i > 0u && ((unsigned char)ui->source_input[i] & 0xC0u) == 0x80u) i--;
    ui->source_input[i] = '\0';
    len = i;
  }
  if (utf8) {
    const unsigned char *p = (const unsigned char *)utf8;
    while (*p) {
      size_t seq = valid_utf8_seq_len(p);
      if (seq > 0u) {
        if (len + seq >= sizeof ui->source_input) break;
        memcpy(ui->source_input + len, p, seq);
        len += seq;
        p += seq;
      } else {
        p++;
      }
    }
    ui->source_input[len] = '\0';
  }
}

void dp_downloads_ui_clear_source_input(dp_downloads_ui *ui) {
  if (!ui) return;
  ui->source_input[0] = '\0';
  ui->source_editing = 0;
}

void dp_downloads_ui_begin_open(
  dp_downloads_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
) {
  if (!ui) return;
  ui->animate_scroll = (motion != DP_MOTION_CALM) ? 1 : 0;
  dp_ui_view_anim_begin_open(&ui->view_anim, underlay, w, h, motion);
}

void dp_downloads_ui_begin_close(dp_downloads_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  dp_ui_view_anim_begin_close(&ui->view_anim, motion);
}

void dp_downloads_ui_tick(dp_downloads_ui *ui, uint32_t dt_ms) {
  if (!ui) return;
  ui->anim_ms += dt_ms;
  dp_ui_view_anim_tick(&ui->view_anim, dt_ms);
  sync_scroll_external(ui);
  step_smooth_scroll(&ui->scroll_vis, ui->scroll, dt_ms, !ui->animate_scroll || ui->view_anim.motion == DP_MOTION_CALM);
}

int dp_downloads_ui_close_done(const dp_downloads_ui *ui) {
  return ui ? dp_ui_view_anim_close_done(&ui->view_anim) : 1;
}

static void src_row_buttons(
  const dp_downloads_ui *ui,
  const dl_layout *lay,
  int ry,
  int *up_x, int *up_w,
  int *dn_x, int *dn_w,
  int *rm_x, int *rm_w,
  int *btn_y, int *btn_h
) {
  (void)ui;
  int bh = (lay->w <= DP_TOK_BP_PHONE_W) ? DP_TOK_TOUCH_BTN_MIN_H : 28;
  int by = ry + (lay->row_h - bh) / 2;
  int rw = dp_font_measure(DP_FONT_12_5, "Del") + 16;
  int dw = dp_font_measure(DP_FONT_12_5, "Dn") + 16;
  int uw = dp_font_measure(DP_FONT_12_5, "Up") + 16;
  int rx = lay->list_x + lay->list_w - 14 - rw;
  int dx = rx - 6 - dw;
  int ux = dx - 6 - uw;
  *up_x = ux; *up_w = uw;
  *dn_x = dx; *dn_w = dw;
  *rm_x = rx; *rm_w = rw;
  *btn_y = by; *btn_h = bh;
}

static void draw_small_btn(
  uint32_t *band, int W, int BH,
  int x, int y, int w, int h,
  const char *label,
  dp_font_style font,
  int enabled, int hovered, int focused, int mouse_down,
  uint32_t active_bg, uint32_t active_fg,
  int tight_focus,
  const dp_theme_palette *pal
) {
  int dy = (enabled && hovered && mouse_down) ? 2 : 0;
  uint32_t bg = !enabled ? pal->hollow : (active_bg ? active_bg : (hovered ? pal->hover : pal->paper));
  uint32_t br = !enabled ? pal->line : (hovered ? pal->blue : pal->line);
  uint32_t fg = !enabled ? pal->dim : (active_fg ? active_fg : pal->ink);
  draw_outer_notched(band, W, BH, x, y + dy, w, h, bg, br);
  if (focused) {
    dp_ui_draw_outline(band, W, BH, x, y + dy, w, h,
                       tight_focus ? DP_TOK_FOCUS_OFFSET_TIGHT : DP_TOK_FOCUS_OFFSET,
                       DP_TOK_FOCUS_THICK, pal->focus);
  }
  int lw = dp_font_measure(font, label);
  dp_font_draw(band, W, BH, x + (w - lw) / 2, text_y(y + dy, h, font), font, fg, label);
}

static void draw_header_action_btn(
  uint32_t *band, int W, int BH,
  int x, int y, int w, int h,
  const char *label,
  int use_hint_id,
  dp_ui_hint_id hint_id,
  const char *keycap_lbl,
  dp_ui_input_mode imode,
  int enabled, int hovered, int focused, int mouse_down,
  const dp_theme_palette *pal
) {
  int dy = (enabled && hovered && mouse_down) ? 2 : 0;
  uint32_t bg = !enabled ? pal->hollow : (hovered ? pal->hover : pal->paper);
  uint32_t br = !enabled ? pal->line : (hovered ? pal->blue : pal->line);
  uint32_t fg = !enabled ? pal->dim : pal->ink;
  draw_outer_notched(band, W, BH, x, y + dy, w, h, bg, br);
  if (focused) {
    dp_ui_draw_outline(band, W, BH, x, y + dy, w, h, DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
  }
  int hint_w = 0;
  if (use_hint_id) {
    hint_w = dp_ui_hint_width(hint_id, imode);
  } else if (keycap_lbl && imode == DP_UI_INPUT_KEYS) {
    hint_w = dp_ui_key_width(keycap_lbl);
  }
  int tw = dp_font_measure(DP_FONT_13_5, label);
  int content_w = (hint_w > 0 ? (hint_w + 8) : 0) + tw;
  int cx = x + (w - content_w) / 2;
  if (hint_w > 0) {
    if (use_hint_id) {
      (void)dp_ui_draw_hint(band, W, BH, cx, y + dy, h, hint_id, imode, pal, 0);
    } else {
      (void)dp_ui_draw_keycap(band, W, BH, cx, y + dy + (h - 22) / 2, keycap_lbl, pal, 0);
    }
    cx += hint_w + 8;
  }
  dp_font_draw(band, W, BH, cx, text_y(y + dy, h, DP_FONT_13_5), DP_FONT_13_5, fg, label);
}

static void open_sources_view(dp_downloads_ui *ui) {
  ui->saved_selected = ui->selected;
  ui->saved_scroll = ui->scroll;
  ui->view_mode = DP_DOWNLOADS_VIEW_SOURCES;
  ui->source_selected = -2;
  ui->source_subbtn = 0;
  ui->source_editing = 0;
  set_scroll_target(ui, 0, 1);
  sync_legacy_focus_flags(ui, 0);
  emit_sound(ui, DP_UI_SND_OPEN);
}

static void close_sources_view(dp_downloads_ui *ui, int cnt) {
  ui->source_editing = 0;
  ui->view_mode = DP_DOWNLOADS_VIEW_GAMES;
  ui->selected = ui->saved_selected;
  if (cnt > 0) {
    if (ui->selected < 0) ui->selected = 0;
    if (ui->selected >= cnt) ui->selected = cnt - 1;
  } else {
    ui->selected = 0;
  }
  ui->focus_zone = DL_FOC_ROW;
  set_scroll_target(ui, ui->saved_scroll, 1);
  sync_legacy_focus_flags(ui, cnt);
  emit_sound(ui, DP_UI_SND_CLOSE);
}

static dp_downloads_action step_sources_input(
  dp_downloads_ui *ui,
  const dp_download_list *list,
  const dl_layout *lay,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  int *out_index
) {
  int games_cnt = dl_row_count(list);
  if (!ui->source_editing) {
    if (ui_keys & DP_UI_THEME) return DP_DOWNLOADS_ACT_THEME;
    if (ui_keys & DP_UI_SOUND) return DP_DOWNLOADS_ACT_SOUND;
  }
  if (ui_keys & DP_UI_BACK) {
    if (ui->source_editing) {
      ui->source_editing = 0;
      emit_sound(ui, DP_UI_SND_CLOSE);
      return DP_DOWNLOADS_ACT_NONE;
    }
    close_sources_view(ui, games_cnt);
    return DP_DOWNLOADS_ACT_CLOSE_SOURCES;
  }

  int draw_scroll = current_draw_scroll(ui, lay->max_scroll);
  int in_band = (mouse_x >= 0 && mouse_y >= lay->band_y && mouse_y < lay->band_y + lay->band_h);
  int py = in_band ? (mouse_y - lay->band_y + draw_scroll) : -100000;

  if (mouse_clicked && mouse_x >= 0 && mouse_y >= 0) {
    if (point_in_box(mouse_x, mouse_y, lay->status.x, lay->status.y, lay->status.w, lay->status.h)) {
      return DP_DOWNLOADS_ACT_SOUND;
    }
    if (point_in_box(mouse_x, mouse_y, lay->back_x, lay->corner_y, lay->back_w, lay->corner_h)) {
      close_sources_view(ui, games_cnt);
      return DP_DOWNLOADS_ACT_CLOSE_SOURCES;
    }
    if (in_band && !ui->sources_are_default &&
        point_in_box(mouse_x, py, lay->reset_x, lay->reset_y, lay->reset_w, lay->reset_h)) {
      ui->source_editing = 0;
      ui->source_selected = -3;
      sync_legacy_focus_flags(ui, games_cnt);
      return DP_DOWNLOADS_ACT_SOURCE_RESET;
    }
    if (in_band && point_in_box(mouse_x, py, lay->in_x, lay->in_y, lay->in_w, lay->in_h)) {
      ui->source_selected = -2;
      ui->source_subbtn = 0;
      ui->source_editing = 1;
      sync_legacy_focus_flags(ui, games_cnt);
      return DP_DOWNLOADS_ACT_NONE;
    }
    ui->source_editing = 0;
    if (in_band && point_in_box(mouse_x, py, lay->add_bx, lay->add_by, lay->add_bw, lay->add_bh)) {
      ui->source_selected = -2;
      ui->source_subbtn = 1;
      sync_legacy_focus_flags(ui, games_cnt);
      return DP_DOWNLOADS_ACT_SOURCE_ADD;
    }
    if (in_band && point_in_box(mouse_x, py, lay->fld_bx, lay->fld_by, lay->fld_bw, lay->fld_bh)) {
      ui->source_selected = -2;
      ui->source_subbtn = 2;
      sync_legacy_focus_flags(ui, games_cnt);
      return DP_DOWNLOADS_ACT_SOURCE_BROWSE_FOLDER;
    }
    if (in_band) {
      for (int row = 0; row < ui->source_count; row++) {
        int ry = lay->list_y + row * (lay->row_h + 2);
        if (!point_in_box(mouse_x, py, lay->list_x, ry, lay->list_w, lay->row_h)) continue;
        ui->source_selected = row;
        sync_legacy_focus_flags(ui, games_cnt);
        int ux, uw, dx, dw, rx, rw, by, bh;
        src_row_buttons(ui, lay, ry, &ux, &uw, &dx, &dw, &rx, &rw, &by, &bh);
        if (point_in_box(mouse_x, py, ux, by, uw, bh)) {
          ui->source_subbtn = 0;
          if (row > 0) {
            if (out_index) *out_index = row;
            return DP_DOWNLOADS_ACT_SOURCE_MOVE_UP;
          }
          emit_sound(ui, DP_UI_SND_EDGE);
          return DP_DOWNLOADS_ACT_NONE;
        }
        if (point_in_box(mouse_x, py, dx, by, dw, bh)) {
          ui->source_subbtn = 1;
          if (row + 1 < ui->source_count) {
            if (out_index) *out_index = row;
            return DP_DOWNLOADS_ACT_SOURCE_MOVE_DOWN;
          }
          emit_sound(ui, DP_UI_SND_EDGE);
          return DP_DOWNLOADS_ACT_NONE;
        }
        if (point_in_box(mouse_x, py, rx, by, rw, bh)) {
          ui->source_subbtn = 2;
          if (out_index) *out_index = row;
          return DP_DOWNLOADS_ACT_SOURCE_REMOVE;
        }
        return DP_DOWNLOADS_ACT_NONE;
      }
    }
  }

  if (ui->source_editing) {
    if (ui_keys & DP_UI_ACTIVATE) {
      ui->source_editing = 0;
      if (ui->source_input[0]) return DP_DOWNLOADS_ACT_SOURCE_ADD;
      emit_sound(ui, DP_UI_SND_EMPTY);
      return DP_DOWNLOADS_ACT_NONE;
    }
    if (ui_keys & (DP_UI_UP | DP_UI_DOWN)) {
      ui->source_editing = 0;
    } else {
      return DP_DOWNLOADS_ACT_NONE;
    }
  }

  int min_sel = ui->sources_are_default ? -2 : -3;
  int max_sel = ui->source_count; /* Back corner */
  if (ui_keys & DP_UI_UP) {
    int prev = ui->source_selected;
    if (ui->source_selected <= min_sel) ui->source_selected = max_sel;
    else if (ui->source_selected == 0) ui->source_selected = -2;
    else ui->source_selected--;
    emit_sound(ui, ui->source_selected != prev ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
    sync_legacy_focus_flags(ui, games_cnt);
    show_selected(ui, lay);
  } else if (ui_keys & DP_UI_DOWN) {
    int prev = ui->source_selected;
    if (ui->source_selected >= max_sel) ui->source_selected = min_sel;
    else if (ui->source_selected == -2) ui->source_selected = (ui->source_count > 0) ? 0 : max_sel;
    else ui->source_selected++;
    emit_sound(ui, ui->source_selected != prev ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
    sync_legacy_focus_flags(ui, games_cnt);
    show_selected(ui, lay);
  } else if (ui_keys & DP_UI_LEFT) {
    if (ui->source_selected == -2 || (ui->source_selected >= 0 && ui->source_selected < ui->source_count)) {
      ui->source_subbtn = (ui->source_subbtn + 2) % 3;
      emit_sound(ui, DP_UI_SND_MOVE);
    } else {
      emit_sound(ui, DP_UI_SND_EDGE);
    }
  } else if (ui_keys & DP_UI_RIGHT) {
    if (ui->source_selected == -2 || (ui->source_selected >= 0 && ui->source_selected < ui->source_count)) {
      ui->source_subbtn = (ui->source_subbtn + 1) % 3;
      emit_sound(ui, DP_UI_SND_MOVE);
    } else {
      emit_sound(ui, DP_UI_SND_EDGE);
    }
  } else if (ui_keys & DP_UI_HOME) {
    int prev = ui->source_selected;
    ui->source_selected = min_sel;
    set_scroll_target(ui, 0, 0);
    sync_legacy_focus_flags(ui, games_cnt);
    emit_sound(ui, ui->source_selected != prev ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
  } else if (ui_keys & DP_UI_END) {
    int prev = ui->source_selected;
    ui->source_selected = max_sel;
    sync_legacy_focus_flags(ui, games_cnt);
    show_selected(ui, lay);
    emit_sound(ui, ui->source_selected != prev ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
  } else if (ui_keys & (DP_UI_ACTIVATE | DP_UI_PLAY)) {
    if (ui->source_selected == ui->source_count) {
      close_sources_view(ui, games_cnt);
      return DP_DOWNLOADS_ACT_CLOSE_SOURCES;
    }
    if (ui->source_selected == -3 && !ui->sources_are_default) {
      return DP_DOWNLOADS_ACT_SOURCE_RESET;
    }
    if (ui->source_selected == -2) {
      if (ui->source_subbtn == 0) {
        ui->source_editing = 1;
        return DP_DOWNLOADS_ACT_NONE;
      }
      if (ui->source_subbtn == 1) return DP_DOWNLOADS_ACT_SOURCE_ADD;
      return DP_DOWNLOADS_ACT_SOURCE_BROWSE_FOLDER;
    }
    if (ui->source_selected >= 0 && ui->source_selected < ui->source_count) {
      if (ui->source_subbtn == 0) {
        if (ui->source_selected > 0) {
          if (out_index) *out_index = ui->source_selected;
          return DP_DOWNLOADS_ACT_SOURCE_MOVE_UP;
        }
        emit_sound(ui, DP_UI_SND_EDGE);
        return DP_DOWNLOADS_ACT_NONE;
      }
      if (ui->source_subbtn == 1) {
        if (ui->source_selected + 1 < ui->source_count) {
          if (out_index) *out_index = ui->source_selected;
          return DP_DOWNLOADS_ACT_SOURCE_MOVE_DOWN;
        }
        emit_sound(ui, DP_UI_SND_EDGE);
        return DP_DOWNLOADS_ACT_NONE;
      }
      if (ui->source_subbtn == 2) {
        if (out_index) *out_index = ui->source_selected;
        return DP_DOWNLOADS_ACT_SOURCE_REMOVE;
      }
    }
  }
  return DP_DOWNLOADS_ACT_NONE;
}

dp_downloads_action dp_downloads_ui_step_input(
  dp_downloads_ui *ui,
  const dp_download_list *list,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  int *out_index
) {
  if (out_index) *out_index = -1;
  if (!ui) return DP_DOWNLOADS_ACT_NONE;
  if (ui->view_anim.phase == 2 || ui->view_anim.phase == 3) return DP_DOWNLOADS_ACT_NONE;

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

  dl_layout lay;
  compute_layout(ui, list, &lay);
  clamp_state(ui, list, &lay);

  if (ui->view_mode == DP_DOWNLOADS_VIEW_SOURCES) {
    return step_sources_input(ui, list, &lay, ui_keys, mouse_x, mouse_y, mouse_clicked, out_index);
  }

  if (ui_keys & DP_UI_THEME) return DP_DOWNLOADS_ACT_THEME;
  if (ui_keys & DP_UI_SOUND) return DP_DOWNLOADS_ACT_SOUND;
  if (ui_keys & DP_UI_BACK) return DP_DOWNLOADS_ACT_BACK;
  if (ui_keys & DP_UI_SETTINGS) {
    if (ui->busy) {
      emit_sound(ui, DP_UI_SND_EMPTY);
      return DP_DOWNLOADS_ACT_NONE;
    }
    open_sources_view(ui);
    return DP_DOWNLOADS_ACT_OPEN_SOURCES;
  }
  if (ui_keys & DP_UI_REPORT) {
    if (ui->loading || ui->busy) {
      emit_sound(ui, DP_UI_SND_EMPTY);
      return DP_DOWNLOADS_ACT_NONE;
    }
    return DP_DOWNLOADS_ACT_REFRESH;
  }

  int draw_scroll = current_draw_scroll(ui, lay.max_scroll);
  int in_band = (mouse_valid && mouse_y >= lay.band_y && mouse_y < lay.band_y + lay.band_h);
  int py = in_band ? (mouse_y - lay.band_y + draw_scroll) : -100000;
  int has_launcher = dl_has_launcher(list);
  int cnt = dl_row_count(list);

  if (mouse_clicked && mouse_valid) {
    if (point_in_box(mouse_x, mouse_y, lay.status.x, lay.status.y, lay.status.w, lay.status.h)) {
      return DP_DOWNLOADS_ACT_SOUND;
    }
    if (point_in_box(mouse_x, mouse_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h)) {
      ui->focus_zone = DL_FOC_BACK;
      sync_legacy_focus_flags(ui, cnt);
      return DP_DOWNLOADS_ACT_BACK;
    }
    if (ui->busy && in_band &&
        point_in_box(mouse_x, py, lay.cancel_x, lay.cancel_y, lay.cancel_w, lay.cancel_h)) {
      ui->focus_zone = DL_FOC_CANCEL;
      sync_legacy_focus_flags(ui, cnt);
      emit_sound(ui, DP_UI_SND_CLOSE);
      return DP_DOWNLOADS_ACT_CANCEL;
    }
    if (in_band && point_in_box(mouse_x, py, lay.src_x, lay.src_y, lay.src_w, lay.src_h)) {
      ui->focus_zone = DL_FOC_SOURCES;
      sync_legacy_focus_flags(ui, cnt);
      if (ui->busy) {
        emit_sound(ui, DP_UI_SND_EMPTY);
        return DP_DOWNLOADS_ACT_NONE;
      }
      open_sources_view(ui);
      return DP_DOWNLOADS_ACT_OPEN_SOURCES;
    }
    if (in_band && point_in_box(mouse_x, py, lay.ref_x, lay.ref_y, lay.ref_w, lay.ref_h)) {
      ui->focus_zone = DL_FOC_REFRESH;
      sync_legacy_focus_flags(ui, cnt);
      if (ui->loading || ui->busy) {
        emit_sound(ui, DP_UI_SND_EMPTY);
        return DP_DOWNLOADS_ACT_NONE;
      }
      return DP_DOWNLOADS_ACT_REFRESH;
    }
    if (in_band) {
      for (int row = 0; row < cnt; row++) {
        if (point_in_box(mouse_x, py, lay.list_x, lay.rows_y[row], lay.list_w, lay.rows_h[row])) {
          ui->focus_zone = DL_FOC_ROW;
          ui->selected = row;
          sync_legacy_focus_flags(ui, cnt);
          if (ui->busy) {
            emit_sound(ui, DP_UI_SND_EMPTY);
            return DP_DOWNLOADS_ACT_NONE;
          }
          if (has_launcher && row == 0) {
            return ui->restart_ready ? DP_DOWNLOADS_ACT_RELAUNCH : DP_DOWNLOADS_ACT_UPDATE_LAUNCHER;
          }
          if (out_index) *out_index = row - has_launcher;
          return DP_DOWNLOADS_ACT_INSTALL;
        }
      }
    }
  }

  int ez = effective_games_zone(ui, cnt);
  if (ui_keys & DP_UI_UP) {
    if (ez == DL_FOC_SOURCES || ez == DL_FOC_REFRESH) {
      ui->focus_zone = DL_FOC_BACK;
    } else if (ez == DL_FOC_CANCEL) {
      ui->focus_zone = DL_FOC_SOURCES;
    } else if (ez == DL_FOC_BACK) {
      if (cnt > 0) {
        ui->focus_zone = DL_FOC_ROW;
        ui->selected = cnt - 1;
      } else if (ui->busy) {
        ui->focus_zone = DL_FOC_CANCEL;
      } else {
        ui->focus_zone = DL_FOC_REFRESH;
      }
    } else { /* DL_FOC_ROW */
      if (ui->selected > 0) {
        ui->selected--;
      } else if (ui->busy) {
        ui->focus_zone = DL_FOC_CANCEL;
      } else {
        ui->focus_zone = DL_FOC_SOURCES;
      }
    }
    emit_sound(ui, DP_UI_SND_MOVE);
    sync_legacy_focus_flags(ui, cnt);
    show_selected(ui, &lay);
  } else if (ui_keys & DP_UI_DOWN) {
    if (ez == DL_FOC_SOURCES || ez == DL_FOC_REFRESH) {
      if (ui->busy) {
        ui->focus_zone = DL_FOC_CANCEL;
      } else if (cnt > 0) {
        ui->focus_zone = DL_FOC_ROW;
        ui->selected = 0;
      } else {
        ui->focus_zone = DL_FOC_BACK;
      }
    } else if (ez == DL_FOC_CANCEL) {
      if (cnt > 0) {
        ui->focus_zone = DL_FOC_ROW;
        ui->selected = 0;
      } else {
        ui->focus_zone = DL_FOC_BACK;
      }
    } else if (ez == DL_FOC_BACK) {
      ui->focus_zone = DL_FOC_SOURCES;
    } else { /* DL_FOC_ROW */
      if (ui->selected + 1 < cnt) {
        ui->selected++;
      } else {
        ui->focus_zone = DL_FOC_BACK;
      }
    }
    emit_sound(ui, DP_UI_SND_MOVE);
    sync_legacy_focus_flags(ui, cnt);
    show_selected(ui, &lay);
  } else if (ui_keys & DP_UI_LEFT) {
    if (ez == DL_FOC_REFRESH) {
      ui->focus_zone = DL_FOC_SOURCES;
      emit_sound(ui, DP_UI_SND_MOVE);
      sync_legacy_focus_flags(ui, cnt);
    } else {
      emit_sound(ui, DP_UI_SND_EDGE);
    }
  } else if (ui_keys & DP_UI_RIGHT) {
    if (ez == DL_FOC_SOURCES) {
      ui->focus_zone = DL_FOC_REFRESH;
      emit_sound(ui, DP_UI_SND_MOVE);
      sync_legacy_focus_flags(ui, cnt);
    } else {
      emit_sound(ui, DP_UI_SND_EDGE);
    }
  } else if (ui_keys & DP_UI_HOME) {
    int prev_z = ez, prev_s = ui->selected;
    if (cnt > 0) {
      ui->focus_zone = DL_FOC_ROW;
      ui->selected = 0;
    } else {
      ui->focus_zone = DL_FOC_SOURCES;
    }
    set_scroll_target(ui, 0, 0);
    sync_legacy_focus_flags(ui, cnt);
    emit_sound(ui, (ui->focus_zone != prev_z || ui->selected != prev_s) ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
  } else if (ui_keys & DP_UI_END) {
    int prev_z = ez, prev_s = ui->selected;
    if (cnt > 0) {
      ui->focus_zone = DL_FOC_ROW;
      ui->selected = cnt - 1;
    } else {
      ui->focus_zone = DL_FOC_BACK;
    }
    sync_legacy_focus_flags(ui, cnt);
    show_selected(ui, &lay);
    emit_sound(ui, (ui->focus_zone != prev_z || ui->selected != prev_s) ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
  } else if (ui_keys & (DP_UI_ACTIVATE | DP_UI_PLAY)) {
    if (ez == DL_FOC_BACK) return DP_DOWNLOADS_ACT_BACK;
    if (ez == DL_FOC_CANCEL && ui->busy) {
      emit_sound(ui, DP_UI_SND_CLOSE);
      return DP_DOWNLOADS_ACT_CANCEL;
    }
    if (ez == DL_FOC_SOURCES) {
      if (ui->busy) {
        emit_sound(ui, DP_UI_SND_EMPTY);
        return DP_DOWNLOADS_ACT_NONE;
      }
      open_sources_view(ui);
      return DP_DOWNLOADS_ACT_OPEN_SOURCES;
    }
    if (ez == DL_FOC_REFRESH) {
      if (ui->loading || ui->busy) {
        emit_sound(ui, DP_UI_SND_EMPTY);
        return DP_DOWNLOADS_ACT_NONE;
      }
      return DP_DOWNLOADS_ACT_REFRESH;
    }
    if (cnt > 0) {
      if (ui->busy) {
        emit_sound(ui, DP_UI_SND_EMPTY);
        return DP_DOWNLOADS_ACT_NONE;
      }
      if (has_launcher && ui->selected == 0) {
        return ui->restart_ready ? DP_DOWNLOADS_ACT_RELAUNCH : DP_DOWNLOADS_ACT_UPDATE_LAUNCHER;
      }
      if (out_index) *out_index = ui->selected - has_launcher;
      return DP_DOWNLOADS_ACT_INSTALL;
    }
  }
  return DP_DOWNLOADS_ACT_NONE;
}

static void dl_chip_style(
  dp_dl_state state,
  int is_launcher,
  int active_hover,
  const dp_theme_palette *pal,
  const char **out_label,
  uint32_t *out_bg,
  uint32_t *out_fg
) {
  *out_label = chip_label(state, is_launcher, active_hover);
  if (state == DP_DL_STATE_INSTALLED) {
    *out_bg = (!is_launcher && active_hover) ? pal->blue : pal->ok;
    *out_fg = pal->on_act;
  } else if (state == DP_DL_STATE_UPDATE) {
    *out_bg = pal->warn;
    *out_fg = pal->on_act;
  } else {
    *out_bg = pal->sky;
    *out_fg = DP_TOK_ON_SKY;
  }
}

static int row_is_failed(const dp_downloads_ui *ui, const dp_download_list *list, int row) {
  if (!ui || !ui->failed_id[0] || ui->busy || !list) return 0;
  if (dl_has_launcher(list) && row == 0) {
    return list->launcher.state != DP_DL_STATE_INSTALLED && strcmp(ui->failed_id, "launcher") == 0;
  }
  int idx = row - dl_has_launcher(list);
  if (idx < 0 || (uint32_t)idx >= list->count) return 0;
  return list->items[idx].state != DP_DL_STATE_INSTALLED && strcmp(ui->failed_id, list->items[idx].game_id) == 0;
}

static int source_is_active(const dp_downloads_ui *ui, const dp_download_list *list, const char *src) {
  if (!src || !src[0]) return 0;
  if (ui && ui->active_source[0] && strcmp(src, ui->active_source) == 0) return 1;
  if (!list || !list->source_url[0]) return 0;
  if (strcmp(src, list->source_url) == 0) return 1;
  if (dp_profile_source_is_radicle(src)) {
    char seed[256], rid[128], ref[128], sub[256];
    if (dp_profile_parse_radicle_source(src, seed, sizeof seed, rid, sizeof rid, ref, sizeof ref, sub, sizeof sub) &&
        rid[0]) {
      if (seed[0] && strncmp(list->source_url, seed, strlen(seed)) != 0) return 0;
      char needle[144];
      snprintf(needle, sizeof needle, "/raw/%s/", rid);
      if (strstr(list->source_url, needle) != NULL) return 1;
    }
  }
  return 0;
}

static const char *source_kind_label(const char *src) {
  if (!src || !src[0]) return "Source";
  if (dp_profile_source_is_radicle(src)) return "Radicle repository";
  if (dp_profile_source_is_web(src)) return "Web address";
  return "Local folder";
}

static const char *advance_utf8_cp(const char *s) {
  if (!s || !*s) return s;
  s++;
  while (*s && ((unsigned char)*s & 0xC0u) == 0x80u) s++;
  return s;
}

static void render_sources_band(
  const dp_downloads_ui *ui,
  const dp_download_list *list,
  const dl_layout *lay,
  uint32_t *band, int W, int BH,
  int oy, int hx, int hy,
  const dp_theme_palette *pal
) {
  dp_font_draw(band, W, BH, lay->x0, text_y(lay->title_y + oy, TITLE_LINE, DP_FONT_24),
               DP_FONT_24, pal->ink, "Release sources");
  const char *sub = ui->sources_are_default
    ? "Built-in order (newest signed list wins)"
    : "Custom order (newest signed list wins)";
  dp_font_draw_clipped(band, W, BH, lay->x0, text_y(lay->sub_y + oy, SUB_LINE, DP_FONT_13_5),
                       lay->cw, DP_FONT_13_5, pal->dim, sub);

  if (!ui->sources_are_default) {
    int rst_hov = point_in_box(hx, hy, lay->reset_x, lay->reset_y, lay->reset_w, lay->reset_h);
    int rst_foc = ui->keyed && ui->source_selected == -3;
    draw_small_btn(band, W, BH, lay->reset_x, lay->reset_y + oy, lay->reset_w, lay->reset_h,
                   "Reset defaults", DP_FONT_13_5, 1, rst_hov, rst_foc, ui->mouse_down, 0u, 0u, 0, pal);
  }

  dp_ui_draw_notched_box(band, W, BH, lay->list_x, lay->add_y + oy, lay->list_w, lay->add_h,
                         pal->paper, pal->line, 2);
  int in_hov = point_in_box(hx, hy, lay->in_x, lay->in_y, lay->in_w, lay->in_h);
  int in_foc = ui->keyed && ui->source_selected == -2 && ui->source_subbtn == 0;
  uint32_t in_br = ui->source_editing ? pal->blue : (in_hov ? pal->sky : pal->line);
  draw_outer_notched(band, W, BH, lay->in_x, lay->in_y + oy, lay->in_w, lay->in_h,
                     pal->hollow, in_br);
  if (ui->source_editing) {
    dp_ui_draw_outline(band, W, BH, lay->in_x, lay->in_y + oy, lay->in_w, lay->in_h,
                       DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->focus);
  } else if (in_foc) {
    dp_ui_draw_outline(band, W, BH, lay->in_x, lay->in_y + oy, lay->in_w, lay->in_h,
                       DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
  }

  int caret_on = ui->source_editing &&
                 (ui->view_anim.motion == DP_MOTION_CALM || ((ui->anim_ms / 500u) % 2u == 0u));
  int max_in_w = lay->in_w - 20;
  int caret_w = ui->source_editing ? dp_font_measure(DP_FONT_13_5, "|") : 0;
  int text_max_w = max_in_w - caret_w;
  if (text_max_w < 24) text_max_w = 24;

  if (ui->source_input[0]) {
    const char *shown = ui->source_input;
    while (dp_font_measure(DP_FONT_13_5, shown) > text_max_w) {
      const char *nxt = advance_utf8_cp(shown);
      if (!*nxt) break;
      shown = nxt;
    }
    int ty_in = text_y(lay->in_y + oy, lay->in_h, DP_FONT_13_5);
    dp_font_draw_clipped(band, W, BH, lay->in_x + 10, ty_in, text_max_w, DP_FONT_13_5, pal->ink, shown);
    if (caret_on) {
      int tw = dp_font_measure(DP_FONT_13_5, shown);
      if (tw > text_max_w) tw = text_max_w;
      dp_font_draw(band, W, BH, lay->in_x + 10 + tw, ty_in, DP_FONT_13_5, pal->blue, "|");
    }
  } else if (ui->source_editing) {
    if (caret_on) {
      dp_font_draw(band, W, BH, lay->in_x + 10, text_y(lay->in_y + oy, lay->in_h, DP_FONT_13_5),
                   DP_FONT_13_5, pal->blue, "|");
    }
  } else {
    dp_font_draw_clipped(band, W, BH, lay->in_x + 10, text_y(lay->in_y + oy, lay->in_h, DP_FONT_13_5),
                         max_in_w, DP_FONT_13_5, pal->dim, "https://..., rad:..., or /path/to/folder");
  }

  int add_hov = point_in_box(hx, hy, lay->add_bx, lay->add_by, lay->add_bw, lay->add_bh);
  int add_foc = ui->keyed && ui->source_selected == -2 && ui->source_subbtn == 1;
  uint32_t add_bg = ui->source_input[0] ? pal->sky : 0u;
  uint32_t add_fg = ui->source_input[0] ? DP_TOK_ON_SKY : 0u;
  draw_small_btn(band, W, BH, lay->add_bx, lay->add_by + oy, lay->add_bw, lay->add_bh,
                 "Add", DP_FONT_13_5, 1, add_hov, add_foc, ui->mouse_down, add_bg, add_fg, 1, pal);

  int fld_hov = point_in_box(hx, hy, lay->fld_bx, lay->fld_by, lay->fld_bw, lay->fld_bh);
  int fld_foc = ui->keyed && ui->source_selected == -2 && ui->source_subbtn == 2;
  draw_small_btn(band, W, BH, lay->fld_bx, lay->fld_by + oy, lay->fld_bw, lay->fld_bh,
                 "Folder", DP_FONT_13_5, 1, fld_hov, fld_foc, ui->mouse_down, 0u, 0u, 1, pal);

  int hy_hint = lay->hint_y + oy;
  if (ui->input_mode == DP_UI_INPUT_PAD) {
    if (ui->source_editing) {
      int cx = lay->in_x;
      int w1 = dp_ui_draw_hint(band, W, BH, cx, hy_hint, 20, DP_HINT_ACTIVATE, DP_UI_INPUT_PAD, pal, 0);
      cx += w1 + 6;
      dp_font_draw(band, W, BH, cx, text_y(hy_hint, 20, DP_FONT_12_5), DP_FONT_12_5, pal->dim, "Add");
      cx += dp_font_measure(DP_FONT_12_5, "Add") + 14;
      int w2 = dp_ui_draw_hint(band, W, BH, cx, hy_hint, 20, DP_HINT_BACK, DP_UI_INPUT_PAD, pal, 0);
      cx += w2 + 6;
      dp_font_draw(band, W, BH, cx, text_y(hy_hint, 20, DP_FONT_12_5), DP_FONT_12_5, pal->dim, "Cancel");
    } else {
      int cx = lay->in_x;
      int w1 = dp_ui_draw_hint(band, W, BH, cx, hy_hint, 20, DP_HINT_ACTIVATE, DP_UI_INPUT_PAD, pal, 0);
      cx += w1 + 6;
      dp_font_draw_clipped(band, W, BH, cx, text_y(hy_hint, 20, DP_FONT_12_5),
                           lay->list_x + lay->list_w - DP_TOK_ROW_PAD_X - cx, DP_FONT_12_5, pal->dim,
                           "Type or choose Folder, or drop a release folder.");
    }
  } else if (ui->input_mode == DP_UI_INPUT_TOUCH) {
    dp_font_draw_clipped(band, W, BH, lay->in_x, text_y(hy_hint, 20, DP_FONT_12_5),
                         lay->list_w - DP_TOK_ROW_PAD_X * 2, DP_FONT_12_5, pal->dim,
                         "Tap the box to type, or tap Folder to browse.");
  } else {
    const char *khint = ui->source_editing
      ? "Type a source and press Enter to add, or Esc to cancel."
      : "Press Enter to type or add, or drop a release folder onto the window.";
    dp_font_draw_clipped(band, W, BH, lay->in_x, text_y(hy_hint, 20, DP_FONT_12_5),
                         lay->list_w - DP_TOK_ROW_PAD_X * 2, DP_FONT_12_5, pal->dim, khint);
  }

  dp_ui_draw_notched_box(band, W, BH, lay->list_x, lay->list_y + oy, lay->list_w, lay->list_h,
                         pal->paper, pal->line, 2);
  if (ui->source_count == 0) {
    int ty = lay->list_y + lay->row_pad + oy;
    dp_font_draw_clipped(band, W, BH, lay->list_x + 16, text_y(ty, LABEL_LINE, DP_FONT_15),
                         lay->list_w - 32, DP_FONT_15, pal->ink, "No sources configured.");
    dp_font_draw_clipped(band, W, BH, lay->list_x + 16, text_y(ty + LABEL_LINE + DESC_GAP, DESC_LINE, DP_FONT_13_5),
                         lay->list_w - 32, DP_FONT_13_5, pal->dim, "Add a web address, Radicle link, or local folder above.");
    return;
  }

  for (int row = 0; row < ui->source_count; row++) {
    int ry = lay->list_y + row * (lay->row_h + 2);
    if (row > 0) dp_ui_fill_rect(band, W, BH, lay->list_x, ry - 2 + oy, lay->list_w, 2, pal->line);
    if (ry + lay->row_h + oy < 0 || ry + oy >= BH) continue;

    int foc = (ui->keyed && row == ui->source_selected);
    int hov = point_in_box(hx, hy, lay->list_x, ry, lay->list_w, lay->row_h);
    if (hov) {
      dp_ui_fill_rect(band, W, BH, lay->list_x, ry + oy, lay->list_w, lay->row_h, pal->hover);
    }
    if (foc) {
      dp_ui_draw_outline(band, W, BH, lay->list_x + 2, ry + oy + 2, lay->list_w - 4, lay->row_h - 4,
                         0, DP_TOK_FOCUS_THICK, pal->focus);
    }

    int ux, uw, dx, dw, rx, rw, by, bh;
    src_row_buttons(ui, lay, ry, &ux, &uw, &dx, &dw, &rx, &rw, &by, &bh);
    int max_tw = ux - (lay->list_x + 28);
    int ty = ry + lay->row_pad + oy;
    char title[540];
    snprintf(title, sizeof title, "%d. %s", row + 1, ui->sources[row]);
    dp_font_draw_clipped(band, W, BH, lay->list_x + 16, text_y(ty, LABEL_LINE, DP_FONT_15),
                         max_tw, DP_FONT_15, pal->ink, title);

    int active = source_is_active(ui, list, ui->sources[row]);
    char desc[96];
    snprintf(desc, sizeof desc, "%s%s", source_kind_label(ui->sources[row]), active ? "  \xC2\xB7  Active" : "");
    dp_font_draw_clipped(band, W, BH, lay->list_x + 16, text_y(ty + LABEL_LINE + DESC_GAP, DESC_LINE, DP_FONT_13_5),
                         max_tw, DP_FONT_13_5, active ? pal->ok : pal->dim, desc);

    draw_small_btn(band, W, BH, ux, by + oy, uw, bh, "Up", DP_FONT_12_5,
                   row > 0, point_in_box(hx, hy, ux, by, uw, bh),
                   foc && ui->source_subbtn == 0, ui->mouse_down, 0u, 0u, 1, pal);
    draw_small_btn(band, W, BH, dx, by + oy, dw, bh, "Dn", DP_FONT_12_5,
                   row + 1 < ui->source_count, point_in_box(hx, hy, dx, by, dw, bh),
                   foc && ui->source_subbtn == 1, ui->mouse_down, 0u, 0u, 1, pal);
    draw_small_btn(band, W, BH, rx, by + oy, rw, bh, "Del", DP_FONT_12_5,
                   1, point_in_box(hx, hy, rx, by, rw, bh),
                   foc && ui->source_subbtn == 2, ui->mouse_down, 0u, 0u, 1, pal);
  }
}

void dp_downloads_ui_render(
  dp_downloads_ui *ui,
  const dp_download_list *list,
  const char *target_triple,
  dp_frame *out_frame
) {
  if (!ui) return;
  int W = 0, H = 0;
  uint32_t *fb = dl_fb(ui, &W, &H);
  (void)dp_canvas_begin(fb, W, H);
  dl_layout lay;
  compute_layout(ui, list, &lay);
  clamp_state(ui, list, &lay);

  const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);
  dp_ui_draw_page_bg(fb, W, H, pal, ui->theme_mode,
                     ((ui->vp_w > 0 && ui->vp_h > 0) || dp_canvas_on(fb)) ? &ui->bg_cache : NULL);

  uint32_t *dst = dp_ui_view_anim_begin_frame(&ui->view_anim, fb, W, H);
  if (dst) {
    int draw_scroll = current_draw_scroll(ui, lay.max_scroll);
    uint32_t *band = dst + (size_t)lay.band_y * (size_t)W;
    int BH = lay.band_h;
    if (lay.band_y + BH > H) BH = H - lay.band_y;
    int fade_top = (ui->vp_w > 0 && ui->vp_h > 0 && draw_scroll > 0) ? DP_TOK_FADE_TROPHIES_TOP_PX : 0;
    int fade_bot = (ui->vp_w > 0 && ui->vp_h > 0 && ui->max_scroll > 0 && draw_scroll < ui->max_scroll)
      ? DP_TOK_FADE_TROPHIES_BOT_PX : 0;
    dp_ui_fade_capture(&ui->fade_buf, dst, W, H, lay.x0 - 4, lay.band_y, lay.cw + 8, BH, fade_top, fade_bot);

    int oy = -draw_scroll;
    int hx = ui->hover_x;
    int hy = (ui->hover_y >= lay.band_y && ui->hover_y < lay.band_y + BH)
      ? (ui->hover_y - lay.band_y - oy) : -100000;
    int cnt = dl_row_count(list);
    int ez = effective_games_zone(ui, cnt);

    if (ui->view_mode == DP_DOWNLOADS_VIEW_SOURCES) {
      render_sources_band(ui, list, &lay, band, W, BH, oy, hx, hy, pal);
    } else {
      dp_font_draw(band, W, BH, lay.x0, text_y(lay.title_y + oy, TITLE_LINE, DP_FONT_24),
                   DP_FONT_24, pal->ink, "Get Dreamports");
      if (target_triple && target_triple[0]) {
        char tbuf[128];
        if (list && list->manifest_serial > 0u) {
          snprintf(tbuf, sizeof tbuf, "Ed25519 verified (%s) \xC2\xB7 list #%llu",
                   target_triple, (unsigned long long)list->manifest_serial);
        } else {
          snprintf(tbuf, sizeof tbuf, "Ed25519 verified (%s)", target_triple);
          if (!list->items[0].size_bytes) snprintf(tbuf, sizeof tbuf, "Every one of them is here, on dreamports.net");
        }
        dp_font_draw_clipped(band, W, BH, lay.x0, text_y(lay.sub_y + oy, SUB_LINE, DP_FONT_13_5),
                             lay.cw, DP_FONT_13_5, pal->dim, tbuf);
      }

      int src_hov = point_in_box(hx, hy, lay.src_x, lay.src_y, lay.src_w, lay.src_h);
      draw_header_action_btn(band, W, BH, lay.src_x, lay.src_y + oy, lay.src_w, lay.src_h,
                             "Sources", 1, DP_HINT_SETTINGS, NULL, ui->input_mode,
                             !ui->busy, src_hov, ui->keyed && ez == DL_FOC_SOURCES, ui->mouse_down, pal);

      int ref_hov = point_in_box(hx, hy, lay.ref_x, lay.ref_y, lay.ref_w, lay.ref_h);
      int ref_en = !(ui->loading || ui->busy);
      draw_header_action_btn(band, W, BH, lay.ref_x, lay.ref_y + oy, lay.ref_w, lay.ref_h,
                             "Refresh", 0, DP_HINT_BACK, "R", ui->input_mode,
                             ref_en, ref_hov, ui->keyed && ez == DL_FOC_REFRESH, ui->mouse_down, pal);

      if (ui->busy && lay.busy_h > 0) {
        static const char *const DOTS[4] = { "", ".", "..", "..." };
        int dot_idx = (ui->view_anim.motion == DP_MOTION_CALM) ? 3 : (int)((ui->anim_ms / 300u) % 4u);
        char clean_lbl[64];
        strip_trailing_dots(ui->busy_label[0] ? ui->busy_label : "Working", clean_lbl, sizeof clean_lbl);
        char bmsg[144];
        if (ui->progress_phase[0]) {
          snprintf(bmsg, sizeof bmsg, "%s  \xC2\xB7  %s%s", clean_lbl, ui->progress_phase, DOTS[dot_idx]);
        } else {
          snprintf(bmsg, sizeof bmsg, "%s%s", clean_lbl, DOTS[dot_idx]);
        }
        dp_ui_draw_notched_box(band, W, BH, lay.list_x, lay.busy_y + oy, lay.list_w, lay.busy_h,
                               pal->hover, pal->blue, 2);
        int lbl_max_w = lay.cancel_x - (lay.list_x + 14) - 12;
        if (lbl_max_w < 60) lbl_max_w = 60;
        dp_font_draw_clipped(band, W, BH, lay.list_x + 14, text_y(lay.busy_y + 10 + oy, 20, DP_FONT_13_5),
                             lbl_max_w, DP_FONT_13_5, pal->ink, bmsg);

        int cancel_hov = point_in_box(hx, hy, lay.cancel_x, lay.cancel_y, lay.cancel_w, lay.cancel_h);
        int cancel_foc = ui->keyed && ez == DL_FOC_CANCEL;
        draw_small_btn(band, W, BH, lay.cancel_x, lay.cancel_y + oy, lay.cancel_w, lay.cancel_h,
                       "Cancel", DP_FONT_13_5, 1, cancel_hov, cancel_foc, ui->mouse_down, 0u, 0u, 1, pal);

        int eff_pct = ui->progress_pct;
        if (eff_pct < 0 && ui->progress_total > 0u) {
          eff_pct = (int)((ui->progress_done * 100u) / ui->progress_total);
          if (eff_pct > 100) eff_pct = 100;
        }
        char stats[160];
        stats[0] = '\0';
        size_t spos = 0u;
        if (eff_pct >= 0) {
          int n = snprintf(stats + spos, sizeof stats - spos, "%d%%", eff_pct);
          if (n > 0 && (size_t)n < sizeof stats - spos) spos += (size_t)n;
        }
        if (ui->progress_total > 0u) {
          char d_str[32], t_str[32];
          format_bytes_short(ui->progress_done, d_str, sizeof d_str);
          format_bytes_short(ui->progress_total, t_str, sizeof t_str);
          int n = snprintf(stats + spos, sizeof stats - spos, "%s%s / %s",
                           spos > 0u ? "  \xC2\xB7  " : "", d_str, t_str);
          if (n > 0 && (size_t)n < sizeof stats - spos) spos += (size_t)n;
        } else if (ui->progress_done > 0u) {
          char d_str[32];
          format_bytes_short(ui->progress_done, d_str, sizeof d_str);
          int n = snprintf(stats + spos, sizeof stats - spos, "%s%s",
                           spos > 0u ? "  \xC2\xB7  " : "", d_str);
          if (n > 0 && (size_t)n < sizeof stats - spos) spos += (size_t)n;
        }
        if (ui->progress_bps > 0u) {
          char sp_str[32];
          format_bytes_short(ui->progress_bps, sp_str, sizeof sp_str);
          int n = snprintf(stats + spos, sizeof stats - spos, "%s%s/s",
                           spos > 0u ? "  \xC2\xB7  " : "", sp_str);
          if (n > 0 && (size_t)n < sizeof stats - spos) spos += (size_t)n;
        }
        if (ui->progress_bps > 0u && ui->progress_total > ui->progress_done) {
          char eta[32];
          format_eta_short(ui->progress_total - ui->progress_done, ui->progress_bps, eta, sizeof eta);
          if (eta[0]) {
            snprintf(stats + spos, sizeof stats - spos, "%s%s",
                     spos > 0u ? "  \xC2\xB7  " : "", eta);
          }
        }

        int bar_x = lay.list_x + 14;
        int bar_y = lay.busy_y + lay.busy_h - 18 + oy;
        int stats_w = stats[0] ? (dp_font_measure(DP_FONT_12_5, stats) + 12) : 0;
        int bar_max_r = lay.cancel_x - 12;
        int bar_w = (bar_max_r - bar_x) - stats_w;
        if (bar_w < 60) {
          bar_w = (lay.list_x + lay.list_w - 14 - bar_x) - stats_w;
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
          int st_max = (lay.list_x + lay.list_w - 14) - (bar_x + bar_w + 10);
          if (st_max > 24) {
            dp_font_draw_clipped(band, W, BH, bar_x + bar_w + 10, text_y(bar_y - 4, 16, DP_FONT_12_5),
                                 st_max, DP_FONT_12_5, pal->dim, stats);
          }
        }
      }

      dp_ui_draw_notched_box(band, W, BH, lay.list_x, lay.list_y + oy, lay.list_w, lay.list_h,
                             pal->paper, pal->line, 2);

      if (cnt == 0) {
        int ty = lay.list_y + lay.row_pad + oy;
        char head[96];
        const char *sub;
        empty_words(ui, head, sizeof head, &sub);
        int th = draw_words(band, W, BH, lay.list_x + 16, ty, LABEL_LINE, lay.list_w - 32, DP_FONT_15, pal->ink, head);
        draw_words(band, W, BH, lay.list_x + 16, ty + (th > LABEL_LINE ? th : LABEL_LINE) + DESC_GAP, DESC_LINE,
                   lay.list_w - 32, DP_FONT_13_5, pal->dim, sub);
      } else {
        int chip_h = (lay.w <= DP_TOK_BP_PHONE_W) ? DP_TOK_TOUCH_BTN_MIN_H : 32;
        for (int row = 0; row < cnt; row++) {
          int ry = lay.rows_y[row];
          int row_h = lay.rows_h[row];
          if (row > 0) dp_ui_fill_rect(band, W, BH, lay.list_x, ry - 2 + oy, lay.list_w, 2, pal->line);
          if (ry + row_h + oy < 0 || ry + oy >= BH) continue;

          int foc = (ui->keyed && ez == DL_FOC_ROW && row == ui->selected);
          int hov = point_in_box(hx, hy, lay.list_x, ry, lay.list_w, row_h);
          if (hov) {
            dp_ui_fill_rect(band, W, BH, lay.list_x, ry + oy, lay.list_w, row_h, pal->hover);
          }
          if (foc) {
            dp_ui_draw_outline(band, W, BH, lay.list_x + 2, ry + oy + 2, lay.list_w - 4, row_h - 4,
                               0, DP_TOK_FOCUS_THICK, pal->focus);
          }

          char sub[192];
          dp_dl_state state;
          int is_launcher;
          const char *row_title = row_words(list, row, sub, sizeof sub, &state, &is_launcher);
          const char *chip_lbl = "Get";
          uint32_t chip_bg = pal->sky;
          uint32_t chip_fg = DP_TOK_ON_SKY;
          if (is_launcher && ui->restart_ready) {
            chip_lbl = "Restart to update";
            chip_bg = pal->act;
            chip_fg = pal->on_act;
          } else if (row_is_failed(ui, list, row)) {
            chip_lbl = "Retry";
            chip_bg = pal->err;
            chip_fg = pal->on_act;
          } else {
            dl_chip_style(state, is_launcher, (hov || foc) && !ui->busy, pal, &chip_lbl, &chip_bg, &chip_fg);
          }

          int clw = dp_font_measure(DP_FONT_13_5, chip_lbl);
          int cx, cw, max_tw;
          row_chip(ui, &lay, state, is_launcher, &cx, &cw, &max_tw);
          int cy = ry + (row_h - chip_h) / 2 + oy + ((hov && ui->mouse_down && !ui->busy) ? 2 : 0);
          int ty = ry + lay.row_pad + oy;
          int th = draw_words(band, W, BH, lay.list_x + 16, ty, LABEL_LINE, max_tw, DP_FONT_15, pal->ink, row_title);
          draw_words(band, W, BH, lay.list_x + 16, ty + (th > LABEL_LINE ? th : LABEL_LINE) + DESC_GAP, DESC_LINE, max_tw,
                     DP_FONT_13_5, pal->dim, sub);

          if (ui->busy) {
            chip_bg = pal->hollow;
            chip_fg = pal->dim;
          }
          draw_outer_notched(band, W, BH, cx, cy, cw, chip_h, chip_bg, ui->busy ? pal->line : chip_bg);
          dp_font_draw(band, W, BH, cx + (cw - clw) / 2, text_y(cy, chip_h, DP_FONT_13_5),
                       DP_FONT_13_5, chip_fg, chip_lbl);
        }
      }
    }

    if (ui->note[0]) {
      draw_words(band, W, BH, lay.list_x, lay.note_y + oy, NOTE_LINE, lay.list_w, DP_FONT_13_5,
                 ui->note_is_error ? pal->err : pal->dim, ui->note);
    }

    dp_ui_fade_apply(&ui->fade_buf, dst, W, H, lay.x0 - 4, lay.band_y, lay.cw + 8, BH, fade_top, fade_bot);

    /* Bottom-left ViewBar corner */
    int back_hov = point_in_box(ui->hover_x, ui->hover_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h);
    int back_dy = (back_hov && ui->mouse_down) ? 2 : 0;
    int back_foc = ui->keyed && ((ui->view_mode == DP_DOWNLOADS_VIEW_SOURCES)
                                   ? (ui->source_selected == ui->source_count)
                                   : (ez == DL_FOC_BACK));
    dp_ui_draw_corner_for(dst, W, H, lay.back_x, lay.corner_y + back_dy, lay.back_w, lay.corner_h,
                          DP_HINT_BACK, ui->input_mode, DP_ICON_BACK, pal->ink, back_hov, pal->line, pal);
    if (back_foc) {
      dp_ui_draw_outline(dst, W, H, lay.back_x + 2, lay.corner_y + back_dy + 2, lay.back_w - 4, lay.corner_h - 4,
                         DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
    }

    dp_ui_view_anim_end_frame(&ui->view_anim, fb, W, H, lay.top_h, lay.bot_h);
  }

  /* Pinned top-bar dolphin mark and sound status drawn after view_anim so they never double-fade */
  if (ui->view_anim.phase != 3) {
    dp_mark_draw(fb, W, H, DP_TOK_BAR_MARK_X, (lay.top_h - DP_TOK_BAR_MARK_PX) / 2, DP_TOK_BAR_MARK_PX,
                 ui->logo_pose, ui->logo_colour, ui->theme_mode, 1);
    dp_ui_status_box st = lay.status;
    int st_hov = point_in_box(ui->hover_x, ui->hover_y, st.x, st.y, st.w, st.h);
    if (st_hov && ui->mouse_down) st.y += 2;
    dp_ui_draw_status_for(fb, W, H, &st, lay.top_h, ui->menu_sounds, st_hov, ui->input_mode, pal);

    if (ui->drag_hover) {
      dp_ui_blend_rect(fb, W, H, 0, 0, W, H, DP_TOK_RGBA8888(5, 10, 36, 130));
      dp_ui_draw_dashed_rect(fb, W, H, 12, 12, W - 24, H - 24, 2, 10, pal->blue);
      int dw = 320;
      if (dw > W - 40) dw = W - 40;
      int dh = 60;
      int dx = (W - dw) / 2;
      int dy = (H - dh) / 2;
      dp_ui_draw_notched_box(fb, W, H, dx, dy, dw, dh, pal->paper, pal->blue, 2);
      const char *dmsg = "Drop release folder here";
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

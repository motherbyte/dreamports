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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TITLE_LINE 32
#define SUB_LINE 20
#define LABEL_LINE 20
#define CELL_H 32
#define BTN_H 38
#define NOTE_LINE 20
#define WHEEL_STEP 48

typedef struct controls_layout {
  int w, h;
  int top_h, bot_h;
  int band_y, band_h;
  int x0, cw;
  int list_x, list_w;
  int title_y;
  int sub_y;
  int col_lbl_y;
  int list_y;
  int row_pad;
  int row_h;
  int cell_h;
  int list_h;
  int key_x, key_w;
  int pad_x, pad_w;
  int reset_x, reset_y, reset_w, reset_h;
  int note_y;
  int content_h;
  int max_scroll;
  int corner_y, corner_h, back_x, back_w;
  dp_ui_status_box status;
} controls_layout;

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

/* the line under the title: the console, and how to change a key */
static void controls_sub(const dp_console_controls *cc, char *out, size_t out_size) {
  const char *cname = (cc && cc->console_name[0]) ? cc->console_name : "Console";
  snprintf(out, out_size, "%s  \xC2\xB7  Select Keyboard or Controller to rebind", cname);
}

static int sub_gap(void) {
  int gap = SUB_LINE - dp_font_line_height(DP_FONT_13_5);
  return gap > 0 ? gap : 0;
}

/* how many lines of 20px it takes at `max_w`: on a phone it wraps rather than being cut */
static int sub_lines(const dp_console_controls *cc, int max_w) {
  char sub[200];
  controls_sub(cc, sub, sizeof sub);
  int hgt = dp_font_draw_wrapped(NULL, 0, 0, 0, 0, max_w, 0, sub_gap(), DP_FONT_13_5, 0, sub);
  int step = dp_font_line_height(DP_FONT_13_5) + sub_gap();
  int n = step > 0 ? (hgt + sub_gap() + step - 1) / step : 1;
  return n > 0 ? n : 1;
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
  lay->col_lbl_y = lay->sub_y + sub_lines(cc, lay->cw) * SUB_LINE + (compact ? 10 : DP_TOK_SECTION_GAP);
  lay->list_y = lay->col_lbl_y + SUB_LINE + 6;

  lay->row_pad = compact ? 6 : ((w >= 700 && h <= 820) ? DP_TOK_ROW_PAD_Y_TIGHT : DP_TOK_ITEM_GAP);
  lay->cell_h = compact ? 28 : CELL_H;
  lay->row_h = lay->row_pad * 2 + lay->cell_h;

  int count = cc ? (int)cc->button_count : 0;
  lay->list_h = (count > 0) ? (count * lay->row_h + (count - 1) * 2) : (lay->row_pad * 2 + LABEL_LINE);

  /* the two key columns share what the buttons' names leave, each name whole and 12px from its keys, so a key's
     longest words (Arrow Right, D-Pad Right) fit on a phone */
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
  lay->reset_w = dp_font_measure(DP_FONT_13_5, "Reset defaults") + 36;
  lay->reset_h = compact ? 32 : BTN_H;
  lay->note_y = lay->reset_y + lay->reset_h + DP_TOK_ITEM_GAP;

  int pad_bottom = (w >= 700) ? DP_TOK_COL_PAD_PHONE_X : DP_TOK_COL_PAD_X;
  lay->content_h = lay->note_y + NOTE_LINE + pad_bottom;
  lay->max_scroll = lay->content_h - lay->band_h;
  if (lay->max_scroll < 0) lay->max_scroll = 0;

  lay->corner_h = DP_TOK_CORNER_H;
  lay->corner_y = h - lay->bot_h + (lay->bot_h - lay->corner_h) / 2;
  lay->back_x = DP_TOK_COL_PAD_NARROW_X;
  dp_ui_input_mode imode = ui ? ui->input_mode : DP_UI_INPUT_KEYS;
  lay->back_w = dp_ui_corner_width_for(DP_HINT_BACK, imode);
  dp_ui_status_layout_for(w, lay->top_h, ui ? ui->pad_connected : 0, imode, &lay->status);
}

static void clamp_state(dp_controls_ui *ui, const dp_console_controls *cc, const controls_layout *lay) {
  int count = cc ? (int)cc->button_count : 0;
  int max_row = count; /* 0..count-1 buttons, count = Reset defaults / Back */
  if (ui->focus_row < 0) ui->focus_row = 0;
  if (ui->focus_row > max_row) ui->focus_row = max_row;
  if (ui->focus_col < 0) ui->focus_col = 0;
  if (ui->focus_col > 1) ui->focus_col = 1;
  ui->max_scroll = lay->max_scroll;
  if (ui->scroll_top < 0) ui->scroll_top = 0;
  if (ui->scroll_top > lay->max_scroll) ui->scroll_top = lay->max_scroll;
}

static void show_focus(dp_controls_ui *ui, const dp_console_controls *cc, const controls_layout *lay) {
  int count = cc ? (int)cc->button_count : 0;
  if (ui->focus_row == 0) {
    ui->scroll_top = 0;
    return;
  }
  if (ui->focus_row >= count) {
    if (ui->focus_col == 0) ui->scroll_top = lay->max_scroll;
    return;
  }
  int ry = lay->list_y + ui->focus_row * (lay->row_h + 2);
  int top = ry - 8;
  int bot = ry + lay->row_h + 12;
  if (top < ui->scroll_top) ui->scroll_top = top;
  if (bot > ui->scroll_top + lay->band_h) ui->scroll_top = bot - lay->band_h;
  if (ui->scroll_top < 0) ui->scroll_top = 0;
  if (ui->scroll_top > lay->max_scroll) ui->scroll_top = lay->max_scroll;
}

void dp_controls_ui_init(dp_controls_ui *ui, const dp_console_controls *cc) {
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

int dp_controls_ui_scroll_pixels(dp_controls_ui *ui, const dp_console_controls *cc, int dy) {
  if (!ui || !cc || ui->listening || dy == 0) return 0;
  controls_layout lay;
  compute_layout(ui, cc, &lay);
  clamp_state(ui, cc, &lay);
  if (lay.max_scroll <= 0) return 0;
  int next = ui->scroll_top + dy;
  if (next < 0) next = 0;
  if (next > lay.max_scroll) next = lay.max_scroll;
  if (next == ui->scroll_top) return 0;
  ui->scroll_top = next;
  return 1;
}

int dp_controls_ui_scroll_wheel(dp_controls_ui *ui, const dp_console_controls *cc, int wheel_y) {
  if (wheel_y == 0) return 0;
  return dp_controls_ui_scroll_pixels(ui, cc, wheel_y < 0 ? WHEEL_STEP : -WHEEL_STEP);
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
  dp_ui_view_anim_begin_open(&ui->view_anim, underlay, w, h, motion);
}

void dp_controls_ui_begin_replace(dp_controls_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  dp_ui_view_anim_begin_replace(&ui->view_anim, motion);
}

void dp_controls_ui_begin_close(dp_controls_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  dp_ui_view_anim_begin_close(&ui->view_anim, motion);
}

void dp_controls_ui_tick(dp_controls_ui *ui, uint32_t dt_ms) {
  if (!ui) return;
  dp_ui_view_anim_tick(&ui->view_anim, dt_ms);
}

int dp_controls_ui_close_done(const dp_controls_ui *ui) {
  return ui ? dp_ui_view_anim_close_done(&ui->view_anim) : 1;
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

  uint32_t *dst = dp_ui_view_anim_begin_frame(&ui->view_anim, fb, W, H);
  if (dst) {
    uint32_t *band = dst + (size_t)lay.band_y * (size_t)W;
    int BH = lay.band_h;
    if (lay.band_y + BH > H) BH = H - lay.band_y;
    int fade_top = (ui->vp_w > 0 && ui->vp_h > 0 && ui->scroll_top > 0) ? 20 : 0;
    int fade_bot = (ui->vp_w > 0 && ui->vp_h > 0 && ui->max_scroll > 0 && ui->scroll_top < ui->max_scroll) ? 36 : 0;
    dp_ui_fade_capture(&ui->fade_buf, dst, W, H, lay.x0 - 4, lay.band_y, lay.cw + 8, BH, fade_top, fade_bot);

    int oy = -ui->scroll_top;
    int hx = ui->hover_x;
    int hy = (ui->hover_y >= lay.band_y && ui->hover_y < lay.band_y + BH)
      ? (ui->hover_y - lay.band_y - oy) : -100000;
    int show_focus = ui->keyed;

    dp_font_draw(band, W, BH, lay.x0, text_y(lay.title_y + oy, TITLE_LINE, DP_FONT_24),
                 DP_FONT_24, pal->ink, "Controls");
    char sub[200];
    controls_sub(cc, sub, sizeof sub);
    dp_font_draw_wrapped(band, W, BH, lay.x0, text_y(lay.sub_y + oy, SUB_LINE, DP_FONT_13_5), lay.cw, 0, sub_gap(),
                         DP_FONT_13_5, pal->dim, sub);

    dp_font_draw(band, W, BH, lay.list_x + 16, text_y(lay.col_lbl_y + oy, SUB_LINE, DP_FONT_13_5),
                 DP_FONT_13_5, pal->dim, "Button");
    dp_font_draw(band, W, BH, lay.key_x + 4, text_y(lay.col_lbl_y + oy, SUB_LINE, DP_FONT_13_5),
                 DP_FONT_13_5, pal->dim, "Keyboard");
    dp_font_draw(band, W, BH, lay.pad_x + 4, text_y(lay.col_lbl_y + oy, SUB_LINE, DP_FONT_13_5),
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
        int row_hov = point_in_box(hx, hy, lay.list_x, ry, lay.list_w, lay.row_h);
        if (row_hov) {
          dp_ui_fill_rect(band, W, BH, lay.list_x, ry + oy, lay.list_w, lay.row_h, pal->hover);
        }

        char blabel[64];
        dp_button_label(b->name, blabel, sizeof blabel);
        int max_bw = lay.key_x - (lay.list_x + 28);
        int ty = ry + (lay.row_h - LABEL_LINE) / 2 + oy;
        dp_font_draw_clipped(band, W, BH, lay.list_x + 16, text_y(ty, LABEL_LINE, DP_FONT_15),
                             max_bw > 40 ? max_bw : 40, DP_FONT_15, pal->ink, blabel);

        int cy = ry + (lay.row_h - lay.cell_h) / 2;
        int kf = (row_foc && ui->focus_col == 0);
        int kl = (kf && ui->listening);
        int khov = point_in_box(hx, hy, lay.key_x, cy, lay.key_w, lay.cell_h);
        int kdy = (khov && ui->mouse_down) ? 2 : 0;
        int kmod = (b->key != b->default_key);
        uint32_t kbg = kl ? pal->listen_bg : (khov ? pal->hover : pal->paper);
        uint32_t kbd = kl ? pal->focus : (kmod ? pal->ok : (khov ? pal->blue : pal->line));
        dp_ui_draw_notched_box(band, W, BH, lay.key_x, cy + oy + kdy, lay.key_w, lay.cell_h, kbg, kbd, 2);
        if ((show_focus && kf) || kl) {
          dp_ui_draw_outline(band, W, BH, lay.key_x, cy + oy + kdy, lay.key_w, lay.cell_h, 2, 2, pal->blue);
        }
        const char *ktxt = kl ? "Listening..." : dp_key_label(b->key);
        int ktw = dp_font_measure(DP_FONT_13_5, ktxt);
        int ktx = lay.key_x + (lay.key_w - ktw) / 2;
        if (ktx < lay.key_x + 8) ktx = lay.key_x + 8;
        dp_font_draw_clipped(band, W, BH, ktx, text_y(cy + oy + kdy, lay.cell_h, DP_FONT_13_5),
                             lay.key_w - 16, DP_FONT_13_5, kl ? pal->listen_fg : pal->ink, ktxt);

        int pf = (row_foc && ui->focus_col == 1);
        int pl = (pf && ui->listening);
        int phov = point_in_box(hx, hy, lay.pad_x, cy, lay.pad_w, lay.cell_h);
        int pdy = (phov && ui->mouse_down) ? 2 : 0;
        int pmod = (b->pad != b->default_pad);
        uint32_t pbg = pl ? pal->listen_bg : (phov ? pal->hover : pal->paper);
        uint32_t pbd = pl ? pal->focus : (pmod ? pal->ok : (phov ? pal->blue : pal->line));
        dp_ui_draw_notched_box(band, W, BH, lay.pad_x, cy + oy + pdy, lay.pad_w, lay.cell_h, pbg, pbd, 2);
        if ((show_focus && pf) || pl) {
          dp_ui_draw_outline(band, W, BH, lay.pad_x, cy + oy + pdy, lay.pad_w, lay.cell_h, 2, 2, pal->blue);
        }
        const char *ptxt = pl ? "Listening..." : dp_pad_label(b->pad);
        int ptw = dp_font_measure(DP_FONT_13_5, ptxt);
        int ptx = lay.pad_x + (lay.pad_w - ptw) / 2;
        if (ptx < lay.pad_x + 8) ptx = lay.pad_x + 8;
        dp_font_draw_clipped(band, W, BH, ptx, text_y(cy + oy + pdy, lay.cell_h, DP_FONT_13_5),
                             lay.pad_w - 16, DP_FONT_13_5, pl ? pal->listen_fg : pal->ink, ptxt);
      }
    }

    /* Reset defaults button */
    int reset_foc = (ui->focus_row == bar_row && ui->focus_col == 0);
    int reset_hov = point_in_box(hx, hy, lay.reset_x, lay.reset_y, lay.reset_w, lay.reset_h);
    int reset_dy = (reset_hov && ui->mouse_down) ? 2 : 0;
    dp_ui_draw_notched_box(band, W, BH, lay.reset_x, lay.reset_y + oy + reset_dy, lay.reset_w, lay.reset_h,
                           reset_hov ? pal->hover : pal->paper,
                           reset_hov ? pal->blue : pal->line, 2);
    if (show_focus && reset_foc) {
      dp_ui_draw_outline(band, W, BH, lay.reset_x, lay.reset_y + oy + reset_dy, lay.reset_w, lay.reset_h, 4, 2, pal->blue);
    }
    const char *rlbl = "Reset defaults";
    int rlw = dp_font_measure(DP_FONT_13_5, rlbl);
    dp_font_draw(band, W, BH, lay.reset_x + (lay.reset_w - rlw) / 2,
                 text_y(lay.reset_y + oy + reset_dy, lay.reset_h, DP_FONT_13_5), DP_FONT_13_5, pal->ink, rlbl);

    if (ui->note[0]) {
      dp_font_draw_clipped(band, W, BH, lay.list_x, text_y(lay.note_y + oy, NOTE_LINE, DP_FONT_13_5),
                           lay.list_w, DP_FONT_13_5, ui->note_is_error ? pal->err : pal->ok, ui->note);
    }

    dp_ui_fade_apply(&ui->fade_buf, dst, W, H, lay.x0 - 4, lay.band_y, lay.cw + 8, BH, fade_top, fade_bot);

    /* Top bar corners: dolphin logo and sound status button */
    dp_mark_draw(dst, W, H, DP_TOK_BAR_MARK_X, (lay.top_h - DP_TOK_BAR_MARK_PX) / 2, DP_TOK_BAR_MARK_PX, ui->logo_pose, ui->logo_colour, ui->theme_mode, 1);
    dp_ui_status_box st = lay.status;
    int st_hov = point_in_box(ui->hover_x, ui->hover_y, st.x, st.y, st.w, st.h);
    if (st_hov && ui->mouse_down) st.y += 2;
    dp_ui_draw_status_for(dst, W, H, &st, lay.top_h, ui->menu_sounds, st_hov, ui->input_mode, pal);

    /* Bottom-left ViewBar corner */
    int back_foc = (ui->focus_row == bar_row && ui->focus_col == 1);
    int back_hov = point_in_box(ui->hover_x, ui->hover_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h);
    int back_dy = (back_hov && ui->mouse_down) ? 2 : 0;
    dp_ui_draw_corner_for(dst, W, H, lay.back_x, lay.corner_y + back_dy, lay.back_w, lay.corner_h,
                          DP_HINT_BACK, ui->input_mode, DP_ICON_BACK, pal->ink, back_hov, pal->line, pal);
    if (show_focus && back_foc) {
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

static void persist_controls(dp_controls_ui *ui, const dp_controls_store *store, const char *controls_path) {
  if (!store || !controls_path || !controls_path[0]) return;
  char err[256];
  if (!dp_controls_save(store, controls_path, err, sizeof err)) {
    dp_controls_ui_set_note(ui, err, 1);
  }
}

static void start_listen(dp_controls_ui *ui) {
  ui->listening = 1;
  dp_controls_ui_set_note(ui, "Press a key or controller button, or Esc to cancel", 0);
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
  if (mouse_x >= 0 && mouse_y >= 0) {
    ui->hover_x = mouse_x;
    ui->hover_y = mouse_y;
  }
  controls_layout lay;
  compute_layout(ui, cc, &lay);
  clamp_state(ui, cc, &lay);
  int bar_row = (int)cc->button_count;

  if (ui->listening) {
    if (captured_key == DP_KEY_ESCAPE) {
      ui->listening = 0;
      dp_controls_ui_set_note(ui, "Canceled rebind.", 0);
      return DP_CONTROLS_ACT_NONE;
    }
    if (ui->focus_row >= 0 && ui->focus_row < bar_row) {
      char msg[256];
      if (ui->focus_col == 0 && captured_key != DP_KEY_NONE) {
        if (dp_controls_rebind_key(store, cc, (uint32_t)ui->focus_row, captured_key, msg, sizeof msg)) {
          ui->listening = 0;
          ui->dirty = 1;
          dp_controls_ui_set_note(ui, msg, 0);
          persist_controls(ui, store, controls_path);
        } else {
          dp_controls_ui_set_note(ui, msg[0] ? msg : "Key cannot be bound.", 1);
        }
        return DP_CONTROLS_ACT_NONE;
      }
      if (ui->focus_col == 1 && captured_pad != DP_PAD_NONE) {
        if (dp_controls_rebind_pad(store, cc, (uint32_t)ui->focus_row, captured_pad, msg, sizeof msg)) {
          ui->listening = 0;
          ui->dirty = 1;
          dp_controls_ui_set_note(ui, msg, 0);
          persist_controls(ui, store, controls_path);
        } else {
          dp_controls_ui_set_note(ui, msg[0] ? msg : "Controller input cannot be bound.", 1);
        }
        return DP_CONTROLS_ACT_NONE;
      }
    }
    return DP_CONTROLS_ACT_NONE;
  }

  if (ui_keys) ui->keyed = 1;
  if (mouse_clicked) ui->keyed = 0;

  int mouse_moved = (mouse_x != ui->prev_mouse_x || mouse_y != ui->prev_mouse_y);
  ui->prev_mouse_x = mouse_x;
  ui->prev_mouse_y = mouse_y;

  if ((mouse_moved || mouse_clicked) && mouse_x >= 0 && mouse_y >= 0) {
    if (point_in_box(mouse_x, mouse_y, lay.status.x, lay.status.y, lay.status.w, lay.status.h)) {
      if (mouse_clicked) return DP_CONTROLS_ACT_SOUND;
    } else if (point_in_box(mouse_x, mouse_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h)) {
      ui->focus_row = bar_row;
      ui->focus_col = 1;
      if (mouse_clicked) return DP_CONTROLS_ACT_BACK;
    } else if (mouse_y >= lay.band_y && mouse_y < lay.band_y + lay.band_h) {
      int py = mouse_y - lay.band_y + ui->scroll_top;
      if (point_in_box(mouse_x, py, lay.reset_x, lay.reset_y, lay.reset_w, lay.reset_h)) {
        ui->focus_row = bar_row;
        ui->focus_col = 0;
        if (mouse_clicked) {
          dp_controls_reset_console(store, cc);
          ui->dirty = 1;
          dp_controls_ui_set_note(ui, "Restored console defaults.", 0);
          persist_controls(ui, store, controls_path);
          return DP_CONTROLS_ACT_NONE;
        }
      } else {
        for (int idx = 0; idx < bar_row; idx++) {
          int ry = lay.list_y + idx * (lay.row_h + 2);
          int cy = ry + (lay.row_h - lay.cell_h) / 2;
          if (point_in_box(mouse_x, py, lay.key_x, cy, lay.key_w, lay.cell_h)) {
            ui->focus_row = idx;
            ui->focus_col = 0;
            if (mouse_clicked) {
              start_listen(ui);
              return DP_CONTROLS_ACT_NONE;
            }
            break;
          }
          if (point_in_box(mouse_x, py, lay.pad_x, cy, lay.pad_w, lay.cell_h)) {
            ui->focus_row = idx;
            ui->focus_col = 1;
            if (mouse_clicked) {
              start_listen(ui);
              return DP_CONTROLS_ACT_NONE;
            }
            break;
          }
        }
      }
    }
  }

  if (ui_keys & DP_UI_BACK) return DP_CONTROLS_ACT_BACK;
  if (ui_keys & DP_UI_THEME) return DP_CONTROLS_ACT_THEME;
  if (ui_keys & DP_UI_SOUND) return DP_CONTROLS_ACT_SOUND;

  int max_row = bar_row;
  if (ui_keys & DP_UI_UP) {
    ui->focus_row = (ui->focus_row == 0) ? max_row : (ui->focus_row - 1);
    show_focus(ui, cc, &lay);
    return DP_CONTROLS_ACT_NONE;
  }
  if (ui_keys & DP_UI_DOWN) {
    ui->focus_row = (ui->focus_row >= max_row) ? 0 : (ui->focus_row + 1);
    show_focus(ui, cc, &lay);
    return DP_CONTROLS_ACT_NONE;
  }
  if (ui_keys & (DP_UI_LEFT | DP_UI_RIGHT | DP_UI_NEXT_PANE)) {
    ui->focus_col = !ui->focus_col;
    return DP_CONTROLS_ACT_NONE;
  }

  if ((ui_keys & DP_UI_SECONDARY) && ui->focus_row >= 0 && ui->focus_row < bar_row) {
    char blabel[64];
    char msg[128];
    dp_controls_reset_button(store, cc, (uint32_t)ui->focus_row);
    dp_button_label(cc->buttons[ui->focus_row].name, blabel, sizeof blabel);
    snprintf(msg, sizeof msg, "%s restored to default.", blabel);
    ui->dirty = 1;
    dp_controls_ui_set_note(ui, msg, 0);
    persist_controls(ui, store, controls_path);
    return DP_CONTROLS_ACT_NONE;
  }

  if (ui_keys & DP_UI_ACTIVATE) {
    if (ui->focus_row < bar_row) {
      start_listen(ui);
      return DP_CONTROLS_ACT_NONE;
    }
    if (ui->focus_col == 0) {
      dp_controls_reset_console(store, cc);
      ui->dirty = 1;
      dp_controls_ui_set_note(ui, "Restored console defaults.", 0);
      persist_controls(ui, store, controls_path);
      return DP_CONTROLS_ACT_NONE;
    }
    return DP_CONTROLS_ACT_BACK;
  }
  return DP_CONTROLS_ACT_NONE;
}

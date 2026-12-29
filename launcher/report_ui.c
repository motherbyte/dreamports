/*
 * Interactive pixel-font Report a Problem screen for the Dreamports native
 * launcher, matching the newer Settings layout (760px column, 24px title,
 * notched reason box, dolphin logo and sound button in the top bar, Back in the
 * bottom bar, keyed focus rings, and no Theme pill or scrollbar). Renders at
 * native window resolution with zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#include "report_ui.h"
#include "font.h"
#include "tokens.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  FOCUS_REASON_BASE = 0,
  FOCUS_SAVE_FILE = DP_REPORT_REASON_COUNT,
  FOCUS_SEND = DP_REPORT_REASON_COUNT + 1,
  FOCUS_BACK = DP_REPORT_REASON_COUNT + 2,
  REPORT_FOCUS_COUNT = DP_REPORT_REASON_COUNT + 3
};

#define TITLE_LINE 32
#define SUB_LINE 20
#define LABEL_LINE 20
#define WHEEL_STEP 48

typedef struct report_layout {
  int w, h;
  int top_h, bot_h;
  int band_y, band_h;
  int x0, cw;
  int list_x, list_w;
  int title_y;
  int sum_y;
  int prompt_y;
  int list_y;
  int row_h;
  int list_h;
  int btn_y, btn_h;
  int save_x, save_w;
  int send_x, send_w;
  int promise_y;
  int note_y;
  int content_h;
  int max_scroll;
  int corner_y, corner_h, back_x, back_w;
  dp_ui_status_box status;
} report_layout;

static int point_in_box(int x, int y, int bx, int by, int bw, int bh) {
  return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

static int text_y(int line_y, int line_h, dp_font_style style) {
  return line_y + dp_font_line_top(style, line_h);
}

static uint32_t *report_fb(dp_report_ui *ui, int *out_w, int *out_h) {
  int w = (ui->vp_w > 0) ? ui->vp_w : DP_REPORT_UI_WIDTH;
  int h = (ui->vp_h > 0) ? ui->vp_h : DP_REPORT_UI_HEIGHT;
  if (w == DP_REPORT_UI_WIDTH && h == DP_REPORT_UI_HEIGHT) {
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
      *out_w = DP_REPORT_UI_WIDTH;
      *out_h = DP_REPORT_UI_HEIGHT;
      return ui->pixels;
    }
    ui->dyn_cap = need;
  }
  *out_w = w;
  *out_h = h;
  return ui->dyn_pixels;
}

#define REPORT_PROMPT "What went wrong? Your button presses and starting save can be saved or sent."

/* how many lines `words` takes at `max_w`, each `step` apart with `gap` of them between the letters' own lines */
static int report_lines(const char *words, int max_w, int gap) {
  if (!words || !words[0] || max_w <= 0) return 1;
  int hgt = dp_font_draw_wrapped(NULL, 0, 0, 0, 0, max_w, 0, gap, DP_FONT_13_5, 0, words);
  int step = dp_font_line_height(DP_FONT_13_5) + gap;
  int n = step > 0 ? (hgt + gap + step - 1) / step : 1;
  return n > 0 ? n : 1;
}

/* a 20px line's room between one line of 13.5px letters and the next */
static int sub_gap(void) {
  int gap = SUB_LINE - dp_font_line_height(DP_FONT_13_5);
  return gap > 0 ? gap : 0;
}

static void compute_layout(const dp_report_ui *ui, report_layout *lay) {
  int w = (ui && ui->vp_w > 0) ? ui->vp_w : DP_REPORT_UI_WIDTH;
  int h = (ui && ui->vp_h > 0) ? ui->vp_h : DP_REPORT_UI_HEIGHT;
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

  lay->title_y = compact ? 10 : (phone ? 22 : 30);
  lay->sum_y = lay->title_y + TITLE_LINE + (compact ? 2 : 6);
  /* the summary and the question wrap on a narrow window rather than being cut */
  int sum_n = report_lines(ui ? ui->summary_shown : "", lay->cw, sub_gap());
  int prompt_n = report_lines(REPORT_PROMPT, lay->cw, sub_gap());
  lay->prompt_y = lay->sum_y + sum_n * SUB_LINE + (compact ? 2 : DP_TOK_ITEM_GAP);
  lay->list_y = lay->prompt_y + prompt_n * SUB_LINE + (compact ? 6 : DP_TOK_SECTION_GAP);

  lay->row_h = compact ? 30 : DP_TOK_BTN_H;
  lay->list_h = (int)DP_REPORT_REASON_COUNT * lay->row_h + ((int)DP_REPORT_REASON_COUNT - 1) * 2;

  lay->btn_y = lay->list_y + lay->list_h + (compact ? DP_TOK_ITEM_GAP : 20);
  lay->btn_h = compact ? 34 : 42;
  int bw = (lay->list_w - 14) / 2;
  if (bw > 240) bw = 240;
  lay->save_x = lay->list_x;
  lay->save_w = bw;
  lay->send_x = lay->list_x + bw + 14;
  lay->send_w = bw;

  lay->promise_y = lay->btn_y + lay->btn_h + (compact ? DP_TOK_ITEM_GAP : 18);
  /* what a report sends is read whole: two lines on a wide window, more on a phone */
  int promise_n = report_lines(DP_REPORT_PROMISE, lay->list_w, 4);
  lay->note_y = lay->promise_y + 44 + (promise_n > 2 ? (promise_n - 2) * (dp_font_line_height(DP_FONT_13_5) + 4) : 0);

  int pad_bottom = (w >= 700) ? DP_TOK_COL_PAD_PHONE_X : DP_TOK_COL_PAD_X;
  lay->content_h = lay->note_y + 40 + pad_bottom;
  lay->max_scroll = lay->content_h - lay->band_h;
  if (lay->max_scroll < 0) lay->max_scroll = 0;

  lay->corner_h = DP_TOK_CORNER_H;
  lay->corner_y = h - lay->bot_h + (lay->bot_h - lay->corner_h) / 2;
  lay->back_x = DP_TOK_COL_PAD_NARROW_X;
  dp_ui_input_mode imode = ui ? ui->input_mode : DP_UI_INPUT_KEYS;
  lay->back_w = dp_ui_corner_width_for(DP_HINT_BACK, imode);
  dp_ui_status_layout_for(w, lay->top_h, ui ? ui->pad_connected : 0, imode, &lay->status);
}

static void clamp_scroll(dp_report_ui *ui, const report_layout *lay);

/* a key that moves to a reason keeps its row in sight; one that moves to the buttons shows the end, with what a report
   sends written under them */
static void show_focus(dp_report_ui *ui, const report_layout *lay) {
  if (ui->focus >= FOCUS_SAVE_FILE && ui->focus < FOCUS_BACK) {
    ui->scroll_top = lay->max_scroll;
  } else if (ui->focus >= 0 && ui->focus < (int)DP_REPORT_REASON_COUNT) {
    int top = lay->list_y + ui->focus * (lay->row_h + 2) - 12;
    int bottom = top + lay->row_h + 24;
    if (top < ui->scroll_top) ui->scroll_top = top;
    else if (bottom > ui->scroll_top + lay->band_h) ui->scroll_top = bottom - lay->band_h;
  }
  clamp_scroll(ui, lay);
}

static void clamp_scroll(dp_report_ui *ui, const report_layout *lay) {
  ui->max_scroll = lay->max_scroll;
  if (ui->scroll_top < 0) ui->scroll_top = 0;
  if (ui->scroll_top > lay->max_scroll) ui->scroll_top = lay->max_scroll;
}

void dp_report_ui_init(dp_report_ui *ui, int in_session) {
  if (!ui) return;
  memset(ui, 0, sizeof *ui);
  ui->reason = DP_REPORT_REASON_LOOKED;
  ui->focus = 0;
  ui->in_session = in_session ? 1 : 0;
  ui->prev_mouse_x = -1;
  ui->prev_mouse_y = -1;
  ui->hover_x = -1;
  ui->hover_y = -1;
  ui->theme_pref = DP_THEME_SYSTEM;
  ui->theme_mode = DP_THEME_MODE_LIGHT;
  ui->logo_pose = DP_LOGO_POSE_LEAP;
  ui->logo_colour = DP_LOGO_COLOUR_DEEP;
}

void dp_report_ui_free(dp_report_ui *ui) {
  if (!ui) return;
  free(ui->dyn_pixels);
  ui->dyn_pixels = NULL;
  ui->dyn_cap = 0;
  dp_ui_bg_cache_free(&ui->bg_cache);
  dp_ui_view_anim_free(&ui->view_anim);
  dp_ui_fade_buf_free(&ui->fade_buf);
}

void dp_report_ui_set_viewport(dp_report_ui *ui, int w, int h) {
  if (!ui) return;
  if (w < 320) w = 320;
  if (h < 240) h = 240;
  ui->vp_w = w;
  ui->vp_h = h;
}

int dp_report_ui_scroll_pixels(dp_report_ui *ui, int dy) {
  if (!ui || dy == 0) return 0;
  report_layout lay;
  compute_layout(ui, &lay);
  clamp_scroll(ui, &lay);
  if (lay.max_scroll <= 0) return 0;
  int next = ui->scroll_top + dy;
  if (next < 0) next = 0;
  if (next > lay.max_scroll) next = lay.max_scroll;
  if (next == ui->scroll_top) return 0;
  ui->scroll_top = next;
  return 1;
}

int dp_report_ui_scroll_wheel(dp_report_ui *ui, int wheel_y) {
  if (wheel_y == 0) return 0;
  return dp_report_ui_scroll_pixels(ui, wheel_y < 0 ? WHEEL_STEP : -WHEEL_STEP);
}

void dp_report_ui_set_theme(dp_report_ui *ui, dp_theme_pref pref, dp_theme_mode mode) {
  if (!ui) return;
  ui->theme_pref = pref;
  ui->theme_mode = mode;
}

void dp_report_ui_set_input_mode(dp_report_ui *ui, dp_ui_input_mode mode) {
  if (!ui) return;
  ui->input_mode = mode;
}

void dp_report_ui_set_bar(
  dp_report_ui *ui,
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

void dp_report_ui_set_note(dp_report_ui *ui, const char *note, int is_error) {
  if (!ui) return;
  snprintf(ui->note, sizeof ui->note, "%s", note ? note : "");
  ui->note_is_error = is_error ? 1 : 0;
}

void dp_report_ui_set_mouse_down(dp_report_ui *ui, int mouse_down) {
  if (!ui) return;
  ui->mouse_down = mouse_down ? 1 : 0;
}

void dp_report_ui_begin_open(
  dp_report_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
) {
  if (!ui) return;
  dp_ui_view_anim_begin_open(&ui->view_anim, underlay, w, h, motion);
}

void dp_report_ui_begin_close(dp_report_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  dp_ui_view_anim_begin_close(&ui->view_anim, motion);
}

void dp_report_ui_tick(dp_report_ui *ui, uint32_t dt_ms) {
  if (!ui) return;
  dp_ui_view_anim_tick(&ui->view_anim, dt_ms);
}

int dp_report_ui_close_done(const dp_report_ui *ui) {
  return ui ? dp_ui_view_anim_close_done(&ui->view_anim) : 1;
}

void dp_report_ui_render(
  dp_report_ui *ui,
  const dp_report_session *session,
  dp_frame *out_frame
) {
  if (!ui) return;
  int W = 0, H = 0;
  uint32_t *fb = report_fb(ui, &W, &H);
  {
    uint64_t frames = session ? session->frames : 0u;
    unsigned secs = (unsigned)((frames + 30u) / 60u);
    const char *title = (session && session->game_title[0]) ? session->game_title : "Last session";
    const char *save_txt = (session && session->kept_save) ? "Start save kept" : "No save";
    snprintf(ui->summary_shown, sizeof ui->summary_shown, "%s  \xC2\xB7  %us (%llu frames)  \xC2\xB7  %s",
             title, secs, (unsigned long long)frames, save_txt);
  }
  report_layout lay;
  compute_layout(ui, &lay);
  clamp_scroll(ui, &lay);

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

    dp_font_draw(band, W, BH, lay.x0, text_y(lay.title_y + oy, TITLE_LINE, DP_FONT_24),
                 DP_FONT_24, pal->ink, "Report a problem");

    dp_font_draw_wrapped(band, W, BH, lay.x0, text_y(lay.sum_y + oy, SUB_LINE, DP_FONT_13_5), lay.cw, 0, sub_gap(),
                         DP_FONT_13_5, pal->dim, ui->summary_shown);
    dp_font_draw_wrapped(band, W, BH, lay.x0, text_y(lay.prompt_y + oy, SUB_LINE, DP_FONT_13_5), lay.cw, 0, sub_gap(),
                         DP_FONT_13_5, pal->ink, REPORT_PROMPT);

    dp_ui_draw_notched_box(band, W, BH, lay.list_x, lay.list_y + oy, lay.list_w, lay.list_h,
                           pal->paper, pal->line, 2);

    for (int i = 0; i < (int)DP_REPORT_REASON_COUNT; i++) {
      int ry = lay.list_y + i * (lay.row_h + 2);
      if (i > 0) dp_ui_fill_rect(band, W, BH, lay.list_x, ry - 2 + oy, lay.list_w, 2, pal->line);

      int foc = (ui->focus == FOCUS_REASON_BASE + i);
      int hov = point_in_box(hx, hy, lay.list_x, ry, lay.list_w, lay.row_h);
      int checked = ((int)ui->reason == i);

      if (hov) {
        dp_ui_fill_rect(band, W, BH, lay.list_x, ry + oy, lay.list_w, lay.row_h, pal->hover);
      }
      if (ui->keyed && foc) {
        dp_ui_draw_outline(band, W, BH, lay.list_x + 2, ry + oy + 2, lay.list_w - 4, lay.row_h - 4, 0, 2, pal->blue);
      }

      int cbx = lay.list_x + 16;
      int cby = ry + oy + (lay.row_h - 14) / 2;
      dp_ui_draw_notched_box(band, W, BH, cbx, cby, 14, 14, checked ? pal->blue : pal->paper,
                             checked ? pal->blue : pal->dim, 2);
      if (checked) dp_ui_fill_rect(band, W, BH, cbx + 4, cby + 4, 6, 6, pal->paper);

      dp_font_draw_clipped(band, W, BH, cbx + 26, text_y(ry + oy, lay.row_h, DP_FONT_15),
                           lay.list_w - 56, DP_FONT_15, pal->ink, dp_report_reason_label((dp_report_reason)i));
    }

    int can_send = ((session ? session->frames : 0u) >= DP_REPORT_FEWEST_FRAMES);
    int foc_save = (ui->focus == FOCUS_SAVE_FILE);
    int foc_send = (ui->focus == FOCUS_SEND);
    int foc_back = (ui->focus == FOCUS_BACK);

    int save_hov = point_in_box(hx, hy, lay.save_x, lay.btn_y, lay.save_w, lay.btn_h);
    int save_dy = (save_hov && ui->mouse_down) ? 2 : 0;
    dp_ui_draw_notched_box(band, W, BH, lay.save_x, lay.btn_y + oy + save_dy, lay.save_w, lay.btn_h,
                           save_hov ? pal->hover : pal->paper,
                           save_hov ? pal->blue : pal->line, 2);
    if (ui->keyed && foc_save) {
      dp_ui_draw_outline(band, W, BH, lay.save_x, lay.btn_y + oy + save_dy, lay.save_w, lay.btn_h, 4, 2, pal->blue);
    }
    int sw = dp_font_measure(DP_FONT_15, "Save as file");
    dp_font_draw(band, W, BH, lay.save_x + (lay.save_w - sw) / 2,
                 text_y(lay.btn_y + oy + save_dy, lay.btn_h, DP_FONT_15), DP_FONT_15, pal->ink, "Save as file");

    int send_hov = point_in_box(hx, hy, lay.send_x, lay.btn_y, lay.send_w, lay.btn_h);
    int send_dy = (send_hov && can_send && ui->mouse_down) ? 2 : 0;
    uint32_t send_bg = can_send ? (send_hov ? pal->act : pal->sky) : pal->hover;
    uint32_t send_fg = can_send ? (send_hov ? pal->on_act : 0xFF38170Au) : pal->dim;
    uint32_t send_bd = can_send ? (send_hov ? pal->act : pal->sky) : pal->line;
    dp_ui_draw_notched_box(band, W, BH, lay.send_x, lay.btn_y + oy + send_dy, lay.send_w, lay.btn_h, send_bg, send_bd, 2);
    if (ui->keyed && foc_send) {
      dp_ui_draw_outline(band, W, BH, lay.send_x, lay.btn_y + oy + send_dy, lay.send_w, lay.btn_h, 4, 2, pal->blue);
    }
    int rw = dp_font_measure(DP_FONT_15, "Send report");
    dp_font_draw(band, W, BH, lay.send_x + (lay.send_w - rw) / 2,
                 text_y(lay.btn_y + oy + send_dy, lay.btn_h, DP_FONT_15), DP_FONT_15, send_fg, "Send report");

    dp_font_draw_wrapped(band, W, BH, lay.list_x, lay.promise_y + oy, lay.list_w, 0, 4,
                         DP_FONT_13_5, pal->dim, DP_REPORT_PROMISE);

    if (ui->note[0]) {
      dp_font_draw_wrapped(band, W, BH, lay.list_x, lay.note_y + oy, lay.list_w, 2, 4,
                           DP_FONT_13_5, ui->note_is_error ? pal->err : pal->ok, ui->note);
    } else if (!can_send) {
      dp_font_draw_clipped(band, W, BH, lay.list_x, text_y(lay.note_y + oy, SUB_LINE, DP_FONT_13_5),
                           lay.list_w, DP_FONT_13_5, pal->dim, DP_REPORT_TOO_SHORT_MSG);
    }

    dp_ui_fade_apply(&ui->fade_buf, dst, W, H, lay.x0 - 4, lay.band_y, lay.cw + 8, BH, fade_top, fade_bot);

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
    if (ui->keyed && foc_back) {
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

int dp_report_ui_step_input(
  dp_report_ui *ui,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked
) {
  if (!ui) return DP_REPORT_ACT_NONE;
  if (mouse_x >= 0 && mouse_y >= 0) {
    ui->hover_x = mouse_x;
    ui->hover_y = mouse_y;
  }
  if (ui_keys) ui->keyed = 1;
  if (mouse_clicked) ui->keyed = 0;

  report_layout lay;
  compute_layout(ui, &lay);
  clamp_scroll(ui, &lay);

  int mouse_moved = (mouse_x != ui->prev_mouse_x || mouse_y != ui->prev_mouse_y);
  ui->prev_mouse_x = mouse_x;
  ui->prev_mouse_y = mouse_y;

  if (ui_keys & DP_UI_BACK) return DP_REPORT_ACT_BACK;
  if (ui_keys & DP_UI_THEME) return DP_REPORT_ACT_THEME;
  if (ui_keys & DP_UI_SOUND) return DP_REPORT_ACT_SOUND;

  if ((mouse_moved || mouse_clicked) && mouse_x >= 0 && mouse_y >= 0) {
    if (point_in_box(mouse_x, mouse_y, lay.status.x, lay.status.y, lay.status.w, lay.status.h)) {
      if (mouse_clicked) return DP_REPORT_ACT_SOUND;
    } else if (point_in_box(mouse_x, mouse_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h)) {
      ui->focus = FOCUS_BACK;
      if (mouse_clicked) return DP_REPORT_ACT_BACK;
    } else if (mouse_y >= lay.band_y && mouse_y < lay.band_y + lay.band_h) {
      int py = mouse_y - lay.band_y + ui->scroll_top;
      for (int i = 0; i < (int)DP_REPORT_REASON_COUNT; i++) {
        int ry = lay.list_y + i * (lay.row_h + 2);
        if (point_in_box(mouse_x, py, lay.list_x, ry, lay.list_w, lay.row_h)) {
          ui->focus = FOCUS_REASON_BASE + i;
          if (mouse_clicked) {
            ui->reason = (dp_report_reason)i;
            dp_report_ui_set_note(ui, "", 0);
          }
          return DP_REPORT_ACT_NONE;
        }
      }
      if (point_in_box(mouse_x, py, lay.save_x, lay.btn_y, lay.save_w, lay.btn_h)) {
        ui->focus = FOCUS_SAVE_FILE;
        if (mouse_clicked) return DP_REPORT_ACT_SAVE_FILE;
      } else if (point_in_box(mouse_x, py, lay.send_x, lay.btn_y, lay.send_w, lay.btn_h)) {
        ui->focus = FOCUS_SEND;
        if (mouse_clicked) return DP_REPORT_ACT_SEND;
      }
    }
  }

  if (ui_keys & DP_UI_UP) {
    if (ui->focus >= FOCUS_SAVE_FILE) ui->focus = (int)DP_REPORT_REASON_COUNT - 1;
    else ui->focus = (ui->focus + REPORT_FOCUS_COUNT - 1) % REPORT_FOCUS_COUNT;
    show_focus(ui, &lay);
    return DP_REPORT_ACT_NONE;
  }
  if (ui_keys & DP_UI_DOWN) {
    if (ui->focus >= FOCUS_SAVE_FILE) ui->focus = 0;
    else ui->focus = (ui->focus + 1) % REPORT_FOCUS_COUNT;
    show_focus(ui, &lay);
    return DP_REPORT_ACT_NONE;
  }
  if (ui_keys & DP_UI_LEFT) {
    if (ui->focus > FOCUS_SAVE_FILE && ui->focus <= FOCUS_BACK) ui->focus--;
    else if (ui->focus == FOCUS_SAVE_FILE) ui->focus = FOCUS_BACK;
    show_focus(ui, &lay);
    return DP_REPORT_ACT_NONE;
  }
  if ((ui_keys & DP_UI_RIGHT) || (ui_keys & DP_UI_NEXT_PANE)) {
    if (ui->focus >= FOCUS_SAVE_FILE && ui->focus < FOCUS_BACK) ui->focus++;
    else if (ui->focus == FOCUS_BACK) ui->focus = FOCUS_SAVE_FILE;
    show_focus(ui, &lay);
    return DP_REPORT_ACT_NONE;
  }
  if (ui_keys & DP_UI_ACTIVATE) {
    if (ui->focus >= 0 && ui->focus < (int)DP_REPORT_REASON_COUNT) {
      ui->reason = (dp_report_reason)ui->focus;
      dp_report_ui_set_note(ui, "", 0);
      return DP_REPORT_ACT_NONE;
    }
    if (ui->focus == FOCUS_SAVE_FILE) return DP_REPORT_ACT_SAVE_FILE;
    if (ui->focus == FOCUS_SEND) return DP_REPORT_ACT_SEND;
    if (ui->focus == FOCUS_BACK) return DP_REPORT_ACT_BACK;
  }
  return DP_REPORT_ACT_NONE;
}

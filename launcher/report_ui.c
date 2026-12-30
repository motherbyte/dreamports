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
#include "canvas.h"
#include "font.h"
#include "tokens.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  FOCUS_SAVE_TOGGLE = -1,
  FOCUS_REASON_BASE = 0,
  FOCUS_SAVE_FILE = DP_REPORT_REASON_COUNT,
  FOCUS_SEND = DP_REPORT_REASON_COUNT + 1,
  FOCUS_BACK = DP_REPORT_REASON_COUNT + 2,
  FOCUS_OPEN_FOLDER = DP_REPORT_REASON_COUNT + 3,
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
  int compact_card;
  int card_y, card_h;
  int save_row_y, save_row_h;
  int sum_y;
  int prompt_y;
  int list_y;
  int row_h;
  int list_h;
  int btn_y, btn_h;
  int save_x, save_w;
  int send_x, send_w;
  int has_open_folder;
  int folder_x, folder_y, folder_w, folder_h;
  int promise_y;
  int note_y;
  int content_h;
  int max_scroll;
  int corner_y, corner_h, back_x, back_w;
  dp_ui_status_box status;
} report_layout;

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

static void recompute_payload_estimate(dp_report_ui *ui) {
  if (!ui) return;
  uint32_t est = 320u + ui->last_input_count * 7u;
  if (ui->can_toggle_save && ui->include_save && ui->last_save_bytes > 0u) {
    uint32_t packed = ui->last_save_bytes / 3u;
    if (packed < 64u) packed = 64u;
    if (packed > ui->last_save_bytes) packed = ui->last_save_bytes;
    est += packed;
  }
  ui->est_payload_bytes = est;
}

static void format_payload_badge(uint32_t bytes, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  if (bytes < 1024u) {
    snprintf(out, out_sz, "~%u B", (unsigned)bytes);
  } else {
    uint32_t kib = (bytes + 512u) / 1024u;
    if (kib < 1u) kib = 1u;
    snprintf(out, out_sz, "~%u KiB", (unsigned)kib);
  }
}

static void format_summary(dp_report_ui *ui) {
  if (!ui) return;
  recompute_payload_estimate(ui);
  uint64_t frames = ui->last_frames;
  unsigned secs = (unsigned)((frames + 30u) / 60u);
  const char *title = ui->last_title[0] ? ui->last_title : "Last session";
  char pbadge[24];
  format_payload_badge(ui->est_payload_bytes, pbadge, sizeof pbadge);
  snprintf(ui->summary_shown, sizeof ui->summary_shown, "%s  \xC2\xB7  %us  \xC2\xB7  %u input%s  \xC2\xB7  %s",
           title, secs, (unsigned)ui->last_input_count, ui->last_input_count == 1u ? "" : "s", pbadge);
}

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
    dp_canvas_close(ui->dyn_pixels);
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
#define REPORT_PROMPT_COMPACT "What went wrong?"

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

static void emit_sound(dp_report_ui *ui, int snd) {
  if (ui) ui->last_sound = snd;
}

static void sync_scroll_external(dp_report_ui *ui) {
  if (!ui) return;
  if (ui->scroll_top != ui->scroll_last_top) {
    ui->scroll_vis = (double)ui->scroll_top;
    ui->scroll_last_top = ui->scroll_top;
  }
}

static void set_scroll_target(dp_report_ui *ui, int next, int instant) {
  if (!ui) return;
  ui->scroll_top = next;
  ui->scroll_last_top = next;
  if (instant || !ui->animate_scroll || ui->view_anim.motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)next;
  }
}

static int current_draw_scroll(dp_report_ui *ui, int max_scroll) {
  sync_scroll_external(ui);
  if (ui->scroll_top < 0) set_scroll_target(ui, 0, 1);
  if (ui->scroll_top > max_scroll) set_scroll_target(ui, max_scroll, 1);
  if (!ui->animate_scroll || ui->view_anim.motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)ui->scroll_top;
    return ui->scroll_top;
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

/* Draws a 14x14 circular pixel radio button (distinct from Setup's square checkbox). */
static void draw_pixel_radio(
  uint32_t *fb,
  int fw,
  int fh,
  int x,
  int y,
  int checked,
  const dp_theme_palette *pal
) {
  uint32_t ring = checked ? pal->blue : pal->dim;
  /* Outer 14x14 pixel circle fill */
  dp_ui_fill_rect(fb, fw, fh, x + 4, y + 0,  6,  2, ring);
  dp_ui_fill_rect(fb, fw, fh, x + 2, y + 2, 10,  2, ring);
  dp_ui_fill_rect(fb, fw, fh, x + 0, y + 4, 14,  6, ring);
  dp_ui_fill_rect(fb, fw, fh, x + 2, y + 10, 10, 2, ring);
  dp_ui_fill_rect(fb, fw, fh, x + 4, y + 12,  6, 2, ring);
  /* Inner 10x10 pixel circle punch-out */
  dp_ui_fill_rect(fb, fw, fh, x + 4, y + 2,  6, 10, pal->paper);
  dp_ui_fill_rect(fb, fw, fh, x + 2, y + 4, 10,  6, pal->paper);
  if (checked) {
    /* Centered 6x6 circular pixel dot */
    dp_ui_fill_rect(fb, fw, fh, x + 5, y + 4, 4, 6, pal->blue);
    dp_ui_fill_rect(fb, fw, fh, x + 4, y + 5, 6, 4, pal->blue);
  }
}

static void compute_layout(const dp_report_ui *ui, report_layout *lay) {
  int w = (ui && ui->vp_w > 0) ? ui->vp_w : DP_REPORT_UI_WIDTH;
  int h = (ui && ui->vp_h > 0) ? ui->vp_h : DP_REPORT_UI_HEIGHT;
  memset(lay, 0, sizeof *lay);
  lay->w = w;
  lay->h = h;

  int narrow = w < DP_TOK_BP_NARROW_W;
  int phone = w <= DP_TOK_BP_PHONE_W;
  int compact = h < DP_TOK_BP_LANDSCAPE_H;
  int compact_card = (h <= 420) ? 1 : 0;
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
  lay->compact_card = compact_card;

  if (compact_card) {
    /* Compact <=420px card keeps Save/Send spanning screen y=308..342 at 640x400 */
    lay->title_y = 10;
    lay->card_y = 44;
    lay->card_h = 54;
    lay->sum_y = lay->card_y + 4;
    lay->save_row_y = lay->card_y + 28;
    lay->save_row_h = 24;
    lay->prompt_y = lay->card_y + lay->card_h + 4;
    lay->list_y = 122;
    lay->row_h = 28;
    lay->list_h = (int)DP_REPORT_REASON_COUNT * lay->row_h + ((int)DP_REPORT_REASON_COUNT - 1) * 2;
    lay->btn_y = lay->list_y + lay->list_h + 12; /* band 252 -> screen 308..342 at 640x400 */
    lay->btn_h = 34;
  } else {
    lay->title_y = compact ? 12 : (phone ? 22 : 30);
    lay->card_y = lay->title_y + TITLE_LINE + (compact ? 8 : 14);
    int meta_lines = report_lines(ui ? ui->summary_shown : "", lay->list_w - 32, sub_gap());
    if (meta_lines > 2) meta_lines = 2;
    lay->sum_y = lay->card_y + 34;
    int top_part_h = 10 + 20 + 4 + meta_lines * SUB_LINE + 10;
    lay->save_row_y = lay->card_y + top_part_h + 1;
    lay->save_row_h = 40;
    lay->card_h = top_part_h + 1 + lay->save_row_h;

    int prompt_n = report_lines(REPORT_PROMPT, lay->cw, sub_gap());
    lay->prompt_y = lay->card_y + lay->card_h + (compact ? 8 : DP_TOK_SECTION_GAP);
    lay->list_y = lay->prompt_y + prompt_n * SUB_LINE + (compact ? 6 : DP_TOK_SECTION_GAP);

    lay->row_h = compact ? 30 : DP_TOK_BTN_H;
    if (phone && !compact && lay->row_h < DP_TOK_TOUCH_BTN_MIN_H) lay->row_h = DP_TOK_TOUCH_BTN_MIN_H;
    lay->list_h = (int)DP_REPORT_REASON_COUNT * lay->row_h + ((int)DP_REPORT_REASON_COUNT - 1) * 2;

    lay->btn_y = lay->list_y + lay->list_h + (compact ? DP_TOK_ITEM_GAP : 20);
    lay->btn_h = compact ? 34 : 42;
    if (phone && !compact && lay->btn_h < DP_TOK_TOUCH_BTN_MIN_H) lay->btn_h = DP_TOK_TOUCH_BTN_MIN_H;
  }

  int bw = (lay->list_w - 14) / 2;
  if (bw > 240) bw = 240;
  lay->save_x = lay->list_x;
  lay->save_w = bw;
  lay->send_x = lay->list_x + bw + 14;
  lay->send_w = bw;

  lay->has_open_folder = (ui && ui->saved_folder[0] != '\0') ? 1 : 0;
  int after_btns_y = lay->btn_y + lay->btn_h;
  if (lay->has_open_folder) {
    lay->folder_y = after_btns_y + 12;
    lay->folder_h = 42;
    lay->folder_x = lay->list_x;
    int fw = dp_font_measure(DP_FONT_15, "Open reports folder") + 40;
    if (fw > lay->list_w) fw = lay->list_w;
    lay->folder_w = fw;
    after_btns_y = lay->folder_y + lay->folder_h;
  }

  lay->promise_y = after_btns_y + (compact ? DP_TOK_ITEM_GAP : 18);
  /* what a report sends is read whole: two lines on a wide window, more on a phone */
  int line_step = dp_font_line_height(DP_FONT_13_5) + 4;
  int promise_n = report_lines(DP_REPORT_PROMISE, lay->list_w, 4);
  lay->note_y = lay->promise_y + promise_n * line_step + 12;

  const char *note_txt = (ui && ui->note[0]) ? ui->note : ((ui && !ui->can_send) ? DP_REPORT_TOO_SHORT_MSG : "");
  int note_lines = note_txt[0] ? report_lines(note_txt, lay->list_w, 4) : 1;
  int note_h = note_lines * line_step;
  if (note_h < 32) note_h = 32;

  int pad_bottom = (w >= 700) ? DP_TOK_COL_PAD_PHONE_X : DP_TOK_COL_PAD_X;
  lay->content_h = lay->note_y + note_h + pad_bottom;
  lay->max_scroll = lay->content_h - lay->band_h;
  if (lay->max_scroll < 0) lay->max_scroll = 0;

  lay->corner_h = DP_TOK_CORNER_H;
  lay->corner_y = h - lay->bot_h + (lay->bot_h - lay->corner_h) / 2;
  lay->back_x = DP_TOK_COL_PAD_NARROW_X;
  lay->back_w = dp_ui_corner_width_for(DP_HINT_BACK, imode);
  dp_ui_status_layout_for(w, lay->top_h, ui ? ui->pad_connected : 0, imode, &lay->status);
}

static void clamp_scroll(dp_report_ui *ui, const report_layout *lay);

/* a key that moves to a reason keeps its row in sight; one that moves to the buttons shows the end, with what a report
   sends written under them */
static void show_focus(dp_report_ui *ui, const report_layout *lay) {
  sync_scroll_external(ui);
  int next = ui->scroll_top;
  if (ui->focus <= FOCUS_REASON_BASE) {
    next = 0;
  } else if (ui->focus >= FOCUS_SAVE_FILE) {
    next = lay->max_scroll;
  } else if (ui->focus > 0 && ui->focus < (int)DP_REPORT_REASON_COUNT) {
    int top = lay->list_y + ui->focus * (lay->row_h + 2) - 12;
    int bottom = top + lay->row_h + 24;
    if (top < next) next = top;
    else if (bottom > next + lay->band_h) next = bottom - lay->band_h;
  }
  if (next < 0) next = 0;
  if (next > lay->max_scroll) next = lay->max_scroll;
  set_scroll_target(ui, next, 0);
}

static void clamp_scroll(dp_report_ui *ui, const report_layout *lay) {
  sync_scroll_external(ui);
  ui->max_scroll = lay->max_scroll;
  if (ui->scroll_top < 0) set_scroll_target(ui, 0, 1);
  if (ui->scroll_top > lay->max_scroll) set_scroll_target(ui, lay->max_scroll, 1);
}

void dp_report_ui_init(dp_report_ui *ui, int in_session) {
  if (!ui) return;
  memset(ui, 0, sizeof *ui);
  ui->reason = DP_REPORT_REASON_LOOKED;
  ui->focus = 0;
  ui->action_col = 0;
  ui->in_session = in_session ? 1 : 0;
  ui->can_send = 1;
  ui->sending = 0;
  ui->report_sent = 0;
  ui->prev_mouse_x = -1;
  ui->prev_mouse_y = -1;
  ui->mouse_seen = 0;
  ui->hover_x = -1;
  ui->hover_y = -1;
  ui->last_sound = -1;
  ui->theme_pref = DP_THEME_SYSTEM;
  ui->theme_mode = DP_THEME_MODE_LIGHT;
  ui->logo_pose = DP_LOGO_POSE_LEAP;
  ui->logo_colour = DP_LOGO_COLOUR_DEEP;
  snprintf(ui->last_title, sizeof ui->last_title, "Last session");
  format_summary(ui);
}

void dp_report_ui_free(dp_report_ui *ui) {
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
  set_scroll_target(ui, next, 1);
  return 1;
}

int dp_report_ui_scroll_wheel(dp_report_ui *ui, int wheel_y) {
  if (!ui || wheel_y == 0) return 0;
  report_layout lay;
  compute_layout(ui, &lay);
  clamp_scroll(ui, &lay);
  if (lay.max_scroll <= 0) return 0;
  int dy = wheel_y < 0 ? WHEEL_STEP : -WHEEL_STEP;
  int next = ui->scroll_top + dy;
  if (next < 0) next = 0;
  if (next > lay.max_scroll) next = lay.max_scroll;
  if (next == ui->scroll_top) return 0;
  set_scroll_target(ui, next, 0);
  return 1;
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

void dp_report_ui_set_note_kind(dp_report_ui *ui, const char *note, int kind) {
  if (!ui) return;
  snprintf(ui->note, sizeof ui->note, "%s", note ? note : "");
  if (kind < 0) kind = 0;
  if (kind > 2) kind = 2;
  ui->note_kind = kind;
  ui->note_is_error = (kind == 2) ? 1 : 0;
}

void dp_report_ui_set_note(dp_report_ui *ui, const char *note, int is_error) {
  if (!ui) return;
  const char *txt = note ? note : "";
  int kind = 0;
  if (is_error) {
    kind = 2;
  } else if (txt[0]) {
    int looks_ok = (strstr(txt, "Saved") != NULL || strstr(txt, "saved") != NULL ||
                    strstr(txt, "Sent") != NULL || strstr(txt, "sent") != NULL) &&
                   strstr(txt, "Sending") == NULL && strstr(txt, "sending") == NULL;
    kind = looks_ok ? 1 : 0;
  }
  dp_report_ui_set_note_kind(ui, txt, kind);
}

void dp_report_ui_set_send_state(dp_report_ui *ui, int can_send, int sending, int sent) {
  if (!ui) return;
  ui->can_send = can_send ? 1 : 0;
  ui->sending = sending ? 1 : 0;
  ui->report_sent = sent ? 1 : 0;
}

void dp_report_ui_sync_session(dp_report_ui *ui, const dp_report_session *session) {
  if (!ui) return;
  ui->last_frames = session ? session->frames : 0u;
  ui->last_input_count = session ? session->change_count : 0u;
  int attached = (session && session->save_attached != 0 && session->initial_save != NULL && session->initial_save_size > 0u) ? 1 : 0;
  ui->last_has_save = attached;
  ui->last_save_bytes = attached ? session->initial_save_size : 0u;
  ui->last_kept_save = (session && session->kept_save) ? 1 : 0;
  if (session && session->omitted_save_bytes > 0u) {
    ui->save_omitted_bytes = session->omitted_save_bytes;
  }
  int prev_can = ui->can_toggle_save;
  ui->can_toggle_save = attached;
  if (!attached) {
    ui->include_save = 0;
    if (ui->focus == FOCUS_SAVE_TOGGLE) ui->focus = FOCUS_REASON_BASE;
  } else if (!ui->session_synced || !prev_can) {
    ui->include_save = 1;
  }
  snprintf(ui->last_title, sizeof ui->last_title, "%s",
           (session && session->game_title[0]) ? session->game_title : "Last session");
  ui->can_send = (ui->last_frames >= DP_REPORT_FEWEST_FRAMES) ? 1 : 0;
  ui->session_synced = 1;
  format_summary(ui);
}

void dp_report_ui_set_save_omitted_bytes(dp_report_ui *ui, uint64_t omitted_bytes) {
  if (!ui) return;
  ui->save_omitted_bytes = omitted_bytes;
  if (omitted_bytes > 0u) {
    ui->can_toggle_save = 0;
    ui->include_save = 0;
    if (ui->focus == FOCUS_SAVE_TOGGLE) ui->focus = FOCUS_REASON_BASE;
  }
  format_summary(ui);
}

int dp_report_ui_include_save(const dp_report_ui *ui) {
  return (ui && ui->can_toggle_save && ui->include_save) ? 1 : 0;
}

void dp_report_ui_set_saved_folder(dp_report_ui *ui, const char *folder_path) {
  if (!ui) return;
  snprintf(ui->saved_folder, sizeof ui->saved_folder, "%s", folder_path ? folder_path : "");
  if (!ui->saved_folder[0] && ui->focus == FOCUS_OPEN_FOLDER) {
    ui->focus = FOCUS_SAVE_FILE;
  }
}

int dp_report_ui_is_animating(const dp_report_ui *ui) {
  if (!ui) return 0;
  if (ui->view_anim.phase == 1 || ui->view_anim.phase == 2) return 1;
  if (ui->animate_scroll && ui->view_anim.motion != DP_MOTION_CALM &&
      abs_d(ui->scroll_vis - (double)ui->scroll_top) > 0.5) {
    return 1;
  }
  return 0;
}

void dp_report_ui_set_keyed(dp_report_ui *ui, int keyed) {
  if (!ui) return;
  ui->keyed = keyed ? 1 : 0;
}

int dp_report_ui_take_sound(dp_report_ui *ui) {
  if (!ui) return -1;
  int snd = ui->last_sound;
  ui->last_sound = -1;
  return snd;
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
  ui->animate_scroll = (motion != DP_MOTION_CALM) ? 1 : 0;
  dp_ui_view_anim_begin_open(&ui->view_anim, underlay, w, h, motion);
}

void dp_report_ui_begin_close(dp_report_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  dp_ui_view_anim_begin_close(&ui->view_anim, motion);
}

void dp_report_ui_tick(dp_report_ui *ui, uint32_t dt_ms) {
  if (!ui) return;
  dp_ui_view_anim_tick(&ui->view_anim, dt_ms);
  sync_scroll_external(ui);
  step_smooth_scroll(&ui->scroll_vis, ui->scroll_top, dt_ms, !ui->animate_scroll || ui->view_anim.motion == DP_MOTION_CALM);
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
  (void)dp_canvas_begin(fb, W, H);
  dp_report_ui_sync_session(ui, session);
  report_layout lay;
  compute_layout(ui, &lay);
  clamp_scroll(ui, &lay);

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

    dp_font_draw(band, W, BH, lay.x0, text_y(lay.title_y + oy, TITLE_LINE, DP_FONT_24),
                 DP_FONT_24, pal->ink, "Report a problem");

    /* Unified "Included in this report" notched card + integrated "Include starting save" toggle */
    dp_ui_draw_notched_box(band, W, BH, lay.list_x, lay.card_y + oy, lay.list_w, lay.card_h,
                           pal->hover, pal->line, 2);
    char pbadge[24];
    format_payload_badge(ui->est_payload_bytes, pbadge, sizeof pbadge);
    if (lay.compact_card) {
      dp_font_draw_clipped(band, W, BH, lay.list_x + 12, text_y(lay.sum_y + oy, 20, DP_FONT_12_5),
                           lay.list_w - 24, DP_FONT_12_5, pal->dim, ui->summary_shown);
      dp_ui_fill_rect(band, W, BH, lay.list_x, lay.save_row_y - 1 + oy, lay.list_w, 1, pal->line);
    } else {
      int hdr_y = lay.card_y + 10 + oy;
      int pill_w = dp_font_measure(DP_FONT_11_5, pbadge) + 14;
      int pill_x = lay.list_x + lay.list_w - 14 - pill_w;
      dp_font_draw_clipped(band, W, BH, lay.list_x + 14, text_y(hdr_y, 20, DP_FONT_13_5_BOLD),
                           pill_x - (lay.list_x + 14) - 8, DP_FONT_13_5_BOLD, pal->ink, "Included in this report");
      dp_ui_draw_notched_box(band, W, BH, pill_x + 1, hdr_y + 2, pill_w - 2, 16, pal->chip, pal->chip, 1);
      dp_font_draw(band, W, BH, pill_x + 7, text_y(hdr_y + 1, 18, DP_FONT_11_5), DP_FONT_11_5, pal->on_chip, pbadge);

      unsigned secs = (unsigned)((ui->last_frames + 30u) / 60u);
      char meta_line[320];
      snprintf(meta_line, sizeof meta_line, "%s  \xC2\xB7  %us  \xC2\xB7  %u input%s",
               ui->last_title[0] ? ui->last_title : "Last session",
               secs, (unsigned)ui->last_input_count, ui->last_input_count == 1u ? "" : "s");
      dp_font_draw_wrapped(band, W, BH, lay.list_x + 14, text_y(lay.sum_y + oy, SUB_LINE, DP_FONT_13_5),
                           lay.list_w - 28, 2, sub_gap(), DP_FONT_13_5, pal->dim, meta_line);
      dp_ui_fill_rect(band, W, BH, lay.list_x, lay.save_row_y - 1 + oy, lay.list_w, 1, pal->line);
    }

    {
      int sr_hov = ui->can_toggle_save &&
                   point_in_box(hx, hy, lay.list_x, lay.save_row_y, lay.list_w, lay.save_row_h);
      if (sr_hov) {
        dp_ui_fill_rect(band, W, BH, lay.list_x, lay.save_row_y + oy, lay.list_w, lay.save_row_h, pal->paper);
      }
      if (ui->keyed && ui->focus == FOCUS_SAVE_TOGGLE && ui->can_toggle_save) {
        dp_ui_draw_outline(band, W, BH, lay.list_x + 2, lay.save_row_y + oy + 2,
                           lay.list_w - 4, lay.save_row_h - 4, 0, DP_TOK_FOCUS_THICK, pal->focus);
      }
      int sw_x = lay.list_x + lay.list_w - 14 - (DP_TOK_SWITCH_W + 4);
      int sw_y = lay.save_row_y + oy + (lay.save_row_h - (DP_TOK_SWITCH_H + 4)) / 2;
      int pad_l = lay.compact_card ? 12 : 14;
      dp_font_style lbl_f = lay.compact_card ? DP_FONT_13_5 : DP_FONT_14;
      int right_lim = sw_x - 10;
      if (!ui->can_toggle_save) {
        const char *why = (ui->save_omitted_bytes > 0u || ui->last_kept_save) ? "Too large (> 128 KiB)" : "No save";
        int ww = dp_font_measure(DP_FONT_12_5, why);
        int wx = sw_x - 10 - ww;
        if (wx > lay.list_x + pad_l + 110) {
          dp_font_draw(band, W, BH, wx, text_y(lay.save_row_y + oy, lay.save_row_h, DP_FONT_12_5),
                       DP_FONT_12_5, pal->dim, why);
          right_lim = wx - 8;
        }
      }
      int lbl_w = right_lim - (lay.list_x + pad_l);
      if (lbl_w < 60) lbl_w = 60;
      dp_font_draw_clipped(band, W, BH, lay.list_x + pad_l, text_y(lay.save_row_y + oy, lay.save_row_h, lbl_f),
                           lbl_w, lbl_f, ui->can_toggle_save ? pal->ink : pal->dim, "Include starting save");
      dp_ui_draw_switch_ex(band, W, BH, sw_x, sw_y,
                           ui->can_toggle_save && ui->include_save,
                           sr_hov, !ui->can_toggle_save, 0x52505356u, pal);
    }

    if (lay.compact_card) {
      dp_font_draw_clipped(band, W, BH, lay.x0, text_y(lay.prompt_y + oy, 18, DP_FONT_13_5),
                           lay.cw, DP_FONT_13_5, pal->ink, REPORT_PROMPT_COMPACT);
    } else {
      dp_font_draw_wrapped(band, W, BH, lay.x0, text_y(lay.prompt_y + oy, SUB_LINE, DP_FONT_13_5), lay.cw, 0, sub_gap(),
                           DP_FONT_13_5, pal->ink, REPORT_PROMPT);
    }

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
        dp_ui_draw_outline(band, W, BH, lay.list_x + 2, ry + oy + 2, lay.list_w - 4, lay.row_h - 4,
                           0, DP_TOK_FOCUS_THICK, pal->focus);
      }

      int rbx = lay.list_x + 16;
      int rby = ry + oy + (lay.row_h - 14) / 2;
      draw_pixel_radio(band, W, BH, rbx, rby, checked, pal);

      dp_font_draw_clipped(band, W, BH, rbx + 26, text_y(ry + oy, lay.row_h, DP_FONT_15),
                           lay.list_w - 56, DP_FONT_15, pal->ink, dp_report_reason_label((dp_report_reason)i));
    }

    int send_live = (ui->can_send && !ui->sending && !ui->report_sent);
    int foc_save = (ui->focus == FOCUS_SAVE_FILE);
    int foc_send = (ui->focus == FOCUS_SEND);
    int foc_back = (ui->focus == FOCUS_BACK);

    int save_hov = point_in_box(hx, hy, lay.save_x, lay.btn_y, lay.save_w, lay.btn_h);
    int save_dy = (save_hov && ui->mouse_down) ? 2 : 0;
    draw_outer_notched(band, W, BH, lay.save_x, lay.btn_y + oy + save_dy, lay.save_w, lay.btn_h,
                       save_hov ? pal->hover : pal->paper,
                       save_hov ? pal->blue : pal->line);
    if (ui->keyed && foc_save) {
      dp_ui_draw_outline(band, W, BH, lay.save_x, lay.btn_y + oy + save_dy, lay.save_w, lay.btn_h,
                         DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
    }
    int sw = dp_font_measure(DP_FONT_15, "Save as file");
    dp_font_draw(band, W, BH, lay.save_x + (lay.save_w - sw) / 2,
                 text_y(lay.btn_y + oy + save_dy, lay.btn_h, DP_FONT_15), DP_FONT_15, pal->ink, "Save as file");

    int send_hov = point_in_box(hx, hy, lay.send_x, lay.btn_y, lay.send_w, lay.btn_h);
    int send_dy = (send_hov && send_live && ui->mouse_down) ? 2 : 0;
    uint32_t send_bg = send_live ? (send_hov ? pal->act : pal->sky) : pal->hover;
    uint32_t send_fg = send_live ? (send_hov ? pal->on_act : DP_TOK_ON_SKY) : pal->dim;
    uint32_t send_bd = send_live ? (send_hov ? pal->act : pal->sky) : pal->line;
    draw_outer_notched(band, W, BH, lay.send_x, lay.btn_y + oy + send_dy, lay.send_w, lay.btn_h, send_bg, send_bd);
    if (ui->keyed && foc_send) {
      dp_ui_draw_outline(band, W, BH, lay.send_x, lay.btn_y + oy + send_dy, lay.send_w, lay.btn_h,
                         DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
    }
    const char *send_lbl = ui->sending ? "Sending..." : (ui->report_sent ? "Report sent" : "Send report");
    int rw = dp_font_measure(DP_FONT_15, send_lbl);
    dp_font_draw(band, W, BH, lay.send_x + (lay.send_w - rw) / 2,
                 text_y(lay.btn_y + oy + send_dy, lay.btn_h, DP_FONT_15), DP_FONT_15, send_fg, send_lbl);

    if (lay.has_open_folder) {
      int fhov = point_in_box(hx, hy, lay.folder_x, lay.folder_y, lay.folder_w, lay.folder_h);
      int fdy = (fhov && ui->mouse_down) ? 2 : 0;
      draw_outer_notched(band, W, BH, lay.folder_x, lay.folder_y + oy + fdy, lay.folder_w, lay.folder_h,
                         fhov ? pal->hover : pal->paper, fhov ? pal->blue : pal->line);
      if (ui->keyed && ui->focus == FOCUS_OPEN_FOLDER) {
        dp_ui_draw_outline(band, W, BH, lay.folder_x, lay.folder_y + oy + fdy, lay.folder_w, lay.folder_h,
                           DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
      }
      const char *flbl = "Open reports folder";
      int flw = dp_font_measure(DP_FONT_15, flbl);
      dp_font_draw_clipped(band, W, BH, lay.folder_x + (lay.folder_w > flw ? (lay.folder_w - flw) / 2 : 12),
                           text_y(lay.folder_y + oy + fdy, lay.folder_h, DP_FONT_15),
                           lay.folder_w - 16, DP_FONT_15, pal->ink, flbl);
    }

    dp_font_draw_wrapped(band, W, BH, lay.list_x, lay.promise_y + oy, lay.list_w, 0, 4,
                         DP_FONT_13_5, pal->dim, DP_REPORT_PROMISE);

    if (ui->note[0]) {
      uint32_t ncol = (ui->note_kind == 2) ? pal->err : ((ui->note_kind == 1) ? pal->ok : pal->dim);
      dp_font_draw_wrapped(band, W, BH, lay.list_x, lay.note_y + oy, lay.list_w, 0, 4,
                           DP_FONT_13_5, ncol, ui->note);
    } else if (!ui->can_send) {
      dp_font_draw_wrapped(band, W, BH, lay.list_x, lay.note_y + oy, lay.list_w, 0, 4,
                           DP_FONT_13_5, pal->dim, DP_REPORT_TOO_SHORT_MSG);
    }

    dp_ui_fade_apply(&ui->fade_buf, dst, W, H, lay.x0 - 4, lay.band_y, lay.cw + 8, BH, fade_top, fade_bot);

    /* Bottom-left ViewBar corner */
    int back_hov = point_in_box(ui->hover_x, ui->hover_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h);
    int back_dy = (back_hov && ui->mouse_down) ? 2 : 0;
    dp_ui_draw_corner_for(dst, W, H, lay.back_x, lay.corner_y + back_dy, lay.back_w, lay.corner_h,
                          DP_HINT_BACK, ui->input_mode, DP_ICON_BACK, pal->ink, back_hov, pal->line, pal);
    if (ui->keyed && foc_back) {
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
  }

  if (out_frame) {
    out_frame->pixels = fb;
    out_frame->width = W;
    out_frame->height = H;
    out_frame->stride_pixels = W;
  }
}

int dp_report_ui_step_input_for(
  dp_report_ui *ui,
  const dp_report_session *session,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked
) {
  if (!ui) return DP_REPORT_ACT_NONE;
  if (session) dp_report_ui_sync_session(ui, session);
  return dp_report_ui_step_input(ui, ui_keys, mouse_x, mouse_y, mouse_clicked);
}

int dp_report_ui_step_input(
  dp_report_ui *ui,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked
) {
  if (!ui) return DP_REPORT_ACT_NONE;
  if (ui->view_anim.phase == 2 || ui->view_anim.phase == 3) return DP_REPORT_ACT_NONE;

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

  report_layout lay;
  compute_layout(ui, &lay);
  clamp_scroll(ui, &lay);

  if (ui_keys & DP_UI_BACK) return DP_REPORT_ACT_BACK;
  if (ui_keys & DP_UI_THEME) return DP_REPORT_ACT_THEME;
  if (ui_keys & DP_UI_SOUND) return DP_REPORT_ACT_SOUND;

  int draw_scroll = current_draw_scroll(ui, lay.max_scroll);

  if (mouse_clicked && mouse_valid) {
    if (point_in_box(mouse_x, mouse_y, lay.status.x, lay.status.y, lay.status.w, lay.status.h)) {
      return DP_REPORT_ACT_SOUND;
    } else if (point_in_box(mouse_x, mouse_y, lay.back_x, lay.corner_y, lay.back_w, lay.corner_h)) {
      ui->focus = FOCUS_BACK;
      return DP_REPORT_ACT_BACK;
    } else if (mouse_y >= lay.band_y && mouse_y < lay.band_y + lay.band_h) {
      int py = mouse_y - lay.band_y + draw_scroll;
      if (point_in_box(mouse_x, py, lay.list_x, lay.save_row_y, lay.list_w, lay.save_row_h)) {
        if (ui->can_toggle_save) {
          ui->focus = FOCUS_SAVE_TOGGLE;
          ui->include_save = !ui->include_save;
          format_summary(ui);
          emit_sound(ui, DP_UI_SND_TICK);
          return DP_REPORT_ACT_TOGGLE_SAVE;
        }
        emit_sound(ui, DP_UI_SND_EMPTY);
        return DP_REPORT_ACT_NONE;
      }
      for (int i = 0; i < (int)DP_REPORT_REASON_COUNT; i++) {
        int ry = lay.list_y + i * (lay.row_h + 2);
        if (point_in_box(mouse_x, py, lay.list_x, ry, lay.list_w, lay.row_h)) {
          ui->focus = FOCUS_REASON_BASE + i;
          ui->reason = (dp_report_reason)i;
          dp_report_ui_set_note(ui, "", 0);
          emit_sound(ui, DP_UI_SND_TICK);
          return DP_REPORT_ACT_NONE;
        }
      }
      if (point_in_box(mouse_x, py, lay.save_x, lay.btn_y, lay.save_w, lay.btn_h)) {
        ui->focus = FOCUS_SAVE_FILE;
        ui->action_col = 0;
        return DP_REPORT_ACT_SAVE_FILE;
      } else if (point_in_box(mouse_x, py, lay.send_x, lay.btn_y, lay.send_w, lay.btn_h)) {
        ui->focus = FOCUS_SEND;
        ui->action_col = 1;
        if (!ui->can_send || ui->sending || ui->report_sent) {
          emit_sound(ui, DP_UI_SND_EMPTY);
          return DP_REPORT_ACT_NONE;
        }
        return DP_REPORT_ACT_SEND;
      } else if (lay.has_open_folder &&
                 point_in_box(mouse_x, py, lay.folder_x, lay.folder_y, lay.folder_w, lay.folder_h)) {
        ui->focus = FOCUS_OPEN_FOLDER;
        emit_sound(ui, DP_UI_SND_OPEN);
        return DP_REPORT_ACT_OPEN_FOLDER;
      }
    }
  }

  if (ui_keys & DP_UI_HOME) {
    int prev = ui->focus;
    ui->focus = FOCUS_REASON_BASE;
    show_focus(ui, &lay);
    emit_sound(ui, ui->focus != prev ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
    return DP_REPORT_ACT_NONE;
  }
  if (ui_keys & DP_UI_END) {
    int prev = ui->focus;
    ui->focus = FOCUS_BACK;
    show_focus(ui, &lay);
    emit_sound(ui, ui->focus != prev ? DP_UI_SND_MOVE : DP_UI_SND_EDGE);
    return DP_REPORT_ACT_NONE;
  }
  if (ui_keys & DP_UI_UP) {
    if (ui->focus == FOCUS_SAVE_TOGGLE) {
      ui->focus = FOCUS_BACK;
    } else if (ui->focus == FOCUS_REASON_BASE) {
      ui->focus = ui->can_toggle_save ? FOCUS_SAVE_TOGGLE : FOCUS_BACK;
    } else if (ui->focus > FOCUS_REASON_BASE && ui->focus < (int)DP_REPORT_REASON_COUNT) {
      ui->focus--;
    } else if (ui->focus == FOCUS_SAVE_FILE || ui->focus == FOCUS_SEND) {
      ui->focus = (int)DP_REPORT_REASON_COUNT - 1;
    } else if (ui->focus == FOCUS_OPEN_FOLDER) {
      ui->focus = ui->action_col ? FOCUS_SEND : FOCUS_SAVE_FILE;
    } else { /* FOCUS_BACK */
      ui->focus = lay.has_open_folder ? FOCUS_OPEN_FOLDER : (ui->action_col ? FOCUS_SEND : FOCUS_SAVE_FILE);
    }
    emit_sound(ui, DP_UI_SND_MOVE);
    show_focus(ui, &lay);
    return DP_REPORT_ACT_NONE;
  }
  if (ui_keys & DP_UI_DOWN) {
    if (ui->focus == FOCUS_SAVE_TOGGLE) {
      ui->focus = FOCUS_REASON_BASE;
    } else if (ui->focus >= FOCUS_REASON_BASE && ui->focus < (int)DP_REPORT_REASON_COUNT - 1) {
      ui->focus++;
    } else if (ui->focus == (int)DP_REPORT_REASON_COUNT - 1) {
      ui->focus = ui->action_col ? FOCUS_SEND : FOCUS_SAVE_FILE;
    } else if (ui->focus == FOCUS_SAVE_FILE || ui->focus == FOCUS_SEND) {
      ui->focus = lay.has_open_folder ? FOCUS_OPEN_FOLDER : FOCUS_BACK;
    } else if (ui->focus == FOCUS_OPEN_FOLDER) {
      ui->focus = FOCUS_BACK;
    } else { /* FOCUS_BACK */
      ui->focus = FOCUS_REASON_BASE;
    }
    emit_sound(ui, DP_UI_SND_MOVE);
    show_focus(ui, &lay);
    return DP_REPORT_ACT_NONE;
  }
  if (ui_keys & DP_UI_LEFT) {
    if (ui->focus == FOCUS_SAVE_TOGGLE && ui->can_toggle_save) {
      if (ui->include_save) {
        ui->include_save = 0;
        format_summary(ui);
        emit_sound(ui, DP_UI_SND_TICK);
        return DP_REPORT_ACT_TOGGLE_SAVE;
      }
      emit_sound(ui, DP_UI_SND_EDGE);
    } else if (ui->focus == FOCUS_SEND) {
      ui->focus = FOCUS_SAVE_FILE;
      ui->action_col = 0;
      emit_sound(ui, DP_UI_SND_MOVE);
      show_focus(ui, &lay);
    } else if (ui->focus == FOCUS_OPEN_FOLDER) {
      ui->focus = FOCUS_SEND;
      ui->action_col = 1;
      emit_sound(ui, DP_UI_SND_MOVE);
      show_focus(ui, &lay);
    } else {
      emit_sound(ui, DP_UI_SND_EDGE);
    }
    return DP_REPORT_ACT_NONE;
  }
  if (ui_keys & DP_UI_RIGHT) {
    if (ui->focus == FOCUS_SAVE_TOGGLE && ui->can_toggle_save) {
      if (!ui->include_save) {
        ui->include_save = 1;
        format_summary(ui);
        emit_sound(ui, DP_UI_SND_TICK);
        return DP_REPORT_ACT_TOGGLE_SAVE;
      }
      emit_sound(ui, DP_UI_SND_EDGE);
    } else if (ui->focus == FOCUS_SAVE_FILE) {
      ui->focus = FOCUS_SEND;
      ui->action_col = 1;
      emit_sound(ui, DP_UI_SND_MOVE);
      show_focus(ui, &lay);
    } else if (ui->focus == FOCUS_SEND && lay.has_open_folder) {
      ui->focus = FOCUS_OPEN_FOLDER;
      emit_sound(ui, DP_UI_SND_MOVE);
      show_focus(ui, &lay);
    } else {
      emit_sound(ui, DP_UI_SND_EDGE);
    }
    return DP_REPORT_ACT_NONE;
  }
  if (ui_keys & DP_UI_NEXT_PANE) {
    if (ui->focus == FOCUS_SAVE_FILE) {
      ui->focus = FOCUS_SEND;
      ui->action_col = 1;
      emit_sound(ui, DP_UI_SND_MOVE);
    } else if (ui->focus == FOCUS_SEND) {
      ui->focus = FOCUS_SAVE_FILE;
      ui->action_col = 0;
      emit_sound(ui, DP_UI_SND_MOVE);
    } else {
      emit_sound(ui, DP_UI_SND_EDGE);
    }
    show_focus(ui, &lay);
    return DP_REPORT_ACT_NONE;
  }
  if (ui_keys & DP_UI_ACTIVATE) {
    if (ui->focus == FOCUS_SAVE_TOGGLE) {
      if (ui->can_toggle_save) {
        ui->include_save = !ui->include_save;
        format_summary(ui);
        emit_sound(ui, DP_UI_SND_TICK);
        return DP_REPORT_ACT_TOGGLE_SAVE;
      }
      emit_sound(ui, DP_UI_SND_EMPTY);
      return DP_REPORT_ACT_NONE;
    }
    if (ui->focus >= 0 && ui->focus < (int)DP_REPORT_REASON_COUNT) {
      ui->reason = (dp_report_reason)ui->focus;
      dp_report_ui_set_note(ui, "", 0);
      emit_sound(ui, DP_UI_SND_TICK);
      return DP_REPORT_ACT_NONE;
    }
    if (ui->focus == FOCUS_SAVE_FILE) return DP_REPORT_ACT_SAVE_FILE;
    if (ui->focus == FOCUS_SEND) {
      if (!ui->can_send || ui->sending || ui->report_sent) {
        emit_sound(ui, DP_UI_SND_EMPTY);
        return DP_REPORT_ACT_NONE;
      }
      return DP_REPORT_ACT_SEND;
    }
    if (ui->focus == FOCUS_OPEN_FOLDER && lay.has_open_folder) {
      emit_sound(ui, DP_UI_SND_OPEN);
      return DP_REPORT_ACT_OPEN_FOLDER;
    }
    if (ui->focus == FOCUS_BACK) return DP_REPORT_ACT_BACK;
  }
  return DP_REPORT_ACT_NONE;
}

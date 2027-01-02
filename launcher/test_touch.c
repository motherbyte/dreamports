/*
 * Standalone unit tests for Android touch controls (touch_ui.c), button opacity
 * profile/settings integration, and Android HTTPS callback bridging (net.c).
 *
 * SPDX-License-Identifier: MIT
 */

#include "net.h"
#include "profile.h"
#include "settings_ui.h"
#include "touch_ui.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t *g_rgba = NULL;
static int g_rgba_w = 0;
static int g_rgba_h = 0;

static void alloc_fb(int w, int h, uint32_t fill) {
  free(g_rgba);
  g_rgba = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
  assert(g_rgba != NULL);
  g_rgba_w = w;
  g_rgba_h = h;
  for (int i = 0; i < w * h; i++) g_rgba[i] = fill;
}

static uint32_t px_at(int x, int y) {
  assert(x >= 0 && x < g_rgba_w && y >= 0 && y < g_rgba_h);
  return g_rgba[y * g_rgba_w + x];
}

static int rects_overlap_chk(const dp_touch_rect *a, const dp_touch_rect *b) {
  return a->x < b->x + b->w && a->x + a->w > b->x &&
         a->y < b->y + b->h && a->y + a->h > b->y;
}

static void test_modes_and_visibility(void) {
  dp_touch_mode m = DP_TOUCH_MODE_OFF;
  assert(dp_touch_parse_mode("auto", &m) && m == DP_TOUCH_MODE_AUTO);
  assert(dp_touch_parse_mode("ON", &m) && m == DP_TOUCH_MODE_ON);
  assert(dp_touch_parse_mode("off", &m) && m == DP_TOUCH_MODE_OFF);
  assert(!dp_touch_parse_mode("maybe", &m));

  assert(strcmp(dp_touch_mode_name(DP_TOUCH_MODE_AUTO), "auto") == 0);
  assert(strcmp(dp_touch_mode_name(DP_TOUCH_MODE_ON), "on") == 0);
  assert(strcmp(dp_touch_mode_name(DP_TOUCH_MODE_OFF), "off") == 0);

  assert(dp_touch_clamp_opacity(0) == DP_TOUCH_OPACITY_DEFAULT);
  assert(dp_touch_clamp_opacity(15) == 20);
  assert(dp_touch_clamp_opacity(63) == 65);
  assert(dp_touch_clamp_opacity(60) == 60);
  assert(dp_touch_clamp_opacity(140) == 100);

  /* Auto mode visibility rules match kit/gba/ui/touch.js */
  assert(dp_touch_ui_should_show(DP_TOUCH_MODE_OFF, 1, 1, 0) == 0);
  assert(dp_touch_ui_should_show(DP_TOUCH_MODE_ON, 0, 0, 1) == 1);
  assert(dp_touch_ui_should_show(DP_TOUCH_MODE_AUTO, 0, 0, 0) == 0);
  assert(dp_touch_ui_should_show(DP_TOUCH_MODE_AUTO, 0, 1, 0) == 1);
  assert(dp_touch_ui_should_show(DP_TOUCH_MODE_AUTO, 1, 0, 0) == 1);
  assert(dp_touch_ui_should_show(DP_TOUCH_MODE_AUTO, 1, 1, 1) == 0);
}

static void test_layout_safe_area_and_portrait(void) {
  dp_touch_safe_area sa = { 24, 36, 12, 20 };
  dp_touch_layout lay;

  /* Portrait phone screen (e.g. 400x800 with 240x160 GBA game -> integer 1x fits inside room) */
  dp_touch_ui_compute_layout(400, 800, 1.0f, &sa, 240, 160, 1, &lay);
  assert(lay.portrait == 1);
  assert(lay.controls_visible == 1);
  assert(lay.pad_size >= 104 && lay.pad_size <= 148);
  assert(lay.menu_btn.x >= 14 + sa.left);
  assert(lay.menu_btn.y >= sa.top);
  assert(lay.game_rect.w >= 240 && lay.game_rect.w % 240 == 0);
  assert(lay.game_rect.h >= 160 && lay.game_rect.h % 160 == 0);
  assert(lay.game_rect.y >= lay.menu_btn.y + lay.menu_btn.h);
  assert(!rects_overlap_chk(&lay.game_rect, &lay.dpad));
  assert(!rects_overlap_chk(&lay.game_rect, &lay.shoulders_left));
  assert(!rects_overlap_chk(&lay.game_rect, &lay.face));
  assert(lay.dpad_covers == 0);
  assert(lay.face_covers == 0);

  /* Landscape phone screen (640x360): controls overlap fitted GBA canvas -> .covers = 1 */
  dp_touch_ui_compute_layout(640, 360, 1.0f, &sa, 240, 160, 1, &lay);
  assert(lay.portrait == 0);
  assert(lay.dpad_covers == 1);
  assert(lay.face_covers == 1);
  assert(lay.left_shoulders_covers == 1);
  assert(lay.right_shoulders_covers == 1);
}

static int is_rect(const dp_touch_rect *r, int x, int y, int w, int h) {
  return r->x == x && r->y == y && r->w == w && r->h == h;
}

/* The middle of a button in the window's pixels: where it's drawn, and where a finger goes for it. */
static float mid_x(const dp_touch_layout *lay, const dp_touch_rect *r) {
  return ((float)r->x + (float)r->w * 0.5f) * lay->scale;
}

static float mid_y(const dp_touch_layout *lay, const dp_touch_rect *r) {
  return ((float)r->y + (float)r->h * 0.5f) * lay->scale;
}

/* Where the system asks for nothing, a button's pixel is the window's, in a window of any size. */
static void test_layout_plain_screen(void) {
  dp_touch_safe_area sa = { 24, 36, 12, 20 };
  dp_touch_layout lay;
  dp_touch_ui_compute_layout(400, 800, 1.0f, &sa, 240, 160, 1, &lay);
  assert(lay.scale == 1.0f && lay.area_w == 400 && lay.area_h == 800 && lay.pad_size == 128);
  assert(is_rect(&lay.menu_btn, 28, 26, 44, 44));
  /* Portrait overlap clamp applies at k == 1.0f too so Face stays clear of Select/Start */
  assert(is_rect(&lay.dpad, 26, 636, 128, 128) && is_rect(&lay.face, 244, 636, 128, 128));
  assert(lay.face.x - (lay.select_btn.x + lay.select_btn.w) >= 8);
  assert(is_rect(&lay.y_btn, 284, 636, 49, 49) && is_rect(&lay.a_btn, 284, 715, 49, 49));
  assert(is_rect(&lay.lt_btn, 28, 592, 56, 26) && is_rect(&lay.rt_btn, 314, 592, 56, 26));
  assert(is_rect(&lay.select_btn, 164, 664, 72, 30) && is_rect(&lay.start_btn, 164, 710, 72, 30));
  assert(is_rect(&lay.game_rect, 80, 249, 240, 160));

  dp_touch_ui_compute_layout(3840, 2160, 1.0f, NULL, 240, 160, 1, &lay);
  assert(lay.scale == 1.0f && lay.area_w == 3840 && lay.area_h == 2160 && lay.pad_size == 148);
  /* In landscape, Menu sits cleanly below top-left Select so it never overlaps Select or the centered game */
  assert(is_rect(&lay.menu_btn, 16, 52, 44, 44) && is_rect(&lay.dpad, 14, 1998, 148, 148));
  assert(is_rect(&lay.select_btn, 14, 14, 72, 30) && is_rect(&lay.start_btn, 3754, 14, 72, 30));
}

/* A phone of 1080 by 2400 whose system asks for everything 2.625 times as large, 2.75 to the nearest quarter: its pad
   takes about 32% of the shorter side, as on the website, whichever way it's held. */
static void test_layout_dense_phone(void) {
  /* What's kept clear in the screen's pixels, and how far in that puts the buttons in their own: as on the website, the
     larger of it and their edge of 14 above and below, and both together at the sides. */
  static const struct { int w, h; dp_touch_safe_area sa, edge; int game_px; } on[] = {
    { 1080, 2400, { 0, 0, 0, 0 }, { 14, 14, 14, 14 }, 4 },
    { 1080, 2400, { 118, 55, 0, 0 }, { 43, 20, 14, 14 }, 4 },
    { 2400, 1080, { 0, 0, 0, 0 }, { 14, 14, 14, 14 }, 6 },
    { 2400, 1080, { 0, 55, 118, 0 }, { 14, 20, 57, 14 }, 6 },
    { 2400, 1080, { 0, 55, 0, 118 }, { 14, 20, 14, 57 }, 6 }
  };
  static const dp_pad_code CODES[10] = {
    DP_PAD_Y, DP_PAD_X, DP_PAD_B, DP_PAD_A, DP_PAD_LT, DP_PAD_LB, DP_PAD_RB, DP_PAD_RT, DP_PAD_BACK, DP_PAD_START
  };
  for (size_t i = 0u; i < sizeof on / sizeof *on; i++) {
    const dp_touch_safe_area *sa = &on[i].sa;
    dp_touch_layout lay;
    dp_touch_ui_compute_layout(on[i].w, on[i].h, 2.75f, sa, 240, 160, 1, &lay);
    assert(lay.scale == 2.75f && lay.win_w == on[i].w && lay.win_h == on[i].h);
    float pad = (float)lay.pad_size * lay.scale;
    assert(pad > 0.315f * 1080.0f && pad < 0.325f * 1080.0f);

    /* each button, with its frame, is on the screen and clear of the camera and of the system's bar */
    const dp_touch_rect *btns[12] = {
      &lay.y_btn, &lay.x_btn, &lay.b_btn, &lay.a_btn, &lay.lt_btn, &lay.lb_btn, &lay.rb_btn, &lay.rt_btn,
      &lay.select_btn, &lay.start_btn, &lay.menu_btn, &lay.dpad
    };
    for (int b = 0; b < 12; b++) {
      assert((float)btns[b]->x * lay.scale >= (float)sa->left && (float)btns[b]->y * lay.scale >= (float)sa->top);
      assert((float)(btns[b]->x + btns[b]->w) * lay.scale <= (float)(on[i].w - sa->right));
      assert((float)(btns[b]->y + btns[b]->h) * lay.scale <= (float)(on[i].h - sa->bottom));
    }
    /* and no further in than that takes */
    const dp_touch_safe_area *edge = &on[i].edge;
    if (lay.portrait) {
      assert(lay.menu_btn.x == edge->left + 2 && lay.menu_btn.y == edge->top + 2);
    } else {
      assert(lay.menu_btn.x == edge->left + 2 && lay.menu_btn.y == edge->top + 38);
      assert(lay.menu_btn.y >= lay.select_btn.y + lay.select_btn.h + 8);
      assert(lay.menu_btn.y + lay.menu_btn.h < lay.shoulders_left.y);
    }
    assert(lay.dpad.x == edge->left && lay.dpad.y + lay.dpad.h == lay.area_h - edge->bottom);
    assert(lay.face.x + lay.face.w == lay.area_w - edge->right && lay.face.y == lay.dpad.y);

    /* the game's picture keeps to whole pixels of the screen's own, as large as fits in what the buttons leave */
    const dp_touch_rect *gr = &lay.game_rect;
    assert(gr->w == 240 * on[i].game_px && gr->h == 160 * on[i].game_px);
    if (lay.portrait) {
      assert((float)gr->y >= (float)(lay.menu_btn.y + lay.menu_btn.h) * lay.scale);
      assert((float)(gr->y + gr->h) <= (float)lay.shoulders_left.y * lay.scale);
    }
    /* which the pad and the face buttons lie over only on its side, and only where the camera pushes them to */
    assert(lay.dpad_covers == (!lay.portrait && (float)(lay.dpad.x + lay.dpad.w) * lay.scale > (float)gr->x));
    assert(lay.face_covers == (!lay.portrait && (float)lay.face.x * lay.scale < (float)(gr->x + gr->w)));
    assert(lay.dpad_covers == (sa->left > 0) && lay.face_covers == (sa->right > 0));

    /* a finger in the middle of each presses that one alone */
    dp_touch_ui ui;
    dp_touch_ui_init(&ui, 60);
    for (int b = 0; b < 10; b++) {
      float x = mid_x(&lay, btns[b]), y = mid_y(&lay, btns[b]);
      dp_touch_ui_handle_pointer(&ui, &lay, 1u, x, y, DP_TOUCH_DOWN);
      assert(ui.held_pad_mask == 1u << CODES[b]);
      dp_touch_ui_handle_pointer(&ui, &lay, 1u, x, y, DP_TOUCH_UP);
      assert(ui.held_pad_mask == 0u);
    }
    float arm = (float)lay.dpad.w * 0.4f * lay.scale;
    dp_touch_ui_handle_pointer(&ui, &lay, 2u, mid_x(&lay, &lay.dpad) + arm, mid_y(&lay, &lay.dpad), DP_TOUCH_DOWN);
    assert(ui.held_pad_mask == 1u << DP_PAD_DPAD_RIGHT);
    dp_touch_ui_handle_pointer(&ui, &lay, 2u, mid_x(&lay, &lay.dpad), mid_y(&lay, &lay.dpad) - arm, DP_TOUCH_MOVE);
    assert(ui.held_pad_mask == 1u << DP_PAD_DPAD_UP);
    dp_touch_ui_handle_pointer(&ui, &lay, 2u, mid_x(&lay, &lay.dpad), mid_y(&lay, &lay.dpad), DP_TOUCH_UP);
    dp_touch_ui_handle_pointer(&ui, &lay, 3u, mid_x(&lay, &lay.menu_btn), mid_y(&lay, &lay.menu_btn), DP_TOUCH_DOWN);
    assert(ui.menu_held == 1 && ui.held_pad_mask == 0u);
    dp_touch_ui_handle_pointer(&ui, &lay, 3u, mid_x(&lay, &lay.menu_btn), mid_y(&lay, &lay.menu_btn), DP_TOUCH_UP);
    assert(ui.menu_pressed == 1);
    /* and one beside them presses nothing */
    dp_touch_ui_handle_pointer(&ui, &lay, 4u, (float)on[i].w * 0.5f, (float)on[i].h * 0.5f, DP_TOUCH_DOWN);
    assert(ui.held_pad_mask == 0u && ui.menu_held == 0);
  }

  /* a game with a screen of its own to touch is told where on it a finger is */
  dp_touch_layout lay;
  dp_touch_ui ui;
  dp_touch_ui_init(&ui, 60);
  dp_touch_ui_set_game(&ui, 256, 384, 1, 0, 192, 256, 192);
  dp_touch_ui_compute_layout(1080, 2400, 2.75f, NULL, 256, 384, 1, &lay);
  assert(lay.game_rect.w == 256 * 4 && lay.game_rect.h == 384 * 4);
  static const int AT[3][2] = { { 0, 0 }, { 100, 50 }, { 255, 191 } };
  for (int i = 0; i < 3; i++) {
    dp_touch_ui_handle_pointer(&ui, &lay, 5u, (float)lay.game_rect.x + ((float)AT[i][0] + 0.5f) * 4.0f,
                               (float)lay.game_rect.y + (192.0f + (float)AT[i][1] + 0.5f) * 4.0f,
                               i == 0 ? DP_TOUCH_DOWN : DP_TOUCH_MOVE);
    assert(ui.screen_touch_down == 1 && ui.screen_touch_x == AT[i][0] && ui.screen_touch_y == AT[i][1]);
  }

  /* and a window too small for buttons that large has smaller ones, down to the window's own pixels */
  dp_touch_ui_compute_layout(640, 480, 2.0f, NULL, 240, 160, 1, &lay);
  assert(lay.scale == 1.5f && !rects_overlap_chk(&lay.select_btn, &lay.shoulders_left));
  dp_touch_ui_compute_layout(1080, 2400, 3.5f, NULL, 240, 160, 1, &lay);
  assert(lay.scale == 3.25f && !rects_overlap_chk(&lay.select_btn, &lay.dpad) && !rects_overlap_chk(&lay.select_btn, &lay.face));
  dp_touch_ui_compute_layout(300, 300, 2.0f, NULL, 240, 160, 1, &lay);
  assert(lay.scale == 1.0f && lay.area_w == 300 && lay.area_h == 300);
}

/* A phone held upright that keeps a strip at each side for its own gestures, as Android does for going back: the pad and
   the face buttons stay as large, and stand clear of Select and Start. */
static void test_layout_side_strips(void) {
  /* the strips in the screen's pixels, and how far in the pad and the face buttons then stand, in their own */
  static const struct { int w, h; float step; int left, right, pad_in, face_in; } on[] = {
    { 1080, 2400, 2.75f, 79, 79, 27, 27 },
    { 1080, 2400, 2.75f, 105, 105, 27, 27 },
    { 1080, 2400, 2.75f, 79, 0, 27, 14 },
    { 1080, 2400, 2.75f, 0, 79, 14, 27 },
    { 1080, 2400, 2.75f, 22, 22, 22, 22 },
    { 720, 1600, 2.0f, 60, 60, 21, 21 },
    { 1080, 2400, 3.5f, 101, 101, 16, 16 },
    { 640, 1136, 2.0f, 60, 60, 14, 14 },   /* never nearer the edge than with no strips */
    { 2400, 1080, 2.75f, 79, 79, 43, 43 }, /* on its side Select isn't between them */
    { 990, 960, 2.75f, 110, 110, 54, 54 }
  };
  for (size_t i = 0u; i < sizeof on / sizeof *on; i++) {
    dp_touch_safe_area sa = { 0, 21, on[i].left, on[i].right };
    dp_touch_safe_area none = { 0, 21, 0, 0 };
    dp_touch_layout lay, plain;
    dp_touch_ui_compute_layout(on[i].w, on[i].h, on[i].step, &sa, 240, 160, 1, &lay);
    dp_touch_ui_compute_layout(on[i].w, on[i].h, on[i].step, &none, 240, 160, 1, &plain);
    assert(lay.pad_size == plain.pad_size && lay.scale == plain.scale);
    assert(lay.dpad.x == on[i].pad_in && lay.face.x + lay.face.w == lay.area_w - on[i].face_in);
    /* the shoulders go with them, Menu stays out of the strips, and the game's picture is where it was */
    assert(lay.shoulders_left.x == lay.dpad.x && lay.shoulders_right.x == lay.face.x);
    assert(lay.lt_btn.x - lay.dpad.x == plain.lt_btn.x - plain.dpad.x && lay.lb_btn.x - lay.dpad.x == plain.lb_btn.x - plain.dpad.x);
    assert(lay.rb_btn.x - lay.face.x == plain.rb_btn.x - plain.face.x && lay.rt_btn.x - lay.face.x == plain.rt_btn.x - plain.face.x);
    assert((float)(lay.menu_btn.x - 2) * lay.scale >= (float)on[i].left);
    assert(memcmp(&lay.game_rect, &plain.game_rect, sizeof lay.game_rect) == 0);
    if (!lay.portrait) continue;

    /* Select and Start are where they were too, with room on both sides */
    assert(memcmp(&lay.select_btn, &plain.select_btn, sizeof lay.select_btn) == 0);
    assert(memcmp(&lay.start_btn, &plain.start_btn, sizeof lay.start_btn) == 0);
    int gap = plain.select_btn.x - (plain.dpad.x + plain.dpad.w);
    if (gap > 8) gap = 8;
    assert(lay.select_btn.x - (lay.dpad.x + lay.dpad.w) >= gap && lay.x_btn.x - (lay.select_btn.x + lay.select_btn.w) >= gap);
    /* a finger at either end of Select and of Start presses that one alone, as do the pad's arm and the X beside them */
    const struct { float x, y; dp_pad_code code; } at[6] = {
      { (float)lay.select_btn.x + 1.0f, (float)lay.select_btn.y + 27.0f, DP_PAD_BACK },
      { (float)lay.select_btn.x + 71.0f, (float)lay.select_btn.y + 27.0f, DP_PAD_BACK },
      { (float)lay.start_btn.x + 1.0f, (float)lay.start_btn.y + 3.0f, DP_PAD_START },
      { (float)lay.start_btn.x + 71.0f, (float)lay.start_btn.y + 3.0f, DP_PAD_START },
      { (float)(lay.dpad.x + lay.dpad.w) - 1.0f, (float)lay.dpad.y + (float)lay.dpad.h * 0.5f, DP_PAD_DPAD_RIGHT },
      { (float)lay.x_btn.x + 1.0f, (float)lay.x_btn.y + (float)lay.x_btn.h * 0.5f, DP_PAD_X }
    };
    dp_touch_ui ui;
    dp_touch_ui_init(&ui, 60);
    for (int f = 0; f < 6; f++) {
      dp_touch_ui_handle_pointer(&ui, &lay, 1u, at[f].x * lay.scale, at[f].y * lay.scale, DP_TOUCH_DOWN);
      assert(ui.held_pad_mask == 1u << at[f].code);
      dp_touch_ui_handle_pointer(&ui, &lay, 1u, at[f].x * lay.scale, at[f].y * lay.scale, DP_TOUCH_UP);
    }
  }
}

/* A game that shows more than its original screen, under the buttons: that screen stays where it is and as large, and the
   rest reaches around it as far as there's room, on the screen's own pixels too. */
static void test_layout_wide_view(void) {
  /* the most a game shows, how much of it there's room for, how large each of its pixels is and where that lies */
  static const struct { int w, h; float step; int top, most_w, most_h, view_w, view_h, game_px; dp_touch_rect at; } on[] = {
    { 1080, 2400, 2.75f, 0, 480, 270, 270, 270, 4, { 0, 484, 1080, 1080 } },
    { 1080, 2400, 2.75f, 118, 480, 270, 270, 270, 4, { 0, 524, 1080, 1080 } },
    { 1080, 2400, 2.75f, 0, 480, 480, 270, 410, 4, { 0, 204, 1080, 1640 } },
    { 2400, 1080, 2.75f, 0, 480, 270, 400, 180, 6, { 0, 0, 2400, 1080 } },
    { 2400, 1080, 2.75f, 0, 368, 208, 368, 180, 6, { 96, 0, 2208, 1080 } },
    { 3840, 2160, 1.0f, 0, 480, 270, 294, 166, 13, { 9, 1, 3822, 2158 } }
  };
  for (size_t i = 0u; i < sizeof on / sizeof *on; i++) {
    dp_touch_safe_area sa = { on[i].top, 0, 0, 0 };
    dp_touch_layout plain;
    dp_touch_ui_compute_layout(on[i].w, on[i].h, on[i].step, &sa, 240, 160, 1, &plain);
    assert(memcmp(&plain.game_rect, &plain.screen_rect, sizeof plain.game_rect) == 0);
    int view_w = 0, view_h = 0;
    dp_touch_ui_view_size(&plain, 240, 160, on[i].most_w, on[i].most_h, &view_w, &view_h);
    assert(view_w == on[i].view_w && view_h == on[i].view_h);

    dp_touch_layout lay = plain;
    dp_touch_ui_place_view(&lay, view_w, view_h);
    const int px = on[i].game_px;
    const dp_touch_rect *gr = &lay.game_rect, *sr = &lay.screen_rect;
    assert(is_rect(gr, on[i].at.x, on[i].at.y, view_w * px, view_h * px) && gr->w == on[i].at.w && gr->h == on[i].at.h);
    assert(memcmp(sr, &plain.screen_rect, sizeof *sr) == 0 && sr->w == 240 * px && sr->h == 160 * px);
    assert(sr->x - gr->x == (view_w - 240) / 2 * px && sr->y - gr->y == (view_h - 160) / 2 * px);

    /* on its side it lies under every button, which they're drawn fainter for; upright it stays between them */
    const int over = !lay.portrait;
    assert(lay.dpad_covers == over && lay.face_covers == over && lay.left_shoulders_covers == over && lay.right_shoulders_covers == over);
    assert(lay.select_covers == over && lay.start_covers == over);
    assert(!plain.dpad_covers && !plain.face_covers && !plain.select_covers && !plain.start_covers);

    /* a game with nothing more to show has its original screen, and back to that all is as it was */
    dp_touch_ui_view_size(&plain, 240, 160, 240, 160, &view_w, &view_h);
    assert(view_w == 240 && view_h == 160);
    dp_touch_ui_place_view(&lay, view_w, view_h);
    assert(memcmp(&lay, &plain, sizeof lay) == 0);
  }

  /* where not even one pixel of the screen fits for each of the game's, the wider view keeps its shape all the same */
  dp_touch_layout lay;
  int view_w = 0, view_h = 0;
  dp_touch_ui_compute_layout(200, 420, 1.0f, NULL, 240, 160, 1, &lay);
  dp_touch_ui_view_size(&lay, 240, 160, 480, 270, &view_w, &view_h);
  dp_touch_ui_place_view(&lay, view_w, view_h);
  assert(view_w == 240 && view_h > 160 && lay.game_rect.w == 200);
  assert(abs(lay.game_rect.h * view_w - lay.game_rect.w * view_h) <= view_w);
  assert(lay.game_rect.y >= lay.room.y && lay.game_rect.y + lay.game_rect.h <= lay.room.y + lay.room.h);

  /* a finger on a screen of the game's own lands where it did, goes no further than its edge, and touches nothing on the
     rest beside it */
  dp_touch_ui ui;
  dp_touch_ui_init(&ui, 60);
  dp_touch_ui_set_game(&ui, 256, 384, 1, 0, 192, 256, 192);
  dp_touch_ui_compute_layout(2400, 1080, 2.75f, NULL, 256, 384, 1, &lay);
  dp_touch_ui_place_view(&lay, 384, 512);
  assert(is_rect(&lay.screen_rect, 944, 156, 512, 768) && is_rect(&lay.game_rect, 816, 28, 768, 1024));
  static const int AT[3][2] = { { 0, 0 }, { 100, 50 }, { 255, 191 } };
  for (int i = 0; i < 3; i++) {
    const float x = 944.0f + ((float)AT[i][0] + 0.5f) * 2.0f, y = 156.0f + (192.0f + (float)AT[i][1] + 0.5f) * 2.0f;
    dp_touch_ui_handle_pointer(&ui, &lay, 5u, x, y, DP_TOUCH_DOWN);
    assert(ui.screen_touch_down == 1 && ui.screen_touch_x == AT[i][0] && ui.screen_touch_y == AT[i][1]);
    dp_touch_ui_handle_pointer(&ui, &lay, 5u, 1500.0f, y, DP_TOUCH_MOVE);
    assert(ui.screen_touch_down == 1 && ui.screen_touch_x == 255 && ui.screen_touch_y == AT[i][1]);
    dp_touch_ui_handle_pointer(&ui, &lay, 5u, 1500.0f, y, DP_TOUCH_UP);
    dp_touch_ui_handle_pointer(&ui, &lay, 6u, i < 2 ? 930.0f : 1470.0f, y, DP_TOUCH_DOWN);
    assert(ui.screen_touch_down == 0);
    dp_touch_ui_handle_pointer(&ui, &lay, 6u, 930.0f, y, DP_TOUCH_UP);
  }
}

static void test_dpad_angles(void) {
  float pad = 120.0f;
  uint32_t b_right = 1u << DP_PAD_DPAD_RIGHT;
  uint32_t b_left = 1u << DP_PAD_DPAD_LEFT;
  uint32_t b_up = 1u << DP_PAD_DPAD_UP;
  uint32_t b_down = 1u << DP_PAD_DPAD_DOWN;

  /* 10% deadzone center = 12px */
  assert(dp_touch_eval_dpad(0.0f, 0.0f, pad) == 0u);
  assert(dp_touch_eval_dpad(8.0f, 6.0f, pad) == 0u);

  /* Pure cardinals */
  assert(dp_touch_eval_dpad(40.0f, 0.0f, pad) == b_right);
  assert(dp_touch_eval_dpad(-40.0f, 0.0f, pad) == b_left);
  assert(dp_touch_eval_dpad(0.0f, -40.0f, pad) == b_up);
  assert(dp_touch_eval_dpad(0.0f, 40.0f, pad) == b_down);

  /* 45-degree diagonals (30 < |a| < 60 -> hits BOTH adjacent cardinals) */
  assert(dp_touch_eval_dpad(30.0f, -30.0f, pad) == (b_right | b_up));
  assert(dp_touch_eval_dpad(30.0f, 30.0f, pad) == (b_right | b_down));
  assert(dp_touch_eval_dpad(-30.0f, -30.0f, pad) == (b_left | b_up));
  assert(dp_touch_eval_dpad(-30.0f, 30.0f, pad) == (b_left | b_down));
}

static void test_multitouch_combo_and_game_touch(void) {
  static const char *GBA_BTNS[] = {
    "A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L"
  };
  dp_console_controls cc;
  dp_controls_resolve(NULL, "gba", "Game Boy Advance", GBA_BTNS, 10u, &cc);

  dp_touch_ui ui;
  dp_touch_ui_init(&ui, 60);
  dp_touch_ui_set_game(&ui, 256, 384, 1, 0, 192, 256, 192);

  dp_touch_layout lay;
  dp_touch_ui_compute_layout(800, 480, 1.0f, NULL, 256, 384, 1, &lay);

  /* Simultaneous fingers: D-pad Up+Right, A face button, LB shoulder, and NDS lower screen */
  float dpx = (float)lay.dpad.x + (float)lay.dpad.w * 0.8f;
  float dpy = (float)lay.dpad.y + (float)lay.dpad.h * 0.2f;
  float ax = (float)lay.a_btn.x + (float)lay.a_btn.w * 0.5f;
  float ay = (float)lay.a_btn.y + (float)lay.a_btn.h * 0.5f;
  float lbx = (float)lay.lb_btn.x + (float)lay.lb_btn.w * 0.5f;
  float lby = (float)lay.lb_btn.y + (float)lay.lb_btn.h * 0.5f;
  float gs_x = (float)lay.game_rect.x + (float)lay.game_rect.w * 0.5f;
  float gs_y = (float)lay.game_rect.y + (float)lay.game_rect.h * 0.75f;

  dp_touch_ui_handle_pointer(&ui, &lay, 101u, dpx, dpy, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 102u, ax, ay, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 103u, lbx, lby, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 104u, gs_x, gs_y, DP_TOUCH_DOWN);

  dp_input in;
  memset(&in, 0, sizeof in);
  int menu = dp_touch_ui_step_input(&ui, &cc, &in);
  assert(menu == 0);
  assert((in.buttons & (1u << 0)) != 0u); /* A -> Xbox A/B mapped via GBA controls */
  assert((in.buttons & (1u << 4)) != 0u); /* RIGHT */
  assert((in.buttons & (1u << 6)) != 0u); /* UP */
  assert((in.buttons & (1u << 9)) != 0u); /* L -> LB */
  assert(in.touch_down == 1);
  assert(in.touch_x >= 120 && in.touch_x <= 136);
  assert(in.touch_y >= 90 && in.touch_y <= 102);

  /* Tapping outside lower screen (top NDS screen) must NOT trigger touch_down */
  dp_touch_ui_release_all(&ui);
  float top_y = (float)lay.game_rect.y + (float)lay.game_rect.h * 0.25f;
  dp_touch_ui_handle_pointer(&ui, &lay, 105u, gs_x, top_y, DP_TOUCH_DOWN);
  memset(&in, 0, sizeof in);
  (void)dp_touch_ui_step_input(&ui, &cc, &in);
  assert(in.touch_down == 0);

  /* Select held alone stays delayed during COMBO_WAIT (4 frames), then emits SELECT */
  dp_touch_ui_release_all(&ui);
  float sx = (float)lay.select_btn.x + (float)lay.select_btn.w * 0.5f;
  float sy = (float)lay.select_btn.y + (float)lay.select_btn.h * 0.5f;
  float stx = (float)lay.start_btn.x + (float)lay.start_btn.w * 0.5f;
  float sty = (float)lay.start_btn.y + (float)lay.start_btn.h * 0.5f;
  dp_touch_ui_handle_pointer(&ui, &lay, 201u, sx, sy, DP_TOUCH_DOWN);
  for (int f = 0; f < 4; f++) {
    memset(&in, 0, sizeof in);
    assert(dp_touch_ui_step_input(&ui, &cc, &in) == 0);
    assert((in.buttons & (1u << 2)) == 0u);
  }
  memset(&in, 0, sizeof in);
  assert(dp_touch_ui_step_input(&ui, &cc, &in) == 0);
  assert((in.buttons & (1u << 2)) != 0u);

  /* Select + Start together fires Menu edge once without leaking Select/Start */
  dp_touch_ui_release_all(&ui);
  dp_touch_ui_handle_pointer(&ui, &lay, 202u, sx, sy, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 203u, stx, sty, DP_TOUCH_DOWN);
  memset(&in, 0, sizeof in);
  assert(dp_touch_ui_step_input(&ui, &cc, &in) == 1);
  assert((in.buttons & ((1u << 2) | (1u << 3))) == 0u);
  memset(&in, 0, sizeof in);
  assert(dp_touch_ui_step_input(&ui, &cc, &in) == 0);

  /* A + B + Select + Start soft-reset must NOT trigger Menu */
  dp_touch_ui_release_all(&ui);
  float bx = (float)lay.b_btn.x + (float)lay.b_btn.w * 0.5f;
  float by = (float)lay.b_btn.y + (float)lay.b_btn.h * 0.5f;
  dp_touch_ui_handle_pointer(&ui, &lay, 301u, ax, ay, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 302u, bx, by, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 303u, sx, sy, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 304u, stx, sty, DP_TOUCH_DOWN);
  memset(&in, 0, sizeof in);
  assert(dp_touch_ui_step_input(&ui, &cc, &in) == 0);

  /* Corner Menu tap still fires even when gamepad hides game controls */
  dp_touch_ui_release_all(&ui);
  dp_touch_layout hid_lay;
  dp_touch_ui_compute_layout(800, 480, 1.0f, NULL, 256, 384, 0, &hid_lay);
  float mx = (float)hid_lay.menu_btn.x + 10.0f;
  float my = (float)hid_lay.menu_btn.y + 10.0f;
  dp_touch_ui_handle_pointer(&ui, &hid_lay, 401u, mx, my, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &hid_lay, 401u, mx, my, DP_TOUCH_UP);
  memset(&in, 0, sizeof in);
  assert(dp_touch_ui_step_input(&ui, &cc, &in) == 1);

  /* Default BTNS_GBA display order still emits GBA KEYINPUT bit positions */
  dp_console_controls gba_default;
  dp_controls_resolve(NULL, "gba", NULL, NULL, 0u, &gba_default);
  dp_touch_ui_release_all(&ui);
  dp_touch_ui_handle_pointer(&ui, &lay, 501u, dpx, dpy, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 502u, ax, ay, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 503u, lbx, lby, DP_TOUCH_DOWN);
  memset(&in, 0, sizeof in);
  assert(dp_touch_ui_step_input(&ui, &gba_default, &in) == 0);
  assert(in.buttons == ((1u << 0) | (1u << 4) | (1u << 6) | (1u << 9)));
}

static void test_render_palette_alpha_and_circles(void) {
  dp_touch_ui ui;
  dp_touch_ui_init(&ui, 100);
  dp_touch_layout lay;
  dp_touch_ui_compute_layout(400, 800, 1.0f, NULL, 240, 160, 1, &lay);

  /* Solid opaque canvas renders with uniform alpha per pixel (border never bleeds) */
  alloc_fb(400, 800, 0xFF000000u);
  dp_touch_ui_render_rgba(&ui, &lay, g_rgba, 400, 800);
  /* Outer corner of A button is trimmed cleanly by the 20-vertex stepped circle */
  uint32_t corner = px_at(lay.a_btn.x + lay.a_btn.w - 1, lay.a_btn.y + lay.a_btn.h - 1);
  assert(corner == 0xFF000000u);
  uint32_t frame_px = px_at(lay.a_btn.x + lay.a_btn.w / 2, lay.a_btn.y + 1);
  assert(frame_px == DP_TOUCH_COL_FRAME);

  /* Menu button uses opacity * 0.70 against black = 0.70 * channel */
  uint32_t menu_fill = px_at(lay.menu_btn.x + 2, lay.menu_btn.y + 8);
  uint32_t mr = menu_fill & 0xFFu;
  uint32_t expected_fill_r = ((DP_TOUCH_COL_FILL & 0xFFu) * 179u + 127u) / 255u;
  assert(mr >= expected_fill_r - 1u && mr <= expected_fill_r + 1u);

  /* Transparent overlay buffer (alpha=0 dst) gets straight alpha directly */
  ui.opacity = 60;
  alloc_fb(400, 800, 0x00000000u);
  dp_touch_ui_render_rgba(&ui, &lay, g_rgba, 400, 800);
  uint32_t dpad_border = px_at(lay.dpad.x + lay.dpad.w / 2, lay.dpad.y + 1);
  assert((dpad_border & 0x00FFFFFFu) == (DP_TOUCH_COL_FRAME & 0x00FFFFFFu));
  uint32_t alpha = dpad_border >> 24;
  assert(alpha >= 152u && alpha <= 154u); /* 60% of 255 = 153 */

  /* Landscape .covers scales alpha by 0.65 (60% * 0.65 = 39% -> ~99) */
  dp_touch_ui_compute_layout(640, 360, 1.0f, NULL, 240, 160, 1, &lay);
  assert(lay.dpad_covers == 1);
  alloc_fb(640, 360, 0x00000000u);
  dp_touch_ui_render_rgba(&ui, &lay, g_rgba, 640, 360);
  uint32_t cov_border = px_at(lay.dpad.x + lay.dpad.w / 2, lay.dpad.y + 1);
  uint32_t cov_alpha = cov_border >> 24;
  assert(cov_alpha >= 98u && cov_alpha <= 101u);

  /* Held A button uses held fill color #8fd1ff */
  ui.held_pad_mask = 1u << DP_PAD_A;
  alloc_fb(640, 360, 0x00000000u);
  dp_touch_ui_render_rgba(&ui, &lay, g_rgba, 640, 360);
  uint32_t held_px = px_at(lay.a_btn.x + lay.a_btn.w / 2, lay.a_btn.y + 5);
  assert((held_px & 0x00FFFFFFu) == (DP_TOUCH_COL_HELD & 0x00FFFFFFu));

  free(g_rgba);
  g_rgba = NULL;
}

static void test_profile_and_settings_row(void) {
  dp_profile *prof = (dp_profile *)calloc(1u, sizeof *prof);
  assert(prof != NULL);
  char err[256];
  char dir[256];
  snprintf(dir, sizeof dir, "%s", "/tmp/dp_touch_prof_test_unused");
#ifdef _WIN32
  snprintf(dir, sizeof dir, "%s", "dp_touch_prof_test_tmp");
#endif
  /* Only use in-memory/temp safe dir passed as argv[1] when given, otherwise test struct defaults & UI directly */
  dp_settings_ui *sui = (dp_settings_ui *)calloc(1u, sizeof *sui);
  assert(sui != NULL);
  dp_settings_ui_init(sui);
  dp_settings_view view;
  memset(&view, 0, sizeof view);
  view.volume = 1.0f;
  view.touch_opacity = 75;
  dp_frame f;
  dp_settings_ui_render(sui, &view, &f);
  assert(f.width == DP_SETTINGS_UI_WIDTH && f.height == DP_SETTINGS_UI_HEIGHT);

  /* Navigate to Button opacity (after Integer pixel scaling) */
  for (int i = 0; i < 11; i++) {
    assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  }
  assert(sui->focus == 11);
  assert(dp_settings_ui_step_input(sui, DP_UI_LEFT, -1, -1, 0) == DP_SETTINGS_ACT_TOUCH_OPACITY_DOWN);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_TOUCH_OPACITY_UP);

  /* Forget choices resets touch_opacity back to 60 */
  prof->settings.touch_opacity = 90;
  dp_profile_forget_choices(&prof->settings);
  assert(prof->settings.touch_opacity == 60);
  (void)err;
  (void)dir;
  dp_settings_ui_free(sui);
  free(sui);
  free(prof);
}

static char g_seen_url[512];
static char g_seen_method[16];
static int g_mock_calls = 0;

static char *alloc_copy(const char *s) {
  size_t len = strlen(s);
  char *out = (char *)malloc(len + 1u);
  assert(out != NULL);
  memcpy(out, s, len + 1u);
  return out;
}

static int mock_android_http(
  const dp_http_req *req,
  const char *full_url,
  size_t max_resp,
  dp_http_res *res,
  char *out_location,
  size_t loc_size,
  char *err,
  size_t err_size
) {
  (void)max_resp;
  (void)err;
  (void)err_size;
  g_mock_calls++;
  snprintf(g_seen_url, sizeof g_seen_url, "%s", full_url);
  snprintf(g_seen_method, sizeof g_seen_method, "%s", req->method);
  if (g_mock_calls == 1 && strcmp(req->method, "GET") == 0) {
    res->status_code = 302;
    res->body = alloc_copy("");
    res->body_len = 0u;
    snprintf(out_location, loc_size, "%s", "http://example.invalid/downgrade");
    return 1;
  }
  res->status_code = 200;
  res->body = alloc_copy("{\"ok\":true}");
  res->body_len = strlen(res->body);
  return 1;
}

static void test_android_http_hook(void) {
  dp_net_set_android_http_fn(mock_android_http);

  dp_http_req req;
  memset(&req, 0, sizeof req);
  req.method = "GET";
  req.server_url = "https://dreamports.net";
  req.path_query = "/api/v1/manifest.json";
  req.max_redirects = 2;

  dp_http_res res;
  char err[256] = { 0 };
  /* HTTPS -> HTTP redirect downgrade must STILL be refused even with Android hook */
  assert(dp_http_request(&req, &res, err, sizeof err) == 0);
  assert(strcmp(g_seen_url, "https://dreamports.net/api/v1/manifest.json") == 0);

  /* POST reaches mock cleanly */
  req.method = "POST";
  req.path_query = "/api/v1/sync";
  req.json_body = "{}";
  req.body_len = 2u;
  assert(dp_http_request(&req, &res, err, sizeof err) == 1);
  assert(res.status_code == 200);
  assert(strcmp(res.body, "{\"ok\":true}") == 0);
  dp_http_res_free(&res);

  dp_net_set_android_http_fn(NULL);
}

/* A finger that lands at 100, 100 and goes `n` times by `dx`, `dy`, `ms` milliseconds apart, a step after each: how far
   the rows went in all. */
static uint64_t g_ms;
static dp_touch_pull_news drag(dp_touch_pull *p, int n, float dx, float dy, uint64_t ms) {
  dp_touch_pull_news all = { 0, 0, 0, 0 }, one;
  dp_touch_pull_pointer(p, 3u, 100.0f, 100.0f, DP_TOUCH_DOWN, g_ms);
  for (int i = 0; i <= n; i++) {
    if (i > 0) {
      g_ms += ms;
      dp_touch_pull_pointer(p, 3u, 100.0f + dx * (float)i, 100.0f + dy * (float)i, DP_TOUCH_MOVE, g_ms);
    }
    dp_touch_pull_step(p, g_ms, &one);
    assert(one.landed == (i == 0));
    all.tapped += one.tapped;
    all.scroll_x += one.scroll_x;
    all.scroll_y += one.scroll_y;
  }
  return all;
}

static dp_touch_pull_news lift(dp_touch_pull *p, dp_touch_event_kind kind) {
  dp_touch_pull_news news;
  dp_touch_pull_pointer(p, 3u, p->x, p->y, kind, g_ms);
  dp_touch_pull_step(p, g_ms, &news);
  assert(!p->down);
  return news;
}

/* How far the rows still go by themselves, a step every `ms` milliseconds, and in how many of them. */
static int glide(dp_touch_pull *p, uint64_t ms, int *steps) {
  int far = 0, last = 1 << 20;
  *steps = 0;
  for (int i = 0; i < 4000; i++) {
    dp_touch_pull_news news;
    g_ms += ms;
    dp_touch_pull_step(p, g_ms, &news);
    assert(!news.landed && !news.tapped);
    assert(abs(news.scroll_y) <= last + 1); /* it only slows down */
    last = abs(news.scroll_y);
    far += news.scroll_y;
    if (news.scroll_y != 0) *steps = i + 1;
  }
  return far;
}

static void test_finger_on_a_menu(void) {
  dp_touch_pull p;
  dp_touch_pull_news news;
  int steps = 0;
  memset(&p, 0, sizeof p);
  g_ms = 1000u;

  /* it presses as it lifts, once, though it moved a little */
  news = drag(&p, 4, 1.4f, 1.4f, 16u);
  assert(!news.tapped && news.scroll_x == 0 && news.scroll_y == 0 && p.down);
  news = lift(&p, DP_TOUCH_UP);
  assert(news.tapped && news.scroll_y == 0);
  assert(p.from_x == 100.0f && p.from_y == 100.0f);
  assert(glide(&p, 16u, &steps) == 0);

  /* and not when the system takes the finger away */
  (void)drag(&p, 0, 0.0f, 0.0f, 16u);
  assert(!lift(&p, DP_TOUCH_CANCEL).tapped);

  /* further than that it's a pull: the rows go as far as it does past those first pixels, in whole pixels that lose
     nothing, and it presses nothing. One that stood still at the end leaves them there. */
  for (int up = 0; up < 2; up++) {
    news = drag(&p, 250, 0.0f, up ? -0.4f : 0.4f, 16u);
    assert(!news.tapped && news.scroll_x == 0 && abs(news.scroll_y - (up ? 92 : -92)) <= 1);
    g_ms += 60u;
    assert(!lift(&p, DP_TOUCH_UP).tapped);
    assert(glide(&p, 16u, &steps) == 0);
  }

  /* as fast as it had been going */
  news = drag(&p, 10, 0.0f, -8.0f, 16u);
  assert(news.scroll_y == 72);
  g_ms += 60u;
  assert(!lift(&p, DP_TOUCH_UP).tapped);
  assert(glide(&p, 16u, &steps) == 0);

  /* nearly straight is straight, and in between it goes both ways, unless nothing goes sideways */
  news = drag(&p, 10, 3.0f, -7.0f, 16u);
  assert(news.scroll_x == 0 && news.scroll_y > 55);
  (void)lift(&p, DP_TOUCH_CANCEL);
  assert(glide(&p, 16u, &steps) == 0);
  news = drag(&p, 10, -7.0f, 3.0f, 16u);
  assert(news.scroll_x > 55 && news.scroll_y == 0);
  (void)lift(&p, DP_TOUCH_CANCEL);
  news = drag(&p, 10, -5.0f, -5.0f, 16u);
  assert(news.scroll_x > 40 && news.scroll_x == news.scroll_y);
  dp_touch_pull_upright(&p);
  dp_touch_pull_pointer(&p, 3u, 0.0f, 40.0f, DP_TOUCH_MOVE, g_ms);
  dp_touch_pull_step(&p, g_ms, &news);
  assert(news.scroll_x == 0 && news.scroll_y > 0);
  (void)lift(&p, DP_TOUCH_CANCEL);

  /* let go while moving, they glide on: from half a pixel in a millisecond about 156, whatever the steps are */
  for (int k = 0; k < 3; k++) {
    news = drag(&p, 10, 0.0f, -8.0f, 16u);
    assert(news.scroll_y == 72);
    assert(!lift(&p, DP_TOUCH_UP).tapped);
    const int far = glide(&p, k == 0 ? 4u : k == 1 ? 16u : 40u, &steps);
    assert(far >= 153 && far <= 158);
    assert(steps > 10);
  }

  /* and never faster than 6 pixels in a millisecond, however fast it went */
  (void)drag(&p, 10, 0.0f, -300.0f, 16u);
  (void)lift(&p, DP_TOUCH_UP);
  assert(abs(glide(&p, 16u, &steps) - 1943) <= 3);

  /* one put on them stops them where they are and presses nothing, but pulls on from there */
  (void)drag(&p, 10, 0.0f, -8.0f, 16u);
  (void)lift(&p, DP_TOUCH_UP);
  g_ms += 32u;
  dp_touch_pull_step(&p, g_ms, &news);
  assert(news.scroll_y > 10);
  news = drag(&p, 0, 0.0f, 0.0f, 16u);
  assert(news.scroll_y == 0);
  assert(!lift(&p, DP_TOUCH_UP).tapped);
  assert(glide(&p, 16u, &steps) == 0);
  (void)drag(&p, 10, 0.0f, -8.0f, 16u);
  (void)lift(&p, DP_TOUCH_UP);
  news = drag(&p, 10, 0.0f, 8.0f, 16u);
  assert(news.scroll_y <= -70);
  (void)lift(&p, DP_TOUCH_UP);

  /* they stop at their end, after which a tap is a tap */
  dp_touch_pull_stop(&p);
  (void)drag(&p, 0, 0.0f, 0.0f, 16u);
  assert(lift(&p, DP_TOUCH_UP).tapped);

  /* on something it moves itself it scrolls nothing, then or after, and a tap on that is still one */
  dp_touch_pull_pointer(&p, 3u, 100.0f, 100.0f, DP_TOUCH_DOWN, g_ms);
  dp_touch_pull_hold(&p);
  for (int i = 1; i <= 10; i++) {
    g_ms += 16u;
    dp_touch_pull_pointer(&p, 3u, 100.0f, 100.0f - 8.0f * (float)i, DP_TOUCH_MOVE, g_ms);
    dp_touch_pull_step(&p, g_ms, &news);
    assert(news.scroll_x == 0 && news.scroll_y == 0);
  }
  assert(!lift(&p, DP_TOUCH_UP).tapped);
  assert(glide(&p, 16u, &steps) == 0);
  dp_touch_pull_pointer(&p, 3u, 100.0f, 100.0f, DP_TOUCH_DOWN, g_ms);
  dp_touch_pull_hold(&p);
  assert(lift(&p, DP_TOUCH_UP).tapped);

  /* a second finger moves nothing, and makes it no tap */
  dp_touch_pull_pointer(&p, 3u, 100.0f, 100.0f, DP_TOUCH_DOWN, g_ms);
  dp_touch_pull_pointer(&p, 4u, 50.0f, 50.0f, DP_TOUCH_DOWN, g_ms);
  dp_touch_pull_pointer(&p, 4u, 50.0f, 150.0f, DP_TOUCH_MOVE, g_ms);
  dp_touch_pull_pointer(&p, 4u, 50.0f, 150.0f, DP_TOUCH_UP, g_ms);
  dp_touch_pull_step(&p, g_ms, &news);
  assert(p.down && !news.tapped && news.scroll_y == 0);
  assert(!lift(&p, DP_TOUCH_UP).tapped);

  /* a tap and the next finger, both between two steps, are both told */
  dp_touch_pull_pointer(&p, 3u, 100.0f, 100.0f, DP_TOUCH_DOWN, g_ms);
  dp_touch_pull_pointer(&p, 3u, 100.0f, 100.0f, DP_TOUCH_UP, g_ms);
  dp_touch_pull_pointer(&p, 5u, 20.0f, 30.0f, DP_TOUCH_DOWN, g_ms);
  dp_touch_pull_step(&p, g_ms, &news);
  assert(news.tapped && news.landed && p.down && p.from_x == 20.0f);
}

static void test_face_button_thumb_roll(void) {
  static const struct { int w, h; float step; } modes[] = {
    { 800, 480, 1.0f },
    { 1080, 2400, 2.75f }
  };
  for (size_t m = 0u; m < sizeof modes / sizeof modes[0]; m++) {
    dp_touch_layout lay;
    dp_touch_ui_compute_layout(modes[m].w, modes[m].h, modes[m].step, NULL, 240, 160, 1, &lay);
    dp_touch_ui ui;
    dp_touch_ui_init(&ui, 60);

    float bx = mid_x(&lay, &lay.b_btn), by = mid_y(&lay, &lay.b_btn);
    float ax = mid_x(&lay, &lay.a_btn), ay = mid_y(&lay, &lay.a_btn);
    float xx = mid_x(&lay, &lay.x_btn), xy = mid_y(&lay, &lay.x_btn);
    float yx = mid_x(&lay, &lay.y_btn), yy = mid_y(&lay, &lay.y_btn);

    /* Hold B (run) */
    dp_touch_ui_handle_pointer(&ui, &lay, 11u, bx, by, DP_TOUCH_DOWN);
    assert(ui.held_pad_mask == (1u << DP_PAD_B));

    /* Roll thumb to bridge between B and A -> holds both B and A simultaneously */
    dp_touch_ui_handle_pointer(&ui, &lay, 11u, (bx + ax) * 0.5f, (by + ay) * 0.5f, DP_TOUCH_MOVE);
    assert(ui.held_pad_mask == ((1u << DP_PAD_B) | (1u << DP_PAD_A)));

    /* Roll onto A (jump) -> holds A cleanly */
    dp_touch_ui_handle_pointer(&ui, &lay, 11u, ax, ay, DP_TOUCH_MOVE);
    assert(ui.held_pad_mask == (1u << DP_PAD_A));

    /* Roll onto Y then bridge Y+B (run+jump single-thumb roll) */
    dp_touch_ui_handle_pointer(&ui, &lay, 11u, (ax + xx) * 0.5f, (ay + xy) * 0.5f, DP_TOUCH_MOVE);
    assert(ui.held_pad_mask == ((1u << DP_PAD_A) | (1u << DP_PAD_X)));
    dp_touch_ui_handle_pointer(&ui, &lay, 11u, xx, xy, DP_TOUCH_MOVE);
    assert(ui.held_pad_mask == (1u << DP_PAD_X));
    dp_touch_ui_handle_pointer(&ui, &lay, 11u, yx, yy, DP_TOUCH_MOVE);
    assert(ui.held_pad_mask == (1u << DP_PAD_Y));
    dp_touch_ui_handle_pointer(&ui, &lay, 11u, (yx + bx) * 0.5f, (yy + by) * 0.5f, DP_TOUCH_MOVE);
    assert(ui.held_pad_mask == ((1u << DP_PAD_Y) | (1u << DP_PAD_B)));
    dp_touch_ui_handle_pointer(&ui, &lay, 11u, yx, yy, DP_TOUCH_MOVE);
    assert(ui.held_pad_mask == (1u << DP_PAD_Y));

    /* Slight drift within generous outer margin keeps last button held */
    dp_touch_ui_handle_pointer(&ui, &lay, 11u, yx, (float)(lay.face.y - 6) * lay.scale, DP_TOUCH_MOVE);
    assert(ui.held_pad_mask == (1u << DP_PAD_Y));

    /* Sliding past generous outer margin releases face buttons cleanly so none stick held */
    dp_touch_ui_handle_pointer(&ui, &lay, 11u, yx, (float)(lay.face.y - 40) * lay.scale, DP_TOUCH_MOVE);
    assert(ui.held_pad_mask == 0u);
    dp_touch_ui_handle_pointer(&ui, &lay, 11u, yx, yy, DP_TOUCH_UP);
    assert(ui.held_pad_mask == 0u);

    /* Shoulder finger stays held on slight drift, and releases cleanly without hijacking face buttons when dragged far away */
    float rbx = mid_x(&lay, &lay.rb_btn), rby = mid_y(&lay, &lay.rb_btn);
    dp_touch_ui_handle_pointer(&ui, &lay, 12u, rbx, rby, DP_TOUCH_DOWN);
    assert(ui.held_pad_mask == (1u << DP_PAD_RB));
    dp_touch_ui_handle_pointer(&ui, &lay, 12u, rbx, rby - 10.0f * lay.scale, DP_TOUCH_MOVE);
    assert(ui.held_pad_mask == (1u << DP_PAD_RB));
    dp_touch_ui_handle_pointer(&ui, &lay, 12u, ax, ay, DP_TOUCH_MOVE);
    assert(ui.held_pad_mask == 0u);
    dp_touch_ui_handle_pointer(&ui, &lay, 12u, ax, ay, DP_TOUCH_UP);
    assert(ui.held_pad_mask == 0u);
  }
}

static void test_console_aware_and_virtual_stick(void) {
  dp_touch_layout lay;
  dp_touch_ui ui;

  /* GBA: 2-shoulder full-width >=40px tall L/R pills, hides X/Y and LT/RT */
  dp_touch_ui_compute_layout_for(800, 480, 1.0f, NULL, 240, 160, 1, "gba", &lay);
  assert(lay.single_shoulders == 1);
  assert(lay.lb_btn.h >= 40 && lay.rb_btn.h >= 40);
  assert(lay.lb_btn.w == lay.pad_size - 4 && lay.rb_btn.w == lay.pad_size - 4);
  assert(strcmp(lay.lb_label, "L") == 0 && strcmp(lay.rb_label, "R") == 0);
  assert(lay.lt_btn.w == 0 && lay.rt_btn.w == 0);
  assert(lay.x_btn.w == 0 && lay.y_btn.w == 0);
  assert(lay.a_btn.w > 0 && lay.b_btn.w > 0);
  assert(lay.stick.w == 0);

  /* GBA B+A diagonal chord works cleanly on enlarged 2-button face cluster */
  dp_touch_ui_init(&ui, 60);
  dp_touch_ui_set_console(&ui, "gba");
  float gba_ax = mid_x(&lay, &lay.a_btn), gba_ay = mid_y(&lay, &lay.a_btn);
  float gba_bx = mid_x(&lay, &lay.b_btn), gba_by = mid_y(&lay, &lay.b_btn);
  dp_touch_ui_handle_pointer(&ui, &lay, 70u, (gba_ax + gba_bx) * 0.5f, (gba_ay + gba_by) * 0.5f, DP_TOUCH_DOWN);
  assert(ui.held_pad_mask == ((1u << DP_PAD_A) | (1u << DP_PAD_B)));
  dp_touch_ui_handle_pointer(&ui, &lay, 70u, gba_ax, gba_ay, DP_TOUCH_UP);

  /* NES / GB / GBC: hides all shoulders and X/Y */
  static const char *TWO_BTN[] = { "nes", "gb", "gbc" };
  for (size_t i = 0u; i < sizeof TWO_BTN / sizeof TWO_BTN[0]; i++) {
    dp_touch_ui_compute_layout_for(400, 800, 1.0f, NULL, 256, 240, 1, TWO_BTN[i], &lay);
    assert(lay.lt_btn.w == 0 && lay.lb_btn.w == 0 && lay.rb_btn.w == 0 && lay.rt_btn.w == 0);
    assert(lay.shoulders_left.w == 0 && lay.shoulders_right.w == 0);
    assert(lay.x_btn.w == 0 && lay.y_btn.w == 0);
    assert(lay.a_btn.w > 0 && lay.b_btn.w > 0 && lay.dpad.w > 0);
    assert(lay.stick.w == 0);
  }

  /* Portrait overlap clamp prevents D-pad/Face collision with Select/Start even with huge safe area at k == 1.0f */
  dp_touch_safe_area big_sa = { 24, 36, 48, 48 };
  dp_touch_ui_compute_layout_for(400, 800, 1.0f, &big_sa, 240, 160, 1, "snes", &lay);
  assert(!rects_overlap_chk(&lay.dpad, &lay.select_btn));
  assert(!rects_overlap_chk(&lay.face, &lay.select_btn));
  assert(!rects_overlap_chk(&lay.dpad, &lay.start_btn));
  assert(!rects_overlap_chk(&lay.face, &lay.start_btn));

  /* Stick-enabled consoles (PS1 / N64 / PSP / GameCube) render virtual analog stick populating left_x / left_y */
  dp_touch_ui_compute_layout_for(800, 480, 1.0f, NULL, 320, 240, 1, "ps1", &lay);
  assert(lay.stick.w >= 80 && lay.stick.h >= 80);
  assert(!rects_overlap_chk(&lay.stick, &lay.dpad));
  assert(!rects_overlap_chk(&lay.stick, &lay.face));
  dp_touch_ui_init(&ui, 60);
  dp_touch_ui_set_console(&ui, "ps1");
  dp_console_controls ps1_cc;
  dp_controls_resolve(NULL, "ps1", NULL, NULL, 0u, &ps1_cc);

  float scx = mid_x(&lay, &lay.stick), scy = mid_y(&lay, &lay.stick);
  dp_touch_ui_handle_pointer(&ui, &lay, 81u, scx, scy, DP_TOUCH_DOWN);
  assert(ui.stick_held == 1 && fabsf(ui.stick_x) < 0.01f && fabsf(ui.stick_y) < 0.01f);
  dp_touch_ui_handle_pointer(&ui, &lay, 81u, scx + (float)lay.stick.w * 0.45f, scy - (float)lay.stick.h * 0.25f, DP_TOUCH_MOVE);
  dp_input in;
  memset(&in, 0, sizeof in);
  (void)dp_touch_ui_step_input(&ui, &ps1_cc, &in);
  assert(in.left_x > 20000 && in.left_y < -10000);
  assert((ui.held_pad_mask & (1u << DP_PAD_LSTICK_RIGHT)) != 0u);
  assert((ui.held_pad_mask & (1u << DP_PAD_LSTICK_UP)) != 0u);

  /* Render both GBA and PS1 overlays cleanly into RGBA canvas */
  alloc_fb(800, 480, 0x00000000u);
  dp_touch_ui_render_rgba(&ui, &lay, g_rgba, 800, 480);
  assert(px_at(lay.stick.x + lay.stick.w / 2, lay.stick.y + 1) != 0u);
  dp_touch_ui_handle_pointer(&ui, &lay, 81u, scx, scy, DP_TOUCH_UP);
  assert(ui.stick_held == 0 && ui.stick_x == 0.0f && ui.stick_y == 0.0f);

  /* Portrait PS1 places virtual analog stick cleanly below game_rect */
  dp_touch_ui_compute_layout_for(400, 800, 1.0f, NULL, 320, 240, 1, "ps1", &lay);
  assert(lay.stick.w >= 80 && !rects_overlap_chk(&lay.stick, &lay.game_rect));
  assert(!rects_overlap_chk(&lay.stick, &lay.shoulders_left));
  free(g_rgba);
  g_rgba = NULL;
}

static void test_custom_layout_and_editor(void) {
  dp_touch_custom_layout custom;
  dp_touch_custom_layout_reset(&custom);
  for (int i = 0; i < DP_TOUCH_GRP_COUNT; i++) {
    assert(custom.portrait[i].dx == 0 && custom.portrait[i].dy == 0 && custom.portrait[i].scale_pct == 100);
    assert(custom.landscape[i].dx == 0 && custom.landscape[i].dy == 0 && custom.landscape[i].scale_pct == 100);
  }

  /* Zero offsets + 100% scale match dp_touch_ui_compute_layout_for identically */
  dp_touch_safe_area sa = { 24, 36, 12, 20 };
  dp_touch_layout base_p, cust_p, base_l, cust_l;
  dp_touch_ui_compute_layout_for(400, 800, 1.0f, &sa, 240, 160, 1, "gba", &base_p);
  dp_touch_ui_compute_layout_custom(400, 800, 1.0f, &sa, 240, 160, 1, "gba", &custom, &cust_p);
  assert(memcmp(&base_p, &cust_p, sizeof base_p) == 0);

  dp_touch_ui_compute_layout_for(800, 480, 1.0f, &sa, 240, 160, 1, "gba", &base_l);
  dp_touch_ui_compute_layout_custom(800, 480, 1.0f, &sa, 240, 160, 1, "gba", &custom, &cust_l);
  assert(memcmp(&base_l, &cust_l, sizeof base_l) == 0);

  /* Portrait and landscape customizations are independent and clamped inside safe area */
  custom.portrait[DP_TOUCH_GRP_DPAD].dx = 20;
  custom.portrait[DP_TOUCH_GRP_DPAD].dy = -24;
  custom.portrait[DP_TOUCH_GRP_DPAD].scale_pct = 120;
  custom.landscape[DP_TOUCH_GRP_FACE].dx = -16;
  custom.landscape[DP_TOUCH_GRP_FACE].dy = -12;
  custom.landscape[DP_TOUCH_GRP_FACE].scale_pct = 85;

  dp_touch_ui_compute_layout_custom(400, 800, 1.0f, &sa, 240, 160, 1, "gba", &custom, &cust_p);
  assert(cust_p.dpad.w > base_p.dpad.w);
  assert(cust_p.dpad.y < base_p.dpad.y);
  assert(memcmp(&cust_p.face, &base_p.face, sizeof base_p.face) == 0);

  dp_touch_ui_compute_layout_custom(800, 480, 1.0f, &sa, 240, 160, 1, "gba", &custom, &cust_l);
  assert(cust_l.face.w < base_l.face.w);
  assert(memcmp(&cust_l.dpad, &base_l.dpad, sizeof base_l.dpad) == 0);

  /* Extreme offsets clamp strictly within safe area */
  custom.portrait[DP_TOUCH_GRP_DPAD].dx = -9999;
  custom.portrait[DP_TOUCH_GRP_DPAD].dy = 9999;
  custom.portrait[DP_TOUCH_GRP_DPAD].scale_pct = 150;
  dp_touch_ui_compute_layout_custom(400, 800, 1.0f, &sa, 240, 160, 1, "gba", &custom, &cust_p);
  assert(cust_p.dpad.x >= sa.left + 2);
  assert(cust_p.dpad.y + cust_p.dpad.h <= cust_p.area_h - sa.bottom - 2);
  assert(cust_p.dpad.x + cust_p.dpad.w <= cust_p.area_w - sa.right - 2);

  /* Interactive editor: pointer drag with 4px snap, auto-flip toolbar, scale, reset, cancel, done */
  dp_touch_custom_layout init_c;
  dp_touch_custom_layout_reset(&init_c);
  init_c.portrait[DP_TOUCH_GRP_FACE].scale_pct = 110;
  dp_touch_editor ed;
  dp_touch_editor_init(&ed, &init_c);
  assert(ed.selected_group == DP_TOUCH_GRP_DPAD);
  assert(ed.toolbar_at_bottom == 0);

  dp_touch_layout lay;
  dp_touch_ui_compute_layout_custom(400, 800, 1.0f, &sa, 240, 160, 1, "gba", &ed.draft, &lay);
  float dx0 = mid_x(&lay, &lay.dpad), dy0 = mid_y(&lay, &lay.dpad);
  assert(dp_touch_editor_pointer(&ed, &lay, &sa, 1u, dx0, dy0, DP_TOUCH_DOWN) == DP_TOUCH_ED_ACT_NONE);
  assert(ed.selected_group == DP_TOUCH_GRP_DPAD && ed.dragging == 1);
  assert(dp_touch_editor_pointer(&ed, &lay, &sa, 1u, dx0 + 15.0f, dy0 - 21.0f, DP_TOUCH_MOVE) == DP_TOUCH_ED_ACT_NONE);
  assert(ed.draft.portrait[DP_TOUCH_GRP_DPAD].dx == 16);
  assert(ed.draft.portrait[DP_TOUCH_GRP_DPAD].dy == -20);
  assert(dp_touch_editor_pointer(&ed, &lay, &sa, 1u, dx0 + 15.0f, dy0 - 21.0f, DP_TOUCH_UP) == DP_TOUCH_ED_ACT_NONE);
  assert(ed.dragging == 0);

  /* Selecting Menu button at top flips floating toolbar to bottom automatically */
  dp_touch_ui_compute_layout_custom(400, 800, 1.0f, &sa, 240, 160, 1, "gba", &ed.draft, &lay);
  float mx0 = mid_x(&lay, &lay.menu_btn), my0 = mid_y(&lay, &lay.menu_btn);
  assert(dp_touch_editor_pointer(&ed, &lay, &sa, 2u, mx0, my0, DP_TOUCH_DOWN) == DP_TOUCH_ED_ACT_NONE);
  assert(ed.selected_group == DP_TOUCH_GRP_MENU);
  assert(ed.toolbar_at_bottom == 1);
  assert(dp_touch_editor_pointer(&ed, &lay, &sa, 2u, mx0, my0, DP_TOUCH_UP) == DP_TOUCH_ED_ACT_NONE);

  /* Keyboard group cycle, 4px nudge, 5% scale clamp (75..150), reset, cancel, done */
  assert(dp_touch_editor_step_keys(&ed, &lay, DP_UI_NEXT_PANE) == DP_TOUCH_ED_ACT_NONE);
  assert(ed.selected_group == DP_TOUCH_GRP_DPAD);
  assert(ed.toolbar_at_bottom == 0);
  int prev_dx = ed.draft.portrait[DP_TOUCH_GRP_DPAD].dx;
  assert(dp_touch_editor_step_keys(&ed, &lay, DP_UI_RIGHT) == DP_TOUCH_ED_ACT_NONE);
  assert(ed.draft.portrait[DP_TOUCH_GRP_DPAD].dx == prev_dx + 4);
  for (int i = 0; i < 20; i++) {
    (void)dp_touch_editor_step_keys(&ed, &lay, DP_UI_NEXT_PART);
  }
  assert(ed.draft.portrait[DP_TOUCH_GRP_DPAD].scale_pct == DP_TOUCH_SCALE_MAX);
  for (int i = 0; i < 30; i++) {
    (void)dp_touch_editor_step_keys(&ed, &lay, DP_UI_PREV_PART);
  }
  assert(ed.draft.portrait[DP_TOUCH_GRP_DPAD].scale_pct == DP_TOUCH_SCALE_MIN);

  assert(dp_touch_editor_step_keys(&ed, &lay, DP_UI_SECONDARY) == DP_TOUCH_ED_ACT_RESET);
  assert(ed.draft.portrait[DP_TOUCH_GRP_DPAD].dx == 0 && ed.draft.portrait[DP_TOUCH_GRP_DPAD].scale_pct == 100);

  /* Cancel restores backup */
  assert(dp_touch_editor_step_keys(&ed, &lay, DP_UI_BACK) == DP_TOUCH_ED_ACT_CANCEL);
  assert(ed.draft.portrait[DP_TOUCH_GRP_FACE].scale_pct == 110);

  /* Done preserves edits */
  assert(dp_touch_editor_step_keys(&ed, &lay, DP_UI_RIGHT) == DP_TOUCH_ED_ACT_NONE);
  assert(dp_touch_editor_step_keys(&ed, &lay, DP_UI_ACTIVATE) == DP_TOUCH_ED_ACT_DONE);
  assert(ed.draft.portrait[DP_TOUCH_GRP_DPAD].dx == 4);

  /* Editor rendering in Light, Dark, and NULL fallback palettes (toolbar sits at y = sa.top + 12 .. +56 = 36..80) */
  dp_touch_ui ui;
  dp_touch_ui_init(&ui, 60);
  dp_touch_ui_set_console(&ui, "gba");
  alloc_fb(400, 800, 0xFF223344u);
  dp_touch_editor_render_rgba(&ed, &ui, &lay, dp_theme_palette_for(DP_THEME_MODE_DARK), g_rgba, 400, 800);
  uint32_t dark_sample = px_at(200, 48);
  alloc_fb(400, 800, 0xFF223344u);
  dp_touch_editor_render_rgba(&ed, &ui, &lay, dp_theme_palette_for(DP_THEME_MODE_LIGHT), g_rgba, 400, 800);
  uint32_t light_sample = px_at(200, 48);
  assert(dark_sample != 0xFF223344u && light_sample != 0xFF223344u && dark_sample != light_sample);
  dp_touch_editor_render_rgba(&ed, &ui, &lay, NULL, g_rgba, 400, 800);
  free(g_rgba);
  g_rgba = NULL;
}

static void test_touch_press_ticks(void) {
  dp_touch_layout lay;
  dp_touch_ui_compute_layout(800, 480, 1.0f, NULL, 240, 160, 1, &lay);
  dp_touch_ui ui;
  dp_touch_ui_init(&ui, 60);

  float ax = mid_x(&lay, &lay.a_btn), ay = mid_y(&lay, &lay.a_btn);
  float bx = mid_x(&lay, &lay.b_btn), by = mid_y(&lay, &lay.b_btn);

  /* One tick a press */
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &lay, 1u, ax, ay, DP_TOUCH_DOWN);
  assert(dp_touch_ui_take_press(&ui) == 1);
  assert(dp_touch_ui_take_press(&ui) == 0);

  /* None while held */
  dp_touch_ui_handle_pointer(&ui, &lay, 1u, ax + 1.0f * lay.scale, ay, DP_TOUCH_MOVE);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &lay, 1u, ax + 2.0f * lay.scale, ay, DP_TOUCH_MOVE);
  assert(dp_touch_ui_take_press(&ui) == 0);

  /* One when sliding onto another button */
  dp_touch_ui_handle_pointer(&ui, &lay, 1u, bx, by, DP_TOUCH_MOVE);
  assert(dp_touch_ui_take_press(&ui) == 1);
  assert(dp_touch_ui_take_press(&ui) == 0);

  /* None on letting go */
  dp_touch_ui_handle_pointer(&ui, &lay, 1u, bx, by, DP_TOUCH_UP);
  assert(dp_touch_ui_take_press(&ui) == 0);
  assert(ui.held_pad_mask == 0u);

  /* One for two buttons at once */
  dp_touch_ui_handle_pointer(&ui, &lay, 2u, ax, ay, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 3u, bx, by, DP_TOUCH_DOWN);
  assert(dp_touch_ui_take_press(&ui) == 1);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &lay, 2u, ax, ay, DP_TOUCH_UP);
  dp_touch_ui_handle_pointer(&ui, &lay, 3u, bx, by, DP_TOUCH_UP);
  assert(dp_touch_ui_take_press(&ui) == 0);

  /* None after release_all, nor from the old finger lifting */
  dp_touch_ui_handle_pointer(&ui, &lay, 4u, ax, ay, DP_TOUCH_DOWN);
  dp_touch_ui_release_all(&ui);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &lay, 4u, ax, ay, DP_TOUCH_UP);
  assert(dp_touch_ui_take_press(&ui) == 0);

  /* D-pad ticks when a new direction starts, not while it is held */
  float dcx = mid_x(&lay, &lay.dpad), dcy = mid_y(&lay, &lay.dpad);
  float doff = (float)lay.dpad.w * 0.35f * lay.scale;
  dp_touch_ui_handle_pointer(&ui, &lay, 5u, dcx, dcy, DP_TOUCH_DOWN);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &lay, 5u, dcx, dcy - doff, DP_TOUCH_MOVE);
  assert(dp_touch_ui_take_press(&ui) == 1);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &lay, 5u, dcx, dcy - doff, DP_TOUCH_MOVE);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &lay, 5u, dcx + doff, dcy, DP_TOUCH_MOVE);
  assert(dp_touch_ui_take_press(&ui) == 1);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &lay, 5u, dcx + doff, dcy, DP_TOUCH_UP);
  assert(dp_touch_ui_take_press(&ui) == 0);

  /* The virtual stick ticks once when it first leaves the middle, not while moved around */
  dp_touch_layout slay;
  dp_touch_ui_compute_layout_for(800, 480, 1.0f, NULL, 320, 240, 1, "ps1", &slay);
  dp_touch_ui_init(&ui, 60);
  dp_touch_ui_set_console(&ui, "ps1");
  assert(slay.stick.w > 0 && slay.stick.h > 0);
  float scx = mid_x(&slay, &slay.stick), scy = mid_y(&slay, &slay.stick);
  float soff = (float)slay.stick.w * 0.25f * slay.scale;
  dp_touch_ui_handle_pointer(&ui, &slay, 6u, scx, scy, DP_TOUCH_DOWN);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &slay, 6u, scx + soff * 0.15f, scy, DP_TOUCH_MOVE);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &slay, 6u, scx + soff, scy, DP_TOUCH_MOVE);
  assert(dp_touch_ui_take_press(&ui) == 1);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &slay, 6u, scx + soff, scy - soff, DP_TOUCH_MOVE);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &slay, 6u, scx, scy - soff, DP_TOUCH_MOVE);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &slay, 6u, scx - soff, scy, DP_TOUCH_MOVE);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &slay, 6u, scx, scy + soff, DP_TOUCH_MOVE);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &slay, 6u, scx, scy, DP_TOUCH_MOVE);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &slay, 6u, scx + soff, scy, DP_TOUCH_MOVE);
  assert(dp_touch_ui_take_press(&ui) == 1);
  assert(dp_touch_ui_take_press(&ui) == 0);
  dp_touch_ui_handle_pointer(&ui, &slay, 6u, scx + soff, scy, DP_TOUCH_UP);
  assert(dp_touch_ui_take_press(&ui) == 0);
}

static void test_settings_touch_haptics_row(void) {
  dp_settings_ui *sui = (dp_settings_ui *)calloc(1u, sizeof *sui);
  assert(sui != NULL);
  dp_settings_ui_init(sui);
  dp_settings_ui_set_viewport(sui, 1280, 480);

  dp_settings_view view;
  memset(&view, 0, sizeof view);
  view.volume = 1.0f;
  view.touch_opacity = 60;
  view.touch_mode = 0;
  view.touch_haptics = 1;
  view.can_touch_haptic = 1;
  dp_frame f;

  assert(dp_settings_ui_step_input(sui, DP_UI_TAB_NEXT, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(dp_settings_ui_step_input(sui, DP_UI_TAB_NEXT, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(sui->active_tab == 2);
  dp_settings_ui_render(sui, &view, &f);

  /* There when the device can vibrate: Touch mode -> Touch haptics -> it sets the value */
  for (int i = 0; i < 4; i++) {
    assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  }
  assert(sui->focus == 4);
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(sui->focus == 5);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_TOUCH_HAPTICS_SET);

  /* Missing when it can't: the page is a row shorter and Down skips it with no gap */
  int with_row = dp_settings_ui_scroll_pixels(sui, 100000) ? sui->scroll_px : 0;
  view.can_touch_haptic = 0;
  dp_settings_ui_render(sui, &view, &f);
  int without_row = dp_settings_ui_scroll_pixels(sui, 100000) ? sui->scroll_px : 0;
  assert(with_row - without_row >= 40);
  sui->focus = 4;
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(sui->focus == 6);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_TOUCH_OPACITY_UP);

  /* Focus on the hidden row moves back to Touch mode */
  sui->focus = 5;
  dp_settings_ui_render(sui, &view, &f);
  assert(sui->focus == 4);

  /* And it's back when the device can */
  view.can_touch_haptic = 1;
  dp_settings_ui_render(sui, &view, &f);
  sui->focus = 4;
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(sui->focus == 5);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_TOUCH_HAPTICS_SET);

  dp_settings_ui_free(sui);
  free(sui);
}

static void test_settings_tabs_and_sliders(void) {
  dp_settings_ui *sui = (dp_settings_ui *)calloc(1u, sizeof *sui);
  assert(sui != NULL);
  dp_settings_ui_init(sui);
  dp_settings_ui_set_viewport(sui, 1280, 760);

  dp_settings_view view;
  memset(&view, 0, sizeof view);
  view.volume = 0.70f;
  view.touch_opacity = 60;
  view.menu_sound_volume = 80;
  view.menu_vol_explicit = 1;
  view.stick_deadzone = 20;
  view.can_touch_haptic = 1;
  dp_frame f;
  dp_settings_ui_render(sui, &view, &f);
  assert(sui->active_tab == 0);

  /* Up from row 0 focuses tab bar (-1), Right switches to Tab 1 (Audio & Display), Down enters row 0 */
  assert(dp_settings_ui_step_input(sui, DP_UI_UP, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(sui->focus == -1);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(sui->active_tab == 1 && sui->focus == -1);
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(sui->focus == 0);

  /* Tab 1: Game volume, Menu sound volume, Display filter, Performance HUD */
  dp_settings_ui_render(sui, &view, &f);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_VOLUME_UP);
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(dp_settings_ui_step_input(sui, DP_UI_LEFT, -1, -1, 0) == DP_SETTINGS_ACT_MENU_VOL_DOWN);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_MENU_VOL_UP);
  /* Step down to Display filter (row 5: vol, menu_vol, mute, full, sharp, filter) */
  for (int i = 0; i < 4; i++) assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_FILTER_SET);
  assert(sui->out_value == 1);
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_PERF_HUD_SET);
  assert(sui->out_value == 1);
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_REFRESH_HZ_SET);
  assert(sui->out_value == 1);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_REFRESH_HZ_SET);
  assert(sui->out_value == 2);

  /* LB/RB tab switching into Tab 2 (Controls & Touch) */
  assert(dp_settings_ui_step_input(sui, DP_UI_TAB_NEXT, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(sui->active_tab == 2 && sui->focus == 0);
  dp_settings_ui_render(sui, &view, &f);
  /* Row 0 = Controls button, Row 1 = Pad style, Row 2 = Deadzone, Row 3 = Rumble, Row 4 = Touch mode */
  assert(dp_settings_ui_step_input(sui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_CONTROLS);
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_PAD_STYLE_SET);
  assert(sui->out_value == 1);
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(dp_settings_ui_step_input(sui, DP_UI_LEFT, -1, -1, 0) == DP_SETTINGS_ACT_DEADZONE_DOWN);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_DEADZONE_UP);
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_RUMBLE_SET);
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_TOUCH_MODE_SET);
  /* Touch haptics (5), Touch opacity (6), Edit touch layout (7) */
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_TOUCH_HAPTICS_SET);
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_TOUCH_OPACITY_UP);
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(dp_settings_ui_step_input(sui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_EDIT_TOUCH_LAYOUT);

  /* Tab 3 (Updates): Auto-check, Check now, Release sources, Forget */
  assert(dp_settings_ui_step_input(sui, DP_UI_TAB_NEXT, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(sui->active_tab == 3 && sui->focus == 0);
  dp_settings_ui_render(sui, &view, &f);
  assert(dp_settings_ui_step_input(sui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_AUTO_UPDATE_TOGGLE);
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(dp_settings_ui_step_input(sui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_CHECK_UPDATES);
  assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(dp_settings_ui_step_input(sui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_RELEASE_SOURCES);

  /* Narrow 384x480 keeps Tab 0 row 0 click at (330, 154) and renders < Tab > cycler on title row */
  assert(dp_settings_ui_step_input(sui, DP_UI_TAB_NEXT, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  assert(sui->active_tab == 3 && sui->last_sound == DP_UI_SND_EDGE);
  for (int i = 0; i < 3; i++) {
    assert(dp_settings_ui_step_input(sui, DP_UI_TAB_PREV, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  }
  assert(sui->active_tab == 0);
  dp_settings_ui_set_viewport(sui, 384, 480);
  dp_settings_ui_render(sui, &view, &f);
  assert(dp_settings_ui_step_input(sui, 0u, 330, 154, 1) == DP_SETTINGS_ACT_MENU_SOUNDS_TOGGLE);

  dp_settings_ui_free(sui);
  free(sui);
}

int main(void) {
  test_modes_and_visibility();
  test_layout_safe_area_and_portrait();
  test_layout_plain_screen();
  test_layout_dense_phone();
  test_layout_side_strips();
  test_layout_wide_view();
  test_dpad_angles();
  test_multitouch_combo_and_game_touch();
  test_touch_press_ticks();
  test_face_button_thumb_roll();
  test_console_aware_and_virtual_stick();
  test_custom_layout_and_editor();
  test_settings_touch_haptics_row();
  test_settings_tabs_and_sliders();
  test_finger_on_a_menu();
  test_render_palette_alpha_and_circles();
  test_profile_and_settings_row();
  test_android_http_hook();
  printf("touch tests passed\n");
  return 0;
}

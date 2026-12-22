/* Unit tests for the Web-matching in-game Settings sheet (pause_ui.c) and display scaling helpers (theme.c). */

#include "pause_ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(const char *msg) {
  fprintf(stderr, "test_pause failed: %s\n", msg);
  return 1;
}

static int frame_has_variance(const dp_frame *f) {
  if (!f || !f->pixels || f->width <= 0 || f->height <= 0) return 0;
  uint32_t first = f->pixels[0];
  size_t total = (size_t)f->width * (size_t)f->height;
  for (size_t i = 1u; i < total; i++) {
    if (f->pixels[i] != first) return 1;
  }
  return 0;
}

static int near_f(float a, float b) {
  return fabsf(a - b) < 0.05f;
}

/* How large a menu's pixel is on each kind of screen, and what a game's picked size comes to. */
static int check_menu_scale(void) {
  static const struct { int w, h; float asks, comes; } on[] = {
    /* an ordinary screen, and a system that says nothing sensible */
    { 1280, 760, 1.0f, 1.0f }, { 1920, 1080, 1.0f, 1.0f }, { 2560, 1440, 1.0f, 1.0f }, { 1280, 760, 0.0f, 1.0f },
    { 1280, 760, -2.0f, 1.0f }, { 1280, 760, 400.0f, 1.0f },
    /* what the system asks for, to the nearest quarter */
    { 1920, 1080, 1.04f, 1.0f }, { 1920, 1080, 1.25f, 1.25f }, { 1920, 1080, 1.3333f, 1.25f }, { 1920, 1080, 1.5f, 1.5f },
    { 2560, 1520, 1.6667f, 1.75f }, { 2560, 1520, 2.0f, 2.0f }, { 3840, 2160, 2.25f, 2.25f }, { 3840, 2160, 3.0f, 3.0f },
    /* a window as large as a 4K, 5K or 8K screen, and one as wide but no taller than an ordinary one */
    { 3840, 2160, 1.0f, 2.0f }, { 3840, 2160, 1.25f, 2.0f }, { 3840, 2070, 1.0f, 2.0f }, { 5120, 2880, 1.0f, 3.0f },
    { 7680, 4320, 1.0f, 4.0f }, { 3840, 1440, 1.0f, 1.0f },
    /* a phone, upright and on its side */
    { 1080, 2400, 2.625f, 2.75f }, { 2400, 1080, 2.625f, 2.5f }, { 720, 1600, 2.0f, 2.0f },
    /* never less than 360 by 400 of a menu's own pixels */
    { 719, 900, 2.0f, 1.75f }, { 1280, 799, 2.0f, 1.75f }, { 900, 500, 2.0f, 1.25f }, { 320, 240, 3.0f, 1.0f },
    /* and never more than the 3840 by 2160 one is drawn at: a 4K screen on its side, and a very wide one */
    { 2160, 3840, 1.0f, 2.0f }, { 1200, 2161, 1.0f, 1.25f }, { 5120, 1440, 1.0f, 1.5f }, { 1080, 2400, 1.0f, 1.25f }
  };
  for (size_t i = 0; i < sizeof on / sizeof on[0]; i++) {
    float k = dp_menu_scale_for(on[i].w, on[i].h, on[i].asks);
    if (!near_f(k, on[i].comes)) {
      fprintf(stderr, "%dx%d asking for %g: %g, not %g\n", on[i].w, on[i].h, (double)on[i].asks, (double)k, (double)on[i].comes);
      return fail("the size of a menu's pixel");
    }
  }
  /* what a game's 1x takes is told by the system alone, whatever the window */
  static const float step[][2] = {
    { 0.0f, 1.0f }, { 0.75f, 1.0f }, { 1.0f, 1.0f }, { 1.1f, 1.0f }, { 1.25f, 1.25f }, { 1.3333f, 1.25f }, { 1.5f, 1.5f },
    { 1.6667f, 1.75f }, { 1.75f, 1.75f }, { 2.0f, 2.0f }, { 2.625f, 2.75f }, { 4.0f, 4.0f }, { 99.0f, 1.0f }
  };
  for (size_t i = 0; i < sizeof step / sizeof step[0]; i++) {
    if (!near_f(dp_screen_scale_step(step[i][0]), step[i][1])) return fail("the step for what a system asks for");
  }
  if (dp_menu_side(1280, 1.0f) != 1280 || dp_menu_side(3840, 2.0f) != 1920 || dp_menu_side(1281, 2.0f) != 641 ||
      dp_menu_side(1920, 1.5f) != 1280 || dp_menu_side(1000, 1.5f) != 667 || dp_menu_side(1920, 1.25f) != 1536 ||
      dp_menu_side(1601, 1.25f) != 1281 || dp_menu_side(0, 2.0f) != 0) {
    return fail("a menu should cover its whole window, a cut last pixel counted");
  }

  static const struct { int w, h, pick; float step, times; } game[] = {
    { 2560, 1520, DP_DISPLAY_SCALE_1X, 2.0f, 2.0f }, { 3840, 2160, DP_DISPLAY_SCALE_4X, 2.0f, 8.0f },
    /* a whole number of the window's pixels, so a game is always sharp */
    { 1920, 1080, DP_DISPLAY_SCALE_1X, 1.25f, 1.0f }, { 1920, 1080, DP_DISPLAY_SCALE_2X, 1.25f, 3.0f },
    { 1920, 1080, DP_DISPLAY_SCALE_3X, 1.25f, 4.0f }, { 1920, 1080, DP_DISPLAY_SCALE_4X, 1.25f, 5.0f },
    { 1920, 1080, DP_DISPLAY_SCALE_1X, 1.5f, 2.0f }, { 1920, 1080, DP_DISPLAY_SCALE_3X, 1.5f, 5.0f },
    /* never past what fits, and Auto takes all that does, whatever the step */
    { 1280, 800, DP_DISPLAY_SCALE_4X, 2.0f, 5.0f }, { 3840, 2160, DP_DISPLAY_SCALE_AUTO, 2.0f, 13.0f },
    { 3840, 2160, DP_DISPLAY_SCALE_AUTO, 1.0f, 13.0f }, { 3840, 2160, DP_DISPLAY_SCALE_FIT, 2.0f, 13.5f }
  };
  for (size_t i = 0; i < sizeof game / sizeof game[0]; i++) {
    float x = 0, y = 0, w = 0, h = 0;
    dp_display_scale_rect(game[i].w, game[i].h, 240, 160, game[i].pick, game[i].pick != DP_DISPLAY_SCALE_FIT, game[i].step, &x, &y, &w, &h);
    if (!near_f(w, 240.0f * game[i].times) || !near_f(h, 160.0f * game[i].times) ||
        fabsf(x - ((float)game[i].w - w) * 0.5f) > 1.0f || fabsf(y - ((float)game[i].h - h) * 0.5f) > 1.0f) {
      fprintf(stderr, "%dx%d, %s at %g: %gx%g\n", game[i].w, game[i].h, dp_display_scale_id(game[i].pick), (double)game[i].step, (double)w, (double)h);
      return fail("a game's picked size in a screen's steps");
    }
  }
  /* the widest view fills a 4K screen at 4x as it fills a 1920 by 1080 one */
  int vw = 0, vh = 0;
  dp_display_wideview_size(3840, 2160, 240, 160, 480, 270, DP_DISPLAY_SCALE_4X, 1, 2.0f, &vw, &vh);
  if (vw != 480 || vh != 270) return fail("expected the 480x270 view at 4x on a 4K screen");
  return 0;
}

/* A remembered window is brought back where it was, or in view when that is nowhere now. */
static int check_window_place(void) {
  static const dp_screen_room two[2] = { { 0, 32, 1920, 1048 }, { 1920, 0, 1280, 1024 } };
  static const struct { dp_window_place kept, comes; } on[] = {
    /* as it was, on either screen, and with its frame a little above the screen */
    { { 1280, 760, 1, 100, 80, 0, 0 }, { 1280, 760, 1, 100, 80, 0, 0 } },
    { { 800, 600, 1, 2200, 100, 1, 0 }, { 800, 600, 1, 2200, 100, 1, 0 } },
    { { 800, 600, 1, 300, 20, 0, 1 }, { 800, 600, 1, 300, 20, 0, 1 } },
    /* half off a side is still in reach */
    { { 1280, 760, 1, -900, 200, 0, 0 }, { 1280, 760, 1, -900, 200, 0, 0 } },
    /* on a screen that is gone, or with its top out of reach, it has no place of its own */
    { { 800, 600, 1, 4000, 100, 0, 0 }, { 800, 600, 0, 4000, 100, 0, 0 } },
    { { 800, 600, 1, 100, -400, 0, 0 }, { 800, 600, 0, 100, -400, 0, 0 } },
    { { 800, 600, 1, 100, 1060, 0, 0 }, { 800, 600, 0, 100, 1060, 0, 0 } },
    { { 800, 600, 1, 2147483000, 100, 0, 0 }, { 800, 600, 0, 2147483000, 100, 0, 0 } },
    /* no larger than its screen, nor too small to use */
    { { 3840, 2160, 1, 0, 40, 0, 0 }, { 1920, 1048, 1, 0, 40, 0, 0 } },
    { { 2560, 1440, 0, 0, 0, 0, 1 }, { 1920, 1048, 0, 0, 0, 0, 1 } },
    { { 10, 10, 1, 100, 100, 0, 0 }, { 10, 10, 0, 100, 100, 0, 0 } },
    /* none was kept */
    { { 0, 0, 1, 5, 5, 1, 0 }, { 0, 0, 0, 5, 5, 1, 0 } }
  };
  for (size_t i = 0; i < sizeof on / sizeof on[0]; i++) {
    dp_window_place p = on[i].kept, want = on[i].comes;
    dp_window_place_fit(&p, two, 2);
    /* a window too narrow to be found by its top goes back in view at the least size */
    if (on[i].kept.width == 10) { want.width = 320; want.height = 240; }
    if (p.width != want.width || p.height != want.height || p.has_place != want.has_place || p.x != want.x || p.y != want.y ||
        p.maximized != want.maximized || p.fullscreen != want.fullscreen) {
      fprintf(stderr, "case %d: %dx%d, place %d at %d,%d\n", (int)i, p.width, p.height, p.has_place, p.x, p.y);
      return fail("a remembered window's place");
    }
  }
  dp_window_place alone = { 900, 700, 1, 50, 60, 0, 0 };
  dp_window_place_fit(&alone, NULL, 0);
  if (alone.width != 900 || alone.height != 700 || alone.has_place) return fail("with no screen known, only the size is kept");
  return 0;
}

/* Where the game is behind the sheet as it opens, in the sheet's pixels: what isn't black there. */
static dp_touch_rect seen_behind(dp_pause_ui *ui) {
  dp_frame frame;
  dp_pause_ui_render(ui, &frame);
  int left = ui->bg_w, top = ui->bg_h, right = 0, bottom = 0;
  for (int y = 0; ui->bg_sharp && y < ui->bg_h; y++) {
    for (int x = 0; x < ui->bg_w; x++) {
      if (ui->bg_sharp[y * ui->bg_w + x] == 0xFF000000u) continue;
      if (x < left) left = x;
      if (x >= right) right = x + 1;
      if (y < top) top = y;
      if (y >= bottom) bottom = y + 1;
    }
  }
  return (dp_touch_rect){ left, top, right - left, bottom - top };
}

static int same_place(dp_touch_rect a, dp_touch_rect b) {
  if (a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h) return 1;
  fprintf(stderr, "at %d,%d, %dx%d, not at %d,%d, %dx%d\n", a.x, a.y, a.w, a.h, b.x, b.y, b.w, b.h);
  return 0;
}

/* With the touch buttons the window tells the sheet where the game is, whatever its picked size. The game is 240 by 160
   and tells its pixels apart by their colours. */
static int check_told_place(dp_pause_ui *ui) {
  static const struct { int w, h; float menu; dp_touch_rect at, seen; } told[] = {
    /* a phone on its side, and upright */
    { 2400, 1080, 2.5f, { 480, 60, 1440, 960 }, { 192, 24, 576, 384 } },
    { 1080, 2400, 2.75f, { 60, 704, 960, 640 }, { 21, 256, 350, 233 } },
    /* nothing new there but a game further down, then one that reached both sides before the phone was turned: it's cut */
    { 1080, 2400, 2.75f, { 60, 748, 960, 640 }, { 21, 272, 350, 233 } },
    { 1080, 2400, 2.75f, { -260, 664, 1600, 720 }, { 0, 241, 393, 262 } }
  };
  const size_t n = sizeof told / sizeof told[0];
  ui->display_scale = DP_DISPLAY_SCALE_1X;
  for (size_t i = 0; i < n; i++) {
    const float k = told[i].menu;
    const dp_touch_rect *at = &told[i].at;
    dp_pause_ui_set_viewport(ui, dp_menu_side(told[i].w, k), dp_menu_side(told[i].h, k));
    dp_pause_ui_set_window(ui, told[i].w, told[i].h, k, 2.75f);
    dp_pause_ui_set_game_place(ui, at);
    if (!same_place(seen_behind(ui), told[i].seen)) return fail("the game behind the sheet should be where the window told");
    const int x = (int)((float)(at->x + at->w / 2) / k), y = (int)((float)(at->y + at->h / 2) / k);
    const uint32_t middle = ui->bg_sharp[y * ui->bg_w + x];
    if (abs((int)(middle & 0xFFu) - 240) > 2 || abs((int)((middle >> 8) & 0xFFu) - 240) > 3) return fail("with its middle in the middle of it");
    dp_pause_ui_set_game_place(ui, at);
    if (!ui->bg_valid) return fail("being told the same again should paint nothing again");
  }
  ui->display_scale = DP_DISPLAY_SCALE_4X;
  if (!same_place(seen_behind(ui), told[n - 1].seen)) return fail("and stay there when another size is picked");
  dp_pause_ui_set_viewport(ui, 1280, 760);
  dp_pause_ui_set_window(ui, 1280, 760, 1.0f, 1.0f);
  ui->display_scale = DP_DISPLAY_SCALE_2X;
  dp_pause_ui_set_game_place(ui, NULL);
  if (!same_place(seen_behind(ui), (dp_touch_rect){ 400, 220, 480, 320 })) return fail("a game nothing is told of should be at its picked size");
  return 0;
}

/* A press on every pixel down the right column at 1280 by 760, near its end, where a row's control is: how many of them
   pick a size, and how many say how solid the touch buttons are. */
static void press_down_the_rows(dp_pause_ui *ui, int *sizes, int *opacities) {
  *sizes = *opacities = 0;
  for (int y = 0; y < 760; y++) {
    int extra = -1;
    ui->touch_opacity = DP_TOUCH_OPACITY_MIN;
    const int act = dp_pause_ui_step_input(ui, 0u, 0, 956, y, 1, &extra);
    *sizes += act == DP_PAUSE_ACT_SCALE_NEXT || act == DP_PAUSE_ACT_SCALE_PREV;
    *opacities += act == DP_PAUSE_ACT_OPACITY;
  }
}

/* How far the sheet's rows scroll on a small phone held upright, which can't show them all at once. */
static int scroll_to_the_end(dp_pause_ui *ui) {
  dp_pause_ui_set_viewport(ui, 360, 640);
  ui->scroll_top = 0;
  for (int turn = 0; turn < 100; turn++) (void)dp_pause_ui_scroll_wheel(ui, -1);
  const int end = ui->scroll_top;
  ui->scroll_top = 0;
  dp_pause_ui_set_viewport(ui, 1280, 760);
  return end;
}

int main(void) {
  if (check_menu_scale() || check_window_place()) return 1;
  /* Display scale & wideview sizing checks: default 1x GBA 240x160 centered in 1280x760. */
  float rx = 0, ry = 0, rw = 0, rh = 0;
  dp_display_scale_rect(1280, 760, 240, 160, DP_DISPLAY_SCALE_1X, 0, 1.0f, &rx, &ry, &rw, &rh);
  if (!near_f(rx, 520.0f) || !near_f(ry, 300.0f) || !near_f(rw, 240.0f) || !near_f(rh, 160.0f)) {
    return fail("expected literal 1x GBA centered at (520, 300, 240, 160) in 1280x760");
  }
  dp_display_scale_rect(1280, 760, 240, 160, DP_DISPLAY_SCALE_2X, 1, 1.0f, &rx, &ry, &rw, &rh);
  if (!near_f(rx, 400.0f) || !near_f(ry, 220.0f) || !near_f(rw, 480.0f) || !near_f(rh, 320.0f)) {
    return fail("expected 2x GBA centered at (400, 220, 480, 320)");
  }
  dp_display_scale_rect(1280, 760, 240, 160, DP_DISPLAY_SCALE_AUTO, 1, 1.0f, &rx, &ry, &rw, &rh);
  if (!near_f(rx, 160.0f) || !near_f(ry, 60.0f) || !near_f(rw, 960.0f) || !near_f(rh, 640.0f)) {
    return fail("expected auto integer GBA at 4x (960x640) in 1280x760");
  }
  dp_display_scale_rect(1280, 760, 240, 160, DP_DISPLAY_SCALE_FIT, 0, 1.0f, &rx, &ry, &rw, &rh);
  if (!near_f(rw, 1140.0f) || !near_f(rh, 760.0f)) {
    return fail("expected fit GBA at (1140x760) in 1280x760");
  }
  int vw = 0, vh = 0;
  dp_display_wideview_size(1280, 760, 240, 160, 368, 208, DP_DISPLAY_SCALE_1X, 1, 1.0f, &vw, &vh);
  if (vw != 368 || vh != 208) return fail("expected 1x wideview max 368x208 in 1280x760");
  dp_display_wideview_size(1280, 760, 240, 160, 368, 208, DP_DISPLAY_SCALE_AUTO, 1, 1.0f, &vw, &vh);
  if (vw != 320 || vh != 190) return fail("expected 4x auto wideview 320x190 in 1280x760");

  dp_pause_ui *ui = (dp_pause_ui *)calloc(1u, sizeof *ui);
  dp_copies_state *copies = (dp_copies_state *)calloc(1u, sizeof *copies);
  uint32_t *bg_pixels = (uint32_t *)malloc((size_t)(240 * 160) * sizeof(uint32_t));
  if (!ui || !copies || !bg_pixels) {
    free(bg_pixels);
    free(copies);
    free(ui);
    return fail("out of memory");
  }

  dp_copy_slot slots[2];
  memset(slots, 0, sizeof slots);
  slots[0].id = "main";
  slots[0].label = "Game Cartridge";
  slots[0].kind = DP_COPY_CARTRIDGE;
  slots[0].required = 1;
  slots[1].id = "opt";
  slots[1].label = "Optional Soundtrack";
  slots[1].kind = DP_COPY_CARTRIDGE;
  slots[1].required = 0;

  dp_extra_desc extras[2];
  memset(extras, 0, sizeof extras);
  extras[0].id = "fast";
  extras[0].name = "Fast screen wipe";
  extras[0].description = "Shorten stage transitions";
  extras[0].needs_copy = NULL;
  extras[0].default_on = 1;
  extras[1].id = "music";
  extras[1].name = "Bonus music";
  extras[1].description = "Play soundtrack from optional copy";
  extras[1].needs_copy = "opt";
  extras[1].default_on = 0;

  dp_module_info info;
  memset(&info, 0, sizeof info);
  info.game_id = "test-pause";
  info.title = "Pause Sheet Test";
  info.screen_width = 240;
  info.screen_height = 160;
  info.copies = slots;
  info.copy_count = 2u;
  info.extras = extras;
  info.extra_count = 2u;

  dp_copies_init(copies, &info, NULL);

  for (int y = 0; y < 160; y++) {
    for (int x = 0; x < 240; x++) {
      uint32_t r = (uint32_t)((x * 2) & 0xFF);
      uint32_t g = (uint32_t)((y * 3) & 0xFF);
      bg_pixels[y * 240 + x] = 0xFF000000u | (0x40u << 16) | (g << 8) | r;
    }
  }

  dp_pause_ui_init(ui);
  ui->base_game_w = 240;
  ui->base_game_h = 160;
  dp_pause_ui_set_game_frame(ui, bg_pixels, 240, 160, 240);
  dp_pause_ui_set_extras(ui, &info, copies);
  ui->has_achievements = 1;
  ui->earned_achievements = 2;
  ui->total_achievements = 8;
  ui->ach_beaten = 1;
  ui->has_viewer = 1;

  if (ui->extra_count != 2u) return fail("expected 2 extras populated");
  if (!ui->extras[0].available || !ui->extras[0].enabled) return fail("expected extra 0 available and enabled");
  if (ui->extras[1].available || ui->extras[1].enabled) return fail("expected extra 1 locked and disabled");

  /* Desktop 1280x760 Light render + open animation ticks */
  dp_pause_ui_set_viewport(ui, 1280, 760);
  dp_pause_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_pause_ui_set_input_mode(ui, DP_UI_INPUT_KEYS, 1);
  dp_pause_ui_begin_open(ui, DP_MOTION_FULL);

  dp_frame frame;
  memset(&frame, 0, sizeof frame);
  dp_pause_ui_tick(ui, 120u);
  dp_pause_ui_render(ui, &frame);
  if (frame.width != 1280 || frame.height != 760 || !frame_has_variance(&frame)) {
    return fail("expected non-empty 1280x760 light settings frame mid-open");
  }
  dp_pause_ui_tick(ui, 500u);
  if (ui->open_anim != 0) return fail("expected open animation to finish after 620ms");

  /* Compact 640x400 Dark render */
  dp_pause_ui_set_viewport(ui, 640, 400);
  dp_pause_ui_set_theme(ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_pause_ui_set_input_mode(ui, DP_UI_INPUT_PAD, 1);
  dp_pause_ui_render(ui, &frame);
  if (frame.width != 640 || frame.height != 400 || !frame_has_variance(&frame)) {
    return fail("expected non-empty 640x400 dark settings frame");
  }

  /* Render with unimplemented extras hint */
  ui->extras_implemented = 0;
  dp_pause_ui_render(ui, &frame);
  ui->extras_implemented = 1;

  /* sheet_toggle closes cleanly back to game */
  int extra_idx = -1;
  if (dp_pause_ui_step_input(ui, 0u, 1, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_RESUME) {
    return fail("sheet_toggle should resume the game");
  }

  /* Close animation runs and signals dp_pause_ui_close_done */
  dp_pause_ui_begin_close(ui, DP_MOTION_FULL);
  if (dp_pause_ui_close_done(ui)) return fail("close animation should not be done at 0ms");
  dp_pause_ui_tick(ui, 80u);
  dp_pause_ui_render(ui, &frame);
  dp_pause_ui_tick(ui, 300u);
  if (!dp_pause_ui_close_done(ui)) return fail("close animation should finish after 380ms");
  ui->close_anim = 0;
  ui->close_finished = 0;

  /* On a large screen the sheet has fewer pixels than its window, and the game behind it stays as large as it was */
  static const struct { int w, h, pick; float menu, step; int across; } behind[] = {
    { 2560, 1520, DP_DISPLAY_SCALE_1X, 2.0f, 2.0f, 240 }, { 2560, 1520, DP_DISPLAY_SCALE_1X, 2.0f, 1.0f, 120 },
    { 2560, 1520, DP_DISPLAY_SCALE_AUTO, 2.0f, 2.0f, 1080 }, { 1280, 760, DP_DISPLAY_SCALE_2X, 1.0f, 1.0f, 480 },
    { 0, 0, DP_DISPLAY_SCALE_2X, 0.0f, 0.0f, 480 }
  };
  const int picked = ui->display_scale;
  dp_pause_ui_set_viewport(ui, 1280, 760);
  for (size_t i = 0; i < sizeof behind / sizeof behind[0]; i++) {
    ui->display_scale = behind[i].pick;
    dp_pause_ui_set_window(ui, behind[i].w, behind[i].h, behind[i].menu, behind[i].step);
    dp_pause_ui_invalidate_bg(ui);
    dp_pause_ui_render(ui, &frame);
    int across = 0;
    for (int x = 0; ui->bg_sharp && x < 1280; x++) across += ui->bg_sharp[380 * 1280 + x] != 0xFF000000u;
    if (across != behind[i].across) {
      fprintf(stderr, "case %d: %d across, not %d\n", (int)i, across, behind[i].across);
      return fail("the game behind the sheet should be as large as it was in the window");
    }
  }
  if (check_told_place(ui)) return 1;
  ui->display_scale = picked;
  dp_pause_ui_invalidate_bg(ui);

  /* Back to 1280x760 two-column layout for navigation + morph tests */
  dp_pause_ui_set_viewport(ui, 1280, 760);
  dp_pause_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_pause_ui_set_input_mode(ui, DP_UI_INPUT_KEYS, 0);

  /* Focus starts on Resume (0); Down moves to Open Quit (1); Activate starts morph into Quit focused on Back (0) */
  if (dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE) {
    return fail("down from resume should return NONE");
  }
  if (ui->focus != 1) return fail("expected focus on Quit the game row (1)");
  if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE) {
    return fail("opening quit confirmation should return NONE");
  }
  if (ui->view != DP_PAUSE_VIEW_QUIT || ui->focus != 0) {
    return fail("expected Quit view focused on Back to the game (0)");
  }
  dp_pause_ui_tick(ui, 120u);
  dp_pause_ui_render(ui, &frame);
  dp_pause_ui_tick(ui, 500u);
  dp_pause_ui_render(ui, &frame);
  if (frame.width != 1280 || frame.height != 760 || !frame_has_variance(&frame)) {
    return fail("expected non-empty 1280x760 quit frame");
  }

  /* Back returns to Settings restoring focus on Quit (1) */
  if (dp_pause_ui_step_input(ui, DP_UI_BACK, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE) {
    return fail("back from quit view should return NONE");
  }
  dp_pause_ui_tick(ui, 600u);
  if (ui->view != DP_PAUSE_VIEW_SETTINGS || ui->focus != 1) {
    return fail("expected return to Settings with Quit focused (1)");
  }

  /* Re-open Quit, move down to Quit confirm (1), Activate -> DP_PAUSE_ACT_QUIT */
  dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx);
  dp_pause_ui_tick(ui, 600u);
  dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
  if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_QUIT) {
    return fail("confirming quit should return DP_PAUSE_ACT_QUIT");
  }

  /* Reset focus to top and test right-column controls: 2 extras (7,8) + Sound (9) + Resolution (10) + Opacity (11) */
  ui->view = DP_PAUSE_VIEW_SETTINGS;
  ui->morph_anim = 0;
  ui->focus = 0;
  dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx);
  if (ui->focus != 7) return fail("expected DP_UI_RIGHT from top-left to land on Extra 0 (stop 7)");

  int act = dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx);
  if (act != DP_PAUSE_ACT_TOGGLE_EXTRA || extra_idx != 0) {
    return fail("expected DP_PAUSE_ACT_TOGGLE_EXTRA for extra 0");
  }

  /* Down past Extra 1 (8) -> Sound (9) */
  dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
  dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
  if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_TOGGLE_SOUND) {
    return fail("expected DP_PAUSE_ACT_TOGGLE_SOUND at stop 9");
  }

  /* Down -> Resolution scale (10) */
  dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
  if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_SCALE_NEXT) {
    return fail("expected DP_PAUSE_ACT_SCALE_NEXT on Resolution right press");
  }
  if (dp_pause_ui_step_input(ui, DP_UI_LEFT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_SCALE_PREV) {
    return fail("expected DP_PAUSE_ACT_SCALE_PREV on Resolution left press");
  }

  /* Down -> Button opacity slider (11) */
  dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
  int start_op = ui->touch_opacity;
  if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_OPACITY ||
      ui->touch_opacity != dp_touch_clamp_opacity(start_op + 5)) {
    return fail("expected DP_UI_RIGHT on opacity slider to step +5");
  }
  if (dp_pause_ui_step_input(ui, DP_UI_LEFT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_OPACITY ||
      ui->touch_opacity != start_op) {
    return fail("expected DP_UI_LEFT on opacity slider to step -5");
  }

  ui->touch_opacity = DP_TOUCH_OPACITY_MAX;
  if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE ||
      ui->touch_opacity != DP_TOUCH_OPACITY_MAX) {
    return fail("opacity should clamp cleanly at max");
  }
  ui->touch_opacity = DP_TOUCH_OPACITY_MIN;
  if (dp_pause_ui_step_input(ui, DP_UI_LEFT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE ||
      ui->touch_opacity != DP_TOUCH_OPACITY_MIN) {
    return fail("opacity should clamp cleanly at min");
  }

  /* Resolution is there only where the picked size counts. Where the touch buttons say how large the game is, Button opacity
     comes right after Sound, by key and by press, and on a phone the sheet is a row shorter. */
  {
    int sizes = 0, opacities = 0;
    press_down_the_rows(ui, &sizes, &opacities);
    if (sizes != 54 || opacities != 54) return fail("expected a row to pick a size in and one for the buttons' opacity");
    const int scroll = scroll_to_the_end(ui);
    ui->size_settled = 1;
    if (scroll <= 56 || scroll_to_the_end(ui) != scroll - 56) return fail("without Resolution the rows should close up");
    press_down_the_rows(ui, &sizes, &opacities);
    if (sizes != 0 || opacities != 54) return fail("no press should pick a size that says nothing");
    ui->focus = 9;
    if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_TOGGLE_SOUND ||
        dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE ||
        dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_OPACITY) {
      return fail("Button opacity should come right after Sound");
    }
    dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
    if (ui->focus != 0) return fail("and be the last row");
    ui->size_settled = 0;
  }

  /* Clicking outside the sheet (top-left backdrop corner) resumes game */
  if (dp_pause_ui_step_input(ui, 0u, 0, 2, 2, 1, &extra_idx) != DP_PAUSE_ACT_RESUME) {
    return fail("clicking outside sheet should resume");
  }

  /* Note auto-expiration via dp_pause_ui_tick */
  dp_pause_ui_set_note(ui, "Not yet implemented in the C port.", 1);
  if (!ui->note[0] || !ui->note_is_error) return fail("expected error note set");
  dp_pause_ui_tick(ui, 5000u);
  if (ui->note[0]) return fail("expected note to expire after 5000ms");

  /* The stopped view: one moment to go back to puts the focus on Rewind, and nothing but Rewind leaves for the game */
  {
    int one[1] = { 10 };
    dp_pause_ui_set_stopped(ui, "Something went wrong in the game.", "Sends the buttons you pressed.", one, 1);
    if (ui->view != DP_PAUSE_VIEW_STOPPED || ui->focus != 0) return fail("stopped view should open on Rewind");
    dp_pause_ui_render(ui, &frame);
    if (!frame_has_variance(&frame)) return fail("expected a drawn stopped view");
    if (dp_pause_ui_step_input(ui, DP_UI_BACK, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE ||
        dp_pause_ui_step_input(ui, 0u, 1, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE ||
        dp_pause_ui_step_input(ui, 0u, 0, 2, 2, 1, &extra_idx) != DP_PAUSE_ACT_NONE ||
        ui->view != DP_PAUSE_VIEW_STOPPED) {
      return fail("Back, the sheet's key and a click outside should not leave the stopped view");
    }
    if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_REWIND ||
        dp_pause_ui_rewind_seconds(ui) != 10) {
      return fail("Rewind should go back the one moment there is");
    }
    (void)dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
    if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_SEND_REPORT) {
      return fail("the second stop should send the report");
    }
    dp_pause_ui_set_note(ui, "Report sent. Saved on this computer too.", 0);
    dp_pause_ui_set_report_sent(ui, 1);
    dp_pause_ui_tick(ui, 60000u);
    if (!ui->note[0]) return fail("how the sending ended should stay in the stopped view");
    if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE) {
      return fail("a report that has gone should not be sent twice");
    }
    (void)dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
    if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_QUIT) {
      return fail("the last stop should quit the game");
    }

    /* several moments: a slider picks among them, from its own row and from Rewind, stopping at both ends */
    int three[3] = { 10, 60, 300 };
    dp_pause_ui_set_stopped(ui, "This part of the game isn't finished yet. It will stop here again.", "Sends.", three, 3);
    if (ui->focus != 1 || dp_pause_ui_rewind_seconds(ui) != 10) return fail("stopped view should open on Rewind 10 seconds");
    if (dp_pause_ui_step_input(ui, DP_UI_LEFT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE) {
      return fail("the slider should stop at its first moment");
    }
    if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_REWIND_PICK ||
        dp_pause_ui_rewind_seconds(ui) != 60) {
      return fail("Right on Rewind should pick the next moment");
    }
    (void)dp_pause_ui_step_input(ui, DP_UI_UP, 0, 0, 0, 0, &extra_idx);
    if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE ||
        dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_REWIND_PICK ||
        dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE ||
        dp_pause_ui_rewind_seconds(ui) != 300) {
      return fail("the slider's row should pick up to the last moment and stop there");
    }
    dp_pause_ui_render(ui, &frame);
    if (!frame_has_variance(&frame)) return fail("expected a drawn stopped view with its slider");

    /* what the view says is the game's own reason in plain words: a part with no code yet, named or not, or a fault */
    const struct { const char *why; int can_go_back; const char *line; } lines[] = {
      { "The game called 0x0801FF94, which has no code in it yet", 1, "This part of the game isn't finished yet. It will stop here again." },
      { "The game stopped: Unreachable instruction executed", 1, "This part of the game isn't finished yet. It will stop here again." },
      { "The game stopped: Unreachable instruction executed", 0, "This part of the game isn't finished yet." },
      { "The game stopped: Out-of-bounds access in linear memory or a table", 1, "Something went wrong in the game." },
      { "", 0, "Something went wrong in the game." },
      { NULL, 1, "Something went wrong in the game." },
    };
    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++) {
      if (strcmp(dp_pause_stopped_line(lines[i].why, lines[i].can_go_back), lines[i].line) != 0) {
        return fail("the stopped view should say why in plain words");
      }
    }

    /* none: Send report is first, and there is no Rewind to pick */
    dp_pause_ui_set_stopped(ui, NULL, "Sends.", NULL, 0);
    if (ui->focus != 0 || dp_pause_ui_rewind_seconds(ui) != 0 || !ui->stopped_text[0]) {
      return fail("a game that can't go back should open on Send report with a line of its own");
    }
    if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_SEND_REPORT) {
      return fail("with no moment to go back to, the first stop should send the report");
    }
    char words[32];
    dp_pause_ui_span_words(10, words, sizeof words);
    if (strcmp(words, "10 seconds") != 0) return fail("10 seconds in words");
    dp_pause_ui_span_words(60, words, sizeof words);
    if (strcmp(words, "1 minute") != 0) return fail("1 minute in words");
    dp_pause_ui_span_words(300, words, sizeof words);
    if (strcmp(words, "5 minutes") != 0) return fail("5 minutes in words");
  }

  free(bg_pixels);
  free(copies);
  dp_pause_ui_free(ui);
  free(ui);
  printf("test_pause ok\n");
  return 0;
}

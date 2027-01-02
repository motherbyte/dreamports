/* Unit tests for the Web-matching in-game Settings sheet (pause_ui.c) and display scaling helpers (theme.c). */

#include "canvas.h"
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
    { 1280, 760, 1.0f, 1.0f }, { 1920, 1080, 1.0f, 1.0f }, { 2560, 1440, 1.0f, 1.25f }, { 1280, 760, 0.0f, 1.0f },
    { 1280, 760, -2.0f, 1.0f }, { 1280, 760, 400.0f, 1.0f },
    /* what the system asks for, to the nearest quarter */
    { 1920, 1080, 1.04f, 1.0f }, { 1920, 1080, 1.25f, 1.25f }, { 1920, 1080, 1.3333f, 1.25f }, { 1920, 1080, 1.5f, 1.5f },
    { 2560, 1520, 1.6667f, 1.75f }, { 2560, 1520, 2.0f, 2.0f }, { 3840, 2160, 2.25f, 2.25f }, { 3840, 2160, 3.0f, 3.0f },
    /* a window as large as a 4K, 5K or 8K screen, and one as wide but no taller than an ordinary one */
    { 3840, 2160, 1.0f, 2.0f }, { 3840, 2160, 1.25f, 2.0f }, { 3840, 2070, 1.0f, 2.0f }, { 5120, 2880, 1.0f, 3.0f },
    { 7680, 4320, 1.0f, 4.0f }, { 3840, 1440, 1.0f, 1.5f },
    /* a phone, upright and on its side */
    { 1080, 2400, 2.625f, 2.75f }, { 2400, 1080, 2.625f, 2.5f }, { 720, 1600, 2.0f, 2.0f },
    /* never less than 360 by 400 of a menu's own pixels */
    { 719, 900, 2.0f, 1.75f }, { 1280, 799, 2.0f, 1.75f }, { 900, 500, 2.0f, 1.25f }, { 320, 240, 3.0f, 1.0f },
    /* and never more than the 3840 by 2160 one is drawn at: a 4K screen on its side, and a very wide one */
    { 2160, 3840, 1.0f, 2.0f }, { 1200, 2161, 1.0f, 1.25f }, { 5120, 1440, 1.0f, 1.75f }, { 1080, 2400, 1.0f, 1.25f }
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
    ui->view = DP_PAUSE_VIEW_SETTINGS;
    ui->morph_anim = 0;
    const int act = dp_pause_ui_step_input(ui, 0u, 0, 956, y, 1, &extra);
    *sizes += act == DP_PAUSE_ACT_SCALE_NEXT || act == DP_PAUSE_ACT_SCALE_PREV;
    *opacities += act == DP_PAUSE_ACT_OPACITY;
  }
  ui->view = DP_PAUSE_VIEW_SETTINGS;
  ui->morph_anim = 0;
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

static uint32_t seen_at(const dp_frame *f, int x, int y) {
  return f->pixels[y * f->stride_pixels + x];
}

/* Where the sheet is in a picture, inside its frame, and whether the frame's top and bottom lines are whole. Its left
   side is the first column with a long run of the line's colour. */
static int see_sheet(const dp_frame *f, uint32_t line, dp_touch_rect *at) {
  at->h = 0;
  for (int x = 0; x < f->width / 2 && at->h < 100; x++) {
    int run = 0;
    at->h = 0;
    for (int y = 0; y <= f->height; y++) {
      if (y < f->height && seen_at(f, x, y) == line) {
        run++;
        continue;
      }
      if (run > at->h) *at = (dp_touch_rect){ x + 2, y - run, f->width - 2 * (x + 2), run };
      run = 0;
    }
  }
  int whole = at->h >= 100 && at->y >= 2 && at->y + at->h + 2 <= f->height;
  for (int x = at->x; whole && x < at->x + at->w; x++) {
    whole = seen_at(f, x, at->y - 2) == line && seen_at(f, x, at->y - 1) == line &&
            seen_at(f, x, at->y + at->h) == line && seen_at(f, x, at->y + at->h + 1) == line;
  }
  return whole;
}

/* The sheet in a window of this size, wherever its rows are scrolled: its frame is whole, and a notice covers no row and
   moves none. `foot` is how tall the row of keys under the rows is. `room` holds a picture. */
static int check_sheet_at(dp_pause_ui *ui, int w, int h, int foot, uint32_t *room) {
  const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);
  const size_t all = (size_t)w * (size_t)h;
  uint32_t *plain = room, *first = room + all;
  dp_frame f;
  dp_touch_rect was = { 0 }, now = { 0 };
  int strip = 0, top = 0, covered = 0;
  int has_notice = (ui->view == DP_PAUSE_VIEW_SETTINGS || ui->view == DP_PAUSE_VIEW_EXTRAS);
  dp_pause_ui_set_viewport(ui, w, h);
  ui->scroll_top = 0;
  ui->focus = 0;
  ui->keyed = 0;
  for (int turn = 0;; turn++) {
    ui->note[0] = '\0';
    dp_pause_ui_render(ui, &f);
    if (!see_sheet(&f, pal->line, &was)) return fail("the sheet's frame should be whole wherever its rows are");
    if (has_notice) {
      memcpy(plain, f.pixels, all * sizeof *plain);
      dp_pause_ui_set_note(ui, "Sound on", 0);
      dp_pause_ui_render(ui, &f);
      if (!see_sheet(&f, pal->line, &now)) return fail("and with a notice too");
      if (now.x != was.x || now.y != was.y || now.h < was.h) return fail("the sheet should stay where it is with a notice");
      if (now.y + now.h + 10 > h) return fail("and keep clear of the window's edge");
      if (w > 720 && h >= 760 && now.h != was.h + 28) return fail("in a large window the sheet should make room only while a notice shows");
      /* the notice has a strip of its own over the foot: above it nothing is new, and in it no row shows */
      strip = now.h > was.h ? now.h - was.h : 32;
      top = now.y + now.h - foot - strip;
      if (memcmp(plain, f.pixels, (size_t)top * (size_t)w * sizeof *plain) != 0) return fail("a notice should neither move nor cover a row");
      if (turn == 0) memcpy(first, f.pixels, all * sizeof *first);
      const int cut = now.h == was.h;
      int words = 0, close = 0, line = 0;
      for (int y = top; y < top + strip; y++) {
        for (int x = now.x; x < now.x + now.w; x++) {
          const uint32_t c = seen_at(&f, x, y);
          if (c != first[y * w + x]) return fail("nothing of a row should show under a notice");
          words += c == pal->dim;
          close += c == pal->dim && cut && y < top + 6;
          line += c == pal->line && y < top + 2;
        }
      }
      if (words < 40 || close) return fail("a notice should be there to read, clear of what is above it");
      /* a line parts it from rows that are cut there, as over the foot */
      if (line != (cut ? now.w * 2 : 0)) return fail("a line should part a notice from rows that are cut");
      dp_pause_ui_tick(ui, 4800u); /* and Paused blinks as it did */
      dp_pause_ui_render(ui, &f);
      if (memcmp(plain, f.pixels, all * sizeof *plain) != 0) return fail("once a notice has gone all should be as it was");
    }
    if (!dp_pause_ui_scroll_wheel(ui, -1)) break;
    dp_pause_ui_tick(ui, 2400u); /* settle smooth scroll while keeping Paused blink phase */
  }
  if (has_notice) {
    dp_pause_ui_set_note(ui, "Sound on", 0);
    if (dp_pause_ui_scroll_wheel(ui, -1)) return fail("the rows should end where they do without a notice");
  }
  /* at their end the rows leave the strip free, so the last one is seen whole over a notice */
  if (has_notice && now.h == was.h) {
    for (int y = top; y < top + strip; y++) {
      for (int x = now.x; x < now.x + now.w; x++) covered += plain[y * w + x] != pal->paper;
    }
  }
  return covered ? fail("the last row should be seen whole above a notice") : 0;
}

/* On a small phone held upright: the row a notice is about comes up out of its strip, and a finger is on it still. */
static int check_pressed_row(dp_pause_ui *ui) {
  int extra = -1;
  ui->note[0] = '\0';
  const int end = scroll_to_the_end(ui);
  dp_pause_ui_set_viewport(ui, 360, 640);
  const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);
  dp_frame f0;
  dp_touch_rect sh = { 0 };
  dp_pause_ui_render(ui, &f0);
  if (!see_sheet(&f0, pal->line, &sh)) return fail("phone sheet should have a whole frame");
  const int sheet_bot = sh.y + sh.h;
  const int note_top = sheet_bot - 32;
  int came_up = 0;
  for (int from = 0; from <= end; from += 7) {
    for (int y = 76; y < sheet_bot; y += 3) {
      ui->scroll_top = from;
      ui->note[0] = '\0';
      const int act = dp_pause_ui_step_input(ui, 0u, 0, 320, y, 1, &extra);
      const int which = extra;
      ui->view = DP_PAUSE_VIEW_SETTINGS;
      ui->morph_anim = 0;
      if (act != DP_PAUSE_ACT_TOGGLE_SOUND) continue;
      dp_pause_ui_set_note(ui, "Sound on", 0);
      const int again = dp_pause_ui_step_input(ui, 0u, 0, 320, y, 1, &extra);
      if (y >= note_top ? again != DP_PAUSE_ACT_NONE : again != act || extra != which) return fail("a finger should be on the same row still");
      if (ui->scroll_top == from) continue;
      came_up++;
      /* right above the strip is the row that was pressed, and under it the next is out of sight */
      if (dp_pause_ui_step_input(ui, 0u, 0, 320, note_top - 1, 1, &extra) != act || extra != which) return fail("the row should come up no further than it has to");
      ui->scroll_top++;
      if (dp_pause_ui_step_input(ui, 0u, 0, 320, note_top - 1, 1, &extra) == act && extra == which) return fail("the row should come up whole");
    }
  }
  if (!came_up) return fail("no row was under a notice in this check");

  /* by key the ring around it is seen whole too, two lines of two pixels, and so is the one around each row after it */
  const uint32_t blue = pal->blue;
  dp_frame f;
  ui->note[0] = '\0';
  ui->scroll_top = 0;
  ui->focus = 0;
  dp_pause_ui_tick(ui, 4800u);
  for (int i = 0; i < 8; i++) (void)dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra);
  if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra) != DP_PAUSE_ACT_TOGGLE_SOUND) return fail("expected Sound to be the ninth row");
  const int by_key = ui->scroll_top;
  dp_pause_ui_set_note(ui, "Sound on", 0);
  if (by_key <= 0 || ui->scroll_top != by_key) return fail("a row picked by key should be clear of a notice before it comes");
  for (int row = 8; row < 11; row++) {
    dp_pause_ui_tick(ui, 600u);
    dp_pause_ui_render(ui, &f);
    int lines = 0;
    for (int y = 0; y < f.height; y++) {
      int across = 0;
      for (int x = 0; x < f.width; x++) across += seen_at(&f, x, y) == blue;
      lines += across > 250;
    }
    if (lines != 4) return fail("the ring around the row should be seen whole above a notice");
    if (row == 9 && ui->scroll_top != by_key + 54) return fail("a key should move the rows as far with a notice as without");
    if (row == 10 && ui->scroll_top != end) return fail("the last row should bring the rows to their end");
    (void)dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra);
  }
  /* and a row reached some other way, by a wheel say, comes up with its ring */
  ui->note[0] = '\0';
  ui->focus = 8;
  ui->scroll_top = by_key - 34;
  dp_pause_ui_set_note(ui, "Sound on", 0);
  if (ui->scroll_top != by_key) return fail("a row under a notice should come up with the ring around it");

  /* a notice goes with its page */
  ui->focus = 1;
  (void)dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra);
  if (ui->view != DP_PAUSE_VIEW_QUIT || ui->note[0]) return fail("a notice should go as its page does");
  ui->view = DP_PAUSE_VIEW_SETTINGS;
  ui->morph_anim = 0;

  /* rows scrolled to their end, in a window that then shows them all */
  ui->scroll_top = end;
  dp_pause_ui_set_viewport(ui, 800, 1280);
  dp_pause_ui_render(ui, &f);
  if (end <= 0 || ui->scroll_top != 0) return fail("a window with room for every row should show the first");
  return 0;
}

/* The drop shadow below the sheet must have no unshadowed gap along the bottom edge. */
static int check_bottom_shadow(dp_pause_ui *ui) {
  const dp_theme_mode was_mode = ui->theme_mode;
  const dp_theme_pref was_pref = ui->theme_pref;
  dp_pause_ui_set_viewport(ui, 1280, 760);
  dp_pause_ui_set_input_mode(ui, DP_UI_INPUT_KEYS, 0);
  ui->view = DP_PAUSE_VIEW_SETTINGS;
  ui->morph_anim = 0;
  ui->open_anim = 0;
  ui->close_anim = 0;
  for (int m = 0; m < 2; m++) {
    dp_theme_mode mode = m ? DP_THEME_MODE_DARK : DP_THEME_MODE_LIGHT;
    dp_pause_ui_set_theme(ui, m ? DP_THEME_DARK : DP_THEME_LIGHT, mode);
    const dp_theme_palette *pal = dp_theme_palette_for(mode);
    dp_frame f;
    dp_pause_ui_render(ui, &f);
    dp_touch_rect sh = { 0 };
    if (!see_sheet(&f, pal->line, &sh)) return fail("shadow check expected whole sheet frame");
    if (!ui->bg_blurred) return fail("shadow check expected blurred backdrop");
    /* Immediately below the 2px bottom border (y = sh.y + sh.h + 2 .. sh.y + sh.h + 10), every pixel across the
       sheet's middle must be darker than the unshadowed blurred backdrop (no bright transparent strip). */
    int cx = sh.x + sh.w / 2;
    int bot_border_end = sh.y + sh.h + 2;
    for (int dy = 0; dy < 10; dy++) {
      int y = bot_border_end + dy;
      if (y >= f.height) break;
      uint32_t px = seen_at(&f, cx, y);
      uint32_t bg = ui->bg_blurred[y * ui->bg_w + cx];
      int luma_px = (int)(px & 0xFFu) + (int)((px >> 8) & 0xFFu) + (int)((px >> 16) & 0xFFu);
      int luma_bg = (int)(bg & 0xFFu) + (int)((bg >> 8) & 0xFFu) + (int)((bg >> 16) & 0xFFu);
      if (luma_bg > 30 && luma_px >= luma_bg) {
        fprintf(stderr, "mode %d dy=%d: shadow pixel luma %d >= bg luma %d\n", m, dy, luma_px, luma_bg);
        return fail("bottom drop shadow should cover the strip directly beneath the sheet");
      }
    }
  }
  dp_pause_ui_set_theme(ui, was_pref, was_mode);
  return 0;
}

static int check_frame_and_notice(dp_pause_ui *ui) {
  static const struct { int w, h, touch, foot; } on[] = {
    /* phones, upright and on their side, a tablet, and computers' windows, two of them low */
    { 360, 640, 1, 0 }, { 393, 873, 1, 0 }, { 960, 432, 1, 0 }, { 800, 1280, 1, 0 }, { 1280, 760, 0, 48 }, { 1280, 510, 0, 48 }, { 640, 400, 0, 0 }
  };
  const dp_ui_input_mode mode = ui->input_mode;
  const uint32_t extras = ui->extra_count;
  const int opacity = ui->touch_opacity;
  uint32_t *room = (uint32_t *)malloc((size_t)(1280 * 1280) * 2u * sizeof *room);
  int bad = !room;
  dp_pause_ui_tick(ui, 4800u); /* what was still moving is still */
  for (size_t i = 0; !bad && i < sizeof on / sizeof on[0]; i++) {
    dp_pause_ui_set_input_mode(ui, on[i].touch ? DP_UI_INPUT_TOUCH : DP_UI_INPUT_KEYS, 0);
    /* with no extras the left column is the longer one */
    for (int none = 0; !bad && none < 2; none++) {
      ui->extra_count = none ? 0u : extras;
      bad = check_sheet_at(ui, on[i].w, on[i].h, on[i].foot, room);
      if (bad) fprintf(stderr, "%dx%d with %d extras, scrolled %d\n", on[i].w, on[i].h, (int)ui->extra_count, ui->scroll_top);
    }
  }
  /* windows that have just the room for the rows, and just not for a notice under them */
  ui->extra_count = extras;
  dp_pause_ui_set_input_mode(ui, DP_UI_INPUT_TOUCH, 0);
  for (int h = 640; !bad && h <= 860; h += 11) {
    bad = check_sheet_at(ui, 393, h, 0, room);
    if (bad) fprintf(stderr, "393x%d, scrolled %d\n", h, ui->scroll_top);
  }
  ui->view = DP_PAUSE_VIEW_EXTRAS;
  dp_pause_ui_set_input_mode(ui, DP_UI_INPUT_KEYS, 0);
  if (!bad) bad = check_sheet_at(ui, 1280, 760, 48, room);
  dp_pause_ui_set_input_mode(ui, DP_UI_INPUT_TOUCH, 0);
  if (!bad) bad = check_sheet_at(ui, 360, 640, 0, room);
  ui->view = DP_PAUSE_VIEW_QUIT;
  if (!bad) bad = check_sheet_at(ui, 640, 240, 0, room);
  ui->view = DP_PAUSE_VIEW_SETTINGS;
  if (!bad) bad = check_pressed_row(ui);
  if (!bad) bad = check_bottom_shadow(ui);
  free(room);
  dp_pause_ui_set_viewport(ui, 1280, 760);
  dp_pause_ui_set_input_mode(ui, mode, 0);
  ui->touch_opacity = opacity;
  ui->note[0] = '\0';
  ui->scroll_top = 0;
  ui->focus = 0;
  return bad;
}

/* The buttons' opacity under a finger: one that lands on the slider moves it wherever it goes from there, and one that
   lands anywhere else moves the rows, which stay where they are meanwhile. */
static int check_slider(dp_pause_ui *ui) {
  const int was = ui->touch_opacity, focus = ui->focus;
  const int scroll = scroll_to_the_end(ui);
  dp_pause_ui_set_viewport(ui, 360, 640);
  int x0 = 1 << 20, y0 = 1 << 20, x1 = -1, y1 = -1, on = 0, act = 0;
  /* the rows end some pixels over the window's foot, and what of the slider is under that takes no finger */
  int foot = 0, whole = 0;
  for (int down = 0; down <= scroll; down++) {
    int seen = 0;
    ui->scroll_top = down;
    for (int y = 0; y < ui->vp_h; y++) {
      if (!dp_pause_ui_slide(ui, 1, 270, y, 270, &act)) continue;
      seen++;
      if (y > foot) foot = y;
    }
    if (down == 0 && seen) return fail("the slider starts under the sheet's edge");
    whole += seen == 52;
  }
  if (!whole || foot >= ui->vp_h - 2) return fail("a finger past the sheet's edge should be on none of its rows");
  for (int y = 0; y < ui->vp_h; y++) {
    for (int x = 0; x < ui->vp_w; x++) {
      if (!dp_pause_ui_slide(ui, 1, x, y, x, &act)) continue;
      if (ui->active_slider_kind != 11) continue; /* STOP_OPACITY */
      on++;
      if (x < x0) x0 = x;
      if (x > x1) x1 = x;
      if (y < y0) y0 = y;
      if (y > y1) y1 = y;
    }
  }
  /* full row height (52) across x >= slider_x - 16 up to the row's right edge (100 + 32 = 132) */
  if (on != 132 * 52 || x1 - x0 != 131 || y1 - y0 != 51) return fail("slider touch box should span full row height from slider_x - 16");
  const int y = (y0 + y1) / 2;
  int last = -1, steps = 0;
  if (!dp_pause_ui_slide(ui, 1, x0 + 2, y, x0 + 2, &act) || ui->touch_opacity != DP_TOUCH_OPACITY_MIN) return fail("its left end is the least");
  for (int x = x0 - 60; x <= x1 + 60; x++) {
    if (!dp_pause_ui_slide(ui, 0, x0 + 2, y, x, &act)) return fail("a finger that landed on it should keep it wherever it goes");
    if ((act == DP_PAUSE_ACT_OPACITY) != (last >= 0 && ui->touch_opacity != last)) return fail("and tell of each step");
    if (ui->touch_opacity < last) return fail("which go one way with it");
    steps += act == DP_PAUSE_ACT_OPACITY;
    last = ui->touch_opacity;
  }
  if (last != DP_TOUCH_OPACITY_MAX || steps != (DP_TOUCH_OPACITY_MAX - DP_TOUCH_OPACITY_MIN) / DP_TOUCH_OPACITY_STEP) {
    return fail("from the least to the most");
  }
  if (ui->scroll_top != scroll) return fail("with the rows where they were");
  if (dp_pause_ui_slide(ui, 1, x0 - 4, y, x1, &act) || dp_pause_ui_slide(ui, 0, x0 - 4, y, x1, &act) || act != DP_PAUSE_ACT_NONE) {
    return fail("one that landed beside it shouldn't have it, even as it goes over it");
  }
  /* and the rows go by the pixel, no further than either end */
  if (!dp_pause_ui_scroll_pixels(ui, -7) || ui->scroll_top != scroll - 7) return fail("the rows should go down by 7");
  if (!dp_pause_ui_scroll_pixels(ui, 100) || ui->scroll_top != scroll || dp_pause_ui_scroll_pixels(ui, 1)) return fail("and up to their end");
  if (!dp_pause_ui_scroll_pixels(ui, -10000) || ui->scroll_top != 0 || dp_pause_ui_scroll_pixels(ui, -1)) return fail("and to their start");
  ui->touch_opacity = was;
  ui->focus = focus;
  dp_pause_ui_set_viewport(ui, 1280, 760);
  return 0;
}

/* Where the sheet's opacity or rewind slider is in the window, its frame included, found with a finger. */
static int find_slider(dp_pause_ui *ui, dp_touch_rect *at) {
  int x0 = -1, y0 = -1, act = 0;
  /* Scan bottom-up so Settings finds the bottom Opacity slider (not Sound volume above it) */
  for (int y = ui->vp_h - 1; x0 < 0 && y >= 0; y -= 16) {
    for (int x = ui->vp_w - 1; x0 < 0 && x >= 0; x -= 20) {
      if (dp_pause_ui_slide(ui, 1, x, y, x, &act) && ui->active_slider_kind != 9) x0 = x, y0 = y;
    }
  }
  if (x0 < 0) return 0;
  int kind = ui->active_slider_kind;
  int x1 = x0, y1 = y0;
  while (dp_pause_ui_slide(ui, 1, x0 - 1, y0, x0, &act) && ui->active_slider_kind == kind) x0--;
  while (dp_pause_ui_slide(ui, 1, x1 + 1, y0, x1, &act) && ui->active_slider_kind == kind) x1++;
  while (dp_pause_ui_slide(ui, 1, x0, y0 - 1, x0, &act) && ui->active_slider_kind == kind) y0--;
  while (dp_pause_ui_slide(ui, 1, x0, y1 + 1, x0, &act) && ui->active_slider_kind == kind) y1++;
  *at = (dp_touch_rect){ x0, y0, x1 + 1 - x0, y1 + 1 - y0 };
  return at->h >= 52;
}

/* A press beside the Button opacity slider, on the row's words or its number, only picks the row, while one on the slider
   goes from the least to the most: on a computer, and on a phone upright and on its side. */
static int check_slider_words(dp_pause_ui *ui) {
  static const struct { int w, h; } on[] = { { 1280, 760 }, { 360, 640 }, { 393, 873 }, { 873, 393 } };
  const int was = ui->touch_opacity, focus = ui->focus;
  for (size_t i = 0; i < sizeof on / sizeof on[0]; i++) {
    int act = 0, extra = -1, words = 0;
    dp_touch_rect at;
    dp_pause_ui_set_viewport(ui, on[i].w, on[i].h);
    for (int turn = 0; turn < 100; turn++) (void)dp_pause_ui_scroll_wheel(ui, -1);
    dp_pause_ui_tick(ui, 2400u);
    if (!find_slider(ui, &at)) return fail("the slider should be whole in sight at the rows' end");
    const int row = ui->focus;
    /* the row is 52 high, matching the slider's vertical touch span */
    for (int y = at.y; y < at.y + at.h; y++) {
      for (int x = 0; x < at.x - 6; x++) {
        ui->touch_opacity = 60;
        ui->focus = 0;
        act = dp_pause_ui_step_input(ui, 0u, 0, x, y, 1, &extra);
        words += ui->focus == row;
        ui->view = DP_PAUSE_VIEW_SETTINGS; /* a row in the other column may have opened another */
        ui->morph_anim = 0;
        if (act == DP_PAUSE_ACT_OPACITY || ui->touch_opacity != 60) {
          fprintf(stderr, "%dx%d, at %d, %d\n", on[i].w, on[i].h, x, y);
          return fail("a press on the words beside the slider shouldn't move it");
        }
      }
    }
    if (words < 52 * 100) return fail("though it should pick the row");
    for (int end = 0; end < 2; end++) {
      ui->touch_opacity = 60;
      act = dp_pause_ui_step_input(ui, 0u, 0, end ? at.x + at.w - 1 : at.x, at.y + at.h / 2, 1, &extra);
      if (act != DP_PAUSE_ACT_OPACITY || ui->touch_opacity != (end ? DP_TOUCH_OPACITY_MAX : DP_TOUCH_OPACITY_MIN)) {
        return fail("a press on either end of the slider should");
      }
    }
  }
  ui->touch_opacity = was;
  ui->focus = focus;
  ui->scroll_top = 0;
  dp_pause_ui_set_viewport(ui, 1280, 760);
  return 0;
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
  if (ui->view != DP_PAUSE_VIEW_QUIT || ui->focus != 1) {
    return fail("expected Quit view focused on Back to the game (1, with header Back at 0)");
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

  /* Reset focus to top and test right-column controls: Achievements (6), Extras button (7), Sound (8), Resolution (9), Opacity (10) */
  ui->view = DP_PAUSE_VIEW_SETTINGS;
  ui->morph_anim = 0;
  ui->focus = 0;
  dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx);
  if (ui->focus != 6) return fail("expected DP_UI_RIGHT from top-left to land on Achievements (stop 6)");

  /* Down -> Extras button (7); Activate opens dedicated Extras sub-view focused on Extra 0 (index 1, header Back at 0) */
  dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
  if (ui->focus != 7) return fail("expected Extras button at stop 7");
  if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE ||
      ui->view != DP_PAUSE_VIEW_EXTRAS || ui->focus != 1) {
    return fail("activating Extras button should open Extras sub-view focused on first extra (index 1)");
  }
  dp_pause_ui_tick(ui, 120u);
  dp_pause_ui_render(ui, &frame);
  dp_pause_ui_tick(ui, 500u);
  dp_pause_ui_render(ui, &frame);
  if (frame.width != 1280 || frame.height != 760 || !frame_has_variance(&frame)) {
    return fail("expected non-empty 1280x760 Extras view frame");
  }
  int act = dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx);
  if (act != DP_PAUSE_ACT_TOGGLE_EXTRA || extra_idx != 0) {
    return fail("expected DP_PAUSE_ACT_TOGGLE_EXTRA for extra 0 in Extras view");
  }
  dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
  act = dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx);
  if (act != DP_PAUSE_ACT_TOGGLE_EXTRA || extra_idx != 1) {
    return fail("expected DP_PAUSE_ACT_TOGGLE_EXTRA for extra 1 in Extras view");
  }
  /* Back returns to Settings restoring focus on Extras button (7) */
  if (dp_pause_ui_step_input(ui, DP_UI_BACK, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE) {
    return fail("back from Extras view should return NONE");
  }
  dp_pause_ui_tick(ui, 600u);
  if (ui->view != DP_PAUSE_VIEW_SETTINGS || ui->focus != 7) {
    return fail("expected return to Settings with Extras button focused (7)");
  }

  /* Down from Extras (7) -> Sound (8) */
  dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
  if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_TOGGLE_SOUND) {
    return fail("expected DP_PAUSE_ACT_TOGGLE_SOUND at stop 8");
  }

  /* Down -> Resolution scale (9) */
  dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
  if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_SCALE_NEXT) {
    return fail("expected DP_PAUSE_ACT_SCALE_NEXT on Resolution right press");
  }
  if (dp_pause_ui_step_input(ui, DP_UI_LEFT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_SCALE_PREV) {
    return fail("expected DP_PAUSE_ACT_SCALE_PREV on Resolution left press");
  }

  /* Down -> Button opacity slider (10) */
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
  /* Pressing Left at opacity minimum in two-column mode exits cleanly to the left column (no focus trap) */
  if (ui->focus >= 6) {
    return fail("Left at slider minimum in two-column layout should return cleanly to left column");
  }
  ui->focus = 10;

  /* Resolution is there only where the picked size counts. Where the touch buttons say how large the game is, Button opacity
     comes right after Sound, by key and by press, and on a phone the sheet is a row shorter. */
  {
    int sizes = 0, opacities = 0;
    press_down_the_rows(ui, &sizes, &opacities);
    if (sizes != 52 || opacities != 52) return fail("expected a row to pick a size in and one for the buttons' opacity");
    const int scroll = scroll_to_the_end(ui);
    ui->size_settled = 1;
    if (scroll <= 54 || scroll_to_the_end(ui) != scroll - 54) return fail("without Resolution the rows should close up");
    press_down_the_rows(ui, &sizes, &opacities);
    if (sizes != 0 || opacities != 52) return fail("no press should pick a size that says nothing");
    ui->focus = 8;
    if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_TOGGLE_SOUND ||
        dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE ||
        dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_OPACITY) {
      return fail("Button opacity should come right after Sound");
    }
    dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
    if (ui->focus != 0) return fail("and be the last row");
    ui->size_settled = 0;
  }

  if (check_slider(ui) || check_slider_words(ui)) return 1;
  if (check_frame_and_notice(ui)) return 1;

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
    /* and by a press on the slider, not on the words beside it */
    dp_touch_rect at;
    if (!find_slider(ui, &at)) return fail("the slider should be in sight");
    ui->rewind_pick = 2;
    if (dp_pause_ui_step_input(ui, 0u, 0, at.x - 7, at.y + 10, 1, &extra_idx) != DP_PAUSE_ACT_NONE ||
        dp_pause_ui_step_input(ui, 0u, 0, at.x - 90, at.y + 10, 1, &extra_idx) != DP_PAUSE_ACT_NONE ||
        dp_pause_ui_rewind_seconds(ui) != 300 || ui->focus != 0) {
      return fail("a press on the words should only pick the slider's row");
    }
    if (dp_pause_ui_step_input(ui, 0u, 0, at.x, at.y + 10, 1, &extra_idx) != DP_PAUSE_ACT_REWIND_PICK ||
        dp_pause_ui_rewind_seconds(ui) != 10) {
      return fail("a press on the slider's left end should pick the first moment");
    }
    dp_pause_ui_render(ui, &frame);
    if (!frame_has_variance(&frame)) return fail("expected a drawn stopped view with its slider");

    /* what the view says is the game's own reason in plain words: a part with no code yet, named or not, or a fault */
    const struct { const char *why; int can_go_back; const char *line; } lines[] = {
      { "The game called 0x0801FF94, which has no code in it yet", 1, "This part of the game isn't finished yet. It will stop here again." },
      { "The game stopped: Unreachable instruction executed", 1, "This part of the game isn't finished yet. It will stop here again." },
      { "The game stopped: Unreachable instruction executed", 0, "This part of the game isn't finished yet." },
      { "The game stopped: Out-of-bounds access in linear memory or a table", 1, "Something went wrong in the game." },
      { "The game crashed (signal 11).", 0, "The game crashed. Your saves are kept." },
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

  /* Verify [M] Sound shortcut, Resolution < / > click hitboxes, focusable header Back, mouse drag, Home/End, smooth scroll, & sound cues */
  {
    ui->view = DP_PAUSE_VIEW_SETTINGS;
    ui->morph_anim = 0;
    ui->close_anim = 0;
    ui->focus = 0;
    dp_pause_ui_set_viewport(ui, 1280, 760);
    dp_pause_ui_set_input_mode(ui, DP_UI_INPUT_KEYS, 0);
    (void)dp_pause_ui_take_sound(ui);

    /* DP_UI_SOUND toggles sound in Settings, Quit, Extras, and is ignored in Stopped */
    if (dp_pause_ui_step_input(ui, DP_UI_SOUND, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_TOGGLE_SOUND) {
      return fail("DP_UI_SOUND in Settings should toggle sound");
    }

    /* Home / End + sound cues */
    dp_pause_ui_step_input(ui, DP_UI_END, 0, 0, 0, 0, &extra_idx);
    if (ui->focus != 10 || dp_pause_ui_take_sound(ui) != DP_UI_SND_MOVE) {
      return fail("DP_UI_END should jump to last stop and emit MOVE");
    }
    dp_pause_ui_step_input(ui, DP_UI_END, 0, 0, 0, 0, &extra_idx);
    if (dp_pause_ui_take_sound(ui) != DP_UI_SND_EDGE) {
      return fail("DP_UI_END at end should emit EDGE");
    }
    dp_pause_ui_step_input(ui, DP_UI_HOME, 0, 0, 0, 0, &extra_idx);
    if (ui->focus != 0 || dp_pause_ui_take_sound(ui) != DP_UI_SND_MOVE) {
      return fail("DP_UI_HOME should jump to stop 0 and emit MOVE");
    }

    /* Header Back button focusable via Up from stop 0 in Quit and Extras views */
    ui->focus = 1;
    dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx);
    if (ui->view != DP_PAUSE_VIEW_QUIT || dp_pause_ui_take_sound(ui) != DP_UI_SND_OPEN) {
      return fail("opening Quit should emit OPEN");
    }
    dp_pause_ui_tick(ui, 600u);
    if (dp_pause_ui_step_input(ui, DP_UI_SOUND, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_TOGGLE_SOUND) {
      return fail("DP_UI_SOUND in Quit should toggle sound");
    }
    dp_pause_ui_step_input(ui, DP_UI_UP, 0, 0, 0, 0, &extra_idx);
    if (ui->focus != 0) return fail("Up from stop 1 in Quit should focus header Back at index 0");
    dp_pause_ui_render(ui, &frame);
    dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx);
    if (ui->view != DP_PAUSE_VIEW_SETTINGS || ui->focus != 1 || dp_pause_ui_take_sound(ui) != DP_UI_SND_CLOSE) {
      return fail("activating focused header Back in Quit should return to Settings and emit CLOSE");
    }
    dp_pause_ui_tick(ui, 600u);

    /* Hide STOP_OPACITY cleanly when touch controls are inactive */
    dp_pause_ui_set_touch_visible(ui, 0);
    ui->focus = 0;
    dp_pause_ui_step_input(ui, DP_UI_END, 0, 0, 0, 0, &extra_idx);
    if (ui->focus != 9) return fail("hiding touch opacity should remove last stop from Settings");
    dp_pause_ui_render(ui, &frame);
    dp_pause_ui_set_touch_visible(ui, 1);

    /* Live Volume adjustment on STOP_SOUND + Left-at-0 column exit */
    ui->focus = 8;
    dp_pause_ui_set_volume(ui, 50);
    if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_VOLUME ||
        dp_pause_ui_volume(ui) != 55) {
      return fail("Right on Sound row should raise volume by 5%");
    }
    if (dp_pause_ui_step_input(ui, DP_UI_LEFT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_VOLUME ||
        dp_pause_ui_volume(ui) != 50) {
      return fail("Left on Sound row should lower volume by 5%");
    }
    dp_pause_ui_set_volume(ui, 0);
    if (dp_pause_ui_step_input(ui, DP_UI_LEFT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE || ui->focus >= 6) {
      return fail("Left at 0% volume in two-column layout should return cleanly to left column");
    }
    dp_pause_ui_set_volume(ui, 100);

    /* Voluntary Rewind row in DP_PAUSE_VIEW_SETTINGS when rewind history is available */
    {
      int rsecs[3] = { 10, 60, 300 };
      dp_pause_ui_set_rewind_available(ui, rsecs, 3);
      ui->view = DP_PAUSE_VIEW_SETTINGS;
      ui->focus = 7; /* Extras button -> Down lands on Rewind row (8) */
      dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_REWIND_PICK ||
          dp_pause_ui_rewind_seconds(ui) != 60) {
        return fail("voluntary Rewind row should step rewind moments via Right");
      }
      if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_REWIND) {
        return fail("activating voluntary Rewind row should return DP_PAUSE_ACT_REWIND");
      }
      dp_pause_ui_render(ui, &frame);
      dp_pause_ui_set_rewind_available(ui, NULL, 0);
    }

    /* dp_pause_ui_is_animating reports 0 when settled and 1 while open/close/morph/note run */
    ui->view = DP_PAUSE_VIEW_SETTINGS;
    ui->note[0] = '\0';
    ui->open_anim = 0;
    ui->close_anim = 0;
    ui->morph_anim = 0;
    ui->rows_kind = 0;
    ui->cover_anim = 0;
    ui->switch_anim_ms = 0u;
    ui->scroll_top = 0;
    ui->scroll_vis = 0.0;
    if (dp_pause_ui_is_animating(ui) != 0) return fail("settled pause sheet should report is_animating == 0");
    dp_pause_ui_begin_open(ui, DP_MOTION_FULL);
    if (dp_pause_ui_is_animating(ui) != 1) return fail("opening pause sheet should report is_animating == 1");
    dp_pause_ui_tick(ui, 1200u);
    if (dp_pause_ui_is_animating(ui) != 0) return fail("finished open animation should report is_animating == 0");

    /* Quarter-res blur backdrop works cleanly at 4K without error */
    dp_pause_ui_set_viewport(ui, 3840, 2160);
    dp_pause_ui_render(ui, &frame);
    if (frame.width != 3840 || frame.height != 2160 || !frame_has_variance(&frame)) {
      return fail("4K pause backdrop render failed");
    }
    dp_pause_ui_set_viewport(ui, 1280, 760);

    /* Resolution < / > click hitboxes using exact pill bounds */
    ui->display_scale = DP_DISPLAY_SCALE_2X;
    {
      int prev_hits = 0, next_hits = 0;
      const char *pill = "< 2x >";
      int pw = dp_font_measure(DP_FONT_13_5, pill);
      /* In 1280x760: sheet_x=260, right_x=392, right_w=344 -> row right edge = 260+392+344 = 996; pill ends at 996-16=980 */
      int pill_x = 980 - pw;
      int res_y = -1;
      for (int y = 0; y < 760; y++) {
        ui->view = DP_PAUSE_VIEW_SETTINGS;
        ui->morph_anim = 0;
        int a = dp_pause_ui_step_input(ui, 0u, 0, pill_x + 2, y, 1, &extra_idx);
        if (a == DP_PAUSE_ACT_SCALE_PREV) { prev_hits++; res_y = y; }
        ui->view = DP_PAUSE_VIEW_SETTINGS;
        ui->morph_anim = 0;
        int b = dp_pause_ui_step_input(ui, 0u, 0, pill_x + pw - 2, y, 1, &extra_idx);
        if (b == DP_PAUSE_ACT_SCALE_NEXT) next_hits++;
      }
      ui->view = DP_PAUSE_VIEW_SETTINGS;
      ui->morph_anim = 0;
      if (prev_hits != 52 || next_hits != 52 || res_y < 0) {
        return fail("Resolution < / > click hitboxes should match exact pill halves");
      }
    }

    /* Mouse drag on Opacity slider while mouse_down is active */
    dp_touch_rect sbox;
    if (!find_slider(ui, &sbox)) return fail("opacity slider should be findable for mouse drag test");
    ui->touch_opacity = DP_TOUCH_OPACITY_MIN;
    dp_pause_ui_set_mouse(ui, sbox.x + 2, sbox.y + sbox.h / 2, 1);
    (void)dp_pause_ui_step_input(ui, 0u, 0, sbox.x + 2, sbox.y + sbox.h / 2, 1, &extra_idx);
    dp_pause_ui_set_mouse(ui, sbox.x + sbox.w - 2, sbox.y + sbox.h / 2, 1);
    if (dp_pause_ui_step_input(ui, 0u, 0, sbox.x + sbox.w - 2, sbox.y + sbox.h / 2, 0, &extra_idx) != DP_PAUSE_ACT_OPACITY ||
        ui->touch_opacity != DP_TOUCH_OPACITY_MAX) {
      return fail("mouse drag across opacity slider should update opacity to max");
    }
    dp_pause_ui_set_mouse(ui, sbox.x + sbox.w - 2, sbox.y + sbox.h / 2, 0);

    /* Pad footer renders cleanly in PAD mode across Xbox/PS/Nintendo without crashing */
    dp_pause_ui_set_input_mode(ui, DP_UI_INPUT_PAD, 1);
    dp_ui_set_pad_style(DP_UI_PAD_STYLE_PS);
    ui->view = DP_PAUSE_VIEW_QUIT;
    dp_pause_ui_render(ui, &frame);
    dp_ui_set_pad_style(DP_UI_PAD_STYLE_NINTENDO);
    dp_pause_ui_render(ui, &frame);
    dp_ui_set_pad_style(DP_UI_PAD_STYLE_XBOX);

    /* Empty Extras view renders cleanly with focusable Back */
    ui->extra_count = 0u;
    ui->view = DP_PAUSE_VIEW_EXTRAS;
    ui->focus = 0;
    dp_pause_ui_render(ui, &frame);
    dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx);
    if (ui->view != DP_PAUSE_VIEW_SETTINGS) return fail("empty Extras view stop 0 should be header Back");

    /* Stopped view ignores DP_UI_SOUND */
    dp_pause_ui_set_stopped(ui, "Something went wrong.", "Promise.", NULL, 0);
    if (dp_pause_ui_step_input(ui, DP_UI_SOUND, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE) {
      return fail("DP_UI_SOUND should be ignored in Stopped view");
    }

    /* Pause 3-tab header (Play | States | Display), States tab, and Display tab */
    {
      dp_pause_ui_set_viewport(ui, 1280, 760);
      dp_pause_ui_set_theme(ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
      dp_pause_ui_set_input_mode(ui, DP_UI_INPUT_PAD, 1);
      ui->view = DP_PAUSE_VIEW_SETTINGS;
      ui->morph_anim = 0;
      ui->focus = 0;
      dp_pause_ui_set_speed(ui, 100);

      /* LB/RB cycles top-level tabs: Play -> States -> Display -> Play */
      if (dp_pause_ui_step_input(ui, DP_UI_TAB_NEXT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE ||
          ui->view != DP_PAUSE_VIEW_STATES) {
        return fail("RB from Play tab should switch to States tab");
      }
      dp_pause_ui_tick(ui, 600u);
      /* Unsupported states renders clean empty state while Speed & Screenshot remain usable */
      dp_pause_ui_set_states(ui, 0, NULL, 1796904000000ULL);
      dp_pause_ui_render(ui, &frame);
      if (!frame_has_variance(&frame)) return fail("unsupported States tab should render cleanly");
      if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_SPEED ||
          ui->game_speed != 200 || ui->display.game_speed != 200) {
        return fail("Right on Game speed should step 100 -> 200");
      }
      dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_SCREENSHOT) {
        return fail("activating Take screenshot button should emit DP_PAUSE_ACT_SCREENSHOT");
      }

      /* Populate 4 Save State slots (slot 0 occupied with thumbnail, slot 1 empty, slot 2 occupied) */
      dp_pause_state_slot slots_s[DP_PAUSE_STATE_SLOTS];
      memset(slots_s, 0, sizeof slots_s);
      slots_s[0].exists = 1;
      slots_s[0].timestamp_ms = 1796904000000ULL - 3600000ULL;
      slots_s[0].bytes = 131072u;
      slots_s[0].thumb_pixels = bg_pixels;
      slots_s[0].thumb_w = 240;
      slots_s[0].thumb_h = 160;
      slots_s[0].thumb_stride = 240;
      slots_s[2].exists = 1;
      slots_s[2].timestamp_ms = 1796904000000ULL - 90000000ULL;
      slots_s[2].bytes = 65536u;
      dp_pause_ui_set_states(ui, 1, slots_s, 1796904000000ULL);
      dp_pause_ui_render(ui, &frame);
      if (!frame_has_variance(&frame)) return fail("occupied States tab should render cleanly");

      /* Navigate down from Screenshot (1) -> Slot 0 Load (2), Right -> Save (3), Right -> Delete (4) */
      dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_STATE_LOAD ||
          extra_idx != 0) {
        return fail("activating occupied slot Load should return DP_PAUSE_ACT_STATE_LOAD for slot 0");
      }
      dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_STATE_SAVE ||
          extra_idx != 0) {
        return fail("activating occupied slot Save should return DP_PAUSE_ACT_STATE_SAVE for slot 0");
      }
      dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx);
      /* First Delete opens inline confirm focused safely on Cancel; Esc cancels */
      if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE ||
          ui->confirm_delete_slot != 0) {
        return fail("Delete button should open inline delete confirmation for slot 0");
      }
      dp_pause_ui_render(ui, &frame);
      if (dp_pause_ui_step_input(ui, DP_UI_BACK, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE ||
          ui->confirm_delete_slot != -1) {
        return fail("Back should cancel inline delete confirmation without closing sheet");
      }
      /* Re-open Delete, Right -> Delete confirm, Activate -> DP_PAUSE_ACT_STATE_DELETE */
      dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx);
      dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_STATE_DELETE ||
          extra_idx != 0 || ui->confirm_delete_slot != -1) {
        return fail("confirming Delete should emit DP_PAUSE_ACT_STATE_DELETE for slot 0");
      }

      /* Switch to Display tab via ] (DP_UI_PAGE_NEXT) and exercise Scope, Reset, Filter, Aspect, Fullscreen, HUD, Touch */
      if (dp_pause_ui_step_input(ui, DP_UI_PAGE_NEXT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_NONE ||
          ui->view != DP_PAUSE_VIEW_DISPLAY) {
        return fail("DP_UI_PAGE_NEXT from States should switch to Display tab");
      }
      dp_pause_ui_tick(ui, 600u);
      dp_pause_display_opts dopts;
      memset(&dopts, 0, sizeof dopts);
      dopts.is_game_scope = 0;
      dopts.has_game_override = 1;
      dopts.can_fullscreen = 1;
      dopts.touch_mode = 0;
      dopts.can_touch_haptic = 1;
      dopts.game_speed = 100;
      dp_pause_ui_set_display(ui, &dopts);
      dp_pause_ui_render(ui, &frame);
      if (!frame_has_variance(&frame)) return fail("Display tab should render cleanly");

      /* Stop 0: Scope toggle Global -> This game */
      if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_DISPLAY_SCOPE ||
          ui->display.is_game_scope != 1) {
        return fail("Right on Scope should switch to This game");
      }
      /* Stop 1: Reset to global */
      dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_DISPLAY_RESET) {
        return fail("activating Reset to global should emit DP_PAUSE_ACT_DISPLAY_RESET");
      }
      /* Stop 2: Resolution scale */
      dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_SCALE_NEXT) {
        return fail("Right on Display tab Scale should emit DP_PAUSE_ACT_SCALE_NEXT");
      }
      /* Stop 3: Aspect */
      dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_ASPECT ||
          ui->display.aspect_mode != 1) {
        return fail("Right on Aspect should step to Integer (1)");
      }
      /* Stop 4: Filter */
      dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_FILTER ||
          ui->display.display_filter != 1) {
        return fail("Right on Filter should step to LCD (1)");
      }
      /* Stop 5: Full screen */
      dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_FULLSCREEN ||
          ui->display.fullscreen != 1) {
        return fail("activating Full screen should toggle fullscreen");
      }
      /* Stop 6: Performance HUD */
      dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_PERF_HUD ||
          ui->display.perf_hud != 1) {
        return fail("Right on Performance HUD should step to FPS (1)");
      }
      /* Stop 7: Refresh rate */
      dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_REFRESH_HZ ||
          ui->display.refresh_hz != 1) {
        return fail("Right on Refresh rate should step to 75 Hz (1)");
      }
      if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_REFRESH_HZ ||
          ui->display.refresh_hz != 2) {
        return fail("Right on Refresh rate should step to 120 Hz (2)");
      }
      /* Stop 8: Touch controls */
      dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_TOUCH_MODE ||
          ui->display.touch_mode != 1) {
        return fail("Right on Touch controls should step to On (1)");
      }
      /* Stop 9: Touch haptics */
      dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_TOUCH_HAPTICS ||
          ui->display.touch_haptics != 1) {
        return fail("Right on Touch haptics should step to Light (1)");
      }
      /* Stop 10: Touch opacity, Stop 11: Edit touch layout */
      dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
      dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_ACTIVATE, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_EDIT_TOUCH_LAYOUT) {
        return fail("activating Edit touch layout should emit DP_PAUSE_ACT_EDIT_TOUCH_LAYOUT");
      }

      /* Without a vibrator the Touch haptics row is missing and skipped: Touch controls -> Touch opacity */
      dp_pause_display_opts nohapt = dopts;
      nohapt.can_touch_haptic = 0;
      dp_pause_ui_set_display(ui, &nohapt);
      ui->touch_opacity = 60;
      ui->focus = 0;
      dp_pause_ui_render(ui, &frame);
      for (int i = 0; i < 9; i++) dp_pause_ui_step_input(ui, DP_UI_DOWN, 0, 0, 0, 0, &extra_idx);
      if (dp_pause_ui_step_input(ui, DP_UI_RIGHT, 0, 0, 0, 0, &extra_idx) != DP_PAUSE_ACT_OPACITY ||
          ui->display.touch_haptics != 0) {
        return fail("without a vibrator Down should skip Touch haptics to Touch opacity");
      }
      dp_pause_ui_set_display(ui, &dopts);

      /* Narrow phone viewport (<540px) renders States & Display cleanly and header camera icon emits Screenshot */
      dp_pause_ui_set_viewport(ui, 360, 640);
      dp_pause_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
      dp_pause_ui_set_input_mode(ui, DP_UI_INPUT_TOUCH, 0);
      ui->view = DP_PAUSE_VIEW_STATES;
      dp_pause_ui_render(ui, &frame);
      ui->view = DP_PAUSE_VIEW_DISPLAY;
      dp_pause_ui_render(ui, &frame);
      /* Wrap Display -> Play via RB */
      dp_pause_ui_step_input(ui, DP_UI_TAB_NEXT, 0, 0, 0, 0, &extra_idx);
      if (ui->view != DP_PAUSE_VIEW_SETTINGS) return fail("RB from Display should wrap back to Play");
    }
  }

  /* a slot saved again brings its new picture, even in the memory the old one had, with a graphics card drawing too */
  {
    static uint32_t thumb[24 * 15];
    dp_pause_state_slot slots[DP_PAUSE_STATE_SLOTS];
    memset(slots, 0, sizeof slots);
    slots[0].exists = 1;
    slots[0].thumb_pixels = thumb;
    slots[0].thumb_w = slots[0].thumb_stride = 24;
    slots[0].thumb_h = 15;
    dp_pause_ui_set_viewport(ui, 1280, 760);
    ui->view = DP_PAUSE_VIEW_STATES;
    ui->morph_anim = ui->rows_kind = 0; /* the page before is still turning */
    dp_canvas_allow(1);
    const uint32_t colours[2] = { 0xFF1234F0u, 0xFFF03412u };
    for (int pass = 0; pass < 2; pass++) {
      for (int i = 0; i < 24 * 15; i++) thumb[i] = colours[pass];
      dp_pause_ui_set_states(ui, 1, slots, 0u);
      dp_pause_ui_render(ui, &frame);
      dp_canvas_settle(frame.pixels);
      int found[2] = { 0, 0 };
      for (int i = 0; i < frame.width * frame.height; i++) {
        for (int c = 0; c < 2; c++) found[c] += (frame.pixels[i] | 0xFF000000u) == colours[c];
      }
      if (found[pass] < 1000 || found[!pass]) return fail("a slot saved again should show its new picture");
    }
    dp_canvas_allow(0);
  }

  free(bg_pixels);
  free(copies);
  dp_pause_ui_free(ui);
  free(ui);
  printf("test_pause ok\n");
  return 0;
}

/*
 * SPDX-License-Identifier: MIT
 *
 * The cover the host lays over a running game, and the game's half of each launch transition drawn through it:
 * a hidden window is opened, a game's frame presented under each layer, and what the window shows read back. The menus
 * and the touch buttons are looked at the same way, on screens that ask for everything to be larger. Then two made-up
 * controllers are plugged into a host, for who plays with which.
 */
#include "host/host.h"
#include "mark.h"

#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GW 64
#define GH 48
#define WW 320
#define WH 200

static int failures;
#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); failures++; } } while (0)

static uint32_t rgb(uint32_t px) { return px & 0x00FFFFFFu; }
static uint32_t pack(uint8_t r, uint8_t g, uint8_t b) { return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16); }
static int near(uint32_t a, uint32_t b) {
  for (int s = 0; s < 24; s += 8) {
    int d = (int)((a >> s) & 0xFFu) - (int)((b >> s) & 0xFFu);
    if (d < -3 || d > 3) return 0;
  }
  return 1;
}

static uint32_t *shot;
static int shot_w, shot_h;
static uint32_t at(int x, int y) { return rgb(shot[(size_t)y * (size_t)shot_w + (size_t)x]); }

/* the window with the game's half of `kind` at `t` over the game */
static int show(dp_host *host, uint32_t *layer, const dp_media_frame *pic, dp_transition_kind kind, dp_fx_phase phase, float t) {
  dp_transition_layer(layer, WW, WH, pic, kind, phase, t);
  dp_frame cover = { layer, WW, WH, WW };
  free(shot);
  shot = NULL;
  return dp_host_set_cover(host, &cover) && dp_host_snapshot(host, &shot, &shot_w, &shot_h) && shot_w == WW && shot_h == WH;
}

/* A screen that asks for everything `scale` times as large, in a window of `win_w` by `win_h`: a menu is drawn at fewer
   pixels and fills the window with them, a cover lies over a game the same way, and a game's picked size counts in the
   same measure. */
static void check_large_screen(float scale, int win_w, int win_h, int menu_w, int menu_h, float step, int game_px) {
  const uint32_t GREEN = pack(0x20, 0xC0, 0x40), RED = pack(0xFF, 0x00, 0x00), INK = pack(0x05, 0x0A, 0x24);
  dp_host_config cfg;
  memset(&cfg, 0, sizeof cfg);
  cfg.title = "large";
  cfg.screen_width = GW;
  cfg.screen_height = GH;
  cfg.sound_rate = 48000.0;
  cfg.headless = 1;
  cfg.headless_win_w = win_w;
  cfg.headless_win_h = win_h;
  cfg.native_ui = 1;
  cfg.ui_scale = scale;
  char err[256];
  err[0] = '\0';
  dp_host *host = dp_host_open(&cfg, err, sizeof err);
  CHECK(host != NULL, "a host for a large screen");
  if (!host) return;
  int w = 0, h = 0;
  dp_host_window_size(host, &w, &h);
  CHECK(w == win_w && h == win_h, "the window is as large as it was asked");
  dp_host_menu_size(host, &w, &h);
  CHECK(w == menu_w && h == menu_h, "and a menu has fewer pixels");
  CHECK(dp_host_menu_scale(host) == step && dp_host_screen_step(host) == step, "each as large as the screen asks");

  /* a menu: red, with one dark pixel in its last corner but one */
  uint32_t *menu = (uint32_t *)malloc((size_t)menu_w * (size_t)menu_h * sizeof(uint32_t));
  if (!menu) return;
  for (int i = 0; i < menu_w * menu_h; i++) menu[i] = RED | 0xFF000000u;
  const int mx = menu_w - 3, my = menu_h - 3;
  menu[(size_t)my * (size_t)menu_w + (size_t)mx] = INK | 0xFF000000u;
  dp_frame frame = { menu, menu_w, menu_h, menu_w };
  free(shot);
  shot = NULL;
  CHECK(dp_host_present(host, &frame) && dp_host_snapshot(host, &shot, &shot_w, &shot_h) && shot_w == win_w && shot_h == win_h,
        "the menu is drawn in the window's own pixels");
  CHECK(near(at(0, 0), RED) && near(at(win_w - 1, win_h - 1), RED) && near(at(win_w - 1, 0), RED), "all over it");
  const int cx = (int)(((float)mx + 0.5f) * step), cy = (int)(((float)my + 0.5f) * step);
  CHECK(near(at(cx, cy), INK), "with each of its pixels where it belongs");
  int dark = 0;
  for (int i = 0; i < win_w * win_h; i++) dark += near(rgb(shot[i]), INK);
  CHECK(dark >= 1 && dark <= (int)(step * step) + 3, "and as large as it should be");

  /* where the mouse is, is told in a menu's pixels, whatever the window shows */
  dp_host_events ev;
  dp_host_inject_mouse_click(host, mx, my);
  dp_host_poll(host, &ev);
  CHECK(ev.mouse_clicked && ev.mouse_x == mx && ev.mouse_y == my && ev.menu_mouse_x == mx && ev.menu_mouse_y == my, "a click on that pixel lands on it");
  dp_host_poll(host, &ev);
  CHECK(!ev.mouse_clicked && ev.mouse_x == mx && ev.mouse_y == my, "and the mouse stays there");

  /* then a game, at the smallest of its picked sizes, under a cover with a hole in it */
  cfg.native_ui = 0;
  cfg.touch_controls_active = 0;
  cfg.display_scale = DP_DISPLAY_SCALE_1X;
  CHECK(dp_host_reconfigure(host, &cfg, err, sizeof err), "a game in the same window");
  static uint32_t game[GW * GH];
  for (int i = 0; i < GW * GH; i++) game[i] = GREEN | 0xFF000000u;
  dp_frame gframe = { game, GW, GH, GW };
  free(shot);
  shot = NULL;
  CHECK(dp_host_present(host, &gframe) && dp_host_snapshot(host, &shot, &shot_w, &shot_h) && shot_w == win_w, "the game is drawn");
  int across = 0, down = 0;
  for (int x = 0; x < win_w; x++) across += near(at(x, win_h / 2), GREEN);
  for (int y = 0; y < win_h; y++) down += near(at(win_w / 2, y), GREEN);
  CHECK(across == GW * game_px && down == GH * game_px, "every one of its pixels whole, and as large as the screen asks");
  dp_host_poll(host, &ev);
  CHECK(ev.menu_mouse_x == mx && ev.menu_mouse_y == my, "with the mouse still told in a menu's pixels");
  menu[(size_t)(menu_h / 2) * (size_t)menu_w + (size_t)(menu_w / 2)] = 0u;
  free(shot);
  shot = NULL;
  CHECK(dp_host_set_cover(host, &frame) && dp_host_snapshot(host, &shot, &shot_w, &shot_h), "a cover over it");
  CHECK(near(at(0, 0), RED) && near(at(win_w - 1, win_h - 1), RED) && near(at(cx, cy), INK), "fills the window as a menu does");
  CHECK(near(at((int)(((float)(menu_w / 2) + 0.5f) * step), (int)(((float)(menu_h / 2) + 0.5f) * step)), GREEN),
        "and shows the game where it's clear");
  CHECK(!dp_host_fullscreen(host), "it isn't in full screen");
  dp_host_set_fullscreen(host, 1);
  CHECK(dp_host_fullscreen(host) == dp_host_can_fullscreen(), "until it's asked");
  dp_host_set_fullscreen(host, 0);
  CHECK(!dp_host_fullscreen(host), "and back");
  free(menu);
  dp_host_close(host);
}

/* How many pixels of the window show `colour`, and the box they lie in. */
static int find(uint32_t colour, SDL_Rect *box) {
  int n = 0, x0 = shot_w, y0 = shot_h, x1 = -1, y1 = -1;
  for (int y = 0; y < shot_h; y++) {
    for (int x = 0; x < shot_w; x++) {
      if (!near(at(x, y), colour)) continue;
      n++;
      if (x < x0) x0 = x;
      if (x > x1) x1 = x;
      if (y < y0) y0 = y;
      if (y > y1) y1 = y;
    }
  }
  *box = (SDL_Rect){ x0, y0, n ? x1 - x0 + 1 : 0, n ? y1 - y0 + 1 : 0 };
  return n;
}

/* A game under the touch buttons, on a screen that asks for everything `scale` times as large: a pressed button lights
   up `lit_px` of the window's pixels across, under the finger that was put on its letter where the window shows it, and
   the game's picture is a whole `game_px` times as large. */
static void check_touch_buttons(float scale, int win_w, int win_h, float step, int lit_px, int game_px) {
  static const char *const BUTTONS[] = { "A", "B" };
  const uint32_t GREEN = pack(0x20, 0xC0, 0x40), HELD = rgb(DP_TOUCH_COL_HELD);
  const uint32_t LETTERS[2] = { rgb(DP_TOUCH_COL_A), rgb(DP_TOUCH_COL_B) };
  dp_console_controls controls;
  dp_controls_resolve(NULL, "gba", "Game Boy Advance", BUTTONS, 2, &controls);
  dp_host_config cfg;
  memset(&cfg, 0, sizeof cfg);
  cfg.title = "touch";
  cfg.screen_width = GW;
  cfg.screen_height = GH;
  cfg.sound_rate = 48000.0;
  cfg.headless = 1;
  cfg.headless_win_w = win_w;
  cfg.headless_win_h = win_h;
  cfg.ui_scale = scale;
  cfg.controls = &controls;
  cfg.touch_mode = DP_TOUCH_MODE_ON;
  cfg.touch_opacity = 100;
  cfg.touch_controls_active = 1;
  char err[256];
  err[0] = '\0';
  dp_host *host = dp_host_open(&cfg, err, sizeof err);
  CHECK(host != NULL, "a host for the touch buttons");
  if (!host) return;
  static uint32_t game[GW * GH];
  for (int i = 0; i < GW * GH; i++) game[i] = GREEN | 0xFF000000u;
  dp_frame frame = { game, GW, GH, GW };
  free(shot);
  shot = NULL;
  CHECK(dp_host_present(host, &frame) && dp_host_snapshot(host, &shot, &shot_w, &shot_h) && shot_w == win_w && shot_h == win_h,
        "a game under them");
  dp_touch_layout lay;
  CHECK(dp_host_touch_layout(host, &lay) && lay.win_w == win_w && lay.win_h == win_h && lay.scale == step,
        "the buttons are as large as the screen asks");
  SDL_Rect box, letter[2];
  (void)find(GREEN, &box);
  CHECK(box.w == GW * game_px && box.h == GH * game_px, "as many whole times its size as fit in what they leave");
  CHECK(find(HELD, &box) == 0, "none of them is pressed");
  for (int b = 0; b < 2; b++) CHECK(find(LETTERS[b], &letter[b]) > 0, "each has its letter");

  for (int b = 0; b < 2; b++) {
    const int x = letter[b].x + letter[b].w / 2, y = letter[b].y + letter[b].h / 2;
    const float nx = ((float)x + 0.5f) / (float)win_w, ny = ((float)y + 0.5f) / (float)win_h;
    dp_host_events ev;
    dp_host_inject_touch(host, 7, DP_TOUCH_DOWN, nx, ny);
    dp_host_poll(host, &ev);
    CHECK(ev.input.buttons == 1u << b, "a finger on the letter presses that button");
    free(shot);
    shot = NULL;
    CHECK(dp_host_snapshot(host, &shot, &shot_w, &shot_h) && find(HELD, &box) > 0, "which lights up");
    CHECK(x > box.x && x < box.x + box.w && y > box.y && y < box.y + box.h, "under the finger");
    CHECK(box.w >= lit_px - 1 && box.w <= lit_px + 1 && box.h >= lit_px - 1 && box.h <= lit_px + 1, "as large as it should be");
    dp_host_inject_touch(host, 7, DP_TOUCH_UP, nx, ny);
    dp_host_poll(host, &ev);
    CHECK(ev.input.buttons == 0u, "until it's lifted");
  }
  dp_host_close(host);
}

/* The window made another size, as when a phone is turned. */
static void turn_window(int win_w, int win_h) {
  int n = 0;
  SDL_Window **windows = SDL_GetWindows(&n);
  CHECK(windows != NULL && n == 1, "there's one window");
  if (windows && n == 1) CHECK(SDL_SetWindowSize(windows[0], win_w, win_h) && SDL_SyncWindow(windows[0]), "which can be turned");
  SDL_free(windows);
}

/* A game that shows more than its original screen under the touch buttons, in a window that's then turned: that screen
   stays where it is without the rest and as large, each pixel of the picture is a whole square of the window's, and a
   finger and the mouse land on what's drawn there. `on` holds for both ways the window's sides, how large the game's
   pixels are in it, and how much of the game there's room for. The game is as large as a Game Boy Advance's. */
static void check_wide_view(float scale, const int on[2][5]) {
  static const char *const BUTTONS[] = { "A", "B" };
  enum { SW = 240, SH = 160, MOST_W = 480, MOST_H = 270, DOT_X = 5, DOT_Y = 7 };
  const uint32_t GREEN = pack(0x20, 0xC0, 0x40), SEA = pack(0x1F, 0x5F, 0xD0), RED = pack(0xFF, 0x00, 0x00);
  const uint32_t LETTER = rgb(DP_TOUCH_COL_A);
  static uint32_t game[SW * SH], wide[MOST_W * MOST_H];
  dp_console_controls controls;
  dp_controls_resolve(NULL, "gba", "Game Boy Advance", BUTTONS, 2, &controls);
  dp_host_config cfg;
  memset(&cfg, 0, sizeof cfg);
  cfg.title = "wide";
  cfg.screen_width = SW;
  cfg.screen_height = SH;
  cfg.sound_rate = 48000.0;
  cfg.headless = 1;
  cfg.headless_win_w = on[0][0];
  cfg.headless_win_h = on[0][1];
  cfg.ui_scale = scale;
  cfg.controls = &controls;
  cfg.touch_mode = DP_TOUCH_MODE_ON;
  cfg.touch_opacity = 100;
  cfg.touch_controls_active = 1;
  cfg.has_touch = 1;
  char err[256];
  err[0] = '\0';
  dp_host *host = dp_host_open(&cfg, err, sizeof err);
  CHECK(host != NULL, "a host for a wider view");
  if (!host) return;
  for (int i = 0; i < SW * SH; i++) game[i] = GREEN | 0xFF000000u;

  SDL_Rect alone = { 0, 0, 0, 0 }, box;
  dp_frame frame = { game, SW, SH, SW };
  int w = 0, h = 0;
  for (int way = 0; way < 2; way++) {
    const int win_w = on[way][0], win_h = on[way][1], px = on[way][2], view_w = on[way][3], view_h = on[way][4];
    const int side_w = (view_w - SW) / 2, side_h = (view_h - SH) / 2, on_its_side = win_w > win_h;
    dp_host_events ev;
    if (way == 1) turn_window(win_w, win_h);
    dp_host_poll(host, &ev);

    CHECK(dp_host_fit_view(host, SW, SH, &w, &h) && w == SW && h == SH, "a game with nothing more to show is told so");
    frame = (dp_frame){ game, SW, SH, SW };
    free(shot);
    shot = NULL;
    CHECK(dp_host_present(host, &frame) && dp_host_snapshot(host, &shot, &shot_w, &shot_h) && shot_w == win_w && shot_h == win_h,
          "its original screen alone");
    (void)find(GREEN, &alone);
    CHECK(alone.w == SW * px && alone.h == SH * px, "is as many whole times its size as fit");
    CHECK(find(LETTER, &box) > 0, "with the buttons beside it as solid as asked");

    CHECK(dp_host_fit_view(host, MOST_W, MOST_H, &w, &h) && w == view_w && h == view_h, "one with more is told what there's room for");
    CHECK(!dp_host_fit_view(host, MOST_W, MOST_H, &w, &h) && w == view_w && h == view_h, "and not again until that changes");
    if (w != view_w || h != view_h) break;
    for (int y = 0; y < h; y++) {
      for (int x = 0; x < w; x++) {
        const int gx = x - side_w, gy = y - side_h, inside = gx >= 0 && gx < SW && gy >= 0 && gy < SH;
        wide[y * w + x] = (gx == DOT_X && gy == DOT_Y ? RED : inside ? GREEN : SEA) | 0xFF000000u;
      }
    }
    frame = (dp_frame){ wide, w, h, w };
    free(shot);
    shot = NULL;
    CHECK(dp_host_present(host, &frame) && dp_host_snapshot(host, &shot, &shot_w, &shot_h), "all it shows");
    CHECK(find(GREEN, &box) == (SW * SH - 1) * px * px && SDL_RectsEqual(&box, &alone), "has the original screen where it was, as large");
    const SDL_Rect dot = { alone.x + DOT_X * px, alone.y + DOT_Y * px, px, px };
    CHECK(find(RED, &box) == px * px && SDL_RectsEqual(&box, &dot), "with each of its pixels a whole square");
    const SDL_Rect all = { alone.x - side_w * px, alone.y - side_h * px, w * px, h * px };
    CHECK(find(SEA, &box) > 0 && SDL_RectsEqual(&box, &all), "and the rest around it as large");
    CHECK(all.x >= 0 && all.x < px && all.x + all.w <= win_w, "from one side of the window to the other");
    CHECK((find(LETTER, &box) == 0) == on_its_side, "the buttons that lie over it are fainter");

    const int at_x = dot.x + px / 2, at_y = dot.y + px / 2;
    const float nx = ((float)at_x + 0.5f) / (float)win_w, ny = ((float)at_y + 0.5f) / (float)win_h;
    dp_host_inject_touch(host, 7, DP_TOUCH_DOWN, nx, ny);
    dp_host_poll(host, &ev);
    CHECK(ev.input.touch_down && ev.input.touch_x == DOT_X && ev.input.touch_y == DOT_Y, "a finger on that pixel touches it on the game's own screen");
    dp_host_inject_touch(host, 7, DP_TOUCH_UP, nx, ny);
    dp_host_inject_mouse_click(host, at_x, at_y);
    dp_host_poll(host, &ev);
    dp_host_poll(host, &ev);
    CHECK(!ev.input.touch_down && ev.mouse_x == side_w + DOT_X && ev.mouse_y == side_h + DOT_Y, "and the mouse is on it in all the game shows");
  }

  /* the next game in the window: one that isn't asked for more, whose frame is only its original screen drawn finer */
  cfg.headless_win_w = on[1][0];
  cfg.headless_win_h = on[1][1];
  CHECK(dp_host_reconfigure(host, &cfg, err, sizeof err), "another game in the same window");
  free(shot);
  shot = NULL;
  CHECK(dp_host_present(host, &frame) && dp_host_snapshot(host, &shot, &shot_w, &shot_h), "with a frame larger than its screen");
  CHECK(find(SEA, &box) > 0 && SDL_RectsEqual(&box, &alone), "which stays in that screen's place");
  CHECK(dp_host_fit_view(host, MOST_W, MOST_H, &w, &h) && w == on[1][3] && h == on[1][4], "and one that has more is told anew");
  dp_host_close(host);
}

/* What a menu over a game is told of where the game is: the very place the window showed it in, and in a window turned
   while the menu is open, the one it goes on in. `on` is as in check_wide_view. */
static void check_game_behind(float scale, const int on[2][5]) {
  enum { SW = 240, SH = 160, MOST_W = 480, MOST_H = 320 };
  const uint32_t GREEN = pack(0x20, 0xC0, 0x40), INK = pack(0x05, 0x0A, 0x24);
  static uint32_t game[MOST_W * MOST_H], page[1440 * 1440];
  for (int i = 0; i < MOST_W * MOST_H; i++) game[i] = GREEN | 0xFF000000u;
  for (int i = 0; i < 1440 * 1440; i++) page[i] = INK | 0xFF000000u;
  dp_host_config play, menu;
  memset(&play, 0, sizeof play);
  play.title = "behind";
  play.screen_width = SW;
  play.screen_height = SH;
  play.sound_rate = 48000.0;
  play.headless = 1;
  play.headless_win_w = on[0][0];
  play.headless_win_h = on[0][1];
  play.ui_scale = scale;
  play.touch_opacity = 100;
  play.touch_controls_active = 1;
  menu = play;
  menu.screen_width = 640;
  menu.screen_height = 400;
  menu.native_ui = 1;
  menu.touch_controls_active = 0;
  char err[256];
  err[0] = '\0';
  dp_host *host = dp_host_open(&play, err, sizeof err);
  CHECK(host != NULL, "a host for a menu over a game");
  if (!host) return;
  dp_host_events ev;
  dp_touch_rect told;
  CHECK(!dp_host_game_behind(host, DP_TOUCH_MODE_AUTO, SW, SH, 0, 0, &told), "with no finger seen the picked size says where a game is");
  dp_host_inject_touch(host, 7, DP_TOUCH_DOWN, 0.5f, 0.5f);
  dp_host_inject_touch(host, 7, DP_TOUCH_UP, 0.5f, 0.5f);
  dp_host_poll(host, &ev);
  CHECK(!dp_host_game_behind(host, DP_TOUCH_MODE_OFF, SW, SH, 0, 0, &told), "and always when the touch buttons are off");

  /* a game that isn't asked how much to show, with a picture twice as fine as its screen, and one that is */
  for (int asked = 0; asked < 2; asked++) {
    SDL_Rect goes_on = { 0, 0, 0, 0 };
    for (int way = 0; way < 2; way++) {
      play.headless_win_w = menu.headless_win_w = on[way][0];
      play.headless_win_h = menu.headless_win_h = on[way][1];
      CHECK(dp_host_reconfigure(host, &play, err, sizeof err), "the game has the window");
      int w = MOST_W, h = MOST_H;
      if (asked) CHECK(dp_host_fit_view(host, 480, 270, &w, &h) && w == on[way][3] && h == on[way][4], "and shows as much as there's room for");
      dp_frame frame = { game, w, h, w };
      free(shot);
      shot = NULL;
      CHECK(dp_host_present(host, &frame) && dp_host_snapshot(host, &shot, &shot_w, &shot_h), "in a place of its own");
      SDL_Rect shown;
      CHECK(find(GREEN, &shown) > 0, "that can be seen");
      const SDL_Point middle = { shown.x + shown.w / 2, shown.y + shown.h / 2 };
      if (way == 1 && asked) CHECK(middle.x == goes_on.x + goes_on.w / 2 && middle.y == goes_on.y + goes_on.h / 2, "around the middle the menu was told");
      if (way == 1 && !asked) CHECK(SDL_RectsEqual(&shown, &goes_on), "which is where the menu was told");

      CHECK(dp_host_reconfigure(host, &menu, err, sizeof err), "a menu has the window");
      int menu_w = 0, menu_h = 0;
      dp_host_menu_size(host, &menu_w, &menu_h);
      CHECK(menu_w * menu_h <= 1440 * 1440, "of fewer pixels");
      frame = (dp_frame){ page, menu_w, menu_h, menu_w };
      free(shot);
      shot = NULL;
      CHECK(dp_host_present(host, &frame) && dp_host_snapshot(host, &shot, &shot_w, &shot_h), "with a page of its own");
      SDL_Rect whole;
      CHECK(find(INK, &whole) == on[way][0] * on[way][1], "all over it, though a finger was seen");
      const int view_w = asked ? w : 0, view_h = asked ? h : 0;
      CHECK(dp_host_game_behind(host, DP_TOUCH_MODE_AUTO, SW, SH, view_w, view_h, &told), "and is told where the game is");
      CHECK(told.x == shown.x && told.y == shown.y && told.w == shown.w && told.h == shown.h, "to the pixel");
      if (way == 1) break;
      turn_window(on[1][0], on[1][1]);
      CHECK(dp_host_game_behind(host, DP_TOUCH_MODE_AUTO, SW, SH, view_w, view_h, &told), "and again as the window is turned");
      const int px = on[1][2];
      CHECK(told.w == (asked ? w : SW) * px && told.h == (asked ? h : SH) * px, "with the game as large as it is that way");
      goes_on = (SDL_Rect){ told.x, told.y, told.w, told.h };
    }
  }

  /* a controller puts the buttons away, and the game keeps a touch screen's room */
  SDL_VirtualJoystickDesc pad;
  SDL_INIT_INTERFACE(&pad);
  pad.type = SDL_JOYSTICK_TYPE_GAMEPAD;
  pad.naxes = SDL_GAMEPAD_AXIS_COUNT;
  pad.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  const SDL_JoystickID id = SDL_AttachVirtualJoystick(&pad);
  for (int turn = 0; turn < 20 && !dp_host_gamepad_connected(host); turn++) dp_host_poll(host, &ev);
  CHECK(id != 0 && dp_host_gamepad_connected(host), "a controller is connected");
  CHECK(dp_host_game_behind(host, DP_TOUCH_MODE_AUTO, SW, SH, 0, 0, &told), "and a menu is told where the game is all the same");
  CHECK(told.w == SW * on[1][2] && told.h == SH * on[1][2], "as large as with the touch buttons");
  SDL_DetachVirtualJoystick(id);
  dp_host_close(host);
}

/* A notice in the corner of a wider view, where Start is on a phone on its side: it can be read, over the button. */
static void check_wide_notice(void) {
  enum { VIEW_W = 400, VIEW_H = 180, NW = 260, NH = 44 };
  const uint32_t GREEN = pack(0x20, 0xC0, 0x40), PINK = pack(0xFF, 0x40, 0xC0);
  static uint32_t wide[VIEW_W * VIEW_H], note[NW * NH];
  dp_host_config cfg;
  memset(&cfg, 0, sizeof cfg);
  cfg.title = "notice";
  cfg.screen_width = 240;
  cfg.screen_height = 160;
  cfg.sound_rate = 48000.0;
  cfg.headless_win_w = 2400;
  cfg.headless_win_h = 1080;
  cfg.ui_scale = 2.625f;
  cfg.touch_mode = DP_TOUCH_MODE_ON;
  cfg.touch_opacity = 100;
  cfg.touch_controls_active = 1;
  char err[256];
  err[0] = '\0';
  dp_host *host = dp_host_open(&cfg, err, sizeof err);
  CHECK(host != NULL, "a host for a notice");
  if (!host) return;
  int w = 0, h = 0;
  CHECK(dp_host_fit_view(host, 480, 270, &w, &h) && w == VIEW_W && h == VIEW_H, "a view as wide as the window");
  for (int i = 0; i < VIEW_W * VIEW_H; i++) wide[i] = GREEN | 0xFF000000u;
  for (int i = 0; i < NW * NH; i++) note[i] = PINK | 0xFF000000u;
  dp_frame frame = { wide, VIEW_W, VIEW_H, VIEW_W }, notice = { note, NW, NH, NW };
  free(shot);
  shot = NULL;
  CHECK(dp_host_set_overlay(host, &notice, 10, 10) && dp_host_present(host, &frame) &&
        dp_host_snapshot(host, &shot, &shot_w, &shot_h) && shot_w == 2400 && shot_h == 1080, "with a notice in it");
  dp_touch_layout lay;
  CHECK(dp_host_touch_layout(host, &lay), "over the buttons");
  SDL_Rect box;
  const int shown = find(PINK, &box);
  const int start_x = (int)(((float)lay.start_btn.x + (float)lay.start_btn.w * 0.5f) * lay.scale);
  const int start_y = (int)(((float)lay.start_btn.y + (float)lay.start_btn.h * 0.5f) * lay.scale);
  CHECK(start_x > box.x && start_x < box.x + box.w && start_y > box.y && start_y < box.y + box.h, "Start is under it");
  CHECK(shown > 0 && shown == box.w * box.h, "and none of it is hidden");
  dp_host_close(host);
}

/* One key going down, as the system tells it, and what the launcher made of it. */
static dp_host_events press(dp_host *host, SDL_Scancode code, SDL_Keycode key, SDL_Keymod mod, int again) {
  SDL_Event down;
  SDL_zero(down);
  down.type = SDL_EVENT_KEY_DOWN;
  down.key.scancode = code;
  down.key.key = key;
  down.key.mod = mod;
  down.key.down = true;
  down.key.repeat = again ? true : false;
  dp_host_events ev;
  dp_host_poll(host, &ev);
  CHECK(SDL_PushEvent(&down), "a key goes down");
  dp_host_poll(host, &ev);
  return ev;
}

/* The keys for full screen and for a game's picture size, in a menu and in a game, and in one whose player gave them to
   its own buttons. */
static void check_window_keys(void) {
  static const char *const BUTTONS[] = { "A", "B" };
  const int can = dp_host_can_fullscreen();
  dp_console_controls own;
  dp_controls_store store;
  char note[128], err[256];
  dp_controls_store_init(&store);
  dp_controls_resolve(&store, "gba", "Game Boy Advance", BUTTONS, 2, &own);
  dp_host_config cfg;
  memset(&cfg, 0, sizeof cfg);
  cfg.title = "keys";
  cfg.screen_width = GW;
  cfg.screen_height = GH;
  cfg.sound_rate = 48000.0;
  cfg.headless = 1;
  cfg.native_ui = 1;
  cfg.display_scale = DP_DISPLAY_SCALE_1X;
  cfg.controls = &own;
  err[0] = '\0';
  dp_host *host = dp_host_open(&cfg, err, sizeof err);
  CHECK(host != NULL, "a host for the keys");
  if (!host) return;

  dp_host_events ev = press(host, SDL_SCANCODE_RETURN, SDLK_RETURN, SDL_KMOD_NONE, 0);
  CHECK((ev.ui_keys & DP_UI_ACTIVATE) && !dp_host_fullscreen(host), "Enter picks what is in a menu");
  ev = press(host, SDL_SCANCODE_F11, SDLK_F11, SDL_KMOD_NONE, 0);
  CHECK(dp_host_fullscreen(host) == can, "F11 fills the screen");
  CHECK(!can || ev.captured_key == DP_KEY_NONE, "and does nothing else");
  (void)press(host, SDL_SCANCODE_F11, SDLK_F11, SDL_KMOD_NONE, 1);
  CHECK(dp_host_fullscreen(host) == can, "once, however long it's held");
  ev = press(host, SDL_SCANCODE_RETURN, SDLK_RETURN, SDL_KMOD_LALT, 0);
  CHECK(!dp_host_fullscreen(host) && (!can || !(ev.ui_keys & DP_UI_ACTIVATE)), "Alt and Enter come out of it, and pick nothing");
  ev = press(host, SDL_SCANCODE_KP_ENTER, SDLK_KP_ENTER, SDL_KMOD_RALT, 0);
  CHECK(dp_host_fullscreen(host) == can, "either Alt, and the other Enter too");
  dp_host_set_fullscreen(host, 0);
  (void)press(host, SDL_SCANCODE_F8, SDLK_F8, SDL_KMOD_NONE, 0);
  CHECK(dp_host_display_scale(host) == DP_DISPLAY_SCALE_1X, "F8 does nothing in a menu");
  dp_host_set_key_pick(host, 1);
  ev = press(host, SDL_SCANCODE_F11, SDLK_F11, SDL_KMOD_NONE, 0);
  CHECK(!dp_host_fullscreen(host) && ev.captured_key == DP_KEY_F11, "a player picking a key for a game's button can pick F11");
  dp_host_set_key_pick(host, 0);

  cfg.native_ui = 0;
  CHECK(dp_host_reconfigure(host, &cfg, err, sizeof err), "then a game");
  (void)press(host, SDL_SCANCODE_F8, SDLK_F8, SDL_KMOD_NONE, 0);
  CHECK(dp_host_display_scale(host) == DP_DISPLAY_SCALE_2X, "where F8 changes how large it is");
  (void)press(host, SDL_SCANCODE_F11, SDLK_F11, SDL_KMOD_NONE, 0);
  CHECK(dp_host_fullscreen(host) == can && dp_host_display_scale(host) == DP_DISPLAY_SCALE_2X, "and F11 only fills the screen");
  dp_host_set_fullscreen(host, 0);

  CHECK(dp_controls_rebind_key(&store, &own, 0, DP_KEY_F11, note, sizeof note) &&
        dp_controls_rebind_key(&store, &own, 1, DP_KEY_F8, note, sizeof note), "a player gives both to a game's buttons");
  CHECK(dp_host_reconfigure(host, &cfg, err, sizeof err), "which the game then has");
  int scale = dp_host_display_scale(host);
  (void)press(host, SDL_SCANCODE_F11, SDLK_F11, SDL_KMOD_NONE, 0);
  (void)press(host, SDL_SCANCODE_F8, SDLK_F8, SDL_KMOD_NONE, 0);
  CHECK(!dp_host_fullscreen(host) && dp_host_display_scale(host) == scale, "and they're the game's alone");
  (void)press(host, SDL_SCANCODE_RETURN, SDLK_RETURN, SDL_KMOD_LALT, 0);
  CHECK(dp_host_fullscreen(host) == can, "with Alt and Enter still there");
  dp_host_set_fullscreen(host, 0);
  CHECK(dp_controls_rebind_key(&store, &own, 0, DP_KEY_LALT, note, sizeof note) &&
        dp_host_reconfigure(host, &cfg, err, sizeof err), "then the left Alt is a game's button");
  (void)press(host, SDL_SCANCODE_RETURN, SDLK_RETURN, SDL_KMOD_LALT, 0);
  CHECK(!dp_host_fullscreen(host), "so Enter with it is the game's too");
  (void)press(host, SDL_SCANCODE_RETURN, SDLK_RETURN, SDL_KMOD_RALT, 0);
  CHECK(dp_host_fullscreen(host) == can, "and with the right one it isn't");
  dp_host_close(host);
}

/* What a system with a touch screen tells for a finger in the window at `x`, `y`: the finger's own event, after one of a
   mouse it makes of it. `made_of_mouse` is the other way round, a finger the system makes of the mouse. */
static void system_touch(Uint32 type, float x, float y, int win_w, int win_h, int made_of_mouse) {
  SDL_Event ev;
  SDL_zero(ev);
  if (type == SDL_EVENT_FINGER_MOTION) {
    ev.type = SDL_EVENT_MOUSE_MOTION;
    ev.motion.which = made_of_mouse ? 1 : SDL_TOUCH_MOUSEID;
    ev.motion.x = x;
    ev.motion.y = y;
  } else {
    ev.type = type == SDL_EVENT_FINGER_DOWN ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    ev.button.which = made_of_mouse ? 1 : SDL_TOUCH_MOUSEID;
    ev.button.button = SDL_BUTTON_LEFT;
    ev.button.down = type == SDL_EVENT_FINGER_DOWN;
    ev.button.x = x;
    ev.button.y = y;
  }
  CHECK(SDL_PushEvent(&ev), "a mouse's event");
  SDL_zero(ev);
  ev.type = type;
  ev.tfinger.touchID = made_of_mouse ? SDL_MOUSE_TOUCHID : 5;
  ev.tfinger.fingerID = 9;
  ev.tfinger.x = x / (float)win_w;
  ev.tfinger.y = y / (float)win_h;
  CHECK(SDL_PushEvent(&ev), "and a finger's");
}

/* A finger on a menu, on a screen that asks for everything `scale` times as large: it presses as it lifts, where it landed, and one that
   moves scrolls instead, by the menu's pixels. The mouse stays as it was. */
static void check_menu_finger(float scale, int win_w, int win_h) {
  enum { X = 200, Y = 150 };
  dp_host_config cfg;
  memset(&cfg, 0, sizeof cfg);
  cfg.title = "finger";
  cfg.screen_width = GW;
  cfg.screen_height = GH;
  cfg.sound_rate = 48000.0;
  cfg.headless = 1;
  cfg.headless_win_w = win_w;
  cfg.headless_win_h = win_h;
  cfg.ui_scale = scale;
  cfg.native_ui = 1;
  char err[256];
  err[0] = '\0';
  dp_host *host = dp_host_open(&cfg, err, sizeof err);
  CHECK(host != NULL, "a host for a finger");
  if (!host) return;
  const float k = dp_host_menu_scale(host);
  const float nx = ((float)X + 0.5f) * k / (float)win_w, step = k / (float)win_h, ny = ((float)Y + 0.5f) * step;
  dp_host_events ev;

  /* a tap */
  dp_host_inject_touch(host, 7, DP_TOUCH_DOWN, nx, ny);
  dp_host_poll(host, &ev);
  CHECK(ev.finger.landed && ev.finger.down && ev.finger.from_x == X && ev.finger.from_y == Y, "a finger lands on a menu");
  CHECK(ev.mouse_down && !ev.mouse_clicked && ev.mouse_x == X && ev.mouse_y == Y && !ev.pointer_away, "and is where the pointer would be, pressing nothing yet");
  CHECK(dp_host_input_mode(host) == DP_UI_INPUT_TOUCH, "the hints are a finger's");
  dp_host_inject_touch(host, 7, DP_TOUCH_MOVE, nx, ny - 5.0f * step);
  dp_host_poll(host, &ev);
  CHECK(!ev.finger.landed && ev.finger.y == Y - 5 && ev.mouse_y == Y - 5 && !ev.mouse_clicked && ev.finger.scroll_y == 0, "it moves a little");
  dp_host_inject_touch(host, 7, DP_TOUCH_UP, nx, ny - 5.0f * step);
  dp_host_poll(host, &ev);
  CHECK(ev.mouse_clicked && ev.mouse_x == X && ev.mouse_y == Y && ev.menu_mouse_x == X && ev.menu_mouse_y == Y, "lifting, it presses where it landed");
  CHECK(!ev.mouse_down && !ev.finger.down, "and is gone");
  dp_host_poll(host, &ev);
  CHECK(!ev.mouse_clicked && ev.finger.scroll_y == 0, "having pressed once");

  /* a pull that ends still, and one that lets go while moving */
  for (int flick = 0; flick < 2; flick++) {
    int went = 0, went_on = 0, clicks = 0;
    dp_host_inject_touch(host, 7, DP_TOUCH_DOWN, nx, ny);
    for (int i = 0; i <= 10; i++) {
      if (i > 0) dp_host_inject_touch(host, 7, DP_TOUCH_MOVE, nx, ny - 8.0f * (float)i * step);
      dp_host_poll(host, &ev);
      went += ev.finger.scroll_y;
      clicks += ev.mouse_clicked;
      CHECK(ev.finger.scroll_x == 0 && ev.pointer_away == (i >= 2), "a finger pulls the rows");
    }
    for (int i = 0; i < 5 && !flick; i++) dp_host_poll(host, &ev);
    dp_host_inject_touch(host, 7, DP_TOUCH_UP, nx, ny - 80.0f * step);
    for (int i = 0; i < 200; i++) {
      dp_host_poll(host, &ev);
      went_on += ev.finger.scroll_y;
      clicks += ev.mouse_clicked;
      CHECK(ev.pointer_away && !ev.mouse_down, "and points at nothing after");
    }
    CHECK(went >= 71 && went <= 73, "as far as it goes, in the menu's pixels");
    CHECK(clicks == 0, "and presses nothing");
    CHECK(flick ? went_on > 140 && went_on < 170 : went_on == 0, "they go on only when it lets go while moving");
  }

  /* whatever else moves in the menu ends that, and so do the rows' end and the next menu */
  for (int how = 0; how < 5; how++) {
    dp_host_inject_touch(host, 7, DP_TOUCH_DOWN, nx, ny);
    for (int i = 0; i <= 10; i++) {
      dp_host_inject_touch(host, 7, DP_TOUCH_MOVE, nx, ny - 8.0f * (float)i * step);
      dp_host_poll(host, &ev);
    }
    dp_host_inject_touch(host, 7, DP_TOUCH_UP, nx, ny - 80.0f * step);
    dp_host_poll(host, &ev);
    dp_host_poll(host, &ev);
    CHECK(ev.finger.scroll_y > 0, "the rows glide");
    if (how == 0) dp_host_inject_ui_key_name(host, "ArrowUp");
    else if (how == 1) dp_host_inject_mouse_click(host, X, Y);
    else if (how == 2) dp_host_stop_glide(host);
    else if (how == 3) dp_host_hold_finger(host);
    else CHECK(dp_host_reconfigure(host, &cfg, err, sizeof err), "another menu");
    dp_host_poll(host, &ev);
    CHECK(ev.mouse_clicked == (how == 1), "a click is still one");
    dp_host_poll(host, &ev);
    CHECK(ev.finger.scroll_y == 0, "until something ends it");
    dp_host_inject_touch(host, 7, DP_TOUCH_DOWN, nx, ny);
    dp_host_inject_touch(host, 7, DP_TOUCH_UP, nx, ny);
    dp_host_poll(host, &ev);
    CHECK(ev.mouse_clicked, "and then a tap is a tap");
  }

  /* a finger still down as another menu opens is none of that one's */
  dp_host_inject_touch(host, 7, DP_TOUCH_DOWN, nx, ny);
  dp_host_poll(host, &ev);
  CHECK(dp_host_reconfigure(host, &cfg, err, sizeof err), "a menu opens under a finger");
  dp_host_inject_touch(host, 7, DP_TOUCH_UP, nx, ny);
  dp_host_poll(host, &ev);
  CHECK(!ev.mouse_clicked && !ev.finger.landed && !ev.finger.down, "which presses nothing in it");

  /* a system that tells of a mouse too for each finger */
  const float wx = ((float)X + 0.5f) * k, wy = ((float)Y + 0.5f) * k;
  int clicks = 0, went = 0;
  for (int i = 0; i <= 12; i++) {
    system_touch(i == 0 ? SDL_EVENT_FINGER_DOWN : i == 12 ? SDL_EVENT_FINGER_UP : SDL_EVENT_FINGER_MOTION, wx, wy - 6.0f * k * (float)(i < 12 ? i : 11), win_w, win_h, 0);
    dp_host_poll(host, &ev);
    clicks += ev.mouse_clicked;
    went += ev.finger.scroll_y;
  }
  CHECK(clicks == 0 && went >= 57, "a pull is a pull there too");
  dp_host_stop_glide(host);
  for (int i = 0; i < 2; i++) {
    system_touch(i ? SDL_EVENT_FINGER_UP : SDL_EVENT_FINGER_DOWN, wx, wy, win_w, win_h, 0);
    dp_host_poll(host, &ev);
    CHECK(ev.mouse_clicked == i && ev.finger.down == !i, "and a tap one press, as it lifts");
  }
  /* and one that tells of a finger too for the mouse, which presses at once and pulls nothing */
  clicks = went = 0;
  for (int i = 0; i <= 12; i++) {
    system_touch(i == 0 ? SDL_EVENT_FINGER_DOWN : i == 12 ? SDL_EVENT_FINGER_UP : SDL_EVENT_FINGER_MOTION, wx, wy - 6.0f * k * (float)(i < 12 ? i : 11), win_w, win_h, 1);
    dp_host_poll(host, &ev);
    CHECK(ev.mouse_clicked == (i == 0) && !ev.finger.down && !ev.pointer_away, "the mouse is a mouse");
    went += ev.finger.scroll_y;
  }
  CHECK(went == 0 && dp_host_input_mode(host) == DP_UI_INPUT_KEYS, "all the way");
  dp_host_close(host);
}

/* a controller of SDL's own making, plugged into nothing */
static SDL_JoystickID plug_in(Uint16 product) {
  SDL_VirtualJoystickDesc desc;
  SDL_INIT_INTERFACE(&desc);
  desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
  desc.vendor_id = 0x1209;
  desc.product_id = product;
  desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
  desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  desc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1u;
  desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1u;
  desc.name = "Made-up controller";
  return SDL_AttachVirtualJoystick(&desc);
}

static void press_pad(SDL_JoystickID id, SDL_GamepadButton button, bool down) {
  SDL_Joystick *joy = SDL_GetJoystickFromID(id);
  CHECK(joy && SDL_SetJoystickVirtualButton(joy, (int)button, down), "a made-up controller's button");
  SDL_UpdateJoysticks();
}

/* two players each have a controller in a game for two, and either works in a menu */
static void two_controllers(void) {
  /* only the made-up ones, so a real controller on the computer can't join in */
  SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0x1209/0x0001,0x1209/0x0002");
  /* and a hidden window never has the focus SDL asks for before it tells of a press */
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  dp_controls_store *store = (dp_controls_store *)calloc(1u, sizeof *store);
  static dp_console_controls nes;
  if (!store) return;
  dp_controls_store_init(store);
  dp_controls_resolve(store, "nes", NULL, NULL, 0u, &nes);
  const uint32_t left = 1u << dp_controls_button_bit("nes", "LEFT", 6u), right = 1u << dp_controls_button_bit("nes", "RIGHT", 7u);

  dp_host_config cfg;
  memset(&cfg, 0, sizeof cfg);
  cfg.title = "test";
  cfg.screen_width = GW;
  cfg.screen_height = GH;
  cfg.headless = 1;
  cfg.controls = &nes;
  char err[256] = "";
  dp_host *host = dp_host_open(&cfg, err, sizeof err);
  CHECK(host != NULL, "a host for two controllers");
  if (!host) {
    free(store);
    return;
  }
  dp_host_events ev;
  dp_input second;
  const SDL_JoystickID one = plug_in(1), two = plug_in(2);
  CHECK(one != 0 && two != 0, "two made-up controllers");
  for (int i = 0; i < 3; i++) dp_host_poll(host, &ev);
  CHECK(dp_host_gamepad_port_connected(host, 0) && dp_host_gamepad_port_connected(host, 1), "one for each player");

  dp_host_set_player_count(host, 2);
  press_pad(one, SDL_GAMEPAD_BUTTON_DPAD_LEFT, true);
  press_pad(two, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true);
  for (int i = 0; i < 2; i++) dp_host_poll(host, &ev);
  CHECK(ev.input.buttons == left, "the first controller plays as player 1 alone");
  CHECK(dp_host_poll_port(host, 1, &nes, &second) && second.buttons == right, "and the second as player 2");
  CHECK(dp_controls_merge_player_buttons("nes", ev.input.buttons, second.buttons) == (left | right << 8), "in one frame's buttons");

  press_pad(one, SDL_GAMEPAD_BUTTON_DPAD_LEFT, false);
  press_pad(two, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, false);
  dp_host_set_player_count(host, 1);
  dp_host_poll(host, &ev);
  press_pad(two, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true);
  for (int i = 0; i < 2; i++) dp_host_poll(host, &ev);
  CHECK(ev.input.buttons == right, "in a menu the second controller works too");

  CHECK(SDL_DetachVirtualJoystick(one), "the first one unplugged");
  for (int i = 0; i < 3; i++) dp_host_poll(host, &ev);
  CHECK(!dp_host_gamepad_port_connected(host, 0), "which leaves its place empty");
  dp_host_set_player_count(host, 2);
  for (int i = 0; i < 2; i++) dp_host_poll(host, &ev);
  CHECK(ev.input.buttons == right, "the one left plays as player 1 when a game begins");
  CHECK(!dp_host_poll_port(host, 1, &nes, &second) && second.buttons == 0u, "and not as player 2 as well");

  /* player 2 can play with keys of their own, with no controller */
  static dp_console_controls keyed;
  keyed = nes;
  for (uint32_t i = 0u; i < keyed.button_count; i++) keyed.buttons[i].key = strcmp(keyed.buttons[i].name, "LEFT") == 0 ? DP_KEY_J : DP_KEY_NONE;
  dp_host_inject_key(host, DP_KEY_J, 1);
  dp_host_poll(host, &ev);
  CHECK(!dp_host_poll_port(host, 1, &keyed, &second) && second.buttons == left, "player 2's own key plays as player 2");
  CHECK(ev.input.buttons == right, "and not as player 1");
  dp_host_inject_key(host, DP_KEY_J, 0);

  SDL_DetachVirtualJoystick(two);
  dp_host_close(host);
  SDL_ResetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT);
  SDL_ResetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS);
  free(store);
}

int main(void) {
  /* whoever runs this: the windows it opens, one of them not hidden, are on SDL's own made-up screen */
  SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
  check_window_keys();
  check_menu_finger(1.0f, 900, 600);
  check_menu_finger(1.5f, 1600, 1000);
  check_menu_finger(2.625f, 1080, 2400);
  check_large_screen(2.0f, 1600, 1000, 800, 500, 2.0f, 2);
  check_large_screen(1.5f, 1600, 1000, 1067, 667, 1.5f, 2);
  check_large_screen(1.25f, 1000, 700, 800, 560, 1.25f, 1);
  check_large_screen(1.0f, 900, 600, 900, 600, 1.0f, 1);
  /* a phone, upright and on its side, and a large screen that asks for nothing, where a button's pixel is the window's */
  check_touch_buttons(2.625f, 1080, 2400, 2.75f, 115, 16);
  check_touch_buttons(2.625f, 2400, 1080, 2.75f, 115, 22);
  check_touch_buttons(1.0f, 3840, 2160, 1.0f, 50, 45);
  /* that phone turned on its side, and a window that asks for nothing turned upright */
  static const int PHONE[2][5] = { { 1080, 2400, 4, 270, 270 }, { 2400, 1080, 6, 400, 180 } };
  static const int PLAIN[2][5] = { { 1440, 720, 4, 360, 180 }, { 720, 1440, 3, 240, 270 } };
  check_wide_view(2.625f, PHONE);
  check_wide_view(1.0f, PLAIN);
  check_game_behind(2.625f, PHONE);
  check_game_behind(1.0f, PLAIN);
  check_wide_notice();
  const uint32_t GREEN = pack(0x20, 0xC0, 0x40), CLEAR = pack(0x10, 0x20, 0x30);
  const uint32_t NIGHT = pack(0x05, 0x0A, 0x24), SKY = pack(0x8F, 0xD1, 0xFF), BLUE = pack(0x1F, 0x5F, 0xD0);
  const uint32_t BEAM = pack(0xBF, 0xE6, 0xFF), RED = pack(0xFF, 0x00, 0x00);

  dp_host_config cfg;
  memset(&cfg, 0, sizeof cfg);
  cfg.title = "cover";
  cfg.screen_width = GW;
  cfg.screen_height = GH;
  cfg.window_scale = 1;
  cfg.sound_rate = 48000.0;
  cfg.headless = 1;
  cfg.headless_win_w = WW;
  cfg.headless_win_h = WH;
  cfg.clear_rgba = CLEAR | 0xFF000000u;
  char err[256];
  err[0] = '\0';
  dp_host *host = dp_host_open(&cfg, err, sizeof err);
  if (!host) {
    fprintf(stderr, "no host: %s\n", err);
    return 1;
  }

  static uint32_t game[GW * GH];
  for (int i = 0; i < GW * GH; i++) game[i] = GREEN | 0xFF000000u;
  dp_frame frame = { game, GW, GH, GW };
  CHECK(dp_host_present(host, &frame), "the game's frame is presented");
  uint32_t *layer = (uint32_t *)malloc((size_t)WW * WH * sizeof(uint32_t));
  CHECK(layer != NULL, "a layer the size of the window");
  if (!layer) return 1;

  /* the game is 64 by 48 in a window of 320 by 200: 266.7 by 200 in the middle, with bars of 26.7 beside it */
  CHECK(show(host, layer, NULL, DP_TRANSITION_FADE, DP_FX_REVEAL, 1.0f), "a clear cover is drawn and the window read");
  CHECK(near(at(160, 100), GREEN) && near(at(30, 5), GREEN) && near(at(289, 195), GREEN), "the game stands in the middle, as large as fits");
  CHECK(near(at(3, 100), CLEAR) && near(at(316, 100), CLEAR) && near(at(24, 100), CLEAR), "with the bars beside it");

  /* every transition starts all night over the game and its bars, and ends clear; quitting runs the other way */
  for (int k = 0; k < 4; k++) {
    if (k == DP_TRANSITION_DIVE) continue;
    CHECK(show(host, layer, NULL, (dp_transition_kind)k, DP_FX_REVEAL, 0.0f) && near(at(160, 30), NIGHT) && near(at(3, 3), NIGHT) && near(at(316, 196), NIGHT),
          "night is over the whole window as the game's half starts");
    CHECK(show(host, layer, NULL, (dp_transition_kind)k, DP_FX_REVEAL, 1.0f) && near(at(160, 30), GREEN) && near(at(3, 3), CLEAR),
          "and off it at the end");
    CHECK(show(host, layer, NULL, (dp_transition_kind)k, DP_FX_HIDE, 0.0f) && near(at(160, 30), GREEN) && near(at(3, 3), CLEAR),
          "quitting starts from the game whole");
    CHECK(show(host, layer, NULL, (dp_transition_kind)k, DP_FX_HIDE, 1.0f) && near(at(160, 30), NIGHT) && near(at(160, 100), NIGHT) && near(at(3, 3), NIGHT),
          "and ends all night");
  }

  /* the fade is half night half way */
  CHECK(show(host, layer, NULL, DP_TRANSITION_FADE, DP_FX_REVEAL, 0.5f), "the fade half way");
  CHECK(near(at(160, 100), pack(0x13, 0x65, 0x32)), "is the game and night in equal parts");

  /* Pixels: its squares come off the game from the near corner, and go back over it from the far one */
  CHECK(show(host, layer, NULL, DP_TRANSITION_PIXELS, DP_FX_REVEAL, 0.5f), "Pixels half way off");
  CHECK(near(at(40, 5), GREEN) && near(at(3, 3), CLEAR) && near(at(280, 195), NIGHT), "the near corner is clear and the far one still night");
  int only = 1;
  for (int i = 0; i < WW * WH; i++) {
    uint32_t c = rgb(shot[i]);
    if (!near(c, GREEN) && !near(c, CLEAR) && !near(c, NIGHT) && !near(c, SKY) && !near(c, BLUE)) only = 0;
  }
  CHECK(only, "and nothing shows but the game, its bars, night, blue and sky");
  CHECK(show(host, layer, NULL, DP_TRANSITION_PIXELS, DP_FX_HIDE, 0.5f), "Pixels half way back");
  CHECK(near(at(280, 195), NIGHT) && near(at(40, 5), GREEN), "the far corner goes to night first");

  /* Power: a dot, then a line of light across the window, then the game opens from it */
  CHECK(show(host, layer, NULL, DP_TRANSITION_POWER, DP_FX_REVEAL, 0.0f), "Power as it starts");
  CHECK(near(at(160, 30), NIGHT) && near(at(40, 100), NIGHT), "is night but for a dot in the middle");
  CHECK(show(host, layer, NULL, DP_TRANSITION_POWER, DP_FX_REVEAL, 0.3f), "Power when the line is whole");
  CHECK(near(at(160, 30), NIGHT) && near(at(160, 170), NIGHT), "night is over and under the line");
  CHECK(!near(at(5, 100), NIGHT) && !near(at(314, 100), NIGHT), "and the line reaches both sides");
  CHECK(show(host, layer, NULL, DP_TRANSITION_POWER, DP_FX_REVEAL, 0.05f) && near(at(160, 100), BEAM), "the beam is light at first");
  CHECK(show(host, layer, NULL, DP_TRANSITION_POWER, DP_FX_REVEAL, 0.45f), "Power opening");
  CHECK(near(at(160, 80), GREEN) && near(at(160, 120), GREEN) && near(at(160, 4), NIGHT) && near(at(160, 195), NIGHT), "the game shows from the middle outwards");
  CHECK(show(host, layer, NULL, DP_TRANSITION_POWER, DP_FX_HIDE, 0.62f), "Power closed to a line");
  CHECK(near(at(160, 30), NIGHT) && !near(at(5, 100), NIGHT), "night over and under a line across the window");

  /* Dive: the picture that flew to the middle fades off the game, and comes back over it with night */
  uint32_t red[8];
  for (int i = 0; i < 8; i++) red[i] = RED | 0xFF000000u;
  dp_media_frame pic = { red, 4, 2 };
  CHECK(show(host, layer, &pic, DP_TRANSITION_DIVE, DP_FX_REVEAL, 0.0f), "Dive as the game shows");
  CHECK(near(at(160, 100), RED) && near(at(2, 21), RED) && near(at(317, 178), RED), "the picture is whole, 320 by 160 in the middle");
  CHECK(near(at(160, 10), GREEN) && near(at(3, 10), CLEAR), "and the game shows beside it");
  CHECK(show(host, layer, &pic, DP_TRANSITION_DIVE, DP_FX_REVEAL, 1.0f) && near(at(160, 100), GREEN), "it has gone at the end");
  CHECK(show(host, layer, &pic, DP_TRANSITION_DIVE, DP_FX_HIDE, 1.0f), "Dive as the game is quit");
  CHECK(near(at(160, 100), RED) && near(at(160, 10), NIGHT) && near(at(3, 190), NIGHT), "the picture is back over night");
  CHECK(show(host, layer, NULL, DP_TRANSITION_DIVE, DP_FX_REVEAL, 0.5f) && near(at(160, 100), pack(0x13, 0x65, 0x32)), "Dive with no picture is the fade");

  /* the cover taken away, the game is presented as ever */
  CHECK(dp_host_set_cover(host, NULL) && dp_host_present_again(host), "the cover is taken away");

  free(shot);
  free(layer);
  dp_host_close(host);
  two_controllers();
  if (failures) {
    fprintf(stderr, "%d cover checks failed\n", failures);
    return 1;
  }
  printf("test_cover passed\n");
  return 0;
}

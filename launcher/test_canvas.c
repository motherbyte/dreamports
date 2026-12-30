/*
 * SPDX-License-Identifier: MIT
 *
 * A menu's picture as a list (canvas.h): the same drawing is done in a picture's own pixels, through the list with its
 * pixels filled from it, and through the list as the host has it drawn, and the three are held to one another. Then what
 * only the list has, a part faded and moved as one, what lay under a part brought back, and the times it has to give up.
 */
#include "canvas.h"
#include "font.h"
#include "host/host.h"
#include "mark.h"
#include "theme.h"
#include "ui_draw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 400
#define H 260

static int failures;
#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); failures++; } } while (0)

static uint32_t plain[W * H], listed[W * H], shown[W * H];
static dp_ui_bg_cache bg;
static dp_ui_fade_buf fade;

static int furthest(const uint32_t *a, const uint32_t *b) {
  int far = 0;
  for (size_t i = 0; i < W * H; i++) {
    for (int s = 0; s < 24; s += 8) {
      int d = abs((int)((a[i] >> s) & 0xFFu) - (int)((b[i] >> s) & 0xFFu));
      if (d > far) far = d;
    }
  }
  return far;
}

/* a bit of everything the screens share, some of it past the edges and some in a band of its own */
static void scene(uint32_t *fb) {
  const dp_theme_palette *pal = dp_theme_palette_for(DP_THEME_MODE_DARK);
  dp_ui_draw_page_bg(fb, W, H, pal, DP_THEME_MODE_DARK, &bg);
  dp_ui_draw_notched_box(fb, W, H, -6, 20, 180, 90, 0x80FFFFFFu, 0xFF3060C0u, 2);
  dp_ui_fade_capture(&fade, fb, W, H, 10, 30, 160, 70, 14, 18);
  for (int i = 0; i < 6; i++) dp_font_draw(fb, W, H, 14, 26 + i * 14, DP_FONT_11, 0xE0F0C020u, "Every letter, Yy gg");
  dp_ui_fade_apply(&fade, fb, W, H, 10, 30, 160, 70, 14, 18);
  dp_mark_draw(fb, W, H, 250, -20, 120, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_SOFT, DP_THEME_MODE_DARK, 0);
  dp_ui_draw_outline(fb, W, H, 360, 200, 60, 80, 4, 3, 0x7F20FF80u);
  uint32_t *band = fb + (size_t)130 * W;
  dp_ui_blend_rect(band, W, 40, 190, -10, 90, 90, 0xA02040FFu);
  dp_font_draw(band, W, 40, 196, 30, DP_FONT_11, 0xFFFFFFFFu, "Cut below");
  (void)dp_ui_draw_system_icon(fb, W, H, 40, 170, 64, "gba", pal);
}

static void check_same(dp_host *host) {
  scene(plain);
  dp_canvas_allow(1);
  CHECK(dp_canvas_begin(listed, W, H) && dp_canvas_on(listed) && dp_canvas_on(listed + W * H - 1) && !dp_canvas_on(plain), "the list opens for its own picture");
  memset(listed, 0x5A, sizeof listed);
  scene(listed);
  int touched = 0;
  for (size_t i = 0; i < W * H; i++) touched += listed[i] != 0x5A5A5A5Au;
  CHECK(!touched, "while it's open, nothing is drawn in the picture's pixels");
  dp_frame frame = { listed, W, H, W };
  CHECK(dp_host_present(host, &frame) && dp_host_menu_pixels(host, shown, W, H), "the host draws the list");
  int far = furthest(plain, shown);
  if (far > 6) fprintf(stderr, "  the host's picture is %d away\n", far);
  CHECK(far <= 6, "and it's the same picture, but for how each see-through part's last bit is rounded");
  dp_canvas_settle(listed);
  CHECK(!dp_canvas_on(listed), "settled, the list is closed");
  far = furthest(plain, listed);
  if (far) fprintf(stderr, "  the settled picture is %d away\n", far);
  CHECK(far == 0, "and the picture's pixels are what they would have been");
  CHECK(dp_host_present(host, &frame) && !dp_host_menu_pixels(host, shown, W, H), "which the host then shows as any others");
}

static uint32_t px(int x, int y) { return listed[y * W + x] & 0x00FFFFFFu; }

static void check_parts(dp_host *host) {
  dp_frame frame = { listed, W, H, W };
  uint32_t red[4 * 4];
  uint8_t half[4 * 4];
  for (int i = 0; i < 16; i++) {
    red[i] = 0xFF0000FFu;
    half[i] = 128u;
  }
  dp_canvas_pic pic = { dp_canvas_key(), 0u, 0, 4, 4, 4, red, NULL };
  const dp_canvas_pic mask = { dp_canvas_key(), 0u, 0, 4, 4, 4, NULL, half };
  for (int by_host = 0; by_host < 2; by_host++) {
    CHECK(dp_canvas_begin(listed, W, H), "a list opens again");
    dp_ui_fill_rect(listed, W, H, 0, 0, W, H, 0xFF000000u);
    dp_ui_fill_rect(listed, W, H, 0, 0, 100, 100, 0xFF00FF00u);
    /* a part of two that overlap, moved and faded as one: where they overlap only the upper one shows */
    CHECK(dp_canvas_group_begin(listed) && !dp_canvas_group_begin(listed), "one group at a time");
    dp_ui_fill_rect(listed, W, H, 200, 0, 20, 20, 0xFFFF0000u);
    dp_ui_fill_rect(listed, W, H, 210, 0, 20, 20, 0xFF0000FFu);
    dp_canvas_group_put(listed, 200, 0, 25, 20, -190, 30, 128);
    dp_canvas_group_end(listed);
    /* pictures: whole, part, in a colour, and stretched */
    (void)dp_canvas_pic_at(listed, W, H, 120, 10, &pic, 0, 0, 4, 4, 0u, 255);
    (void)dp_canvas_pic_at(listed, W, H, 130, 10, &pic, 1, 2, 9, 9, 0u, 128);
    (void)dp_canvas_pic_at(listed, W, H, 140, 10, &mask, 0, 0, 4, 4, 0x00FF00FFu, 255);
    (void)dp_canvas_pic_fit(listed, W, H, 150, 10, 40, 20, &pic, 0u, 255);
    dp_canvas_clip(listed, 150, 40, 10, 10);
    dp_ui_fill_rect(listed, W, H, 140, 30, 40, 40, 0xFFFFFFFFu);
    dp_canvas_unclip(listed);
    /* one key, other pixels, while the first is still in the list */
    for (int i = 0; i < 16; i++) red[i] = 0xFF00FFFFu;
    pic.gen++;
    (void)dp_canvas_pic_at(listed, W, H, 120, 20, &pic, 0, 0, 4, 4, 0u, 255);
    if (by_host) CHECK(dp_host_present(host, &frame) && dp_host_menu_pixels(host, listed, W, H), "the host draws it");
    else dp_canvas_settle(listed);
    for (int i = 0; i < 16; i++) red[i] = 0xFF0000FFu;
    pic.gen++;
    CHECK(px(10, 29) == 0x00FF00u && px(9, 30) == 0x00FF00u && px(35, 30) == 0x00FF00u && px(205, 5) == 0u, "a group shows only where it's put");
    CHECK(px(12, 32) >> 16 >= 126u && (px(12, 32) & 0xFFu) == 0u && (px(32, 32) & 0xFFu) >= 126u && px(22, 32) >> 16 == 0u, "faded as one");
    CHECK(px(120, 10) == 0xFFu && px(124, 10) == 0u && px(123, 13) == 0xFFu, "a picture, pixel for pixel");
    CHECK((px(130, 10) & 0xFFu) >= 126u && (px(130, 10) & 0xFFu) <= 130u && px(133, 10) == 0u && px(130, 12) == 0u, "a part of it, seen through");
    CHECK(px(141, 11) >> 16 >= 126u && (px(141, 11) & 0xFFu) >= 126u, "strengths in a colour");
    CHECK(px(150, 10) == 0xFFu && px(189, 29) == 0xFFu && px(190, 29) == 0u, "stretched");
    CHECK(px(150, 40) == 0xFFFFFFu && px(159, 49) == 0xFFFFFFu && px(149, 40) == 0u && px(160, 45) == 0u, "cut to a part");
    CHECK(px(120, 20) == 0xFFFFu && px(120, 10) == 0xFFu, "a picture that changed is another");
  }
}

static void check_giving_up(void) {
  uint32_t kept[4] = { 0xFF112233u, 0xFF112233u, 0xFF112233u, 0xFF112233u };
  const dp_canvas_pic pic = { dp_canvas_key(), 0u, DP_CANVAS_KEPT, 2, 2, 2, kept, NULL };
  CHECK(dp_canvas_begin(listed, W, H), "a list opens");
  dp_ui_fill_rect(listed, W, H, 0, 0, W, H, 0xFF000000u);
  (void)dp_canvas_pic_at(listed, W, H, 5, 5, &pic, 0, 0, 2, 2, 0u, 255);
  dp_canvas_forget(pic.key);
  memset(kept, 0xFF, sizeof kept);
  CHECK(!dp_canvas_on(listed) && px(5, 5) == 0x112233u, "a picture its owner lets go of is drawn before it goes");
  dp_ui_fill_rect(listed, W, H, 0, 0, 3, 3, 0xFFABCDEFu);
  CHECK(px(1, 1) == 0xABCDEFu, "and the rest is drawn in the pixels");
  dp_canvas_hold(1);
  CHECK(!dp_canvas_begin(listed, W, H), "none opens while held");
  dp_canvas_hold(0);
  CHECK(dp_canvas_begin(listed, W, H), "and does afterwards");
  dp_canvas_close(listed);
  CHECK(!dp_canvas_on(listed) && px(1, 1) == 0xABCDEFu, "closed, the pixels stay as they were");
  CHECK(dp_canvas_begin(listed, W, H), "a list with too much kept at once opens like any other");
  dp_ui_fill_rect(listed, W, H, 0, 0, 4, 4, 0xFF000000u);
  for (int i = 0; i < DP_CANVAS_SLOTS - 1; i++) CHECK(dp_canvas_keep(listed, 0, 0, 4, 4), "kept");
  CHECK(dp_canvas_group_begin(listed) && dp_canvas_keep(listed, 0, 0, 4, 4), "the last one is kept in a group");
  dp_ui_fill_rect(listed, W, H, 0, 0, 4, 4, 0xFFFFFFFFu);
  dp_canvas_mix(listed, 0, 0, 4, 4, 255);
  dp_canvas_drop(listed);
  dp_ui_fill_rect(listed, W, H, 0, 0, 2, 4, 0xFFFFFFFFu);
  dp_canvas_group_put(listed, 0, 0, 4, 4, 0, 0, 128);
  dp_canvas_group_end(listed);
  for (int i = 0; i < DP_CANVAS_SLOTS - 1; i++) dp_canvas_drop(listed);
  int count = 0, w = 0, h = 0;
  CHECK(!dp_canvas_ops(&count, &w, &h), "a group that fades over the last one isn't for the graphics card");
  dp_canvas_settle(listed);
  CHECK(px(3, 1) == 0u && px(1, 1) == 0x808080u, "and is drawn right in the pixels");
  dp_canvas_allow(0);
  CHECK(!dp_canvas_begin(listed, W, H) && !dp_canvas_rect(listed, W, H, 0, 0, 1, 1, 0xFFFFFFFFu), "with no graphics card there is no list");
}

int main(void) {
  char err[256] = "";
  dp_host_config cfg;
  memset(&cfg, 0, sizeof cfg);
  cfg.title = "canvas";
  cfg.screen_width = W;
  cfg.screen_height = H;
  cfg.sound_rate = 48000.0;
  cfg.headless = 1;
  cfg.native_ui = 1;
  cfg.menu_drawing = DP_MENU_DRAWING_AUTO;
  dp_host *host = dp_host_open(&cfg, err, sizeof err);
  if (!host) {
    fprintf(stderr, "no host: %s\n", err);
    return 1;
  }
  CHECK(!dp_canvas_allowed(), "with no window the processor draws the menus");
  check_same(host);
  check_parts(host);
  check_giving_up();
  dp_ui_fade_buf_free(&fade);
  dp_ui_bg_cache_free(&bg);
  dp_host_close(host);
  if (failures) return 1;
  printf("test_canvas passed\n");
  return 0;
}

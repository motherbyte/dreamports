/*
 * Standalone unit tests for Monocraft font rendering, pure-C11 VP8L WebP
 * decoding, web theme tokens, baked system icons, and UI primitives.
 * Zero SDL3 headers; MIT licensed.
 *
 * SPDX-License-Identifier: MIT
 */

#include "font.h"
#include "mark.h"
#include "media.h"
#include "theme.h"
#include "ui_draw.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void fail_msg(const char *msg) {
  fprintf(stderr, "FAIL: %s\n", msg);
  exit(1);
}

#define CHECK(cond, msg) do { if (!(cond)) fail_msg(msg); } while (0)

static uint64_t fnv1a64_rgba(const uint32_t *px, size_t count) {
  uint64_t h = 14695981039346656037ULL;
  for (size_t i = 0u; i < count; i++) {
    uint32_t c = px[i];
    for (int b = 0; b < 4; b++) {
      h ^= (uint64_t)((c >> (b * 8)) & 0xFFu);
      h *= 1099511628211ULL;
    }
  }
  return h;
}

static size_t count_diff(const uint32_t *fb, size_t n, uint32_t bg) {
  size_t c = 0u;
  for (size_t i = 0u; i < n; i++) {
    if (fb[i] != bg) c++;
  }
  return c;
}

static void fill_bg(uint32_t *fb, size_t n, uint32_t bg) {
  for (size_t i = 0u; i < n; i++) fb[i] = bg;
}

static void test_font_styles_and_layout(void) {
  const int W = 320, H = 160;
  size_t n = (size_t)W * (size_t)H;
  uint32_t *fb = (uint32_t *)malloc(n * sizeof(uint32_t));
  CHECK(fb != NULL, "alloc font fb");
  const uint32_t bg = 0xFFFFFFFFu;
  const uint32_t ink = 0xFF38170Au;

  for (int s = 0; s < (int)DP_FONT_STYLE_COUNT; s++) {
    dp_font_style st = (dp_font_style)s;
    int lh = dp_font_line_height(st);
    /* the smallest letters, a key's, are 11 pixels */
    CHECK(lh >= 11 && lh <= 32, "font line height sane");
    int w = dp_font_measure(st, "Sonic · 2× → ← …");
    CHECK(w > 40, "font measure positive");

    fill_bg(fb, n, bg);
    dp_font_draw(fb, W, H, 10, 10, st, ink, "Sonic · 2× → ← …");
    CHECK(count_diff(fb, n, bg) > 30u, "font draws visible glyph pixels");
  }

  /* Verify clipped drawing never overflows max_w horizontally. */
  fill_bg(fb, n, bg);
  dp_font_draw_clipped(fb, W, H, 10, 10, 80, DP_FONT_MD, ink,
                       "Super Long Dreamport Game Title That Must Truncate");
  int max_x = 0;
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      if (fb[y * W + x] != bg && x > max_x) max_x = x;
    }
  }
  CHECK(max_x >= 30 && max_x <= 92, "clipped text stays within max_w");

  /* Verify word wrapping across multiple lines + max_lines truncation. */
  fill_bg(fb, n, bg);
  int used_h = dp_font_draw_wrapped(
    fb, W, H, 10, 10, 110, 2, 4, DP_FONT_MD, ink,
    "Enhanced port of the original game with extras\nand clean save support"
  );
  int expected_two = dp_font_line_height(DP_FONT_MD) * 2 + 4;
  CHECK(used_h == expected_two, "wrapped height matches 2 lines");
  CHECK(count_diff(fb, n, bg) > 40u, "wrapped text drew pixels");

  free(fb);
}

static void test_theme_and_ui_primitives(void) {
  const dp_theme_palette *light = dp_theme_palette_for(DP_THEME_MODE_LIGHT);
  const dp_theme_palette *dark = dp_theme_palette_for(DP_THEME_MODE_DARK);

  CHECK(light->hollow == 0xFFFFF7EEu, "light hollow #eef7ff");
  CHECK(light->page_glow == 0xFFFFEFDDu, "light page_glow #ddefff");
  CHECK(light->mk_b1 == 0xFFFFCB7Cu, "light mk_b1 #7ccbff");
  CHECK(dark->page_glow == 0xFFB83C1Au, "dark page_glow #1a3cb8");
  CHECK(dark->mk_b2 == 0xFFF08D4Fu, "dark mk_b2 #4f8df0");
  CHECK(light->glow_o > 0.6f && dark->glow_o < 0.4f, "glow_o tokens match CSS");

  const int W = 400, H = 260;
  size_t n = (size_t)W * (size_t)H;
  uint32_t *fb = (uint32_t *)malloc(n * sizeof(uint32_t));
  CHECK(fb != NULL, "alloc ui fb");

  /* Page radial glow cache build + hit + invalidation on theme change. */
  dp_ui_bg_cache cache;
  memset(&cache, 0, sizeof cache);
  dp_ui_draw_page_bg(fb, W, H, light, DP_THEME_MODE_LIGHT, &cache);
  CHECK(cache.valid == 1, "bg cache valid after first draw");
  CHECK(fb[W / 2] == light->page_glow, "top-center matches page_glow");
  CHECK(fb[(H - 1) * W + (W - 1)] != fb[W / 2], "light radial glow falls off");

  uint64_t h_light = fnv1a64_rgba(fb, n);
  memset(fb, 0, n * sizeof(uint32_t));
  dp_ui_draw_page_bg(fb, W, H, light, DP_THEME_MODE_LIGHT, &cache);
  CHECK(fnv1a64_rgba(fb, n) == h_light, "bg cache hit reproduces exact frame");

  dp_ui_draw_page_bg(fb, W, H, dark, DP_THEME_MODE_DARK, &cache);
  CHECK(fb[W / 2] != light->page_glow, "bg cache updates on theme change");
  dp_ui_bg_cache_free(&cache);

  /* Signature 2px notched box: corners MUST remain untouched! */
  const uint32_t bg = 0xFF102030u;
  const uint32_t fill = 0xFF405060u;
  const uint32_t border = 0xFF708090u;
  fill_bg(fb, n, bg);
  dp_ui_draw_notched_box(fb, W, H, 50, 50, 40, 20, fill, border, 2);
  CHECK(fb[50 * W + 50] == fill, "notched box fill center");
  CHECK(fb[48 * W + 50] == border, "notched box top border");
  CHECK(fb[71 * W + 50] == border, "notched box bottom border");
  CHECK(fb[50 * W + 48] == border, "notched box left border");
  CHECK(fb[50 * W + 91] == border, "notched box right border");
  CHECK(fb[48 * W + 48] == bg, "notched box top-left corner left open");
  CHECK(fb[48 * W + 91] == bg, "notched box top-right corner left open");
  CHECK(fb[71 * W + 48] == bg, "notched box bottom-left corner left open");
  CHECK(fb[71 * W + 91] == bg, "notched box bottom-right corner left open");

  /* Keycap, switch (off vs on differs), and segmented control. */
  fill_bg(fb, n, light->page);
  int kw = dp_ui_draw_keycap(fb, W, H, 20, 20, "Enter", light, 0);
  CHECK(kw >= 24 && count_diff(fb, n, light->page) > 40u, "keycap renders cleanly");

  fill_bg(fb, n, light->page);
  dp_ui_draw_switch(fb, W, H, 20, 20, 0, light);
  uint64_t sw_off = fnv1a64_rgba(fb, n);
  fill_bg(fb, n, light->page);
  dp_ui_draw_switch(fb, W, H, 20, 20, 1, light);
  uint64_t sw_on = fnv1a64_rgba(fb, n);
  CHECK(sw_off != sw_on, "switch on/off visuals differ");

  const char *opts[3] = { "System", "Light", "Dark" };
  fill_bg(fb, n, dark->page);
  dp_ui_draw_seg(fb, W, H, 20, 60, 210, 32, opts, 3, 2, dark);
  CHECK(count_diff(fb, n, dark->page) > 200u, "segmented control renders");

  /* All pixel icons render non-zero pixels. */
  for (int id = 0; id < (int)DP_ICON_COUNT; id++) {
    int iw = 0, ih = 0;
    dp_ui_pixel_icon_size((dp_ui_icon_id)id, &iw, &ih);
    CHECK(iw > 0 && ih > 0, "pixel icon size positive");
    fill_bg(fb, n, bg);
    dp_ui_draw_pixel_icon(fb, W, H, 10, 10, 2, (dp_ui_icon_id)id, 0xFFFFFFFFu);
    CHECK(count_diff(fb, n, bg) > 0u, "pixel icon renders non-zero pixels");
  }

  /* Dreamports star (20x22 from public/images/star.png) and Start a Dreamport plus. */
  fill_bg(fb, n, bg);
  dp_ui_draw_star(fb, W, H, 10, 10, DP_UI_STAR_W, DP_UI_STAR_H, 255);
  CHECK(fb[10 * W + 10] == bg, "star corner stays clear");
  CHECK(fb[10 * W + 19] == 0xFF0A0A0Au, "star outline pixel matches star.png");
  CHECK(fb[17 * W + 19] == 0xFF00B8F5u, "star yellow pixel matches star.png");
  CHECK(fb[18 * W + 11] == 0xFFFFFFFFu, "star white highlight matches star.png");
  CHECK(fb[19 * W + 11] == 0xFF007CB4u, "star shade pixel matches star.png");
  fill_bg(fb, n, bg);
  dp_ui_draw_star(fb, W, H, 10, 10, 82, 90, 140);
  CHECK(count_diff(fb, n, bg) > 1500u, "scaled translucent star draws");

  fill_bg(fb, n, bg);
  dp_ui_draw_start_plus(fb, W, H, 20, 20, 32, 0xFFAA5511u);
  CHECK(fb[20 * W + 20] == bg && fb[51 * W + 51] == bg, "start plus corners stay clear");
  CHECK(fb[36 * W + 36] == 0xFFAA5511u, "start plus center filled");

  /* Input-mode button hints: keyboard keycaps, controller circles/icons, and hidden on touch. */
  CHECK(dp_ui_hint_width(DP_HINT_BACK, DP_UI_INPUT_KEYS) == 34, "Esc key hint width");
  CHECK(dp_ui_hint_width(DP_HINT_ACTIVATE, DP_UI_INPUT_KEYS) == 49, "Enter key hint width");
  CHECK(dp_ui_hint_width(DP_HINT_BACK, DP_UI_INPUT_PAD) == 20, "round B pad hint width");
  CHECK(dp_ui_hint_width(DP_HINT_ACTIVATE, DP_UI_INPUT_PAD) == 20, "round A pad hint width");
  CHECK(dp_ui_hint_width(DP_HINT_SOUND, DP_UI_INPUT_PAD) == 24, "notched 24x20 RS pad hint width");
  CHECK(dp_ui_hint_width(DP_HINT_ABOUT, DP_UI_INPUT_PAD) == 20, "round Y pad hint width");
  CHECK(dp_ui_hint_width(DP_HINT_PROFILE, DP_UI_INPUT_PAD) == 20, "round X pad hint width");
  CHECK(dp_ui_hint_width(DP_HINT_SETTINGS, DP_UI_INPUT_PAD) == 24, "menu icon pad hint width");
  CHECK(dp_ui_hint_width(DP_HINT_SEARCH, DP_UI_INPUT_PAD) == 24, "select icon pad hint width");
  CHECK(dp_ui_hint_width(DP_HINT_GET, DP_UI_INPUT_PAD) == 0, "native-only Get hides hint in pad mode");
  CHECK(dp_ui_hint_width(DP_HINT_BACK, DP_UI_INPUT_TOUCH) == 0, "touch hides button hints");
  CHECK(dp_ui_corner_width_for(DP_HINT_BACK, DP_UI_INPUT_KEYS) == 73, "Back corner width with Esc");
  CHECK(dp_ui_corner_width_for(DP_HINT_BACK, DP_UI_INPUT_PAD) == 59, "Back corner width with round B");
  CHECK(dp_ui_corner_width_for(DP_HINT_BACK, DP_UI_INPUT_TOUCH) == 39, "Back corner width on touch");

  fill_bg(fb, n, light->page);
  CHECK(dp_ui_draw_hint(fb, W, H, 10, 10, 20, DP_HINT_BACK, DP_UI_INPUT_PAD, light, 0) == 20, "draw round B");
  CHECK(fb[10 * W + 10] == light->page, "round pad button corner clipped open");
  CHECK(fb[10 * W + 16] == light->chip, "round pad button top edge filled");
  uint64_t pad_b_hash = fnv1a64_rgba(fb, n);
  fill_bg(fb, n, light->page);
  CHECK(dp_ui_draw_hint(fb, W, H, 10, 10, 22, DP_HINT_BACK, DP_UI_INPUT_KEYS, light, 0) == 34, "draw Esc key");
  CHECK(fnv1a64_rgba(fb, n) != pad_b_hash, "keys and pad hints differ visually");
  fill_bg(fb, n, light->page);
  CHECK(dp_ui_draw_hint(fb, W, H, 10, 10, 22, DP_HINT_SETTINGS, DP_UI_INPUT_PAD, light, 0) == 24, "draw Menu pad hint");
  CHECK(count_diff(fb, n, light->page) > 100u, "Menu pad hint draws box and icon");
  fill_bg(fb, n, light->page);
  CHECK(dp_ui_draw_hint(fb, W, H, 10, 10, 22, DP_HINT_BACK, DP_UI_INPUT_TOUCH, light, 0) == 0, "touch draws no hint");
  CHECK(count_diff(fb, n, light->page) == 0u, "touch hint writes zero pixels");

  /* All 12 baked console system icons render gradient ink at 22px and 96px. */
  static const char *const CONSOLES[12] = {
    "nes", "snes", "gb", "gbc", "gba", "nds",
    "md", "n64", "gamecube", "ps1", "ps2", "psp"
  };
  CHECK(!dp_ui_has_system_icon("atari2600"), "unknown console has no icon");
  CHECK(!dp_ui_draw_system_icon(fb, W, H, 0, 0, 22, "atari2600", light), "unknown draw returns 0");
  for (int i = 0; i < 12; i++) {
    CHECK(dp_ui_has_system_icon(CONSOLES[i]), "known console has baked icon");
    fill_bg(fb, n, dark->page);
    CHECK(dp_ui_draw_system_icon(fb, W, H, 16, 16, 22, CONSOLES[i], dark), "draw 22px system icon");
    CHECK(count_diff(fb, n, dark->page) > 20u, "22px system icon non-empty");
    fill_bg(fb, n, light->page);
    CHECK(dp_ui_draw_system_icon(fb, W, H, 16, 16, 96, CONSOLES[i], light), "draw 96px system icon");
    CHECK(count_diff(fb, n, light->page) > 200u, "96px system icon non-empty");
  }

  /* A system's drawing takes the picked logo colour's blues, as `.sys-icon` does on the site (#2549). */
  {
    dp_theme_palette deep_l = *light;
    dp_theme_palette deep_d = *dark;
    dp_theme_palette lagoon = *light;
    dp_mark_tint_palette(&deep_l, DP_LOGO_COLOUR_DEEP, DP_THEME_MODE_LIGHT);
    dp_mark_tint_palette(&deep_d, DP_LOGO_COLOUR_DEEP, DP_THEME_MODE_DARK);
    dp_mark_tint_palette(&lagoon, DP_LOGO_COLOUR_LAGOON, DP_THEME_MODE_LIGHT);
    CHECK(deep_l.mk_b1 == light->mk_b1 && deep_l.mk_b2 == light->mk_b2 && deep_l.mk_b3 == light->mk_b3,
          "Deep keeps the light theme's blues");
    CHECK(deep_d.mk_b1 == dark->mk_b1 && deep_d.mk_b2 == dark->mk_b2 && deep_d.mk_b3 == dark->mk_b3,
          "Deep keeps the dark theme's blues");
    CHECK(lagoon.mk_b2 != light->mk_b2, "Lagoon has blues of its own");
    uint32_t *deep_fb = (uint32_t *)malloc(n * sizeof(uint32_t));
    CHECK(deep_fb != NULL, "second buffer");
    if (deep_fb) {
      fill_bg(deep_fb, n, light->page);
      CHECK(dp_ui_draw_system_icon(deep_fb, W, H, 16, 16, 96, "gba", &deep_l), "draw Deep system icon");
      fill_bg(fb, n, light->page);
      CHECK(dp_ui_draw_system_icon(fb, W, H, 16, 16, 96, "gba", &lagoon), "draw Lagoon system icon");
      size_t differ = 0u;
      for (size_t i = 0u; i < n; i++) differ += fb[i] != deep_fb[i];
      CHECK(differ > 200u, "Lagoon's system drawing differs from Deep's");
      free(deep_fb);
    }
  }

  free(fb);
}

static void test_webp_rejections_and_preview(const char *media_dir) {
  dp_media_frame f;
  char err[128];

  /* Empty, truncated, lossy VP8, bad version, oversized dimensions must all fail cleanly. */
  CHECK(!dp_media_decode_webp_lossless(NULL, 0u, &f, err, sizeof err), "reject NULL webp");

  const uint8_t not_webp[] = "NOTARIFFWEBP123456789012";
  CHECK(!dp_media_decode_webp_lossless(not_webp, sizeof not_webp - 1u, &f, err, sizeof err), "reject non-RIFF");

  const uint8_t lossy_hdr[24] = {
    'R','I','F','F', 16,0,0,0, 'W','E','B','P',
    'V','P','8',' ', 4,0,0,0, 0x10,0,0,0
  };
  CHECK(!dp_media_decode_webp_lossless(lossy_hdr, sizeof lossy_hdr, &f, err, sizeof err), "reject lossy VP8");

  const uint8_t bad_sig[26] = {
    'R','I','F','F', 18,0,0,0, 'W','E','B','P',
    'V','P','8','L', 6,0,0,0, 0x00, 0,0,0,0, 0
  };
  CHECK(!dp_media_decode_webp_lossless(bad_sig, sizeof bad_sig, &f, err, sizeof err), "reject bad VP8L sig");

  const uint8_t trunc_hdr[25] = {
    'R','I','F','F', 17,0,0,0, 'W','E','B','P',
    'V','P','8','L', 5,0,0,0, 0x2F, 0,0,0,0
  };
  CHECK(!dp_media_decode_webp_lossless(trunc_hdr, sizeof trunc_hdr, &f, err, sizeof err), "reject truncated VP8L");

  const uint8_t bad_ver[28] = {
    'R','I','F','F', 20,0,0,0, 'W','E','B','P',
    'V','P','8','L', 8,0,0,0, 0x2F, 0,0,0,0x20, 0,0,0
  };
  CHECK(!dp_media_decode_webp_lossless(bad_ver, sizeof bad_ver, &f, err, sizeof err), "reject VP8L version != 0");

  static const char *const STILLS[11] = {
    "crash-bandicoot-purple-dreamport-still.webp",
    "ghosts-n-goblins-dreamport-still.webp",
    "sonic-advance-2-dreamport-still.webp",
    "sonic-advance-3-dreamport-still.webp",
    "sonic-advance-dreamport-still.webp",
    "sonic-battle-dreamport-still.webp",
    "sonic-boost-mode-still.webp",
    "sonic-rush-boost-still.webp",
    "sonic-tricks-still.webp",
    "sonic-widescreen-still.webp",
    "the-sims-dreamport-still.webp"
  };

  if (media_dir && media_dir[0]) {
    char path[2048];
    for (int i = 0; i < 11; i++) {
      snprintf(path, sizeof path, "%s/%s", media_dir, STILLS[i]);
      memset(&f, 0, sizeof f);
      CHECK(dp_media_load_image_file(path, &f, err, sizeof err), err);
      CHECK(f.width > 0 && f.height > 0 && f.pixels != NULL, "decoded still valid");
      uint64_t h = fnv1a64_rgba(f.pixels, (size_t)f.width * (size_t)f.height);
      printf("WEBP %s %d %d %016" PRIx64 "\n", STILLS[i], f.width, f.height, h);
      dp_media_frame_free(&f);
    }

    /* dp_media_load_preview prioritizes WebP stills cleanly when pointed at media_dir. */
    dp_media_clip clip;
    CHECK(dp_media_load_preview("sonic-advance", NULL, NULL, media_dir, &clip), "load sonic-advance preview");
    CHECK(clip.frame_count == 1u && clip.frames[0].width > 0, "preview still loaded");
    dp_media_clip_free(&clip);
  }
}

/*
 * The main screen's sizes keep a letter's width to a part of a pixel, so a line is as long as the site's rule
 * makes it (a letter is two thirds of its size wide), and the four sizes every screen began with stay whole.
 */
static void test_font_widths_to_a_part_of_a_pixel(void) {
  CHECK(dp_font_measure(DP_FONT_SM, "0") == 8, "12px keeps its whole letter");
  CHECK(dp_font_measure(DP_FONT_MD, "0") == 9, "14px keeps its whole letter");
  CHECK(dp_font_measure(DP_FONT_MD, "0000000000") == 90, "ten whole letters are ten times one");
  CHECK(dp_font_ch(DP_FONT_13_5) == 9.0, "a 13.5px letter is 9 wide");
  CHECK(dp_font_ch(DP_FONT_12_BOLD) == 8.0, "a bold 12px letter is 8 wide");
  double ch11 = dp_font_ch(DP_FONT_11);
  CHECK(ch11 > 7.3 && ch11 < 7.36, "an 11px letter is 7 and a third wide");
  double ch14 = dp_font_ch(DP_FONT_14);
  CHECK(ch14 > 9.3 && ch14 < 9.36, "a 14px letter is 9 and a third wide");
  /* three letters of 9 and a third come to 28, where three whole letters of 9 come to 27 */
  CHECK(dp_font_measure(DP_FONT_14, "000") == 28, "a line's length adds the parts of a pixel up");
  CHECK(dp_font_measure(DP_FONT_14_BOLD, "000") == 28, "the bold 14px letter is as wide");
  CHECK(dp_font_measure(DP_FONT_11, "Enter") == 37, "Enter on a key is 37 wide");
  CHECK(dp_font_measure(DP_FONT_11_5, "000") == 23, "three 11.5px letters are 23 wide");

  /* an icon drawn to fit: the site's 9 by 9 drawings at 15, each square 1 or 2 pixels, none past the box */
  enum { W = 40, H = 40 };
  static uint32_t fb[W * H];
  const uint32_t bg = 0xFF000000u;
  for (int id = 0; id < (int)DP_ICON_COUNT; id++) {
    int iw = 0, ih = 0;
    dp_ui_pixel_icon_size((dp_ui_icon_id)id, &iw, &ih);
    fill_bg(fb, (size_t)(W * H), bg);
    dp_ui_draw_pixel_icon_fit(fb, W, H, 10, 10, 15, 15, (dp_ui_icon_id)id, 0xFFFFFFFFu);
    size_t in = 0u, out = 0u;
    int max_x = -1, max_y = -1;
    for (int y = 0; y < H; y++) {
      for (int x = 0; x < W; x++) {
        if (fb[y * W + x] == bg) continue;
        if (x >= 10 && x < 25 && y >= 10 && y < 25) in++;
        else out++;
        if (x > max_x) max_x = x;
        if (y > max_y) max_y = y;
      }
    }
    CHECK(in > 0u && out == 0u, "a fitted icon draws inside its box only");
    CHECK(max_x == 24 || max_y == 24, "a fitted icon reaches its box's far edge");

    /* at a whole multiple, fitting is the old drawing */
    static uint32_t a[W * H], b[W * H];
    fill_bg(a, (size_t)(W * H), bg);
    fill_bg(b, (size_t)(W * H), bg);
    dp_ui_draw_pixel_icon(a, W, H, 4, 4, 2, (dp_ui_icon_id)id, 0xFFFFFFFFu);
    dp_ui_draw_pixel_icon_fit(b, W, H, 4, 4, iw * 2, ih * 2, (dp_ui_icon_id)id, 0xFFFFFFFFu);
    CHECK(memcmp(a, b, sizeof a) == 0, "fitting at twice the size is drawing at scale 2");
  }
}

/*
 * A corner button's colour fades to the hover colour and back over 0.15 s, and a switch's knob crosses in four steps
 * over 0.12 s, at once with Calm motion, as the site's .corner and .switch-knob do; drawn without the clock running,
 * or after being out of sight, each shows as it is.
 */
static int channel_gap(uint32_t a, uint32_t b) {
  int sum = 0;
  for (int sh = 0; sh < 24; sh += 8) {
    int d = (int)((a >> sh) & 0xFFu) - (int)((b >> sh) & 0xFFu);
    sum += d < 0 ? -d : d;
  }
  return sum;
}

static void test_corner_and_switch_motion(void) {
  const dp_theme_palette *pal = dp_theme_palette_for(DP_THEME_MODE_LIGHT);
  enum { W = 120, H = 80 };
  static uint32_t fb[W * H];
  const size_t n = (size_t)(W * H);
  /* inside the corner's frame, clear of its key and icon */
  const int spot = 25 * W + 25;
#define CORNER(hov) dp_ui_draw_corner_for(fb, W, H, 20, 20, 60, 38, DP_HINT_SETTINGS, DP_UI_INPUT_KEYS, DP_ICON_SETTINGS, \
                                          pal->ink, (hov), pal->line, pal)
#define SWITCH(x, on) dp_ui_draw_switch(fb, W, H, (x), 10, (on), pal)

  /* before the clock first runs: at rest, as every picture the tests above hash */
  fill_bg(fb, n, pal->page);
  CORNER(0);
  const uint32_t paper = fb[spot];
  fill_bg(fb, n, pal->page);
  CORNER(1);
  const uint32_t lit = fb[spot];
  CHECK(paper == pal->paper && lit == pal->hover, "a corner at rest is paper, and hover colour under the pointer");
  fill_bg(fb, n, pal->page);
  SWITCH(10, 0);
  const uint64_t sw_off = fnv1a64_rgba(fb, n);
  fill_bg(fb, n, pal->page);
  SWITCH(10, 1);
  const uint64_t sw_on = fnv1a64_rgba(fb, n);

  dp_ui_motion_tick(16u, 0);
  fill_bg(fb, n, pal->page);
  CORNER(0);
  CHECK(fb[spot] == paper, "a corner first seen shows as it is");

  /* the pointer comes: the colour moves from paper toward the hover colour each frame, there after 0.15 s */
  int last = 0, mid = 0;
  for (int f = 0; f < 12; f++) {
    dp_ui_motion_tick(16u, 0);
    fill_bg(fb, n, pal->page);
    CORNER(1);
    int gap = channel_gap(fb[spot], paper);
    CHECK(gap >= last, "a corner's colour never turns back while the pointer stays");
    if (fb[spot] != paper && fb[spot] != lit) mid++;
    last = gap;
  }
  CHECK(fb[spot] == lit, "a corner reaches the hover colour");
  CHECK(mid >= 6, "a corner passes through colours between the two");

  /* the pointer leaves halfway back in: it turns back from where it is, and gets home sooner */
  for (int f = 0; f < 3; f++) {
    dp_ui_motion_tick(16u, 0);
    fill_bg(fb, n, pal->page);
    CORNER(0);
  }
  CHECK(fb[spot] != paper && fb[spot] != lit, "a corner fading out is between the two");
  for (int f = 0; f < 3; f++) {
    dp_ui_motion_tick(16u, 0);
    fill_bg(fb, n, pal->page);
    CORNER(1);
  }
  uint32_t back = fb[spot];
  CHECK(back != paper && back != lit, "a corner turned back is between the two");
  for (int f = 0; f < 8; f++) {
    dp_ui_motion_tick(16u, 0);
    fill_bg(fb, n, pal->page);
    CORNER(1);
  }
  CHECK(fb[spot] == lit, "a corner turned back gets there");

  /* a switch turned on: four steps across, then at rest on */
  dp_ui_motion_tick(16u, 0);
  fill_bg(fb, n, pal->page);
  SWITCH(10, 0);
  uint64_t seen[8];
  int kinds = 0;
  for (int f = 0; f < 10; f++) {
    dp_ui_motion_tick(16u, 0);
    fill_bg(fb, n, pal->page);
    SWITCH(10, 1);
    uint64_t h = fnv1a64_rgba(fb, n);
    if (h == sw_on) break;
    CHECK(h != sw_off, "a switch on its way is not the switch off");
    int known = 0;
    for (int k = 0; k < kinds; k++) known |= seen[k] == h;
    if (!known && kinds < 8) seen[kinds++] = h;
  }
  CHECK(fnv1a64_rgba(fb, n) == sw_on, "a switch gets to on within 0.12 s and a frame");
  CHECK(kinds == 4, "a switch's knob crosses in four steps");

  /* out of sight for a while, then drawn in the other state: as it is at once */
  for (int f = 0; f < 4; f++) dp_ui_motion_tick(16u, 0);
  fill_bg(fb, n, pal->page);
  SWITCH(10, 0);
  CHECK(fnv1a64_rgba(fb, n) == sw_off, "a switch back in sight shows as it is");

  /* Calm motion: the knob is over at once, and the corner still fades */
  dp_ui_motion_tick(16u, 1);
  fill_bg(fb, n, pal->page);
  SWITCH(10, 1);
  CHECK(fnv1a64_rgba(fb, n) == sw_on, "with Calm motion a switch turns at once");
  dp_ui_motion_tick(16u, 1);
  fill_bg(fb, n, pal->page);
  CORNER(1);
  for (int f = 0; f < 2; f++) {
    dp_ui_motion_tick(16u, 1);
    fill_bg(fb, n, pal->page);
    CORNER(0);
  }
  CHECK(fb[spot] != paper && fb[spot] != lit, "with Calm motion a corner still fades");
#undef CORNER
#undef SWITCH
}

static void test_wave1a_primitives_and_fixes(void) {
  const dp_theme_palette *light = dp_theme_palette_for(DP_THEME_MODE_LIGHT);
  const dp_theme_palette *dark = dp_theme_palette_for(DP_THEME_MODE_DARK);
  const int W = 320, H = 180;
  size_t n = (size_t)W * (size_t)H;
  uint32_t *fb = (uint32_t *)malloc(n * sizeof(uint32_t));
  uint32_t *fb2 = (uint32_t *)malloc(n * sizeof(uint32_t));
  CHECK(fb != NULL && fb2 != NULL, "alloc wave1a test fbs");

  /* 1. dp_font_draw_clipped strict horizontal clip (zero bleed past x + max_w) and trailing space trim. */
  const uint32_t bg = 0xFFFFFFFFu;
  const uint32_t ink = 0xFF38170Au;
  for (int mw = 25; mw <= 110; mw += 7) {
    fill_bg(fb, n, bg);
    dp_font_draw_clipped(fb, W, H, 12, 16, mw, DP_FONT_14, ink,
                         "Word One   Word Two   Super Long Game Name");
    int max_x = -1;
    for (int y = 0; y < H; y++) {
      for (int x = 0; x < W; x++) {
        if (fb[y * W + x] != bg && x > max_x) max_x = x;
      }
    }
    CHECK(max_x < 12 + mw, "dp_font_draw_clipped never bleeds past x + max_w");
  }

  /* Final newline-terminated line in dp_font_draw_wrapped never overflows max_w when appending ellipsis. */
  fill_bg(fb, n, bg);
  dp_font_draw_wrapped(fb, W, H, 10, 10, 60, 1, 2, DP_FONT_14, ink, "ABCDEFGH\nSecond line");
  for (int y = 0; y < H; y++) {
    for (int x = 70; x < W; x++) {
      CHECK(fb[y * W + x] == bg, "wrapped newline ellipsis never overflows max_w");
    }
  }

  /* 2. dp_font_ink_bounds exact measurements. */
  int ix0 = 0, ix1 = 0, iy0 = 0, iy1 = 0;
  dp_font_ink_bounds(DP_FONT_11, "M", &ix0, &ix1, &iy0, &iy1);
  CHECK(ix1 - ix0 == 7 && iy0 == 0 && iy1 == 8, "DP_FONT_11 M ink is 7x8");
  dp_font_ink_bounds(DP_FONT_11, "", &ix0, &ix1, &iy0, &iy1);
  CHECK(ix0 == 0 && ix1 == 0 && iy0 == 0 && iy1 == 0, "empty string has zero ink bounds");

  /* 3. dp_ui_draw_keycap vertical (7px top/bottom) and even horizontal padding on M/Z/H. */
  fill_bg(fb, n, bg);
  int mkw = dp_ui_draw_keycap(fb, W, H, 20, 20, "M", light, 0);
  CHECK(mkw == dp_ui_key_width("M") && mkw == 25, "odd-width key M widens by 1px for even horizontal padding");
  int ink_x0 = W, ink_x1 = -1, ink_y0 = H, ink_y1 = -1;
  for (int y = 20; y < 42; y++) {
    for (int x = 20; x < 20 + mkw; x++) {
      if (fb[y * W + x] != bg && fb[y * W + x] != light->chip) {
        if (x < ink_x0) ink_x0 = x;
        if (x + 1 > ink_x1) ink_x1 = x + 1;
        if (y < ink_y0) ink_y0 = y;
        if (y + 1 > ink_y1) ink_y1 = y + 1;
      }
    }
  }
  CHECK((ink_y0 - 20) == 7 && (42 - ink_y1) == 7, "keycap M has exact 7px top and 7px bottom padding");
  CHECK((ink_x0 - 20) == (20 + mkw - ink_x1), "keycap M has exact equal left and right padding");

  /* 4. dp_ui_draw_arrow_keycap & dp_ui_arrow_keycap_width. */
  CHECK(dp_ui_arrow_keycap_width() == 49, "arrow keycap width is 49");
  fill_bg(fb, n, bg);
  dp_ui_draw_arrow_keycap(fb, W, H, 20, 20, light);
  CHECK(count_diff(fb, n, bg) > 200u, "arrow keycap draws pixels");

  /* 5. dp_ui_draw_seg strict outer bounds [x, x+w) x [y, y+h) and dp_ui_draw_seg_ex states. */
  const char *opts[3] = { "System", "Light", "Dark" };
  fill_bg(fb, n, bg);
  dp_ui_draw_seg(fb, W, H, 30, 40, 210, 36, opts, 3, 1, light);
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      if (fb[y * W + x] != bg) {
        CHECK(x >= 30 && x < 240 && y >= 40 && y < 76, "dp_ui_draw_seg stays strictly inside [x,x+w)x[y,y+h)");
      }
    }
  }
  const int custom_w[3] = { 66, 68, 72 };
  fill_bg(fb, n, dark->page);
  dp_ui_draw_seg_ex(fb, W, H, 30, 40, 210, 36, opts, custom_w, 3, 0, 1, 2, 1, -1, DP_FONT_13_5, dark);
  CHECK(count_diff(fb, n, dark->page) > 400u, "dp_ui_draw_seg_ex draws with custom widths/hover/focus/pressed");

  /* 6. dp_ui_pad_style & dp_ui_draw_pad_chip_raw. */
  CHECK(dp_ui_get_pad_style() == DP_UI_PAD_STYLE_XBOX, "default pad style is Xbox");
  CHECK(dp_ui_pad_chip_width("A") == 20 && dp_ui_pad_chip_width("RS") == 24 && dp_ui_pad_chip_width("LB") == 24,
        "Xbox pad chip widths");
  fill_bg(fb, n, bg);
  dp_ui_draw_pad_chip_raw(fb, W, H, 10, 10, "A", 0u, light);
  uint64_t h_xbox_a = fnv1a64_rgba(fb, n);

  dp_ui_set_pad_style(DP_UI_PAD_STYLE_PS);
  CHECK(dp_ui_get_pad_style() == DP_UI_PAD_STYLE_PS, "pad style switched to PS");
  CHECK(dp_ui_pad_chip_width("A") == 20 && dp_ui_pad_chip_width("RS") == 24 && dp_ui_pad_chip_width("LB") == 24,
        "PS pad chip widths (Cross=20, R3=24, L1=24)");
  fill_bg(fb, n, bg);
  dp_ui_draw_pad_chip_raw(fb, W, H, 10, 10, "A", 0u, light);
  uint64_t h_ps_a = fnv1a64_rgba(fb, n);
  CHECK(h_ps_a != h_xbox_a, "PS Cross differs visually from Xbox A");

  dp_ui_set_pad_style(DP_UI_PAD_STYLE_NINTENDO);
  CHECK(dp_ui_get_pad_style() == DP_UI_PAD_STYLE_NINTENDO, "pad style switched to Nintendo");
  CHECK(dp_ui_pad_chip_width("A") == 20 && dp_ui_pad_chip_width("LB") == 20, "Nintendo B=20 and L=20");
  fill_bg(fb, n, bg);
  dp_ui_draw_pad_chip_raw(fb, W, H, 10, 10, "A", 0u, light);
  uint64_t h_nin_a = fnv1a64_rgba(fb, n);
  CHECK(h_nin_a != h_xbox_a && h_nin_a != h_ps_a, "Nintendo B differs visually from Xbox A and PS Cross");
  dp_ui_set_pad_style(DP_UI_PAD_STYLE_XBOX);

  /* 7. dp_ui_draw_switch_ex hover, disabled, and widget_id states. */
  fill_bg(fb, n, light->page);
  dp_ui_draw_switch_ex(fb, W, H, 20, 20, 0, 0, 0, 101u, light);
  uint64_t sw_off_idle = fnv1a64_rgba(fb, n);
  fill_bg(fb, n, light->page);
  dp_ui_draw_switch_ex(fb, W, H, 20, 20, 0, 1, 0, 101u, light);
  uint64_t sw_off_hover = fnv1a64_rgba(fb, n);
  fill_bg(fb, n, light->page);
  dp_ui_draw_switch_ex(fb, W, H, 20, 20, 0, 0, 1, 102u, light);
  uint64_t sw_disabled = fnv1a64_rgba(fb, n);
  CHECK(sw_off_hover != sw_off_idle, "hovered off switch brightens knob");
  CHECK(sw_disabled != sw_off_idle, "disabled switch is visually distinct from interactive off switch");

  /* 8. ICON_TROPHY 9x9 horizontal symmetry. */
  fill_bg(fb, n, bg);
  dp_ui_draw_pixel_icon(fb, W, H, 10, 10, 1, DP_ICON_TROPHY, ink);
  for (int ry = 0; ry < 9; ry++) {
    for (int rx = 0; rx < 9; rx++) {
      CHECK(fb[(10 + ry) * W + (10 + rx)] == fb[(10 + ry) * W + (10 + 8 - rx)],
            "ICON_TROPHY is mirror-symmetric on 9x9");
    }
  }

  /* 9. dp_ui_draw_px_icon scales cleanly below 24 and at non-multiples. */
  int pxi = dp_ui_px_icon_find("controller");
  if (pxi < 0) pxi = 0;
  fill_bg(fb, n, bg);
  dp_ui_draw_px_icon(fb, W, H, 10, 10, 16, pxi, ink);
  CHECK(count_diff(fb, n, bg) > 10u, "dp_ui_draw_px_icon draws at size 16");
  fill_bg(fb, n, bg);
  dp_ui_draw_px_icon(fb, W, H, 10, 10, 36, pxi, ink);
  CHECK(count_diff(fb, n, bg) > 40u, "dp_ui_draw_px_icon draws at size 36");

  /* 10. dp_ui_draw_tooltip above and below stays clamped in viewport. */
  fill_bg(fb, n, light->page);
  dp_ui_draw_tooltip(fb, W, H, 4, 60, 1, "Settings", light);
  CHECK(count_diff(fb, n, light->page) > 100u, "tooltip above draws cleanly near left edge");
  fill_bg(fb, n, dark->page);
  dp_ui_draw_tooltip(fb, W, H, W - 4, 40, 0, "Profile & Achievements", dark);
  CHECK(count_diff(fb, n, dark->page) > 100u, "tooltip below draws cleanly near right edge");

  /* 11. dp_ui_smooth_scroll_step convergence and calm instant snap. */
  double cur = 0.0;
  CHECK(dp_ui_smooth_scroll_step(&cur, 100.0, 16u, 1) == 0 && cur == 100.0, "smooth scroll snaps on calm");
  cur = 0.0;
  int moving = 1;
  int steps = 0;
  while (moving && steps < 60) {
    double prev = cur;
    moving = dp_ui_smooth_scroll_step(&cur, 100.0, 16u, 0);
    CHECK(cur > prev && cur <= 100.0, "smooth scroll moves monotonically toward target");
    steps++;
  }
  CHECK(moving == 0 && cur == 100.0 && steps > 5 && steps < 50, "smooth scroll converges smoothly");

  /* 12. dp_ui_format_date & dp_ui_format_date_ms. */
  char dstr[32];
  dp_ui_format_date("2026-12-06", dstr, sizeof dstr);
  CHECK(strcmp(dstr, "6 Dec 2026") == 0, "format ISO date YYYY-MM-DD");
  dp_ui_format_date("2024-02-29T18:45:00Z", dstr, sizeof dstr);
  CHECK(strcmp(dstr, "29 Feb 2024") == 0, "format ISO datetime leap year");
  dp_ui_format_date("2026-02-30", dstr, sizeof dstr);
  CHECK(dstr[0] == '\0', "reject invalid day 2026-02-30");
  dp_ui_format_date(NULL, dstr, sizeof dstr);
  CHECK(dstr[0] == '\0', "reject NULL date");
  dp_ui_format_date_ms(1796515200000LL, dstr, sizeof dstr);
  CHECK(strcmp(dstr, "6 Dec 2026") == 0, "format UTC ms date");

  /* 13. Opening cover truncated title skips animated dots so no double ellipsis occurs. */
  int brect[4] = {0};
  dp_ui_draw_opening_cover(fb, 200, 180, "A Very Extremely Long Game Title That Overflows Narrow Screen", 1200u,
                           DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_MOTION_FULL, DP_UI_INPUT_KEYS, 0, 0, dp_mark_draw, brect);
  dp_ui_draw_opening_cover(fb2, 200, 180, "A Very Extremely Long Game Title That Overflows Narrow Screen", 1500u,
                           DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_MOTION_FULL, DP_UI_INPUT_KEYS, 0, 0, dp_mark_draw, brect);
  CHECK(memcmp(fb, fb2, 200u * 180u * sizeof(uint32_t)) == 0, "truncated opening cover omits animated dots");

  /* 14. DP_UI_SND_UNLOCK synthesis and EDGE gain balance vs MOVE. */
  enum { SCAP = 16384 };
  float *sl = (float *)malloc(SCAP * sizeof(float));
  float *sr = (float *)malloc(SCAP * sizeof(float));
  CHECK(sl != NULL && sr != NULL, "alloc sound test buffers");
  int n_unlock = dp_ui_sound_synth(DP_UI_SND_UNLOCK, 48000.0, sl, sr, SCAP);
  CHECK(n_unlock > 4000 && n_unlock <= SCAP, "DP_UI_SND_UNLOCK duration in expected range");
  double e_unlock = 0.0;
  for (int i = 0; i < n_unlock; i++) {
    CHECK(isfinite(sl[i]) && fabs(sl[i]) <= 0.25f && sl[i] == sr[i], "UNLOCK samples valid and bounded");
    e_unlock += (double)sl[i] * (double)sl[i];
  }
  CHECK(e_unlock > 0.01, "UNLOCK has audible energy");

  int n_move = dp_ui_sound_synth(DP_UI_SND_MOVE, 48000.0, sl, sr, SCAP);
  double rms_move = 0.0;
  for (int i = 0; i < n_move; i++) rms_move += (double)sl[i] * (double)sl[i];
  rms_move = sqrt(rms_move / (double)n_move);

  int n_edge = dp_ui_sound_synth(DP_UI_SND_EDGE, 48000.0, sl, sr, SCAP);
  double rms_edge = 0.0;
  for (int i = 0; i < n_edge; i++) rms_edge += (double)sl[i] * (double)sl[i];
  rms_edge = sqrt(rms_edge / (double)n_edge);
  double db_diff = 20.0 * log10(rms_edge / rms_move);
  CHECK(db_diff >= -2.0 && db_diff <= 4.5, "EDGE RMS sits smoothly within ~3-4 dB of MOVE");
  free(sl);
  free(sr);

  /* 15. dp_mark_draw alone=1 omits white eye glint & dp_mark_morph Calm retarget does not flash. */
  {
    const int MS = 96;
    uint32_t *m0 = (uint32_t *)calloc((size_t)MS * (size_t)MS, sizeof(uint32_t));
    uint32_t *m1 = (uint32_t *)calloc((size_t)MS * (size_t)MS, sizeof(uint32_t));
    CHECK(m0 != NULL && m1 != NULL, "alloc mark alone buffers");
    dp_mark_draw(m0, MS, MS, 0, 0, MS, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_THEME_MODE_LIGHT, 0);
    dp_mark_draw(m1, MS, MS, 0, 0, MS, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_THEME_MODE_LIGHT, 1);
    int glint_whole = 0, glint_alone = 0;
    /* Leap eye region in [0..96): x in [50..64], y in [18..34]. */
    for (int y = 18; y < 34; y++) {
      for (int x = 50; x < 64; x++) {
        if (m0[y * MS + x] == 0xFFFFFFFFu) glint_whole++;
        if (m1[y * MS + x] == 0xFFFFFFFFu) glint_alone++;
      }
    }
    CHECK(glint_whole > 0 && glint_alone == 0, "dp_mark_draw alone=1 skips white eye glint");
    free(m0);
    free(m1);

    dp_mark_morph *mm = dp_mark_morph_create(DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_THEME_MODE_LIGHT);
    CHECK(mm != NULL, "create mark morph");
    dp_mark_morph_set(mm, DP_LOGO_POSE_JUMP, DP_LOGO_COLOUR_DEEP, DP_THEME_MODE_LIGHT, DP_MOTION_CALM);
    dp_mark_morph_tick(mm, 75u);
    fill_bg(fb, (size_t)MS * (size_t)MS, 0xFF000000u);
    dp_mark_morph_draw(mm, fb, MS, MS, 0, 0, MS);
    uint64_t sum_before = 0u;
    for (int i = 0; i < MS * MS; i++) sum_before += (fb[i] & 0xFFu);
    /* Retarget mid-Calm fade-out: opacity must keep falling, not flash back to 100%. */
    dp_mark_morph_set(mm, DP_LOGO_POSE_SLEEP, DP_LOGO_COLOUR_DEEP, DP_THEME_MODE_LIGHT, DP_MOTION_CALM);
    dp_mark_morph_tick(mm, 16u);
    fill_bg(fb, (size_t)MS * (size_t)MS, 0xFF000000u);
    dp_mark_morph_draw(mm, fb, MS, MS, 0, 0, MS);
    uint64_t sum_after = 0u;
    for (int i = 0; i < MS * MS; i++) sum_after += (fb[i] & 0xFFu);
    CHECK(sum_after <= sum_before, "mid-Calm mark retarget does not flash opacity back up");
    dp_mark_morph_destroy(mm);
  }

  /* 16. dp_ui_view_anim mid-open close continuity and resized underlay scaling. */
  {
    const int VW = 120, VH = 90;
    uint32_t *under = (uint32_t *)malloc((size_t)VW * (size_t)VH * sizeof(uint32_t));
    uint32_t *vfb = (uint32_t *)malloc((size_t)VW * (size_t)VH * sizeof(uint32_t));
    CHECK(under != NULL && vfb != NULL, "alloc view anim test buffers");
    fill_bg(under, (size_t)VW * (size_t)VH, 0xFF112233u);

    dp_ui_view_anim va;
    memset(&va, 0, sizeof va);
    dp_ui_view_anim_begin_open(&va, under, VW, VH, DP_MOTION_FULL);
    dp_ui_view_anim_tick(&va, 80u); /* mid-open */
    fill_bg(vfb, (size_t)VW * (size_t)VH, 0xFFFFFFFFu);
    uint32_t *layer = dp_ui_view_anim_begin_frame(&va, vfb, VW, VH);
    CHECK(layer != NULL, "mid-open begin_frame returns layer");
    uint8_t mid_open_r = (uint8_t)(vfb[0] & 0xFFu);

    /* Immediately start closing from mid-open: first frame must NOT flash to white (255)! */
    dp_ui_view_anim_begin_close(&va, DP_MOTION_FULL);
    fill_bg(vfb, (size_t)VW * (size_t)VH, 0xFFFFFFFFu);
    layer = dp_ui_view_anim_begin_frame(&va, vfb, VW, VH);
    CHECK(layer != NULL, "mid-open close begin_frame returns layer");
    uint8_t close_start_r = (uint8_t)(vfb[0] & 0xFFu);
    CHECK(abs((int)close_start_r - (int)mid_open_r) <= 2, "mid-open close continues underlay smoothly without flash");

    /* Resized viewport while closing scales underlay cleanly instead of dropping to blank. */
    const int RW = 160, RH = 110;
    uint32_t *rfb = (uint32_t *)malloc((size_t)RW * (size_t)RH * sizeof(uint32_t));
    CHECK(rfb != NULL, "alloc resized view fb");
    dp_ui_view_anim_tick(&va, 160u); /* settled closed */
    fill_bg(rfb, (size_t)RW * (size_t)RH, 0xFFFFFFFFu);
    (void)dp_ui_view_anim_begin_frame(&va, rfb, RW, RH);
    CHECK(rfb[0] == 0xFF112233u && rfb[(RH - 1) * RW + (RW - 1)] == 0xFF112233u,
          "resized underlay scales cleanly across new viewport");

    dp_ui_view_anim_free(&va);
    free(rfb);
    free(under);
    free(vfb);
  }

  free(fb);
  free(fb2);
}

static uint32_t png_test_crc32(const uint8_t *data, size_t len) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0u; i < len; i++) {
    c ^= data[i];
    for (int k = 0; k < 8; k++) c = (c & 1u) ? ((c >> 1) ^ 0xEDB88320u) : (c >> 1);
  }
  return c ^ 0xFFFFFFFFu;
}

static uint32_t png_test_adler32(const uint8_t *data, size_t len) {
  uint32_t s1 = 1u, s2 = 0u;
  for (size_t i = 0u; i < len; i++) {
    s1 = (s1 + data[i]) % 65521u;
    s2 = (s2 + s1) % 65521u;
  }
  return (s2 << 16) | s1;
}

static void png_put_be32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)((v >> 24) & 0xFFu);
  p[1] = (uint8_t)((v >> 16) & 0xFFu);
  p[2] = (uint8_t)((v >> 8) & 0xFFu);
  p[3] = (uint8_t)(v & 0xFFu);
}

static size_t png_append_chunk(uint8_t *out, const char type[4], const uint8_t *payload, uint32_t plen) {
  png_put_be32(out, plen);
  memcpy(out + 4, type, 4u);
  if (plen > 0u && payload) memcpy(out + 8, payload, plen);
  png_put_be32(out + 8u + plen, png_test_crc32(out + 4, (size_t)plen + 4u));
  return (size_t)plen + 12u;
}

static void test_render_media_optimizations(const char *media_dir) {
  const dp_theme_palette *light = dp_theme_palette_for(DP_THEME_MODE_LIGHT);
  const dp_theme_palette *dark = dp_theme_palette_for(DP_THEME_MODE_DARK);
  const int W = 200, H = 160;
  size_t n = (size_t)W * (size_t)H;
  uint32_t *fb = (uint32_t *)malloc(n * sizeof(uint32_t));
  uint32_t *fb2 = (uint32_t *)malloc(n * sizeof(uint32_t));
  CHECK(fb != NULL && fb2 != NULL, "alloc opt test fbs");

  /* 1. dp_ui_draw_notched_outer stays strictly inside [x, x+w) x [y, y+h) and matches notched_box. */
  const uint32_t bg = 0xFF102030u;
  const uint32_t fill = 0xFF405060u;
  const uint32_t border = 0xFF708090u;
  fill_bg(fb, n, bg);
  fill_bg(fb2, n, bg);
  dp_ui_draw_notched_outer(fb, W, H, 20, 30, 60, 40, fill, border);
  dp_ui_draw_notched_box(fb2, W, H, 22, 32, 56, 36, fill, border, 2);
  CHECK(memcmp(fb, fb2, n * sizeof(uint32_t)) == 0, "notched_outer matches notched_box inset by 2px");
  CHECK(fb[30 * W + 20] == bg && fb[30 * W + 79] == bg, "notched_outer top corners stay open");
  CHECK(fb[69 * W + 20] == bg && fb[69 * W + 79] == bg, "notched_outer bottom corners stay open");
  CHECK(fb[30 * W + 22] == border && fb[69 * W + 22] == border, "notched_outer top/bottom borders at outer edge");
  CHECK(fb[32 * W + 20] == border && fb[32 * W + 79] == border, "notched_outer left/right borders at outer edge");
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      if (fb[y * W + x] != bg) {
        CHECK(x >= 20 && x < 80 && y >= 30 && y < 70, "notched_outer stays strictly inside bounds");
      }
    }
  }
  fill_bg(fb, n, bg);
  dp_ui_draw_notched_outer(fb, W, H, 20, 30, 4, 40, fill, border);
  dp_ui_draw_notched_outer(fb, W, H, 20, 30, 40, 4, fill, border);
  CHECK(count_diff(fb, n, bg) == 0u, "notched_outer ignores boxes <= 4px wide or tall");

  /* 2. dp_ui_page_bg_ensure returns cached pixels matching dp_ui_draw_page_bg. */
  dp_ui_bg_cache bgc;
  memset(&bgc, 0, sizeof bgc);
  const uint32_t *ens = dp_ui_page_bg_ensure(W, H, light, DP_THEME_MODE_LIGHT, &bgc);
  CHECK(ens != NULL, "page_bg_ensure populates cache");
  dp_ui_draw_page_bg(fb, W, H, light, DP_THEME_MODE_LIGHT, NULL);
  CHECK(memcmp(ens, fb, n * sizeof(uint32_t)) == 0, "page_bg_ensure matches uncached render");
  const uint32_t *ens_dark = dp_ui_page_bg_ensure(W, H, dark, DP_THEME_MODE_DARK, &bgc);
  CHECK(ens_dark != NULL, "page_bg_ensure updates on theme change");
  dp_ui_draw_page_bg(fb, W, H, dark, DP_THEME_MODE_DARK, NULL);
  CHECK(memcmp(ens_dark, fb, n * sizeof(uint32_t)) == 0, "page_bg_ensure dark matches uncached render");
  dp_ui_bg_cache_free(&bgc);

  /* 3. Mark LRU cache (eviction + hit parity + negative clipping) and dp_mark_morph_draw caching. */
  fill_bg(fb, n, light->page);
  dp_mark_draw(fb, W, H, 10, 10, 64, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_THEME_MODE_LIGHT, 0);
  uint64_t mark_first = fnv1a64_rgba(fb, n);
  /* Cycle > 8 distinct keys to force LRU eviction, then redraw original key. */
  for (int p = 0; p < 3; p++) {
    for (int c = 0; c < 3; c++) {
      for (int a = 0; a < 2; a++) {
        fill_bg(fb2, n, light->page);
        dp_mark_draw(fb2, W, H, 10, 10, 64, (dp_logo_pose)p, (dp_logo_colour)c, DP_THEME_MODE_LIGHT, a);
        CHECK(count_diff(fb2, n, light->page) > 200u, "mark draw renders across cache evictions");
      }
    }
  }
  fill_bg(fb, n, light->page);
  dp_mark_draw(fb, W, H, 10, 10, 64, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_THEME_MODE_LIGHT, 0);
  CHECK(fnv1a64_rgba(fb, n) == mark_first, "mark redraw after eviction matches bit-for-bit");
  fill_bg(fb, n, light->page);
  dp_mark_draw(fb, W, H, 10, 10, 64, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_THEME_MODE_LIGHT, 0);
  CHECK(fnv1a64_rgba(fb, n) == mark_first, "mark cache hit matches bit-for-bit");
  /* Negative-coordinate and far-edge clipping stay safe and draw visible pixels. */
  fill_bg(fb, n, light->page);
  dp_mark_draw(fb, W, H, -20, -20, 64, DP_LOGO_POSE_SLEEP, DP_LOGO_COLOUR_LAGOON, DP_THEME_MODE_DARK, 0);
  dp_mark_draw(fb, W, H, W - 20, H - 20, 64, DP_LOGO_POSE_JUMP, DP_LOGO_COLOUR_SOFT, DP_THEME_MODE_LIGHT, 1);
  CHECK(count_diff(fb, n, light->page) > 100u, "mark clipped draws succeed cleanly");

  dp_mark_morph *mm = dp_mark_morph_create(DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_THEME_MODE_LIGHT);
  CHECK(mm != NULL, "create mark morph for cache check");
  fill_bg(fb, n, light->page);
  dp_mark_morph_draw(mm, fb, W, H, 10, 10, 64);
  CHECK(fnv1a64_rgba(fb, n) == mark_first, "settled morph draw matches dp_mark_draw");
  fill_bg(fb2, n, light->page);
  dp_mark_morph_draw(mm, fb2, W, H, 10, 10, 64);
  CHECK(memcmp(fb, fb2, n * sizeof(uint32_t)) == 0, "idle morph cache hit matches bit-for-bit");
  /* Calm colour change keeps dp_mark_morph_active()==0, yet MUST invalidate cached bitmap immediately. */
  dp_mark_morph_set(mm, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_LAGOON, DP_THEME_MODE_LIGHT, DP_MOTION_CALM);
  CHECK(!dp_mark_morph_active(mm), "calm colour switch settles immediately");
  fill_bg(fb, n, light->page);
  dp_mark_morph_draw(mm, fb, W, H, 10, 10, 64);
  fill_bg(fb2, n, light->page);
  dp_mark_draw(fb2, W, H, 10, 10, 64, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_LAGOON, DP_THEME_MODE_LIGHT, 0);
  CHECK(memcmp(fb, fb2, n * sizeof(uint32_t)) == 0, "calm colour switch updates morph cache immediately");
  /* Full pose morph settles to exact target pose bitmap and caches it. */
  dp_mark_morph_set(mm, DP_LOGO_POSE_SLEEP, DP_LOGO_COLOUR_LAGOON, DP_THEME_MODE_DARK, DP_MOTION_FULL);
  for (int i = 0; i < 16; i++) dp_mark_morph_tick(mm, 60u);
  CHECK(!dp_mark_morph_active(mm), "full pose+colour morph settled");
  fill_bg(fb, n, dark->page);
  dp_mark_morph_draw(mm, fb, W, H, 10, 10, 72);
  fill_bg(fb2, n, dark->page);
  dp_mark_draw(fb2, W, H, 10, 10, 72, DP_LOGO_POSE_SLEEP, DP_LOGO_COLOUR_LAGOON, DP_THEME_MODE_DARK, 0);
  CHECK(memcmp(fb, fb2, n * sizeof(uint32_t)) == 0, "settled morph matches target pose/colour/mode/size");
  dp_mark_morph_destroy(mm);

  /* 4. System icon 16-slot LRU cache (eviction, opacity, clipping). */
  static const char *const CONS[12] = {
    "nes", "snes", "gb", "gbc", "gba", "nds", "md", "n64", "gamecube", "ps1", "ps2", "psp"
  };
  fill_bg(fb, n, dark->page);
  CHECK(dp_ui_draw_system_icon_opacity(fb, W, H, 12, 12, 64, "gba", dark, 180) == 1, "draw gba icon op=180");
  uint64_t gba_180 = fnv1a64_rgba(fb, n);
  for (int i = 0; i < 12; i++) {
    fill_bg(fb2, n, light->page);
    CHECK(dp_ui_draw_system_icon_opacity(fb2, W, H, 12, 12, 48, CONS[i], light, 255) == 1, "fill icon LRU");
    CHECK(dp_ui_draw_system_icon_opacity(fb2, W, H, 12, 12, 64, CONS[i], dark, 255) == 1, "evict icon LRU");
  }
  fill_bg(fb, n, dark->page);
  CHECK(dp_ui_draw_system_icon_opacity(fb, W, H, 12, 12, 64, "gba", dark, 180) == 1, "redraw gba op=180");
  CHECK(fnv1a64_rgba(fb, n) == gba_180, "system icon matches bit-for-bit across LRU hit/miss");
  fill_bg(fb, n, dark->page);
  CHECK(dp_ui_draw_system_icon_opacity(fb, W, H, 12, 12, 64, "gba", dark, 0) == 1, "opacity 0 returns 1");
  CHECK(count_diff(fb, n, dark->page) == 0u, "opacity 0 writes zero pixels");
  fill_bg(fb, n, dark->page);
  CHECK(dp_ui_draw_system_icon_opacity(fb, W, H, -20, -20, 64, "snes", dark, 255) == 1, "clipped system icon");
  CHECK(count_diff(fb, n, dark->page) > 50u, "clipped system icon draws visible portion");

  /* 5. Font ASCII LUT + pre-clipping + semi-transparent exact div255 blending. */
  fill_bg(fb, n, light->page);
  dp_font_draw(fb, W, H, -6, -4, DP_FONT_14, 0x8038170Au, "Clipped ASCII 0123 + UTF-8 →");
  dp_font_draw(fb, W, H, W - 18, H - 10, DP_FONT_14, 0xFF38170Au, "Edge Clip");
  CHECK(count_diff(fb, n, light->page) > 30u, "clipped semi-transparent and edge text renders safely");

  /* 6. Multi-block DEFLATE (Fixed Huffman block followed immediately by Stored block) + CRC-32 LUT. */
  {
    /* 1x4 grayscale scanline: filter=0, pixels = { 10, 20, 30, 40 }.
     * Block 1 (BFINAL=0, BTYPE=01 Fixed Huffman): literals 0x00, 0x0A + EOB (256, 7-bit 0000000).
     *   Fixed codes (MSB-first): 0x00 -> 00110000 (8b), 0x0A -> 00111010 (8b), 256 -> 0000000 (7b).
     *   LSB-first bit stream:
     *   hdr (3b): 0, 1, 0  -> bits 0..2 = 0b010
     *   0x00 rev(00110000,8) = 00001100 -> bits 3..10
     *   0x0A rev(00111010,8) = 01011100 -> bits 11..18
     *   EOB  rev(0000000,7)  = 0000000  -> bits 19..25
     * Block 2 (BFINAL=1, BTYPE=00 Stored):
     *   hdr (3b): 1, 0, 0  -> bits 26..28 (total 29 bits; 3 pad bits 29..31 -> byte aligned at byte 4!)
     *   LEN=3 (0x0003), NLEN=0xFFFC, bytes: { 20, 30, 40 }.
     */
    const uint8_t raw_expect[5] = { 0u, 10u, 20u, 30u, 40u };
    uint32_t bits = 0u;
    int nb = 0;
    /* BFINAL=0, BTYPE=01 */
    bits |= 2u << nb; nb += 3;
    /* lit 0x00: 00110000 reversed -> 0x0C */
    bits |= 0x0Cu << nb; nb += 8;
    /* lit 0x0A: 00111010 reversed -> 0x5C */
    bits |= 0x5Cu << nb; nb += 8;
    /* EOB 256: 7 zero bits */
    nb += 7;
    /* Block 2 header: BFINAL=1, BTYPE=00 */
    bits |= 1u << nb; nb += 3;
    CHECK(nb == 29, "multi-block bit layout");

    uint8_t zstream[2 + 4 + 4 + 3 + 4];
    zstream[0] = 0x78u;
    zstream[1] = 0x01u;
    zstream[2] = (uint8_t)(bits & 0xFFu);
    zstream[3] = (uint8_t)((bits >> 8) & 0xFFu);
    zstream[4] = (uint8_t)((bits >> 16) & 0xFFu);
    zstream[5] = (uint8_t)((bits >> 24) & 0xFFu);
    /* Stored block LEN=3, NLEN=~3 */
    zstream[6] = 3u; zstream[7] = 0u;
    zstream[8] = 0xFCu; zstream[9] = 0xFFu;
    zstream[10] = 20u; zstream[11] = 30u; zstream[12] = 40u;
    png_put_be32(zstream + 13, png_test_adler32(raw_expect, sizeof raw_expect));

    static const uint8_t SIG[8] = { 137u, 80u, 78u, 71u, 13u, 10u, 26u, 10u };
    uint8_t png[256];
    size_t pos = 0u;
    memcpy(png + pos, SIG, 8u); pos += 8u;
    uint8_t ihdr[13] = { 0, 0, 0, 4, 0, 0, 0, 1, 8, 0, 0, 0, 0 };
    pos += png_append_chunk(png + pos, "IHDR", ihdr, 13u);
    pos += png_append_chunk(png + pos, "IDAT", zstream, (uint32_t)sizeof zstream);
    pos += png_append_chunk(png + pos, "IEND", NULL, 0u);

    dp_media_frame pf;
    char perr[128];
    memset(&pf, 0, sizeof pf);
    CHECK(dp_media_decode_png(png, pos, &pf, perr, sizeof perr), perr);
    CHECK(pf.width == 4 && pf.height == 1, "multi-block PNG dims");
    CHECK((pf.pixels[0] & 0xFFu) == 10u && (pf.pixels[1] & 0xFFu) == 20u &&
          (pf.pixels[2] & 0xFFu) == 30u && (pf.pixels[3] & 0xFFu) == 40u,
          "fixed-Huffman followed by stored block decodes exact bytes");
    dp_media_frame_free(&pf);

    if (media_dir && media_dir[0]) {
      char spath[2048];
      snprintf(spath, sizeof spath, "%s/sonic-advance-dreamport-share.png", media_dir);
      memset(&pf, 0, sizeof pf);
      CHECK(dp_media_load_png_file(spath, &pf, perr, sizeof perr), perr);
      CHECK(pf.width == 1200 && pf.height == 630, "real dynamic-Huffman share PNG decodes cleanly");
      dp_media_frame_free(&pf);
    }
  }

  free(fb);
  free(fb2);
}

int main(int argc, char **argv) {
  const char *media_dir = argc > 1 ? argv[1] : NULL;
  test_font_styles_and_layout();
  test_font_widths_to_a_part_of_a_pixel();
  test_theme_and_ui_primitives();
  test_webp_rejections_and_preview(media_dir);
  test_corner_and_switch_motion();
  test_wave1a_primitives_and_fixes();
  test_render_media_optimizations(media_dir);
  printf("ui primitives tests passed\n");
  return 0;
}

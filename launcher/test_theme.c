/*
 * Standalone unit and UI tests for launcher/theme.c and Light/Dark rendering
 * across catalog_ui, setup_ui, and controls_ui. Zero SDL3 headers; MIT licensed.
 *
 * SPDX-License-Identifier: MIT
 */

#include "catalog.h"
#include "catalog_ui.h"
#include "controls.h"
#include "controls_ui.h"
#include "copies.h"
#include "setup_ui.h"
#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void fail_msg(const char *msg) {
  fprintf(stderr, "FAIL: %s\n", msg);
  exit(1);
}

#define CHECK(cond, msg) do { if (!(cond)) fail_msg(msg); } while (0)

static uint32_t expected_rgba(uint8_t r, uint8_t g, uint8_t b) {
  return 0xFF000000u | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
}

static double channel_lum(uint8_t c) {
  double s = (double)c / 255.0;
  return (s <= 0.04045) ? (s / 12.92) : pow((s + 0.055) / 1.055, 2.4);
}

static double contrast_ratio(uint32_t fg, uint32_t bg) {
  uint8_t r1 = 0, g1 = 0, b1 = 0, r2 = 0, g2 = 0, b2 = 0;
  dp_theme_rgba_to_rgb(fg, &r1, &g1, &b1);
  dp_theme_rgba_to_rgb(bg, &r2, &g2, &b2);
  double l1 = 0.2126 * channel_lum(r1) + 0.7152 * channel_lum(g1) + 0.0722 * channel_lum(b1);
  double l2 = 0.2126 * channel_lum(r2) + 0.7152 * channel_lum(g2) + 0.0722 * channel_lum(b2);
  double hi = l1 > l2 ? l1 : l2;
  double lo = l1 > l2 ? l2 : l1;
  return (hi + 0.05) / (lo + 0.05);
}

static void test_parsing_and_resolution(void) {
  int ok = 0;
  CHECK(dp_theme_pref_parse("system", &ok) == DP_THEME_SYSTEM && ok == 1, "parse system");
  CHECK(dp_theme_pref_parse("LIGHT", &ok) == DP_THEME_LIGHT && ok == 1, "parse LIGHT");
  CHECK(dp_theme_pref_parse("Dark", &ok) == DP_THEME_DARK && ok == 1, "parse Dark");
  CHECK(dp_theme_pref_parse("sepia", &ok) == DP_THEME_SYSTEM && ok == 0, "reject unknown pref");
  CHECK(dp_theme_pref_parse(NULL, &ok) == DP_THEME_SYSTEM && ok == 0, "reject NULL pref");

  CHECK(strcmp(dp_theme_pref_id(DP_THEME_SYSTEM), "system") == 0, "id system");
  CHECK(strcmp(dp_theme_pref_id(DP_THEME_LIGHT), "light") == 0, "id light");
  CHECK(strcmp(dp_theme_pref_id(DP_THEME_DARK), "dark") == 0, "id dark");

  CHECK(strcmp(dp_theme_pref_label(DP_THEME_SYSTEM), "System") == 0, "label System");
  CHECK(strcmp(dp_theme_pref_label(DP_THEME_LIGHT), "Light") == 0, "label Light");
  CHECK(strcmp(dp_theme_pref_label(DP_THEME_DARK), "Dark") == 0, "label Dark");

  CHECK(dp_theme_pref_next(DP_THEME_SYSTEM) == DP_THEME_LIGHT, "cycle System -> Light");
  CHECK(dp_theme_pref_next(DP_THEME_LIGHT) == DP_THEME_DARK, "cycle Light -> Dark");
  CHECK(dp_theme_pref_next(DP_THEME_DARK) == DP_THEME_SYSTEM, "cycle Dark -> System");

  CHECK(dp_system_theme_parse("light", &ok) == DP_SYSTEM_THEME_LIGHT && ok == 1, "parse sys light");
  CHECK(dp_system_theme_parse("DARK", &ok) == DP_SYSTEM_THEME_DARK && ok == 1, "parse sys dark");
  CHECK(dp_system_theme_parse("unknown", &ok) == DP_SYSTEM_THEME_UNKNOWN && ok == 1, "parse sys unknown");
  CHECK(dp_system_theme_parse("nope", &ok) == DP_SYSTEM_THEME_UNKNOWN && ok == 0, "reject unknown sys");

  CHECK(dp_theme_resolve(DP_THEME_SYSTEM, DP_SYSTEM_THEME_DARK) == DP_THEME_MODE_DARK, "System+Dark -> Dark");
  CHECK(dp_theme_resolve(DP_THEME_SYSTEM, DP_SYSTEM_THEME_LIGHT) == DP_THEME_MODE_LIGHT, "System+Light -> Light");
  CHECK(dp_theme_resolve(DP_THEME_SYSTEM, DP_SYSTEM_THEME_UNKNOWN) == DP_THEME_MODE_LIGHT, "System+Unknown -> Light");
  CHECK(dp_theme_resolve(DP_THEME_LIGHT, DP_SYSTEM_THEME_DARK) == DP_THEME_MODE_LIGHT, "Light overrides Dark OS");
  CHECK(dp_theme_resolve(DP_THEME_DARK, DP_SYSTEM_THEME_LIGHT) == DP_THEME_MODE_DARK, "Dark overrides Light OS");
}

static void check_palette_contrast(const dp_theme_palette *p, const char *label) {
  (void)label;
  CHECK(contrast_ratio(p->ink, p->page) >= 4.5, "ink on page >= 4.5");
  CHECK(contrast_ratio(p->ink, p->card) >= 4.5, "ink on card >= 4.5");
  CHECK(contrast_ratio(p->ink, p->card_dim) >= 4.5, "ink on card_dim >= 4.5");
  CHECK(contrast_ratio(p->dim, p->page) >= 4.5, "dim on page >= 4.5");
  CHECK(contrast_ratio(p->dim, p->card_dim) >= 4.5, "dim on card_dim >= 4.5");
  CHECK(contrast_ratio(p->on_chip, p->chip) >= 4.5, "on_chip on chip >= 4.5");
  CHECK(contrast_ratio(p->on_act, p->act) >= 4.5, "on_act on act >= 4.5");
  CHECK(contrast_ratio(p->ok, p->card) >= 4.5, "ok on card >= 4.5");
  CHECK(contrast_ratio(p->warn, p->card_dim) >= 4.5, "warn on card_dim >= 4.5");
  CHECK(contrast_ratio(p->err, p->page) >= 4.5, "err on page >= 4.5");
  CHECK(contrast_ratio(p->listen_fg, p->listen_bg) >= 4.5, "listen_fg on listen_bg >= 4.5");
}

static void test_palettes_match_global_css(void) {
  const dp_theme_palette *light = dp_theme_palette_for(DP_THEME_MODE_LIGHT);
  const dp_theme_palette *dark = dp_theme_palette_for(DP_THEME_MODE_DARK);

  CHECK(light->page == expected_rgba(255, 255, 255), "light page #ffffff");
  CHECK(light->hover == expected_rgba(238, 247, 255), "light hover #eef7ff");
  CHECK(light->line == expected_rgba(205, 227, 248), "light line #cde3f8");
  CHECK(light->blue == expected_rgba(26, 79, 176), "light blue #1a4fb0");
  CHECK(light->ink == expected_rgba(10, 23, 56), "light ink #0a1738");
  CHECK(light->dim == expected_rgba(88, 97, 120), "light dim premultiplied #586178");
  CHECK(light->act == expected_rgba(26, 79, 176), "light act #1a4fb0");
  CHECK(light->on_act == expected_rgba(255, 255, 255), "light on-act #ffffff");
  CHECK(light->focus == light->blue, "light focus matches blue");

  CHECK(dark->page == expected_rgba(5, 10, 36), "dark page #050a24");
  CHECK(dark->paper == expected_rgba(11, 18, 64), "dark paper #0b1240");
  CHECK(dark->hover == expected_rgba(18, 27, 79), "dark hover #121b4f");
  CHECK(dark->line == expected_rgba(38, 58, 102), "dark line #263a66");
  CHECK(dark->blue == expected_rgba(122, 167, 255), "dark blue #7aa7ff");
  CHECK(dark->ink == expected_rgba(238, 244, 255), "dark ink #eef4ff");
  CHECK(dark->dim == expected_rgba(169, 184, 230), "dark dim #a9b8e6");
  CHECK(dark->chip == expected_rgba(31, 45, 99), "dark chip #1f2d63");
  CHECK(dark->act == expected_rgba(191, 230, 255), "dark act #bfe6ff");
  CHECK(dark->on_act == expected_rgba(10, 23, 56), "dark on-act #0a1738");
  CHECK(dark->focus == dark->blue, "dark focus matches blue");

  uint8_t r = 0, g = 0, b = 0;
  dp_theme_rgba_to_rgb(dark->page, &r, &g, &b);
  CHECK(r == 5u && g == 10u && b == 36u, "rgba_to_rgb dark page");

  check_palette_contrast(light, "light");
  check_palette_contrast(dark, "dark");

  /* Verify Light OFF-switch knob (pal->faint blended over pal->line) clears WCAG 3.0:1 UI contrast. */
  {
    uint32_t fa = (light->faint >> 24) & 0xFFu;
    uint32_t inv = 255u - fa;
    uint8_t fr = 0, fg = 0, fb_c = 0, lr = 0, lg = 0, lb = 0;
    dp_theme_rgba_to_rgb(light->faint, &fr, &fg, &fb_c);
    dp_theme_rgba_to_rgb(light->line, &lr, &lg, &lb);
    uint32_t knob_on_line = expected_rgba(
      (uint8_t)((fr * fa + lr * inv + 127u) / 255u),
      (uint8_t)((fg * fa + lg * inv + 127u) / 255u),
      (uint8_t)((fb_c * fa + lb * inv + 127u) / 255u)
    );
    CHECK(contrast_ratio(knob_on_line, light->line) >= 3.0, "light off-switch knob on line >= 3.0");
  }

  /* High-contrast palettes and global contrast mode toggle. */
  CHECK(dp_theme_get_contrast() == DP_CONTRAST_NORMAL, "default contrast is normal");
  const dp_theme_palette *light_hc = dp_theme_palette_ex(DP_THEME_MODE_LIGHT, DP_CONTRAST_MORE);
  const dp_theme_palette *dark_hc = dp_theme_palette_ex(DP_THEME_MODE_DARK, DP_CONTRAST_MORE);
  CHECK(light_hc != light && dark_hc != dark, "HC palettes are distinct");
  CHECK(light_hc->focus == light_hc->blue, "light HC focus matches blue");
  CHECK(dark_hc->focus == dark_hc->blue, "dark HC focus matches blue");
  CHECK(contrast_ratio(light_hc->focus, light_hc->page) > contrast_ratio(light->focus, light->page),
        "light HC focus is stronger than normal");
  CHECK(contrast_ratio(dark_hc->focus, dark_hc->page) > contrast_ratio(dark->focus, dark->page),
        "dark HC focus is stronger than normal");
  CHECK(contrast_ratio(light_hc->dim, light_hc->page) > contrast_ratio(light->dim, light->page),
        "light HC dim is stronger than normal");
  CHECK(contrast_ratio(dark_hc->dim, dark_hc->page) > contrast_ratio(dark->dim, dark->page),
        "dark HC dim is stronger than normal");
  check_palette_contrast(light_hc, "light_hc");
  check_palette_contrast(dark_hc, "dark_hc");

  dp_theme_set_contrast(DP_CONTRAST_MORE);
  CHECK(dp_theme_get_contrast() == DP_CONTRAST_MORE, "contrast setter enables HC");
  CHECK(dp_theme_palette_for(DP_THEME_MODE_LIGHT) == light_hc, "palette_for honors HC light");
  CHECK(dp_theme_palette_for(DP_THEME_MODE_DARK) == dark_hc, "palette_for honors HC dark");
  dp_theme_set_contrast(DP_CONTRAST_NORMAL);
  CHECK(dp_theme_get_contrast() == DP_CONTRAST_NORMAL, "contrast setter restores normal");
  CHECK(dp_theme_palette_for(DP_THEME_MODE_LIGHT) == light, "palette_for restores normal light");
}

static void test_ui_screens_render_and_toggle(void) {
  const dp_theme_palette *light = dp_theme_palette_for(DP_THEME_MODE_LIGHT);
  const dp_theme_palette *dark = dp_theme_palette_for(DP_THEME_MODE_DARK);

  /* 1. Catalog UI */
  dp_catalog *cat = (dp_catalog *)malloc(sizeof *cat);
  CHECK(cat != NULL, "alloc catalog");
  dp_catalog_init(cat);
  dp_catalog_ui *cat_ui = (dp_catalog_ui *)malloc(sizeof *cat_ui);
  CHECK(cat_ui != NULL, "alloc catalog_ui");
  dp_catalog_ui_init(cat_ui, cat);

  dp_frame f_light, f_dark;
  uint8_t r = 0u, g = 0u, b = 0u;
  dp_catalog_ui_set_theme(cat_ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_catalog_ui_render(cat_ui, cat, &f_light);
  dp_theme_rgba_to_rgb(f_light.pixels[0], &r, &g, &b);
  CHECK(r >= 220u && g >= 235u && b == 255u, "catalog light radial glow background");
  uint32_t first_sum = f_light.pixels[595 + 23 * DP_CATALOG_WIDTH];

  dp_catalog_ui_set_theme(cat_ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_catalog_ui_render(cat_ui, cat, &f_dark);
  dp_theme_rgba_to_rgb(f_dark.pixels[0], &r, &g, &b);
  CHECK(r < 35u && g < 65u && b < 140u, "catalog dark radial glow background");
  CHECK(f_dark.pixels[(DP_CATALOG_HEIGHT - 1) * DP_CATALOG_WIDTH] == dark->page, "catalog dark corner fades to page");
  CHECK(f_dark.pixels[595 + 23 * DP_CATALOG_WIDTH] != first_sum, "catalog top-right sound pill recolored");

  int gidx = -1;
  CHECK(dp_catalog_ui_step_input(cat_ui, cat, NULL, DP_UI_THEME, -1, -1, 0, &gidx) == DP_CATALOG_ACT_THEME,
        "catalog DP_UI_THEME returns theme action");
  CHECK(dp_catalog_ui_step_input(cat_ui, cat, NULL, 0u, 595, 23, 1, &gidx) == DP_CATALOG_ACT_TOGGLE_SOUND,
        "catalog click on top-right sound button toggles menu sounds");
  CHECK(dp_catalog_ui_step_input(cat_ui, cat, NULL, 0u, 44, 376, 1, &gidx) == DP_CATALOG_ACT_SETTINGS,
        "catalog click on bottom-left settings button opens settings");
  dp_catalog_ui_free(cat_ui);
  free(cat_ui);
  dp_catalog_free(cat);
  free(cat);

  /* 2. Setup UI */
  static const dp_copy_version VER[] = {
    { "v1", "0123456789abcdef0123456789abcdef01234567", "Rev 1", "R1", 64 }
  };
  static const dp_copy_slot SLOTS[] = {
    { "main", "Main ROM", DP_COPY_CARTRIDGE, 1, ".gba", 1024, VER, 1 }
  };
  static const dp_module_info INFO = {
    "theme-game", "Theme Game", "gba", "Game Boy Advance", "direct",
    64, 48, 1, 60, 44100.0, 0, 0, NULL, 0, SLOTS, 1, NULL, 0, NULL, 0
  };
  dp_copies_state *copies = (dp_copies_state *)malloc(sizeof *copies);
  CHECK(copies != NULL, "alloc copies");
  dp_copies_init(copies, &INFO, NULL);

  dp_setup_ui *setup_ui = (dp_setup_ui *)malloc(sizeof *setup_ui);
  CHECK(setup_ui != NULL, "alloc setup_ui");
  dp_setup_ui_init(setup_ui, copies);
  dp_setup_ui_set_theme(setup_ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_setup_ui_render(setup_ui, copies, 0, &f_light);
  CHECK(f_light.pixels[f_light.width * f_light.height - 1] == light->page, "setup light background");

  dp_setup_ui_set_theme(setup_ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_setup_ui_render(setup_ui, copies, 0, &f_dark);
  CHECK(f_dark.pixels[f_dark.width * f_dark.height - 1] == dark->page, "setup dark background");

  int pick = -1;
  CHECK(dp_setup_ui_step_input(setup_ui, copies, DP_UI_THEME, -1, -1, 0, &pick) == DP_SETUP_ACT_THEME,
        "setup DP_UI_THEME returns theme action");
  CHECK(dp_setup_ui_step_input(setup_ui, copies, 0u, 595, 28, 1, &pick) == DP_SETUP_ACT_SOUND,
        "setup click on top-right sound button triggers sound action");
  free(setup_ui);
  free(copies);

  /* 3. Controls UI */
  dp_console_controls *cc = (dp_console_controls *)malloc(sizeof *cc);
  CHECK(cc != NULL, "alloc controls");
  dp_controls_resolve(NULL, "gba", NULL, NULL, 0u, cc);
  dp_controls_ui *ctrl_ui = (dp_controls_ui *)malloc(sizeof *ctrl_ui);
  CHECK(ctrl_ui != NULL, "alloc controls_ui");
  dp_controls_ui_init(ctrl_ui, cc);

  dp_controls_ui_set_theme(ctrl_ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_controls_ui_render(ctrl_ui, cc, &f_light);
  CHECK(f_light.pixels[f_light.width * f_light.height - 1] == light->page, "controls light background");

  dp_controls_ui_set_theme(ctrl_ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_controls_ui_render(ctrl_ui, cc, &f_dark);
  CHECK(f_dark.pixels[f_dark.width * f_dark.height - 1] == dark->page, "controls dark background");

  CHECK(dp_controls_ui_step_input(ctrl_ui, NULL, cc, NULL, DP_UI_THEME, DP_KEY_M, DP_PAD_NONE, -1, -1, 0) ==
        DP_CONTROLS_ACT_THEME, "controls DP_UI_THEME returns theme action when idle");

  /* While listening, pressing M binds DP_KEY_M rather than switching theme */
  dp_controls_ui_step_input(ctrl_ui, NULL, cc, NULL, DP_UI_ACTIVATE, DP_KEY_ENTER, DP_PAD_NONE, -1, -1, 0);
  CHECK(ctrl_ui->listening == 1, "controls entered listening");
  int listen_act = dp_controls_ui_step_input(ctrl_ui, NULL, cc, NULL, DP_UI_THEME, DP_KEY_M, DP_PAD_NONE, -1, -1, 0);
  CHECK(listen_act == DP_CONTROLS_ACT_NONE && ctrl_ui->listening == 0 && cc->buttons[0].key == DP_KEY_M,
        "listening captures M without firing theme hotkey");

  free(ctrl_ui);
  free(cc);
}

static void test_menu_scale_area_cap(void) {
  /* Standard 1080p stays 1.0x; 4K/5K/8K keep integer roomy scaling. */
  CHECK(fabsf(dp_menu_scale_for(1280, 760, 1.0f) - 1.0f) < 1e-4f, "760p scale 1.0");
  CHECK(fabsf(dp_menu_scale_for(1920, 1080, 1.0f) - 1.0f) < 1e-4f, "1080p scale 1.0");
  CHECK(fabsf(dp_menu_scale_for(3840, 2160, 1.0f) - 2.0f) < 1e-4f, "4K scale 2.0");
  CHECK(fabsf(dp_menu_scale_for(5120, 2880, 1.0f) - 3.0f) < 1e-4f, "5K scale 3.0");
  CHECK(fabsf(dp_menu_scale_for(7680, 4320, 1.0f) - 4.0f) < 1e-4f, "8K scale 4.0");

  /* 1440p and ultrawide windows scale up to keep software canvas <= 2.5M pixels (~10 MB RGBA). */
  static const struct { int w; int h; float want; } wide[] = {
    { 2560, 1440, 1.25f },
    { 3440, 1440, 1.50f },
    { 3840, 1440, 1.50f },
    { 5120, 1440, 1.75f },
  };
  for (size_t i = 0; i < sizeof wide / sizeof wide[0]; i++) {
    float k = dp_menu_scale_for(wide[i].w, wide[i].h, 1.0f);
    CHECK(fabsf(k - wide[i].want) < 1e-4f, "1440p/ultrawide menu scale capped");
    int mw = dp_menu_side(wide[i].w, k);
    int mh = dp_menu_side(wide[i].h, k);
    CHECK((int64_t)mw * (int64_t)mh <= 2500000LL, "menu canvas pixel area <= 2.5M");
  }
}

int main(void) {
  test_parsing_and_resolution();
  test_palettes_match_global_css();
  test_menu_scale_area_cap();
  test_ui_screens_render_and_toggle();
  printf("theme tests passed\n");
  return 0;
}

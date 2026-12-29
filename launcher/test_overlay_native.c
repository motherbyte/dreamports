/*
 * Native-resolution (1280x760) tests for all redesigned launcher overlay cards
 * and catalog Inspect ViewBar: viewport scaling, Light/Dark backgrounds,
 * mouse hover highlight, wheel scrolling, [Esc <-] ViewBar click, and leak-free cleanup.
 *
 * SPDX-License-Identifier: MIT
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "about_ui.h"
#include "achievements_ui.h"
#include "catalog_ui.h"
#include "controls_ui.h"
#include "downloads_ui.h"
#include "profile_ui.h"
#include "report_ui.h"
#include "settings_ui.h"
#include "setup_ui.h"
#include "viewer_ui.h"

#define CHECK(cond, msg)                                                       \
  do {                                                                         \
    if (!(cond)) {                                                             \
      fprintf(stderr, "FAIL (%s:%d): %s\n", __FILE__, __LINE__, (msg));        \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)

static uint32_t hash_frame(const dp_frame *f) {
  uint32_t h = 2166136261u;
  size_t n = (size_t)f->width * (size_t)f->height;
  for (size_t i = 0; i < n; i++) {
    h ^= f->pixels[i];
    h *= 16777619u;
  }
  return h;
}

static void test_settings_native(const dp_theme_palette *light, const dp_theme_palette *dark) {
  dp_settings_ui *ui = (dp_settings_ui *)calloc(1u, sizeof *ui);
  CHECK(ui != NULL, "alloc settings");
  dp_settings_ui_init(ui);
  dp_settings_ui_set_viewport(ui, 1280, 760);

  dp_settings_view view;
  memset(&view, 0, sizeof view);
  view.volume = 1.0f;
  view.touch_opacity = 60;

  dp_frame f_light, f_dark, f_hov;
  dp_settings_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_settings_ui_render(ui, &view, &f_light);
  CHECK(f_light.width == 1280 && f_light.height == 760, "settings 1280x760");
  CHECK(f_light.pixels[1280 * 760 - 1] == light->page, "settings light corner");
  {
    /*
     * The site's Settings card at 1280 by 760: the column 760 wide, so the box's frame starts at 284, and its first
     * row 30 + 32 + 22 under the top bar's 56. Rows are 10px over and under their switch (32) or choice (36), with a
     * 2px line between them, and the logo's row is 10 + 20 + 14 + 6 + 96 + 6 + 14 + 36 + 16 high.
     */
    const uint32_t *col = f_light.pixels + 700;
    CHECK(col[137u * 1280u] != light->line, "nothing of the box over its frame");
    CHECK(col[138u * 1280u] == light->line && col[139u * 1280u] == light->line, "the box's frame is 2px over it");
    CHECK(col[140u * 1280u] == light->paper && col[191u * 1280u] == light->paper, "a switch's row is 52 high");
    static const int lines[] = { 192, 250, 308, 362, 420, 640 };
    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++) {
      CHECK(col[(size_t)lines[i] * 1280u] == light->line && col[(size_t)(lines[i] + 1) * 1280u] == light->line,
            "a 2px line between the rows");
      CHECK(col[(size_t)(lines[i] + 2) * 1280u] == light->paper, "the next row starts under its line");
    }
    const uint32_t *row = f_light.pixels + 150u * 1280u;
    CHECK(row[283] != light->line && row[284] == light->line && row[285] == light->line && row[286] == light->paper,
          "the box's frame is 2px left of it at 286");
    CHECK(row[993] == light->paper && row[994] == light->line && row[995] == light->line && row[996] != light->line,
          "the box is 708 wide, its frame ending where the column's 712 does");
  }
  uint32_t h0 = hash_frame(&f_light);

  dp_settings_ui_set_theme(ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_settings_ui_render(ui, &view, &f_dark);
  CHECK(f_dark.pixels[1280 * 760 - 1] == dark->page, "settings dark corner");
  CHECK(hash_frame(&f_dark) != h0, "settings light vs dark differ");

  dp_settings_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  /* Appearance's Dark, which isn't picked, takes the hover colour under the pointer */
  CHECK(dp_settings_ui_step_input(ui, 0u, 945, 221, 0) == DP_SETTINGS_ACT_NONE, "settings hover");
  dp_settings_ui_render(ui, &view, &f_hov);
  CHECK(hash_frame(&f_hov) != h0, "settings hover changes pixels");

  CHECK(dp_settings_ui_scroll_wheel(ui, -1) == 1 && ui->scroll_px > 0, "settings wheel down");
  CHECK(dp_settings_ui_scroll_wheel(ui, 1) == 1 && ui->scroll_px == 0, "settings wheel up");

  CHECK(dp_settings_ui_step_input(ui, 0u, 42, 726, 1) == DP_SETTINGS_ACT_BACK, "settings ViewBar Esc back");

  dp_settings_ui_free(ui);
  free(ui);
}

static void test_settings_web_parity(const dp_theme_palette *light) {
  dp_settings_ui *ui = (dp_settings_ui *)calloc(1u, sizeof *ui);
  CHECK(ui != NULL, "alloc settings parity");
  dp_settings_ui_init(ui);
  dp_settings_ui_set_viewport(ui, 1280, 760);

  dp_settings_view view;
  memset(&view, 0, sizeof view);
  view.volume = 1.0f;
  view.touch_opacity = 60;
  view.motion = DP_MOTION_FULL;
  view.transition = DP_TRANSITION_PIXELS;
  view.logo_pose = DP_LOGO_POSE_LEAP;
  view.logo_colour = DP_LOGO_COLOUR_DEEP;

  /* Initial render syncs cached radio state for exact-option hit testing */
  dp_frame f0;
  dp_settings_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_settings_ui_render(ui, &view, &f0);

  /* Appearance radio: System (left), Light (selected -> no-op), Dark (right), dead space -> no-op */
  CHECK(dp_settings_ui_step_input(ui, 0u, 815, 221, 1) == DP_SETTINGS_ACT_THEME_SYSTEM, "click Appearance System");
  CHECK(dp_settings_ui_step_input(ui, 0u, 885, 221, 1) == DP_SETTINGS_ACT_NONE, "click already-selected Light is no-op");
  CHECK(dp_settings_ui_step_input(ui, 0u, 945, 221, 1) == DP_SETTINGS_ACT_THEME_DARK, "click Appearance Dark");
  CHECK(dp_settings_ui_step_input(ui, 0u, 400, 221, 1) == DP_SETTINGS_ACT_NONE, "click Appearance dead space is no-op");

  /* Motion radio: Full (selected -> no-op), Calm (right) */
  CHECK(dp_settings_ui_step_input(ui, 0u, 885, 280, 1) == DP_SETTINGS_ACT_NONE, "click already-selected Full is no-op");
  CHECK(dp_settings_ui_step_input(ui, 0u, 945, 280, 1) == DP_SETTINGS_ACT_MOTION_CALM, "click Motion Calm");

  /* Transition radio: Pixels (selected -> no-op), Power (middle), Dive (right) */
  CHECK(dp_settings_ui_step_input(ui, 0u, 815, 392, 1) == DP_SETTINGS_ACT_NONE, "click already-selected Pixels is no-op");
  CHECK(dp_settings_ui_step_input(ui, 0u, 885, 392, 1) == DP_SETTINGS_ACT_TRANSITION_POWER, "click Transition Power");
  CHECK(dp_settings_ui_step_input(ui, 0u, 945, 392, 1) == DP_SETTINGS_ACT_TRANSITION_DIVE, "click Transition Dive");

  /* Logo pose & colour picks */
  CHECK(dp_settings_ui_step_input(ui, 0u, 410, 602, 1) == DP_SETTINGS_ACT_NONE, "click already-selected Leap is no-op");
  CHECK(dp_settings_ui_step_input(ui, 0u, 500, 602, 1) == DP_SETTINGS_ACT_POSE_JUMP, "click Logo pose Jump");
  CHECK(dp_settings_ui_step_input(ui, 0u, 590, 602, 1) == DP_SETTINGS_ACT_POSE_SLEEP, "click Logo pose Sleep");
  CHECK(dp_settings_ui_step_input(ui, 0u, 690, 602, 1) == DP_SETTINGS_ACT_NONE, "click already-selected Deep is no-op");
  CHECK(dp_settings_ui_step_input(ui, 0u, 775, 602, 1) == DP_SETTINGS_ACT_COLOUR_SOFT, "click Logo colour Soft");
  CHECK(dp_settings_ui_step_input(ui, 0u, 865, 602, 1) == DP_SETTINGS_ACT_COLOUR_LAGOON, "click Logo colour Lagoon");

  /* Keyboard focus vs mouse hover & click */
  ui->focus = 0;
  CHECK(dp_settings_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE, "Down moves to Appearance");
  CHECK(ui->focus == 1 && ui->keyed == 1, "keyboard sets keyed and focus");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_LEFT, -1, -1, 0) == DP_SETTINGS_ACT_THEME_PREV, "Left steps Appearance back");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_THEME, "Right steps Appearance forward");
  CHECK(dp_settings_ui_step_input(ui, 0u, 945, 280, 0) == DP_SETTINGS_ACT_NONE, "hover Motion Calm");
  CHECK(ui->focus == 1, "hover does not steal keyboard focus");
  CHECK(dp_settings_ui_step_input(ui, 0u, 945, 280, 1) == DP_SETTINGS_ACT_MOTION_CALM, "click clears keyed");
  CHECK(ui->keyed == 0, "mouse click clears keyed");

  /* Directional switches (Left = OFF, Right = ON), slider bounds, Home/End, and inline Undo */
  ui->focus = 0; /* Menu sounds is currently OFF */
  CHECK(dp_settings_ui_step_input(ui, DP_UI_LEFT, -1, -1, 0) == DP_SETTINGS_ACT_NONE &&
        dp_settings_ui_last_sound(ui) == DP_UI_SND_EDGE, "Left on OFF switch emits EDGE");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_MENU_SOUNDS_TOGGLE,
        "Right on OFF switch turns ON");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_END, -1, -1, 0) == DP_SETTINGS_ACT_NONE && ui->focus == 15,
        "End focuses Back");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_HOME, -1, -1, 0) == DP_SETTINGS_ACT_NONE && ui->focus == 0,
        "Home focuses Menu sounds");
  dp_settings_ui_set_opened_by_key(ui, 1);
  CHECK(ui->keyed == 1, "set_opened_by_key sets keyed");

  /* Inline Undo link when choices were cleared */
  dp_settings_ui_set_theme(ui, DP_THEME_SYSTEM, DP_THEME_MODE_LIGHT);
  view.menu_sounds = 0;
  view.touch_opacity = 60;
  dp_settings_ui_set_undo_available(ui, 1);
  dp_settings_ui_render(ui, &view, &f0);
  ui->focus = 13;
  CHECK(dp_settings_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_UNDO_FORGET,
        "Undo link fires DP_SETTINGS_ACT_UNDO_FORGET");
  dp_settings_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);

  /* Memory note includes button opacity when != 60 */
  view.touch_opacity = 80;
  dp_settings_ui_render(ui, &view, &f0);
  CHECK(strstr(ui->note_shown, "button opacity") != NULL, "memory note includes button opacity");
  view.touch_opacity = 60;

  /* 4-step 120 ms switch knob slide via shared dp_ui_draw_switch_ex */
  dp_ui_motion_tick(16u, 0);
  dp_settings_ui_render(ui, &view, &f0);
  view.menu_sounds = 1;
  dp_frame f_sw0, f_sw1, f_sw2;
  dp_settings_ui_render(ui, &view, &f_sw0);
  uint32_t h_sw0 = hash_frame(&f_sw0);
  dp_ui_motion_tick(60u, 0);
  dp_settings_ui_tick(ui, 60u);
  dp_settings_ui_render(ui, &view, &f_sw1);
  uint32_t h_sw1 = hash_frame(&f_sw1);
  dp_ui_motion_tick(80u, 0);
  dp_settings_ui_tick(ui, 80u);
  dp_settings_ui_render(ui, &view, &f_sw2);
  uint32_t h_sw2 = hash_frame(&f_sw2);
  CHECK(h_sw0 != h_sw1 && h_sw1 != h_sw2, "switch knob steps smoothly over 120 ms");

  /* 760 ms shape morph (Leap -> Sleep, mid-morph interrupt -> Jump, settles at 760 ms) */
  view.logo_pose = DP_LOGO_POSE_SLEEP;
  dp_frame f_m0, f_m1, f_m2, f_m3;
  dp_settings_ui_render(ui, &view, &f_m0);
  uint32_t h_m0 = hash_frame(&f_m0);
  for (int i = 0; i < 4; i++) dp_settings_ui_tick(ui, 95u); /* 380 ms mid-morph */
  dp_settings_ui_render(ui, &view, &f_m1);
  uint32_t h_m1 = hash_frame(&f_m1);
  CHECK(h_m0 != h_m1 && dp_mark_morph_active(ui->mark_morph), "logo morphs smoothly mid-flight");

  /* Mid-morph interrupt to Jump settles cleanly after 760 ms */
  view.logo_pose = DP_LOGO_POSE_JUMP;
  dp_settings_ui_render(ui, &view, &f_m2);
  for (int i = 0; i < 8; i++) dp_settings_ui_tick(ui, 100u); /* 800 ms >= 760 ms */
  CHECK(!dp_mark_morph_active(ui->mark_morph), "logo morph settles after 760 ms");
  dp_settings_ui_render(ui, &view, &f_m3);
  uint32_t h_m3 = hash_frame(&f_m3);
  CHECK(h_m3 != h_m1 && h_m3 != h_m0, "interrupted logo morph lands on Jump");

  /* 500 ms CSS ease colour flow (Deep -> Lagoon) */
  view.logo_colour = DP_LOGO_COLOUR_LAGOON;
  dp_frame f_col0, f_col1, f_col2;
  dp_settings_ui_render(ui, &view, &f_col0);
  uint32_t h_col0 = hash_frame(&f_col0);
  for (int i = 0; i < 3; i++) dp_settings_ui_tick(ui, 80u); /* 240 ms */
  dp_settings_ui_render(ui, &view, &f_col1);
  uint32_t h_col1 = hash_frame(&f_col1);
  for (int i = 0; i < 4; i++) dp_settings_ui_tick(ui, 80u); /* 560 ms >= 500 ms */
  dp_settings_ui_render(ui, &view, &f_col2);
  uint32_t h_col2 = hash_frame(&f_col2);
  CHECK(h_col0 != h_col1 && h_col1 != h_col2 && !dp_mark_morph_active(ui->mark_morph),
        "logo colour flows smoothly over 500 ms");

  /* Calm motion: 150 ms fade-out -> swap -> 140 ms fade-in */
  view.motion = DP_MOTION_CALM;
  view.logo_pose = DP_LOGO_POSE_LEAP;
  view.logo_colour = DP_LOGO_COLOUR_DEEP;
  dp_frame f_cm0, f_cm1, f_cm2;
  dp_settings_ui_render(ui, &view, &f_cm0);
  dp_settings_ui_tick(ui, 80u); /* mid fade-out */
  dp_settings_ui_render(ui, &view, &f_cm1);
  uint32_t h_cm1 = hash_frame(&f_cm1);
  for (int i = 0; i < 4; i++) dp_settings_ui_tick(ui, 80u); /* past 150+140 ms */
  dp_settings_ui_render(ui, &view, &f_cm2);
  uint32_t h_cm2 = hash_frame(&f_cm2);
  CHECK(h_cm1 != h_cm2 && !dp_mark_morph_active(ui->mark_morph),
        "calm pose change fades out and back in");
  view.motion = DP_MOTION_FULL;

  /* Live memory note differs between System default and remembered choice */
  dp_settings_ui_set_theme(ui, DP_THEME_SYSTEM, DP_THEME_MODE_LIGHT);
  view.menu_sounds = 0;
  ui->scroll_px = 4000;
  dp_frame f_note_def, f_note_rem;
  dp_settings_ui_render(ui, &view, &f_note_def);
  uint32_t h_ndef = hash_frame(&f_note_def);
  dp_settings_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_settings_ui_render(ui, &view, &f_note_rem);
  uint32_t h_nrem = hash_frame(&f_note_rem);
  CHECK(h_ndef != h_nrem, "memory note updates live when choices differ from default");

  /* Open / close view transition against a menu underlay (Full and Calm) */
  ui->scroll_px = 0;
  for (int i = 0; i < 9; i++) dp_settings_ui_tick(ui, 100u); /* settle any switch/colour animation */
  dp_frame f_settled;
  dp_settings_ui_render(ui, &view, &f_settled);
  uint32_t h_settled = hash_frame(&f_settled);

  uint32_t *underlay = (uint32_t *)malloc((size_t)(1280 * 760) * sizeof(uint32_t));
  CHECK(underlay != NULL, "alloc underlay");
  for (int i = 0; i < 1280 * 760; i++) underlay[i] = 0xFF102030u;

  dp_settings_ui_begin_open(ui, underlay, 1280, 760, DP_MOTION_FULL);
  CHECK(ui->view_phase == 1 && !dp_settings_ui_close_done(ui), "open phase active");
  dp_frame f_o0, f_o1, f_o2;
  dp_settings_ui_render(ui, &view, &f_o0);
  uint32_t h_o0 = hash_frame(&f_o0);
  CHECK(f_o0.pixels[1280 * 760 - 1] == 0xFF102030u, "t=0 open starts on underlay");
  for (int i = 0; i < 3; i++) dp_settings_ui_tick(ui, 60u);
  dp_settings_ui_render(ui, &view, &f_o1);
  uint32_t h_o1 = hash_frame(&f_o1);
  CHECK(h_o1 != h_o0 && h_o1 != h_settled, "mid-open frame blends underlay and rising parts");
  for (int i = 0; i < 10; i++) dp_settings_ui_tick(ui, 60u);
  CHECK(ui->view_phase == 0, "open settles after 660 ms");
  dp_settings_ui_render(ui, &view, &f_o2);
  CHECK(hash_frame(&f_o2) == h_settled && f_o2.pixels[1280 * 760 - 1] == light->page, "settled open matches direct render");

  dp_settings_ui_begin_close(ui, DP_MOTION_FULL);
  CHECK(ui->view_phase == 2 && !dp_settings_ui_close_done(ui), "close phase active");
  dp_frame f_c1;
  dp_settings_ui_tick(ui, 60u);
  dp_settings_ui_tick(ui, 60u);
  dp_settings_ui_render(ui, &view, &f_c1);
  CHECK(hash_frame(&f_c1) != h_settled, "mid-close frame animates out");
  for (int i = 0; i < 6; i++) dp_settings_ui_tick(ui, 60u);
  CHECK(dp_settings_ui_close_done(ui) == 1, "close finishes after 410 ms");

  /* Mid-open interrupt into Calm close */
  dp_settings_ui_begin_open(ui, underlay, 1280, 760, DP_MOTION_CALM);
  dp_settings_ui_tick(ui, 80u);
  dp_settings_ui_begin_close(ui, DP_MOTION_CALM);
  CHECK(ui->view_phase == 2 && !dp_settings_ui_close_done(ui), "calm close starts cleanly");
  dp_settings_ui_tick(ui, 60u);
  dp_settings_ui_tick(ui, 70u);
  CHECK(dp_settings_ui_close_done(ui) == 1, "calm close finishes after 120 ms");

  free(underlay);
  dp_settings_ui_free(ui);
  free(ui);
}

static void test_setup_native(const dp_theme_palette *light, const dp_theme_palette *dark) {
  static const dp_copy_version VER[] = {
    { "v1", "0123456789abcdef0123456789abcdef01234567", "Rev 1", "R1", 64 }
  };
  static const dp_copy_slot SLOTS[] = {
    { "main", "Main GBA Game", DP_COPY_CARTRIDGE, 1, ".gba", 1024, VER, 1 }
  };
  static const dp_module_info INFO = {
    "setup-test", "Setup Native", "gba", "Game Boy Advance", "direct",
    240, 160, 1, 60, 44100.0, 0, 0, NULL, 0, SLOTS, 1, NULL, 0, NULL, 0
  };
  dp_copies_state *copies = (dp_copies_state *)calloc(1u, sizeof *copies);
  CHECK(copies != NULL, "alloc copies");
  dp_copies_init(copies, &INFO, NULL);

  dp_setup_ui *ui = (dp_setup_ui *)calloc(1u, sizeof *ui);
  CHECK(ui != NULL, "alloc setup");
  dp_setup_ui_init(ui, copies);
  dp_setup_ui_set_viewport(ui, 1280, 760);

  dp_frame f_light, f_dark, f_hov;
  dp_setup_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_setup_ui_render(ui, copies, 0, &f_light);
  CHECK(f_light.width == 1280 && f_light.height == 760, "setup 1280x760");
  CHECK(f_light.pixels[1280 * 760 - 1] == light->page, "setup light corner");
  uint32_t h0 = hash_frame(&f_light);

  dp_setup_ui_set_theme(ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_setup_ui_render(ui, copies, 0, &f_dark);
  CHECK(f_dark.pixels[1280 * 760 - 1] == dark->page, "setup dark corner");
  CHECK(hash_frame(&f_dark) != h0, "setup light vs dark differ");

  int pick = -1;
  dp_setup_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  int hx = ui->item_count > 0 ? (ui->items[0].x + 10) : 640;
  int hy = ui->item_count > 0 ? (ui->items[0].y + 10) : 270;
  dp_setup_ui_step_input(ui, copies, 0u, hx, hy, 0, &pick);
  dp_setup_ui_render(ui, copies, 0, &f_hov);
  CHECK(hash_frame(&f_hov) != h0, "setup hover changes pixels");

  CHECK(dp_setup_ui_step_input(ui, copies, 0u, 1235, 28, 1, &pick) == DP_SETUP_ACT_SOUND, "setup top-right sound click");
  CHECK(dp_setup_ui_step_input(ui, copies, DP_UI_SOUND, -1, -1, 0, &pick) == DP_SETUP_ACT_SOUND, "setup DP_UI_SOUND");
  CHECK(dp_setup_ui_step_input(ui, copies, 0u, 42, 726, 1, &pick) == DP_SETUP_ACT_QUIT, "setup ViewBar Esc quit");

  dp_setup_ui_free(ui);
  free(ui);
  free(copies);
}

static void test_controls_native(const dp_theme_palette *light, const dp_theme_palette *dark) {
  dp_console_controls cc;
  dp_controls_resolve(NULL, "ps2", NULL, NULL, 0u, &cc);

  dp_controls_ui *ui = (dp_controls_ui *)calloc(1u, sizeof *ui);
  CHECK(ui != NULL, "alloc controls");
  dp_controls_ui_init(ui, &cc);
  dp_controls_ui_set_viewport(ui, 1280, 760);

  dp_frame f_light, f_dark, f_hov;
  dp_controls_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_controls_ui_render(ui, &cc, &f_light);
  CHECK(f_light.width == 1280 && f_light.height == 760, "controls 1280x760");
  CHECK(f_light.pixels[1280 * 760 - 1] == light->page, "controls light corner");
  uint32_t h0 = hash_frame(&f_light);

  dp_controls_ui_set_theme(ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_controls_ui_render(ui, &cc, &f_dark);
  CHECK(f_dark.pixels[1280 * 760 - 1] == dark->page, "controls dark corner");
  CHECK(hash_frame(&f_dark) != h0, "controls light vs dark differ");

  dp_controls_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_controls_ui_step_input(ui, NULL, &cc, NULL, 0u, DP_KEY_NONE, DP_PAD_NONE, 640, 210, 0);
  dp_controls_ui_render(ui, &cc, &f_hov);
  CHECK(hash_frame(&f_hov) != h0, "controls hover changes pixels");

  if (cc.button_count > 12u) {
    CHECK(dp_controls_ui_scroll_wheel(ui, &cc, -1) == 1 && ui->scroll_top > 0, "controls wheel down");
    CHECK(dp_controls_ui_scroll_wheel(ui, &cc, 1) == 1 && ui->scroll_top == 0, "controls wheel up");
  }

  CHECK(dp_controls_ui_step_input(ui, NULL, &cc, NULL, 0u, DP_KEY_NONE, DP_PAD_NONE, 1235, 28, 1) == DP_CONTROLS_ACT_SOUND,
        "controls top-right sound click");
  CHECK(dp_controls_ui_step_input(ui, NULL, &cc, NULL, DP_UI_SOUND, DP_KEY_NONE, DP_PAD_NONE, -1, -1, 0) == DP_CONTROLS_ACT_SOUND,
        "controls DP_UI_SOUND");
  CHECK(dp_controls_ui_step_input(ui, NULL, &cc, NULL, 0u, DP_KEY_NONE, DP_PAD_NONE, 42, 726, 1) == DP_CONTROLS_ACT_BACK,
        "controls ViewBar Esc back");

  dp_controls_ui_free(ui);
  free(ui);
}

static void test_achievements_native(const dp_theme_palette *light, const dp_theme_palette *dark) {
  dp_catalog_game *cg = (dp_catalog_game *)calloc(1u, sizeof *cg);
  CHECK(cg != NULL, "alloc catalog game");
  snprintf(cg->game_id, sizeof cg->game_id, "ach-test");
  snprintf(cg->title, sizeof cg->title, "Trophy Native Test");
  cg->achievement_count = 16u;
  cg->achievements = (dp_catalog_achievement *)calloc(16u, sizeof(dp_catalog_achievement));
  CHECK(cg->achievements != NULL, "alloc achs");
  for (uint32_t i = 0u; i < 16u; i++) {
    snprintf(cg->achievements[i].id, sizeof cg->achievements[i].id, "a%u", (unsigned)i);
    snprintf(cg->achievements[i].title, sizeof cg->achievements[i].title, "Trophy %u", (unsigned)i);
    snprintf(cg->achievements[i].description, sizeof cg->achievements[i].description, "Desc %u", (unsigned)i);
    cg->achievements[i].earned = (i < 4u) ? 1 : 0;
  }

  dp_achievements_ui *ui = (dp_achievements_ui *)calloc(1u, sizeof *ui);
  CHECK(ui != NULL, "alloc ach ui");
  dp_achievements_ui_init(ui);
  dp_achievements_ui_set_viewport(ui, 1280, 760);

  dp_frame f_light, f_dark, f_hov;
  dp_achievements_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_achievements_ui_render(ui, cg, NULL, &f_light);
  CHECK(f_light.width == 1280 && f_light.height == 760, "ach 1280x760");
  CHECK(f_light.pixels[1280 * 760 - 1] == light->page, "ach light corner");
  uint32_t h0 = hash_frame(&f_light);

  dp_achievements_ui_set_theme(ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_achievements_ui_render(ui, cg, NULL, &f_dark);
  CHECK(f_dark.pixels[1280 * 760 - 1] == dark->page, "ach dark corner");
  CHECK(hash_frame(&f_dark) != h0, "ach light vs dark differ");

  dp_achievements_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_achievements_ui_step_input(ui, cg, 0u, 640, 300, 0);
  dp_achievements_ui_render(ui, cg, NULL, &f_hov);
  CHECK(hash_frame(&f_hov) != h0, "ach hover changes pixels");

  CHECK(dp_achievements_ui_scroll_wheel(ui, cg, -1) == 1 && ui->scroll > 0, "ach wheel down");
  CHECK(dp_achievements_ui_scroll_wheel(ui, cg, 1) == 1 && ui->scroll == 0, "ach wheel up");

  CHECK(dp_achievements_ui_step_input(ui, cg, 0u, 1235, 28, 1) == DP_ACHIEVEMENTS_ACT_SOUND,
        "ach top-right sound click");
  CHECK(dp_achievements_ui_step_input(ui, cg, DP_UI_SOUND, -1, -1, 0) == DP_ACHIEVEMENTS_ACT_SOUND,
        "ach DP_UI_SOUND");
  CHECK(dp_achievements_ui_step_input(ui, cg, 0u, 42, 726, 1) == DP_ACHIEVEMENTS_ACT_BACK,
        "ach ViewBar Esc back");

  /* Verify 12x10 kit trophy colors (earned gold #ffc510 and locked gray #8b93a6) on screen and toast. */
  {
    int saw_gold = 0, saw_gray = 0;
    for (size_t i = 0; i < 1280u * 760u; i++) {
      if (f_light.pixels[i] == 0xFF10C5FFu) saw_gold = 1;
      if (f_light.pixels[i] == 0xFFA6938Bu) saw_gray = 1;
    }
    CHECK(saw_gold && saw_gray, "Trophies screen draws earned gold and locked gray kit trophies");

    size_t tn = (size_t)(DP_ACHIEVEMENT_TOAST_WIDTH * DP_ACHIEVEMENT_TOAST_HEIGHT);
    uint32_t *toast_px = (uint32_t *)calloc(tn, sizeof(uint32_t));
    CHECK(toast_px != NULL, "alloc toast buffer");
    dp_frame tf;
    dp_achievements_render_toast("First Trophy", DP_THEME_MODE_LIGHT, toast_px,
                                 DP_ACHIEVEMENT_TOAST_WIDTH, DP_ACHIEVEMENT_TOAST_HEIGHT, &tf);
    int toast_gold = 0;
    for (size_t i = 0; i < tn; i++) {
      if (toast_px[i] == 0xFF10C5FFu) toast_gold = 1;
    }
    free(toast_px);
    CHECK(toast_gold, "unlock toast draws 12x10 kit trophy");
  }

  dp_frame f_pad;
  dp_achievements_ui_set_input_mode(ui, DP_UI_INPUT_PAD);
  dp_achievements_ui_render(ui, cg, NULL, &f_pad);
  CHECK(hash_frame(&f_pad) != h0, "Trophies Back corner switches to controller hint in pad mode");
  CHECK(dp_achievements_ui_step_input(ui, cg, 0u, 42, 726, 1) == DP_ACHIEVEMENTS_ACT_BACK,
        "ach ViewBar pad B back");

  dp_achievements_ui_free(ui);
  free(ui);
  free(cg->achievements);
  free(cg);
}

static void test_downloads_native(const dp_theme_palette *light, const dp_theme_palette *dark) {
  dp_download_list *list = (dp_download_list *)calloc(1u, sizeof *list);
  CHECK(list != NULL, "alloc dl list");
  list->count = 16u;
  for (uint32_t i = 0u; i < 16u; i++) {
    snprintf(list->items[i].game_id, sizeof list->items[i].game_id, "dl-%u", (unsigned)i);
    snprintf(list->items[i].title, sizeof list->items[i].title, "Game %u", (unsigned)i);
    snprintf(list->items[i].platform, sizeof list->items[i].platform, "GBA");
    list->items[i].size_bytes = 65536u;
  }

  dp_downloads_ui *ui = (dp_downloads_ui *)calloc(1u, sizeof *ui);
  CHECK(ui != NULL, "alloc dl ui");
  dp_downloads_ui_init(ui);
  dp_downloads_ui_set_viewport(ui, 1280, 760);

  dp_frame f_light, f_dark, f_hov;
  dp_downloads_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_downloads_ui_render(ui, list, "linux-x64", &f_light);
  CHECK(f_light.width == 1280 && f_light.height == 760, "dl 1280x760");
  CHECK(f_light.pixels[1280 * 760 - 1] == light->page, "dl light corner");
  uint32_t h0 = hash_frame(&f_light);

  dp_downloads_ui_set_theme(ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_downloads_ui_render(ui, list, "linux-x64", &f_dark);
  CHECK(f_dark.pixels[1280 * 760 - 1] == dark->page, "dl dark corner");
  CHECK(hash_frame(&f_dark) != h0, "dl light vs dark differ");

  int out_idx = -1;
  dp_downloads_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_downloads_ui_step_input(ui, list, 0u, 640, 200, 0, &out_idx);
  dp_downloads_ui_render(ui, list, "linux-x64", &f_hov);
  CHECK(hash_frame(&f_hov) != h0, "dl hover changes pixels");

  CHECK(dp_downloads_ui_scroll_wheel(ui, list, -1) == 1 && ui->scroll > 0, "dl wheel down");
  CHECK(dp_downloads_ui_scroll_wheel(ui, list, 1) == 1 && ui->scroll == 0, "dl wheel up");

  CHECK(dp_downloads_ui_step_input(ui, list, 0u, 1235, 28, 1, &out_idx) == DP_DOWNLOADS_ACT_SOUND,
        "dl top-right sound click");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_SOUND, -1, -1, 0, &out_idx) == DP_DOWNLOADS_ACT_SOUND,
        "dl DP_UI_SOUND");
  CHECK(dp_downloads_ui_step_input(ui, list, 0u, 42, 726, 1, &out_idx) == DP_DOWNLOADS_ACT_BACK,
        "dl ViewBar Esc back");

  dp_downloads_ui_free(ui);
  free(ui);
  free(list);
}

static void test_viewer_native(const dp_theme_palette *light, const dp_theme_palette *dark) {
  dp_viewer_doc *doc = (dp_viewer_doc *)calloc(1u, sizeof *doc);
  CHECK(doc != NULL, "alloc doc");
  doc->has_copy = 1;
  snprintf(doc->game_title, sizeof doc->game_title, "Viewer Native");
  doc->part_count = 1u;
  doc->parts[0].kind = DP_VIEWER_PART_FACTS;
  snprintf(doc->parts[0].title, sizeof doc->parts[0].title, "Facts");
  doc->fact_count = 18u;
  for (uint32_t i = 0u; i < 18u; i++) {
    snprintf(doc->facts[i].label, sizeof doc->facts[i].label, "Key %u", (unsigned)i);
    snprintf(doc->facts[i].value, sizeof doc->facts[i].value, "Val %u", (unsigned)i);
  }

  dp_viewer_ui *ui = (dp_viewer_ui *)calloc(1u, sizeof *ui);
  CHECK(ui != NULL, "alloc viewer ui");
  dp_viewer_ui_init(ui, doc);
  dp_viewer_ui_set_viewport(ui, 1280, 760);

  dp_frame f_light, f_dark, f_hov;
  dp_viewer_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_viewer_ui_render(ui, doc, &f_light);
  CHECK(f_light.width == 1280 && f_light.height == 760, "viewer 1280x760");
  CHECK(f_light.pixels[1280 * 760 - 1] == light->page, "viewer light corner");
  uint32_t h0 = hash_frame(&f_light);

  dp_viewer_ui_set_theme(ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_viewer_ui_render(ui, doc, &f_dark);
  CHECK(f_dark.pixels[1280 * 760 - 1] == dark->page, "viewer dark corner");
  CHECK(hash_frame(&f_dark) != h0, "viewer light vs dark differ");

  dp_viewer_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_viewer_ui_step_input(ui, doc, 0u, 1180, 32, 0, -1);
  CHECK(ui->fact_scroll > 0, "viewer wheel scroll down facts");
  dp_viewer_ui_render(ui, doc, &f_hov);
  CHECK(hash_frame(&f_hov) != h0, "viewer hover/scroll changes pixels");

  CHECK(dp_viewer_ui_step_input(ui, doc, 0u, 1235, 28, 1, 0) == DP_VIEWER_ACT_SOUND,
        "viewer top-right sound click");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_SOUND, -1, -1, 0, 0) == DP_VIEWER_ACT_SOUND,
        "viewer DP_UI_SOUND");
  CHECK(dp_viewer_ui_step_input(ui, doc, 0u, 42, 726, 1, 0) == DP_VIEWER_ACT_BACK,
        "viewer ViewBar Esc back");

  dp_viewer_ui_free(ui);
  free(ui);
  free(doc);
}

static void test_report_native(const dp_theme_palette *light, const dp_theme_palette *dark) {
  dp_report_ui *ui = (dp_report_ui *)calloc(1u, sizeof *ui);
  CHECK(ui != NULL, "alloc report ui");
  dp_report_ui_init(ui, 0);
  dp_report_ui_set_viewport(ui, 1280, 760);

  dp_frame f_light, f_dark, f_hov;
  dp_report_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_report_ui_render(ui, NULL, &f_light);
  CHECK(f_light.width == 1280 && f_light.height == 760, "report 1280x760");
  CHECK(f_light.pixels[1280 * 760 - 1] == light->page, "report light corner");
  uint32_t h0 = hash_frame(&f_light);

  dp_report_ui_set_theme(ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_report_ui_render(ui, NULL, &f_dark);
  CHECK(f_dark.pixels[1280 * 760 - 1] == dark->page, "report dark corner");
  CHECK(hash_frame(&f_dark) != h0, "report light vs dark differ");

  dp_report_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_report_ui_step_input(ui, 0u, 640, 325, 0);
  dp_report_ui_render(ui, NULL, &f_hov);
  CHECK(hash_frame(&f_hov) != h0, "report hover changes pixels");

  CHECK(dp_report_ui_step_input(ui, 0u, 1235, 28, 1) == DP_REPORT_ACT_SOUND,
        "report top-right sound click");
  CHECK(dp_report_ui_step_input(ui, DP_UI_SOUND, -1, -1, 0) == DP_REPORT_ACT_SOUND,
        "report DP_UI_SOUND");
  CHECK(dp_report_ui_step_input(ui, 0u, 42, 726, 1) == DP_REPORT_ACT_BACK,
        "report ViewBar Esc back");

  dp_report_ui_free(ui);
  free(ui);
}

static void test_catalog_inspect_viewbar_native(void) {
  dp_catalog *cat = (dp_catalog *)calloc(1u, sizeof *cat);
  dp_catalog_ui *ui = (dp_catalog_ui *)calloc(1u, sizeof *ui);
  CHECK(cat != NULL && ui != NULL, "alloc catalog");
  cat->count = 1u;
  cat->games = (dp_catalog_game *)calloc(1u, sizeof(dp_catalog_game));
  CHECK(cat->games != NULL, "alloc catalog games");
  snprintf(cat->games[0].game_id, sizeof cat->games[0].game_id, "test-gba");
  snprintf(cat->games[0].title, sizeof cat->games[0].title, "Inspect ViewBar Game");
  snprintf(cat->games[0].console_id, sizeof cat->games[0].console_id, "gba");
  snprintf(cat->games[0].platform, sizeof cat->games[0].platform, "Game Boy Advance");
  cat->games[0].copies_ready = 1;

  dp_catalog_ui_init(ui, cat);
  dp_catalog_ui_set_size(ui, 1280, 760);

  /* Into the one system, then open Inspect pane via Activate */
  int gidx = -1;
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  CHECK(ui->pane == DP_CATALOG_VIEW_ROW && ui->in_system_view == 1, "entered the system");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  CHECK(ui->pane == DP_CATALOG_VIEW_INSPECT, "entered Inspect pane");

  dp_frame f0, f1;
  dp_catalog_ui_render(ui, cat, &f0);
  CHECK(f0.width == 1280 && f0.height == 760, "inspect 1280x760");
  uint32_t h0 = hash_frame(&f0);

  /* Hover ViewBar [Esc <-] corner (42, 726) changes pixels cleanly */
  dp_catalog_ui_step_input(ui, cat, NULL, 0u, 42, 726, 0, &gidx);
  dp_catalog_ui_render(ui, cat, &f1);
  dp_ui_motion_tick(160u, 0);
  dp_catalog_ui_render(ui, cat, &f1);
  CHECK(hash_frame(&f1) != h0, "inspect ViewBar hover changes pixels");

  /* Click ViewBar [Esc <-] corner closes Inspect back to row view */
  dp_catalog_ui_step_input(ui, cat, NULL, 0u, 42, 726, 1, &gidx);
  CHECK(ui->pane == DP_CATALOG_VIEW_ROW, "clicking Inspect ViewBar Esc returns to row view");

  dp_catalog_ui_free(ui);
  free(ui);
  dp_catalog_free(cat);
  free(cat);
}

/* The row's measures are the site's own rules (layout() in its launcher), kept here in C. */
static void test_catalog_row_measures(void) {
  dp_catalog *cat = (dp_catalog *)calloc(1u, sizeof *cat);
  dp_catalog_ui *ui = (dp_catalog_ui *)calloc(1u, sizeof *ui);
  CHECK(cat != NULL && ui != NULL, "alloc catalog");
  cat->count = 1u;
  cat->games = (dp_catalog_game *)calloc(1u, sizeof(dp_catalog_game));
  CHECK(cat->games != NULL, "alloc catalog games");
  snprintf(cat->games[0].game_id, sizeof cat->games[0].game_id, "test-gba");
  snprintf(cat->games[0].title, sizeof cat->games[0].title, "Row Measures Game");
  snprintf(cat->games[0].console_id, sizeof cat->games[0].console_id, "gba");
  snprintf(cat->games[0].platform, sizeof cat->games[0].platform, "Game Boy Advance");
  cat->games[0].copies_ready = 1;

  dp_catalog_ui_init(ui, cat);
  dp_frame f;

  /* a window of 1280 by 760: a card 34% of it wide, 435 by 281, raised 9 over a row at 368 */
  dp_catalog_ui_set_size(ui, 1280, 760);
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(f.width == 1280 && f.height == 760, "row 1280x760");
  CHECK(ui->card_rect_w == 435 && ui->card_rect_h == 281, "card is 435 by 281 in a window 1280 wide");
  CHECK(ui->card_rect_x == 422 && ui->card_rect_y == 219, "card stands at 422, 219");

  /*
   * The label under it (.nameplate): its box starts 16 under the cursor, which is 13 under the card. Its two
   * lines, 18 and 14 high and 1 apart, with 5 over and under, make it 43 high, in a frame 2 wide all round.
   * Read down the middle of the window.
   */
  {
    const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);
    const uint32_t *col = f.pixels + 640;
    int top = 219 + 281 + 13 + 16;
    CHECK(col[(size_t)(top - 3) * 1280u] != pal->line, "nothing of the label over its frame");
    CHECK(col[(size_t)(top - 2) * 1280u] == pal->line && col[(size_t)(top - 1) * 1280u] == pal->line,
          "the label's frame is 2 over its box");
    CHECK(col[(size_t)top * 1280u] == pal->paper, "the label's box starts 29 under the card");
    CHECK(col[(size_t)(top + 42) * 1280u] == pal->paper, "the label's box is 43 high");
    CHECK(col[(size_t)(top + 43) * 1280u] == pal->line && col[(size_t)(top + 44) * 1280u] == pal->line,
          "the label's frame is 2 under its box");
    CHECK(col[(size_t)(top + 45) * 1280u] != pal->line, "nothing of the label under its frame");
  }

  /* a window of 2560 by 1440: the card stops at 560 wide */
  dp_catalog_ui_set_size(ui, 2560, 1440);
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(ui->card_rect_w == 560 && ui->card_rect_h == 362, "card stops at 560 by 362");
  CHECK(ui->card_rect_x == 1000, "card is in the middle of a window 2560 wide");

  /* a low window: the card gives way until the row fits between the bars */
  dp_catalog_ui_set_size(ui, 640, 400);
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(ui->card_rect_w == 214 && ui->card_rect_h == 138, "card is 214 by 138 in a window 640 by 400");

  /* a phone held upright: the card takes 68% of the width */
  dp_catalog_ui_set_size(ui, 402, 874);
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(ui->card_rect_w == 273 && ui->card_rect_h == 177, "card is 273 by 177 in a window 402 wide");

  /* controller and touch input modes update button hints cleanly */
  dp_catalog_ui_set_size(ui, 1280, 760);
  dp_catalog_ui_set_input_mode(ui, DP_UI_INPUT_KEYS);
  dp_catalog_ui_render(ui, cat, &f);
  uint32_t h_keys = hash_frame(&f);
  dp_catalog_ui_set_input_mode(ui, DP_UI_INPUT_PAD);
  dp_catalog_ui_render(ui, cat, &f);
  uint32_t h_pad = hash_frame(&f);
  dp_catalog_ui_set_input_mode(ui, DP_UI_INPUT_TOUCH);
  dp_catalog_ui_render(ui, cat, &f);
  uint32_t h_touch = hash_frame(&f);
  CHECK(h_keys != h_pad && h_pad != h_touch && h_keys != h_touch, "catalog hints differ across keys, pad, and touch");

  dp_catalog_ui_free(ui);
  free(ui);
  dp_catalog_free(cat);
  free(cat);
}

/* Full game page sections (Progress, Gameplay proven parts, Built with, Advanced/Play it in, Credits, prose, links)
 * and Make tab nameplate stats. */
static void test_catalog_game_page_details(void) {
  dp_catalog *cat = (dp_catalog *)calloc(1u, sizeof *cat);
  dp_catalog_ui *ui = (dp_catalog_ui *)calloc(1u, sizeof *ui);
  CHECK(cat != NULL && ui != NULL, "alloc catalog details");
  cat->count = 1u;
  cat->games = (dp_catalog_game *)calloc(1u, sizeof(dp_catalog_game));
  CHECK(cat->games != NULL, "alloc game");

  dp_catalog_game *g = &cat->games[0];
  snprintf(g->game_id, sizeof g->game_id, "detail-game");
  snprintf(g->title, sizeof g->title, "Comet Advance Dreamport");
  snprintf(g->console_id, sizeof g->console_id, "gba");
  snprintf(g->platform, sizeof g->platform, "Game Boy Advance");
  snprintf(g->year, sizeof g->year, "2001");
  snprintf(g->developer, sizeof g->developer, "Dimps, Sonic Team");
  snprintf(g->publisher, sizeof g->publisher, "Sega");
  snprintf(g->needs, sizeof g->needs, "A Comet Advance ROM (.gba)");
  snprintf(g->own_copy_confirm, sizeof g->own_copy_confirm, "I own Comet Advance");
  snprintf(g->lead, sizeof g->lead, "NahuelGenchi");
  snprintf(g->kit, sizeof g->kit, "gba");
  snprintf(g->kit_name, sizeof g->kit_name, "Game Boy Advance kit");
  snprintf(g->preview_url, sizeof g->preview_url, "https://preview.example/comet");
  g->controls = DP_CONTROLS_KEYBOARD | DP_CONTROLS_CONTROLLER;
  g->has_proof = 1;
  g->is_making = 1;
  g->ported = 3812;
  g->gameplay = 340;
  g->proven_parts = 2u;
  g->total_parts = 5u;

  g->fact_count = 1u;
  snprintf(g->facts[0].label, sizeof g->facts[0].label, "Article");
  snprintf(g->facts[0].href, sizeof g->facts[0].href, "https://example.org/article");

  g->source_count = 1u;
  snprintf(g->sources[0].name, sizeof g->sources[0].name, "mGBA window drawing");
  snprintf(g->sources[0].href, sizeof g->sources[0].href, "https://github.com/mgba-emu/mgba");
  snprintf(g->sources[0].license, sizeof g->sources[0].license, "MPL-2.0");
  snprintf(g->sources[0].use, sizeof g->sources[0].use, "code");

  g->version_count = 2u;
  snprintf(g->versions[0].language, sizeof g->versions[0].language, "c");
  snprintf(g->versions[0].label, sizeof g->versions[0].label, "C");
  g->versions[0].ported = 3812;
  g->versions[0].gameplay = 340;
  g->versions[0].has_port_map = 1;
  g->versions[0].has_recordings = 1;
  g->versions[0].proven_parts = 1u;
  g->versions[0].total_parts = 2u;
  g->versions[0].part_count = 2u;
  g->versions[0].parts = (dp_proof_part *)calloc(2u, sizeof(dp_proof_part));
  snprintf(g->versions[0].parts[0].name, sizeof g->versions[0].parts[0].name, "Title screen");
  snprintf(g->versions[0].parts[0].recording, sizeof g->versions[0].parts[0].recording, "intro");
  g->versions[0].parts[0].proven = 1;
  snprintf(g->versions[0].parts[1].name, sizeof g->versions[0].parts[1].name, "Zone 1 act 1");
  snprintf(g->versions[0].parts[1].recording, sizeof g->versions[0].parts[1].recording, "z1a1");
  snprintf(g->versions[0].parts[1].note, sizeof g->versions[0].parts[1].note, "Frames 100 to 500 of z1a1, frame 250 differs");

  snprintf(g->versions[1].language, sizeof g->versions[1].language, "js");
  snprintf(g->versions[1].label, sizeof g->versions[1].label, "JavaScript");
  g->versions[1].ported = 7200;
  g->versions[1].gameplay = 5000;
  g->versions[1].has_port_map = 1;
  g->versions[1].has_recordings = 1;

  const char *body = "## About this port\nA smooth **native** Dreamport.\n- First note\n- Second note\n";
  g->body = (char *)malloc(strlen(body) + 1u);
  CHECK(g->body != NULL, "alloc body");
  memcpy(g->body, body, strlen(body) + 1u);

  dp_catalog_ui_init(ui, cat);
  dp_catalog_ui_set_size(ui, 1280, 760);
  dp_catalog_ui_set_look(ui, DP_MOTION_CALM, 1, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);

  /* Switch to Make tab -> enter system -> nameplate shows Code ported & Gameplay proven */
  int gidx = -1;
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  dp_frame f_dp, f_mk;
  dp_catalog_ui_render(ui, cat, &f_dp);
  uint32_t h_dp = hash_frame(&f_dp);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_TAB_NEXT, -1, -1, 0, &gidx);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  dp_catalog_ui_render(ui, cat, &f_mk);
  CHECK(hash_frame(&f_mk) != h_dp, "Make tab nameplate renders Code ported and Gameplay proven");

  /* Switch back to Dreamports tab -> enter system -> open Play game page */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_TAB_PREV, -1, -1, 0, &gidx);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  CHECK(ui->pane == DP_CATALOG_VIEW_INSPECT && ui->ins_is_make == 0, "opened Play game page");

  /* Walk down to entry link fact ("Article") and activate -> returns DP_CATALOG_ACT_OPEN_URL */
  int saw_article = 0, saw_gp_toggle = 0, saw_built_toggle = 0, saw_lang_switch = 0, saw_lead = 0;
  for (int step = 0; step < 24; step++) {
    dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_DOWN, -1, -1, 0, &gidx);
    int prev_parts = ui->ins_parts_open;
    int prev_built = ui->ins_built_open;
    int prev_lang = ui->ins_lang_idx;
    int act = dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
    if (act == DP_CATALOG_ACT_OPEN_URL && strcmp(ui->open_url, "https://example.org/article") == 0) saw_article = 1;
    if (act == DP_CATALOG_ACT_OPEN_URL && strcmp(ui->open_url, "https://github.com/NahuelGenchi") == 0) saw_lead = 1;
    if (ui->ins_parts_open != prev_parts) {
      saw_gp_toggle = 1;
      dp_frame f_open;
      dp_catalog_ui_render(ui, cat, &f_open);
    }
    if (ui->ins_built_open != prev_built) {
      saw_built_toggle = 1;
      dp_frame f_built;
      dp_catalog_ui_render(ui, cat, &f_built);
    }
    if (ui->ins_lang_idx != prev_lang) {
      saw_lang_switch = 1;
      dp_frame f_lang;
      dp_catalog_ui_render(ui, cat, &f_lang);
    } else if (!saw_lang_switch && saw_built_toggle) {
      int before_r = ui->detail_item;
      dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &gidx);
      if (ui->detail_item != before_r) {
        int prev_l = ui->ins_lang_idx;
        dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
        if (ui->ins_lang_idx != prev_l) {
          saw_lang_switch = 1;
          dp_frame f_lang;
          dp_catalog_ui_render(ui, cat, &f_lang);
        }
      }
    }
  }
  CHECK(saw_article, "Article link fact opens external URL");
  CHECK(saw_gp_toggle && ui->ins_parts_open == 1, "Gameplay proven expands parts list");
  CHECK(saw_built_toggle && ui->ins_built_open == 1, "Built with expands kit and sources");
  CHECK(saw_lang_switch && ui->ins_lang_idx == 1, "Play it in switches active version to JavaScript");
  CHECK(saw_lead, "Credits Made by link opens GitHub profile URL");

  /* Scroll to the bottom to render Credits + Prose cleanly */
  dp_catalog_ui_scroll_pixels(ui, cat, 4000);
  dp_frame f_end;
  dp_catalog_ui_render(ui, cat, &f_end);
  CHECK(ui->ins_scroll > 0, "game page scrolls through Progress, Advanced, Credits, and prose");

  dp_catalog_ui_free(ui);
  free(ui);
  dp_catalog_free(cat);
  free(cat);
}

static void test_make_about_profile_ui(const dp_theme_palette *light, const dp_theme_palette *dark) {
  /* 1. Make page + Start a Dreamport + About/Profile corner shortcuts */
  dp_catalog *cat = (dp_catalog *)calloc(1u, sizeof *cat);
  dp_catalog_ui *cui = (dp_catalog_ui *)calloc(1u, sizeof *cui);
  CHECK(cat != NULL && cui != NULL, "alloc catalog for make/about/profile test");
  cat->count = 1u;
  cat->games = (dp_catalog_game *)calloc(1u, sizeof(dp_catalog_game));
  CHECK(cat->games != NULL, "alloc game");
  dp_catalog_game *g = &cat->games[0];
  snprintf(g->game_id, sizeof g->game_id, "sonic-advance");
  snprintf(g->title, sizeof g->title, "Sonic Advance Dreamport");
  snprintf(g->console_id, sizeof g->console_id, "gba");
  snprintf(g->platform, sizeof g->platform, "Game Boy Advance");
  snprintf(g->module_path, sizeof g->module_path, "/tmp/fake.so");
  g->is_making = 1;
  g->has_proof = 1;
  g->issue = 123;
  g->ported = 4200;
  g->gameplay = 500;
  g->version_count = 2u;
  snprintf(g->versions[0].language, sizeof g->versions[0].language, "c");
  snprintf(g->versions[0].label, sizeof g->versions[0].label, "C");
  g->versions[0].ported = 4200;
  g->versions[0].gameplay = 500;
  g->versions[0].total_parts = 2u;
  g->versions[0].proven_parts = 1u;
  snprintf(g->versions[1].language, sizeof g->versions[1].language, "js");
  snprintf(g->versions[1].label, sizeof g->versions[1].label, "JavaScript");
  g->versions[1].ported = 9800;
  g->versions[1].gameplay = 8000;
  g->achievement_count = 1u;
  g->achievements_earned = 1u;
  g->achievements = (dp_catalog_achievement *)calloc(1u, sizeof(dp_catalog_achievement));
  CHECK(g->achievements != NULL, "alloc ach");
  snprintf(g->achievements[0].id, sizeof g->achievements[0].id, "first");
  snprintf(g->achievements[0].title, sizeof g->achievements[0].title, "First Act");
  snprintf(g->achievements[0].description, sizeof g->achievements[0].description, "Clear act 1.");
  g->achievements[0].earned = 1;
  g->achievements[0].timestamp_ms = 1765152000000LL;

  dp_catalog_ui_init(cui, cat);
  dp_catalog_ui_set_size(cui, 1280, 760);
  dp_catalog_ui_set_theme(cui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  CHECK(dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_ABOUT, -1, -1, 0, NULL) == DP_CATALOG_ACT_ABOUT,
        "A/Y shortcut opens About");
  CHECK(dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_PROFILE, -1, -1, 0, NULL) == DP_CATALOG_ACT_PROFILE,
        "P/X shortcut opens Profile");

  /* Switch to Make tab -> Start a Dreamport is at index 1; activating it opens MAKING guide */
  cui->tab_idx = 1;
  cui->in_system_view = 0;
  cui->sys_sel = 1;
  CHECK(dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, NULL) == DP_CATALOG_ACT_OPEN_URL,
        "Start a Dreamport opens making guide URL");
  CHECK(strstr(cui->open_url, "#make-a-dreamport") != NULL, "Start a Dreamport URL matches MAKE_GUIDE_URL");

  /* Enter GBA system in Make tab and open Make page */
  cui->sys_sel = 0;
  (void)dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, NULL);
  CHECK(cui->in_system_view == 1, "entered GBA in Make tab");
  (void)dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, NULL);
  CHECK(cui->pane == DP_CATALOG_VIEW_INSPECT && cui->ins_is_make == 1, "Make tab opens Make page");
  dp_frame f_make;
  dp_catalog_ui_render(cui, cat, &f_make);
  CHECK(f_make.width == 1280 && f_make.height == 760, "Make page renders at 1280x760");

  /* Step from Play it as it is (0) through visual top-to-bottom Make stops:
   * inline guide link (1), Copy prompt (2), Talk about it on GitHub (3) */
  (void)dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_DOWN, -1, -1, 0, NULL);
  CHECK(dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, NULL) == DP_CATALOG_ACT_OPEN_URL,
        "Inline guide link opens making guide URL");
  CHECK(strstr(cui->open_url, "#make-a-dreamport") != NULL, "Inline guide link targets MAKE_GUIDE_URL");

  (void)dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_DOWN, -1, -1, 0, NULL);
  CHECK(dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, NULL) == DP_CATALOG_ACT_COPY_TEXT,
        "Make copy button triggers DP_CATALOG_ACT_COPY_TEXT");
  CHECK(strstr(cui->copy_text, "https://dreamports.net/code") != NULL &&
        strstr(cui->copy_text, "Sonic Advance Dreamport") != NULL, "Make prompt text matches MakeCard.astro");
  CHECK(cui->ins_copied_ms > 0u, "Make copy button turns into copied checkmark");

  (void)dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_DOWN, -1, -1, 0, NULL);
  CHECK(dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, NULL) == DP_CATALOG_ACT_OPEN_URL,
        "Talk about it on GitHub opens issue URL");
  CHECK(strstr(cui->open_url, "/issues/123") != NULL, "Talk link targets game issue #123");

  /* Play it as it is (0) switches smoothly from Make page to Play page */
  cui->detail_item = 0;
  (void)dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, NULL);
  CHECK(cui->pane == DP_CATALOG_VIEW_INSPECT && cui->ins_is_make == 0, "Play it as it is switches to Play page");

  /* 2. About screen: light/dark render, section nav, #privacy jump, Back */
  dp_about_ui *aui = (dp_about_ui *)calloc(1u, sizeof *aui);
  CHECK(aui != NULL, "alloc about_ui");
  dp_about_ui_init(aui);
  dp_about_ui_set_viewport(aui, 1280, 760);
  dp_about_ui_set_theme(aui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_frame f_al, f_ad;
  dp_about_ui_render(aui, &f_al);
  CHECK(f_al.width == 1280 && f_al.height == 760 && f_al.pixels[0] != 0u, "About light renders 1280x760");
  uint32_t h_al = hash_frame(&f_al);
  dp_about_ui_set_theme(aui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_about_ui_render(aui, &f_ad);
  CHECK(hash_frame(&f_ad) != h_al, "About dark differs from light");
  dp_about_ui_jump_section(aui, DP_ABOUT_SEC_PRIVACY);
  dp_about_ui_render(aui, &f_ad);
  CHECK(aui->active_sec == DP_ABOUT_SEC_PRIVACY && aui->scroll_px > 0, "About jumps to #privacy");
  /* Tab cycles into inline prose links and Enter opens the focused link */
  (void)dp_about_ui_step_input(aui, DP_UI_NEXT_PANE, -1, -1, 0);
  CHECK(aui->focus_link == 0, "About Tab focuses first inline prose link");
  CHECK(dp_about_ui_step_input(aui, DP_UI_ACTIVATE, -1, -1, 0) == DP_ABOUT_ACT_OPEN_URL,
        "About Enter activates focused inline link");
  CHECK(aui->open_url[0] != '\0', "About inline link populates open_url");
  CHECK(dp_about_ui_step_input(aui, DP_UI_LEFT, -1, -1, 0) == DP_ABOUT_ACT_NONE && aui->focus_link == -1,
        "About Left returns from prose link to nav");
  CHECK(dp_about_ui_step_input(aui, DP_UI_THEME, -1, -1, 0) == DP_ABOUT_ACT_THEME,
        "About Shift+M triggers theme toggle");
  /* Right from nav focuses visible prose link in active section; End/scroll-spy highlights Contact */
  dp_about_ui_jump_section(aui, DP_ABOUT_SEC_PRIVACY);
  dp_about_ui_render(aui, &f_ad);
  (void)dp_about_ui_step_input(aui, DP_UI_RIGHT, -1, -1, 0);
  CHECK(aui->focus_link >= 0, "About Right enters visible prose link");
  (void)dp_about_ui_step_input(aui, DP_UI_LEFT, -1, -1, 0);
  CHECK(dp_about_ui_scroll_pixels(aui, 100000) == 1 && aui->active_sec == DP_ABOUT_SEC_CONTACT,
        "About bottom scroll-spy highlights final section");
  /* Narrow 400x700 renders compact horizontal section strip cleanly */
  dp_about_ui_set_viewport(aui, 400, 700);
  dp_about_ui_render(aui, &f_ad);
  CHECK(f_ad.width == 400 && f_ad.height == 700, "About narrow renders compact strip");
  dp_about_ui_set_viewport(aui, 1280, 760);
  CHECK(dp_about_ui_step_input(aui, DP_UI_BACK, -1, -1, 0) == DP_ABOUT_ACT_BACK, "About Back exits");
  dp_about_ui_begin_close(aui, DP_MOTION_FULL);
  dp_about_ui_tick(aui, 80u);
  uint32_t mid_close_ms = aui->view_ms;
  dp_about_ui_begin_close(aui, DP_MOTION_FULL);
  CHECK(aui->view_ms == mid_close_ms, "About begin_close guards re-entry");
  CHECK(dp_about_ui_step_input(aui, DP_UI_BACK, -1, -1, 0) == DP_ABOUT_ACT_NONE, "About ignores input while closing");
  dp_about_ui_free(aui);
  free(aui);

  /* 3. Profile & Player screens: signed-out .pf-door, signed-in #pf-in, and public Player view */
  dp_profile_ui *pui = (dp_profile_ui *)calloc(1u, sizeof *pui);
  CHECK(pui != NULL, "alloc profile_ui");
  dp_profile_ui_init(pui);
  dp_profile_ui_set_viewport(pui, 1280, 760);
  dp_profile_ui_set_theme(pui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_profile_view pv;
  memset(&pv, 0, sizeof pv);
  pv.server_url = "https://dreamports.net";
  pv.catalog = cat;
  dp_frame f_pl, f_pd;
  dp_profile_ui_render(pui, &pv, NULL, &f_pl);
  CHECK(f_pl.width == 1280 && f_pl.height == 760 && pui->stop_count == 8,
        "Signed-out Profile door renders 8 stops (browser, code, privacy, saves, export, import, get, view)");
  uint32_t h_pl = hash_frame(&f_pl);
  int saw_export = 0, saw_import = 0, saw_get = 0, saw_priv = 0, saw_troph = 0;
  for (int i = 0; i < pui->stop_count; i++) {
    if (pui->stop_act[i] == DP_PROFILE_ACT_EXPORT) saw_export = 1;
    if (pui->stop_act[i] == DP_PROFILE_ACT_IMPORT) saw_import = 1;
    if (pui->stop_act[i] == DP_PROFILE_ACT_GET_GAMES) saw_get = 1;
    if (pui->stop_act[i] == DP_PROFILE_ACT_PRIVACY) saw_priv = 1;
  }
  CHECK(saw_export && saw_import && saw_get && saw_priv,
        "Signed-out Profile door exposes Export, Import, Get games, and Your privacy");
  /* Signed-in view (#pf-in) renders Sync switch, per-game Achievements, This device, and inline Sign out confirm */
  pv.signed_in = 1;
  pv.player_name = "alice";
  dp_profile_ui_render(pui, &pv, NULL, &f_pd);
  int signout_stop = -1;
  for (int i = 0; i < pui->stop_count; i++) {
    if (pui->stop_act[i] == DP_PROFILE_ACT_GAME_TROPHIES) saw_troph = 1;
    if (pui->stop_act[i] == DP_PROFILE_ACT_SIGN_OUT) signout_stop = i;
  }
  CHECK(saw_troph && signout_stop >= 0, "Signed-in Profile exposes game Trophies and Sign out");
  pui->focus = signout_stop;
  CHECK(dp_profile_ui_step_input(pui, &pv, NULL, DP_UI_ACTIVATE, -1, -1, 0) == DP_PROFILE_ACT_NONE &&
        pui->confirm_sign_out == 1, "Sign out opens inline confirmation");
  CHECK(dp_profile_ui_step_input(pui, &pv, NULL, DP_UI_BACK, -1, -1, 0) == DP_PROFILE_ACT_NONE &&
        pui->confirm_sign_out == 0, "Back cancels Sign out confirmation");
  dp_profile_ui_render(pui, &pv, NULL, &f_pd);
  pui->focus = signout_stop;
  (void)dp_profile_ui_step_input(pui, &pv, NULL, DP_UI_ACTIVATE, -1, -1, 0);
  (void)dp_profile_ui_step_input(pui, &pv, NULL, DP_UI_RIGHT, -1, -1, 0);
  CHECK(dp_profile_ui_step_input(pui, &pv, NULL, DP_UI_ACTIVATE, -1, -1, 0) == DP_PROFILE_ACT_SIGN_OUT,
        "Confirming Sign out returns DP_PROFILE_ACT_SIGN_OUT");
  CHECK(dp_profile_ui_step_input(pui, &pv, NULL, DP_UI_THEME, -1, -1, 0) == DP_PROFILE_ACT_THEME,
        "Profile Shift+M triggers theme toggle");
  /* Save/restore focus and scroll across Player mode */
  pui->focus = 2;
  pui->scroll_px = 40;
  pv.signed_in = 0;
  dp_profile_ui_set_theme(pui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_profile_ui_render(pui, &pv, NULL, &f_pd);
  CHECK(hash_frame(&f_pd) != h_pl, "Profile dark differs from light");

  dp_player_view *plv = (dp_player_view *)calloc(1u, sizeof *plv);
  CHECK(plv != NULL, "alloc player_view");
  snprintf(plv->name, sizeof plv->name, "alice");
  snprintf(plv->since, sizeof plv->since, "Joined 8 Dec 2026");
  snprintf(plv->web_url, sizeof plv->web_url, "https://dreamports.net/players/alice/");
  plv->game_count = 1u;
  snprintf(plv->games[0].title, sizeof plv->games[0].title, "Sonic Advance Dreamport");
  plv->games[0].total_count = 1u;
  plv->games[0].earned_count = 1u;
  snprintf(plv->games[0].items[0].title, sizeof plv->games[0].items[0].title, "First Act");
  plv->games[0].items[0].earned_ms = 1765152000000LL;
  pui->focus = 3;
  dp_profile_ui_set_player_mode(pui, 1);
  dp_profile_ui_render(pui, &pv, plv, &f_pd);
  CHECK(pui->stop_count == 1 && pui->stop_act[0] == DP_PROFILE_ACT_OPEN_URL, "Player screen renders web link");
  CHECK(dp_profile_ui_step_input(pui, &pv, plv, DP_UI_ACTIVATE, -1, -1, 0) == DP_PROFILE_ACT_OPEN_URL, "Player link activates");
  CHECK(strstr(pui->open_url, "/players/alice/") != NULL, "Player link opens public player URL");
  CHECK(dp_profile_ui_step_input(pui, &pv, plv, DP_UI_BACK, -1, -1, 0) == DP_PROFILE_ACT_BACK, "Player Back exits");
  dp_profile_ui_set_player_mode(pui, 0);
  CHECK(pui->focus == 3, "Leaving Player mode restores prior Profile focus");
  /* Narrow 360x640 renders date stacked below description cleanly */
  dp_profile_ui_set_viewport(pui, 360, 640);
  dp_profile_ui_set_player_mode(pui, 1);
  dp_profile_ui_render(pui, &pv, plv, &f_pd);
  CHECK(f_pd.width == 360 && f_pd.height == 640, "Player narrow 360x640 renders cleanly");
  dp_profile_ui_begin_close(pui, DP_MOTION_FULL);
  dp_profile_ui_tick(pui, 80u);
  uint32_t pf_mid_ms = pui->view_ms;
  dp_profile_ui_begin_close(pui, DP_MOTION_FULL);
  CHECK(pui->view_ms == pf_mid_ms, "Profile begin_close guards re-entry");
  CHECK(dp_profile_ui_step_input(pui, &pv, plv, DP_UI_BACK, -1, -1, 0) == DP_PROFILE_ACT_NONE,
        "Profile ignores input while closing");
  free(plv);

  dp_profile_ui_free(pui);
  free(pui);
  dp_catalog_ui_free(cui);
  free(cui);
  dp_catalog_free(cat);
  free(cat);
  (void)light;
  (void)dark;
}

static void test_motion_fades_press_labels(const dp_theme_palette *light) {
  /* 1. Shared dp_ui_view_anim lifecycle: Full & Calm open/close */
  dp_ui_view_anim va;
  memset(&va, 0, sizeof va);
  uint32_t *under = (uint32_t *)calloc(320u * 240u, sizeof(uint32_t));
  uint32_t *fb = (uint32_t *)calloc(320u * 240u, sizeof(uint32_t));
  CHECK(under != NULL && fb != NULL, "alloc anim test bufs");
  for (int i = 0; i < 320 * 240; i++) under[i] = 0xFF112233u;
  dp_ui_view_anim_begin_open(&va, under, 320, 240, DP_MOTION_FULL);
  CHECK(dp_ui_view_anim_active(&va) && !dp_ui_view_anim_close_done(&va), "view_anim starts opening");
  uint32_t *dst = dp_ui_view_anim_begin_frame(&va, fb, 320, 240);
  CHECK(dst != NULL && dst != fb, "view_anim provides scratch layer during open");
  dp_ui_fill_rect(dst, 320, 240, 40, 80, 120, 60, 0xFFFFAA00u);
  dp_ui_view_anim_end_frame(&va, fb, 320, 240, 50, 60);
  dp_ui_view_anim_tick(&va, 600u);
  CHECK(!dp_ui_view_anim_active(&va), "view_anim settles after 540 ms open");
  dp_ui_view_anim_begin_close(&va, DP_MOTION_FULL);
  dp_ui_view_anim_tick(&va, 200u);
  CHECK(dp_ui_view_anim_close_done(&va), "view_anim completes 160 ms close");
  dp_ui_view_anim_free(&va);

  /* 2. Scroll fade capture/apply blends top and bottom edges cleanly */
  dp_ui_fade_buf fbuf;
  memset(&fbuf, 0, sizeof fbuf);
  for (int i = 0; i < 320 * 240; i++) fb[i] = 0xFFFFFFFFu;
  dp_ui_fade_capture(&fbuf, fb, 320, 240, 20, 40, 200, 120, 20, 36);
  dp_ui_fill_rect(fb, 320, 240, 20, 40, 200, 120, 0xFF000000u);
  dp_ui_fade_apply(&fbuf, fb, 320, 240, 20, 40, 200, 120, 20, 36);
  uint32_t top_px = fb[40 * 320 + 50];
  uint32_t mid_px = fb[100 * 320 + 50];
  uint32_t bot_px = fb[159 * 320 + 50];
  CHECK((top_px & 0xFFu) > 200u && (mid_px & 0xFFu) == 0u && (bot_px & 0xFFu) > 200u,
        "dp_ui_fade_apply fades top and bottom strips while preserving center");
  dp_ui_fade_buf_free(&fbuf);
  free(fb);
  free(under);

  /* 3. Trophies screen renders drifting labels wall behind cards */
  dp_achievements_ui *aui = (dp_achievements_ui *)calloc(1u, sizeof *aui);
  dp_catalog_game *g = (dp_catalog_game *)calloc(1u, sizeof *g);
  dp_labels_bg *lbg = dp_labels_bg_create();
  CHECK(aui != NULL && g != NULL && lbg != NULL, "alloc ach labels test");
  snprintf(g->game_id, sizeof g->game_id, "test-g");
  snprintf(g->title, sizeof g->title, "Test Game");
  dp_achievements_ui_init(aui);
  dp_achievements_ui_set_viewport(aui, 640, 400);
  dp_achievements_ui_set_theme(aui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_frame f_plain, f_labels;
  dp_achievements_ui_render(aui, g, NULL, &f_plain);
  uint32_t h_plain = hash_frame(&f_plain);
  dp_achievements_ui_set_labels(aui, dp_labels_bg_draw, lbg, DP_MOTION_FULL, 1200u, 280, 200);
  dp_achievements_ui_render(aui, g, NULL, &f_labels);
  CHECK(hash_frame(&f_labels) != h_plain, "Trophies renders drifting labels wall when attached");
  dp_achievements_ui_free(aui);
  dp_labels_bg_destroy(lbg);
  free(aui);

  /* 4. Catalog micro-animations: locked Play nudge, extras rise, empty shake, Make Other languages glide */
  dp_catalog *cat = (dp_catalog *)calloc(1u, sizeof *cat);
  dp_catalog_ui *cui = (dp_catalog_ui *)calloc(1u, sizeof *cui);
  CHECK(cat != NULL && cui != NULL, "alloc catalog anim test");
  cat->games = (dp_catalog_game *)calloc(1u, sizeof(dp_catalog_game));
  CHECK(cat->games != NULL, "alloc catalog games");
  cat->count = 1u;
  dp_catalog_game *cg = &cat->games[0];
  snprintf(cg->game_id, sizeof cg->game_id, "sonic-advance");
  snprintf(cg->title, sizeof cg->title, "Sonic Advance Dreamport");
  snprintf(cg->console_id, sizeof cg->console_id, "gba");
  snprintf(cg->platform, sizeof cg->platform, "Game Boy Advance");
  snprintf(cg->own_copy_confirm, sizeof cg->own_copy_confirm, "I have my own copy of Sonic Advance.");
  cg->copies_ready = 0; /* locked Play */
  cg->extra_count = 2u;
  snprintf(cg->extras[0].id, sizeof cg->extras[0].id, "widescreen");
  snprintf(cg->extras[0].name, sizeof cg->extras[0].name, "Widescreen");
  snprintf(cg->extras[1].id, sizeof cg->extras[1].id, "fixes");
  snprintf(cg->extras[1].name, sizeof cg->extras[1].name, "Bug fixes");
  cg->version_count = 2u;
  snprintf(cg->versions[0].language, sizeof cg->versions[0].language, "c");
  snprintf(cg->versions[0].label, sizeof cg->versions[0].label, "C");
  cg->versions[0].ported = 6500;
  cg->versions[0].gameplay = 5000;
  snprintf(cg->versions[1].language, sizeof cg->versions[1].language, "js");
  snprintf(cg->versions[1].label, sizeof cg->versions[1].label, "JavaScript");
  cg->versions[1].ported = 9500;
  cg->versions[1].gameplay = 8000;

  dp_catalog_ui_init(cui, cat);
  dp_catalog_ui_set_size(cui, 1280, 760);
  dp_catalog_ui_set_theme(cui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  cui->in_system_view = 1;
  cui->pane = DP_CATALOG_VIEW_INSPECT;
  cui->ins_is_make = 0;
  /* Move from STOP_OWN (0) to STOP_PLAY (1) and activate while locked -> nudges checkbox */
  (void)dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_DOWN, -1, -1, 0, NULL);
  CHECK(dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, NULL) == DP_CATALOG_ACT_NONE,
        "locked Play stays on game page and nudges checkbox");
  CHECK(cui->nudge_ms > 0u && cui->last_sound == DP_UI_SND_EMPTY, "locked Play starts 360 ms checkbox nudge");
  dp_frame f_nudge;
  dp_catalog_ui_tick(cui, cat, 90u);
  dp_catalog_ui_render(cui, cat, &f_nudge);
  dp_catalog_ui_tick(cui, cat, 360u);
  CHECK(cui->nudge_ms == 0u, "checkbox nudge finishes cleanly");

  /* Step from STOP_PLAY (left col) -> STOP_EXTRA 0 (right col) -> STOP_EXTRA 1 -> starts 220 ms panel animation */
  (void)dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, NULL);
  (void)dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, NULL);
  CHECK(cui->extra_sel == 1 && cui->ex_anim_ms > 0u, "switching extra starts 220 ms rise/fade animation");
  dp_catalog_ui_tick(cui, cat, 100u);
  dp_catalog_ui_render(cui, cat, &f_nudge);
  dp_catalog_ui_tick(cui, cat, 200u);
  CHECK(cui->ex_anim_ms == 0u, "extra animation finishes cleanly");

  /* Make page Other languages smooth open/close glide */
  cui->ins_is_make = 1;
  cui->detail_item = 5; /* STOP_MK_OTHERS: 0 play, 1 copy, 2 talk, 3 guide, 4 gp0, 5 others */
  (void)dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, NULL);
  CHECK(cui->ins_others_open == 1 && cui->mk_others_dir == 1, "Other languages starts smooth open glide");
  dp_catalog_ui_tick(cui, cat, 260u);
  dp_catalog_ui_render(cui, cat, &f_nudge);
  dp_catalog_ui_tick(cui, cat, 1200u);
  CHECK(cui->mk_others_dir == 0, "Other languages open glide settles cleanly");
  (void)dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, NULL);
  CHECK(cui->ins_others_open == 0 && cui->mk_others_dir == -1, "Other languages starts smooth close glide");
  dp_catalog_ui_tick(cui, cat, 400u);
  CHECK(cui->mk_others_dir == 0, "Other languages close glide settles cleanly");

  /* Empty catalog opens Get games; filtered empty row starts 300 ms horizontal card shake */
  dp_catalog *empty_cat = (dp_catalog *)calloc(1u, sizeof *empty_cat);
  CHECK(empty_cat != NULL, "alloc empty_cat");
  dp_catalog_ui_free(cui);
  dp_catalog_ui_init(cui, empty_cat);
  dp_catalog_ui_set_size(cui, 1280, 760);
  CHECK(dp_catalog_ui_step_input(cui, empty_cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, NULL) == DP_CATALOG_ACT_GET_GAMES,
        "empty catalog activation opens Get games");
  dp_catalog_ui_free(cui);
  dp_catalog_ui_init(cui, cat);
  dp_catalog_ui_set_size(cui, 1280, 760);
  cui->search_active = 1;
  snprintf(cui->search_query, sizeof cui->search_query, "zzzz-no-match");
  (void)dp_catalog_ui_step_input(cui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, NULL);
  CHECK(cui->shake_ms > 0u && cui->last_sound == DP_UI_SND_EMPTY, "empty row activation starts 300 ms shake");
  dp_catalog_ui_tick(cui, cat, 100u);
  dp_catalog_ui_render(cui, cat, &f_nudge);
  dp_catalog_ui_tick(cui, cat, 300u);
  CHECK(cui->shake_ms == 0u, "card shake settles cleanly");
  free(empty_cat);

  dp_catalog_ui_free(cui);
  free(cui);
  dp_catalog_free(cat);
  free(cat);
  free(g);
  (void)light;

  /* Sanitizer-checked Opening cover render across fade-in and Back reveal */
  uint32_t *cover_fb = (uint32_t *)calloc(1280u * 760u, sizeof(uint32_t));
  CHECK(cover_fb != NULL, "alloc cover_fb");
  int brect[4] = {0};
  dp_ui_draw_opening_cover(cover_fb, 1280, 760, "Sonic Advance Dreamport", 850u,
                           DP_LOGO_POSE_JUMP, DP_LOGO_COLOUR_LAGOON, DP_MOTION_FULL, DP_UI_INPUT_PAD, 0, 0, dp_mark_draw, brect);
  CHECK(brect[2] == 0, "cover_fb mid-fade hides Back");
  dp_ui_draw_opening_cover(cover_fb, 1280, 760, "Sonic Advance Dreamport", 6500u,
                           DP_LOGO_POSE_SLEEP, DP_LOGO_COLOUR_SOFT, DP_MOTION_FULL, DP_UI_INPUT_PAD, 1, 1, dp_mark_draw, brect);
  CHECK(brect[2] > 40 && brect[3] == 50, "cover_fb 6500ms reveals pad Back button");
  free(cover_fb);
}

int main(void) {
  const dp_theme_palette *light = dp_theme_palette_for(DP_THEME_MODE_LIGHT);
  const dp_theme_palette *dark = dp_theme_palette_for(DP_THEME_MODE_DARK);

  test_settings_native(light, dark);
  test_settings_web_parity(light);
  test_setup_native(light, dark);
  test_controls_native(light, dark);
  test_achievements_native(light, dark);
  test_downloads_native(light, dark);
  test_viewer_native(light, dark);
  test_report_native(light, dark);
  test_catalog_inspect_viewbar_native();
  test_catalog_row_measures();
  test_catalog_game_page_details();
  test_make_about_profile_ui(light, dark);
  test_motion_fades_press_labels(light);

  printf("overlay native 1280x760 tests passed\n");
  return 0;
}

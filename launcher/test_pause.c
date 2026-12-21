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

int main(void) {
  /* Display scale & wideview sizing checks: default 1x GBA 240x160 centered in 1280x760. */
  float rx = 0, ry = 0, rw = 0, rh = 0;
  dp_display_scale_rect(1280, 760, 240, 160, DP_DISPLAY_SCALE_1X, 0, &rx, &ry, &rw, &rh);
  if (!near_f(rx, 520.0f) || !near_f(ry, 300.0f) || !near_f(rw, 240.0f) || !near_f(rh, 160.0f)) {
    return fail("expected literal 1x GBA centered at (520, 300, 240, 160) in 1280x760");
  }
  dp_display_scale_rect(1280, 760, 240, 160, DP_DISPLAY_SCALE_2X, 1, &rx, &ry, &rw, &rh);
  if (!near_f(rx, 400.0f) || !near_f(ry, 220.0f) || !near_f(rw, 480.0f) || !near_f(rh, 320.0f)) {
    return fail("expected 2x GBA centered at (400, 220, 480, 320)");
  }
  dp_display_scale_rect(1280, 760, 240, 160, DP_DISPLAY_SCALE_AUTO, 1, &rx, &ry, &rw, &rh);
  if (!near_f(rx, 160.0f) || !near_f(ry, 60.0f) || !near_f(rw, 960.0f) || !near_f(rh, 640.0f)) {
    return fail("expected auto integer GBA at 4x (960x640) in 1280x760");
  }
  dp_display_scale_rect(1280, 760, 240, 160, DP_DISPLAY_SCALE_FIT, 0, &rx, &ry, &rw, &rh);
  if (!near_f(rw, 1140.0f) || !near_f(rh, 760.0f)) {
    return fail("expected fit GBA at (1140x760) in 1280x760");
  }
  int vw = 0, vh = 0;
  dp_display_wideview_size(1280, 760, 240, 160, 368, 208, DP_DISPLAY_SCALE_1X, 1, &vw, &vh);
  if (vw != 368 || vh != 208) return fail("expected 1x wideview max 368x208 in 1280x760");
  dp_display_wideview_size(1280, 760, 240, 160, 368, 208, DP_DISPLAY_SCALE_AUTO, 1, &vw, &vh);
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

/*
 * Standalone unit tests for launcher/achievements.h, achievements.c, and achievements_ui.h/.c.
 * Pure C11 with zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "achievements.h"
#include "achievements_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/stat.h>
#endif

#define ASSERT_TRUE(cond)                                                     \
  do {                                                                        \
    if (!(cond)) {                                                            \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
      return 1;                                                               \
    }                                                                         \
  } while (0)

static int read_all(const char *path, uint8_t *buf, size_t cap, size_t *out_len) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  size_t n = fread(buf, 1u, cap, f);
  int err = ferror(f);
  fclose(f);
  if (err) return 0;
  *out_len = n;
  return 1;
}

static int run_tests(const char *dir) {
  char path[4096], err[256];
  if (snprintf(path, sizeof path, "%s/achievements.jsonl", dir) >= (int)sizeof path) return 1;
  remove(path);

  /* 1. ID syntax validation */
  ASSERT_TRUE(dp_achievement_id_valid("a"));
  ASSERT_TRUE(dp_achievement_id_valid("hundred-rings"));
  ASSERT_TRUE(dp_achievement_id_valid("0-9-az"));
  ASSERT_TRUE(!dp_achievement_id_valid(NULL));
  ASSERT_TRUE(!dp_achievement_id_valid(""));
  ASSERT_TRUE(!dp_achievement_id_valid("-leading"));
  ASSERT_TRUE(!dp_achievement_id_valid("Upper"));
  ASSERT_TRUE(!dp_achievement_id_valid("bad_underscore"));
  char long_id[66];
  memset(long_id, 'a', 65u);
  long_id[65] = '\0';
  ASSERT_TRUE(!dp_achievement_id_valid(long_id));
  long_id[64] = '\0';
  ASSERT_TRUE(dp_achievement_id_valid(long_id));

  /* 2. UTC date formatting */
  char dbuf[24];
  dp_achievements_format_date(1LL, dbuf, sizeof dbuf);
  ASSERT_TRUE(strcmp(dbuf, "1970-01-01") == 0);
  dp_achievements_format_date(1796515200000LL, dbuf, sizeof dbuf);
  ASSERT_TRUE(strcmp(dbuf, "2026-12-06") == 0);

  /* 3. Declared achievements + append-only persistence + Beaten/Mastered states */
  static const dp_achievement_desc DECL[] = {
    { "first-coin", "First Coin", "Pick up 1 coin", 0 },
    { "clear-stage", "Stage Clear", "Beat stage 1", 1 },
    { "clear-boss", "Boss Down", "Defeat the boss", 1 },
  };
  dp_achievements_store store;
  dp_achievements_init(&store, path);
  ASSERT_TRUE(dp_achievements_load(&store, path, err, sizeof err));
  ASSERT_TRUE(dp_achievements_game_status(&store, "demo", DECL, 3u) == DP_GAME_STATUS_NONE);

  /* Reject unknown/invalid IDs cleanly without creating file */
  ASSERT_TRUE(dp_achievements_record(&store, "demo", "unknown-id", 1000LL, DECL, 3u, err, sizeof err) == 0);
  ASSERT_TRUE(dp_achievements_record(&store, "demo", "BAD", 1000LL, DECL, 3u, err, sizeof err) == 0);
  ASSERT_TRUE(dp_achievements_record(&store, "other", "first-coin", 1000LL, NULL, 0u, err, sizeof err) == 0);
  ASSERT_TRUE(store.count == 0u);

  /* First unlock creates append-only file */
  ASSERT_TRUE(dp_achievements_record(&store, "demo", "clear-stage", 1700000001000LL, DECL, 3u, err, sizeof err) == 1);
#ifndef _WIN32
  struct stat st;
  ASSERT_TRUE(stat(path, &st) == 0 && (st.st_mode & 0777) == 0600);
#endif

  uint8_t snap1[4096], snap2[4096], snap3[4096];
  size_t len1 = 0u, len2 = 0u, len3 = 0u;
  ASSERT_TRUE(read_all(path, snap1, sizeof snap1, &len1) && len1 > 0u);

  /* Duplicate unlock is a no-op and never touches file */
  ASSERT_TRUE(dp_achievements_record(&store, "demo", "clear-stage", 1800000000000LL, DECL, 3u, err, sizeof err) == 0);
  ASSERT_TRUE(read_all(path, snap2, sizeof snap2, &len2));
  ASSERT_TRUE(len2 == len1 && memcmp(snap1, snap2, len1) == 0);

  /* Second unlock strictly appends without altering prior bytes */
  ASSERT_TRUE(dp_achievements_record(&store, "demo", "clear-boss", 1700000002000LL, DECL, 3u, err, sizeof err) == 1);
  ASSERT_TRUE(read_all(path, snap3, sizeof snap3, &len3) && len3 > len1);
  ASSERT_TRUE(memcmp(snap1, snap3, len1) == 0);
  ASSERT_TRUE(dp_achievements_count_earned(&store, "demo", DECL, 3u) == 2u);
  ASSERT_TRUE(dp_achievements_game_status(&store, "demo", DECL, 3u) == DP_GAME_STATUS_BEATEN);

  /* Mastery unlocks all */
  ASSERT_TRUE(dp_achievements_record(&store, "demo", "first-coin", 1700000003000LL, DECL, 3u, err, sizeof err) == 1);
  ASSERT_TRUE(dp_achievements_game_status(&store, "demo", DECL, 3u) == DP_GAME_STATUS_MASTERED);

  /* 4. Resilient reload with blank lines, corrupt/truncated JSON, and duplicate earliest-timestamp */
  FILE *f = fopen(path, "ab");
  ASSERT_TRUE(f != NULL);
  fprintf(f, "\nnot json\n");
  fprintf(f, "{\"game\":\"demo\",\"id\":\"partial\n");
  fprintf(f, "{\"game\":\"demo\",\"id\":\"INVALID\",\"timestamp\":999}\n");
  fprintf(f, "{\"game\":\"demo\",\"id\":\"clear-stage\",\"timestamp\":1500000000000}\n");
  fprintf(f, "{\"game\":\"demo\",\"id\":\"clear-stage\",\"timestamp\":1900000000000}\n");
  fclose(f);

  dp_achievements_store reloaded;
  dp_achievements_init(&reloaded, NULL);
  ASSERT_TRUE(dp_achievements_load(&reloaded, path, err, sizeof err));
  int64_t ts = 0;
  ASSERT_TRUE(dp_achievements_earned_at(&reloaded, "demo", "clear-stage", &ts));
  ASSERT_TRUE(ts == 1500000000000LL);
  ASSERT_TRUE(dp_achievements_game_status(&reloaded, "demo", DECL, 3u) == DP_GAME_STATUS_MASTERED);
  ASSERT_TRUE(dp_achievements_game_status(&reloaded, "empty", NULL, 0u) == DP_GAME_STATUS_NONE);

  /* 5. Achievements UI screen (Light & Dark) + Toast banner */
  dp_catalog_achievement ui_achs[3];
  memset(ui_achs, 0, sizeof ui_achs);
  dp_achievement_desc mod_achs[3];
  for (uint32_t i = 0u; i < 3u; i++) {
    snprintf(ui_achs[i].id, sizeof ui_achs[i].id, "%s", DECL[i].id);
    snprintf(ui_achs[i].title, sizeof ui_achs[i].title, "%s", DECL[i].title);
    snprintf(ui_achs[i].description, sizeof ui_achs[i].description, "%s", DECL[i].description);
    ui_achs[i].beaten = DECL[i].beaten;
    mod_achs[i] = DECL[i];
  }
  dp_catalog_game *cg = (dp_catalog_game *)calloc(1u, sizeof *cg);
  dp_catalog_game *empty_cg = (dp_catalog_game *)calloc(1u, sizeof *empty_cg);
  ASSERT_TRUE(cg != NULL && empty_cg != NULL);
  snprintf(cg->game_id, sizeof cg->game_id, "demo");
  snprintf(cg->title, sizeof cg->title, "Demo Game");
  cg->achievements = ui_achs;
  cg->module_achievements = mod_achs;
  cg->achievement_count = 3u;

  dp_achievements_ui *ui = (dp_achievements_ui *)malloc(sizeof *ui);
  ASSERT_TRUE(ui != NULL);
  dp_achievements_ui_init(ui);
  dp_achievements_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_frame f_light, f_dark;
  dp_achievements_ui_render(ui, cg, &reloaded, &f_light);
  ASSERT_TRUE(f_light.width == DP_ACHIEVEMENTS_UI_WIDTH && f_light.height == DP_ACHIEVEMENTS_UI_HEIGHT);
  const dp_theme_palette *light = dp_theme_palette_for(DP_THEME_MODE_LIGHT);
  const dp_theme_palette *dark = dp_theme_palette_for(DP_THEME_MODE_DARK);
  int last_px = f_light.width * f_light.height - 1;
  ASSERT_TRUE(f_light.pixels[last_px] == light->page);

  dp_achievements_ui_set_theme(ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_achievements_ui_render(ui, cg, &reloaded, &f_dark);
  ASSERT_TRUE(f_dark.pixels[last_px] == dark->page);

  ASSERT_TRUE(dp_achievements_ui_step_input(ui, cg, DP_UI_DOWN, -1, -1, 0) == DP_ACHIEVEMENTS_ACT_NONE);
  ASSERT_TRUE(ui->selected == 1);
  /* Up from Back wraps to total - 1 (not stale selected) */
  ui->focus_back = 1;
  ui->selected = 0;
  ASSERT_TRUE(dp_achievements_ui_step_input(ui, cg, DP_UI_UP, -1, -1, 0) == DP_ACHIEVEMENTS_ACT_NONE);
  ASSERT_TRUE(ui->focus_back == 0 && ui->selected == 2);
  /* Mouse hover over Back does not steal keyboard focus */
  ASSERT_TRUE(dp_achievements_ui_step_input(ui, cg, 0u, 42, 376, 0) == DP_ACHIEVEMENTS_ACT_NONE);
  ASSERT_TRUE(ui->focus_back == 0 && ui->selected == 2);
  /* Live store cache populated during render stays synced in step_input */
  ASSERT_TRUE(ui->cached_valid == 1 && ui->cached_earned_n == 3 && ui->cached_total == 3);
  /* Empty game keeps focus on Back and emits DP_UI_SND_EDGE on Up/Down */
  snprintf(empty_cg->game_id, sizeof empty_cg->game_id, "empty");
  snprintf(empty_cg->title, sizeof empty_cg->title, "Empty Game");
  dp_achievements_ui_render(ui, empty_cg, &reloaded, &f_dark);
  ASSERT_TRUE(ui->focus_back == 1);
  ASSERT_TRUE(dp_achievements_ui_step_input(ui, empty_cg, DP_UI_DOWN, -1, -1, 0) == DP_ACHIEVEMENTS_ACT_NONE);
  ASSERT_TRUE(ui->focus_back == 1 && dp_achievements_ui_last_sound(ui) == DP_UI_SND_EDGE);
  /* Compact 320x240 render with Mastered pill stays inside viewport cleanly */
  dp_achievements_ui_set_viewport(ui, 320, 240);
  dp_achievements_ui_render(ui, cg, &reloaded, &f_dark);
  ASSERT_TRUE(f_dark.width == 320 && f_dark.height == 240);
  dp_achievements_ui_set_viewport(ui, DP_ACHIEVEMENTS_UI_WIDTH, DP_ACHIEVEMENTS_UI_HEIGHT);
  dp_achievements_ui_render(ui, cg, &reloaded, &f_dark);

  ASSERT_TRUE(dp_achievements_ui_step_input(ui, cg, DP_UI_THEME, -1, -1, 0) == DP_ACHIEVEMENTS_ACT_THEME);
  ASSERT_TRUE(dp_achievements_ui_step_input(ui, cg, DP_UI_BACK, -1, -1, 0) == DP_ACHIEVEMENTS_ACT_BACK);
  ASSERT_TRUE(dp_achievements_ui_is_animating(ui) == 0);
  dp_achievements_ui_begin_close(ui, DP_MOTION_FULL);
  ASSERT_TRUE(dp_achievements_ui_is_animating(ui) == 1);
  ASSERT_TRUE(dp_achievements_ui_step_input(ui, cg, DP_UI_BACK, -1, -1, 0) == DP_ACHIEVEMENTS_ACT_NONE);

  ASSERT_TRUE(DP_ACHIEVEMENT_TOAST_WIDTH == 320 && DP_ACHIEVEMENT_TOAST_HEIGHT == 40);
  uint32_t *toast_px = (uint32_t *)malloc((size_t)DP_ACHIEVEMENT_TOAST_WIDTH * (size_t)DP_ACHIEVEMENT_TOAST_HEIGHT * sizeof(uint32_t));
  ASSERT_TRUE(toast_px != NULL);
  dp_frame toast_frame;
  dp_achievements_render_toast("Stage Clear", DP_THEME_MODE_DARK, toast_px,
                               DP_ACHIEVEMENT_TOAST_WIDTH, DP_ACHIEVEMENT_TOAST_HEIGHT, &toast_frame);
  ASSERT_TRUE(toast_frame.width == DP_ACHIEVEMENT_TOAST_WIDTH && toast_frame.height == DP_ACHIEVEMENT_TOAST_HEIGHT);
  ASSERT_TRUE(toast_px[0] == 0x00000000u);
  ASSERT_TRUE(toast_px[DP_ACHIEVEMENT_TOAST_WIDTH - 1] == 0x00000000u);
  ASSERT_TRUE(toast_px[2] != 0x00000000u);
  ASSERT_TRUE(toast_px[(DP_ACHIEVEMENT_TOAST_HEIGHT - 1) * DP_ACHIEVEMENT_TOAST_WIDTH + 2] != 0x00000000u);
  ASSERT_TRUE(toast_px[2 * DP_ACHIEVEMENT_TOAST_WIDTH] != 0x00000000u);
  ASSERT_TRUE(toast_px[2 * DP_ACHIEVEMENT_TOAST_WIDTH + (DP_ACHIEVEMENT_TOAST_WIDTH - 1)] != 0x00000000u);
  ASSERT_TRUE(toast_px[DP_ACHIEVEMENT_TOAST_WIDTH * 2 + 2] == dark->paper);

  /* Light and dark trophy toasts draw the gold 12x10 kit trophy and title ink only. */
  int dark_gold = 0, dark_ink = 0;
  for (int i = 0; i < DP_ACHIEVEMENT_TOAST_WIDTH * DP_ACHIEVEMENT_TOAST_HEIGHT; i++) {
    if (toast_px[i] == 0xFF10C5FFu) dark_gold = 1;
    if (toast_px[i] == dark->ink) dark_ink = 1;
  }
  ASSERT_TRUE(dark_gold && dark_ink);

  dp_achievements_render_toast("Stage Clear", DP_THEME_MODE_LIGHT, toast_px,
                               DP_ACHIEVEMENT_TOAST_WIDTH, DP_ACHIEVEMENT_TOAST_HEIGHT, &toast_frame);
  int light_gold = 0, light_ink = 0;
  for (int i = 0; i < DP_ACHIEVEMENT_TOAST_WIDTH * DP_ACHIEVEMENT_TOAST_HEIGHT; i++) {
    if (toast_px[i] == 0xFF10C5FFu) light_gold = 1;
    if (toast_px[i] == light->ink) light_ink = 1;
  }
  ASSERT_TRUE(light_gold && light_ink);

  /* Extended trophy toast ignores kicker, description, and overflow count while keeping accent border. */
  dp_achievement_toast_opts topts;
  memset(&topts, 0, sizeof topts);
  topts.kicker = "Achievement unlocked";
  topts.title = "Boss Down";
  topts.description = "Defeat the boss without taking damage";
  topts.accent = DP_TOAST_ACCENT_BEATEN;
  topts.overflow_count = 2;
  dp_achievements_render_toast_ex(&topts, DP_THEME_MODE_DARK, toast_px,
                                  DP_ACHIEVEMENT_TOAST_WIDTH, DP_ACHIEVEMENT_TOAST_HEIGHT, &toast_frame);
  ASSERT_TRUE(toast_px[2] == dark->ok);
  ASSERT_TRUE(toast_px[DP_ACHIEVEMENT_TOAST_WIDTH * 2 + 2] == dark->paper);
  for (int i = 0; i < DP_ACHIEVEMENT_TOAST_WIDTH * DP_ACHIEVEMENT_TOAST_HEIGHT; i++) {
    ASSERT_TRUE(toast_px[i] != dark->dim);
    ASSERT_TRUE(toast_px[i] != dark->chip);
  }

  topts.accent = DP_TOAST_ACCENT_MASTERED;
  dp_achievements_render_toast_ex(&topts, DP_THEME_MODE_LIGHT, toast_px,
                                  DP_ACHIEVEMENT_TOAST_WIDTH, DP_ACHIEVEMENT_TOAST_HEIGHT, &toast_frame);
  ASSERT_TRUE(toast_px[2] != light->ok && toast_px[2] != 0x00000000u);
  const uint32_t accessible_gold = 0xFF000000u | (0u << 16) | (91u << 8) | 138u;
  for (int i = 0; i < DP_ACHIEVEMENT_TOAST_WIDTH * DP_ACHIEVEMENT_TOAST_HEIGHT; i++) {
    ASSERT_TRUE(toast_px[i] != accessible_gold);
    ASSERT_TRUE(toast_px[i] != light->dim);
    ASSERT_TRUE(toast_px[i] != light->chip);
  }
  free(toast_px);

  /* 6. Generalized HUD Toast Queue (6 kinds, max 8, slide/dwell/fade, Calm instant, Light & Dark) */
  dp_hud_toast_queue *tq = (dp_hud_toast_queue *)calloc(1u, sizeof *tq);
  ASSERT_TRUE(tq != NULL);
  dp_hud_toast_queue_init(tq);
  ASSERT_TRUE(dp_hud_toast_queue_active(tq) == 0);
  dp_frame hframe;
  ASSERT_TRUE(dp_hud_toast_queue_render(tq, DP_THEME_MODE_DARK, &hframe) == 0);

  static const dp_toast_kind KINDS[6] = {
    DP_TOAST_TROPHY, DP_TOAST_SCREENSHOT, DP_TOAST_SAVE_STATE,
    DP_TOAST_SAVE_WARN, DP_TOAST_CONTROLLER, DP_TOAST_SYNC
  };
  for (int i = 0; i < DP_HUD_TOAST_QUEUE_MAX; i++) {
    dp_hud_toast_item it;
    memset(&it, 0, sizeof it);
    it.kind = KINDS[i % 6];
    it.is_error = (i == 3) ? 1 : 0;
    snprintf(it.title, sizeof it.title, "Toast %d", i);
    if (i % 2 == 0) snprintf(it.detail, sizeof it.detail, "Detail line %d", i);
    ASSERT_TRUE(dp_hud_toast_queue_push(tq, &it) == 1);
  }
  {
    dp_hud_toast_item extra;
    memset(&extra, 0, sizeof extra);
    extra.kind = DP_TOAST_SCREENSHOT;
    snprintf(extra.title, sizeof extra.title, "Overflow");
    ASSERT_TRUE(dp_hud_toast_queue_push(tq, &extra) == 0);
  }
  ASSERT_TRUE(dp_hud_toast_queue_active(tq) == 1 && tq->count == DP_HUD_TOAST_QUEUE_MAX);

  /* Render all 6 kinds in Light & Dark: compact trophy+title row for DP_TOAST_TROPHY, 320x56 for others */
  for (int k = 0; k < 6; k++) {
    dp_hud_toast_queue *one = (dp_hud_toast_queue *)calloc(1u, sizeof *one);
    ASSERT_TRUE(one != NULL);
    dp_hud_toast_queue_init(one);
    dp_hud_toast_item it;
    memset(&it, 0, sizeof it);
    it.kind = KINDS[k];
    it.is_error = (k == 3) ? 1 : 0;
    snprintf(it.title, sizeof it.title, "Kind %d", k);
    ASSERT_TRUE(dp_hud_toast_queue_push(one, &it) == 1);
    ASSERT_TRUE(dp_hud_toast_queue_render(one, DP_THEME_MODE_LIGHT, &hframe) == 1);
    if (KINDS[k] == DP_TOAST_TROPHY) {
      ASSERT_TRUE(hframe.height == DP_ACHIEVEMENT_TOAST_HEIGHT);
      ASSERT_TRUE(hframe.width >= DP_ACHIEVEMENT_TOAST_MIN_WIDTH && hframe.width <= DP_ACHIEVEMENT_TOAST_WIDTH);
      ASSERT_TRUE(hframe.stride_pixels == hframe.width);
      ASSERT_TRUE(one->pixels[0] == 0x00000000u);
      ASSERT_TRUE(one->pixels[2] != light->paper && one->pixels[2] != 0x00000000u);
      ASSERT_TRUE(one->pixels[2 * hframe.width + 2] == light->paper);
      ASSERT_TRUE(dp_hud_toast_queue_render(one, DP_THEME_MODE_DARK, &hframe) == 1);
      ASSERT_TRUE(one->pixels[2] != dark->paper && one->pixels[2] != 0x00000000u);
      ASSERT_TRUE(one->pixels[2 * hframe.width + 2] == dark->paper);
    } else {
      ASSERT_TRUE(hframe.width == DP_HUD_TOAST_WIDTH && hframe.height == DP_HUD_TOAST_HEIGHT);
      ASSERT_TRUE(one->pixels[0] == 0x00000000u);
      ASSERT_TRUE(one->pixels[10 * 320 + 5] != light->paper && one->pixels[10 * 320 + 5] != 0x00000000u);
      ASSERT_TRUE(dp_hud_toast_queue_render(one, DP_THEME_MODE_DARK, &hframe) == 1);
      ASSERT_TRUE(one->pixels[10 * 320 + 5] != dark->paper && one->pixels[10 * 320 + 5] != 0x00000000u);
    }
    free(one);
  }

  /* Trophy toast width hugs the title and ignores kicker and detail lines */
  {
    dp_hud_toast_queue *one = (dp_hud_toast_queue *)calloc(1u, sizeof *one);
    ASSERT_TRUE(one != NULL);
    dp_hud_toast_queue_init(one);
    dp_hud_toast_item short_it, long_it;
    memset(&short_it, 0, sizeof short_it);
    short_it.kind = DP_TOAST_TROPHY;
    snprintf(short_it.kicker, sizeof short_it.kicker, "Achievement unlocked");
    snprintf(short_it.title, sizeof short_it.title, "Guardian");
    snprintf(short_it.detail, sizeof short_it.detail, "Should not be drawn");
    ASSERT_TRUE(dp_hud_toast_queue_push(one, &short_it) == 1);
    dp_frame sf;
    ASSERT_TRUE(dp_hud_toast_queue_render(one, DP_THEME_MODE_LIGHT, &sf) == 1);
    for (int i = 0; i < sf.width * sf.height; i++) {
      ASSERT_TRUE(one->pixels[i] != accessible_gold);
      ASSERT_TRUE(one->pixels[i] != light->dim);
    }

    dp_hud_toast_queue_init(one);
    memset(&long_it, 0, sizeof long_it);
    long_it.kind = DP_TOAST_TROPHY;
    snprintf(long_it.title, sizeof long_it.title, "Flawless Mecha Knuckles");
    ASSERT_TRUE(dp_hud_toast_queue_push(one, &long_it) == 1);
    dp_frame lf;
    ASSERT_TRUE(dp_hud_toast_queue_render(one, DP_THEME_MODE_LIGHT, &lf) == 1);
    ASSERT_TRUE(sf.width < lf.width);
    free(one);
  }

  /* Timing: 220ms slide-in, 3200ms dwell, 180ms fade-out, instant under Calm */
  uint8_t ta = 0u;
  int tx = 0;
  ASSERT_TRUE(dp_hud_toast_queue_render(tq, DP_THEME_MODE_DARK, &hframe) == 1);
  ASSERT_TRUE(dp_hud_toast_queue_tick(tq, 100u, DP_MOTION_FULL, &ta, &tx) == 1);
  ASSERT_TRUE(ta > 0u && ta < 255u && tx > 0);
  ASSERT_TRUE(dp_hud_toast_queue_tick(tq, 100u, DP_MOTION_CALM, &ta, &tx) == 1);
  ASSERT_TRUE(ta == 255u && tx == 0);
  ASSERT_TRUE(dp_hud_toast_queue_tick(tq, 300u, DP_MOTION_FULL, &ta, &tx) == 1);
  ASSERT_TRUE(ta == 255u && tx == 0);
  ASSERT_TRUE(dp_hud_toast_queue_tick(tq, 3000u, DP_MOTION_FULL, &ta, &tx) == 1);
  ASSERT_TRUE(ta < 255u && tx == 0); /* 3500ms -> fade-out window */
  ASSERT_TRUE(dp_hud_toast_queue_tick(tq, 200u, DP_MOTION_FULL, &ta, &tx) == 1);
  ASSERT_TRUE(tq->count == DP_HUD_TOAST_QUEUE_MAX - 1); /* popped head at 3600ms */
  free(tq);

  /* 7. Performance HUD Pill renderer (Off / FPS / Detailed desktop & narrow) */
  uint32_t *perf_px = (uint32_t *)calloc((size_t)DP_PERF_HUD_MAX_W * (size_t)DP_PERF_HUD_MAX_H, sizeof(uint32_t));
  ASSERT_TRUE(perf_px != NULL);
  dp_perf_hud_stats pstats;
  memset(&pstats, 0, sizeof pstats);
  pstats.fps = 60.0f;
  pstats.target_fps = 60.0f;
  pstats.frame_ms = 16.6f;
  pstats.audio_skew_pct = 0.1f;
  pstats.speed_pct = 100;
  snprintf(pstats.scale_label, sizeof pstats.scale_label, "2x");

  dp_frame pframe;
  ASSERT_TRUE(dp_hud_render_perf(DP_PERF_HUD_OFF, &pstats, 0, perf_px, DP_PERF_HUD_MAX_W, DP_PERF_HUD_MAX_H, &pframe) == 0);

  ASSERT_TRUE(dp_hud_render_perf(DP_PERF_HUD_FPS, &pstats, 0, perf_px, DP_PERF_HUD_MAX_W, DP_PERF_HUD_MAX_H, &pframe) == 1);
  ASSERT_TRUE(pframe.width == 88 && pframe.height == 26);
  ASSERT_TRUE(perf_px[0] == 0x00000000u); /* notched corner transparent */
  ASSERT_TRUE(((perf_px[2 * 88 + 2] >> 24) & 0xFFu) == 209u); /* 82% DP_TOK_NIGHT scrim */
  int saw_green = 0;
  for (int i = 0; i < pframe.width * pframe.height; i++) {
    if (perf_px[i] == dark->ok) saw_green = 1;
  }
  ASSERT_TRUE(saw_green);

  pstats.fps = 48.0f;
  ASSERT_TRUE(dp_hud_render_perf(DP_PERF_HUD_FPS, &pstats, 0, perf_px, DP_PERF_HUD_MAX_W, DP_PERF_HUD_MAX_H, &pframe) == 1);
  int saw_amber = 0;
  for (int i = 0; i < pframe.width * pframe.height; i++) {
    if (perf_px[i] == dark->warn) saw_amber = 1;
  }
  ASSERT_TRUE(saw_amber);

  pstats.fps = 60.0f;
  ASSERT_TRUE(dp_hud_render_perf(DP_PERF_HUD_DETAILED, &pstats, 0, perf_px, DP_PERF_HUD_MAX_W, DP_PERF_HUD_MAX_H, &pframe) == 1);
  ASSERT_TRUE(pframe.width >= 248 && pframe.width <= DP_PERF_HUD_MAX_W && pframe.height == 26);
  int saw_ink = 0;
  for (int i = 0; i < pframe.width * pframe.height; i++) {
    if (perf_px[i] == dark->ink) saw_ink = 1;
  }
  ASSERT_TRUE(saw_ink);

  ASSERT_TRUE(dp_hud_render_perf(DP_PERF_HUD_DETAILED, &pstats, 1, perf_px, DP_PERF_HUD_MAX_W, DP_PERF_HUD_MAX_H, &pframe) == 1);
  ASSERT_TRUE(pframe.width == 216 && pframe.height == 42);
  free(perf_px);

  dp_achievements_ui_free(ui);
  free(ui);
  free(empty_cg);
  free(cg);
  dp_achievements_free(&reloaded);
  dp_achievements_free(&store);
  printf("achievements tests passed\n");
  return 0;
}

int main(int argc, char **argv) {
  if (argc >= 3 && strcmp(argv[1], "--self-test") == 0) {
    return run_tests(argv[2]);
  }
  fprintf(stderr, "Usage: %s --self-test <dir>\n", argv[0]);
  return 2;
}

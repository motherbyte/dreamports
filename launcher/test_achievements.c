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

  ASSERT_TRUE(DP_ACHIEVEMENT_TOAST_WIDTH == 320 && DP_ACHIEVEMENT_TOAST_HEIGHT == 56);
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

  /* Light toast uses accessible #8a5b00 header text rather than low-contrast bright gold */
  dp_achievements_render_toast("Stage Clear", DP_THEME_MODE_LIGHT, toast_px,
                               DP_ACHIEVEMENT_TOAST_WIDTH, DP_ACHIEVEMENT_TOAST_HEIGHT, &toast_frame);
  int saw_accessible_gold = 0;
  for (int i = 0; i < DP_ACHIEVEMENT_TOAST_WIDTH * DP_ACHIEVEMENT_TOAST_HEIGHT; i++) {
    if (toast_px[i] == (0xFF000000u | (0u << 16) | (91u << 8) | 138u)) saw_accessible_gold = 1;
  }
  ASSERT_TRUE(saw_accessible_gold);

  /* Extended toast supports description line, Beaten emerald accent, Mastered gold accent, and +N overflow */
  dp_achievement_toast_opts topts;
  memset(&topts, 0, sizeof topts);
  topts.title = "Boss Down";
  topts.description = "Defeat the boss without taking damage";
  topts.accent = DP_TOAST_ACCENT_BEATEN;
  topts.overflow_count = 2;
  dp_achievements_render_toast_ex(&topts, DP_THEME_MODE_DARK, toast_px,
                                  DP_ACHIEVEMENT_TOAST_WIDTH, DP_ACHIEVEMENT_TOAST_HEIGHT, &toast_frame);
  ASSERT_TRUE(toast_px[2] == dark->ok);
  ASSERT_TRUE(toast_px[DP_ACHIEVEMENT_TOAST_WIDTH * 2 + 2] == dark->paper);

  topts.accent = DP_TOAST_ACCENT_MASTERED;
  dp_achievements_render_toast_ex(&topts, DP_THEME_MODE_LIGHT, toast_px,
                                  DP_ACHIEVEMENT_TOAST_WIDTH, DP_ACHIEVEMENT_TOAST_HEIGHT, &toast_frame);
  ASSERT_TRUE(toast_px[2] != light->ok && toast_px[2] != 0x00000000u);
  free(toast_px);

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

/*
 * Standalone unit tests for launcher/profile.h and launcher/profile.c.
 *
 * SPDX-License-Identifier: MIT
 */

#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "profile.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#endif

#define ASSERT_TRUE(cond)                                                     \
  do {                                                                        \
    if (!(cond)) {                                                            \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
      return 1;                                                               \
    }                                                                         \
  } while (0)

static int write_raw(const char *path, const uint8_t *data, size_t len) {
  FILE *f = fopen(path, "wb");
  if (!f) return 0;
  size_t wrote = len ? fwrite(data, 1, len, f) : 0;
  fclose(f);
  return wrote == len;
}

static int read_raw(const char *path, uint8_t *buf, size_t max_len, size_t *out_len) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  *out_len = fread(buf, 1, max_len, f);
  fclose(f);
  return 1;
}

static int test_path_resolution(void) {
  char out[DP_PROFILE_PATH_MAX];
  dp_profile_env env = {
    .dreamports_profile = "/env/profile",
    .xdg_data_home = "/xdg/data",
    .home = "/home/player",
    .appdata = "C:\\Users\\player\\AppData\\Roaming",
    .localappdata = "C:\\Users\\player\\AppData\\Local",
  };

  ASSERT_TRUE(dp_profile_resolve_dir_env("/cli/profile", DP_PROFILE_OS_LINUX, &env, out, sizeof out));
  ASSERT_TRUE(strcmp(out, "/cli/profile") == 0);

  ASSERT_TRUE(dp_profile_resolve_dir_env(NULL, DP_PROFILE_OS_LINUX, &env, out, sizeof out));
  ASSERT_TRUE(strcmp(out, "/env/profile") == 0);

  env.dreamports_profile = NULL;
  ASSERT_TRUE(dp_profile_resolve_dir_env(NULL, DP_PROFILE_OS_LINUX, &env, out, sizeof out));
  ASSERT_TRUE(strcmp(out, "/xdg/data/dreamports") == 0);

  env.xdg_data_home = NULL;
  ASSERT_TRUE(dp_profile_resolve_dir_env(NULL, DP_PROFILE_OS_LINUX, &env, out, sizeof out));
  ASSERT_TRUE(strcmp(out, "/home/player/.local/share/dreamports") == 0);

  ASSERT_TRUE(dp_profile_resolve_dir_env(NULL, DP_PROFILE_OS_MACOS, &env, out, sizeof out));
  ASSERT_TRUE(strcmp(out, "/home/player/Library/Application Support/Dreamports") == 0);

  ASSERT_TRUE(dp_profile_resolve_dir_env(NULL, DP_PROFILE_OS_WINDOWS, &env, out, sizeof out));
  ASSERT_TRUE(strcmp(out, "C:\\Users\\player\\AppData\\Roaming\\Dreamports") == 0);

  env.appdata = NULL;
  ASSERT_TRUE(dp_profile_resolve_dir_env(NULL, DP_PROFILE_OS_WINDOWS, &env, out, sizeof out));
  ASSERT_TRUE(strcmp(out, "C:\\Users\\player\\AppData\\Local\\Dreamports") == 0);
  return 0;
}

static int test_extended_profile_features(const char *dir) {
  char err[256];
  char *pdir = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *out_p = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *out_p2 = (char *)malloc(DP_PROFILE_PATH_MAX);
  dp_profile *p = (dp_profile *)calloc(1u, sizeof *p);
  dp_profile *p2 = (dp_profile *)calloc(1u, sizeof *p2);
  ASSERT_TRUE(pdir && out_p && out_p2 && p && p2);

  snprintf(pdir, DP_PROFILE_PATH_MAX, "%s/ext_profile", dir);
  ASSERT_TRUE(dp_profile_init(p, pdir, 1, err, sizeof err));

  /* 1. Extended global settings defaults, clamping, string parsing, and round-trip */
  ASSERT_TRUE(p->settings.menu_sound_volume == 100);
  ASSERT_TRUE(p->settings.display_filter == 0);
  ASSERT_TRUE(p->settings.perf_hud == 0);
  ASSERT_TRUE(p->settings.refresh_hz == 60);
  ASSERT_TRUE(p->settings.stick_deadzone == 22);
  ASSERT_TRUE(p->settings.rumble_level == 2);
  ASSERT_TRUE(p->settings.pad_style_override == 0);
  ASSERT_TRUE(p->settings.touch_mode == 0);
  ASSERT_TRUE(p->settings.touch_haptics == 1);
  ASSERT_TRUE(p->settings.auto_check_updates == 1);
  ASSERT_TRUE(p->settings.game_speed_default == 100);

  p->settings.menu_sound_volume = 65;
  p->settings.display_filter = 2;
  p->settings.perf_hud = 2;
  p->settings.refresh_hz = 120;
  p->settings.stick_deadzone = 15;
  p->settings.rumble_level = 1;
  p->settings.pad_style_override = 2;
  p->settings.touch_mode = 1;
  p->settings.touch_haptics = 2;
  p->settings.auto_check_updates = 0;
  p->settings.game_speed_default = 200;
  ASSERT_TRUE(dp_profile_save_settings(p, err, sizeof err));

  ASSERT_TRUE(dp_profile_init(p2, pdir, 0, err, sizeof err));
  ASSERT_TRUE(dp_profile_load_settings(p2, err, sizeof err));
  ASSERT_TRUE(p2->settings.menu_sound_volume == 65);
  ASSERT_TRUE(p2->settings.display_filter == 2);
  ASSERT_TRUE(p2->settings.perf_hud == 2);
  ASSERT_TRUE(p2->settings.refresh_hz == 120);
  ASSERT_TRUE(p2->settings.stick_deadzone == 15);
  ASSERT_TRUE(p2->settings.rumble_level == 1);
  ASSERT_TRUE(p2->settings.pad_style_override == 2);
  ASSERT_TRUE(p2->settings.touch_mode == 1);
  ASSERT_TRUE(p2->settings.touch_haptics == 2);
  ASSERT_TRUE(p2->settings.auto_check_updates == 0);
  ASSERT_TRUE(p2->settings.game_speed_default == 200);

  /* Forget choices keeps non-site gameplay/hardware settings intact */
  dp_profile_forget_choices(&p2->settings);
  ASSERT_TRUE(p2->settings.stick_deadzone == 15 && p2->settings.display_filter == 2 && p2->settings.refresh_hz == 120);

  /* 2. Play history & favorites */
  dp_history_store hist;
  dp_history_store_init(&hist);
  ASSERT_TRUE(dp_profile_load_history(p, &hist, err, sizeof err));
  ASSERT_TRUE(hist.count == 0u);
  ASSERT_TRUE(dp_profile_record_play(p, "sonic-advance", 120u, 1700000001000ULL));
  ASSERT_TRUE(dp_profile_record_play(p, "sonic-advance", 45u, 1700000005000ULL));
  ASSERT_TRUE(dp_profile_set_favorite(p, "sonic-advance", 1));
  ASSERT_TRUE(dp_profile_set_favorite(p, "zelda-minish", 1));
  ASSERT_TRUE(dp_profile_set_favorite(p, "zelda-minish", 0));
  ASSERT_TRUE(dp_profile_load_history(p, &hist, err, sizeof err));
  const dp_history_entry *he = dp_profile_get_history(&hist, "sonic-advance");
  ASSERT_TRUE(he != NULL);
  ASSERT_TRUE(he->last_played_ms == 1700000005000ULL);
  ASSERT_TRUE(he->play_time_sec == 165u);
  ASSERT_TRUE(he->launches == 2u);
  ASSERT_TRUE(he->favorite == 1);
  const dp_history_entry *he2 = dp_profile_get_history(&hist, "zelda-minish");
  ASSERT_TRUE(he2 != NULL && he2->favorite == 0 && he2->launches == 0u);
  ASSERT_TRUE(dp_profile_get_history(&hist, "missing") == NULL);

  /* Strict history parser rejects NUL bytes and bad column counts */
  const char bad_nul[] = "dp-history-v1\nsonic\0bad\t1\t2\t3\t0\n";
  dp_history_store bad_h;
  dp_history_store_init(&bad_h);
  ASSERT_TRUE(!dp_profile_parse_history_text(&bad_h, bad_nul, sizeof bad_nul - 1u));
  ASSERT_TRUE(!dp_profile_parse_history_text(&bad_h, "dp-history-v1\nsonic\t1\t2\n", 24u));
  dp_history_store_free(&bad_h);
  dp_history_store_free(&hist);

  /* 3. Per-game config (<profile>/games/<game_id>.tsv) with inherit (-1) + >256 unlimited extras */
  dp_game_config gcfg, gcfg2;
  dp_game_config_init(&gcfg, "sonic-advance");
  dp_game_config_init(&gcfg2, "sonic-advance");
  ASSERT_TRUE(dp_profile_load_game_config(p, "sonic-advance", &gcfg, err, sizeof err));
  ASSERT_TRUE(dp_profile_game_config_is_default(&gcfg));
  ASSERT_TRUE(gcfg.display_scale == DP_GAME_CFG_INHERIT && gcfg.display_filter == DP_GAME_CFG_INHERIT &&
              gcfg.volume == DP_GAME_CFG_INHERIT && gcfg.touch_opacity == DP_GAME_CFG_INHERIT &&
              gcfg.touch_mode == DP_GAME_CFG_INHERIT && gcfg.refresh_hz == DP_GAME_CFG_INHERIT);

  gcfg.display_scale = DP_DISPLAY_SCALE_3X;
  gcfg.display_filter = 1;
  gcfg.refresh_hz = 75;
  gcfg.volume = 80;
  gcfg.touch_opacity = 75;
  gcfg.touch_mode = 2;
  for (int i = 0; i < 300; i++) {
    char eid[32];
    snprintf(eid, sizeof eid, "extra-%03d", i);
    ASSERT_TRUE(dp_game_config_set_extra(&gcfg, eid, i & 1));
  }
  ASSERT_TRUE(gcfg.extra_count == 300u);
  ASSERT_TRUE(dp_profile_save_game_config(p, &gcfg, err, sizeof err));
  ASSERT_TRUE(dp_profile_load_game_config(p, "sonic-advance", &gcfg2, err, sizeof err));
  ASSERT_TRUE(gcfg2.display_scale == DP_DISPLAY_SCALE_3X && gcfg2.display_filter == 1 &&
              gcfg2.volume == 80 && gcfg2.touch_opacity == 75 && gcfg2.touch_mode == 2 && gcfg2.refresh_hz == 75);
  ASSERT_TRUE(gcfg2.extra_count == 300u);
  int ev = -1;
  ASSERT_TRUE(dp_game_config_get_extra(&gcfg2, "extra-299", &ev) && ev == 1);
  ASSERT_TRUE(dp_game_config_get_extra(&gcfg2, "extra-298", &ev) && ev == 0);
  /* Per-game extra takes precedence over global settings */
  ASSERT_TRUE(dp_profile_set_extra(&p->settings, "sonic-advance", "extra-299", 0));
  ASSERT_TRUE(dp_profile_resolve_game_extra(p, NULL, "sonic-advance", "extra-299", &ev) && ev == 1);
  ASSERT_TRUE(dp_profile_delete_game_config(p, "sonic-advance", err, sizeof err));
  ASSERT_TRUE(dp_profile_resolve_game_extra(p, NULL, "sonic-advance", "extra-299", &ev) && ev == 0);
  dp_game_config_free(&gcfg2);
  dp_game_config_free(&gcfg);

  /* 4. Per-console touch layout persistence (<profile>/touch/<console_id>.tsv) */
  dp_touch_layout_prefs tl, tl2;
  ASSERT_TRUE(dp_profile_load_touch_layout(p, "gba", &tl, err, sizeof err));
  ASSERT_TRUE(tl.portrait[DP_TOUCH_GRP_DPAD].scale == 100 && tl.landscape[DP_TOUCH_GRP_MENU].dx == 0);
  tl.portrait[DP_TOUCH_GRP_DPAD].dx = 14;
  tl.portrait[DP_TOUCH_GRP_DPAD].dy = -10;
  tl.portrait[DP_TOUCH_GRP_DPAD].scale = 125;
  tl.landscape[DP_TOUCH_GRP_FACE].dx = -22;
  tl.landscape[DP_TOUCH_GRP_FACE].dy = 8;
  tl.landscape[DP_TOUCH_GRP_FACE].scale = 90;
  tl.landscape[DP_TOUCH_GRP_SHOULDERS].scale = 150;
  tl.portrait[DP_TOUCH_GRP_SELECT_START].scale = 75;
  tl.portrait[DP_TOUCH_GRP_MENU].dx = 5;
  ASSERT_TRUE(dp_profile_save_touch_layout(p, "gba", &tl, err, sizeof err));
  ASSERT_TRUE(dp_profile_load_touch_layout(p, "gba", &tl2, err, sizeof err));
  ASSERT_TRUE(memcmp(&tl, &tl2, sizeof tl) == 0);
  ASSERT_TRUE(dp_profile_reset_touch_layout(p, "gba", err, sizeof err));
  ASSERT_TRUE(dp_profile_load_touch_layout(p, "gba", &tl2, err, sizeof err));
  ASSERT_TRUE(tl2.portrait[DP_TOUCH_GRP_DPAD].dx == 0 && tl2.portrait[DP_TOUCH_GRP_DPAD].scale == 100);

  /* 5. Save-State Slots (separate from saves/ .sav files) + Screenshot Capture */
  dp_state_slot_info *slots = (dp_state_slot_info *)calloc(DP_STATE_SLOT_COUNT, sizeof *slots);
  ASSERT_TRUE(slots != NULL);
  ASSERT_TRUE(dp_profile_list_states(p, "sonic-advance", slots));
  for (uint32_t i = 0u; i < DP_STATE_SLOT_COUNT; i++) ASSERT_TRUE(slots[i].exists == 0);

  const uint8_t st_blob[] = { 0xDE, 0xAD, 0xBE, 0xEF, 0x01, 0x02, 0x03, 0x04, 0x05 };
  uint32_t thumb[4 * 3];
  for (int i = 0; i < 12; i++) thumb[i] = 0xFF000000u | (uint32_t)(i * 17) | ((uint32_t)(i * 9) << 8);
  ASSERT_TRUE(dp_profile_save_state(p, "sonic-advance", 2, st_blob, sizeof st_blob,
                                    thumb, 4, 3, 4, 1700000099000ULL, err, sizeof err));
  ASSERT_TRUE(!dp_profile_save_state(p, "sonic-advance", 4, st_blob, sizeof st_blob,
                                     NULL, 0, 0, 0, 0u, err, sizeof err));
  ASSERT_TRUE(dp_profile_list_states(p, "sonic-advance", slots));
  ASSERT_TRUE(slots[2].exists == 1 && slots[2].bytes == sizeof st_blob &&
              slots[2].timestamp_ms == 1700000099000ULL && slots[2].thumb_path[0] != '\0');
  ASSERT_TRUE(strstr(slots[2].thumb_path, "states") != NULL && strstr(slots[2].thumb_path, "saves") == NULL);

  uint8_t *loaded_st = NULL;
  size_t loaded_sz = 0u;
  ASSERT_TRUE(dp_profile_load_state(p, "sonic-advance", 2, &loaded_st, &loaded_sz, err, sizeof err));
  ASSERT_TRUE(loaded_sz == sizeof st_blob && memcmp(loaded_st, st_blob, sizeof st_blob) == 0);
  free(loaded_st);

  /* Verify PNG signature on state thumbnail */
  uint8_t hdr8[8];
  size_t hlen = 0u;
  ASSERT_TRUE(read_raw(slots[2].thumb_path, hdr8, sizeof hdr8, &hlen) && hlen == 8u);
  ASSERT_TRUE(hdr8[0] == 0x89u && hdr8[1] == 'P' && hdr8[2] == 'N' && hdr8[3] == 'G');

  ASSERT_TRUE(dp_profile_delete_state(p, "sonic-advance", 2, err, sizeof err));
  ASSERT_TRUE(dp_profile_list_states(p, "sonic-advance", slots) && slots[2].exists == 0);
  free(slots);

  /* Screenshot capture + same-second collision handling */
  ASSERT_TRUE(dp_profile_save_screenshot(p, "sonic-advance", thumb, 4, 3, 4, out_p, DP_PROFILE_PATH_MAX, err, sizeof err));
  ASSERT_TRUE(dp_profile_save_screenshot(p, "sonic-advance", thumb, 4, 3, 4, out_p2, DP_PROFILE_PATH_MAX, err, sizeof err));
  ASSERT_TRUE(out_p[0] != '\0' && out_p2[0] != '\0' && strcmp(out_p, out_p2) != 0);
  ASSERT_TRUE(strstr(out_p, "screenshots") != NULL);
  ASSERT_TRUE(read_raw(out_p, hdr8, sizeof hdr8, &hlen) && hlen == 8u && hdr8[1] == 'P');
  ASSERT_TRUE(read_raw(out_p2, hdr8, sizeof hdr8, &hlen) && hlen == 8u && hdr8[1] == 'P');

  /* 6. Profile Save Manager: list, backup now, restore latest, export */
  ASSERT_TRUE(dp_profile_save_path(p, "sonic-advance", out_p, DP_PROFILE_PATH_MAX));
  ASSERT_TRUE(dp_profile_save_path(p, "advance-wars", out_p2, DP_PROFILE_PATH_MAX));
  const uint8_t sv_orig[] = { 10, 20, 30, 40, 50 };
  const uint8_t sv_v2[] = { 99, 98, 97, 96, 95, 94 };
  const uint8_t sv_aw[] = { 1, 2, 3 };
  ASSERT_TRUE(write_raw(out_p, sv_orig, sizeof sv_orig));
  ASSERT_TRUE(write_raw(out_p2, sv_aw, sizeof sv_aw));

  char *bak1 = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *bak2 = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *exp_dst = (char *)malloc(DP_PROFILE_PATH_MAX);
  ASSERT_TRUE(bak1 && bak2 && exp_dst);
  ASSERT_TRUE(dp_profile_backup_save_now(p, "sonic-advance", bak1, DP_PROFILE_PATH_MAX, err, sizeof err));
  ASSERT_TRUE(write_raw(out_p, sv_v2, sizeof sv_v2));
  ASSERT_TRUE(dp_profile_backup_save_now(p, "sonic-advance", bak2, DP_PROFILE_PATH_MAX, err, sizeof err));
  ASSERT_TRUE(strcmp(bak1, bak2) != 0);

  dp_save_entry *entries = NULL;
  uint32_t entry_cnt = 0u;
  ASSERT_TRUE(dp_profile_list_saves(p, &entries, &entry_cnt, err, sizeof err));
  ASSERT_TRUE(entry_cnt == 2u);
  ASSERT_TRUE(strcmp(entries[0].game_id, "advance-wars") == 0 && entries[0].bak_count == 0u);
  ASSERT_TRUE(strcmp(entries[1].game_id, "sonic-advance") == 0 && entries[1].bak_count == 2u &&
              entries[1].sav_bytes == sizeof sv_v2 && entries[1].latest_bak_bytes == sizeof sv_v2 &&
              strcmp(entries[1].latest_bak_path, bak2) == 0);
  free(entries);

  /* Overwrite active save with corrupted bytes, then restore latest backup (sv_v2) */
  const uint8_t sv_bad[] = { 0xFF };
  ASSERT_TRUE(write_raw(out_p, sv_bad, sizeof sv_bad));
  ASSERT_TRUE(dp_profile_restore_latest_backup(p, "sonic-advance", err, sizeof err));
  uint8_t rbuf[16];
  size_t rlen = 0u;
  ASSERT_TRUE(read_raw(out_p, rbuf, sizeof rbuf, &rlen) && rlen == sizeof sv_v2 &&
              memcmp(rbuf, sv_v2, sizeof sv_v2) == 0);

  /* Export save atomically to external destination */
  snprintf(exp_dst, DP_PROFILE_PATH_MAX, "%s/exported_sonic.sav", dir);
  ASSERT_TRUE(dp_profile_export_save(p, "sonic-advance", exp_dst, err, sizeof err));
  ASSERT_TRUE(read_raw(exp_dst, rbuf, sizeof rbuf, &rlen) && rlen == sizeof sv_v2 &&
              memcmp(rbuf, sv_v2, sizeof sv_v2) == 0);

  free(exp_dst);
  free(bak2);
  free(bak1);
  free(p2);
  free(p);
  free(out_p2);
  free(out_p);
  free(pdir);
  return 0;
}

static int run_tests(const char *dir) {
  ASSERT_TRUE(test_path_resolution() == 0);

  char err[256];
  char *pdir = (char *)malloc(4096u);
  char *legacy = (char *)malloc(4096u);
  char *settings_tmp = (char *)malloc(4112u);
  char *sp = (char *)malloc(4096u);
  char *window_path = (char *)malloc(4112u);
  char *game_sav = (char *)malloc(4096u);
  dp_profile *p = (dp_profile *)calloc(1u, sizeof *p);
  dp_profile *p2 = (dp_profile *)calloc(1u, sizeof *p2);
  dp_save_guard *guard = (dp_save_guard *)calloc(1u, sizeof *guard);
  ASSERT_TRUE(pdir && legacy && settings_tmp && sp && window_path && game_sav && p && p2 && guard);

  snprintf(pdir, 4096u, "%s/profile_root", dir);
  snprintf(legacy, 4096u, "%s/legacy_copies.tsv", dir);

  ASSERT_TRUE(dp_profile_init(p, pdir, 1, err, sizeof err));

#ifndef _WIN32
  struct stat st;
  ASSERT_TRUE(stat(p->dir, &st) == 0 && S_ISDIR(st.st_mode));
  ASSERT_TRUE((st.st_mode & 0777) == 0700);
  ASSERT_TRUE(stat(p->saves_dir, &st) == 0 && S_ISDIR(st.st_mode));
  ASSERT_TRUE((st.st_mode & 0777) == 0700);
#endif

  /* Save path sanitization prevents escaping saves_dir */
  ASSERT_TRUE(dp_profile_save_path(p, "../sonic/advance", sp, 4096u));
  ASSERT_TRUE(strstr(sp, p->saves_dir) == sp);
  ASSERT_TRUE(strstr(sp + strlen(p->saves_dir), "..") == NULL || strstr(sp, "___sonic_advance.sav") != NULL);

  /* Settings persistence + leftover .tmp ignored + unknown future key preservation */
  snprintf(settings_tmp, 4112u, "%s.tmp", p->settings_path);
  const char *garbage_tmp = "dp-settings-v1\nvolume\t0.1\n";
  ASSERT_TRUE(write_raw(settings_tmp, (const uint8_t *)garbage_tmp, strlen(garbage_tmp)));

  const char *seed_settings =
    "dp-settings-v1\n"
    "name\tPlayer One\n"
    "volume\t0.625000\n"
    "muted\t1\n"
    "window_scale\t3\n"
    "integer_scale\t1\n"
    "theme\tdark\n"
    "extra.sonic-advance.widescreen\t1\n"
    "future_key\tfuture\\tvalue\n";
  ASSERT_TRUE(write_raw(p->settings_path, (const uint8_t *)seed_settings, strlen(seed_settings)));

  ASSERT_TRUE(dp_profile_load_settings(p, err, sizeof err));
  ASSERT_TRUE(strcmp(p->settings.name, "Player One") == 0);
  ASSERT_TRUE(fabsf(p->settings.volume - 0.625f) < 1e-5f);
  ASSERT_TRUE(p->settings.muted == 1);
  ASSERT_TRUE(p->settings.window_scale == 3);
  ASSERT_TRUE(p->settings.integer_scale == 1);
  ASSERT_TRUE(strcmp(p->settings.theme, "dark") == 0);

  int exv = 0;
  ASSERT_TRUE(dp_profile_get_extra(&p->settings, "sonic-advance", "widescreen", &exv) && exv == 1);
  ASSERT_TRUE(dp_profile_set_extra(&p->settings, "other-game", "palette", 1));
  p->settings.volume = 0.75f;
  p->settings.muted = 0;
  ASSERT_TRUE(dp_profile_save_settings(p, err, sizeof err));

  FILE *leftover = fopen(settings_tmp, "rb");
  ASSERT_TRUE(leftover == NULL);

  ASSERT_TRUE(dp_profile_init(p2, pdir, 0, err, sizeof err));
  ASSERT_TRUE(dp_profile_load_settings(p2, err, sizeof err));
  ASSERT_TRUE(fabsf(p2->settings.volume - 0.75f) < 1e-5f);
  ASSERT_TRUE(p2->settings.muted == 0);
  ASSERT_TRUE(p2->settings.unknown_count == 1u);
  ASSERT_TRUE(strcmp(p2->settings.unknown[0].key, "future_key") == 0);
  ASSERT_TRUE(strcmp(p2->settings.unknown[0].value, "future\tvalue") == 0);
  ASSERT_TRUE(dp_profile_get_extra(&p2->settings, "sonic-advance", "widescreen", &exv) && exv == 1);
  ASSERT_TRUE(dp_profile_get_extra(&p2->settings, "other-game", "palette", &exv) && exv == 1);

  /* how the window stood is kept in a file of its own, and a spoiled one only means it isn't known */
  dp_window_place kept, back;
  ASSERT_TRUE(!dp_profile_load_window(p, &back) && back.width == 0 && !back.has_place);
  memset(&kept, 0, sizeof kept);
  ASSERT_TRUE(!dp_profile_save_window(p, &kept));
  kept = (dp_window_place){ 1280, 760, 1, -1900, 40, 1, 0 };
  ASSERT_TRUE(dp_profile_save_window(p, &kept) && dp_profile_load_window(p, &back));
  ASSERT_TRUE(memcmp(&kept, &back, sizeof back) == 0);
  kept = (dp_window_place){ 900, 700, 0, 0, 0, 0, 1 };
  ASSERT_TRUE(dp_profile_save_window(p, &kept) && dp_profile_load_window(p, &back));
  ASSERT_TRUE(memcmp(&kept, &back, sizeof back) == 0);
  snprintf(window_path, 4112u, "%s/window.tsv", pdir);
  static const char *const spoiled[] = {
    "", "dp-window-v1\n", "dp-window-v2\nsize\t900\t700\n", "dp-window-v1\nsize\t0\t700\n",
    "dp-window-v1\nsize\t900\t-700\nplace\t1\t2\n", "dp-window-v1\nsize\t99999999\t700\nfull_screen\n"
  };
  for (size_t i = 0; i < sizeof spoiled / sizeof spoiled[0]; i++) {
    ASSERT_TRUE(write_raw(window_path, (const uint8_t *)spoiled[i], strlen(spoiled[i])));
    ASSERT_TRUE(!dp_profile_load_window(p, &back) && back.width == 0 && !back.has_place && !back.fullscreen);
  }
  const char *far_off = "dp-window-v1\nsize\t900\t700\nplace\t-99999999\t2\n";
  ASSERT_TRUE(write_raw(window_path, (const uint8_t *)far_off, strlen(far_off)));
  ASSERT_TRUE(dp_profile_load_window(p, &back) && back.width == 900 && !back.has_place);

  /* Legacy copies.tsv migration only writes if destination is absent */
  const char *leg_txt = "dp-copies-v1\nsonic-advance\tmain\t0123456789012345678901234567890123456789\tUSA\t/roms/sa.gba\n";
  ASSERT_TRUE(write_raw(legacy, (const uint8_t *)leg_txt, strlen(leg_txt)));
  ASSERT_TRUE(dp_profile_migrate_legacy_copies(p2, legacy, err, sizeof err));
  uint8_t cbuf[512];
  size_t clen = 0;
  ASSERT_TRUE(read_raw(p2->copies_path, cbuf, sizeof cbuf - 1u, &clen));
  cbuf[clen] = '\0';
  ASSERT_TRUE(strstr((const char *)cbuf, "sonic-advance") != NULL);

  /* External-modification .sav.bak guard */
  ASSERT_TRUE(dp_profile_save_path(p2, "synthetic", game_sav, 4096u));
  const uint8_t sav1[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  ASSERT_TRUE(write_raw(game_sav, sav1, sizeof sav1));

  dp_save_guard_init(guard, game_sav);
  ASSERT_TRUE(dp_save_guard_check_external(guard, err, sizeof err));
  ASSERT_TRUE(guard->backup_created == 0u);

  /* Our own write updates snapshot and produces no .bak */
  const uint8_t sav2[8] = {1, 2, 3, 4, 9, 9, 9, 9};
  ASSERT_TRUE(write_raw(game_sav, sav2, sizeof sav2));
  dp_save_guard_on_write(sav2, sizeof sav2, guard);
  ASSERT_TRUE(dp_save_guard_check_external(guard, err, sizeof err));
  ASSERT_TRUE(guard->backup_created == 0u);

  /* External modification preserves displaced file into .sav.bak before overwriting */
#ifdef _WIN32
  Sleep(25);
#endif
  const uint8_t sav_ext[8] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF, 0x11, 0x22};
  ASSERT_TRUE(write_raw(game_sav, sav_ext, sizeof sav_ext));
  ASSERT_TRUE(dp_save_guard_check_external(guard, err, sizeof err));
  ASSERT_TRUE(guard->backup_created == 1u);

  uint8_t bak_buf[16];
  size_t bak_len = 0;
  ASSERT_TRUE(read_raw(guard->bak_path, bak_buf, sizeof bak_buf, &bak_len));
  ASSERT_TRUE(bak_len == sizeof sav_ext);
  ASSERT_TRUE(memcmp(bak_buf, sav_ext, sizeof sav_ext) == 0);

  free(guard);
  free(p2);
  free(p);
  free(game_sav);
  free(window_path);
  free(sp);
  free(settings_tmp);
  free(legacy);
  free(pdir);

  ASSERT_TRUE(test_extended_profile_features(dir) == 0);

  printf("profile tests passed\n");
  return 0;
}

int main(int argc, char **argv) {
  if (argc >= 3 && strcmp(argv[1], "--self-test") == 0) {
    return run_tests(argv[2]);
  }
  fprintf(stderr, "Usage: %s --self-test <dir>\n", argv[0]);
  return 2;
}

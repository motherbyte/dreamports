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

static int run_tests(const char *dir) {
  ASSERT_TRUE(test_path_resolution() == 0);

  char pdir[4096], legacy[4096], settings_tmp[4112], err[256];
  snprintf(pdir, sizeof pdir, "%s/profile_root", dir);
  snprintf(legacy, sizeof legacy, "%s/legacy_copies.tsv", dir);

  dp_profile p;
  ASSERT_TRUE(dp_profile_init(&p, pdir, 1, err, sizeof err));

#ifndef _WIN32
  struct stat st;
  ASSERT_TRUE(stat(p.dir, &st) == 0 && S_ISDIR(st.st_mode));
  ASSERT_TRUE((st.st_mode & 0777) == 0700);
  ASSERT_TRUE(stat(p.saves_dir, &st) == 0 && S_ISDIR(st.st_mode));
  ASSERT_TRUE((st.st_mode & 0777) == 0700);
#endif

  /* Save path sanitization prevents escaping saves_dir */
  char sp[4096];
  ASSERT_TRUE(dp_profile_save_path(&p, "../sonic/advance", sp, sizeof sp));
  ASSERT_TRUE(strstr(sp, p.saves_dir) == sp);
  ASSERT_TRUE(strstr(sp + strlen(p.saves_dir), "..") == NULL || strstr(sp, "___sonic_advance.sav") != NULL);

  /* Settings persistence + leftover .tmp ignored + unknown future key preservation */
  snprintf(settings_tmp, sizeof settings_tmp, "%s.tmp", p.settings_path);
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
  ASSERT_TRUE(write_raw(p.settings_path, (const uint8_t *)seed_settings, strlen(seed_settings)));

  ASSERT_TRUE(dp_profile_load_settings(&p, err, sizeof err));
  ASSERT_TRUE(strcmp(p.settings.name, "Player One") == 0);
  ASSERT_TRUE(fabsf(p.settings.volume - 0.625f) < 1e-5f);
  ASSERT_TRUE(p.settings.muted == 1);
  ASSERT_TRUE(p.settings.window_scale == 3);
  ASSERT_TRUE(p.settings.integer_scale == 1);
  ASSERT_TRUE(strcmp(p.settings.theme, "dark") == 0);

  int exv = 0;
  ASSERT_TRUE(dp_profile_get_extra(&p.settings, "sonic-advance", "widescreen", &exv) && exv == 1);
  ASSERT_TRUE(dp_profile_set_extra(&p.settings, "other-game", "palette", 1));
  p.settings.volume = 0.75f;
  p.settings.muted = 0;
  ASSERT_TRUE(dp_profile_save_settings(&p, err, sizeof err));

  FILE *leftover = fopen(settings_tmp, "rb");
  ASSERT_TRUE(leftover == NULL);

  dp_profile p2;
  ASSERT_TRUE(dp_profile_init(&p2, pdir, 0, err, sizeof err));
  ASSERT_TRUE(dp_profile_load_settings(&p2, err, sizeof err));
  ASSERT_TRUE(fabsf(p2.settings.volume - 0.75f) < 1e-5f);
  ASSERT_TRUE(p2.settings.muted == 0);
  ASSERT_TRUE(p2.settings.unknown_count == 1u);
  ASSERT_TRUE(strcmp(p2.settings.unknown[0].key, "future_key") == 0);
  ASSERT_TRUE(strcmp(p2.settings.unknown[0].value, "future\tvalue") == 0);
  ASSERT_TRUE(dp_profile_get_extra(&p2.settings, "sonic-advance", "widescreen", &exv) && exv == 1);
  ASSERT_TRUE(dp_profile_get_extra(&p2.settings, "other-game", "palette", &exv) && exv == 1);

  /* how the window stood is kept in a file of its own, and a spoiled one only means it isn't known */
  dp_window_place kept, back;
  ASSERT_TRUE(!dp_profile_load_window(&p, &back) && back.width == 0 && !back.has_place);
  memset(&kept, 0, sizeof kept);
  ASSERT_TRUE(!dp_profile_save_window(&p, &kept));
  kept = (dp_window_place){ 1280, 760, 1, -1900, 40, 1, 0 };
  ASSERT_TRUE(dp_profile_save_window(&p, &kept) && dp_profile_load_window(&p, &back));
  ASSERT_TRUE(memcmp(&kept, &back, sizeof back) == 0);
  kept = (dp_window_place){ 900, 700, 0, 0, 0, 0, 1 };
  ASSERT_TRUE(dp_profile_save_window(&p, &kept) && dp_profile_load_window(&p, &back));
  ASSERT_TRUE(memcmp(&kept, &back, sizeof back) == 0);
  char window_path[4096 + 16];
  snprintf(window_path, sizeof window_path, "%s/window.tsv", pdir);
  static const char *const spoiled[] = {
    "", "dp-window-v1\n", "dp-window-v2\nsize\t900\t700\n", "dp-window-v1\nsize\t0\t700\n",
    "dp-window-v1\nsize\t900\t-700\nplace\t1\t2\n", "dp-window-v1\nsize\t99999999\t700\nfull_screen\n"
  };
  for (size_t i = 0; i < sizeof spoiled / sizeof spoiled[0]; i++) {
    ASSERT_TRUE(write_raw(window_path, (const uint8_t *)spoiled[i], strlen(spoiled[i])));
    ASSERT_TRUE(!dp_profile_load_window(&p, &back) && back.width == 0 && !back.has_place && !back.fullscreen);
  }
  const char *far_off = "dp-window-v1\nsize\t900\t700\nplace\t-99999999\t2\n";
  ASSERT_TRUE(write_raw(window_path, (const uint8_t *)far_off, strlen(far_off)));
  ASSERT_TRUE(dp_profile_load_window(&p, &back) && back.width == 900 && !back.has_place);

  /* Legacy copies.tsv migration only writes if destination is absent */
  const char *leg_txt = "dp-copies-v1\nsonic-advance\tmain\t0123456789012345678901234567890123456789\tUSA\t/roms/sa.gba\n";
  ASSERT_TRUE(write_raw(legacy, (const uint8_t *)leg_txt, strlen(leg_txt)));
  ASSERT_TRUE(dp_profile_migrate_legacy_copies(&p2, legacy, err, sizeof err));
  uint8_t cbuf[512];
  size_t clen = 0;
  ASSERT_TRUE(read_raw(p2.copies_path, cbuf, sizeof cbuf - 1u, &clen));
  cbuf[clen] = '\0';
  ASSERT_TRUE(strstr((const char *)cbuf, "sonic-advance") != NULL);

  /* External-modification .sav.bak guard */
  char game_sav[4096];
  ASSERT_TRUE(dp_profile_save_path(&p2, "synthetic", game_sav, sizeof game_sav));
  const uint8_t sav1[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  ASSERT_TRUE(write_raw(game_sav, sav1, sizeof sav1));

  dp_save_guard guard;
  dp_save_guard_init(&guard, game_sav);
  ASSERT_TRUE(dp_save_guard_check_external(&guard, err, sizeof err));
  ASSERT_TRUE(guard.backup_created == 0u);

  /* Our own write updates snapshot and produces no .bak */
  const uint8_t sav2[8] = {1, 2, 3, 4, 9, 9, 9, 9};
  ASSERT_TRUE(write_raw(game_sav, sav2, sizeof sav2));
  dp_save_guard_on_write(sav2, sizeof sav2, &guard);
  ASSERT_TRUE(dp_save_guard_check_external(&guard, err, sizeof err));
  ASSERT_TRUE(guard.backup_created == 0u);

  /* External modification preserves displaced file into .sav.bak before overwriting */
#ifdef _WIN32
  Sleep(25);
#endif
  const uint8_t sav_ext[8] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF, 0x11, 0x22};
  ASSERT_TRUE(write_raw(game_sav, sav_ext, sizeof sav_ext));
  ASSERT_TRUE(dp_save_guard_check_external(&guard, err, sizeof err));
  ASSERT_TRUE(guard.backup_created == 1u);

  uint8_t bak_buf[16];
  size_t bak_len = 0;
  ASSERT_TRUE(read_raw(guard.bak_path, bak_buf, sizeof bak_buf, &bak_len));
  ASSERT_TRUE(bak_len == sizeof sav_ext);
  ASSERT_TRUE(memcmp(bak_buf, sav_ext, sizeof sav_ext) == 0);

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

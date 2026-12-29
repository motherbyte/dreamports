/*
 * Standalone unit, security, and UI tests for launcher/profile_archive.h/.c and
 * launcher/settings_ui.h/.c. Zero SDL3 headers; MIT licensed.
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "achievements.h"
#include "controls.h"
#include "disc_hash.h"
#include "media.h"
#include "profile.h"
#include "profile_archive.h"
#include "settings_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#define CHECK(cond, msg)                                                      \
  do {                                                                        \
    if (!(cond)) {                                                            \
      fprintf(stderr, "FAIL %s:%d: %s (%s)\n", __FILE__, __LINE__, #cond, msg); \
      return 1;                                                               \
    }                                                                         \
  } while (0)

static int mk_dir(const char *path) {
#ifdef _WIN32
  return _mkdir(path) == 0 || _mkdir(path) != 0;
#else
  return mkdir(path, 0700) == 0;
#endif
}

static int write_bytes(const char *path, const void *data, size_t len) {
  FILE *f = fopen(path, "wb");
  if (!f) return 0;
  size_t wrote = len > 0u ? fwrite(data, 1u, len, f) : 0u;
  int ok = (wrote == len) && (fflush(f) == 0);
  if (fclose(f) != 0) ok = 0;
  return ok;
}

static int read_bytes(const char *path, uint8_t **out_buf, size_t *out_len) {
  *out_buf = NULL;
  *out_len = 0u;
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return 0;
  }
  long sz = ftell(f);
  if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) {
    fclose(f);
    return 0;
  }
  size_t len = (size_t)sz;
  uint8_t *buf = (uint8_t *)malloc(len > 0u ? len : 1u);
  if (!buf) {
    fclose(f);
    return 0;
  }
  size_t got = len > 0u ? fread(buf, 1u, len, f) : 0u;
  fclose(f);
  if (got != len) {
    free(buf);
    return 0;
  }
  *out_buf = buf;
  *out_len = len;
  return 1;
}

static int buf_contains_ascii(const uint8_t *buf, size_t len, const char *needle) {
  size_t nlen = strlen(needle);
  if (nlen == 0u || len < nlen) return 0;
  for (size_t i = 0u; i + nlen <= len; i++) {
    if (memcmp(buf + i, needle, nlen) == 0) return 1;
  }
  return 0;
}

static void put16be(uint8_t *p, uint16_t v) {
  p[0] = (uint8_t)(v >> 8);
  p[1] = (uint8_t)(v & 0xFFu);
}

static void put32be(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)((v >> 16) & 0xFFu);
  p[2] = (uint8_t)((v >> 8) & 0xFFu);
  p[3] = (uint8_t)(v & 0xFFu);
}

typedef struct raw_entry_spec {
  const uint8_t *path;
  size_t path_len;
  const uint8_t *data;
  size_t data_len;
  uint32_t claimed_data_len;
} raw_entry_spec;

static int write_synthetic_archive(
  const char *out_path,
  const char *magic,
  uint32_t version,
  uint32_t header_count,
  const raw_entry_spec *specs,
  size_t spec_count,
  int trailing_garbage
) {
  size_t cap = 4096u;
  for (size_t i = 0u; i < spec_count; i++) cap += specs[i].path_len + specs[i].data_len + 16u;
  uint8_t *buf = (uint8_t *)malloc(cap);
  if (!buf) return 0;

  size_t pos = 0u;
  memcpy(buf + pos, magic, 8u);
  pos += 8u;
  put32be(buf + pos, version);
  pos += 4u;
  put32be(buf + pos, header_count);
  pos += 4u;

  for (size_t i = 0u; i < spec_count; i++) {
    put16be(buf + pos, (uint16_t)specs[i].path_len);
    pos += 2u;
    uint32_t clen = specs[i].claimed_data_len ? specs[i].claimed_data_len : (uint32_t)specs[i].data_len;
    put32be(buf + pos, clen);
    pos += 4u;
    if (specs[i].path_len > 0u) {
      memcpy(buf + pos, specs[i].path, specs[i].path_len);
      pos += specs[i].path_len;
    }
    if (specs[i].data_len > 0u) {
      memcpy(buf + pos, specs[i].data, specs[i].data_len);
      pos += specs[i].data_len;
    }
  }
  if (trailing_garbage) buf[pos++] = 0x5Au;

  dp_sha1_ctx ctx;
  dp_sha1_init(&ctx);
  dp_sha1_update(&ctx, buf, pos);
  char hex[41];
  dp_sha1_final_hex(&ctx, hex);
  memcpy(buf + pos, hex, 40u);
  pos += 40u;

  int ok = write_bytes(out_path, buf, pos);
  free(buf);
  return ok;
}

static int test_path_allowlist(void) {
  CHECK(dp_profile_archive_path_valid("settings.tsv") == 1, "settings.tsv allowed");
  CHECK(dp_profile_archive_path_valid("controls.tsv") == 1, "controls.tsv allowed");
  CHECK(dp_profile_archive_path_valid("achievements.jsonl") == 1, "achievements.jsonl allowed");
  CHECK(dp_profile_archive_path_valid("history.tsv") == 1, "history.tsv allowed");
  CHECK(dp_profile_archive_path_valid("saves/a.sav") == 1, "single-char game id allowed");
  CHECK(dp_profile_archive_path_valid("saves/sonic-advance.sav") == 1, "sonic-advance save allowed");

  CHECK(dp_profile_archive_path_valid("copies.tsv") == 0, "copies.tsv excluded");
  CHECK(dp_profile_archive_path_valid("window.tsv") == 0, "window.tsv, which is this computer's, excluded");
  CHECK(dp_profile_archive_path_valid("saves/sonic-advance.sav.bak") == 0, "backup excluded");
  CHECK(dp_profile_archive_path_valid("settings.tsv.tmp") == 0, "tmp excluded");
  CHECK(dp_profile_archive_path_valid("token.txt") == 0, "token excluded");
  CHECK(dp_profile_archive_path_valid("../evil.sav") == 0, "parent escape rejected");
  CHECK(dp_profile_archive_path_valid("saves/../../evil") == 0, "nested escape rejected");
  CHECK(dp_profile_archive_path_valid("saves/bad..id.sav") == 0, "double dot rejected");
  CHECK(dp_profile_archive_path_valid("saves\\foo.sav") == 0, "backslash rejected");
  CHECK(dp_profile_archive_path_valid("/etc/passwd") == 0, "absolute rejected");
  CHECK(dp_profile_archive_path_valid("saves/.sav") == 0, "empty game_id rejected");
  CHECK(dp_profile_archive_path_valid("saves/Upper.sav") == 0, "uppercase rejected");
  return 0;
}

static int test_round_trip_and_privacy(const char *root) {
  int rc = 1;
  char src_dir[1024], dst_dir[1024], arch1[1024], arch2[1024], err[256];
  snprintf(src_dir, sizeof src_dir, "%s/src_prof", root);
  snprintf(dst_dir, sizeof dst_dir, "%s/dst_prof", root);
  snprintf(arch1, sizeof arch1, "%s/out1.dpprofile", root);
  snprintf(arch2, sizeof arch2, "%s/out2.dpprofile", root);

  dp_profile *src = (dp_profile *)calloc(1u, sizeof *src);
  dp_profile *dst = (dp_profile *)calloc(1u, sizeof *dst);
  dp_controls_store *cs = (dp_controls_store *)calloc(1u, sizeof *cs);
  dp_controls_store *dst_cs = (dp_controls_store *)calloc(1u, sizeof *dst_cs);
  uint8_t *raw1 = NULL, *raw2 = NULL;
  if (!src || !dst || !cs || !dst_cs) goto out;

  if (!dp_profile_init(src, src_dir, 1, err, sizeof err)) goto out;
  src->settings.volume = 0.70f;
  src->settings.muted = 1;
  src->settings.integer_scale = 1;
  snprintf(src->settings.theme, sizeof src->settings.theme, "dark");
  if (!dp_profile_set_extra(&src->settings, "sonic-advance", "widescreen", 1)) goto out;
  if (!dp_profile_save_settings(src, err, sizeof err)) goto out;

  dp_controls_store_init(cs);
  dp_console_controls cc;
  dp_controls_resolve(cs, "gba", "Game Boy Advance", NULL, 0u, &cc);
  if (!dp_controls_rebind_key(cs, &cc, 0u, DP_KEY_K, NULL, 0u)) goto out;
  if (!dp_controls_save(cs, src->controls_path, err, sizeof err)) goto out;

  dp_achievements_store ach;
  dp_achievements_init(&ach, src->achievements_path);
  if (dp_achievements_merge_unlock(&ach, "sonic-advance", "first-ring", 1000LL, err, sizeof err) != 1 ||
      dp_achievements_merge_unlock(&ach, "ghosts-n-goblins", "stage-1", 2500LL, err, sizeof err) != 1) {
    dp_achievements_free(&ach);
    goto out;
  }
  dp_achievements_free(&ach);

  char *save1 = (char *)malloc(DP_PROFILE_PATH_MAX + 64u);
  char *save2 = (char *)malloc(DP_PROFILE_PATH_MAX + 64u);
  char *bak_p = (char *)malloc(DP_PROFILE_PATH_MAX + 64u);
  char *tmp_p = (char *)malloc(DP_PROFILE_PATH_MAX + 64u);
  char *tok_p = (char *)malloc(DP_PROFILE_PATH_MAX + 64u);
  if (!save1 || !save2 || !bak_p || !tmp_p || !tok_p) {
    free(save1); free(save2); free(bak_p); free(tmp_p); free(tok_p);
    goto out;
  }
  if (!dp_profile_save_path(src, "sonic-advance", save1, DP_PROFILE_PATH_MAX + 64u) ||
      !dp_profile_save_path(src, "ghosts-n-goblins", save2, DP_PROFILE_PATH_MAX + 64u)) {
    free(save1); free(save2); free(bak_p); free(tmp_p); free(tok_p);
    goto out;
  }
  const uint8_t sv1[] = { 0x53, 0x41, 0x56, 0x31, 0xAA, 0xBB };
  const uint8_t sv2[] = { 0x47, 0x4E, 0x47, 0x32 };
  if (!write_bytes(save1, sv1, sizeof sv1) || !write_bytes(save2, sv2, sizeof sv2)) {
    free(save1); free(save2); free(bak_p); free(tmp_p); free(tok_p);
    goto out;
  }

  /* Sensitive / non-portable files that MUST NEVER appear in exported bytes */
  const char *secret_copies = "/home/alice/secret-rom.gba\tsonic\tsha1\n";
  const char *secret_bak = "OLD_BACKUP_SECRET";
  const char *secret_tmp = "TEMP_SECRET_DATA";
  const char *secret_tok = "AUTH_SECRET_TOKEN_XYZ";
  snprintf(bak_p, DP_PROFILE_PATH_MAX + 64u, "%s/sonic-advance.sav.bak", src->saves_dir);
  snprintf(tmp_p, DP_PROFILE_PATH_MAX + 64u, "%s.tmp", src->settings_path);
  snprintf(tok_p, DP_PROFILE_PATH_MAX + 64u, "%s/token.txt", src->dir);
  int wrote_secrets = write_bytes(src->copies_path, secret_copies, strlen(secret_copies)) &&
                      write_bytes(bak_p, secret_bak, strlen(secret_bak)) &&
                      write_bytes(tmp_p, secret_tmp, strlen(secret_tmp)) &&
                      write_bytes(tok_p, secret_tok, strlen(secret_tok));
  free(save1); free(save2); free(bak_p); free(tmp_p); free(tok_p);
  if (!wrote_secrets) goto out;

#ifndef _WIN32
  char outside_p[1024];
  char *symlink_save = (char *)malloc(DP_PROFILE_PATH_MAX + 64u);
  if (!symlink_save) goto out;
  snprintf(outside_p, sizeof outside_p, "%s/outside.bin", root);
  snprintf(symlink_save, DP_PROFILE_PATH_MAX + 64u, "%s/sym-escape.sav", src->saves_dir);
  int sym_ok = write_bytes(outside_p, "OUTSIDE_SYMLINK_SECRET", 22u) && symlink(outside_p, symlink_save) == 0;
  free(symlink_save);
  if (!sym_ok) goto out;
#endif

  uint32_t st_saves = 0u, st_ach = 0u;
  dp_profile_archive_stats(src, &st_saves, &st_ach);
  if (st_saves != 2u || st_ach != 2u) goto out;

  dp_profile_archive_summary exp_sum;
  if (!dp_profile_export(src, arch1, &exp_sum, err, sizeof err)) goto out;
  if (exp_sum.save_count != 2u || exp_sum.achievement_count != 2u ||
      exp_sum.has_settings != 1 || exp_sum.has_controls != 1 || exp_sum.has_achievements != 1) goto out;

#ifndef _WIN32
  struct stat st;
  if (stat(arch1, &st) != 0 || (st.st_mode & 0777) != 0600) goto out;
#endif

  size_t len1 = 0u, len2 = 0u;
  if (!read_bytes(arch1, &raw1, &len1)) goto out;
  if (buf_contains_ascii(raw1, len1, "/home/alice/secret-rom.gba") ||
      buf_contains_ascii(raw1, len1, "copies.tsv") ||
      buf_contains_ascii(raw1, len1, "OLD_BACKUP_SECRET") ||
      buf_contains_ascii(raw1, len1, "TEMP_SECRET_DATA") ||
      buf_contains_ascii(raw1, len1, "AUTH_SECRET_TOKEN_XYZ")) goto out;
#ifndef _WIN32
  if (buf_contains_ascii(raw1, len1, "OUTSIDE_SYMLINK_SECRET") ||
      buf_contains_ascii(raw1, len1, "sym-escape.sav")) goto out;
#endif

  if (!dp_profile_init(dst, dst_dir, 0, err, sizeof err)) goto out;
  dp_profile_archive_summary imp_sum;
  if (!dp_profile_import(dst, arch1, &imp_sum, err, sizeof err)) goto out;
  if (imp_sum.save_count != 2u || imp_sum.achievement_added != 2u || imp_sum.backup_count != 0u) goto out;

  FILE *no_copies = fopen(dst->copies_path, "rb");
  if (no_copies != NULL) {
    fclose(no_copies);
    goto out;
  }

  if (!dp_profile_load_settings(dst, err, sizeof err)) goto out;
  if (dst->settings.muted != 1 || dst->settings.integer_scale != 1 || strcmp(dst->settings.theme, "dark") != 0) goto out;
  int ex_on = 0;
  if (!dp_profile_get_extra(&dst->settings, "sonic-advance", "widescreen", &ex_on) || ex_on != 1) goto out;

  dp_controls_store_init(dst_cs);
  if (!dp_controls_load(dst_cs, dst->controls_path, err, sizeof err)) goto out;
  dp_console_controls dst_cc;
  dp_controls_resolve(dst_cs, "gba", "Game Boy Advance", NULL, 0u, &dst_cc);
  if (dst_cc.buttons[0].key != DP_KEY_K) goto out;

  dp_profile_archive_summary exp2;
  if (!dp_profile_export(dst, arch2, &exp2, err, sizeof err)) goto out;
  if (!read_bytes(arch2, &raw2, &len2)) goto out;
  if (len1 != len2 || memcmp(raw1, raw2, len1) != 0) goto out;

  rc = 0;
out:
  free(raw1);
  free(raw2);
  free(dst_cs);
  free(cs);
  free(dst);
  free(src);
  if (rc != 0) fprintf(stderr, "FAIL in test_round_trip_and_privacy\n");
  return rc;
}

static int test_non_destructive_merge(const char *root) {
  int rc = 1;
  char arch[1024], merge_dir[1024], err[256];
  snprintf(arch, sizeof arch, "%s/out1.dpprofile", root);
  snprintf(merge_dir, sizeof merge_dir, "%s/merge_prof", root);

  dp_profile *mp = (dp_profile *)calloc(1u, sizeof *mp);
  uint8_t *buf = NULL;
  if (!mp) goto out;
  if (!dp_profile_init(mp, merge_dir, 1, err, sizeof err)) goto out;
  const char *local_copies = "/home/bob/bob.gba\tsonic\tabcd\n";
  if (!write_bytes(mp->copies_path, local_copies, strlen(local_copies))) goto out;

  char s1[1024], s2[1024], s3[1024];
  char s1_bak[1040], s2_bak[1040];
  if (!dp_profile_save_path(mp, "sonic-advance", s1, sizeof s1) ||
      !dp_profile_save_path(mp, "ghosts-n-goblins", s2, sizeof s2) ||
      !dp_profile_save_path(mp, "local-only", s3, sizeof s3)) goto out;
  snprintf(s1_bak, sizeof s1_bak, "%s.bak", s1);
  snprintf(s2_bak, sizeof s2_bak, "%s.bak", s2);

  const uint8_t local_sv1[] = { 0x99, 0x88, 0x77 };
  const uint8_t same_sv2[] = { 0x47, 0x4E, 0x47, 0x32 };
  const uint8_t local_only[] = { 0x01, 0x02 };
  if (!write_bytes(s1, local_sv1, sizeof local_sv1) ||
      !write_bytes(s2, same_sv2, sizeof same_sv2) ||
      !write_bytes(s3, local_only, sizeof local_only)) goto out;

  dp_achievements_store ach;
  dp_achievements_init(&ach, mp->achievements_path);
  /* Later timestamp (2000) for first-ring should be updated to imported earlier timestamp (1000). */
  if (dp_achievements_merge_unlock(&ach, "sonic-advance", "first-ring", 2000LL, err, sizeof err) != 1 ||
      dp_achievements_merge_unlock(&ach, "sonic-advance", "local-trophy", 1500LL, err, sizeof err) != 1) {
    dp_achievements_free(&ach);
    goto out;
  }
  dp_achievements_free(&ach);

  dp_profile_archive_summary sum;
  if (!dp_profile_import(mp, arch, &sum, err, sizeof err)) goto out;
  if (sum.backup_count != 1u || sum.achievement_added != 2u) goto out;

  size_t blen = 0u;
  if (!read_bytes(mp->copies_path, &buf, &blen) || blen != strlen(local_copies) ||
      memcmp(buf, local_copies, blen) != 0) goto out;
  free(buf); buf = NULL;

  if (!read_bytes(s1_bak, &buf, &blen) || blen != sizeof local_sv1 ||
      memcmp(buf, local_sv1, blen) != 0) goto out;
  free(buf); buf = NULL;

  FILE *f_no_bak = fopen(s2_bak, "rb");
  if (f_no_bak != NULL) {
    fclose(f_no_bak);
    goto out;
  }

  if (!read_bytes(s3, &buf, &blen) || blen != sizeof local_only ||
      memcmp(buf, local_only, blen) != 0) goto out;
  free(buf); buf = NULL;

  dp_achievements_store merged_ach;
  dp_achievements_init(&merged_ach, mp->achievements_path);
  if (!dp_achievements_load(&merged_ach, mp->achievements_path, err, sizeof err)) {
    dp_achievements_free(&merged_ach);
    goto out;
  }
  int64_t ts = 0;
  if (!dp_achievements_earned_at(&merged_ach, "sonic-advance", "first-ring", &ts) || ts != 1000LL ||
      !dp_achievements_earned_at(&merged_ach, "sonic-advance", "local-trophy", &ts) || ts != 1500LL ||
      !dp_achievements_earned_at(&merged_ach, "ghosts-n-goblins", "stage-1", &ts) || ts != 2500LL) {
    dp_achievements_free(&merged_ach);
    goto out;
  }
  dp_achievements_free(&merged_ach);
  rc = 0;
out:
  free(buf);
  free(mp);
  if (rc != 0) fprintf(stderr, "FAIL in test_non_destructive_merge\n");
  return rc;
}

static int check_sentinel_untouched(const char *set_p, const char *sav_p) {
  uint8_t *buf = NULL;
  size_t len = 0u;
  CHECK(read_bytes(set_p, &buf, &len) && len == 26u && memcmp(buf, "dp-settings-v1\nvolume\t0.5\n", 26u) == 0,
        "sentinel settings untouched");
  free(buf);
  CHECK(read_bytes(sav_p, &buf, &len) && len == 8u && memcmp(buf, "SENTINEL", 8u) == 0,
        "sentinel save untouched");
  free(buf);
  return 0;
}

static int test_repeat_backups_and_local_settings(const char *root) {
  int rc = 1;
  char arch[1024], prof_dir[1024], err[256];
  snprintf(arch, sizeof arch, "%s/out1.dpprofile", root);
  snprintf(prof_dir, sizeof prof_dir, "%s/repeat_prof", root);

  dp_profile *p = (dp_profile *)calloc(1u, sizeof *p);
  uint8_t *buf = NULL;
  if (!p) goto out;
  if (!dp_profile_init(p, prof_dir, 1, err, sizeof err)) goto out;

  /* Machine-local display and server keys should survive importing settings.tsv over an existing profile. */
  p->settings.window_scale = 4;
  p->settings.integer_scale = 0;
  p->settings.display_scale = DP_DISPLAY_SCALE_FIT;
  snprintf(p->settings.theme, sizeof p->settings.theme, "light");
  snprintf(p->settings.server_url, sizeof p->settings.server_url, "https://local-sync.example");
  snprintf(p->settings.releases_url, sizeof p->settings.releases_url, "https://local-rel.example/dist");
  if (!dp_profile_save_settings(p, err, sizeof err)) goto out;

  char sav1[1024];
  char bak0[1040];
  char bak1[1040];
  char set_bak[DP_PROFILE_PATH_MAX + 16u];
  if (!dp_profile_save_path(p, "sonic-advance", sav1, sizeof sav1)) goto out;
  snprintf(bak0, sizeof bak0, "%s.bak", sav1);
  snprintf(bak1, sizeof bak1, "%s.bak.1", sav1);
  snprintf(set_bak, sizeof set_bak, "%s.bak", p->settings_path);

  const uint8_t local_a[] = { 0x11, 0x22, 0x33 };
  const uint8_t local_b[] = { 0x44, 0x55, 0x66, 0x77 };
  if (!write_bytes(sav1, local_a, sizeof local_a)) goto out;

  dp_profile_archive_summary sum1;
  if (!dp_profile_import(p, arch, &sum1, err, sizeof err)) goto out;
  if (sum1.backup_count != 1u) goto out;

  /* Verify settings.tsv.bak was written and machine-local keys were preserved while portable theme updated. */
  size_t blen = 0u;
  if (!read_bytes(set_bak, &buf, &blen) || !buf_contains_ascii(buf, blen, "local-sync.example")) goto out;
  free(buf); buf = NULL;

  if (!dp_profile_load_settings(p, err, sizeof err)) goto out;
  if (p->settings.window_scale != 4 || p->settings.integer_scale != 0 ||
      p->settings.display_scale != DP_DISPLAY_SCALE_FIT ||
      strcmp(p->settings.server_url, "https://local-sync.example") != 0 ||
      strcmp(p->settings.releases_url, "https://local-rel.example/dist") != 0 ||
      strcmp(p->settings.theme, "dark") != 0) {
    goto out;
  }

  /* Modify local save again and re-import: first .sav.bak must stay intact and second goes to .sav.bak.1. */
  if (!write_bytes(sav1, local_b, sizeof local_b)) goto out;
  dp_profile_archive_summary sum2;
  if (!dp_profile_import(p, arch, &sum2, err, sizeof err)) goto out;
  if (sum2.backup_count != 1u) goto out;

  if (!read_bytes(bak0, &buf, &blen) || blen != sizeof local_a || memcmp(buf, local_a, blen) != 0) goto out;
  free(buf); buf = NULL;
  if (!read_bytes(bak1, &buf, &blen) || blen != sizeof local_b || memcmp(buf, local_b, blen) != 0) goto out;
  free(buf); buf = NULL;

  rc = 0;
out:
  free(buf);
  free(p);
  if (rc != 0) fprintf(stderr, "FAIL in test_repeat_backups_and_local_settings\n");
  return rc;
}

static int test_adversarial_validation(const char *root) {
  int rc = 1;
  char arch[1024], adv_dir[1024], bad[1024], err[256];
  snprintf(arch, sizeof arch, "%s/out1.dpprofile", root);
  snprintf(adv_dir, sizeof adv_dir, "%s/adv_prof", root);
  snprintf(bad, sizeof bad, "%s/bad.dpprofile", root);

  dp_profile *adv = (dp_profile *)calloc(1u, sizeof *adv);
  uint8_t *valid = NULL;
  if (!adv) goto out;
  if (!dp_profile_init(adv, adv_dir, 1, err, sizeof err)) goto out;
  char sent_sav[DP_PROFILE_PATH_MAX + 64u];
  if (!dp_profile_save_path(adv, "sonic-advance", sent_sav, sizeof sent_sav)) goto out;
  if (!write_bytes(adv->settings_path, "dp-settings-v1\nvolume\t0.5\n", 26u) ||
      !write_bytes(sent_sav, "SENTINEL", 8u)) goto out;

  size_t vlen = 0u;
  if (!read_bytes(arch, &valid, &vlen) || vlen <= 64u) goto out;

  /* 1. Truncated */
  if (!write_bytes(bad, valid, vlen - 1u) ||
      dp_profile_import(adv, bad, NULL, err, sizeof err) ||
      check_sentinel_untouched(adv->settings_path, sent_sav) != 0) goto out;

  /* 2. Flipped byte -> SHA-1 mismatch */
  valid[20] ^= 0xFFu;
  if (!write_bytes(bad, valid, vlen)) goto out;
  valid[20] ^= 0xFFu;
  if (dp_profile_import(adv, bad, NULL, err, sizeof err) ||
      check_sentinel_untouched(adv->settings_path, sent_sav) != 0) goto out;

  /* 3. Bad magic, bad version, oversized claim */
  const uint8_t dummy[] = { 1, 2, 3 };
  raw_entry_spec good_ent = { (const uint8_t *)"saves/a.sav", 11u, dummy, 3u, 0u };
  if (!write_synthetic_archive(bad, "EVILPROF", 1u, 1u, &good_ent, 1u, 0) ||
      dp_profile_import(adv, bad, NULL, err, sizeof err)) goto out;
  if (!write_synthetic_archive(bad, DP_PROFILE_ARCHIVE_MAGIC, 99u, 1u, &good_ent, 1u, 0) ||
      dp_profile_import(adv, bad, NULL, err, sizeof err)) goto out;

  raw_entry_spec oversized = { (const uint8_t *)"saves/a.sav", 11u, dummy, 3u, 32u * 1024u * 1024u };
  if (!write_synthetic_archive(bad, DP_PROFILE_ARCHIVE_MAGIC, 1u, 1u, &oversized, 1u, 0) ||
      dp_profile_import(adv, bad, NULL, err, sizeof err)) goto out;

  /* 4. Traversal, disallowed paths, NUL in path, duplicate entry, trailing garbage */
  const char *bad_paths[] = {
    "../evil.sav",
    "saves/../../evil",
    "saves/bad..id.sav",
    "saves\\foo.sav",
    "copies.tsv"
  };
  for (size_t i = 0u; i < sizeof bad_paths / sizeof bad_paths[0]; i++) {
    raw_entry_spec sp = { (const uint8_t *)bad_paths[i], strlen(bad_paths[i]), dummy, 3u, 0u };
    if (!write_synthetic_archive(bad, DP_PROFILE_ARCHIVE_MAGIC, 1u, 1u, &sp, 1u, 0) ||
        dp_profile_import(adv, bad, NULL, err, sizeof err) ||
        check_sentinel_untouched(adv->settings_path, sent_sav) != 0) goto out;
  }

  const uint8_t nul_path[] = { 's','a','v','e','s','/','a','\0','b','.','s','a','v' };
  raw_entry_spec nul_sp = { nul_path, sizeof nul_path, dummy, 3u, 0u };
  if (!write_synthetic_archive(bad, DP_PROFILE_ARCHIVE_MAGIC, 1u, 1u, &nul_sp, 1u, 0) ||
      dp_profile_import(adv, bad, NULL, err, sizeof err)) goto out;

  raw_entry_spec dup_sp[2] = { good_ent, good_ent };
  if (!write_synthetic_archive(bad, DP_PROFILE_ARCHIVE_MAGIC, 1u, 2u, dup_sp, 2u, 0) ||
      dp_profile_import(adv, bad, NULL, err, sizeof err)) goto out;

  if (!write_synthetic_archive(bad, DP_PROFILE_ARCHIVE_MAGIC, 1u, 1u, &good_ent, 1u, 1) ||
      dp_profile_import(adv, bad, NULL, err, sizeof err)) goto out;

  /* 5. Corrupt settings or achievements payload rejected pre-flight */
  const char *bad_ach = "{\"game\":\"BAD_ID\",\"id\":\"a\",\"timestamp\":1}\n";
  raw_entry_spec bad_ach_pair[2] = {
    { (const uint8_t *)"achievements.jsonl", 18u, (const uint8_t *)bad_ach, strlen(bad_ach), 0u },
    { (const uint8_t *)"saves/sonic-advance.sav", 23u, (const uint8_t *)"NEW_BAD", 7u, 0u }
  };
  if (!write_synthetic_archive(bad, DP_PROFILE_ARCHIVE_MAGIC, 1u, 2u, bad_ach_pair, 2u, 0) ||
      dp_profile_import(adv, bad, NULL, err, sizeof err) ||
      check_sentinel_untouched(adv->settings_path, sent_sav) != 0) goto out;

#ifndef _WIN32
  char ext_target[1024], sym_dst[DP_PROFILE_PATH_MAX + 64u];
  snprintf(ext_target, sizeof ext_target, "%s/ext_target.bin", root);
  snprintf(sym_dst, sizeof sym_dst, "%s/symtest.sav", adv->saves_dir);
  if (!write_bytes(ext_target, "KEEP_EXT", 8u) || symlink(ext_target, sym_dst) != 0) goto out;
  raw_entry_spec sym_ent = { (const uint8_t *)"saves/symtest.sav", 17u, (const uint8_t *)"PWND", 4u, 0u };
  if (!write_synthetic_archive(bad, DP_PROFILE_ARCHIVE_MAGIC, 1u, 1u, &sym_ent, 1u, 0) ||
      dp_profile_import(adv, bad, NULL, err, sizeof err)) goto out;
  uint8_t *ebuf = NULL;
  size_t elen = 0u;
  if (!read_bytes(ext_target, &ebuf, &elen) || elen != 8u || memcmp(ebuf, "KEEP_EXT", 8u) != 0) {
    free(ebuf);
    goto out;
  }
  free(ebuf);
#endif

  rc = 0;
out:
  free(valid);
  free(adv);
  if (rc != 0) fprintf(stderr, "FAIL in test_adversarial_validation\n");
  return rc;
}

static int test_settings_ui(void) {
  const dp_theme_palette *light = dp_theme_palette_for(DP_THEME_MODE_LIGHT);
  const dp_theme_palette *dark = dp_theme_palette_for(DP_THEME_MODE_DARK);

  dp_settings_ui *ui = (dp_settings_ui *)malloc(sizeof *ui);
  CHECK(ui != NULL, "alloc settings_ui");
  dp_settings_ui_init(ui);

  dp_settings_view view = {
    .volume = 0.80f,
    .muted = 0,
    .integer_scale = 1,
    .save_count = 2u,
    .achievement_count = 5u,
    .drag_hover = 1
  };
  dp_frame f_light, f_dark;
  dp_settings_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_settings_ui_render(ui, &view, &f_light);
  CHECK(f_light.width == DP_SETTINGS_UI_WIDTH && f_light.height == DP_SETTINGS_UI_HEIGHT, "light size");
  int last_px = f_light.width * f_light.height - 1;
  CHECK(f_light.pixels[last_px] == light->page, "light background");
  uint32_t light_px0 = f_light.pixels[0];

  dp_settings_ui_set_theme(ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_settings_ui_render(ui, &view, &f_dark);
  CHECK(f_dark.pixels[last_px] == dark->page, "dark background");
  CHECK(f_dark.pixels[0] != light_px0, "light vs dark pixels differ");

  CHECK(dp_settings_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_MENU_SOUNDS_TOGGLE,
        "row 0 menu sounds");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE, "move row 1 theme");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_THEME, "row 1 theme");
  /* past motion, early Dreamports, transition and the logo's pose and colour */
  for (int r = 0; r < 6; r++) {
    CHECK(dp_settings_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE, "advance to sound volume");
  }
  CHECK(dp_settings_ui_step_input(ui, DP_UI_LEFT, -1, -1, 0) == DP_SETTINGS_ACT_VOLUME_DOWN, "vol down");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_VOLUME_UP, "vol up");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE, "move mute row");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_MUTE_TOGGLE, "mute toggle");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE, "move full screen row");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_FULLSCREEN_TOGGLE, "full screen toggle");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_FULLSCREEN_TOGGLE, "full screen sideways");
  /* where the launcher always fills the screen, there's no such row: up and down go past it, and the box is shorter */
  int with_row = dp_settings_ui_scroll_pixels(ui, 100000) ? ui->scroll_px : 0;
  dp_settings_ui_set_can_fullscreen(ui, 0);
  (void)dp_settings_ui_scroll_pixels(ui, 100000);
  CHECK(with_row - ui->scroll_px >= 40, "the page is a row shorter without it");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_UP, -1, -1, 0) == DP_SETTINGS_ACT_NONE &&
        dp_settings_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_MUTE_TOGGLE, "up from there is mute");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE &&
        dp_settings_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_SCALE_TOGGLE, "and down from it is past it");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_UP, -1, -1, 0) == DP_SETTINGS_ACT_NONE &&
        dp_settings_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_MUTE_TOGGLE, "back up past it too");
  dp_settings_ui_set_can_fullscreen(ui, 1);
  CHECK(dp_settings_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE &&
        dp_settings_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_FULLSCREEN_TOGGLE, "and here it's back");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE, "move scale row");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_SCALE_TOGGLE, "scale toggle");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE, "move button opacity row");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_LEFT, -1, -1, 0) == DP_SETTINGS_ACT_TOUCH_OPACITY_DOWN, "opacity down");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE, "move controls row");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_CONTROLS, "controls");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE, "move forget row");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_FORGET_CHOICES, "forget choices");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE, "move privacy row");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_PRIVACY, "your privacy");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_THEME, -1, -1, 0) == DP_SETTINGS_ACT_THEME, "M theme shortcut");
  CHECK(dp_settings_ui_step_input(ui, DP_UI_BACK, -1, -1, 0) == DP_SETTINGS_ACT_BACK, "back shortcut");
  CHECK(dp_settings_ui_step_input(ui, 0u, 42, 376, 1) == DP_SETTINGS_ACT_BACK, "mouse back click");

  free(ui);
  return 0;
}

static int test_history_archive_and_png_roundtrip(const char *root) {
  char err[256];
  char p1_dir[1024], p2_dir[1024], arch_a[1024], arch_b[1024], png_p[1024], bad_arch[1024];
  snprintf(p1_dir, sizeof p1_dir, "%s/hist_p1", root);
  snprintf(p2_dir, sizeof p2_dir, "%s/hist_p2", root);
  snprintf(arch_a, sizeof arch_a, "%s/hist_a.dpprofile", root);
  snprintf(arch_b, sizeof arch_b, "%s/hist_b.dpprofile", root);
  snprintf(png_p, sizeof png_p, "%s/roundtrip.png", root);
  snprintf(bad_arch, sizeof bad_arch, "%s/bad_hist.dpprofile", root);

  dp_profile *p1 = (dp_profile *)calloc(1u, sizeof *p1);
  dp_profile *p2 = (dp_profile *)calloc(1u, sizeof *p2);
  CHECK(p1 && p2, "alloc profiles for history test");
  CHECK(dp_profile_init(p1, p1_dir, 1, err, sizeof err), "init p1");
  CHECK(dp_profile_init(p2, p2_dir, 1, err, sizeof err), "init p2");

  CHECK(dp_profile_record_play(p1, "sonic-advance", 300u, 1700000100000ULL), "record sonic play p1");
  CHECK(dp_profile_set_favorite(p1, "sonic-advance", 1), "fav sonic p1");
  CHECK(dp_profile_record_play(p1, "advance-wars", 60u, 1700000050000ULL), "record aw play p1");

  /* Export p1 -> arch_a, import into empty p2, export -> arch_b: deterministic byte-identical! */
  CHECK(dp_profile_export(p1, arch_a, NULL, err, sizeof err), "export p1 with history");
  CHECK(dp_profile_import(p2, arch_a, NULL, err, sizeof err), "import into p2");
  CHECK(dp_profile_export(p2, arch_b, NULL, err, sizeof err), "re-export p2");
  uint8_t *ba = NULL, *bb = NULL;
  size_t la = 0u, lb = 0u;
  CHECK(read_bytes(arch_a, &ba, &la) && read_bytes(arch_b, &bb, &lb), "read archives");
  CHECK(la == lb && memcmp(ba, bb, la) == 0, "history archive round-trip is deterministic");
  free(ba);
  free(bb);

  /* Non-destructive merge: p2 adds local play time & a new game, re-import arch_a keeps max & union */
  CHECK(dp_profile_record_play(p2, "sonic-advance", 200u, 1700000200000ULL), "extra play on p2");
  CHECK(dp_profile_record_play(p2, "local-game", 90u, 1700000300000ULL), "local game on p2");
  CHECK(dp_profile_import(p2, arch_a, NULL, err, sizeof err), "re-import arch_a into p2");
  dp_history_store hs;
  dp_history_store_init(&hs);
  CHECK(dp_profile_load_history(p2, &hs, err, sizeof err), "load merged history");
  const dp_history_entry *es = dp_profile_get_history(&hs, "sonic-advance");
  const dp_history_entry *el = dp_profile_get_history(&hs, "local-game");
  CHECK(es && es->play_time_sec == 500u && es->launches == 2u && es->last_played_ms == 1700000200000ULL && es->favorite == 1,
        "history merge keeps max stats and favorite");
  CHECK(el && el->play_time_sec == 90u && el->launches == 1u, "history merge preserves local-only game");
  dp_history_store_free(&hs);

  /* Corrupt history.tsv in archive fails pre-flight validation */
  const char *bad_h = "dp-history-v1\nsonic-advance\tnot-a-number\t1\t1\t0\n";
  raw_entry_spec bh = { (const uint8_t *)"history.tsv", 11u, (const uint8_t *)bad_h, strlen(bad_h), 0u };
  CHECK(write_synthetic_archive(bad_arch, DP_PROFILE_ARCHIVE_MAGIC, 1u, 1u, &bh, 1u, 0), "write bad hist archive");
  CHECK(!dp_profile_import(p2, bad_arch, NULL, err, sizeof err), "corrupt history.tsv rejected pre-flight");

  /* PNG writer round-trip with dp_media_load_png_file: small strided image + >65535B multi-block image */
  {
    const int w = 7, h = 5, stride = 11;
    uint32_t src_px[5 * 11];
    memset(src_px, 0xCC, sizeof src_px);
    for (int y = 0; y < h; y++) {
      for (int x = 0; x < w; x++) {
        uint8_t r = (uint8_t)(x * 37);
        uint8_t g = (uint8_t)(y * 51);
        uint8_t b = (uint8_t)((x + y) * 23);
        uint8_t a = (uint8_t)((x == 0) ? 0u : ((y == 2) ? 128u : 255u));
        src_px[y * stride + x] = ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | r;
      }
    }
    CHECK(dp_media_write_png(png_p, src_px, w, h, stride, err, sizeof err), "dp_media_write_png small strided");
    dp_media_frame dec;
    CHECK(dp_media_load_png_file(png_p, &dec, err, sizeof err), "dp_media_load_png_file small strided");
    CHECK(dec.width == w && dec.height == h && dec.pixels != NULL, "decoded small dimensions");
    for (int y = 0; y < h; y++) {
      for (int x = 0; x < w; x++) {
        CHECK(dec.pixels[y * w + x] == src_px[y * stride + x], "small PNG pixel exact match");
      }
    }
    dp_media_frame_free(&dec);
  }
  {
    /* 160x120 = 76,920 raw scanline bytes (> 65535 stored-block boundary, exercises 2 deflate blocks) */
    const int w = 160, h = 120;
    uint32_t *big = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    CHECK(big != NULL, "alloc big PNG buffer");
    for (int y = 0; y < h; y++) {
      for (int x = 0; x < w; x++) {
        uint8_t r = (uint8_t)((x * 3 + y) & 0xFF);
        uint8_t g = (uint8_t)((y * 5 + 17) & 0xFF);
        uint8_t b = (uint8_t)(((x ^ y) * 7) & 0xFF);
        big[y * w + x] = 0xFF000000u | ((uint32_t)b << 16) | ((uint32_t)g << 8) | r;
      }
    }
    CHECK(dp_media_write_png(png_p, big, w, h, w, err, sizeof err), "dp_media_write_png multi-block");
    dp_media_frame dec;
    CHECK(dp_media_load_png_file(png_p, &dec, err, sizeof err), "dp_media_load_png_file multi-block");
    CHECK(dec.width == w && dec.height == h &&
          memcmp(dec.pixels, big, (size_t)w * (size_t)h * sizeof(uint32_t)) == 0,
          "multi-block PNG exact pixel round-trip");
    dp_media_frame_free(&dec);

    /* Screenshot + Save-State thumbnail PNGs written by profile.c decode bit-for-bit via dp_media_load_png_file */
    char shot_path[1024];
    CHECK(dp_profile_save_screenshot(p1, "sonic-advance", big, w, h, w, shot_path, sizeof shot_path, err, sizeof err),
          "save screenshot");
    CHECK(dp_media_load_png_file(shot_path, &dec, err, sizeof err), "decode saved screenshot PNG");
    CHECK(dec.width == w && dec.height == h &&
          memcmp(dec.pixels, big, (size_t)w * (size_t)h * sizeof(uint32_t)) == 0,
          "saved screenshot PNG pixel exact match");
    dp_media_frame_free(&dec);

    const uint8_t sblob[4] = { 1, 2, 3, 4 };
    CHECK(dp_profile_save_state(p1, "sonic-advance", 0, sblob, sizeof sblob, big, w, h, w, 12345ULL, err, sizeof err),
          "save state with thumb");
    dp_state_slot_info *slots = (dp_state_slot_info *)calloc(DP_STATE_SLOT_COUNT, sizeof *slots);
    CHECK(slots != NULL && dp_profile_list_states(p1, "sonic-advance", slots) && slots[0].thumb_path[0],
          "list saved state thumb");
    CHECK(dp_media_load_png_file(slots[0].thumb_path, &dec, err, sizeof err), "decode state thumb PNG");
    CHECK(dec.width == w && dec.height == h &&
          memcmp(dec.pixels, big, (size_t)w * (size_t)h * sizeof(uint32_t)) == 0,
          "state thumbnail PNG pixel exact match");
    dp_media_frame_free(&dec);
    free(slots);
    free(big);
  }

  free(p2);
  free(p1);
  return 0;
}

int main(int argc, char **argv) {
  if (test_path_allowlist() != 0) return 1;
  if (test_settings_ui() != 0) return 1;

  if (argc >= 3 && strcmp(argv[1], "--self-test") == 0) {
    (void)mk_dir(argv[2]);
    if (test_round_trip_and_privacy(argv[2]) != 0) return 1;
    if (test_non_destructive_merge(argv[2]) != 0) return 1;
    if (test_repeat_backups_and_local_settings(argv[2]) != 0) return 1;
    if (test_adversarial_validation(argv[2]) != 0) return 1;
    if (test_history_archive_and_png_roundtrip(argv[2]) != 0) return 1;
  }

  printf("profile archive tests passed\n");
  return 0;
}

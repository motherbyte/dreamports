/*
 * Standalone unit tests and disc-image hashing helper for launcher/disc_hash.c,
 * launcher/copies.c, and launcher/setup_ui.c.
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "copies.h"
#include "disc_hash.h"
#include "setup_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <sys/utime.h>
#else
#include <utime.h>
#endif

#define ASSERT_TRUE(cond)                                                     \
  do {                                                                        \
    if (!(cond)) {                                                            \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
      return 1;                                                               \
    }                                                                         \
  } while (0)

static int write_bytes(const char *path, const uint8_t *data, size_t len) {
  FILE *f = fopen(path, "wb");
  if (!f) return 0;
  size_t wrote = len ? fwrite(data, 1, len, f) : 0;
  fclose(f);
  return wrote == len;
}

static int sha1_buf_hex(const uint8_t *data, size_t len, char out_hex[41]) {
  dp_sha1_ctx ctx;
  dp_sha1_init(&ctx);
  if (len) dp_sha1_update(&ctx, data, len);
  dp_sha1_final_hex(&ctx, out_hex);
  return 1;
}

static int test_sha1_vectors(void) {
  char hex[41];
  sha1_buf_hex((const uint8_t *)"", 0, hex);
  ASSERT_TRUE(strcmp(hex, "da39a3ee5e6b4b0d3255bfef95601890afd80709") == 0);

  sha1_buf_hex((const uint8_t *)"abc", 3, hex);
  ASSERT_TRUE(strcmp(hex, "a9993e364706816aba3e25717850c26c9cd0d89d") == 0);

  const char *v3 = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  dp_sha1_ctx ctx;
  dp_sha1_init(&ctx);
  for (size_t i = 0; v3[i]; i += 7) {
    size_t chunk = strlen(v3 + i);
    if (chunk > 7) chunk = 7;
    dp_sha1_update(&ctx, (const uint8_t *)(v3 + i), chunk);
  }
  dp_sha1_final_hex(&ctx, hex);
  ASSERT_TRUE(strcmp(hex, "84983e441c3bd26ebaae4aa1f95129e5e54670f1") == 0);
  return 0;
}

/* Writes `path` and dates it `at`, so a test can change what's in a file without its size or date showing it. */
static int write_dated(const char *path, const uint8_t *data, size_t len, time_t at) {
  if (!write_bytes(path, data, len)) return 0;
#ifdef _WIN32
  struct _utimbuf times = {at, at};
  return _utime(path, &times) == 0;
#else
  struct utimbuf times = {at, at};
  return utime(path, &times) == 0;
#endif
}

static int read_text(const char *path, char *out, size_t out_size) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  size_t n = fread(out, 1, out_size - 1u, f);
  fclose(f);
  out[n] = '\0';
  return 1;
}

/* A store of one line. A backslash in the copy's path is written twice, as the store writes it: on Windows they part its folders. */
static int write_store(const char *path, const char *game, const char *sha1, const char *copy, const char *size_and_mark) {
  char kept[4096], text[8192];
  size_t len = 0u;
  for (const char *p = copy; *p; p++) {
    if (len + 3u > sizeof kept) return 0;
    if (*p == '\\') kept[len++] = '\\';
    kept[len++] = *p;
  }
  kept[len] = '\0';
  int n = snprintf(text, sizeof text, "dp-copies-v1\n%s\tmain\t%s\tUSA\t%s%s\n", game, sha1, kept, size_and_mark);
  return n > 0 && (size_t)n < sizeof text && write_bytes(path, (const uint8_t *)text, (size_t)n);
}

/* A remembered copy is read whole once, and again only when its size or its date has changed. */
static int test_read_once(const char *dir) {
  char p_copy[1024], p_store[1024], p_cue[1024], p_one[1024], p_two[1024], text[4096], tail[128], err[256];
  snprintf(p_copy, sizeof p_copy, "%s/once.gba", dir);
  snprintf(p_store, sizeof p_store, "%s/once.tsv", dir);
  snprintf(p_cue, sizeof p_cue, "%s/once.cue", dir);
  snprintf(p_one, sizeof p_one, "%s/once-1.bin", dir);
  snprintf(p_two, sizeof p_two, "%s/once-2.bin", dir);
  const uint8_t right[16] = {'R', 'I', 'G', 'H', 'T', 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
  const uint8_t wrong[16] = {'W', 'R', 'O', 'N', 'G', 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
  char right_sha1[41], wrong_sha1[41], mark[DP_IMAGE_MARK_SIZE], other[DP_IMAGE_MARK_SIZE];
  sha1_buf_hex(right, sizeof right, right_sha1);
  sha1_buf_hex(wrong, sizeof wrong, wrong_sha1);
  const time_t old = time(NULL) - 100;

  dp_copy_version vers[1] = {{"USA", right_sha1, "ONCE", "ONCE", sizeof right}};
  dp_copy_slot slot = {"main", "Once", DP_COPY_CARTRIDGE, 1, ".gba", 32u, vers, 1u};
  dp_module_info info;
  memset(&info, 0, sizeof info);
  info.game_id = "once";
  info.copy_count = 1u;
  info.copies = &slot;

  /* No mark for a file that isn't there, or for one written a moment ago */
  ASSERT_TRUE(!dp_image_mark(p_copy, 0, mark) && mark[0] == '\0');
  ASSERT_TRUE(write_bytes(p_copy, right, sizeof right));
  ASSERT_TRUE(!dp_image_mark(p_copy, 0, mark) && mark[0] == '\0');

  /* A line from before marks: the copy is read, and what was read goes in the store */
  ASSERT_TRUE(write_dated(p_copy, right, sizeof right, old));
  ASSERT_TRUE(dp_image_mark(p_copy, 0, mark));
  ASSERT_TRUE(write_store(p_store, "once", right_sha1, p_copy, ""));
  dp_copies_state *st = (dp_copies_state *)calloc(1u, sizeof *st);
  ASSERT_TRUE(st != NULL);
  dp_copies_init(st, &info, p_store);
  ASSERT_TRUE(dp_copies_load_remembered(st, err, sizeof err) && dp_copies_ready(st));
  ASSERT_TRUE(strcmp(st->slots[0].mark, mark) == 0);
  snprintf(tail, sizeof tail, "\t16\t%s\n", mark);
  ASSERT_TRUE(read_text(p_store, text, sizeof text) && strstr(text, tail) != NULL);

  /* The store's mark is enough: this file holds other bytes, and nothing in this run has read it */
  char p_kept[1024];
  snprintf(p_kept, sizeof p_kept, "%s/kept.gba", dir);
  ASSERT_TRUE(write_dated(p_kept, wrong, sizeof wrong, old));
  ASSERT_TRUE(dp_image_mark(p_kept, 0, mark));
  snprintf(tail, sizeof tail, "\t16\t%s", mark);
  ASSERT_TRUE(write_store(p_store, "once", right_sha1, p_kept, tail));
  dp_copies_init(st, &info, p_store);
  ASSERT_TRUE(dp_copies_load_remembered(st, err, sizeof err) && dp_copies_ready(st));
  ASSERT_TRUE(st->slots[0].size_bytes == 16u && strcmp(st->slots[0].sha1, right_sha1) == 0);

  /* With another date it's read, found changed, and said so */
  ASSERT_TRUE(write_dated(p_kept, wrong, sizeof wrong, old + 10));
  dp_copies_init(st, &info, p_store);
  ASSERT_TRUE(dp_copies_load_remembered(st, err, sizeof err) && !dp_copies_ready(st));
  ASSERT_TRUE(st->slots[0].missing_saved && strstr(st->slots[0].status, "changed") != NULL);
  ASSERT_TRUE(read_text(p_store, text, sizeof text) && strstr(text, wrong_sha1) != NULL && strstr(text, right_sha1) == NULL);

  /* A copy that no longer fits isn't read at every start either, but is once it changes again */
  ASSERT_TRUE(write_dated(p_kept, right, sizeof right, old + 10));
  dp_copies_init(st, &info, p_store);
  ASSERT_TRUE(dp_copies_load_remembered(st, err, sizeof err) && !dp_copies_ready(st));
  ASSERT_TRUE(write_dated(p_kept, right, sizeof right, old + 20));
  dp_copies_init(st, &info, p_store);
  ASSERT_TRUE(dp_copies_load_remembered(st, err, sizeof err) && dp_copies_ready(st));

  /* A line whose mark or SHA-1 isn't one is read as a line without a mark */
  ASSERT_TRUE(write_dated(p_kept, wrong, sizeof wrong, old + 30));
  ASSERT_TRUE(write_store(p_store, "once", right_sha1, p_kept, "\t16\tnot-a-mark"));
  dp_copies_init(st, &info, p_store);
  ASSERT_TRUE(dp_copies_load_remembered(st, err, sizeof err) && !dp_copies_ready(st));

  /* A copy kept for this visit only is read once a run too, and a size the slot doesn't allow still counts */
  const char *once = p_copy;
  dp_copies_init(st, &info, NULL);
  ASSERT_TRUE(dp_copies_add_files(st, &once, 1, "main", 0, NULL, 0u) == 1);
  ASSERT_TRUE(write_dated(p_copy, wrong, sizeof wrong, old));
  dp_copies_init(st, &info, NULL);
  ASSERT_TRUE(dp_copies_add_files(st, &once, 1, "main", 0, NULL, 0u) == 1);
  free(st);
  dp_copy_slot small = slot;
  small.max_bytes = 8u;
  dp_hash_result hr;
  ASSERT_TRUE(!dp_copies_verify_slot(&small, p_copy, &hr, NULL, 0u, err, sizeof err));
  ASSERT_TRUE(strstr(err, "larger") != NULL);

  /* A disc in several files is marked by every one of them */
  const char *cue = "FILE \"once-1.bin\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n"
                    "FILE \"once-2.bin\" BINARY\n  TRACK 02 AUDIO\n    INDEX 01 00:00:00\n";
  ASSERT_TRUE(write_dated(p_cue, (const uint8_t *)cue, strlen(cue), old));
  ASSERT_TRUE(write_dated(p_one, right, sizeof right, old) && write_dated(p_two, right, sizeof right, old));
  ASSERT_TRUE(dp_image_mark(p_cue, 1, mark));
  ASSERT_TRUE(dp_hash_file_image(p_cue, 1, 0u, &hr, err, sizeof err) && strcmp(hr.mark, mark) == 0);
  ASSERT_TRUE(write_dated(p_two, right, sizeof right, old + 10));
  ASSERT_TRUE(dp_image_mark(p_cue, 1, other) && strcmp(other, mark) != 0);
  ASSERT_TRUE(write_dated(p_two, right, sizeof right - 1u, old));
  ASSERT_TRUE(dp_image_mark(p_cue, 1, other) && strcmp(other, mark) != 0);
  ASSERT_TRUE(remove(p_two) == 0);
  ASSERT_TRUE(!dp_image_mark(p_cue, 1, other) && other[0] == '\0');
  return 0;
}

typedef struct hash_prog_probe {
  int calls;
  uint64_t last_done;
  uint64_t last_total;
} hash_prog_probe;

static void record_hash_progress(uint64_t done, uint64_t total, void *ud) {
  hash_prog_probe *p = (hash_prog_probe *)ud;
  if (!p) return;
  p->calls++;
  p->last_done = done;
  p->last_total = total;
}

static int run_self_tests(const char *dir) {
  ASSERT_TRUE(test_sha1_vectors() == 0);
  ASSERT_TRUE(test_read_once(dir) == 0);

  char p_main[1024], p_addon[1024], p_wrong[1024], p_big[1024], p_empty[1024];
  char p_cue[1024], p_tr1[1024], p_tr2[1024], p_badcue[1024], p_store[1024], p_tmp[1024];
  snprintf(p_main, sizeof p_main, "%s/main.gba", dir);
  snprintf(p_addon, sizeof p_addon, "%s/addon.gba", dir);
  snprintf(p_wrong, sizeof p_wrong, "%s/wrong.gba", dir);
  snprintf(p_big, sizeof p_big, "%s/big.gba", dir);
  snprintf(p_empty, sizeof p_empty, "%s/empty.gba", dir);
  snprintf(p_cue, sizeof p_cue, "%s/disc.cue", dir);
  snprintf(p_tr1, sizeof p_tr1, "%s/track1.bin", dir);
  snprintf(p_tr2, sizeof p_tr2, "%s/track2.bin", dir);
  snprintf(p_badcue, sizeof p_badcue, "%s/bad.cue", dir);
  snprintf(p_store, sizeof p_store, "%s/sub/copies.tsv", dir);
  snprintf(p_tmp, sizeof p_tmp, "%s/sub/copies.tsv.tmp", dir);

  const uint8_t main_bytes[16] = {'M', 'A', 'I', 'N', 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
  const uint8_t addon_bytes[12] = {'S', 'A', '2', '!', 9, 8, 7, 6, 5, 4, 3, 2};
  const uint8_t wrong_bytes[16] = {'N', 'O', 'P', 'E', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  const uint8_t big_bytes[40] = {1};

  ASSERT_TRUE(write_bytes(p_main, main_bytes, sizeof main_bytes));
  ASSERT_TRUE(write_bytes(p_addon, addon_bytes, sizeof addon_bytes));
  ASSERT_TRUE(write_bytes(p_wrong, wrong_bytes, sizeof wrong_bytes));
  ASSERT_TRUE(write_bytes(p_big, big_bytes, sizeof big_bytes));
  ASSERT_TRUE(write_bytes(p_empty, NULL, 0));

  char main_sha1[41], addon_sha1[41];
  sha1_buf_hex(main_bytes, sizeof main_bytes, main_sha1);
  sha1_buf_hex(addon_bytes, sizeof addon_bytes, addon_sha1);

  /* Uppercase SHA-1 in metadata verifies case-insensitive matching. */
  char main_sha1_upper[41];
  memcpy(main_sha1_upper, main_sha1, sizeof main_sha1);
  for (int i = 0; i < 40; i++) {
    if (main_sha1_upper[i] >= 'a' && main_sha1_upper[i] <= 'f') main_sha1_upper[i] -= 32;
  }

  dp_copy_version main_vers[1] = {{"Sonic Advance (USA)", main_sha1_upper, "SONICADVANCE", "ASOE", sizeof main_bytes}};
  dp_copy_version addon_vers[1] = {{"Sonic Advance 2 (USA)", addon_sha1, "SONICADV2", "A2NE", sizeof addon_bytes}};
  dp_copy_slot slots[2] = {
    {"main", "Sonic Advance", DP_COPY_CARTRIDGE, 1, ".gba", 32u, main_vers, 1u},
    {"sa2", "Sonic Advance 2", DP_COPY_CARTRIDGE, 0, ".gba", 32u, addon_vers, 1u},
  };
  dp_extra_desc extras[2] = {
    {"widescreen", "Widescreen", "Wider camera", NULL, 1},
    {"boost-mode", "Boost Mode", "Needs Sonic Advance 2", "sa2", 1},
  };
  dp_module_info info;
  memset(&info, 0, sizeof info);
  info.game_id = "sonic-advance";
  info.title = "Sonic Advance";
  info.console_id = "gba";
  info.console_name = "Game Boy Advance";
  info.copy_count = 2u;
  info.copies = slots;
  info.extra_count = 2u;
  info.extras = extras;

  /* 1. Verify rejections: wrong SHA-1, oversize, empty, folder, missing */
  dp_hash_result hr;
  char ver[256], err[256];
  ASSERT_TRUE(!dp_copies_verify_slot(&slots[0], p_wrong, &hr, ver, sizeof ver, err, sizeof err));
  ASSERT_TRUE(strstr(err, "did not match") != NULL);
  ASSERT_TRUE(strstr(err, "Sonic Advance (USA)") != NULL);
  ASSERT_TRUE(!dp_copies_verify_slot(&slots[0], p_big, &hr, ver, sizeof ver, err, sizeof err));
  ASSERT_TRUE(strstr(err, "larger") != NULL);
  ASSERT_TRUE(!dp_copies_verify_slot(&slots[0], p_empty, &hr, ver, sizeof ver, err, sizeof err));
  ASSERT_TRUE(strstr(err, "empty") != NULL);
  ASSERT_TRUE(!dp_copies_verify_slot(&slots[0], dir, &hr, ver, sizeof ver, err, sizeof err));
  ASSERT_TRUE(strstr(err, "folder") != NULL);
  ASSERT_TRUE(dp_copies_verify_slot(&slots[0], p_main, &hr, ver, sizeof ver, err, sizeof err));
  ASSERT_TRUE(strcmp(ver, "Sonic Advance (USA)") == 0);

  /* 1b. Cooperative cancel + progress on dp_hash_file_image_ex and mismatch diagnostics */
  {
    volatile int cancel_yes = 1;
    volatile int cancel_no = 0;
    hash_prog_probe hp;
    memset(&hp, 0, sizeof hp);
    ASSERT_TRUE(!dp_hash_file_image_ex(p_main, 0, 32u, &cancel_yes, record_hash_progress, &hp, &hr, err, sizeof err));
    ASSERT_TRUE(dp_hash_file_image_ex(p_main, 0, 32u, &cancel_no, record_hash_progress, &hp, &hr, err, sizeof err));
    ASSERT_TRUE(hp.calls > 0 && hp.last_done == sizeof main_bytes && hp.last_total == sizeof main_bytes);

    char p_zip[1024], p_loose_bin[1024], p_copier[1024];
    snprintf(p_zip, sizeof p_zip, "%s/game.zip", dir);
    snprintf(p_loose_bin, sizeof p_loose_bin, "%s/loose.bin", dir);
    snprintf(p_copier, sizeof p_copier, "%s/headered.smc", dir);
    const uint8_t zip_bytes[16] = {'P', 'K', 3, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    ASSERT_TRUE(write_bytes(p_zip, zip_bytes, sizeof zip_bytes));
    ASSERT_TRUE(!dp_copies_verify_slot(&slots[0], p_zip, &hr, ver, sizeof ver, err, sizeof err));
    ASSERT_TRUE(strstr(err, "archive") != NULL && strstr(err, "did not match") != NULL);

    ASSERT_TRUE(write_bytes(p_loose_bin, wrong_bytes, sizeof wrong_bytes));
    dp_copy_version disc_ver[1] = {{"Disc (USA)", main_sha1, "DISC", "DISC", sizeof main_bytes}};
    dp_copy_slot disc_slot = {"main", "Disc Game", DP_COPY_DISC, 1, ".cue,.iso,.chd", 4096u, disc_ver, 1u};
    ASSERT_TRUE(!dp_copies_verify_slot(&disc_slot, p_loose_bin, &hr, ver, sizeof ver, err, sizeof err));
    ASSERT_TRUE(strstr(err, ".cue") != NULL && strstr(err, "did not match") != NULL);

    uint8_t *copier_buf = (uint8_t *)calloc(1u, 1536u);
    ASSERT_TRUE(copier_buf != NULL);
    ASSERT_TRUE(write_bytes(p_copier, copier_buf, 1536u));
    free(copier_buf);
    dp_copy_version snes_ver[1] = {{"SNES (USA)", main_sha1, "SNES", "SNES", 1024u}};
    dp_copy_slot snes_slot = {"main", "SNES Game", DP_COPY_CARTRIDGE, 1, ".sfc,.smc", 4096u, snes_ver, 1u};
    ASSERT_TRUE(!dp_copies_verify_slot(&snes_slot, p_copier, &hr, ver, sizeof ver, err, sizeof err));
    ASSERT_TRUE(strstr(err, "512-byte") != NULL && strstr(err, "did not match") != NULL);
  }

  /* 2. Multi-track .cue hashing and traversal rejection */
  const uint8_t tr1[8] = {10, 20, 30, 40, 50, 60, 70, 80};
  const uint8_t tr2[8] = {81, 82, 83, 84, 85, 86, 87, 88};
  uint8_t both_tr[16];
  memcpy(both_tr, tr1, 8);
  memcpy(both_tr + 8, tr2, 8);
  char both_sha1[41];
  sha1_buf_hex(both_tr, 16, both_sha1);
  ASSERT_TRUE(write_bytes(p_tr1, tr1, 8));
  ASSERT_TRUE(write_bytes(p_tr2, tr2, 8));
  const char *cue_txt = "FILE \"track1.bin\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\nFILE \"track2.bin\" BINARY\n  TRACK 02 AUDIO\n    INDEX 01 00:00:00\n";
  ASSERT_TRUE(write_bytes(p_cue, (const uint8_t *)cue_txt, strlen(cue_txt)));
  ASSERT_TRUE(dp_hash_file_image(p_cue, 1, 64u, &hr, err, sizeof err));
  ASSERT_TRUE(strcmp(hr.sha1, both_sha1) == 0);
  ASSERT_TRUE(hr.size_bytes == 16u);
  ASSERT_TRUE(strcmp(hr.format, "cue") == 0);

  const char *bad_cue = "FILE \"../secret.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n";
  ASSERT_TRUE(write_bytes(p_badcue, (const uint8_t *)bad_cue, strlen(bad_cue)));
  ASSERT_TRUE(!dp_hash_file_image(p_badcue, 1, 0u, &hr, err, sizeof err));
  ASSERT_TRUE(strstr(err, "outside") != NULL);

  /* 3. Seed unrelated game entry in copies store and verify atomic preservation */
  dp_module_info other_info = info;
  other_info.game_id = "other-game";
  dp_copy_slot other_slot = {"main", "Other", DP_COPY_CARTRIDGE, 1, ".gba", 32u, NULL, 0u};
  other_info.copies = &other_slot;
  other_info.copy_count = 1u;
  other_info.extra_count = 0u;
  dp_copies_state *other_st = (dp_copies_state *)calloc(1u, sizeof *other_st);
  ASSERT_TRUE(other_st != NULL);
  dp_copies_init(other_st, &other_info, p_store);
  const char *other_p = p_wrong;
  char note[256];
  ASSERT_TRUE(dp_copies_add_files(other_st, &other_p, 1, "main", 1, note, sizeof note) == 1);
  free(other_st);

  /* 4. Out-of-order auto-match + missing-optional disabled-extras reporting */
  dp_copies_state *st = (dp_copies_state *)calloc(1u, sizeof *st);
  ASSERT_TRUE(st != NULL);
  dp_copies_init(st, &info, p_store);
  ASSERT_TRUE(!dp_copies_ready(st));
  ASSERT_TRUE(dp_copies_extra_available(st, 0u) == 1);
  ASSERT_TRUE(dp_copies_extra_available(st, 1u) == 0);
  ASSERT_TRUE(!dp_copies_set_extra(st, "boost-mode", 1, err, sizeof err));
  ASSERT_TRUE(strstr(err, "Sonic Advance 2") != NULL);
  char disabled[256];
  dp_copies_disabled_extras_summary(st, NULL, disabled, sizeof disabled);
  ASSERT_TRUE(strcmp(disabled, "Boost Mode") == 0);

  /* Single file belonging to optional slot dropped onto main routes automatically */
  const char *single_addon[1] = {p_addon};
  ASSERT_TRUE(dp_copies_add_files(st, single_addon, 1, "main", 0, note, sizeof note) == 1);
  ASSERT_TRUE(!st->slots[0].ready && st->slots[1].ready);
  ASSERT_TRUE(strstr(note, "Sonic Advance 2") != NULL);
  ASSERT_TRUE(dp_copies_extra_available(st, 1u) == 1);
  dp_copies_disabled_extras_summary(st, NULL, disabled, sizeof disabled);
  ASSERT_TRUE(disabled[0] == '\0');

  /* Remove optional slot -> Boost Mode forced off and disabled summary restored */
  ASSERT_TRUE(dp_copies_remove_slot(st, "sa2", 0, note, sizeof note));
  ASSERT_TRUE(strstr(note, "Boost Mode") != NULL);
  ASSERT_TRUE(dp_copies_extra_available(st, 1u) == 0);
  ASSERT_TRUE(st->extra_enabled[1] == 0u);

  /* Batch drop reversed order [sa2, main] -> both matched & persisted atomically */
  const char *batch[2] = {p_addon, p_main};
  ASSERT_TRUE(dp_copies_add_files(st, batch, 2, NULL, 1, note, sizeof note) == 2);
  ASSERT_TRUE(dp_copies_ready(st));
  ASSERT_TRUE(strcmp(st->slots[0].path, p_main) == 0);
  ASSERT_TRUE(strcmp(st->slots[1].path, p_addon) == 0);
  free(st);
  FILE *chk_tmp = fopen(p_tmp, "rb");
  ASSERT_TRUE(chk_tmp == NULL);

  /* Reload from store into fresh state -> both ready */
  dp_copies_state *reloaded = (dp_copies_state *)calloc(1u, sizeof *reloaded);
  ASSERT_TRUE(reloaded != NULL);
  dp_copies_init(reloaded, &info, p_store);
  ASSERT_TRUE(dp_copies_load_remembered(reloaded, err, sizeof err));
  ASSERT_TRUE(dp_copies_ready(reloaded));
  ASSERT_TRUE(reloaded->slots[1].ready && reloaded->slots[1].saved);
  free(reloaded);

  /* Deleting optional file gracefully marks slot missing while main remains ready */
  ASSERT_TRUE(remove(p_addon) == 0);
  dp_copies_state *moved_st = (dp_copies_state *)calloc(1u, sizeof *moved_st);
  ASSERT_TRUE(moved_st != NULL);
  dp_copies_init(moved_st, &info, p_store);
  ASSERT_TRUE(dp_copies_load_remembered(moved_st, err, sizeof err));
  ASSERT_TRUE(dp_copies_ready(moved_st));
  ASSERT_TRUE(moved_st->slots[0].ready && !moved_st->slots[1].ready && moved_st->slots[1].missing_saved);
  dp_copies_disabled_extras_summary(moved_st, "sa2", disabled, sizeof disabled);
  ASSERT_TRUE(strcmp(disabled, "Boost Mode") == 0);

  /* Cross-console optional slots enforce extensions and per-slot max_bytes */
  char p_opt_nds[1024], p_opt_gba[1024], p_opt_bad[1024];
  snprintf(p_opt_nds, sizeof p_opt_nds, "%s/opt.nds", dir);
  snprintf(p_opt_gba, sizeof p_opt_gba, "%s/opt.gba", dir);
  snprintf(p_opt_bad, sizeof p_opt_bad, "%s/opt.txt", dir);
  uint8_t nds_bytes[64];
  memset(nds_bytes, 0x4E, sizeof nds_bytes);
  uint8_t opt_gba_bytes[16];
  memset(opt_gba_bytes, 0x47, sizeof opt_gba_bytes);
  ASSERT_TRUE(write_bytes(p_opt_nds, nds_bytes, sizeof nds_bytes));
  ASSERT_TRUE(write_bytes(p_opt_gba, opt_gba_bytes, sizeof opt_gba_bytes));
  ASSERT_TRUE(write_bytes(p_opt_bad, opt_gba_bytes, sizeof opt_gba_bytes));

  dp_copy_slot mixed_slots[3] = {
    {"main", "Main GBA", DP_COPY_CARTRIDGE, 1, ".gba,.agb,.bin", 32u, main_vers, 1u},
    {"sonic-rush", "Sonic Rush", DP_COPY_CARTRIDGE, 0, ".nds,.srl", 128u, NULL, 0u},
    {"sonic-advance-2", "Sonic Advance 2", DP_COPY_CARTRIDGE, 0, ".gba,.agb,.bin", 32u, NULL, 0u},
  };
  dp_extra_desc mixed_extras[2] = {
    {"rush-boost", "Rush boost", "Needs Sonic Rush", "sonic-rush", 0},
    {"boost-mode", "Boost Mode", "Needs Sonic Advance 2", "sonic-advance-2", 0},
  };
  dp_module_info mixed_info;
  memset(&mixed_info, 0, sizeof mixed_info);
  mixed_info.game_id = "mixed-sa";
  mixed_info.title = "Mixed Test";
  mixed_info.console_id = "gba";
  mixed_info.console_name = "Game Boy Advance";
  mixed_info.copy_count = 3u;
  mixed_info.copies = mixed_slots;
  mixed_info.extra_count = 2u;
  mixed_info.extras = mixed_extras;

  dp_copies_state *mixed_st = (dp_copies_state *)calloc(1u, sizeof *mixed_st);
  ASSERT_TRUE(mixed_st != NULL);
  dp_copies_init(mixed_st, &mixed_info, p_store);
  /* Wrong extension rejected for .nds slot */
  ASSERT_TRUE(!dp_copies_verify_slot(&mixed_slots[1], p_opt_bad, &hr, ver, sizeof ver, err, sizeof err));
  ASSERT_TRUE(strstr(err, "not a supported file type") != NULL);
  /* 64B .nds (larger than GBA's 32B limit) accepted for .nds slot */
  ASSERT_TRUE(dp_copies_verify_slot(&mixed_slots[1], p_opt_nds, &hr, ver, sizeof ver, err, sizeof err));
  /* Dropping a .gba file onto sonic-rush routes it to sonic-advance-2 instead of claiming sonic-rush */
  const char *drop_gba_on_nds[1] = {p_opt_gba};
  ASSERT_TRUE(dp_copies_add_files(mixed_st, drop_gba_on_nds, 1, "sonic-rush", 0, note, sizeof note) == 1);
  ASSERT_TRUE(!mixed_st->slots[1].ready && mixed_st->slots[2].ready);
  /* Dropping an unsupported extension onto sonic-rush fails cleanly without attaching */
  const char *drop_txt_on_nds[1] = {p_opt_bad};
  ASSERT_TRUE(dp_copies_add_files(mixed_st, drop_txt_on_nds, 1, "sonic-rush", 0, note, sizeof note) == 0);
  ASSERT_TRUE(mixed_st->slots[1].status_is_error);
  /* Batch drop routes .nds -> sonic-rush and .gba -> sonic-advance-2, rejecting oversized .gba */
  const char *mixed_batch[3] = {p_opt_nds, p_main, p_big};
  ASSERT_TRUE(dp_copies_add_files(mixed_st, mixed_batch, 3, NULL, 0, note, sizeof note) == 2);
  ASSERT_TRUE(mixed_st->slots[0].ready && mixed_st->slots[1].ready && mixed_st->slots[2].ready);
  free(mixed_st);
  dp_copies_state *mixed_oversize = (dp_copies_state *)calloc(1u, sizeof *mixed_oversize);
  ASSERT_TRUE(mixed_oversize != NULL);
  dp_copies_init(mixed_oversize, &mixed_info, p_store);
  const char *drop_big[1] = {p_big};
  ASSERT_TRUE(dp_copies_add_files(mixed_oversize, drop_big, 1, "sonic-advance-2", 0, note, sizeof note) == 0);
  ASSERT_TRUE(strstr(note, "too large") != NULL);
  free(mixed_oversize);

  /* Forget clears sonic-advance while leaving other-game intact */
  ASSERT_TRUE(dp_copies_forget_all(moved_st, err, sizeof err));
  free(moved_st);
  dp_copies_state *after_forget = (dp_copies_state *)calloc(1u, sizeof *after_forget);
  ASSERT_TRUE(after_forget != NULL);
  dp_copies_init(after_forget, &info, p_store);
  ASSERT_TRUE(dp_copies_load_remembered(after_forget, err, sizeof err));
  ASSERT_TRUE(!after_forget->slots[0].ready);

  dp_copies_state *other_reload = (dp_copies_state *)calloc(1u, sizeof *other_reload);
  ASSERT_TRUE(other_reload != NULL);
  dp_copies_init(other_reload, &other_info, p_store);
  ASSERT_TRUE(dp_copies_load_remembered(other_reload, err, sizeof err));
  ASSERT_TRUE(other_reload->slots[0].ready);
  free(other_reload);

  /* 5. Pixel-font setup UI rendering & keyboard navigation check */
  dp_setup_ui *ui = (dp_setup_ui *)malloc(sizeof *ui);
  ASSERT_TRUE(ui != NULL);
  dp_setup_ui_init(ui, after_forget);
  ASSERT_TRUE(ui->keyed == 0);
  dp_frame f1, f2;
  dp_setup_ui_render(ui, after_forget, 0, &f1);
  ASSERT_TRUE(f1.width == DP_SETUP_WIDTH && f1.height == DP_SETUP_HEIGHT);
  uint32_t hash1 = 0;
  for (int i = 0; i < f1.width * f1.height; i++) hash1 = hash1 * 131u + f1.pixels[i];

  int pick = -1;
  ASSERT_TRUE(dp_setup_ui_step_input(ui, after_forget, DP_UI_PLAY, -1, -1, 0, &pick) == DP_SETUP_ACT_NONE);
  ASSERT_TRUE(dp_setup_ui_take_sound(ui) == DP_UI_SND_EMPTY);
  const char *one_main = p_main;
  ASSERT_TRUE(dp_copies_add_files(after_forget, &one_main, 1, "main", 0, note, sizeof note) == 1);
  dp_setup_ui_render(ui, after_forget, 0, &f2);
  uint32_t hash2 = 0;
  for (int i = 0; i < f2.width * f2.height; i++) hash2 = hash2 * 131u + f2.pixels[i];
  ASSERT_TRUE(hash1 != hash2);
  ASSERT_TRUE(dp_setup_ui_step_input(ui, after_forget, DP_UI_PLAY, -1, -1, 0, &pick) == DP_SETUP_ACT_PLAY);

  /* 6. Stationary mouse trap fix, 2D row vs column nav, Home/End, keyed hook, sound cues, closing guard, narrow stack */
  dp_setup_ui_init(ui, after_forget);
  dp_setup_ui_set_keyed(ui, 1);
  ASSERT_TRUE(ui->keyed == 1);
  /* Ready game pre-focuses Play; frame 1 with cursor over slot 0 button must NOT steal focus */
  int play_focus = ui->focus;
  ASSERT_TRUE(play_focus > 0 && ui->items[play_focus].kind == 7 /* ITEM_PLAY */);
  int slot0_x = ui->items[0].x + 4;
  int slot0_y = ui->items[0].y + 4;
  dp_setup_ui_step_input(ui, after_forget, 0u, slot0_x, slot0_y, 0, &pick);
  ASSERT_TRUE(ui->focus == play_focus);
  /* Keyboard Home -> slot 0 Change (0), scroll reset to 0; stationary mouse still must not interfere */
  dp_setup_ui_step_input(ui, after_forget, DP_UI_HOME, slot0_x, slot0_y, 0, &pick);
  ASSERT_TRUE(ui->focus == 0 && ui->scroll_top == 0 && dp_setup_ui_take_sound(ui) == DP_UI_SND_MOVE);
  /* Right moves horizontally from Change (0) -> Remove (1); Down moves vertically to slot 1 row (index 2), NOT Remove! */
  dp_setup_ui_step_input(ui, after_forget, DP_UI_RIGHT, slot0_x, slot0_y, 0, &pick);
  ASSERT_TRUE(ui->focus == 1 && dp_setup_ui_take_sound(ui) == DP_UI_SND_MOVE);
  dp_setup_ui_step_input(ui, after_forget, DP_UI_RIGHT, slot0_x, slot0_y, 0, &pick);
  ASSERT_TRUE(ui->focus == 1 && dp_setup_ui_take_sound(ui) == DP_UI_SND_EDGE);
  dp_setup_ui_step_input(ui, after_forget, DP_UI_LEFT, slot0_x, slot0_y, 0, &pick);
  ASSERT_TRUE(ui->focus == 0 && dp_setup_ui_take_sound(ui) == DP_UI_SND_MOVE);
  dp_setup_ui_step_input(ui, after_forget, DP_UI_DOWN, slot0_x, slot0_y, 0, &pick);
  ASSERT_TRUE(ui->focus == 2 && dp_setup_ui_take_sound(ui) == DP_UI_SND_MOVE);
  /* Down to Extra 0 (widescreen, available) and toggle OFF -> ON emits OFF then ON */
  dp_setup_ui_step_input(ui, after_forget, DP_UI_DOWN, slot0_x, slot0_y, 0, &pick);
  (void)dp_setup_ui_take_sound(ui);
  dp_setup_ui_step_input(ui, after_forget, DP_UI_ACTIVATE, slot0_x, slot0_y, 0, &pick);
  ASSERT_TRUE(dp_setup_ui_take_sound(ui) == DP_UI_SND_OFF);
  dp_setup_ui_step_input(ui, after_forget, DP_UI_ACTIVATE, slot0_x, slot0_y, 0, &pick);
  ASSERT_TRUE(dp_setup_ui_take_sound(ui) == DP_UI_SND_ON);
  /* Down to Extra 1 (boost-mode, locked) -> Activate emits EMPTY */
  dp_setup_ui_step_input(ui, after_forget, DP_UI_DOWN, slot0_x, slot0_y, 0, &pick);
  (void)dp_setup_ui_take_sound(ui);
  dp_setup_ui_step_input(ui, after_forget, DP_UI_ACTIVATE, slot0_x, slot0_y, 0, &pick);
  ASSERT_TRUE(dp_setup_ui_take_sound(ui) == DP_UI_SND_EMPTY);
  /* Narrow 360px stacked render + drag_hover scrim render + PAD/TOUCH hints render cleanly */
  dp_setup_ui_set_viewport(ui, 360, 640);
  dp_setup_ui_set_input_mode(ui, DP_UI_INPUT_TOUCH);
  dp_setup_ui_render(ui, after_forget, 1, &f2);
  ASSERT_TRUE(f2.width == 360 && f2.height == 640);
  /* Input guarded while closing */
  dp_setup_ui_begin_close(ui, DP_MOTION_FULL);
  ASSERT_TRUE(dp_setup_ui_step_input(ui, after_forget, DP_UI_BACK | DP_UI_PLAY, -1, -1, 0, &pick) == DP_SETUP_ACT_NONE);
  dp_setup_ui_free(ui);
  free(ui);
  free(after_forget);

  printf("copies tests passed\n");
  return 0;
}

int main(int argc, char **argv) {
  if (argc == 3 && strcmp(argv[1], "--hash-disc") == 0) {
    dp_hash_result hr;
    char err[256];
    if (!dp_hash_file_image(argv[2], 1, 0u, &hr, err, sizeof err)) {
      fprintf(stderr, "%s\n", err);
      return 1;
    }
    printf("%s %llu %s\n", hr.sha1, (unsigned long long)hr.size_bytes, hr.format);
    return 0;
  }
  if (argc >= 3 && strcmp(argv[1], "--self-test") == 0) {
    return run_self_tests(argv[2]);
  }
  fprintf(stderr, "Usage: %s --self-test <dir> | --hash-disc <path>\n", argv[0]);
  return 2;
}

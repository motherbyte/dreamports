/*
 * Standalone unit tests for the SHA-1 implementations in launcher/disc_hash.c.
 *
 * SPDX-License-Identifier: MIT
 */

#include "disc_hash.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef void (*sha1_init_fn)(dp_sha1_ctx *);

static const sha1_init_fn INITS[2] = {dp_sha1_init, dp_sha1_init_plain};
static const char *const INIT_NAMES[2] = {"dp_sha1_init", "dp_sha1_init_plain"};

static int failf(const char *fmt, ...) {
  va_list ap;
  fputs("test_sha1 failed: ", stderr);
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
  return 1;
}

static void sha1_once(sha1_init_fn init, const uint8_t *data, size_t len, char out[41]) {
  dp_sha1_ctx ctx;
  init(&ctx);
  if (len != 0) dp_sha1_update(&ctx, data, len);
  dp_sha1_final_hex(&ctx, out);
}

static void sha1_split(sha1_init_fn init, const uint8_t *data, const size_t *chunks, int count, char out[41]) {
  dp_sha1_ctx ctx;
  init(&ctx);
  size_t at = 0;
  for (int i = 0; i < count; i++) {
    dp_sha1_update(&ctx, data + at, chunks[i]);
    at += chunks[i];
  }
  dp_sha1_final_hex(&ctx, out);
}

static int check_vector(const char *label, sha1_init_fn init, const char *init_name, const uint8_t *data, size_t len, const char *expected) {
  char got[41];
  sha1_once(init, data, len, got);
  if (strcmp(got, expected) != 0) {
    return failf("%s with %s gave %s, expected %s", label, init_name, got, expected);
  }
  return 0;
}

static int test_vectors(void) {
  static uint8_t million_a[1000000];
  char got[41];
  for (int k = 0; k < 2; k++) {
    if (check_vector("empty message", INITS[k], INIT_NAMES[k], (const uint8_t *)"", 0, "da39a3ee5e6b4b0d3255bfef95601890afd80709")) return 1;
    if (check_vector("\"abc\"", INITS[k], INIT_NAMES[k], (const uint8_t *)"abc", 3, "a9993e364706816aba3e25717850c26c9cd0d89d")) return 1;
    const char *v448 = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    if (check_vector("448-bit message", INITS[k], INIT_NAMES[k], (const uint8_t *)v448, strlen(v448), "84983e441c3bd26ebaae4aa1f95129e5e54670f1")) return 1;
  }

  memset(million_a, 'a', sizeof million_a);
  for (int k = 0; k < 2; k++) {
    dp_sha1_ctx ctx;
    INITS[k](&ctx);
    for (size_t at = 0; at < sizeof million_a; at += 1000u) {
      dp_sha1_update(&ctx, million_a + at, 1000u);
    }
    dp_sha1_final_hex(&ctx, got);
    if (strcmp(got, "34aa973cd4c4daa4f61eeb2bdbad27316534016f") != 0) {
      return failf("million \"a\" with %s gave %s, expected 34aa973cd4c4daa4f61eeb2bdbad27316534016f", INIT_NAMES[k], got);
    }
  }
  return 0;
}

static int test_lengths(void) {
  uint8_t data[301];
  for (size_t i = 0; i < sizeof data; i++) data[i] = (uint8_t)(i * 73u + 19u);
  for (size_t len = 0; len <= 300; len++) {
    char a[41], b[41];
    sha1_once(dp_sha1_init, data, len, a);
    sha1_once(dp_sha1_init_plain, data, len, b);
    if (strcmp(a, b) != 0) {
      return failf("length %zu: dp_sha1_init gave %s, dp_sha1_init_plain gave %s", len, a, b);
    }
  }
  return 0;
}

static uint32_t rng_state = 0x2933C0DEu;

static uint32_t rng_next(void) {
  uint32_t x = rng_state;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  rng_state = x;
  return x;
}

static int test_random_splits(void) {
  enum { MESSAGES = 4000, MAX_LEN = 1024 };
  static uint8_t data[MAX_LEN];
  rng_state = 0x2933C0DEu;
  for (int m = 0; m < MESSAGES; m++) {
    size_t len = rng_next() % (MAX_LEN + 1);
    for (size_t i = 0; i < len; i++) data[i] = (uint8_t)rng_next();

    char whole[2][41];
    for (int k = 0; k < 2; k++) sha1_once(INITS[k], data, len, whole[k]);
    if (strcmp(whole[0], whole[1]) != 0) {
      return failf("random message %d (length %zu): dp_sha1_init gave %s, dp_sha1_init_plain gave %s", m, len, whole[0], whole[1]);
    }

    int count = 2 + (int)(rng_next() % 6u);
    size_t chunks[8];
    size_t left = len;
    for (int c = 0; c < count; c++) {
      if (c == count - 1) {
        chunks[c] = left;
      } else {
        size_t take = left ? (size_t)(rng_next() % (left + 1u)) : 0u;
        chunks[c] = take;
        left -= take;
      }
    }
    for (int k = 0; k < 2; k++) {
      char got[41];
      sha1_split(INITS[k], data, chunks, count, got);
      if (strcmp(got, whole[k]) != 0) {
        return failf("random message %d split into %d updates with %s gave %s, whole gave %s", m, count, INIT_NAMES[k], got, whole[k]);
      }
    }
  }
  return 0;
}

static int test_alignments(void) {
  uint8_t area[64 + 256];
  for (size_t i = 0; i < sizeof area; i++) area[i] = (uint8_t)(i * 41u + 7u);
  static const size_t lens[] = {1, 64, 197};
  for (size_t align = 0; align < 64; align++) {
    for (size_t n = 0; n < sizeof lens / sizeof lens[0]; n++) {
      size_t len = lens[n];
      uint8_t aligned[197];
      memcpy(aligned, area + align, len);
      char expected[41];
      sha1_once(dp_sha1_init_plain, aligned, len, expected);
      for (int k = 0; k < 2; k++) {
        char got[41];
        sha1_once(INITS[k], area + align, len, got);
        if (strcmp(got, expected) != 0) {
          return failf("alignment %zu length %zu with %s gave %s, expected %s", align, len, INIT_NAMES[k], got, expected);
        }
      }
    }
  }
  return 0;
}

static int check_file(const char *path, const char *expected) {
  dp_hash_result result;
  char err[256];
  if (!dp_hash_file_image(path, 0, 0u, &result, err, sizeof err)) {
    return failf("dp_hash_file_image on %s failed: %s", path, err[0] ? err : "no reason given");
  }
  if (strcmp(result.sha1, expected) != 0) {
    return failf("dp_hash_file_image on %s gave %s, expected %s", path, result.sha1, expected);
  }
  return 0;
}

static int is_way_word(const char *word) {
  return strcmp(word, "x86") == 0 || strcmp(word, "arm") == 0 || strcmp(word, "plain") == 0;
}

int main(int argc, char **argv) {
  int arg = 1;
  if (arg < argc && is_way_word(argv[arg])) {
    const char *actual = dp_sha1_way();
    if (!actual || strcmp(actual, argv[arg]) != 0) {
      return failf("dp_sha1_way() is %s, expected %s", actual ? actual : "(null)", argv[arg]);
    }
    arg++;
  }
  if (((argc - arg) & 1) != 0) return failf("expected a file path and its SHA-1 for each pair of remaining arguments");

  if (test_vectors()) return 1;
  if (test_lengths()) return 1;
  if (test_random_splits()) return 1;
  if (test_alignments()) return 1;
  for (; arg < argc; arg += 2) {
    if (check_file(argv[arg], argv[arg + 1])) return 1;
  }
  puts("test_sha1 ok");
  return 0;
}

/*
 * SHA-1 in plain C, for processors with no instructions of their own for it. Only disc_hash.c includes it.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_SHA1_PLAIN_H
#define DREAMPORTS_LAUNCHER_SHA1_PLAIN_H

#include <stddef.h>
#include <stdint.h>

static uint32_t sha1_plain_rol(uint32_t v, int bits) { return (v << bits) | (v >> (32 - bits)); }

static uint32_t sha1_plain_word(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

#define SHA1_PLAIN_CH(b, c, d) (((b) & (c)) | (~(b) & (d)))
#define SHA1_PLAIN_PARITY(b, c, d) ((b) ^ (c) ^ (d))
#define SHA1_PLAIN_MAJ(b, c, d) (((b) & (c)) | ((b) & (d)) | ((c) & (d)))

#define SHA1_PLAIN_STEP(f, k, a, b, c, d, e, word) \
  do { \
    (e) += sha1_plain_rol((a), 5) + f((b), (c), (d)) + (uint32_t)(k) + (word); \
    (b) = sha1_plain_rol((b), 30); \
  } while (0)

#define SHA1_PLAIN_MIX(w, i) \
  ((w)[(i) & 15] = sha1_plain_rol((w)[((i) + 13) & 15] ^ (w)[((i) + 8) & 15] ^ (w)[((i) + 2) & 15] ^ (w)[(i) & 15], 1))

#define SHA1_PLAIN_WORDS_FIVE(w, f, k, i) \
  do { \
    SHA1_PLAIN_STEP(f, k, a, b, c, d, e, (w)[(i) + 0]); \
    SHA1_PLAIN_STEP(f, k, e, a, b, c, d, (w)[(i) + 1]); \
    SHA1_PLAIN_STEP(f, k, d, e, a, b, c, (w)[(i) + 2]); \
    SHA1_PLAIN_STEP(f, k, c, d, e, a, b, (w)[(i) + 3]); \
    SHA1_PLAIN_STEP(f, k, b, c, d, e, a, (w)[(i) + 4]); \
  } while (0)

#define SHA1_PLAIN_MIX_FIVE(w, f, k, i) \
  do { \
    SHA1_PLAIN_STEP(f, k, a, b, c, d, e, SHA1_PLAIN_MIX(w, (i) + 0)); \
    SHA1_PLAIN_STEP(f, k, e, a, b, c, d, SHA1_PLAIN_MIX(w, (i) + 1)); \
    SHA1_PLAIN_STEP(f, k, d, e, a, b, c, SHA1_PLAIN_MIX(w, (i) + 2)); \
    SHA1_PLAIN_STEP(f, k, c, d, e, a, b, SHA1_PLAIN_MIX(w, (i) + 3)); \
    SHA1_PLAIN_STEP(f, k, b, c, d, e, a, SHA1_PLAIN_MIX(w, (i) + 4)); \
  } while (0)

static void sha1_plain_transform(uint32_t state[5], const uint8_t block[64]) {
  uint32_t w[16];
  for (int i = 0; i < 16; i++) w[i] = sha1_plain_word(block + i * 4);

  uint32_t a = state[0], b = state[1], c = state[2], d = state[3], e = state[4];
  int i;

  for (i = 0; i < 15; i += 5) SHA1_PLAIN_WORDS_FIVE(w, SHA1_PLAIN_CH, 0x5A827999u, i);
  SHA1_PLAIN_STEP(SHA1_PLAIN_CH, 0x5A827999u, a, b, c, d, e, w[15]);
  SHA1_PLAIN_STEP(SHA1_PLAIN_CH, 0x5A827999u, e, a, b, c, d, SHA1_PLAIN_MIX(w, 16));
  SHA1_PLAIN_STEP(SHA1_PLAIN_CH, 0x5A827999u, d, e, a, b, c, SHA1_PLAIN_MIX(w, 17));
  SHA1_PLAIN_STEP(SHA1_PLAIN_CH, 0x5A827999u, c, d, e, a, b, SHA1_PLAIN_MIX(w, 18));
  SHA1_PLAIN_STEP(SHA1_PLAIN_CH, 0x5A827999u, b, c, d, e, a, SHA1_PLAIN_MIX(w, 19));

  for (i = 20; i < 40; i += 5) SHA1_PLAIN_MIX_FIVE(w, SHA1_PLAIN_PARITY, 0x6ED9EBA1u, i);
  for (i = 40; i < 60; i += 5) SHA1_PLAIN_MIX_FIVE(w, SHA1_PLAIN_MAJ, 0x8F1BBCDCu, i);
  for (i = 60; i < 80; i += 5) SHA1_PLAIN_MIX_FIVE(w, SHA1_PLAIN_PARITY, 0xCA62C1D6u, i);

  state[0] += a;
  state[1] += b;
  state[2] += c;
  state[3] += d;
  state[4] += e;
}

static void sha1_plain_blocks(uint32_t state[5], const uint8_t *data, size_t blocks) {
  for (; blocks; blocks--, data += 64) sha1_plain_transform(state, data);
}

#undef SHA1_PLAIN_CH
#undef SHA1_PLAIN_PARITY
#undef SHA1_PLAIN_MAJ
#undef SHA1_PLAIN_STEP
#undef SHA1_PLAIN_MIX
#undef SHA1_PLAIN_WORDS_FIVE
#undef SHA1_PLAIN_MIX_FIVE

#endif

/*
 * SHA-1 with the processor's own instructions on Intel and AMD (SHA-NI). Only disc_hash.c includes it.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_SHA1_X86_H
#define DREAMPORTS_LAUNCHER_SHA1_X86_H

#include <stddef.h>
#include <stdint.h>

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
#define DP_SHA1_X86 1

#include <cpuid.h>
#include <immintrin.h>

static int sha1_x86_here(void) {
  unsigned int a, b, c, d;
  if (__get_cpuid_max(0, NULL) < 7) return 0;
  __cpuid_count(7, 0, a, b, c, d);
  if (!(b & (1u << 29))) return 0;
  __cpuid(1, a, b, c, d);
  return (c & (1u << 9)) && (c & (1u << 19));
}

#define SHA1_X86_STEP(f, w0, w1, w2, w3) do { \
  __m128i nv = _mm_sha1nexte_epu32(abcd, w1); \
  abcd = _mm_sha1rnds4_epu32(abcd, v, f); \
  v = nv; \
  w0 = _mm_sha1msg2_epu32(_mm_xor_si128(_mm_sha1msg1_epu32(w0, w1), w2), w3); \
} while (0)

__attribute__((target("sha,sse4.1,ssse3")))
static void sha1_x86_blocks(uint32_t state[5], const uint8_t *data, size_t blocks) {
  if (blocks == 0) return;
  const __m128i swap = _mm_setr_epi8(15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0);
  const __m128i zero = _mm_setzero_si128();
  __m128i abcd = _mm_shuffle_epi32(_mm_loadu_si128((const __m128i *)(const void *)state), 0x1b);
  __m128i evec = _mm_set_epi32((int)state[4], 0, 0, 0);
  do {
    __m128i abcd0 = abcd;
    __m128i m0 = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)(const void *)(data + 0)), swap);
    __m128i m1 = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)(const void *)(data + 16)), swap);
    __m128i m2 = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)(const void *)(data + 32)), swap);
    __m128i m3 = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)(const void *)(data + 48)), swap);
    data += 64;
    __m128i v = _mm_add_epi32(m0, evec);
    SHA1_X86_STEP(0, m0, m1, m2, m3);
    SHA1_X86_STEP(0, m1, m2, m3, m0);
    SHA1_X86_STEP(0, m2, m3, m0, m1);
    SHA1_X86_STEP(0, m3, m0, m1, m2);
    SHA1_X86_STEP(0, m0, m1, m2, m3);
    SHA1_X86_STEP(1, m1, m2, m3, m0);
    SHA1_X86_STEP(1, m2, m3, m0, m1);
    SHA1_X86_STEP(1, m3, m0, m1, m2);
    SHA1_X86_STEP(1, m0, m1, m2, m3);
    SHA1_X86_STEP(1, m1, m2, m3, m0);
    SHA1_X86_STEP(2, m2, m3, m0, m1);
    SHA1_X86_STEP(2, m3, m0, m1, m2);
    SHA1_X86_STEP(2, m0, m1, m2, m3);
    SHA1_X86_STEP(2, m1, m2, m3, m0);
    SHA1_X86_STEP(2, m2, m3, m0, m1);
    SHA1_X86_STEP(3, m3, m0, m1, m2);
    SHA1_X86_STEP(3, m0, m1, m2, m3);
    SHA1_X86_STEP(3, m1, m2, m3, m0);
    SHA1_X86_STEP(3, m2, m3, m0, m1);
    __m128i eout = _mm_sha1nexte_epu32(abcd, zero);
    abcd = _mm_sha1rnds4_epu32(abcd, v, 3);
    abcd = _mm_add_epi32(abcd, abcd0);
    evec = _mm_add_epi32(evec, eout);
  } while (--blocks);
  _mm_storeu_si128((__m128i *)(void *)state, _mm_shuffle_epi32(abcd, 0x1b));
  state[4] = (uint32_t)_mm_extract_epi32(evec, 3);
}

#undef SHA1_X86_STEP
#endif

#endif

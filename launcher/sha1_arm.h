/*
 * SHA-1 with the processor's own instructions on 64-bit ARM. Only disc_hash.c includes it.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_SHA1_ARM_H
#define DREAMPORTS_LAUNCHER_SHA1_ARM_H

#include <stddef.h>
#include <stdint.h>

/* clang before 16 has these only in a file built whole for a processor with them */
#if defined(__aarch64__) && !defined(__AARCH64EB__) && \
    (defined(__clang__) ? (__clang_major__ >= 16 || defined(__ARM_FEATURE_SHA2)) : defined(__GNUC__)) && \
    (defined(__linux__) || defined(__APPLE__) || defined(_WIN32))

#define DP_SHA1_ARM 1

#include <arm_neon.h>

#if defined(_WIN32)
#include <windows.h>
#elif !defined(__APPLE__)
#include <sys/auxv.h>
#include <asm/hwcap.h>
#endif

/* Clang names the SHA-1 feature sha2; GCC's crypto extension enables it too. */
#if defined(__clang__)
#define DP_SHA1_ARM_TARGET __attribute__((target("sha2")))
#else
#define DP_SHA1_ARM_TARGET __attribute__((target("+crypto")))
#endif

static int sha1_arm_here(void) {
#if defined(__APPLE__)
  return 1;
#elif defined(_WIN32)
  return IsProcessorFeaturePresent(PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE) != 0;
#else
  return (getauxval(AT_HWCAP) & HWCAP_SHA1) != 0;
#endif
}

/* four rounds, and the four words that take the place of the oldest */
#define SHA1_ARM_STEP(f, k, w0, w1, w2, w3) do { \
  uint32x4_t wk = vaddq_u32(w0, vdupq_n_u32(k)); \
  uint32_t next = vsha1h_u32(vgetq_lane_u32(abcd, 0)); \
  abcd = f(abcd, e, wk); \
  e = next; \
  w0 = vsha1su1q_u32(vsha1su0q_u32(w0, w1, w2), w3); \
} while (0)

DP_SHA1_ARM_TARGET
static void sha1_arm_blocks(uint32_t state[5], const uint8_t *data, size_t blocks) {
  if (blocks == 0) return;
  uint32x4_t abcd = vld1q_u32(state);
  uint32_t e = state[4];
  do {
    uint32x4_t abcd0 = abcd;
    uint32_t e0 = e;
    uint32x4_t m0 = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(data + 0)));
    uint32x4_t m1 = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(data + 16)));
    uint32x4_t m2 = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(data + 32)));
    uint32x4_t m3 = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(data + 48)));
    data += 64;
    SHA1_ARM_STEP(vsha1cq_u32, 0x5A827999u, m0, m1, m2, m3);
    SHA1_ARM_STEP(vsha1cq_u32, 0x5A827999u, m1, m2, m3, m0);
    SHA1_ARM_STEP(vsha1cq_u32, 0x5A827999u, m2, m3, m0, m1);
    SHA1_ARM_STEP(vsha1cq_u32, 0x5A827999u, m3, m0, m1, m2);
    SHA1_ARM_STEP(vsha1cq_u32, 0x5A827999u, m0, m1, m2, m3);
    SHA1_ARM_STEP(vsha1pq_u32, 0x6ED9EBA1u, m1, m2, m3, m0);
    SHA1_ARM_STEP(vsha1pq_u32, 0x6ED9EBA1u, m2, m3, m0, m1);
    SHA1_ARM_STEP(vsha1pq_u32, 0x6ED9EBA1u, m3, m0, m1, m2);
    SHA1_ARM_STEP(vsha1pq_u32, 0x6ED9EBA1u, m0, m1, m2, m3);
    SHA1_ARM_STEP(vsha1pq_u32, 0x6ED9EBA1u, m1, m2, m3, m0);
    SHA1_ARM_STEP(vsha1mq_u32, 0x8F1BBCDCu, m2, m3, m0, m1);
    SHA1_ARM_STEP(vsha1mq_u32, 0x8F1BBCDCu, m3, m0, m1, m2);
    SHA1_ARM_STEP(vsha1mq_u32, 0x8F1BBCDCu, m0, m1, m2, m3);
    SHA1_ARM_STEP(vsha1mq_u32, 0x8F1BBCDCu, m1, m2, m3, m0);
    SHA1_ARM_STEP(vsha1mq_u32, 0x8F1BBCDCu, m2, m3, m0, m1);
    SHA1_ARM_STEP(vsha1pq_u32, 0xCA62C1D6u, m3, m0, m1, m2);
    SHA1_ARM_STEP(vsha1pq_u32, 0xCA62C1D6u, m0, m1, m2, m3);
    SHA1_ARM_STEP(vsha1pq_u32, 0xCA62C1D6u, m1, m2, m3, m0);
    SHA1_ARM_STEP(vsha1pq_u32, 0xCA62C1D6u, m2, m3, m0, m1);
    SHA1_ARM_STEP(vsha1pq_u32, 0xCA62C1D6u, m3, m0, m1, m2);
    abcd = vaddq_u32(abcd, abcd0);
    e += e0;
  } while (--blocks);
  vst1q_u32(state, abcd);
  state[4] = e;
}

#undef SHA1_ARM_STEP
#undef DP_SHA1_ARM_TARGET

#endif

#endif

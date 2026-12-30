/*
 * SHA-1 with the processor's own instructions on 64-bit ARM. Only disc_hash.c includes it.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_SHA1_ARM_H
#define DREAMPORTS_LAUNCHER_SHA1_ARM_H

#include <stddef.h>
#include <stdint.h>

#if defined(__aarch64__) && !defined(__AARCH64EB__) && \
    (defined(__clang__) || defined(__GNUC__)) && \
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

static void DP_SHA1_ARM_TARGET sha1_arm_blocks(uint32_t state[5], const uint8_t *data, size_t blocks) {
  if (!blocks) return;
  uint32x4_t abcd = vld1q_u32(state);
  uint32_t e = state[4];
  do {
    uint32x4_t abcd_in = abcd;
    uint32_t e_in = e;
    uint32x4_t w[4];
    for (int i = 0; i < 4; i++) {
      const uint8_t *p = data + i * 16;
      w[i] = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(p)));
    }
    for (int g = 0; g < 20; g++) {
      uint32_t k;
      if (g < 5) k = 0x5A827999u;
      else if (g < 10) k = 0x6ED9EBA1u;
      else if (g < 15) k = 0x8F1BBCDCu;
      else k = 0xCA62C1D6u;
      uint32x4_t wk = vaddq_u32(w[g & 3], vdupq_n_u32(k));
      uint32_t e_next = vsha1h_u32(vgetq_lane_u32(abcd, 0));
      if (g < 5) abcd = vsha1cq_u32(abcd, e, wk);
      else if (g < 10) abcd = vsha1pq_u32(abcd, e, wk);
      else if (g < 15) abcd = vsha1mq_u32(abcd, e, wk);
      else abcd = vsha1pq_u32(abcd, e, wk);
      e = e_next;
      if (g < 16) {
        uint32x4_t tw = vsha1su0q_u32(w[g & 3], w[(g + 1) & 3], w[(g + 2) & 3]);
        w[g & 3] = vsha1su1q_u32(tw, w[(g + 3) & 3]);
      }
    }
    abcd = vaddq_u32(abcd, abcd_in);
    e += e_in;
    data += 64;
  } while (--blocks);
  vst1q_u32(state, abcd);
  state[4] = e;
}

#undef DP_SHA1_ARM_TARGET

#endif

#endif

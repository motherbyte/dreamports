// How long libgcc's divisions without a sign take, for the console's time: their paths, which the numbers decide.
#ifndef DIVISION_TIME_H
#define DIVISION_TIME_H
#ifndef MATCHING
#include "console.h"
#include "time.h"

// (for the console's time: the paths of libgcc's remainders, which the numbers decide, the way gba_clock_divsi3 takes
// __divsi3's: a run up to each branch taken, from where the last one went, and back to where it was called from at
// the end; a divisor of 0 never comes here)
#define ROR32(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
#define REMAINDER_GOES(last, to) \
  do {                           \
    TIME(from, (last), (to) + 1); \
    from = (to);                 \
  } while (0)
// the loop both have, which shifts the divisor back down four bits a step, from `at` (where it zeroes r2)
#define REMAINDER_LOOP(at)                                                          \
  for (;;) {                                                                        \
    r2 = 0;                                                                         \
    if (r0 < r1) REMAINDER_GOES((at) + 0x04, (at) + 0x08);                          \
    else r0 -= r1;                                                                  \
    if (r0 < (r1 >> 1)) REMAINDER_GOES((at) + 0x0C, (at) + 0x1A);                   \
    else r0 -= r1 >> 1, r2 |= ROR32(r3, 1);                                         \
    if (r0 < (r1 >> 2)) REMAINDER_GOES((at) + 0x1E, (at) + 0x2C);                   \
    else r0 -= r1 >> 2, r2 |= ROR32(r3, 2);                                         \
    if (r0 < (r1 >> 3)) REMAINDER_GOES((at) + 0x30, (at) + 0x3E);                   \
    else r0 -= r1 >> 3, r2 |= ROR32(r3, 3);                                         \
    r12 = r3;                                                                       \
    if (!r0) { REMAINDER_GOES((at) + 0x42, (at) + 0x4C); break; }                   \
    r3 >>= 4;                                                                       \
    if (!r3) { REMAINDER_GOES((at) + 0x46, (at) + 0x4C); break; }                   \
    r1 >>= 4;                                                                       \
    REMAINDER_GOES((at) + 0x4A, (at));                                              \
  }

// (__umodsi3's path, the remainder of `num` by `den`, both unsigned, from where its code starts in the original)
static inline void UmodsiTime(u32 num, u32 den) {
  u32 r0 = num, r1 = den, r2 = 0, r3 = 1, r4, r12 = 0, from = 0x08099A60;

  if (r0 < r1) {
    TIME(0x08099A60, 0x08099A6A, BACK);
    return;
  }
  REMAINDER_GOES(0x08099A68, 0x08099A6C);
  for (r4 = 1u << 28;;) {
    if (r1 >= r4) { REMAINDER_GOES(0x08099A74, 0x08099A80); break; }
    if (r1 >= r0) { REMAINDER_GOES(0x08099A78, 0x08099A80); break; }
    r1 <<= 4, r3 <<= 4;
    REMAINDER_GOES(0x08099A7E, 0x08099A72);
  }
  for (r4 <<= 3;;) {
    if (r1 >= r4) { REMAINDER_GOES(0x08099A84, 0x08099A90); break; }
    if (r1 >= r0) { REMAINDER_GOES(0x08099A88, 0x08099A90); break; }
    r1 <<= 1, r3 <<= 1;
    REMAINDER_GOES(0x08099A8E, 0x08099A82);
  }
  REMAINDER_LOOP(0x08099A90)
  r2 &= 0xE0000000u;
  if (!r2) {
    TIME(from, 0x08099AE6, BACK);
    return;
  }
  REMAINDER_GOES(0x08099AE2, 0x08099AE8);
  if (!(r2 & ROR32(r12, 3))) REMAINDER_GOES(0x08099AF0, 0x08099AF6);
  if (!(r2 & ROR32(r12, 2))) REMAINDER_GOES(0x08099AFE, 0x08099B04);
  if (!(r2 & ROR32(r12, 1))) REMAINDER_GOES(0x08099B0C, 0x08099B12);
  TIME(from, 0x08099B14, BACK);
}

// (__modsi3's path, the remainder of `num` by `den`, from where its code starts, `at`)
static inline void ModsiTime(u32 at, s32 num, s32 den) {
  u32 r0 = (u32)num, r1 = (u32)den, r2 = 0, r3 = 1, r4, r12 = 0, from = at;

  if ((s32)r1 >= 0) REMAINDER_GOES(at + 0x06, at + 0x0A);
  else r1 = 0u - r1;
  if ((s32)r0 >= 0) REMAINDER_GOES(at + 0x10, at + 0x14);
  else r0 = 0u - r0;
  if (r0 < r1) {
    REMAINDER_GOES(at + 0x16, at + 0xB8);
  } else {
    for (r4 = 1u << 28;;) {
      if (r1 >= r4) { REMAINDER_GOES(at + 0x1E, at + 0x2A); break; }
      if (r1 >= r0) { REMAINDER_GOES(at + 0x22, at + 0x2A); break; }
      r1 <<= 4, r3 <<= 4;
      REMAINDER_GOES(at + 0x28, at + 0x1C);
    }
    for (r4 <<= 3;;) {
      if (r1 >= r4) { REMAINDER_GOES(at + 0x2E, at + 0x3A); break; }
      if (r1 >= r0) { REMAINDER_GOES(at + 0x32, at + 0x3A); break; }
      r1 <<= 1, r3 <<= 1;
      REMAINDER_GOES(at + 0x38, at + 0x2C);
    }
    REMAINDER_LOOP(at + 0x3A)
    // what the last step took off too much, put back
    r2 &= 0xE0000000u;
    if (!r2) {
      REMAINDER_GOES(at + 0x8C, at + 0xB8);
    } else {
      if (!(r2 & ROR32(r12, 3))) REMAINDER_GOES(at + 0x96, at + 0x9C);
      if (!(r2 & ROR32(r12, 2))) REMAINDER_GOES(at + 0xA4, at + 0xAA);
      if (!(r2 & ROR32(r12, 1))) REMAINDER_GOES(at + 0xB2, at + 0xB8);
    }
  }
  // the sign of the number divided, given to the remainder
  if (num >= 0) REMAINDER_GOES(at + 0xBC, at + 0xC0);
  TIME(from, at + 0xC2, BACK);
}

// (__udivsi3's path, `num` divided by `den`, both unsigned, from where its code starts in the original)
static inline void UdivsiTime(u32 num, u32 den) {
  u32 r0 = num, r1 = den, r3 = 1, r4, from = 0x080999E8;

  if (r0 < r1) {
    REMAINDER_GOES(0x080999F4, 0x08099A50);
    TIME(from, 0x08099A54, BACK);
    return;
  }
  for (r4 = 1u << 28;;) {
    if (r1 >= r4) { REMAINDER_GOES(0x080999FC, 0x08099A08); break; }
    if (r1 >= r0) { REMAINDER_GOES(0x08099A00, 0x08099A08); break; }
    r1 <<= 4, r3 <<= 4;
    REMAINDER_GOES(0x08099A06, 0x080999FA);
  }
  for (r4 <<= 3;;) {
    if (r1 >= r4) { REMAINDER_GOES(0x08099A0C, 0x08099A18); break; }
    if (r1 >= r0) { REMAINDER_GOES(0x08099A10, 0x08099A18); break; }
    r1 <<= 1, r3 <<= 1;
    REMAINDER_GOES(0x08099A16, 0x08099A0A);
  }
  for (;;) {
    if (r0 < r1) REMAINDER_GOES(0x08099A1A, 0x08099A20);
    else r0 -= r1;
    if (r0 < (r1 >> 1)) REMAINDER_GOES(0x08099A24, 0x08099A2C);
    else r0 -= r1 >> 1;
    if (r0 < (r1 >> 2)) REMAINDER_GOES(0x08099A30, 0x08099A38);
    else r0 -= r1 >> 2;
    if (r0 < (r1 >> 3)) REMAINDER_GOES(0x08099A3C, 0x08099A44);
    else r0 -= r1 >> 3;
    if (!r0) { REMAINDER_GOES(0x08099A46, 0x08099A50); break; }
    r3 >>= 4;
    if (!r3) { REMAINDER_GOES(0x08099A4A, 0x08099A50); break; }
    r1 >>= 4;
    REMAINDER_GOES(0x08099A4E, 0x08099A18);
  }
  TIME(from, 0x08099A54, BACK);
}
#endif
#endif

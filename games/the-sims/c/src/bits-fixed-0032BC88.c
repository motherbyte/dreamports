// Twins of functions of The Sims's boot program, SLUS_205.73, that set a bit of a bitfield, find how many bits a
// number needs, and turn floats into fixed-point numbers. Each is named by its address in the comment above it.

#include "ps2.h"

typedef unsigned int u32;

/** 0x0032BC88: a bit of the words an object's first word points to set or cleared, and the word it's in given back */
u32 put_bit_0032BC88(const u32 *object, u32 bit, u32 on) {
  u32 *words = (u32 *)object[0];
  u32 *word = words + (bit >> 5);
  u32 mask = 1u << (bit & 31);
  if (on != 0) *word |= mask;
  else *word &= ~mask;
  return *word;
}

/** 0x0032C8A0: how many bits a positive number from 1 and below 1 needs for the most of 2 ^ (bits - 1) - 1 to hold it */
u32 fixed_bits_0032C8A0(float x) {
  u32 bits = 2;
  float one = 1.0f;
  if (ee_c_le(one, x)) return bits;
  for (;;) {
    bits++;
    if (bits >= 32) return bits;
    if (ee_c_le(ee_div(one, ee_from_int((1 << (bits - 1)) - 1)), x)) return bits;
  }
}

/** 0x0032C908: how many bits a positive number from a third and below a third needs for the most of 2 ^ bits - 1 to hold it */
u32 fixed_bits_0032C908(float x) {
  u32 bits = 2;
  float one = 1.0f;
  if (ee_c_le(0x1.555556p-2f, x)) return bits;
  for (;;) {
    bits++;
    if (bits >= 32) return bits;
    if (ee_c_le(ee_div(one, ee_from_int((1 << bits) - 1)), x)) return bits;
  }
}

/** 0x0032C970: how many bits a number needs for 2 ^ bits - 1 to reach it, from 1, and 32 at most */
u32 bits_0032C970(int value) {
  int bits = 1;
  if (bits < value) {
    u32 one = 1;
    do {
      bits++;
    } while (bits < 32 && (int)((one << bits) - 1) < value);
  }
  return bits;
}

/** 0x0032C9B0: a number times the most a signed number of bits can hold, rounded to the nearest away from 0, kept to its range */
int fixed_0032C9B0(u32 unused, int bits, float x) {
  float max = ee_from_int((1 << ((bits - 1) & 31)) - 1);
  float scaled = ee_mul(x, max);
  float least;
  (void)unused;
  if (ee_c_lt(scaled, 0.0f)) scaled = ee_sub(scaled, 0.5f);
  else scaled = ee_add(scaled, 0.5f);
  least = ee_neg(max);
  if (ee_c_lt(scaled, least)) return ee_to_int(least);
  return ee_to_int(ee_min(scaled, max));
}

/** 0x0032CA28: a number times the most a number of bits can hold, rounded to the nearest, kept to no less than 0 and its most */
int unsigned_fixed_0032CA28(u32 unused, u32 bits, float x) {
  float max = ee_from_int((1 << (bits & 31)) - 1);
  float scaled = ee_add(ee_mul(x, max), 0.5f);
  float kept = 0.0f;
  (void)unused;
  if (ee_c_le(0.0f, scaled)) kept = ee_min(scaled, max);
  return ee_to_int(kept);
}

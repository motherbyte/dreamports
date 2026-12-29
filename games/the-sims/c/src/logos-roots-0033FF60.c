// Twins of three functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x0033FF60
// to 0x00342F60 and that call no other: a number rounded up, a square root, and where the C library keeps what went
// wrong. Each is named by its address in the comment above it. The first two take the steps of fdlibm's ceilf and sqrtf,
// Sun Microsystems's, which were the guide to them.

#include "ps2.h"

typedef unsigned int u32;

// a number's bits, and a number from its bits
#define TO_BITS(bits_, number_) do { union { float number; int bits; } both; both.number = (number_); (bits_) = both.bits; } while (0)
#define TO_NUMBER(number_, bits_) do { union { float number; int bits; } both; both.bits = (bits_); (number_) = both.number; } while (0)

extern u32 *value_003A5BDC;

// so large that any sum with it is above 0
#define HUGE 1.0e30f

/** 0x0033FF60: the whole number at or above a number */
float round_up_0033FF60(float number) {
  int bits, power, part;
  TO_BITS(bits, number);
  power = ((bits >> 23) & 0xFF) - 127;
  if (power < 23) {
    if (power < 0) {
      if (ee_c_lt(0.0f, ee_add(HUGE, number))) {
        if (bits < 0) bits = 0x80000000;
        else if (bits != 0) bits = 0x3F800000;
      }
    } else {
      part = 0x007FFFFF >> power;
      if ((bits & part) == 0) return number;
      if (ee_c_lt(0.0f, ee_add(HUGE, number))) {
        if (bits > 0) bits += 0x00800000 >> power;
        bits &= ~part;
      }
    }
  } else {
    if (power == 128) return ee_add(number, number);
    return number;
  }
  TO_NUMBER(number, bits);
  return number;
}

/** 0x00341A08: a number's square root, worked out a bit at a time */
float square_root_00341A08(float number) {
  int bits, power, root, taken, next, moved;
  u32 bit;
  float answer;
  TO_BITS(bits, number);
  if ((bits & 0x7F800000) == 0x7F800000) return ee_add(ee_mul(number, number), number);
  if (bits <= 0) {
    if ((bits & 0x7FFFFFFF) == 0) return number;
    if (bits < 0) return ee_div(ee_sub(number, number), ee_sub(number, number));
  }
  power = bits >> 23;
  if (power == 0) {
    for (moved = 0; (bits & 0x00800000) == 0; moved++) bits <<= 1;
    power -= moved - 1;
  }
  power -= 127;
  bits = (bits & 0x007FFFFF) | 0x00800000;
  if (power & 1) bits += bits;
  power >>= 1;
  bits += bits;
  root = taken = 0;
  bit = 0x01000000;
  while (bit != 0) {
    next = taken + bit;
    if (next <= bits) {
      taken = next + bit;
      bits -= next;
      root += bit;
    }
    bits += bits;
    bit >>= 1;
  }
  if (bits != 0) root += root & 1;
  bits = (root >> 1) + 0x3F000000;
  bits += power << 23;
  TO_NUMBER(answer, bits);
  return answer;
}

/** 0x00342F60: where the C library keeps the number of what last went wrong */
u32 *where_wrong_00342F60(void) { return value_003A5BDC; }

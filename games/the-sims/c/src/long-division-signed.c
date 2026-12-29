// The twin of the function of The Sims's boot program, SLUS_205.73, that divides one whole number of 64 bits by another,
// each with its sign. The console only divides 32 bits by 32, so the compiler's own library does it as on paper, with
// digits of 16 bits, the same way as the one in long-division.c that works out what's left over. It's named by its
// address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/long-division-signed.json names it.
//
// The steps are macros with a do around them, and one has a loop that never runs, as in long-division.c, as the
// original's compiler lines its code up by where a loop starts and never moves an instruction across one.

typedef unsigned int u32;
typedef unsigned long long u64;
typedef long long s64;
typedef unsigned char u8;

/** a number of 64 bits, whole or as its two halves */
typedef union {
  u64 all;
  struct { int low, high; } half;
} halves;

// how many bits each number from 0 to 255 takes
extern const u8 bits_003CF4F8[256];

// how many of a number's 32 bits, from the top, are 0 before the first that's 1
#define LEADING_ZEROS(count, value) do { \
  u32 of = (value), by; \
  if (1) by = of < 0x10000 ? (of < 0x100 ? 0 : 8) : (of < 0x1000000 ? 16 : 24); \
  else for (by = 24; by > 0; by -= 8) if (of >> by & 0xFF) break; \
  (count) = 32 - (bits_003CF4F8[of >> by] + by); \
} while (0)

// one number of 64 bits less another, each in two halves
#define SUBTRACT(high, low, high1, low1, high2, low2) do { \
  u32 less = (low1) - (low2); \
  (high) = (high1) - (high2) - (less > (low1)); \
  (low) = less; \
} while (0)

// two numbers of 32 bits multiplied, and the 64 bits they make in two halves
#ifdef MATCHING
#define MULTIPLY(high, low, one, other) __asm__("multu %2,%3" : "=l"(low), "=h"(high) : "d"(one), "d"(other))
#else
#define MULTIPLY(high, low, one, other) do { \
  u64 product = (u64)(one) * (other); \
  (high) = (u32)(product >> 32); \
  (low) = (u32)product; \
} while (0)
#endif

// a number of 64 bits, in two halves, divided by one of 32 whose top bit is 1, in two digits of 16 bits
#define DIVIDE(quotient, left, high, low, by) do { \
  u32 top = (by) >> 16, bottom = (by) & 0xFFFF, first, second, rest, last, part; \
  rest = (high) % top; \
  first = (high) / top; \
  part = first * bottom; \
  rest = rest * 0x10000ull | (low) >> 16; \
  if (rest < part) { \
    first--, rest += (by); \
    if (rest >= (by) && rest < part) first--, rest += (by); \
  } \
  rest -= part; \
  last = rest % top; \
  second = rest / top; \
  part = second * bottom; \
  last = last * 0x10000ull | ((low) & 0xFFFF); \
  if (last < part) { \
    second--, last += (by); \
    if (last >= (by) && last < part) second--, last += (by); \
  } \
  last -= part; \
  (quotient) = first * 0x10000ull | second; \
  (left) = last; \
} while (0)

// a number of 64 bits with its sign turned round
#define TURNED(number) ({ \
  halves was, turned; \
  was.all = (number); \
  turned.half.low = -was.half.low; \
  turned.half.high = -was.half.high - ((u32)turned.half.low > 0); \
  turned.all; \
})

/** 0x00357D10: a number of 64 bits divided by another, each with its sign, and what's left over dropped */
s64 divided_00357D10(s64 number, s64 divisor) {
  int turn = 0;
  halves n, d, q;
  u64 result;
  u32 d0, d1, n0, n1, n2, digit, top_digit, shift, back, high, low;
  n.all = number;
  d.all = divisor;
  if (n.half.high < 0) {
    turn = ~turn;
    n.all = TURNED(n.all);
  }
  if (d.half.high < 0) {
    turn = ~turn;
    d.all = TURNED(d.all);
  }
  d0 = d.half.low;
  d1 = d.half.high;
  n0 = n.half.low;
  n1 = n.half.high;
  if (d1 == 0) {
    if (d0 > n1) {
      LEADING_ZEROS(shift, d0);
      if (shift != 0) {
        d0 = d0 << shift;
        n1 = n1 << shift | n0 >> (32 - shift);
        n0 = n0 << shift;
      }
      DIVIDE(digit, n0, n1, n0, d0);
      top_digit = 0;
    } else {
      // nothing can be divided by 0, and the console stops here, as it's meant to
      if (d0 == 0) d0 = 1 / d0;
      LEADING_ZEROS(shift, d0);
      if (shift == 0) {
        n1 -= d0;
        top_digit = 1;
      } else {
        back = 32 - shift;
        d0 = d0 << shift;
        n2 = n1 >> back;
        n1 = n1 << shift | n0 >> back;
        n0 = n0 << shift;
        DIVIDE(top_digit, n1, n2, n1, d0);
      }
      DIVIDE(digit, n0, n1, n0, d0);
    }
  } else if (d1 > n1) {
    digit = 0;
    top_digit = 0;
  } else {
    LEADING_ZEROS(shift, d1);
    if (shift == 0) {
      if (n1 > d1 || n0 >= d0) {
        digit = 1;
        SUBTRACT(n1, n0, n1, n0, d1, d0);
      } else {
        digit = 0;
      }
      top_digit = 0;
    } else {
      back = 32 - shift;
      d1 = d1 << shift | d0 >> back;
      d0 = d0 << shift;
      n2 = n1 >> back;
      n1 = n1 << shift | n0 >> back;
      n0 = n0 << shift;
      DIVIDE(digit, n1, n2, n1, d1);
      MULTIPLY(high, low, digit, d0);
      if (high > n1 || (high == n1 && low > n0)) {
        digit--;
        SUBTRACT(high, low, high, low, d1, d0);
      }
      do top_digit = 0; while (0);
    }
  }
  q.half.low = digit;
  q.half.high = top_digit;
  result = q.all;
  if (turn) result = TURNED(result);
  return result;
}

// Twins of the functions of The Sims's boot program, SLUS_205.73, that the code around them calls for its sums of
// doubles, which the console hasn't got, and to turn a float into a whole number: each takes its numbers apart, or is
// given the parts, and leaves the sum to the functions that work with parts. Each is named by its address in the
// comment above it.

typedef unsigned int u32;
typedef unsigned long long u64;

// what a number taken apart is: the first two are both no number at all
enum { NOTHING, NOTHING_QUIET, ZERO, NUMBER, ENDLESS };

/** a double taken apart */
typedef struct {
  u32 kind;
  u32 negative;
  int power;
  u64 fraction;
} parts;

/** a float taken apart */
typedef struct {
  u32 kind;
  u32 negative;
  int power;
  u32 fraction;
} float_parts;

u64 pack_001EFDC0(const parts *from);
void unpack_001EFEF0(const u64 *from, parts *into);
const parts *add_001EFF90(const parts *a, const parts *b, parts *sum);
int compare_001F06A0(const parts *a, const parts *b);
void apart_001F0BC8(const float *from, float_parts *to);

/** 0x001F01D0: two doubles added together */
u64 add_001F01D0(u64 one, u64 other) {
  parts a, b, sum;
  unpack_001EFEF0(&one, &a);
  unpack_001EFEF0(&other, &b);
  return pack_001EFDC0(add_001EFF90(&a, &b, &sum));
}

/** 0x001F07B8: two doubles compared: more than 0 when the first is greater, less when the second is, 0 when they're
 *  the same, and 1 when either is no number */
int compare_001F07B8(u64 one, u64 other) {
  parts a, b;
  unpack_001EFEF0(&one, &a);
  unpack_001EFEF0(&other, &b);
  return compare_001F06A0(&a, &b);
}

/** 0x001F0A30: a double made of the parts it's given */
u64 made_001F0A30(u32 kind, u32 negative, int power, u64 fraction) {
  parts from;
  from.kind = kind;
  from.negative = negative;
  from.power = power;
  from.fraction = fraction;
  return pack_001EFDC0(&from);
}

/** 0x001F1558: a float as a whole number with no sign, what's after its point left out: 0 below zero or for no number,
 *  and the most there is for one too big */
u32 whole_001F1558(float value) {
  float_parts from;
  apart_001F0BC8(&value, &from);
  if ((from.kind ^ ZERO) == 0) return 0;
  if (from.kind <= NOTHING_QUIET) return 0;
  if (from.negative) return 0;
  if ((from.kind ^ ENDLESS) == 0) return 0xFFFFFFFF;
  if (from.power < 0) return 0;
  if (from.power > 31) return 0xFFFFFFFF;
  if (from.power > 30) return from.fraction << (from.power - 30);
  return from.fraction >> (30 - from.power);
}

// Twins of the functions of The Sims's boot program, SLUS_205.73, that work with numbers taken apart: what a number
// is, its sign, its power of 2 and its fraction, each in a word or two of its own. The console has no doubles, so its
// sums of doubles are made of these. Each is named by its address in the comment above it, with what it reaches where
// the console keeps it, as games/the-sims/c/proof/addresses/logos-fractions.json names it.

typedef unsigned int u32;
typedef unsigned long long u64;
typedef long long s64;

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

/** a float as the console keeps it */
typedef union {
  float value;
  struct { u32 fraction : 23, power : 8, negative : 1; } bits;
} float_bits;

// the double that is no number, as what has no answer gives
extern const parts nothing_003D3900;

// whether a number taken apart, a double or a float, is of a kind, compared as the original compares it
#define IS_NOTHING(number) ((number)->kind <= NOTHING_QUIET)
#define IS_ZERO(number) (((number)->kind ^ ZERO) == 0)
#define IS_ENDLESS(number) (((number)->kind ^ ENDLESS) == 0)

/** 0x001EFF90: two doubles taken apart added together, in a third when neither is the answer by itself, and where the answer is */
const parts *add_001EFF90(const parts *a, const parts *b, parts *sum) {
  int power, other_power, apart;
  u64 fraction, other;
  s64 left;
  if (IS_NOTHING(a)) return a;
  if (IS_NOTHING(b)) return b;
  if (IS_ENDLESS(a)) {
    if (IS_ENDLESS(b) && a->negative != b->negative) return &nothing_003D3900;
    return a;
  }
  if (IS_ENDLESS(b)) return b;
  if (IS_ZERO(b)) {
    if (IS_ZERO(a)) {
      *sum = *a;
      sum->negative = a->negative & b->negative;
      return sum;
    }
    return a;
  }
  if (IS_ZERO(a)) return b;

  // both to the greater power, with what falls off the lesser one's end kept in its last bit
  power = a->power;
  other_power = b->power;
  fraction = a->fraction;
  other = b->fraction;
  apart = power - other_power;
  if (apart < 0) apart = -apart;
  if (apart < 64) {
    while (power > other_power) {
      other_power++;
      other = (other & 1) | (other >> 1);
    }
    while (other_power > power) {
      power++;
      fraction = (fraction & 1) | (fraction >> 1);
    }
  } else if (power > other_power) {
    other_power = power;
    other = 0;
  } else {
    power = other_power;
    fraction = 0;
  }

  if (a->negative != b->negative) {
    if (a->negative) left = -fraction + other;
    else left = fraction - other;
    if (left >= 0) {
      sum->negative = 0;
      sum->power = power;
      sum->fraction = left;
    } else {
      sum->negative = 1;
      sum->power = power;
      sum->fraction = -left;
    }
    while (sum->fraction - 1 < ((u64)1 << 60) - 1) {
      sum->fraction <<= 1;
      sum->power--;
    }
  } else {
    sum->negative = a->negative;
    sum->power = power;
    sum->fraction = fraction + other;
  }
  sum->kind = NUMBER;
  if (sum->fraction >= (u64)1 << 61) {
    sum->fraction = (sum->fraction & 1) | (sum->fraction >> 1);
    sum->power++;
  }
  return sum;
}

/** 0x001F06A0: two doubles taken apart compared: more than 0 when the first is greater, less when the second is, 0 when they're the same, and 1 when either is no number */
int compare_001F06A0(const parts *a, const parts *b) {
  if (IS_NOTHING(a) || IS_NOTHING(b)) return 1;
  if (IS_ENDLESS(a) && IS_ENDLESS(b)) return b->negative - a->negative;
  if (IS_ENDLESS(a)) return a->negative ? -1 : 1;
  if (IS_ENDLESS(b)) return b->negative ? 1 : -1;
  if (IS_ZERO(a) && IS_ZERO(b)) return 0;
  if (IS_ZERO(a)) {
    if (b->negative) return 1;
    return -1;
  }
  if (IS_ZERO(b)) return a->negative ? -1 : 1;
  if (a->negative != b->negative) return a->negative ? -1 : 1;
  if (a->power > b->power) return a->negative ? -1 : 1;
  if (a->power < b->power) return a->negative ? 1 : -1;
  if (a->fraction > b->fraction) return a->negative ? -1 : 1;
  if (a->fraction < b->fraction) return a->negative ? 1 : -1;
  return 0;
}

/** 0x001F0AB8: a float put together from its parts, to the nearest a float can hold, and to the even one halfway */
float together_001F0AB8(const float_parts *from) {
  float_bits to;
  u32 fraction = from->fraction;
  u32 negative = from->negative;
  int power = 0;
  if (IS_NOTHING(from)) {
    power = 255;
    fraction |= 0x100000;
  } else if (IS_ENDLESS(from)) {
    power = 255;
    fraction = 0;
  } else if (IS_ZERO(from)) {
    power = 0;
    fraction = 0;
  } else if (fraction == 0) {
    power = 0;
  } else if (from->power < -126) {
    // too small for a float's own power: what's left of the fraction, moved down
    int down = -126 - from->power;
    if (down > 25) fraction = 0;
    else fraction >>= down;
    fraction >>= 7;
  } else if (from->power > 127) {
    power = 255;
    fraction = 0;
  } else {
    power = from->power + 127;
    if ((fraction & 127) == 64) {
      if (fraction & 128) fraction += 64;
    } else {
      fraction += 63;
    }
    if (fraction >= 0x80000000) {
      fraction >>= 1;
      power++;
    }
    fraction >>= 7;
  }
  to.bits.fraction = fraction;
  to.bits.power = power;
  to.bits.negative = negative;
  return to.value;
}

/** 0x001F0BC8: a float taken apart, one too small for a power of its own as zero */
void apart_001F0BC8(const float_bits *from, float_parts *to) {
  u32 fraction = from->bits.fraction;
  int power = from->bits.power;
  to->negative = from->bits.negative;
  if (power == 0) {
    to->kind = ZERO;
  } else if (power == 255) {
    if (fraction == 0) {
      to->kind = ENDLESS;
    } else {
      if (fraction & 0x100000) to->kind = NOTHING_QUIET;
      else to->kind = NOTHING;
      to->fraction = fraction;
    }
  } else {
    to->power = power - 127;
    to->kind = NUMBER;
    to->fraction = fraction << 7 | 0x40000000;
  }
}

/** 0x001F1628: a float put together from its parts, each given by itself */
float together_001F1628(u32 kind, u32 negative, int power, u32 fraction) {
  float_parts from;
  from.kind = kind;
  from.negative = negative;
  from.power = power;
  from.fraction = fraction;
  return together_001F0AB8(&from);
}

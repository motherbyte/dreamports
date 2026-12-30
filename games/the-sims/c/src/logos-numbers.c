// More twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run and that
// call no other: the values its start-up fills, in one step that's asked for by its number, for everything at once, a
// few objects made ready, and a number of 64 bits taken apart and put together again. Each is named by its address in
// the comment above it, with every value it uses where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-numbers.json names them.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned long long u64;

// what these twins reach by its address, named by where the original has it
extern const char table_003B5230[];
extern const float values_003C2F40[];
extern float four_003632A0[4], value_003CFE18, value_003CFE28;
extern float pair_003CFED0[2], pair_003CFED8[2], pair_003CFEE0[2], pair_003D07B0[2], pair_003D07B8[2];
extern float pair_003D07C0[2], pair_003D07C8[2], pair_003D07D0[2], pair_003D07D8[2], pair_003D07E0[2];
extern float pair_003D07E8[2], pair_003D07F0[2], pair_003D0830[2], pair_003D0838[2], pair_003D0840[2];
extern float pair_003D0848[2], pair_003D0850[2], pair_003D0858[2], pair_003D0860[2], pair_003D0868[2];
extern float pair_003D0870[2];

/** 0x001664A0: two pairs of floats filled */
void fill_pairs_001664A0(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  pair_003D07B0[0] = 0.2f;
  pair_003D07B0[1] = 0.2f;
  pair_003D07B8[0] = 0.6f;
  pair_003D07B8[1] = 0.6f;
}

/** 0x00186A40: four floats filled */
void fill_four_00186A40(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  four_003632A0[0] = 0.2f;
  four_003632A0[1] = 0.2f;
  four_003632A0[2] = 0.8f;
  four_003632A0[3] = 1.0f;
}

/** 0x001982A8: seven pairs of floats filled */
void fill_pairs_001982A8(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  pair_003D07C0[0] = 0.184375f;
  pair_003D07C0[1] = 0.1875f;
  pair_003D07C8[0] = 0.2f;
  pair_003D07C8[1] = 0.28f;
  pair_003D07D0[0] = 0.6390625f;
  pair_003D07D0[1] = 0.49375f;
  pair_003D07D8[0] = 0.5428125f;
  pair_003D07D8[1] = 0.26624998f;
  pair_003D07E0[0] = 0.603125f;
  pair_003D07E0[1] = 0.2958333f;
  pair_003D07E8[0] = 0.603125f;
  pair_003D07E8[1] = 0.05f;
  pair_003D07F0[0] = 0.603125f;
  pair_003D07F0[1] = 0.05f;
}

/** 0x001A2528: a float made from another, 0.155 less */
void fill_less_001A2528(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  value_003CFE18 = ee_sub(values_003C2F40[0], 0.155f);
}

/** 0x001A2590: an object cleared, its first two words 0 and the six floats after them -1 */
void clear_001A2590(u32 *object) {
  float *floats = (float *)object;
  object[0] = 0;
  object[1] = 0;
  floats[2] = floats[3] = -1.0f;
  floats[4] = floats[5] = -1.0f;
  floats[6] = floats[7] = -1.0f;
}

/** 0x001A7D90: a float made from another, 0.155 less */
void fill_less_001A7D90(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  value_003CFE28 = ee_sub(values_003C2F40[0], 0.155f);
}

/** 0x001C9CB0: three pairs of floats filled */
void fill_pairs_001C9CB0(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  pair_003CFED0[0] = 0.0f;
  pair_003CFED0[1] = 0.0f;
  pair_003CFED8[0] = 0.0f;
  pair_003CFED8[1] = -0.705f;
  pair_003CFEE0[0] = 0.79f;
  pair_003CFEE0[1] = 0.0f;
}

/** 0x001DAD58: seven pairs of floats filled, with what 0x001982A8 fills its own with */
void fill_pairs_001DAD58(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  pair_003D0830[0] = 0.184375f;
  pair_003D0830[1] = 0.1875f;
  pair_003D0838[0] = 0.2f;
  pair_003D0838[1] = 0.28f;
  pair_003D0840[0] = 0.6390625f;
  pair_003D0840[1] = 0.49375f;
  pair_003D0848[0] = 0.5428125f;
  pair_003D0848[1] = 0.26624998f;
  pair_003D0850[0] = 0.603125f;
  pair_003D0850[1] = 0.2958333f;
  pair_003D0858[0] = 0.603125f;
  pair_003D0858[1] = 0.05f;
  pair_003D0860[0] = 0.603125f;
  pair_003D0860[1] = 0.05f;
}

/** 0x001DD268: two pairs of floats filled */
void fill_pairs_001DD268(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  pair_003D0868[0] = 0.2f;
  pair_003D0868[1] = 0.2f;
  pair_003D0870[0] = 0.6f;
  pair_003D0870[1] = 0.6f;
}

/** 0x001DD308: an object started, with its table, a 4 and ten words cleared, and given back */
u32 *start_001DD308(u32 *object) {
  u32 none[3], kind[3];
  none[0] = 0;
  kind[0] = 4;
  object[2] = (u32)table_003B5230;
  object[0] = kind[0];
  object[3] = none[0];
  object[12] = 0;
  object[13] = 0;
  object[14] = 0;
  object[15] = 0;
  object[16] = 0;
  object[17] = 0;
  object[18] = 0;
  object[19] = 0;
  object[20] = 0;
  return object;
}

/** 0x001EF9B0: one taken from the count an object keeps at 16, and whether there was one to take */
int take_one_001EF9B0(u32 *object) {
  volatile u32 *count = &object[4];
  int taken;
  if (*count != 0) {
    *count = *count - 1;
    taken = 1;
  } else {
    taken = 0;
  }
  return taken;
}

// a number of 64 bits taken apart: what kind it is, whether it's below zero, its power of two, and its digits, which
// have eight more bits below them than the number keeps, to round it by
typedef struct {
  u32 kind;
  u32 negative;
  int power;
  u64 digits;
} parts;

enum { NOT_A_NUMBER_LOUD, NOT_A_NUMBER, ZERO, NUMBER, ENDLESS };

// whether a number too small for its power of two to say is kept: the game takes each as 0
#define KEEPS_TINY 0

// the same number as the console keeps it
typedef union {
  u64 whole;
  struct {
    u64 digits : 52;
    u32 power : 11;
    u32 negative : 1;
  } bits;
} packed;

// what kind of number its parts say it is
#define IS_NO_NUMBER(number) ((number)->kind <= NOT_A_NUMBER)
#define IS_ENDLESS(number) ((number)->kind == ENDLESS)
#define IS_ZERO(number) ((number)->kind == ZERO)

/** 0x001EFDC0: a number of 64 bits put together from its parts, rounded to the nearest it can keep */
u64 pack_001EFDC0(const parts *from) {
  packed made;
  u64 digits = from->digits;
  u32 negative = from->negative;
  int power = 0;
  if (IS_NO_NUMBER(from)) {
    power = 0x7FF;
    digits |= 1ull << 51;
  } else if (IS_ENDLESS(from)) {
    power = 0x7FF;
    digits = 0;
  } else if (IS_ZERO(from)) {
    digits = 0;
  } else if (digits != 0) {
    if (from->power < -1022) {
      int down = -1022 - from->power;
      if (down > 56) digits = 0;
      else digits >>= down;
      digits >>= 8;
    } else if (from->power > 1023) {
      power = 0x7FF;
      digits = 0;
    } else {
      power = from->power + 1023;
      if ((digits & 0xFF) == 0x80) {
        if (digits & 0x100) digits += 0x80;
      } else {
        digits += 0x7F;
      }
      if (digits > 0x1FFFFFFFFFFFFFFFull) {
        digits >>= 1;
        power++;
      }
      digits >>= 8;
    }
  }
  made.bits.digits = digits;
  made.bits.power = power;
  made.bits.negative = negative;
  return made.whole;
}

/** 0x001EFEF0: a number of 64 bits taken apart */
void unpack_001EFEF0(const packed *from, parts *into) {
  u64 digits = from->bits.digits;
  int power = from->bits.power;
  into->negative = from->bits.negative;
  if (power == 0) {
    if (digits == 0 || !KEEPS_TINY) {
      into->kind = ZERO;
    } else {
      into->power = -1022;
      digits <<= 8;
      while (digits < 1ull << 60) {
        digits <<= 1;
        into->power--;
      }
      into->kind = NUMBER;
      into->digits = digits;
    }
  } else if (power == 0x7FF) {
    if (digits == 0) {
      into->kind = ENDLESS;
    } else {
      if (digits & (1ull << 51)) into->kind = NOT_A_NUMBER;
      else into->kind = NOT_A_NUMBER_LOUD;
      into->digits = digits;
    }
  } else {
    into->power = power - 1023;
    into->kind = NUMBER;
    into->digits = (digits << 8) | (1ull << 60);
  }
}

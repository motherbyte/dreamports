// More twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run and that
// call no other: a run of bytes copied, sizes counted in powers of two, and the picture's place and size told to the
// GS. Each is named by its address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-screen.json names it.

typedef unsigned char u8;
typedef short s16;
typedef unsigned int u32;
typedef unsigned long long u64;

extern const char table_003C50A8[];
extern u32 value_003D0514;

/** an object 0x002C3B08 starts, with its table at 56 */
typedef struct { u32 before[5], at_20, at_24, between, at_32, at_36, after[3]; float at_52; const char *table; } started;

/** 0x002C3B08: an object started, with its table, a 1 at 52 and four words cleared, and given back */
started *start_002C3B08(started *object) {
  object->table = table_003C50A8;
  object->at_24 = 0;
  object->at_52 = 1.0f;
  object->at_20 = 0;
  object->at_36 = 0;
  object->at_32 = 0;
  return object;
}

/** 0x002C3B38: five sizes given, 200, 212, 224, 288 and 196 */
void give_sizes_002C3B38(u32 *sizes) {
  sizes[0] = 200;
  sizes[1] = 212;
  sizes[3] = 288;
  sizes[4] = 196;
  sizes[2] = 224;
}

/** 0x002C72F8: a run of bytes copied, eight or four at a time where both places and the length allow it, and where it
 *  went given back, or nothing when there's nothing to copy */
void *copy_002C72F8(void *to, const void *from, u32 size) {
  if (size == 0) return 0;
  if ((((u32)to | (u32)from | size) & 7) == 0) {
    u64 *out = to;
    const u64 *in = from;
    size >>= 3;
    do *out++ = *in++; while (--size);
    return to;
  } else if ((((u32)to | (u32)from | size) & 3) == 0) {
    u32 *out = to;
    const u32 *in = from;
    size >>= 2;
    do *out++ = *in++; while (--size);
    return to;
  } else {
    u8 *out = to;
    const u8 *in = from;
    do *out++ = *in++; while (--size);
  }
  return to;
}

/** 0x002C73A0: which power of two a number reaches, counted a bit at a time */
int power_002C73A0(int value) {
  int power = -1;
  do {
    value >>= 1;
    power++;
  } while (value);
  return power;
}

/** 0x002C8B70: which power of two a number reaches, read from its exponent as a float, and 11 at most; 0 for 0 and 11
 *  for one below it */
int power_002C8B70(int value) {
  int power;
  if (value <= 0) {
    power = value > -1 ? 0 : 11;
  } else {
    union { float number; u32 bits; } as;
    as.number = value;
    power = (int)(as.bits >> 23) - 127;
    if (power >= 12) power = 11;
  }
  return power;
}

/** three words, copied together */
typedef struct { u32 words[3]; } three;

/** 0x002D4198: three words given to an object, kept at 128, and one more at 12 */
void keep_three_002D4198(u32 *object, const three *given, u32 value) {
  *(three *)&object[32] = *given;
  object[3] = value;
}

/** 0x002D6BF0: a size an object keeps, 70 or 80 for a length of 448 or 512 and twice that for kinds 0 and 1, with twice
 *  the size after it, and the half word before it cleared */
void set_size_002D6BF0(s16 *object, int unused, s16 length, s16 kind) {
  int size = 70;
  switch (kind) {
    case 2:
    case 10:
      switch (length) {
        case 448: size = 70; break;
        case 512: size = 80; break;
      }
      break;
    case 0:
    case 1:
      switch (length) {
        case 448: size = 140; break;
        case 512: size = 160; break;
      }
      break;
  }
  object[311] = 0;
  object[312] = size;
  object[314] = size * 2;
}

/** what the GS shows, as the values its registers take */
typedef struct {
  struct { u64 first : 1, second : 1, rest : 62; } circuits;
  u64 mode, place_2, size_2, behind, place_1, size_1, after;
} shown;

#define GS(at) (*(volatile u64 *)(at))
#define SHOW(one) \
  GS(0x12000000) = *(volatile u64 *)&(one)->circuits; \
  GS(0x12000020) = (one)->mode; \
  GS(0x12000090) = (one)->place_2; \
  GS(0x120000A0) = (one)->size_2; \
  GS(0x120000E0) = (one)->behind; \
  GS(0x12000080) = (one)->size_1; \
  GS(0x12000070) = (one)->place_1

/** 0x002D7278: one of two pictures given to the GS to show, on its second circuit, and on its first as well when asked */
void show_002D7278(shown *pictures, int which, int both) {
  if (which == 0) {
    if (both) {
      pictures[0].circuits.first = 1;
      pictures[0].circuits.second = 1;
    } else {
      pictures[0].circuits.first = 0;
      pictures[0].circuits.second = 1;
    }
    SHOW(&pictures[0]);
  } else {
    if (both) {
      pictures[1].circuits.first = 1;
      pictures[1].circuits.second = 1;
    } else {
      pictures[1].circuits.first = 0;
      pictures[1].circuits.second = 1;
    }
    SHOW(&pictures[1]);
  }
}

/** 0x002D8060: 1 for an object whose word at 8 is nothing, and a value the game keeps for any other */
u32 value_002D8060(const u32 *object) { return object[2] ? value_003D0514 : 1; }

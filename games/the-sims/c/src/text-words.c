// Twins of the functions of The Sims's boot program, SLUS_205.73, that compare, fill, copy and measure texts and
// stretches of memory: the C library its makers were given, written with the console's 128-bit instructions, which the
// kit has a word for each of (kit/ps2/c/mmi.h). Where every place starts at a multiple of sixteen bytes, or of eight,
// they go that many at a time, and end a byte at a time. Each is named by its address in the comment above it.

#include "mmi.h"

typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;

// a one and a top bit in each of eight bytes: a text's end, a byte of nothing, is found eight or sixteen at a time by
// taking the ones away and seeing which top bits the byte hadn't
#define ONES 0x0101010101010101ull
#define TOPS 0x8080808080808080ull
#define ENDS_8(eight) (((eight) - ONES) & ~(eight) & TOPS)

// the same of sixteen bytes, with what's taken from given apart, as 0x00344C60 does it once
#define LESS_ONES(sixteen) ee_psubb(sixteen, ee_pcpyld((ee_quad){ .d = { ONES } }, (ee_quad){ .d = { ONES } }))
#define TOPS_OF(sixteen) ee_pand(sixteen, ee_pcpyld((ee_quad){ .d = { TOPS } }, (ee_quad){ .d = { TOPS } }))
#define NOT(sixteen) ee_pnor((ee_quad){ .d = { 0, 0 } }, sixteen)
#define ANY(sixteen) ({ ee_quad all = (sixteen); (all.d[0] | all.d[1]) != 0; })
#define ENDS_16(sixteen) ({ ee_quad seen = (sixteen); ANY(TOPS_OF(ee_pand(LESS_ONES(seen), NOT(seen)))); })

#define PLACE(pointer) ((u32)(uintptr_t)(pointer))
#define QUAD(pointer) (*(ee_quad *)(uintptr_t)(pointer))
#define EIGHT(pointer) (*(u64 *)(uintptr_t)(pointer))

/** 0x00343174: two stretches of memory compared: 0 when they're the same, or how far apart the first two bytes that
 *  differ are */
int compare_00343174(const u8 *one, const u8 *other, u32 count) {
  if (count >= 16 && !((PLACE(one) | PLACE(other)) & 15)) {
    int last;
    do {
      if (ANY(ee_pxor(QUAD(other), QUAD(one)))) break;
      one += 16;
      other += 16;
      last = count < 32;
      count -= 16;
    } while (!last);
  }
  while (count--) {
    if (*one != *other) return *one - *other;
    one++;
    other++;
  }
  return 0;
}

/** 0x0034330C: a stretch of memory filled with a byte, and where it starts given back */
void *fill_0034330C(void *start, int byte, u32 count) {
  u8 *to = start;
  if (count >= 8 && !(PLACE(start) & 15)) {
    u64 two = ((u64)(byte & 0xFF) << 8) | (u64)(byte & 0xFF);
    ee_quad many = ee_pcpyh((ee_quad){ .d = { two, 0 } });
    if (count >= 32) {
      ee_quad all = ee_pcpyld(many, many);
      do {
        QUAD(to) = all;
        QUAD(to + 16) = all;
        to += 32;
        count -= 32;
      } while (count >= 32);
    }
    while (count >= 8) {
      EIGHT(to) = many.d[0];
      to += 8;
      count -= 8;
    }
  }
  while (count--) *to++ = (u8)byte;
  return start;
}

/** 0x003446BC: two texts compared: 0 when they're the same, or how far apart the first two letters that differ are */
int compare_texts_003446BC(const char *one, const char *other) {
  u32 both = PLACE(one) | PLACE(other);
  if (!(both & 7)) {
    if (!(both & 15)) {
      while (!ANY(ee_psubw(QUAD(other), QUAD(one)))) {
        if (ENDS_16(QUAD(one))) return 0;
        one += 16;
        other += 16;
      }
    } else {
      while (EIGHT(one) == EIGHT(other)) {
        if (ENDS_8(EIGHT(one))) return 0;
        one += 8;
        other += 8;
      }
    }
  }
  while (*one && (signed char)*one == (signed char)*other) {
    one++;
    other++;
  }
  return *(const u8 *)one - *(const u8 *)other;
}

/** 0x00344800: a text copied, end and all, and where it went given back */
char *copy_text_00344800(char *to, const char *from) {
  char *at = to;
  u32 both = PLACE(from) | PLACE(to);
  if (!(both & 7)) {
    if (!(both & 15)) {
      ee_quad some = QUAD(from);
      while (!ENDS_16(some)) {
        QUAD(at) = some;
        at += 16;
        from += 16;
        some = QUAD(from);
      }
    } else {
      u64 some = EIGHT(from);
      while (!ENDS_8(some)) {
        EIGHT(at) = some;
        at += 8;
        from += 8;
        some = EIGHT(from);
      }
    }
  }
  while ((*at++ = *from++)) {}
  return to;
}

/** 0x00344914: how many letters a text has, without its end */
int length_00344914(const char *text) {
  const char *at = text;
  if (!(PLACE(text) & 7)) {
    if (!(PLACE(text) & 15)) while (!ENDS_16(QUAD(at))) at += 16;
    else while (!ENDS_8(EIGHT(at))) at += 8;
  }
  while (*at) at++;
  return (int)(PLACE(at) - PLACE(text));
}

/** 0x00344C60: a text copied into a place with room for so many letters, what's left of it filled with nothing, and
 *  where it went given back. From places at multiples of sixteen bytes the original looks for the text's end in the
 *  first sixteen with every bit turned over, so it goes on with whole ones only when no byte there is under 127, and
 *  after those sixteen eight at a time */
char *copy_letters_00344C60(char *to, const char *from, u32 room) {
  char *at = to;
  u32 both = PLACE(from) | PLACE(to);
  if (!(both & 7)) {
    if (!(both & 15)) {
      if (room >= 16) {
        ee_quad turned = NOT(QUAD(from));
        if (!ANY(TOPS_OF(ee_pand(LESS_ONES(turned), turned)))) {
          QUAD(at) = QUAD(from);
          room -= 16;
          from += 16;
          at += 16;
          if (room >= 16 && !ENDS_16(QUAD(from))) goto eights;
        }
      }
    } else if (room >= 8 && !ENDS_8(EIGHT(from))) {
    eights:
      do {
        EIGHT(at) = EIGHT(from);
        room -= 8;
        from += 8;
        at += 8;
      } while (room >= 8 && !ENDS_8(EIGHT(from)));
    }
  }
  while (room) {
    char letter = *from++;
    room--;
    *at++ = letter;
    if (!letter) break;
  }
  while (room) {
    *at++ = 0;
    room--;
  }
  return to;
}

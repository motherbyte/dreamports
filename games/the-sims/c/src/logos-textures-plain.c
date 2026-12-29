// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002E62D8
// to 0x002ED308 and that call another, already made, in a stretch the original's compiler was asked to leave plain:
// where a texture is written in what's sent to the GS, small steps on a list, and four numbers multiplied by one. Each
// is named by its address in the comment above it.
//
// With nothing optimised, a second `return` or a `goto` after one leaves a leap to the end that nothing reaches, and
// those here are the original's.

#include "ps2.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

// where a texture and its colors are in the GS's memory, as the GS is told it (TEX0)
typedef struct { u64 place : 14, format : 23, colors : 14, rest : 13; } texture_place;

// one of a texture's sizes, as far as these twins read it
typedef struct { u32 at_0[5]; int size; u8 copy; u8 at_25[7]; } level;

// a texture, as far as these twins read it
typedef struct {
  u8 at_0[22];
  u16 smaller;
  u8 at_24[64];
  u16 count;
  u8 at_90[18];
  level levels[1];
} texture;

// four numbers in a row
typedef struct { float at[4]; } four;

// twins in the version's other files that these call
void set_copy_002E5F50(register const texture *object, u8 *packet, int copy, u32 place);
u32 *past_two_002E7748(register u32 *object);
u32 first_word_002E7780(register const u32 *object);
u32 first_word_002E77B8(register const u32 *object);
void clear_two_002E78C0(register u32 *object);
float *put_four_002ED5B0(register float *numbers, register float first, register float second, register float third,
                         register float fourth);
float number_002ED600(register const four *numbers, register int which);
u32 *find_00322F40(const u32 *list, u32 key);
u32 *clear_two_00328EE8(u32 *object);
void share_out_00328FA0(void **list, int size, int count, u8 *memory);

/** 0x002E62D8: where a texture, its smaller copies and its colors are in the GS's memory put in a packet, and the same
 *  64 bits put where the caller says, each past the cache and then through it */
void set_places_002E62D8(register const texture *object, u8 *packet, u32 place, u32 colors, u64 *to) {
  if (object->smaller) {
    u32 next = place;
    int i;
    for (i = 0; i < object->count; i++) {
      const level *one = &object->levels[i];
      if (one->copy) set_copy_002E5F50(object, packet, one->copy, next);
      next = place + one->size / 256;
    }
  }
  {
    texture_place *at = (texture_place *)(packet + 32);
    volatile u64 *past = (volatile u64 *)((u32)at | 0x20000000);
    volatile u64 *to_past;
    at->place = place;
    at->colors = colors;
    *past = *(u64 *)at;
    to_past = (volatile u64 *)((u32)to | 0x20000000);
    *to = (*to_past = *(u64 *)at, *to_past);
  }
  return;
  return;
}

/** 0x002E7230: an object's word at 8 */
u32 word_at_8_002E7230(register u32 *object) { return *past_two_002E7748(object); }

/** 0x002E7280: an object's first word, as 0x002E77B8 gives it */
u32 first_word_002E7280(register const u32 *object) { return first_word_002E77B8(object); }

/** 0x002E7518: an object's first word, as 0x002E7780 gives it */
u32 first_word_002E7518(register const u32 *object) {
  return first_word_002E7780(object);
  goto end;
  goto end;
end:;
}

/** 0x002E75D8: the entry with a key in a list, as 0x00322F40 finds it, or 0 when none has it */
u32 *find_002E75D8(register const u32 *list, register u32 key) { return find_00322F40(list, key); }

/** 0x002E7880: an object's first two words cleared, as 0x002E78C0 does */
void clear_two_002E7880(register u32 *object) { clear_two_002E78C0(object); }

/** 0x002ED000: an object started with a list of four pieces of 104 bytes, kept in it from 16 on, and given back */
u32 *start_list_002ED000(register u32 *object) {
  clear_two_00328EE8(object);
  share_out_00328FA0((void **)object, 104, 4, (u8 *)(object + 4));
  return object;
}

/** 0x002ED308: four numbers in a row each multiplied by one, put in another row, and that row given back */
float *multiply_002ED308(register float *to, register float by, register const four *from) {
  put_four_002ED5B0(to, ee_mul(by, number_002ED600(from, 0)), ee_mul(by, number_002ED600(from, 1)),
                    ee_mul(by, number_002ED600(from, 2)), ee_mul(by, number_002ED600(from, 3)));
  return to;
}

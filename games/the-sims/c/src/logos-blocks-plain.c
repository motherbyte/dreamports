// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002E6C30
// to 0x002ED9A0 and that call no other, in a stretch the original's compiler was asked to leave plain: small steps on an
// object, on four numbers in a row and on a list, and a picture's bytes put in another order. Each is named by its
// address in the comment above it, with the table one reads where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-blocks-plain.json names it.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;

// a number that may be where a place is kept, so neither is read or written before its turn
typedef float __attribute__((may_alias)) number;

// where each byte of a picture's 64 comes from, twice over, for its even rows of blocks and its odd ones, which no twin
// rewrites
extern const u32 table_0039F410[];

// four numbers in a row
typedef struct { float at[4]; } four;

// an object in a list, by the one after it
typedef struct link { struct link *next; } link;

/** 0x002E6C30: an object's word at 68 */
u32 word_at_68_002E6C30(register const u32 *object) { return object[17]; }

/** 0x002E7320: an object's half word at 92 set to 1 */
void mark_002E7320(register u16 *object) { object[46] = 1; }

/** 0x002E7488: an object's first four words cleared, and the object given back */
u32 *clear_four_002E7488(register u32 *object) {
  object[0] = 0;
  object[1] = 0;
  object[2] = 0;
  object[3] = 0;
  return object;
}

/** 0x002E7748: where an object's word at 8 is */
u32 *past_two_002E7748(register u32 *object) { return object + 2; }

/** 0x002E7780: an object's first word */
u32 first_word_002E7780(register const u32 *object) { return object[0]; }

/** 0x002E77B8: an object's first word, as 0x002E7780 gives it */
u32 first_word_002E77B8(register const u32 *object) { return object[0]; }

/** 0x002E78C0: an object's first two words cleared, the second first */
void clear_two_002E78C0(register u32 *object) {
  object[1] = 0;
  object[0] = 0;
}

/** 0x002ED130: an object's word at 48 */
u32 word_at_48_002ED130(register const u32 *object) { return object[12]; }

/** 0x002ED168: one of the numbers in a row */
float number_002ED168(register const four *numbers, register int which) { return numbers->at[which]; }

/** 0x002ED1B0: two numbers put where a place says, which is moved past each */
void put_two_002ED1B0(register const number *numbers, register number **place) {
  number *at = *place;
  *at = numbers[0];
  *place = at + 1;
  at = *place;
  *at = numbers[1];
  *place = at + 1;
}

/** 0x002ED208: where one of the numbers in a row is */
float *where_002ED208(register float *numbers, register int which) { return numbers + which; }

/** 0x002ED248: four numbers in a row each kept between a lowest and a highest */
void keep_between_002ED248(register float *numbers, register float lowest, register float highest) {
  int i;
  for (i = 0; i < 4; i++) numbers[i] = ee_c_le(lowest, numbers[i]) ? ee_min(highest, numbers[i]) : lowest;
}

/** 0x002ED5B0: four numbers put in a row, and the row given back */
float *put_four_002ED5B0(register float *numbers, register float first, register float second, register float third,
                         register float fourth) {
  numbers[0] = first;
  numbers[1] = second;
  numbers[2] = third;
  numbers[3] = fourth;
  return numbers;
}

/** 0x002ED600: one of the numbers in a row, as 0x002ED168 gives it */
float number_002ED600(register const four *numbers, register int which) { return numbers->at[which]; }

/** 0x002ED648: the first object of a list taken out of it, or 0 when it has none */
link *take_first_002ED648(register link *list) {
  link *first = list->next;
  if (first) list->next = first->next;
  else {}
  return first;
}

/** 0x002ED6A8: an object, if there is one, put first in a list */
void put_first_002ED6A8(register link *list, register link *object) {
  if (object) {
    object->next = list->next;
    list->next = object;
  }
}

/** 0x002ED9A0: 256 bytes of a picture put in the order the table at 0x0039F410 says, 64 at a time, by its first half
 *  and its second in turn; always 0 */
int put_in_order_002ED9A0(const u8 *from, u8 *to) {
  u32 row, column, part;
  u32 place, entry, done;
  const u8 *at;
  at = from;
  done = 0;
  for (part = 0; part < 4; part++) {
    entry = (part & 1) * 64;
    for (row = 0; row < 16; row++) {
      for (column = 0; column < 4; column++) {
        place = table_0039F410[entry++];
        to[done++] = at[place];
      }
    }
    at += 64;
  }
  return 0;
}

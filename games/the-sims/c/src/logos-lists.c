// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run and that call no
// other: ones that go round a list or a run, or fill one. Each is named by its address in the comment above it, with
// what it reaches where the console keeps it, as games/the-sims/c/proof/addresses/logos-lists.json names it.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned short u16;

// the first object of a list each new one goes in front of
extern u32 list_first_003D02B8;
// a table objects are given as they're made, with a count of them in its word at 12
extern u32 table_003891B0[];

// how many bits a number with a sign is kept in, and the mask of its sign and every bit past it
typedef struct { int bits; u32 mask; } Width;
extern Width widths_003D3C60[4], widths_003D3C80[4], widths_003D3CA0[4], widths_003D3CC0[4];

/** 0x0020B0E0: an object's five runs of three words, from its word at 12, emptied, and the object given back */
u32 *empty_runs_0020B0E0(u32 *object) {
  u32 *first = &object[3], *second = &object[6], *third = &object[9], *fourth = &object[12], *fifth = &object[15];
  first[0] = 0;
  first[1] = 0;
  first[2] = 0;
  second[0] = 0;
  second[1] = 0;
  second[2] = 0;
  third[0] = 0;
  third[1] = 0;
  third[2] = 0;
  fourth[0] = 0;
  fourth[1] = 0;
  fourth[2] = 0;
  fifth[0] = 0;
  fifth[1] = 0;
  fifth[2] = 0;
  return object;
}

// one width put in its place in a table
#define PUT_WIDTH(to, size) { \
  Width width; \
  width.bits = size; \
  width.mask = 0xFFFFFFFFu << (size - 1); \
  to = width; \
}

// a table's four widths, after the original goes round the four with nothing to do for each
#define PUT_WIDTHS(widths, one, two, three, four) { \
  Width *table = widths; \
  int first = one, second = two, third = three, fourth = four, left = 3; \
  do left--; while (left != -1); \
  PUT_WIDTH(table[0], first) \
  PUT_WIDTH(table[1], second) \
  PUT_WIDTH(table[2], third) \
  PUT_WIDTH(table[3], fourth) \
}

/** 0x00215418: four tables of four widths filled, in one step that isn't 0, for everything */
void fill_widths_00215418(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  PUT_WIDTHS(widths_003D3C60, 2, 4, 6, 8)
  PUT_WIDTHS(widths_003D3C80, 5, 8, 13, 16)
  PUT_WIDTHS(widths_003D3CA0, 6, 11, 21, 32)
  PUT_WIDTHS(widths_003D3CC0, 2, 13, 21, 32)
}

/** 0x0024B868: an object taken out of the list, when it's in it */
void take_out_0024B868(const u32 *object) {
  u32 *at = &list_first_003D02B8;
  while (*at != 0) {
    if (*at == (u32)object) {
      *at = *(u32 *)*at;
      return;
    }
    at = (u32 *)*at;
  }
}

/** 0x0026A0F0: how many letters of 16 bits come before the 0 that ends them */
int length_0026A0F0(const u16 *text) {
  int count = 0;
  while (*text != 0) {
    text++;
    count++;
  }
  return count;
}

/** 0x0026A128: how many letters of 32 bits come before the 0 that ends them */
int length_0026A128(const u32 *text) {
  int count = 0;
  while (*text != 0) {
    text++;
    count++;
  }
  return count;
}

/** 0x0026A160: letters of 32 bits copied as letters of 16, up to the 0 that ends them, and a 0 after them */
void narrow_0026A160(u16 *to, const u32 *from) {
  while (*from != 0) *to++ = (u16)*from++;
  *to = 0;
}

/** 0x0026BD30: an object given its table, which counts one more, and given back */
u32 *counted_0026BD30(u32 *object) {
  object[0] = (u32)table_003891B0;
  table_003891B0[3]++;
  return object;
}

/** 0x0026F080: nothing to do */
void nothing_0026F080(void) {}

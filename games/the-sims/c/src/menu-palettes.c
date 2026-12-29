// Twins of three functions of The Sims's boot program, SLUS_205.73, that the main menu is the first part to run: the
// words of a run copied into an object's rows and back out, and the next half byte of a run, each named by its address
// in the comment above it. They call nothing.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned char u8;

// an object with rows of 256 words from 88 on
typedef struct { u8 before[88]; u32 rows[1][256]; } rows;

/** 0x00117B38: a row of an object's set from the run another's word at 24 leads to, 16 words when its word at 48 is set, and else 256 */
void put_row_00117B38(rows *object, const u32 *from, int row) {
  const u32 *run = (const u32 *)from[6];
  u32 i, whole = 256, count = 16;
  if (from[12] == 0) count = whole;
  for (i = 0; i < count; i++) object->rows[row][i] = run[i];
}

/** 0x00117B90: the run another's word at 24 leads to set from a row of an object's, 16 words when its word at 48 is set, and else 256 */
void take_row_00117B90(const rows *object, const u32 *to, int row) {
  u32 *run = (u32 *)to[6];
  u32 i, whole = 256, count = 16;
  if (to[12] == 0) count = whole;
  for (i = 0; i < count; i++) run[i] = object->rows[row][i];
}

/** 0x00134E80: the next half byte of an object's run: the upper half of the byte its word at 36 says when its word at 44 is set, which is then cleared, and else the lower half, with the place moved on and the word at 44 set */
u32 next_half_00134E80(u32 *object) {
  u32 half;
  if (object[11] != 0) {
    u8 value = ((const u8 *)object[5])[object[9]];
    object[11] = 0;
    half = value >> 4;
  } else {
    u8 value = ((const u8 *)object[5])[object[9]];
    object[11] = 1;
    object[9]++;
    half = value & 15;
  }
  return half;
}

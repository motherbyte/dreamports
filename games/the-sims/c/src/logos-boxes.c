// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002708B8
// to 0x002A39E8 and that call no other: objects made ready, and the corners of a box worked out. Each is named by its
// address in the comment above it, with every value it uses where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-boxes.json names them.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned short u16;

// tables objects are given as they're made, which no twin rewrites yet, each named by where the original has it: the
// first counts at 12 how many objects were given it
extern u32 table_003891C0[];
extern const char table_003C2F48[];

/** 0x002708B8: an object given its table, which counts one more, and given back */
u32 *counted_002708B8(u32 *object) {
  object[0] = (u32)table_003891C0;
  table_003891C0[3]++;
  return object;
}

/** 0x0028AD48: an object made ready, with 50 at 116, all ones at 120 and 3 at 100, the word at 108 and the 16 bits at
 *  0 and 2 cleared, and given back */
int *ready_0028AD48(int *object) {
  object[29] = 50;
  object[30] = -1;
  object[25] = 3;
  object[27] = 0;
  ((u16 *)object)[0] = 0;
  ((u16 *)object)[1] = 0;
  return object;
}

/** 0x002998B8: a box's two corners, each the box's size at 0 and 20 times its shares at 96, moved by the place at 48,
 *  and then the part of it that's inside the bounds at 80 and 88, across and down, whichever way round they are */
void inside_002998B8(float *object) {
  float across = object[0], down = object[5];
  object[28] = ee_add(ee_mul(object[24], across), object[12]);
  object[29] = ee_add(ee_mul(object[25], down), object[13]);
  object[30] = ee_add(ee_mul(object[26], across), object[12]);
  object[31] = ee_add(ee_mul(object[27], down), object[13]);
  if (ee_c_lt(object[20], object[22])) {
    object[32] = ee_max(object[20], object[28]);
    object[34] = ee_min(object[22], object[30]);
  } else {
    object[32] = ee_min(object[20], object[28]);
    object[34] = ee_max(object[22], object[30]);
  }
  if (ee_c_lt(object[21], object[23])) {
    object[33] = ee_max(object[21], object[29]);
    object[35] = ee_min(object[23], object[31]);
  } else {
    object[33] = ee_min(object[21], object[29]);
    object[35] = ee_max(object[23], object[31]);
  }
}

typedef struct { float x, y; } pair;
typedef struct { float x, y, z; } triple;

/** 0x002A07C0: an object made ready, with its table at 56, 22 at 16, two sizes at 24 and 32, three floats at 36 and its
 *  other words cleared, and given back */
u32 *ready_002A07C0(u32 *object) {
  pair size;
  triple edge;
  size.x = 0.92999995f;
  size.y = 0.90999997f;
  edge.x = 0.035f;
  edge.y = 0.0f;
  edge.z = 0.04f;
  object[14] = (u32)table_003C2F48;
  object[4] = 22;
  ((float *)object)[6] = size.x;
  ((float *)object)[8] = size.y;
  object[1] = 0;
  object[0] = 0;
  object[12] = 0;
  object[13] = 0;
  object[2] = 0;
  object[3] = 0;
  *(triple *)(object + 9) = edge;
  return object;
}

/** 0x002A39E8: ten things gone through with nothing to do for any, only for a step that isn't 0, of everything */
void ten_nothing_002A39E8(int step, int which) {
  int i;
  if (which != 0xFFFF || step == 0) return;
  for (i = 9; i != -1; i--) {}
}

// More twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run: how the
// game's own object starts, each named by its address in the comment above it, with every value it uses where the
// console keeps it, as games/the-sims/c/proof/addresses/start.json names them.

#include "ps2.h"

typedef unsigned int u32;

// what these twins reach by its address, named by where the original has it
extern const char table_003A7D28[], table_003C79A8[], table_003CD270[], table_003CD220[];
extern u32 object_003D0558;

/** 0x0032D668: an object given its two tables, its first word -1 and five more cleared, and given back */
u32 *start_0032D668(u32 *object) {
  object[7] = (u32)table_003CD270;
  object[0] = 0xFFFFFFFF;
  object[4] = (u32)table_003CD220;
  object[1] = 0;
  object[2] = 0;
  object[3] = 0;
  object[5] = 0;
  object[6] = 0;
  return object;
}

/** 0x002DCDA8: an object started, given its own table, cleared and kept as the game's, and given back */
u32 *start_002DCDA8(u32 *object) {
  start_0032D668(object);
  object[8] = 0;
  object[11] = 0;
  object[7] = (u32)table_003C79A8;
  object[12] = 0;
  object[13] = 0;
  object[14] = 0;
  object_003D0558 = (u32)object;
  return object;
}

/** 0x00100140: the game's own object started, on top of what 0x002DCDA8 starts, and given back */
u32 *start_00100140(u32 *object) {
  start_002DCDA8(object);
  object[17] = 0;
  object[7] = (u32)table_003A7D28;
  object[19] = 0;
  object[20] = 0;
  return object;
}

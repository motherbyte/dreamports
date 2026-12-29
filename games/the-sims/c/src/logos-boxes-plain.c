// Twins of three functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run, as in
// logos-boxes.c, each named by its address in the comment above it. The first calls 0x0031AD10,
// and the others nothing.
//
// The original's makers built this part with nothing optimised, unlike the rest, so it's in a file of its own, which
// `match` builds the same way.

#include "ps2.h"

typedef unsigned int u32;

// the twin in logos.c that the first calls
void table_0031AD10(u32 *object);

/** 0x00297228: an object given its table by 0x0031AD10, and given back */
u32 *start_00297228(register u32 *object) {
  table_0031AD10(object);
  return object;
}

/** 0x00297348: an object's first word */
u32 first_word_00297348(register const u32 *object) {
  return object[0];
}

/** 0x00298DA0: an object's words at 4 and 8 cleared, and the object given back */
u32 *clear_two_00298DA0(register u32 *object) {
  object[1] = 0;
  object[2] = 0;
  return object;
}

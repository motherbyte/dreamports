// Twins of functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run, as in logos-trees.c,
// each named by its address in the comment above it: sums on three floats, and places in the second vector unit's
// memory. They call nothing.
//
// The original's makers built this part with nothing optimised, unlike the rest, so it's in a file of its own, which
// `match` builds the same way.

#include "ps2.h"

typedef unsigned int u32;
typedef struct { u32 at_0, at_4, at_8, at_12; } sixteen;

// a word in the second vector unit's memory: how many sixteen bytes in from its start something is, and one more
#define COUNT_1100CE5C (*(volatile int *)0x1100CE5C)

/** 0x0030F048: the count at 0x1100CE5C set to 663 and 173 more for each of a number */
void set_count_0030F048(int number) { COUNT_1100CE5C = number * 173 + 663; }

/** 0x0030F088: where the sixteen bytes before the count at 0x1100CE5C are in the second vector unit's memory */
u32 where_0030F088(void) { return ((COUNT_1100CE5C - 1) << 4) + 0x1100C000; }

/** 0x0030F170: nothing to do */
void nothing_0030F170(void) {}

/** 0x003145C0: three floats each multiplied by one, and given back */
float *scale_003145C0(register float *three, register float by) {
  three[0] = ee_mul(three[0], by);
  three[1] = ee_mul(three[1], by);
  three[2] = ee_mul(three[2], by);
  return three;
}

/** 0x00314678: the squares of three floats added up */
float squares_00314678(register const float *three) {
  return ee_add(ee_add(ee_mul(three[0], three[0]), ee_mul(three[1], three[1])), ee_mul(three[2], three[2]));
}

/** 0x00314A68: an object given back as it is */
u32 *same_00314A68(register u32 *object) { return object; }

/** 0x003150D0: where one of an object's sixteen bytes is, by its number */
sixteen *one_of_003150D0(register sixteen *object, register int which) { return &object[which]; }

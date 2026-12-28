// A twin of a function of The Sims's boot program, SLUS_205.73, that the main menu is the first part to run, as in
// menu-leaf.c, named by its address in the comment above it. It calls nothing.
//
// The original's makers built this part with nothing optimised, unlike the rest, so it's in a file of its own, which
// `match` builds the same way.

#include "ps2.h"

typedef unsigned int u32;

// what an object's word at 4 points to, as far as this twin reads it
typedef struct { u32 at_0, at_4, at_8, at_12, at_16; } pointed;

/** 0x00299158: the word at 16 of what an object's word at 4 points to, less the object's own word at 16 */
int ahead_00299158(register const u32 *object) {
  return (int)(((const pointed *)object[1])->at_16 - object[4]);
}

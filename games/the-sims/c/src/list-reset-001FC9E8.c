// Twins of two functions of The Sims's boot program, SLUS_205.73, that call no other: one does nothing, and one
// empties an object's list. Each is named by its address in the comment above it.

typedef unsigned int u32;

/** 0x001FC9E0: nothing */
void nothing_001FC9E0(void) {}

/** 0x001FC9E8: an object's list of 16-byte entries emptied, its end at 4 put back to its start at 0, with its words at
 *  84 and 88 set to -1, and -1 given back */
int reset_001FC9E8(u32 *object) {
  u32 start = object[0];
  u32 end = object[1];
  u32 span = end - start;
  while (start != end) start += 16;
  object[22] = (u32)-1;
  object[1] = end - span;
  object[21] = (u32)-1;
  return -1;
}

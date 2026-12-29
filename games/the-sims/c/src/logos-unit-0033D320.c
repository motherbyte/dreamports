// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x0033D320 to
// 0x0033D960 and that call no other: small steps on the console's vector units. Each is named by its
// address in the comment above it.

#include "ps2.h"

typedef unsigned short u16;
typedef unsigned int u32;

// The original sets the units going with the console's own instructions, which C has no words for. A Dreamport asks the
// kit's units for the same, and only `match`'s build has the instructions themselves.
#ifdef MATCHING
#define UNIT_READ(value, which) __asm__ __volatile__("cfc2 %0,$vi" #which : "=r"(value))
#define UNIT_WRITE(which, value) __asm__ __volatile__("ctc2 %0,$vi" #which : : "r"(value))
#else
#define UNIT_READ(value, which) ((value) = vu0_cfc2(which))
#define UNIT_WRITE(which, value) vu0_ctc2(which, value)
#endif

/** 0x0033D320: vector unit 0 started again */
void restart_unit_0033D320(void) {
  u32 value;
  UNIT_READ(value, 28);
  value |= 2;
  UNIT_WRITE(28, value);
}

/** 0x0033D788: four words of vector unit 0's memory copied out, from a place counted in sixteen bytes, and where to */
u32 *read_unit_0033D788(u32 *to, u16 from) {
  const u32 *at = (const u32 *)(0x11004000 + (from & 0xFF) * 16);
  u32 first = at[0], second = at[1], third = at[2], fourth = at[3];
  to[0] = first;
  to[1] = second;
  to[2] = third;
  to[3] = fourth;
  return to;
}

/** 0x0033D7D0: vector unit 1 started again */
void restart_unit_0033D7D0(void) {
  u32 value;
  UNIT_READ(value, 28);
  value |= 0x200;
  UNIT_WRITE(28, value);
}

/** 0x0033D960: vector unit 1 set to run from a place of its code */
void run_unit_0033D960(u16 from) { UNIT_WRITE(31, from); }

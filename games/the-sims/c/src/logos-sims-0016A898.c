// The twin of a function of The Sims's boot program, SLUS_205.73, that making a Sim for Get a Life runs at 0x0016A898
// and that calls another, already made: an object started, with its table at 8, its speaker at 24 started, and what
// else it keeps cleared.

typedef unsigned char u8;
typedef unsigned int u32;

// the table the object is given as it's made, which no twin rewrites
extern const u32 table_003AEBF0[];

// the twin in logos-steps-0011E2D0.c that this calls
u32 *start_0012D0E0(u32 *object);

/** 0x0016A898: an object started: its first word cleared, its table at 8, its speaker at 24 started, its first word
 *  set to 3, and its words at 12, 16, 2356 and 2360 cleared, and the object given back */
u32 *start_0016A898(u32 *object) {
  // two locals of 16 bytes the original keeps on its stack, one set to 0 before the call and one set to 3 after it;
  // its compiler puts the object's word first
  u32 kept_zero[4];
  u32 kept_three[4];
  kept_zero[0] = 0;
  object[0] = 0;
  object[2] = (u32)table_003AEBF0;
  start_0012D0E0((u32 *)((u8 *)object + 24));
  kept_three[0] = 3;
  object[0] = 3;
  object[3] = 0;
  object[4] = 0;
  object[589] = 0;
  object[590] = 0;
  return object;
}

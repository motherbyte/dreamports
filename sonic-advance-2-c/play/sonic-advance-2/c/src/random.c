// The game's random numbers, each made from the two before it.
#include "random.h"
#include "time.h"

extern u32 gRngPrevValue;
extern u32 gRngValue;

/** Random, 0x080854DC: the next random number, the top half of the sum of the last two and a constant. */
u16 Random(void) {
  u32 next;
  u32 *previous = &gRngPrevValue;
  u32 *value = &gRngValue;
  u32 before = *previous;

  gRngPrevValue = *value;
  next = before + 0x37119371;
  next += *value;
  gRngValue = next;
  TIME(0x080854DC, 0x080854F0, BACK, IW, IW, IW, IW, IW);
  return ((u16 *)&gRngValue)[1];
}

/** SeedRng, 0x08085500: the two numbers the next ones come from. */
void SeedRng(u32 previous, u32 value) {
  gRngPrevValue = previous;
  gRngValue = value;
  TIME(0x08085500, 0x08085508, BACK, IW, IW);
}

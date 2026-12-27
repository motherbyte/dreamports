// Twins of two functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run and that call no
// other. The original's code has branches in both that can't go one of their ways, which the game's
// proof/unreachable.json lists. Each is named by its address in the comment above it, with what it reaches where the
// console keeps it, as games/the-sims/c/proof/addresses/logos-ranges.json names it.

#include "ps2.h"

typedef unsigned int u32;

extern float corners_0035EE48[6][4];

/** 0x00156A30: six sets of four floats the start-up fills, in one step that isn't 0, for everything */
void fill_corners_00156A30(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  for (int i = 0; i < 6; i++) for (int k = 0; k < 4; k++) corners_0035EE48[i][k] = 0.0f;
  corners_0035EE48[0][0] = 0.5f;
  corners_0035EE48[1][1] = -0.5f;
  corners_0035EE48[1][2] = 2.0f;
  corners_0035EE48[2][1] = 0.5f;
  corners_0035EE48[2][2] = 2.0f;
  corners_0035EE48[3][0] = -0.5f;
  corners_0035EE48[4][2] = 2.0f;
}

/** 0x0015E010: an object's range started, from 0 to a half with its value at 0, held inside it */
void start_range_0015E010(u32 *object) {
  float *range = (float *)&object[5];
  object[9] = 1;
  range[2] = 0.0f;
  range[0] = 0.0f;
  range[1] = 0.5f;
  range[2] = range[2] < range[0] ? range[0] : range[2] < range[1] ? range[2] : range[1];
  object[4] = 0;
}

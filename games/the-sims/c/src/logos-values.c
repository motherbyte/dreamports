// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run and that call no
// other: mostly the values its start-up fills, in one step that's asked for by its number, for everything at once. Each
// is named by its address in the comment above it, with every value it uses where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-values.json names them.

#include "ps2.h"

typedef unsigned int u32;

// what these twins reach by its address, named by where the original has it
extern const char table_003AB5D8[];
extern u32 *value_0035E844;
extern u32 cleared_0035EA00[3], cleared_0035EA0C[3];
extern float pairs_0035EAA0[3][2], pairs_0035EAB8[3][2], pair_003CFA38[2];
extern float pairs_003CFA60[8][2], pair_003CFC40[2], pairs_003D0790[2][2], pairs_003D07A0[2][2];
extern float place_0035ECE0[3], size_0035ECF0[3], colours_0035ED00[4][3];

// whether the start-up is at a step that isn't 0, for everything
static int starts(int step, int which) {
  return which == 0xFFFF && step != 0;
}

/** 0x0011E548: whether some bits of one of an object's words are set, and those bits cleared */
int take_bits_0011E548(u32 *object, u32 which, u32 bits) {
  u32 *word = &object[1 + which];
  if ((*word & bits) == 0) return 0;
  *word &= ~bits;
  return 1;
}

/** 0x001246E8: two runs of three words cleared */
void clear_words_001246E8(int step, int which) {
  if (!starts(step, which)) return;
  for (int i = 0; i < 3; i++) cleared_0035EA0C[i] = 0;
  for (int i = 0; i < 3; i++) cleared_0035EA00[i] = cleared_0035EA0C[i];
}

/** 0x00130200: seven pairs of floats filled */
void fill_pairs_00130200(int step, int which) {
  if (!starts(step, which)) return;
  pairs_0035EAA0[0][0] = -0.14f;
  pairs_0035EAA0[0][1] = 0.74f;
  pairs_0035EAA0[1][0] = -0.059f;
  pairs_0035EAA0[1][1] = -0.25f;
  pairs_0035EAA0[2][0] = 0.66f;
  pairs_0035EAA0[2][1] = 0.65f;
  pairs_0035EAB8[0][0] = 0.0f;
  pairs_0035EAB8[0][1] = 0.0f;
  pairs_0035EAB8[1][0] = 0.0f;
  pairs_0035EAB8[1][1] = -0.2f;
  pairs_0035EAB8[2][0] = 0.0f;
  pairs_0035EAB8[2][1] = 0.0f;
  pair_003CFA38[0] = 0.49f;
  pair_003CFA38[1] = 0.0f;
}

/** 0x00133858: where a value is in a list in order, found by halves, or -1 when it isn't there */
int find_00133858(u32 value, const u32 *list, int count) {
  if (count == 0) return -1;
  int first = 0, last = count - 1;
  while (first < last) {
    int middle = (first + last) >> 1;
    if (list[middle] < value) first = middle + 1;
    else last = middle;
  }
  return list[first] == value ? first : -1;
}

/** 0x0013B208: an object started, with its table, a 2 and four words cleared, and given back */
u32 *start_0013B208(u32 *object) {
  object[0] = 2;
  object[1] = 0;
  object[2] = 0;
  object[3] = 0;
  object[4] = 0;
  object[5] = (u32)table_003AB5D8;
  return object;
}

/** 0x0013BC68: eight pairs of floats filled */
void fill_pairs_0013BC68(int step, int which) {
  if (!starts(step, which)) return;
  pairs_003CFA60[0][0] = 0.184375f;
  pairs_003CFA60[0][1] = 0.175f;
  pairs_003CFA60[1][0] = 0.2f;
  pairs_003CFA60[1][1] = 0.28f;
  pairs_003CFA60[3][0] = 0.6390625f;
  pairs_003CFA60[3][1] = 0.545f;
  pairs_003CFA60[4][0] = 0.5428125f;
  pairs_003CFA60[4][1] = 0.26624998f;
  pairs_003CFA60[5][0] = 0.603125f;
  pairs_003CFA60[5][1] = 0.29583329f;
  pairs_003CFA60[6][0] = 0.603125f;
  pairs_003CFA60[6][1] = 0.05f;
  pairs_003CFA60[7][0] = 0.603125f;
  pairs_003CFA60[7][1] = 0.05f;
}

/** 0x00141A80: a place, a size and four colours filled */
void fill_colours_00141A80(int step, int which) {
  if (!starts(step, which)) return;
  place_0035ECE0[0] = 70.0f;
  place_0035ECE0[1] = -150.0f;
  place_0035ECE0[2] = 200.0f;
  size_0035ECF0[0] = 1.0f;
  size_0035ECF0[1] = 1.0f;
  size_0035ECF0[2] = 1.0f;
  colours_0035ED00[0][0] = 1.0f;
  colours_0035ED00[0][1] = 1.0f;
  colours_0035ED00[0][2] = 0.9f;
  colours_0035ED00[1][0] = 1.0f;
  colours_0035ED00[1][1] = 0.93f;
  colours_0035ED00[1][2] = 0.79f;
  colours_0035ED00[2][0] = 0.91f;
  colours_0035ED00[2][1] = 0.87f;
  colours_0035ED00[2][2] = 1.0f;
  colours_0035ED00[3][0] = 0.93f;
  colours_0035ED00[3][1] = 0.85f;
  colours_0035ED00[3][2] = 0.97f;
}

/** 0x001561E8: a pair of floats filled, -1 and 1 */
void fill_pair_001561E8(int step, int which) {
  if (!starts(step, which)) return;
  pair_003CFC40[0] = -1.0f;
  pair_003CFC40[1] = 1.0f;
}

/** 0x00159120: two pairs of floats filled */
void fill_pairs_00159120(int step, int which) {
  if (!starts(step, which)) return;
  pairs_003D0790[0][0] = 0.2f;
  pairs_003D0790[0][1] = 0.13f;
  pairs_003D0790[1][0] = 0.6f;
  pairs_003D0790[1][1] = 0.6f;
}

/** 0x0015B440: two pairs of floats filled, as 0x00159120 fills its own */
void fill_pairs_0015B440(int step, int which) {
  if (!starts(step, which)) return;
  pairs_003D07A0[0][0] = 0.2f;
  pairs_003D07A0[0][1] = 0.13f;
  pairs_003D07A0[1][0] = 0.6f;
  pairs_003D07A0[1][1] = 0.6f;
}

/** 0x00162EB0: one of an object's words when the game is at 3, and 1 when it isn't */
u32 word_00162EB0(const u32 *object) {
  const u32 *at = *(const u32 **)value_0035E844[1];
  return at[0] == 3 ? object[110] : 1;
}

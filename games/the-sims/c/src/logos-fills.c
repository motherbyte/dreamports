// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run to fill the
// values its start-up fills: eight that ask another function, in logos-numbers.c, to fill everything it fills, and one
// that clears two objects and fills twelve pairs of floats itself. Each is named by its address in the comment above
// it, with what it reaches where the console keeps it, as games/the-sims/c/proof/addresses/logos-fills.json names it.

typedef unsigned int u32;

/** two floats, one after the other */
typedef struct { float x, y; } pair;

extern u32 object_00365290[8], object_003652B0[8];
extern pair pair_003D0078, pair_003D0080, pair_003D0088, pair_003D0090, pair_003D0098, pair_003D00A0, pair_003D00A8;
extern pair pair_003D00B0, pair_003D00C0, pair_003D00C8, pair_003D00D0, pair_003D00D8;

void clear_001A2590(u32 *object);
void fill_pairs_001664A0(int step, int which);
void fill_four_00186A40(int step, int which);
void fill_pairs_001982A8(int step, int which);
void fill_less_001A2528(int step, int which);
void fill_less_001A7D90(int step, int which);
void fill_pairs_001C9CB0(int step, int which);
void fill_pairs_001DAD58(int step, int which);
void fill_pairs_001DD268(int step, int which);

/** 0x00166520: what 0x001664A0 fills, filled */
void fill_all_00166520(void) { fill_pairs_001664A0(1, 0xFFFF); }

/** 0x00186C08: what 0x00186A40 fills, filled */
void fill_all_00186C08(void) { fill_four_00186A40(1, 0xFFFF); }

/** 0x00198508: what 0x001982A8 fills, filled */
void fill_all_00198508(void) { fill_pairs_001982A8(1, 0xFFFF); }

/** 0x001A2628: what 0x001A2528 fills, filled */
void fill_all_001A2628(void) { fill_less_001A2528(1, 0xFFFF); }

/** 0x001A7E90: what 0x001A7D90 fills, filled */
void fill_all_001A7E90(void) { fill_less_001A7D90(1, 0xFFFF); }

/** 0x001C9D70: what 0x001C9CB0 fills, filled */
void fill_all_001C9D70(void) { fill_pairs_001C9CB0(1, 0xFFFF); }

/** 0x001DAE90: what 0x001DAD58 fills, filled */
void fill_all_001DAE90(void) { fill_pairs_001DAD58(1, 0xFFFF); }

/** 0x001DD2E8: what 0x001DD268 fills, filled */
void fill_all_001DD2E8(void) { fill_pairs_001DD268(1, 0xFFFF); }

/** 0x001E2AF0: two objects cleared and twelve pairs of floats filled */
void fill_pairs_001E2AF0(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  clear_001A2590(object_00365290);
  clear_001A2590(object_003652B0);
  pair_003D0078.x = 0.775f;
  pair_003D0078.y = 0.05f;
  pair_003D0080.x = 0.932f;
  pair_003D0080.y = 0.05f;
  pair_003D0088.x = 0.842f;
  pair_003D0088.y = 0.0625f;
  pair_003D0090.x = 0.855f;
  pair_003D0090.y = 0.0625f;
  pair_003D0098.x = 0.885f;
  pair_003D0098.y = 0.0625f;
  pair_003D00A0.x = 0.96f;
  pair_003D00A0.y = 0.11f;
  pair_003D00A8.x = 0.75f;
  pair_003D00A8.y = 0.0f;
  pair_003D00B0.x = 0.96f;
  pair_003D00B0.y = 0.1f;
  pair_003D00C0.x = 0.0f;
  pair_003D00C0.y = 0.0f;
  pair_003D00C8.x = 0.0f;
  pair_003D00C8.y = 0.0f;
  pair_003D00D0.x = -0.74f;
  pair_003D00D0.y = 0.205f;
  pair_003D00D8.x = 0.0f;
  pair_003D00D8.y = 0.57f;
}

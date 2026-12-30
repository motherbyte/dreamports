// Twins of two functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x0011E370
// and 0x0011E4C0 and that call another, already made: which buttons of each of eight pads are down, and which of
// them a bit asks for.

typedef unsigned int u32;

// what one of the eight pads keeps: a word, then the two masks of sixteen buttons
typedef struct { u32 before; u32 first[8]; u32 second[8]; } pad_masks;

// the eight pads whose buttons these read
extern const u32 *const pads_00392580[8];

// the twin in logos-steps-002D90E8.c that these call
u32 down_002DAC88(const u32 *all, int mask);

/** 0x0011E370: each pad's buttons read into its two masks of sixteen: a button that's up is set in the second and
 *  cleared in the first, one that's down and set in the second moves to the first, and any other that's down is cleared
 *  in the first, so the first has those pressed since the last time */
void read_pads_0011E370(pad_masks *state) {
  int i, bit;
  for (i = 0; i < 8; i++) {
    u32 down = down_002DAC88(pads_00392580[i], -1);
    for (bit = 0; bit < 16; bit++) {
      u32 mask = 1u << bit;
      if ((down & mask) != 0 && (state->second[i] & mask) != 0) {
        state->first[i] |= mask;
        state->second[i] &= ~mask;
      } else if (down_002DAC88(pads_00392580[i], mask) == 0) {
        state->second[i] |= mask;
        state->first[i] &= ~mask;
      } else {
        state->first[i] &= ~mask;
      }
    }
  }
}

/** 0x0011E4C0: whether a bit of a pad's buttons is down */
int pad_down_0011E4C0(void *unused, int pad, u32 mask) {
  return down_002DAC88(pads_00392580[pad], mask) != 0;
}

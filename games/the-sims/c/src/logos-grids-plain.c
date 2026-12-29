// Twins of two functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run: grids of four
// rows of four numbers in the second vector unit's memory, made from others there by the twins in logos-grids.c. Each
// is named by its address in the comment above it.
//
// The original's makers built this part with nothing optimised, unlike the rest, so it's in a file of its own, which
// `match` builds the same way.

typedef unsigned int u32;
typedef struct { float at[4][4]; } grid;

// the twins in logos-grids.c that these call
void multiply_00324198(grid *to, const grid *rows, const grid *columns);
u32 *copy_003243D0(u32 *to, const u32 *from);

// the word of the second vector unit's memory whose bits say what the grids are made from
#define FLAGS_1100C7A0 (*(volatile u32 *)0x1100C7A0)

/** 0x0030F668: the grid at 0x1100C2A0 made when either of two bits says so: the one at 0x1100C260 times the one at
 *  0x1100C3E0, or a copy of the second alone when a third bit isn't set */
void make_grid_0030F668(void) {
  if (FLAGS_1100C7A0 & 0x180) {
    if (FLAGS_1100C7A0 & 0x200) {
      multiply_00324198((grid *)0x1100C2A0, (const grid *)0x1100C260, (const grid *)0x1100C3E0);
    } else {
      copy_003243D0((u32 *)0x1100C2A0, (const u32 *)0x1100C3E0);
    }
  }
}

/** 0x0030F6F8: the grid at 0x1100C360 made the one at 0x1100C320 times the one at 0x1100C710 */
void make_grid_0030F6F8(void) {
  multiply_00324198((grid *)0x1100C360, (const grid *)0x1100C320, (const grid *)0x1100C710);
}

// Twins of three functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x00335610,
// 0x00335728 and 0x00335788: they make a film's blocks of colors, eight or sixteen at a time, in the console's 128-bit
// instructions, which the kit has a word for each of (kit/ps2/c/mmi.h). Each is named by its address in the comment
// above it, with what it reaches where the console keeps it, as games/the-sims/c/proof/addresses/film-blocks-00335610.json
// names it.

#include "mmi.h"

typedef uint32_t u32;
typedef uint64_t u64;

/** blocks to be put together with those already there, by the rows above and below: where to, how many bytes along the
 *  rows start, how many rows are in the first blocks and in those under them, how far apart rows are, and where the two
 *  halves of each row are read */
typedef struct {
  u32 to, along;
  int first, under;
  u32 apart, left, right;
} mixture;

// a load or a store of sixteen bytes leaves out the last four bits of where it is
#define QUAD(place) (*(ee_quad *)(uintptr_t)((place) & ~15u))
#define EIGHT(place) (*(const u64 *)(uintptr_t)(place))
#define NOTHING ((ee_quad){ .d = { 0, 0 } })

// what these twins reach by its address, named by where the original has it: 255 eight times
extern const ee_quad table_003357D0[1];

// a row of eight colors and the row a color along, added up
#define ROW(into) do { \
  ee_quad row = ee_pcpyld((ee_quad){ .d = { EIGHT(right) } }, (ee_quad){ .d = { EIGHT(left) } }), next; \
  ee_mtsab(along, 0); \
  row = ee_qfsrv(row, row); \
  ee_mtsab(1, 0); \
  next = ee_qfsrv(NOTHING, row); \
  into = ee_paddh(ee_pextlb(NOTHING, row), ee_pextlb(NOTHING, next)); \
} while (0)

// sixteen numbers held from 0 to 255
#define HELD(numbers) ee_pmaxh(ee_pminh(numbers, most), NOTHING)

/** 0x00335610: two columns of blocks, each color the middle of four beside one another, half a color along and half a row
 *  down, and then of that and the one already there */
void mix_blocks_00335610(const mixture *object) {
  const ee_quad two = ee_psllh(ee_psrlh(ee_pnor(NOTHING, NOTHING), 15), 1);
  u32 left = object->left, right = object->right, to = object->to;
  const u32 along = object->along, apart = object->apart;
  int more = 1;
  for (;;) {
    ee_quad above, below;
    int rows = object->first, under = 1;
    ROW(above);
    left += apart;
    if (rows == 0) goto blocks_done;
    do {
      do {
        ee_quad sum;
        right += apart;
        ROW(below);
        rows--;
        left += apart;
        sum = ee_psrlh(ee_paddh(ee_paddh(below, above), two), 2);
        above = below;
        sum = ee_paddh(sum, QUAD(to));
        sum = ee_paddh(sum, ee_psrlh(ee_pcgth(sum, NOTHING), 15));
        QUAD(to) = ee_psrlh(sum, 1);
        to += apart << 1;
      } while (rows > 0);
    blocks_done:
      // the blocks under these start 320 bytes on, and the original looks at the low half of how many rows they have
      left += 320;
      right += 320;
      rows = object->under;
    } while (under-- > 0 && (rows & 0xFFFF));
    left = object->left + 64;
    right = object->right + 64;
    to = object->to + 128;
    if (!more) break;
    more = 0;
  }
}

/** 0x00335728: 24 rows of sixteen colors made from what was guessed and how far off it was, each held from 0 to 255 */
void add_up_00335728(u32 to, u32 from, u32 off) {
  const ee_quad most = QUAD((u32)(uintptr_t)table_003357D0);
  int left;
  for (left = 24; left; left--) {
    ee_quad one = HELD(ee_paddh(QUAD(from), QUAD(off)));
    ee_quad other = HELD(ee_paddh(QUAD(from + 16), QUAD(off + 16)));
    QUAD(to) = ee_ppacb(other, one);
    from += 32;
    off += 32;
    to += 16;
  }
}

/** 0x00335788: 24 rows of sixteen numbers made colors, each held from 0 to 255 */
void hold_00335788(u32 to, u32 from) {
  const ee_quad most = QUAD((u32)(uintptr_t)table_003357D0);
  int left;
  for (left = 24; left; left--) {
    ee_quad one = HELD(QUAD(from)), other = HELD(QUAD(from + 16));
    QUAD(to) = ee_ppacb(other, one);
    from += 32;
    to += 16;
  }
}

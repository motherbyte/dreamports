// The twin of a function of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x0033C060
// and that calls another, already made: a step of the console's own libraries, which fills in how the graphics chip
// draws.

typedef unsigned long long u64;
typedef long long s64;

/** how the graphics chip draws: eight of its registers, each a value and the register's number */
typedef struct {
  u64 picture, picture_at;
  u64 depth, depth_at;
  u64 middle, middle_at;
  u64 edges, edges_at;
  u64 plain, plain_at;
  u64 held, held_at;
  u64 dots, dots_at;
  u64 test, test_at;
} drawing;

#ifdef MATCHING
// what was stored before is there before what comes after
#define LANDED() __asm__("sync")
#else
#define LANDED()
#endif

// a twin in another of the version's files that this calls
short depth_room_0033C818(short kind, short wide, short high);

/** 0x0033C060: how the chip draws in a picture of a kind, so wide and high, with its middle at 2,048: whether depths
 *  are compared and how, or never kept when they aren't, and the kind of depths. It gives back 8, how many registers
 *  it is */
int set_drawing_0033C060(drawing *to, short kind, short wide, short high, short compare, short depths) {
  to->picture_at = 0x4C;
  to->picture = (u64)(((wide + 63) >> 6) & 0x3F) << 16 | (u64)(kind & 0xF) << 24;
  to->depth_at = 0x4E;
  if (compare == 0) {
    to->depth = (s64)depth_room_0033C818(kind, wide, high) | (u64)(depths & 0xF) << 24 | (u64)1 << 32;
  } else {
    to->depth = (s64)depth_room_0033C818(kind, wide, high) | (u64)(depths & 0xF) << 24;
  }
  to->middle_at = 0x18;
  to->middle = (u64)(2048 - (s64)(short)(wide >> 1)) << 4 | (u64)(2048 - (s64)(short)(high >> 1)) << 36;
  to->edges_at = 0x40;
  to->edges = (u64)(wide - 1) << 16 | (u64)(high - 1) << 48;
  to->plain_at = 0x1A;
  to->plain |= 1;
  to->held_at = 0x46;
  to->held |= 1;
  to->dots_at = 0x45;
  if (kind & 2) to->dots |= 1;
  else to->dots &= ~(u64)1;
  to->test_at = 0x47;
  if (compare != 0) to->test = (u64)(compare & 3) << 17 | 0x10000;
  else to->test = 0x30000;
  LANDED();
  return 8;
}

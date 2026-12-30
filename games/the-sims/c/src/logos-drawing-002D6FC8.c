// A twin of a function of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x002D6FC8 and
// that calls others, already made: two blocks of what the GS is told, each a tag, how a picture is drawn and what clears
// it. It's named by its address in the comment above it.

typedef unsigned int u32;
typedef unsigned long long u64;
typedef long long s64;
typedef unsigned int u128 __attribute__((mode(TI)));

/** a value for the GS, and which of its registers it's for */
typedef struct { u64 value, which; } setting;

/** how the graphics chip draws: the value of each of eight registers and the register's number */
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

/** what clears a part of the screen: a test that lets every dot through, a flat box, and the test to go on with */
typedef struct { setting every, shape, color, from, to, after; } clear_box;

/** a picture's packet tag: how many rows, whether it's the last, how many registers, and which */
typedef struct { u64 nloop : 15, eop : 1, unused : 44, nreg : 4; u64 reg : 4, rest : 60; } tag_bits;
typedef union { u128 whole; tag_bits bits; } tag;

/** one of two blocks of what the GS is told */
typedef struct { tag picture_tag; drawing drawn; clear_box cleared; } block;

/** the screen's two blocks, past everything before them */
typedef struct { u32 before[32]; block first, second; } canvas;

// twins in the version's other files that these call
int set_drawing_0033C060(drawing *to, short kind, short wide, short high, short compare, short depths);
int fill_clear_0033C248(clear_box *box, short test, short x, short y, short wide, short high, unsigned char r,
                        unsigned char g, unsigned char b, unsigned char a, u32 z);

// where the console clears sixteen bytes it leaves out the address's last four bits; only `match`'s build keeps the
// address as it is, so its compiler makes the same `sq` the original has
#ifdef MATCHING
#define CLEAR_TAG(which) (object->which.picture_tag.whole = 0)
#else
#define CLEAR_TAG(which) (*(u128 *)((u32)&object->which.picture_tag & ~15u) = 0)
#endif

// one of the two blocks filled in as the other is
#define PREPARE(which, b) \
  set_drawing_0033C060(&object->which.drawn, kind, wide, high, compare, depths); \
  object->which.drawn.picture = (object->which.drawn.picture & ~0x1FFULL) | (u64)((b) & 0x1FF); \
  if (compare == 0) { \
    object->which.drawn.depth = (s64)base | (u64)(depths & 0xF) << 24 | (u64)1 << 32; \
  } else { \
    object->which.drawn.depth = (s64)base | (u64)(depths & 0xF) << 24; \
  } \
  CLEAR_TAG(which); \
  object->which.picture_tag.bits.nloop = 14; \
  object->which.picture_tag.bits.eop = 1; \
  object->which.picture_tag.bits.nreg = 1; \
  object->which.picture_tag.bits.reg = 14; \
  fill_clear_0033C248(&object->which.cleared, compare, 2048 - (wide >> 1), 2048 - (high >> 1), wide, high, 0, 0, 0, \
                      0, 0)

/** 0x002D6FC8: two blocks of what the GS is told filled in alike for a picture so wide and high, of a kind, at the
 *  middle of the screen: how it's drawn, with the nine bits at the start of that number from the first or second value
 *  given, its depth from the base given and the depths asked for and whether depths are compared, its tag, and what
 *  clears it with the test given. The last value given isn't looked at */
void prepare_002D6FC8(canvas *object, short wide, short high, short kind, short first_bits, short second_bits,
                      short base, short compare, short depths, short unused) {
  PREPARE(first, first_bits);
  PREPARE(second, second_bits);
}

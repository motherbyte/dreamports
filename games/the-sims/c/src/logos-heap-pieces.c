// Twins of three functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run: a piece of the
// game's heap found by its size or by its place, and a piece's front given to the block before it. Each is named by its
// address in the comment above it, and works on the heap logos-memory.c shares out.

typedef unsigned int u32;

/** a block of the heap and the heap itself, as in logos-memory.c */
typedef struct block {
  struct block *behind;
  u32 free : 1, size : 31;
  struct block *before, *after;
} __attribute__((may_alias)) block;
typedef struct { block *first, *last, *start, *end; u32 too_big; } __attribute__((may_alias)) heap;

// the twins in logos-memory.c and memory-moves.c that these call
void *use_block_00326CE8(heap *in, void *piece, u32 size, block *from, u32 more, u32 more_too);
void *move_00343208(char *to, const char *from, int left);

#define BEYOND(of) ((block *)((u32)(of) + (of)->size))
#define NEXT(in, of) (BEYOND(of) < (in)->end ? BEYOND(of) : 0)

// The original's assembler made a loop as short as the one in 0x00326C28 seven instructions long, with ones that do
// nothing. The one `match` runs is GNU's, which leaves a loop with another way out as it is, so in that function, and
// only there, this puts the same two in. A Dreamport's own build has none.
#ifdef MATCHING
#define SEVEN_LONG(value) asm("nop\n\tnop" : "=r"(value) : "0"(value))
#else
#define SEVEN_LONG(value)
#endif

/** 0x00326A30: a piece of the heap of a size, at a place that's a multiple of another number, 4 or more, from the first
 *  free block with room for it, or 0 when none has any, and then the heap remembers the size */
void *take_00326A30(heap *in, u32 size, u32 multiple, u32 more, u32 more_too) {
  if (size < in->too_big) {
    u32 asked = size, whole;
    block *at;
    multiple = multiple >= 4 ? multiple : 4;
    size = (asked + 3) & ~3;
    size = size >= 8 ? size : 8;
    whole = size + 8;
    for (at = in->first; at; at = at->after) {
      if (at->size >= whole) {
        u32 piece = (u32)at + 8;
        u32 over = piece & (multiple - 1);
        u32 skipped = over ? multiple - over : 0;
        if (at->size >= whole + skipped) {
          return use_block_00326CE8(in, (void *)(piece + skipped), asked, at, more, more_too);
        }
      }
    }
    in->too_big = size;
  }
  return 0;
}

/** 0x00326C28: a piece of the heap of a size at a place of its own, or 0 when the free block there doesn't hold it all */
void *take_at_00326C28(heap *in, void *piece, u32 size, u32 more, u32 more_too) {
  block *at;
  u32 whole = (size + 3) & ~3;
  whole = whole >= 8 ? whole : 8;
  at = in->first;
  if (at->after && at->after < (block *)piece) {
    int below;
    do {
      at = at->after;
      if (!at->after) break;
      below = at->after < (block *)piece;
      SEVEN_LONG(below);
    } while (below);
  }
  if (at) {
    block *of = (block *)((u32)piece - 8);
    u32 ends = (u32)piece + whole, room = (u32)BEYOND(at);
    if (of >= at && room >= ends) return use_block_00326CE8(in, piece, size, at, more, more_too);
  }
  return 0;
}

/** 0x00327058: a piece's first bytes given to the free block before it, and where the piece starts now, or 0 when that
 *  block isn't free or is too small */
void *give_front_00327058(heap *in, void *piece, u32 by) {
  block *of = (block *)((u32)piece - 8), *behind, *moved, *next;
  if (!by) return piece;
  behind = of->behind;
  if (behind->free) {
    if (behind->size < by + 16) return 0;
    behind->size -= by;
    moved = (block *)((u32)of - by);
    next = NEXT(in, of);
    move_00343208((char *)moved, (const char *)of, 8);
    if (next) next->behind = moved;
    moved->size += by;
    return (void *)((u32)moved + 8);
  }
  return 0;
}

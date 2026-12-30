// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run and that call no
// other: how the game shares out a heap of its own, a block at a time, and the tables, sums and small objects it keeps
// in it. Each is named by its address in the comment above it, with every value it uses where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-memory.json names them.

typedef unsigned char u8;
typedef unsigned int u32;

/** a block of the heap: the one just before it in memory, whether it's free, its size with these first 8 bytes, and,
 *  only while it's free, the free ones on each side of it in the list, which is in the order they're in memory. The
 *  original reads and writes it in the order its C says, whatever else is at the same place, as `may_alias` asks */
typedef struct block {
  struct block *behind;
  u32 free : 1, size : 31;
  struct block *before, *after;
} __attribute__((may_alias)) block;

/** a heap: its first and last free blocks, its first block, where it ends, and a size no free block reaches */
typedef struct { block *first, *last, *start, *end; u32 too_big; } __attribute__((may_alias)) heap;

/** what a table finds: the next in the same row, what it's found by and what it's worth */
typedef struct found { u32 kept[2]; struct found *next; u32 key, value; } found;
typedef struct { u32 kept[2]; found **rows; u32 count; } table;

typedef struct { u32 first, second; } pair;

// what these twins reach by its address, named by where the original has it
extern u32 count_003A11AC, count_003A11B8;
extern const u32 table_003A1210[256];
extern const char table_003A11C0[], table_003CD098[];
extern pair pairs_004E2070[], pair_004D84D0;

/** the block that starts where one ends, as nothing says yet whether the heap goes on that far */
#define BEYOND(of) ((block *)((u32)(of) + (of)->size))
/** the same block, or none when the heap ends there */
#define NEXT(in, of) (BEYOND(of) < (in)->end ? BEYOND(of) : 0)

// The original's assembler made a loop as short as the one in 0x00327130 seven instructions long, with ones that do
// nothing. The one `match` runs is GNU's, which leaves a loop with another way out as it is, so in that function, and
// only there, this puts the same three in. A Dreamport's own build has none.
#ifdef MATCHING
#define SEVEN_LONG(value) asm("nop\n\tnop\n\tnop" : "=r"(value) : "0"(value))
#else
#define SEVEN_LONG(value)
#endif

/** 0x003269F0: where the thing at an object's word at 4 ends, by its size, or nothing when there's none */
block *end_003269F0(const u32 *object) {
  block *of = (block *)object[1];
  if (of) return BEYOND(of);
  return 0;
}

/** 0x00326CE8: a free block of the heap put to use, for a piece of a size that starts where it's told to in it: what's
 *  left of the block on each side stays free when it's 16 bytes or more, or goes with a block beside it. It's
 *  given two more values too, which it never looks at */
void *use_block_00326CE8(heap *in, void *piece, u32 size, block *from, u32 more, u32 more_too) {
  block *used, *before;
  u32 skipped, left, whole;
  (void)more;
  (void)more_too;
  size = (size + 3) & ~3;
  size = size >= 8 ? size : 8;
  used = (block *)((u32)piece - 8);
  left = (u32)BEYOND(from) - ((u32)piece + size);
  skipped = (u32)used - (u32)from;
  whole = size + 8;
  if (skipped >= 16) {
    block *next = NEXT(in, from);
    before = from;
    if (next) next->behind = used;
    used->behind = before;
    before->size = skipped;
  } else {
    before = from->before;
    if (from->before) from->before->after = from->after;
    else in->first = from->after;
    if (from->after) from->after->before = from->before;
    else in->last = from->before;
    if (skipped) {
      block *next = NEXT(in, from), *behind = from->behind;
      used->behind = behind;
      if (next) next->behind = used;
      if (behind) behind->size += skipped;
      else in->start = used;
    }
  }
  used->size = whole + left;
  if (left >= 16) {
    block *rest, *next;
    rest = (block *)((u32)used + whole);
    rest->free = 1;
    rest->size = left;
    rest->behind = used;
    next = NEXT(in, used);
    if (next) next->behind = rest;
    if (before) {
      if (before->after) {
        before->after->before = rest;
        rest->after = before->after;
        before->after = rest;
        rest->before = before;
      } else {
        rest->before = in->last;
        in->last->after = rest;
        rest->after = 0;
        in->last = rest;
      }
    } else {
      rest->after = in->first;
      if (in->first) in->first->before = rest;
      else in->last = rest;
      rest->before = 0;
      in->first = rest;
    }
  } else whole += left;
  used->free = 0;
  used->size = whole;
  count_003A11AC++;
  return piece;
}

/** 0x00327130: a piece given back to the heap: its block is free again, made one with the free ones beside it, and its
 *  size given back, which the heap remembers when it's the biggest; 0 for no piece */
u32 give_back_00327130(heap *in, void *piece) {
  block *given, *next, *behind, *at;
  u32 size, whole;
  if (!piece) return 0;
  given = (block *)((u32)piece - 8);
  given->free = 1;
  size = given->size;
  next = NEXT(in, given);
  behind = given->behind;
  if (behind) {
    if (behind->free) {
      behind->size += size;
      if (next) next->behind = behind;
      given = behind;
    } else {
      if (next && next->free) at = next;
      else for (at = in->first; at; at = at->after) {
        int reached = given < at;
        SEVEN_LONG(reached);
        if (reached) break;
      }
      if (at) {
        if (at->before) {
          at->before->after = given;
          given->before = at->before;
          at->before = given;
          given->after = at;
        } else {
          given->after = at;
          at->before = given;
          given->before = 0;
          in->first = given;
        }
      } else {
        given->before = in->last;
        if (in->last) in->last->after = given;
        else in->first = given;
        given->after = 0;
        in->last = given;
      }
    }
  } else {
    given->after = in->first;
    if (in->first) in->first->before = given;
    else in->last = given;
    given->before = 0;
    in->first = given;
  }
  if (next && next->free) {
    block *beyond;
    given->size += next->size;
    beyond = NEXT(in, next);
    if (beyond) beyond->behind = given;
    given->after = next->after;
    if (next->after) next->after->before = given;
    else in->last = given;
  }
  whole = given->size;
  if (whole >= in->too_big) in->too_big = whole + 1;
  return whole;
}

/** 0x003273A0: 0 */
int zero_003273A0(void) { return 0; }

/** 0x003278A0: what a table has under a key, looked for in the row the key goes in, with its value put where it's told
 *  when there's a place for it, or nothing */
found *find_003278A0(const table *in, u32 key, u32 *value) {
  found *at = in->rows[key % in->count];
  while (at) {
    if (at->key == key) {
      if (value) *value = at->value;
      return at;
    }
    at = at->next;
  }
  return 0;
}

/** 0x00327908: what a table has under a key in the row it's told, or nothing */
found *find_in_row_00327908(const table *in, u32 row, u32 key) {
  found *at = in->rows[row];
  while (at) {
    if (at->key == key) return at;
    at = at->next;
  }
  return 0;
}

/** 0x003280D0: two values kept at the end of a list of pairs, which is one longer */
void add_pair_003280D0(u32 first, u32 second) {
  pair *at = &pairs_004E2070[count_003A11B8++];
  at->first = first;
  at->second = second;
}

/** 0x00328318: an object started, with its table at 8 and its two words before it cleared, and given back */
u32 *start_00328318(u32 *object) {
  object[1] = 0;
  object[2] = (u32)table_003A11C0;
  object[0] = 0;
  return object;
}

/** 0x00328FA0: a run of memory made pieces of a size, each put at the head of a list from the last to the first, so the
 *  first is the first to be taken; nothing for no memory */
void share_out_00328FA0(void **list, int size, int count, u8 *memory) {
  int i;
  if (!memory) return;
  for (i = count - 1; i >= 0; i--) {
    void **piece = (void **)(memory + i * size);
    *piece = *list;
    *list = piece;
  }
}

/** 0x00329BD0: an object started, with its table at 20 and its words at 0 and 24 cleared, and given back */
u32 *start_00329BD0(u32 *object) {
  object[0] = 0;
  object[5] = (u32)table_003CD098;
  object[6] = 0;
  return object;
}

/** 0x0032AA18: the CRC-32 of a text, a byte at a time by the table at 0x003A1210 */
u32 crc_0032AA18(const char *text) {
  u32 crc = 0xFFFFFFFF;
  while (*text) crc = crc >> 8 ^ table_003A1210[(crc & 0xFF) ^ *text++];
  return ~crc;
}

/** 0x0032CC10: an object started, with 256 at 12 and the four words around it cleared, and given back */
u32 *start_0032CC10(u32 *object) {
  object[0] = 0;
  object[3] = 256;
  object[2] = 0;
  object[1] = 0;
  object[4] = 0;
  return object;
}

/** 0x0032DCC0: a pair cleared, in the step of the start-up that's for everything at once */
void clear_pair_0032DCC0(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  pair_004D84D0.first = 0;
  pair_004D84D0.second = 0;
}

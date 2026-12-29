// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002EF190
// to 0x002EFA78 and that call no other: blocks of memory in two lists, and a list of commands filled up. Each is named
// by its address in the comment above it, with the one value they keep where the console does, as
// games/the-sims/c/proof/addresses/logos-blocks.json names it.

typedef unsigned int u32;

// a block of memory, with a mark in its flags' lowest bit, in the list of all of them and in another. One that's given
// back holds the one given back before it in place of its flags
typedef struct block {
  union { u32 flags; struct block *spare; } is;
  u32 start;
  int size;
  u32 at_12, at_16, at_20;
  struct block *before, *after;
  struct block *other_before, *other_after;
} block;

typedef struct { block *first, *last; } ends;

typedef struct {
  u32 at_0[12];
  ends all;
  u32 at_56[2];
  ends other;
} memory;

// the last block given back
extern block *spare_0039F810;

// a block taken out of one of its two lists
#define TAKE_OUT(list, one, before, after) { \
  if ((list)->first == (one)) (list)->first = (one)->after; \
  else (one)->before->after = (one)->after; \
  if ((list)->last == (one)) (list)->last = (one)->before; \
  else (one)->after->before = (one)->before; \
}

/** 0x002EF190: a marked block joined to another, which starts where the first of the two does and is as big as both,
 *  then taken out of its two lists and given back */
void join_002EF190(memory *of, block *to, block *one) {
  ends *all, *other;
  if (one == 0 || !(one->is.flags & 1)) return;
  if (one->start < to->start) to->start = one->start;
  to->size += one->size;
  all = &of->all;
  TAKE_OUT(all, one, before, after)
  other = &of->other;
  TAKE_OUT(other, one, other_before, other_after)
  *(volatile u32 *)&one->is.flags = 0;
  if (one) {
    one->is.spare = spare_0039F810;
    spare_0039F810 = one;
  }
}

/** 0x002EF800: the most memory there is in blocks one after another, where one that has its word at 12 set and isn't
 *  marked ends the row */
int most_together_002EF800(const memory *of) {
  const block *one;
  int together = 0, most = 0;
  for (one = of->all.first; one; one = one->after) {
    if (one->at_12 != 0 && ((one->is.flags ^ 1) & 1)) {
      if (most < together) most = together;
      together = 0;
    } else together += one->size;
  }
  return most < together ? together : most;
}

/** 0x002EFA78: a list of commands filled up with zeros to a whole sixteen bytes, and how many sixteens come after its
 *  first set in its first word's bits */
void fill_up_002EFA78(u32 **object) {
  int left, many;
  if (object[2] == 0) return;
  left = -((object[1] - object[2]) & 3) & 3;
  while (left-- != 0) *object[1]++ = 0;
  many = (object[1] - object[2]) / 4 - 1;
  if (many < 0) many = 0;
  *object[2] |= many;
}

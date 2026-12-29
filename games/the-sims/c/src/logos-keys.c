// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run and that call no
// other: objects found by a number of theirs in a tree or a list, and small objects made ready. Each is named by its
// address in the comment above it, with the end every tree shares named as games/the-sims/proof/addresses.json does.

typedef unsigned int u32;

// what a tree's entry leads to where there's no other
extern u32 table_003A1170[];

// The original's assembler made a loop as short as the one in 0x00322F40 seven instructions long, with one that does
// nothing. The one `match` runs is GNU's, which leaves a loop with another way out as it is, so in that function, and
// only there, this puts the same one in. In 0x00326988 the original stores a word between the two steps that work a
// block's own word out, where that compiler does the second step first, and an empty one of these holds it back: it adds
// no instruction. A Dreamport's own build has neither.
#ifdef MATCHING
#define SEVEN_LONG(value) asm("nop" : "=r"(value) : "0"(value))
#define ONE_BY_ONE(value) asm("" : "=r"(value) : "0"(value))
#else
#define SEVEN_LONG(value)
#define ONE_BY_ONE(value)
#endif

/** 0x003189A0: an object started, with 1 at 12 and the five words around it cleared, and given back */
u32 *start_003189A0(u32 *object) {
  object[1] = 0;
  object[0] = 0;
  object[3] = 1;
  object[4] = 0;
  object[5] = 0;
  object[2] = 0;
  return object;
}

/** 0x00320E90: a tree started with nothing in it, and given back */
u32 *start_tree_00320E90(u32 *tree) {
  tree[1] = 0;
  tree[0] = 0;
  tree[2] = (u32)table_003A1170;
  return tree;
}

/** 0x00320EF0: an entry of a tree put below the one its word at 4 leads to, which takes its place, with 0x003A1170
 *  where there's none */
void turn_00320EF0(u32 *tree, u32 *entry) {
  u32 *other = (u32 *)entry[1];
  u32 *above;
  entry[1] = other[0];
  if ((u32 *)other[0] != table_003A1170) ((u32 *)other[0])[2] = (u32)entry;
  if (other != table_003A1170) other[2] = entry[2];
  above = (u32 *)entry[2];
  if (above) {
    if (entry == (u32 *)above[0]) above[0] = (u32)other;
    else above[1] = (u32)other;
  } else {
    tree[2] = (u32)other;
  }
  other[0] = (u32)entry;
  if (entry != table_003A1170) entry[2] = (u32)other;
}

/** 0x00321170: a tree's entry with a key at 24, or the last one looked at when none has it, or 0 in an empty tree */
u32 *nearest_00321170(const u32 *tree, u32 key) {
  u32 *at = (u32 *)tree[2], *last = 0;
  while (at != table_003A1170) {
    if (key == at[6]) return at;
    last = at;
    at = (u32 *)(key < at[6] ? last[0] : last[1]);
  }
  return last;
}

/** 0x00321828: a tree's entry with a key at 24, its word at 28 put where it's told, if anywhere, or 0 when none has it */
u32 *find_00321828(const u32 *tree, u32 key, u32 *value) {
  u32 *at = (u32 *)tree[2];
  while (at != table_003A1170) {
    if (key == at[6]) {
      if (value) *value = at[7];
      return at;
    }
    at = (u32 *)(key < at[6] ? at[0] : at[1]);
  }
  return 0;
}

/** 0x00322F40: the entry with a key in its first word, in a list that leads on by its word at 8, or 0 when none has it */
u32 *find_00322F40(const u32 *list, u32 key) {
  u32 *at = (u32 *)list[0];
  while (at) {
    if (at[0] == key) return at;
    at = (u32 *)at[2];
    SEVEN_LONG(at);
  }
  return 0;
}

/** 0x00323780: how far a ring's place at 40 is past the one at 44, going round its size at 48 */
int apart_00323780(const int *ring) {
  int from = ring[11], to = ring[10];
  if (to < from) to += ring[12];
  return to - from;
}

/** 0x00326988: a heap started in a run of memory, as one free block of the whole words in it, or with nothing in it when
 *  that's under 16 bytes */
void start_heap_00326988(u32 *heap, u32 start, u32 size) {
  u32 *block = (u32 *)((start + 3) & ~3);
  size = (size - ((u32)block - start)) & ~3;
  if (size >= 16) {
    u32 word = size << 1;
    block[0] = 0;
    block[3] = 0;
    ONE_BY_ONE(word);
    word |= 1;
    block[2] = 0;
    block[1] = word;
  } else {
    size = 0;
    block = 0;
  }
  heap[3] = (u32)block + size;
  heap[2] = (u32)block;
  heap[1] = (u32)block;
  heap[0] = (u32)block;
  heap[4] = size + 1;
}

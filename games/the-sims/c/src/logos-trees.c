// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002FE870
// to 0x003188C0 and that call no other: objects kept in a tree by a number of theirs, objects made ready, and a colour's
// floats made bytes. Each is named by its address in the comment above it, with every value it uses where the console
// keeps it, as games/the-sims/c/proof/addresses/logos-trees.json names them.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned char u8;

// a table objects are given as they're made and values handed out by their addresses, which no twin rewrites yet, each
// named by where the original has it
extern const char table_003CA4A8[], value_003A1070[], value_004E1CE0[], value_004E2030[];
extern u32 place_003D061C, sum_003D09D4;
extern struct { u32 at_0, at_4, at_8, at_12; } cleared_003A1118;

// an object in the tree: what it's kept by, those before and after it, and the one that was put in just before it
typedef struct node { u32 at_0, at_4, key, at_12, at_16; struct node *before, *after, *earlier; } node;
extern node *root_003A1128, *newest_003A112C;

/** 0x002FE870: whether an object's words at 176 and 180 are set and its number at 160 has got to the one at 164 */
int reached_002FE870(const int *object) {
  int reached = 0;
  if (object[44] != 0 && object[45] != 0) reached = object[40] >= object[41];
  return reached;
}

/** 0x00303AF0: one of the words sixteen bytes apart from 0x1100FF04, in the second vector unit's memory, without its
 *  lowest bit */
u32 word_00303AF0(u32 object, int which) {
  return *(volatile u32 *)(which * 16 + 0x1100FF04) & ~1u;
}

/** 0x00305A68: an object given its table, with its words at 4 and 8 cleared, and given back. The place at 0x003D061C
 *  holds the object meanwhile, and 0x003A1070 after */
u32 *ready_00305A68(u32 *object) {
  place_003D061C = (u32)object;
  object[0] = (u32)table_003CA4A8;
  object[1] = 0;
  object[2] = 0;
  place_003D061C = (u32)value_003A1070;
  return object;
}

/** 0x00309230: an object made ready, with 1 at 0 and 8 and its words at 12 and 16 cleared, and given back */
u32 *ready_00309230(u32 *object) {
  object[4] = 0;
  object[3] = 0;
  object[0] = 1;
  object[2] = 1;
  return object;
}

/** 0x00309750: the addresses 0x004E2030 and 0x004E1CE0 added up and kept */
void add_up_00309750(void) { sum_003D09D4 = (u32)value_004E2030 + (u32)value_004E1CE0; }

/** 0x0030E778: three words cleared, only for a step that isn't 0, of everything */
void clear_three_0030E778(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  cleared_003A1118.at_0 = 0;
  cleared_003A1118.at_4 = 0;
  cleared_003A1118.at_12 = 0;
}

/** 0x00318678: a colour's three floats, 1 being the whole of each, made bytes from 0 to 255 */
void colour_bytes_00318678(const float *from, u8 *to) {
  int i;
  for (i = 2; i >= 0; i--) {
    float value = ee_mul(*from++, 255.0f);
    if (ee_c_le(0.0f, value)) *to = ee_to_int(ee_min(value, 255.0f));
    else *to = 0;
    to++;
  }
}

/** 0x00318838: an object made the newest, and put in the tree by its number unless one with that number is there */
void put_in_tree_00318838(node *object) {
  node *at, *above = 0;
  object->earlier = newest_003A112C;
  newest_003A112C = object;
  at = root_003A1128;
  while (at != 0) {
    if (at->key == object->key) return;
    above = at;
    if (object->key < above->key) at = above->before;
    else at = above->after;
  }
  if (above != 0) {
    if (object->key < above->key) above->before = object;
    else above->after = object;
  } else root_003A1128 = object;
  object->before = object->after = 0;
}

/** 0x003188C0: the object in the tree with a number, or 0 */
node *find_in_tree_003188C0(u32 key) {
  node *at = root_003A1128;
  while (at != 0) {
    if (key < at->key) at = at->before;
    else if (at->key < key) at = at->after;
    else break;
  }
  return at;
}

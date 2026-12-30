// Twins of three functions of The Sims's boot program, SLUS_205.73, that compare two lists of nodes or read and clear
// a word of one. Each is named by its address in the comment above it.

#include "ps2.h"

typedef unsigned int u32;

/** a node of a list, as far as 0x00328E90 reaches it: the next one at 16, a word at 24 and a float at 28 */
typedef struct node {
  u32 at_0[4];
  struct node *next;
  u32 at_20;
  u32 at_24;
  float at_28;
} node;

/** 0x00328E90: whether two lists hold the same words at 24 and floats at 28, each to the same end */
u32 same_00328E90(node **a, node **b) {
  node *one = *a;
  node *two = *b;
  while (one != 0) {
    if (two == 0) return 0;
    if (!ee_c_eq(one->at_28, two->at_28)) return 0;
    if (one->at_24 != two->at_24) return 0;
    one = one->next;
    two = two->next;
  }
  return two == 0;
}

/** 0x003294C0: an object's word at 20 */
u32 at_20_003294C0(const u32 *object) { return object[5]; }

/** 0x00329E30: an object's word at 24 cleared */
void clear_at_24_00329E30(u32 *object) { object[6] = 0; }

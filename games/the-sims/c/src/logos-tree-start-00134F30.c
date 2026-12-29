// The twin of a function of The Sims's boot program, SLUS_205.73, that switching on and the logos run to start an object
// kept in a tree. It's named by its address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-tree-start-00134F30.json names it.

typedef unsigned short u16;
typedef unsigned int u32;

/** an object kept in a tree by a number of its own, as 0x003187B8 starts one */
typedef struct node {
  u32 at_0;
  const char *text;
  u32 key;
  u16 at_12, at_14;
  struct node *at_16;
} node;

// what this reaches by its address, named by where the original has it
extern const u32 code_00134F80[];
extern const char text_003AB0D0[];
extern node part_004E0910, part_004E0930;
extern node *started_003CFA50;

// the twin in logos-helped.c that this calls
node *start_003187B8(node *object, u32 first, u16 half, const char *text, node *other);

/** 0x00134F30: the object at 0x004E0910 started, with its code and its text, in one step that isn't 0, for everything */
void start_00134F30(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  started_003CFA50 = start_003187B8(&part_004E0910, (u32)code_00134F80, 0, text_003AB0D0, &part_004E0930);
}

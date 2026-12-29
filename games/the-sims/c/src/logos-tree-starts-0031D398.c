// Twins of two functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run between
// 0x0031D398 and 0x0031D6F0: as the program starts, each puts an object in the tree kept by the numbers of their
// texts, with what it's under. Each is named by its address in the comment above it, with what it reaches where the
// console keeps it, as games/the-sims/c/proof/addresses/logos-tree-starts-0031D398.json names it.

typedef unsigned int u32;
typedef unsigned short u16;

/** an object kept in a tree by the CRC-32 of its text, as logos-helped.c lays it out */
typedef struct node {
  u32 at_0;
  const char *text;
  u32 key;
  u16 at_12, at_14;
  struct node *at_16;
} node;

// what these twins reach by its address, named by where the original has it: the objects, the functions they're given,
// which no twin here calls, their texts, and where each object is kept once it's in the tree
extern node object_004E1B80, object_004E1C40;
extern const char code_0031D418[], code_0031D770[];
extern const char text_003CCCB8[], text_003CCD58[];
extern node *kept_003A1160, *kept_003A1168;

// a twin in another of the version's files that these call
node *start_003187B8(node *object, u32 first, u16 half, const char *text, node *other);

/** 0x0031D398: as the program starts, the object at 0x004E1C40 put in the tree with no other above it */
void start_0031D398(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003A1160 = start_003187B8(&object_004E1C40, (u32)code_0031D418, 0, text_003CCCB8, &object_004E1C40);
  }
}

/** 0x0031D6F0: as the program starts, the object at 0x004E1B80 put in the tree under the one at 0x004E1C40 */
void start_0031D6F0(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003A1168 = start_003187B8(&object_004E1B80, (u32)code_0031D770, 0, text_003CCD58, &object_004E1C40);
  }
}

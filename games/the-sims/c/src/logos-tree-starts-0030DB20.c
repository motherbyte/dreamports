// Twins of eight functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run between
// 0x0030DB20 and 0x00317298: as the program starts, each puts an object in the tree kept by the numbers of their
// texts, with what it's under. Each is named by its address in the comment above it, with what it reaches where the
// console keeps it, as games/the-sims/c/proof/addresses/logos-tree-starts-0030DB20.json names it.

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
extern node object_004E0B10, object_004E1DB0, object_004E1DD0, object_004E1DF0, object_004E1E10, object_004E1E30,
  object_004E1E50, object_004E1E70, object_004E1E90, object_004E2050;
extern const char code_0030DB90[], code_00315BE0[], code_00315FB0[], code_00316390[], code_00316748[],
  code_00316B10[], code_00316EF0[], code_003172E8[];
extern const char text_003CB930[], text_003CBCE0[], text_003CBEA0[], text_003CC060[], text_003CC290[],
  text_003CC430[], text_003CC5A0[], text_003CC760[];
extern node *kept_003D0650, *kept_003D0728, *kept_003D0730, *kept_003D0738, *kept_003D0740, *kept_003D0748,
  *kept_003D0750, *kept_003D0758;

// a twin in another of the version's files that these call
node *start_003187B8(node *object, u32 first, u16 half, const char *text, node *other);

/** 0x0030DB20: as the program starts, the object at 0x004E2050 put in the tree under the one at 0x004E0B10 */
void start_0030DB20(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0650 = start_003187B8(&object_004E2050, (u32)code_0030DB90, 0, text_003CB930, &object_004E0B10);
  }
}

/** 0x00315B90: as the program starts, the object at 0x004E1E50 put in the tree under the one at 0x004E1E90 */
void start_00315B90(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0728 = start_003187B8(&object_004E1E50, (u32)code_00315BE0, 0, text_003CBCE0, &object_004E1E90);
  }
}

/** 0x00315F60: as the program starts, the object at 0x004E1E30 put in the tree under the one at 0x004E1E90 */
void start_00315F60(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0730 = start_003187B8(&object_004E1E30, (u32)code_00315FB0, 0, text_003CBEA0, &object_004E1E90);
  }
}

/** 0x00316340: as the program starts, the object at 0x004E1E70 put in the tree under the one at 0x004E1E90 */
void start_00316340(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0738 = start_003187B8(&object_004E1E70, (u32)code_00316390, 0, text_003CC060, &object_004E1E90);
  }
}

/** 0x003166F8: as the program starts, the object at 0x004E1E10 put in the tree under the one at 0x004E1E90 */
void start_003166F8(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0740 = start_003187B8(&object_004E1E10, (u32)code_00316748, 0, text_003CC290, &object_004E1E90);
  }
}

/** 0x00316AC0: as the program starts, the object at 0x004E1DF0 put in the tree under the one at 0x004E1E90 */
void start_00316AC0(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0748 = start_003187B8(&object_004E1DF0, (u32)code_00316B10, 0, text_003CC430, &object_004E1E90);
  }
}

/** 0x00316EA0: as the program starts, the object at 0x004E1DD0 put in the tree under the one at 0x004E1E90 */
void start_00316EA0(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0750 = start_003187B8(&object_004E1DD0, (u32)code_00316EF0, 0, text_003CC5A0, &object_004E1E90);
  }
}

/** 0x00317298: as the program starts, the object at 0x004E1DB0 put in the tree under the one at 0x004E1E90 */
void start_00317298(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0758 = start_003187B8(&object_004E1DB0, (u32)code_003172E8, 0, text_003CC760, &object_004E1E90);
  }
}

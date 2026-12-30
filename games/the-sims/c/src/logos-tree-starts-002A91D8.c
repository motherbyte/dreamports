// Twins of thirteen functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run between
// 0x002A91D8 and 0x002CD6A0: as the program starts, each puts an object in the tree kept by the numbers of their texts,
// under another, and two do a small thing more first. Each is named by its address in the comment above it, with what it
// reaches where the console keeps it, as games/the-sims/c/proof/addresses/logos-tree-starts-002A91D8.json names it.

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
// which no twin here calls, their texts, where each object is kept once it's in the tree, and the two numbers a picture
// is sized by across and down
extern node part_004E0930, object_004E0990, object_004E09D0, object_004E0A30, object_004E0B10, object_004E0B30,
  object_004E1B20, value_004E1B40, object_004E1B60, object_004E1BE0, object_004E1C00, object_004E1C20, object_004E1C40,
  object_004E1C60, object_004E1C80, object_004E1CA0, object_004E1CC0;
extern const char code_002A9228[], code_002ABE10[], code_002B08B0[], code_002B0FA0[], code_002B1208[], code_002B22A0[],
  code_002B28D0[], code_002C50F0[], code_002C5DD0[], code_002CAE18[], code_002CBFE8[], code_002CCCE8[],
  code_002CD710[];
extern const char text_003C39E0[], text_003C3BC8[], text_003C3CE8[], text_003C3E30[], text_003C3F40[], text_003C4008[],
  text_003C4100[], text_003C5160[], text_003C5328[], text_003C5830[], text_003C59D8[], text_003C5B88[],
  text_003C5D50[];
extern node *kept_003D03D0, *kept_003D03D8, *kept_003D03E0, *kept_003D03E8, *kept_003D03F0, *kept_003D0400,
  *kept_003D0408, *kept_003D0448, *kept_003D0450, *kept_003D0468, *kept_003D0470, *kept_003D0478, *kept_003D0480;
extern float across_003D03F8;

// the original has the second's address made in full in one step of the assembler's, which this says to its compiler
#ifdef MATCHING
extern float down_003D03FC[] __attribute__((section(".sdata")));
#define DOWN down_003D03FC[0]
#else
extern float down_003D03FC;
#define DOWN down_003D03FC
#endif

// a twin in the version's other files that these call
node *start_003187B8(node *object, u32 first, u16 half, const char *text, node *other);

/** 0x002A91D8: as the program starts, the object at 0x004E1B20 put in the tree under the one at 0x004E0930 */
void start_002A91D8(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D03D0 = start_003187B8(&object_004E1B20, (u32)code_002A9228, 0, text_003C39E0, &part_004E0930);
  }
}

/** 0x002ABD98: as the program starts, the object at 0x004E1B40 put in the tree under the one at 0x004E0930, once 256
 *  things with nothing to do for any have been gone through */
void start_002ABD98(int starting, int order) {
  int i;
  if (order == 0xFFFF && starting) {
    for (i = 255; i != -1; i--) {}
    kept_003D03D8 = start_003187B8(&value_004E1B40, (u32)code_002ABE10, 0, text_003C3BC8, &part_004E0930);
  }
}

/** 0x002B0860: as the program starts, the object at 0x004E1B60 put in the tree under the one at 0x004E0930 */
void start_002B0860(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D03E0 = start_003187B8(&object_004E1B60, (u32)code_002B08B0, 0, text_003C3CE8, &part_004E0930);
  }
}

/** 0x002B0F30: as the program starts, the object at 0x004E1BE0 put in the tree under the one at 0x004E0930 */
void start_002B0F30(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D03E8 = start_003187B8(&object_004E1BE0, (u32)code_002B0FA0, 0, text_003C3E30, &part_004E0930);
  }
}

/** 0x002B11B8: as the program starts, the object at 0x004E1C00 put in the tree under the one at 0x004E0930 */
void start_002B11B8(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D03F0 = start_003187B8(&object_004E1C00, (u32)code_002B1208, 0, text_003C3F40, &part_004E0930);
  }
}

/** 0x002B2240: as the program starts, the object at 0x004E1C20 put in the tree under the one at 0x004E0930, once the
 *  numbers a picture is sized by are 1 */
void start_002B2240(int starting, int order) {
  if (order == 0xFFFF && starting) {
    DOWN = across_003D03F8 = 1.0f;
    kept_003D0400 = start_003187B8(&object_004E1C20, (u32)code_002B22A0, 0, text_003C4008, &part_004E0930);
  }
}

/** 0x002B27C8: as the program starts, the object at 0x004E0930 put in the tree under the one at 0x004E1C40 */
void start_002B27C8(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0408 = start_003187B8(&part_004E0930, (u32)code_002B28D0, 0, text_003C4100, &object_004E1C40);
  }
}

/** 0x002C50A0: as the program starts, the object at 0x004E1C60 put in the tree under the one at 0x004E1C80 */
void start_002C50A0(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0448 = start_003187B8(&object_004E1C60, (u32)code_002C50F0, 0, text_003C5160, &object_004E1C80);
  }
}

/** 0x002C5D80: as the program starts, the object at 0x004E1CA0 put in the tree under the one at 0x004E0A30 */
void start_002C5D80(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0450 = start_003187B8(&object_004E1CA0, (u32)code_002C5DD0, 0, text_003C5328, &object_004E0A30);
  }
}

/** 0x002CADC8: as the program starts, the object at 0x004E0990 put in the tree under the one at 0x004E0A30 */
void start_002CADC8(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0468 = start_003187B8(&object_004E0990, (u32)code_002CAE18, 0, text_003C5830, &object_004E0A30);
  }
}

/** 0x002CBF78: as the program starts, the object at 0x004E0B30 put in the tree under the one at 0x004E09D0 */
void start_002CBF78(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0470 = start_003187B8(&object_004E0B30, (u32)code_002CBFE8, 0, text_003C59D8, &object_004E09D0);
  }
}

/** 0x002CCC78: as the program starts, the object at 0x004E0B10 put in the tree under the one at 0x004E09D0 */
void start_002CCC78(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0478 = start_003187B8(&object_004E0B10, (u32)code_002CCCE8, 0, text_003C5B88, &object_004E09D0);
  }
}

/** 0x002CD6A0: as the program starts, the object at 0x004E1CC0 put in the tree under the one at 0x004E09D0 */
void start_002CD6A0(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0480 = start_003187B8(&object_004E1CC0, (u32)code_002CD710, 0, text_003C5D50, &object_004E09D0);
  }
}

// Twins of six functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run between 0x0014BDC8
// and 0x002A87D8: as the program starts, each puts an object or two in the tree kept by the numbers of their texts, with
// what it's under. Each is named by its address in the comment above it, with what it reaches where the console keeps
// it, as games/the-sims/c/proof/addresses/logos-tree-starts-0014BDC8.json names it.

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
extern node part_004E0930, object_004E0950, object_004E0970, object_004E0990, object_004E09F0, object_004E0A30,
  object_004E0A70, object_004E0AD0, object_004E0B50, object_004E1AE0, object_004E1B00;
extern const char code_0014BE48[], code_0014BFE0[], code_00174F38[], code_00175588[], code_001C0AC0[], code_0029CCD8[],
  code_002A8828[];
extern const char text_003AC258[], text_003AC268[], text_003AFA08[], text_003AFDA0[], text_003B39E0[],
  text_003C2790[], text_003C3948[];
extern node *kept_003CFBF8, *kept_003CFC00, *kept_003CFD60, *kept_003CFD90, *kept_003CFE60, *kept_003D03A8,
  *kept_003D03C8;

// the twin in logos-helped.c that these call
node *start_003187B8(node *object, u32 first, u16 half, const char *text, node *other);

/** 0x0014BDC8: as the program starts, the object at 0x004E0970 put in the tree under the one at 0x004E0950, and that
 *  one under the one at 0x004E0990 */
void start_0014BDC8(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003CFBF8 = start_003187B8(&object_004E0970, (u32)code_0014BFE0, 0, text_003AC268, &object_004E0950);
    kept_003CFC00 = start_003187B8(&object_004E0950, (u32)code_0014BE48, 0, text_003AC258, &object_004E0990);
  }
}

/** 0x00174ED0: as the program starts, the object at 0x004E09F0 put in the tree under the one at 0x004E0990 */
void start_00174ED0(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003CFD60 = start_003187B8(&object_004E09F0, (u32)code_00174F38, 0, text_003AFA08, &object_004E0990);
  }
}

/** 0x00175538: as the program starts, the object at 0x004E0AD0 put in the tree under the one at 0x004E0A70 */
void start_00175538(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003CFD90 = start_003187B8(&object_004E0AD0, (u32)code_00175588, 0, text_003AFDA0, &object_004E0A70);
  }
}

/** 0x001C0A70: as the program starts, the object at 0x004E0B50 put in the tree under the one at 0x004E0A30 */
void start_001C0A70(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003CFE60 = start_003187B8(&object_004E0B50, (u32)code_001C0AC0, 0, text_003B39E0, &object_004E0A30);
  }
}

/** 0x0029CC88: as the program starts, the object at 0x004E1AE0 put in the tree under the one at 0x004E0A30 */
void start_0029CC88(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D03A8 = start_003187B8(&object_004E1AE0, (u32)code_0029CCD8, 0, text_003C2790, &object_004E0A30);
  }
}

/** 0x002A87D8: as the program starts, the object at 0x004E1B00 put in the tree under the one at 0x004E0930 */
void start_002A87D8(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D03C8 = start_003187B8(&object_004E1B00, (u32)code_002A8828, 0, text_003C3948, &part_004E0930);
  }
}

// Twins of ten functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run between 0x002CE990
// and 0x002D66C0: as the program starts, nine put objects in the tree kept by the numbers of their texts, each with
// what it's under, and one sets a grid. Each is named by its address in the comment above it, with what it reaches where
// the console keeps it, as games/the-sims/c/proof/addresses/logos-tree-starts-002CE990.json names it.

typedef unsigned int u32;
typedef unsigned short u16;
typedef struct { float at[4][4]; } grid;

/** an object kept in a tree by the CRC-32 of its text, as logos-helped.c lays it out */
typedef struct node {
  u32 at_0;
  const char *text;
  u32 key;
  u16 at_12, at_14;
  struct node *at_16;
} node;

/** an object with a grid in it, as far as 0x002D4C78 reaches it */
typedef struct { u32 at_0[16]; grid at_64; } holder;

// what these twins reach by its address, named by where the original has it: the objects, the functions they're given,
// which no twin here calls, their texts, and where each object is kept once it's in the tree
extern node object_004E09D0, object_004E0A30, object_004E0AF0, object_004E1BA0, object_004E1BC0, object_004E1C40,
  object_004E1C80, object_004E1CE0, object_004E1D00, object_004E1D20, object_004E1D40, object_004E1D60;
extern const char code_002CEA98[], code_002D1830[], code_002D1EC8[], code_002D22D0[], code_002D28F0[],
  code_002D3430[], code_002D38D8[], code_002D3BF0[], code_002D6850[], code_002D69B0[], code_002D6AC0[];
extern const char text_003C5EF0[], text_003C60D8[], text_003C6260[], text_003C6468[], text_003C6628[],
  text_003C67E0[], text_003C6970[], text_003C6A98[], text_003C6F48[], text_003C6F58[], text_003C6F68[];
extern node *kept_003D0488, *kept_003D04A8, *kept_003D04B0, *kept_003D04B8, *kept_003D04C0, *kept_003D04C8,
  *kept_003D04D0, *kept_003D04E0, *kept_003D04E8, *kept_003D04F0, *kept_003D04F8;

// twins in the version's other files that these call
node *start_003187B8(node *object, u32 first, u16 half, const char *text, node *other);
grid *scaling_00324748(grid *made, const float *by);
float *move_00325380(float *of, const float *by);

/** 0x002CE990: as the program starts, the object at 0x004E0A30 put in the tree under the one at 0x004E1C40 */
void start_002CE990(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0488 = start_003187B8(&object_004E0A30, (u32)code_002CEA98, 0, text_003C5EF0, &object_004E1C40);
  }
}

/** 0x002D17E0: as the program starts, the object at 0x004E0AF0 put in the tree under the one at 0x004E0A30 */
void start_002D17E0(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D04A8 = start_003187B8(&object_004E0AF0, (u32)code_002D1830, 0, text_003C60D8, &object_004E0A30);
  }
}

/** 0x002D1E58: as the program starts, the object at 0x004E09D0 put in the tree under the one at 0x004E0A30 */
void start_002D1E58(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D04B0 = start_003187B8(&object_004E09D0, (u32)code_002D1EC8, 0, text_003C6260, &object_004E0A30);
  }
}

/** 0x002D2280: as the program starts, the object at 0x004E1C80 put in the tree under the one at 0x004E0A30 */
void start_002D2280(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D04B8 = start_003187B8(&object_004E1C80, (u32)code_002D22D0, 0, text_003C6468, &object_004E0A30);
  }
}

/** 0x002D2880: as the program starts, the object at 0x004E1BC0 put in the tree under the one at 0x004E09D0 */
void start_002D2880(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D04C0 = start_003187B8(&object_004E1BC0, (u32)code_002D28F0, 0, text_003C6628, &object_004E09D0);
  }
}

/** 0x002D33E0: as the program starts, the object at 0x004E1CE0 put in the tree under the one at 0x004E1C80 */
void start_002D33E0(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D04C8 = start_003187B8(&object_004E1CE0, (u32)code_002D3430, 0, text_003C67E0, &object_004E1C80);
  }
}

/** 0x002D3868: as the program starts, the object at 0x004E1BA0 put in the tree under the one at 0x004E09D0 */
void start_002D3868(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D04D0 = start_003187B8(&object_004E1BA0, (u32)code_002D38D8, 0, text_003C6970, &object_004E09D0);
  }
}

/** 0x002D3AE8: as the program starts, the object at 0x004E1D00 put in the tree under the one at 0x004E1C40 */
void start_002D3AE8(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D04E0 = start_003187B8(&object_004E1D00, (u32)code_002D3BF0, 0, text_003C6A98, &object_004E1C40);
  }
}

/** 0x002D4C78: an object's grid made the one that takes numbers from -1 to 1 to between 0 and 1: halved along and down,
 *  and moved half along, half down and one in */
void halve_002D4C78(holder *object) {
  float by[3];
  by[0] = 0.5f;
  by[1] = 0.5f;
  by[2] = 0.0f;
  scaling_00324748(&object->at_64, by);
  by[0] = 0.5f;
  by[1] = 0.5f;
  by[2] = 1.0f;
  move_00325380((float *)&object->at_64, by);
}

/** 0x002D66C0: as the program starts, the objects at 0x004E1D20, 0x004E1D40 and 0x004E1D60 put in the tree under the one
 *  at 0x004E1C40 */
void start_three_002D66C0(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D04E8 = start_003187B8(&object_004E1D20, (u32)code_002D6850, 0, text_003C6F48, &object_004E1C40);
    kept_003D04F0 = start_003187B8(&object_004E1D40, (u32)code_002D69B0, 0, text_003C6F58, &object_004E1C40);
    kept_003D04F8 = start_003187B8(&object_004E1D60, (u32)code_002D6AC0, 0, text_003C6F68, &object_004E1C40);
  }
}

// Twins of sixteen functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from
// 0x002F0998 to 0x0030D3B8 and that call another, already made: as the program starts, fifteen put objects in the tree
// kept by the numbers of their texts, each with what it's under, and one starts an object of its own. Each is named by
// its address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-tree-starts-002F0998.json names it. The original reaches where each object is
// kept by its distance from the console's global pointer, so this file is built the way the files of its addresses in
// games/the-sims/proof/stretches/ say.

typedef unsigned short u16;
typedef unsigned int u32;

/** an object kept in a tree by the CRC-32 of its text, as logos-helped.c lays it out */
typedef struct node {
  u32 at_0;
  const char *text;
  u32 key;
  u16 at_12, at_14;
  struct node *at_16;
} node;

/** an object 0x002B2598 starts, with two words after what that starts */
typedef struct { const u32 *table; u32 at_4[4]; u32 at_20, at_24; } holder;

// what these twins reach by its address, named by where the original has it: the objects, the functions they're given,
// which no twin here calls, their texts, where each object is kept once it's in the tree, and a table
extern node object_004E0930, object_004E0A30, object_004E1C40, object_004E1C80, object_004E1CA0, object_004E1D90,
  object_004E1E90, object_004E1EB0, object_004E1ED0, object_004E1EF0, object_004E1F10, object_004E1F30,
  object_004E1F50, object_004E1F70, object_004E1F90, object_004E1FB0, object_004E1FD0, object_004E1FF0,
  object_004E2010, object_004E2030;
extern const char code_002F0AA0[], code_002F21E0[], code_002F2DE8[], code_002F6DE8[], code_002F8078[],
  code_002F88F0[], code_002F8E68[], code_002FC0C0[], code_002FC8E0[], code_00307508[], code_00307C08[],
  code_00308578[], code_00308B48[], code_0030A510[], code_0030D438[];
extern const char text_003C8340[], text_003C9070[], text_003C9288[], text_003C9508[], text_003C9768[],
  text_003C9950[], text_003C9A38[], text_003C9DC8[], text_003C9E60[], text_003CA7C8[], text_003CA9E8[],
  text_003CAC08[], text_003CAE10[], text_003CB3A0[], text_003CB578[];
extern node *kept_003D0588, *kept_003D05A0, *kept_003D05A8, *kept_003D05B8, *kept_003D05C0, *kept_003D05C8,
  *kept_003D05D0, *kept_003D05D8, *kept_003D05E0, *kept_003D0620, *kept_003D0628, *kept_003D0630, *kept_003D0638,
  *kept_003D0640, *kept_003D0648;
extern const u32 table_003C9960[];

// twins in the version's other files that these call
void *start_002B2598(void *object);
node *start_003187B8(node *object, u32 first, u16 half, const char *text, node *other);

/** 0x002F0998: as the program starts, the object at 0x004E1D90 put in the tree under the one at 0x004E1C40 */
void start_002F0998(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0588 = start_003187B8(&object_004E1D90, (u32)code_002F0AA0, 0, text_003C8340, &object_004E1C40);
  }
}

/** 0x002F20D8: as the program starts, the object at 0x004E1E90 put in the tree under the one at 0x004E1C40, with
 *  its half word 1 */
void start_002F20D8(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D05A0 = start_003187B8(&object_004E1E90, (u32)code_002F21E0, 1, text_003C9070, &object_004E1C40);
  }
}

/** 0x002F2CE0: as the program starts, the object at 0x004E1EB0 put in the tree under the one at 0x004E1C40 */
void start_002F2CE0(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D05A8 = start_003187B8(&object_004E1EB0, (u32)code_002F2DE8, 0, text_003C9288, &object_004E1C40);
  }
}

/** 0x002F6D98: as the program starts, the object at 0x004E1ED0 put in the tree under the one at 0x004E0930, with
 *  its half word 1 */
void start_002F6D98(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D05B8 = start_003187B8(&object_004E1ED0, (u32)code_002F6DE8, 1, text_003C9508, &object_004E0930);
  }
}

/** 0x002F8028: as the program starts, the object at 0x004E1EF0 put in the tree under the one at 0x004E0930 */
void start_002F8028(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D05C0 = start_003187B8(&object_004E1EF0, (u32)code_002F8078, 0, text_003C9768, &object_004E0930);
  }
}

/** 0x002F84B8: an object started, with its table and its last two words cleared, and given back */
holder *start_holder_002F84B8(holder *object) {
  start_002B2598(object);
  object->at_24 = 0;
  object->table = table_003C9960;
  object->at_20 = 0;
  return object;
}

/** 0x002F88A0: as the program starts, the object at 0x004E1F10 put in the tree under the one at 0x004E0930 */
void start_002F88A0(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D05C8 = start_003187B8(&object_004E1F10, (u32)code_002F88F0, 0, text_003C9950, &object_004E0930);
  }
}

/** 0x002F8E18: as the program starts, the object at 0x004E1F30 put in the tree under the one at 0x004E0930 */
void start_002F8E18(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D05D0 = start_003187B8(&object_004E1F30, (u32)code_002F8E68, 0, text_003C9A38, &object_004E0930);
  }
}

/** 0x002FC070: as the program starts, the object at 0x004E1F50 put in the tree under the one at 0x004E0930 */
void start_002FC070(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D05D8 = start_003187B8(&object_004E1F50, (u32)code_002FC0C0, 0, text_003C9DC8, &object_004E0930);
  }
}

/** 0x002FC890: as the program starts, the object at 0x004E1F70 put in the tree under the one at 0x004E0930 */
void start_002FC890(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D05E0 = start_003187B8(&object_004E1F70, (u32)code_002FC8E0, 0, text_003C9E60, &object_004E0930);
  }
}

/** 0x00307470: as the program starts, the object at 0x004E1FB0 put in the tree under the one at 0x004E1FD0 */
void start_00307470(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0620 = start_003187B8(&object_004E1FB0, (u32)code_00307508, 0, text_003CA7C8, &object_004E1FD0);
  }
}

/** 0x00307B70: as the program starts, the object at 0x004E1FD0 put in the tree under the one at 0x004E1CA0 */
void start_00307B70(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0628 = start_003187B8(&object_004E1FD0, (u32)code_00307C08, 0, text_003CA9E8, &object_004E1CA0);
  }
}

/** 0x003084E0: as the program starts, the object at 0x004E1FF0 put in the tree under the one at 0x004E1CA0 */
void start_003084E0(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0630 = start_003187B8(&object_004E1FF0, (u32)code_00308578, 0, text_003CAC08, &object_004E1CA0);
  }
}

/** 0x00308AB0: as the program starts, the object at 0x004E2010 put in the tree under the one at 0x004E0A30 */
void start_00308AB0(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0638 = start_003187B8(&object_004E2010, (u32)code_00308B48, 0, text_003CAE10, &object_004E0A30);
  }
}

/** 0x0030A4C0: as the program starts, the object at 0x004E2030 put in the tree under the one at 0x004E0A30 */
void start_0030A4C0(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0640 = start_003187B8(&object_004E2030, (u32)code_0030A510, 0, text_003CB3A0, &object_004E0A30);
  }
}

/** 0x0030D3B8: as the program starts, the object at 0x004E1F90 put in the tree under the one at 0x004E1C80 */
void start_0030D3B8(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003D0648 = start_003187B8(&object_004E1F90, (u32)code_0030D438, 0, text_003CB578, &object_004E1C80);
  }
}

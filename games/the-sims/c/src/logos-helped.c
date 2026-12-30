// Twins of the small functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run and that
// leave most of their work to another: objects and grids started, a text's length and a table cleared. Each is named by
// its address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-helped.json names it.

typedef unsigned int u32;
typedef unsigned short u16;
typedef struct { float at[4][4]; } grid;

// an object kept in a tree by a number of its own, here the CRC-32 of a text
typedef struct node {
  u32 at_0;
  const char *text;
  u32 key;
  u16 at_12, at_14;
  struct node *at_16;
} node;

// what these twins reach by its address, named by where the original has it
extern const char table_003CCC08[];
extern u32 count_003A1130;

// the twins these call
u32 *start_0032D668(u32 *object);
u32 crc_0032AA18(const char *text);
void put_in_tree_00318838(node *object);
int length_00344914(const char *text);
grid *plain_003246A0(grid *made);
void *fill_0034330C(void *start, int byte, u32 count);
void clear_three_00327D40(u32 *object);

/** 0x00317978: an object started by 0x0032D668, given its own table, and given back */
u32 *start_00317978(u32 *object) {
  start_0032D668(object);
  object[7] = (u32)table_003CCC08;
  return object;
}

/** 0x003187B8: an object given a text, the text's CRC-32 to be kept by, and three values, counted, put in the tree and given back.
 *  The last value leads to another object, or to nothing when it's the object itself */
node *start_003187B8(node *object, u32 first, u16 half, const char *text, node *other) {
  object->at_0 = first;
  object->text = text;
  object->key = crc_0032AA18(text);
  object->at_12 = half;
  object->at_14 = 0xFFFF;
  object->at_16 = other != object ? other : 0;
  count_003A1130++;
  put_in_tree_00318838(object);
  return object;
}

/** 0x0031B180: how many letters the text an object's first word leads to has */
int length_0031B180(const char *const *object) { return length_00344914(*object); }

/** 0x003246F8: a grid made the one that only moves, by three numbers, and given back */
grid *moving_003246F8(grid *made, const float *by) {
  float *row;
  plain_003246A0(made);
  row = made->at[3];
  row[0] = by[0];
  row[1] = by[1];
  row[2] = by[2];
  return made;
}

/** 0x00324748: a grid made the one that only scales, by three numbers, and given back */
grid *scaling_00324748(grid *made, const float *by) {
  plain_003246A0(made);
  made->at[0][0] = by[0];
  made->at[1][1] = by[1];
  made->at[2][2] = by[2];
  return made;
}

/** 0x003274E0: a table's rows, as many words as its word at 12 says, cleared */
void clear_rows_003274E0(const u32 *table) { fill_0034330C((void *)table[2], 0, table[3] * 4); }

/** 0x00327C88: an object's first three words cleared, and the object given back */
u32 *start_00327C88(u32 *object) {
  clear_three_00327D40(object);
  return object;
}

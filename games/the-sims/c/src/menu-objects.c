// Twins of four functions of The Sims's boot program, SLUS_205.73, that the main menu is the first part to run: three
// that start an object, and one that keeps an object's palettes. Each is named by its address in the comment above it,
// with what it reaches where the console keeps it, as games/the-sims/c/proof/addresses/menu-objects.json names it.

typedef unsigned int u32;
typedef unsigned char u8;

/** what 0x001150B0 reads of an object: the pictures whose palettes it keeps, and which of its thirteen rows are to be set again */
typedef struct {
  const u32 *pictures[14];
  u8 rows[13344];
  u8 again[13];
} keeper;

// the original keeps small values together, and its compiler reaches one there in a way of its own
#ifdef MATCHING
#define SMALL __attribute__((section(".sdata")))
#else
#define SMALL
#endif

// what these twins reach by its address, named by where the original has it
extern const char table_003AADC0[], table_003AB670[];
extern u32 value_003D0A04 SMALL;

// twins in the version's other files that these call
u32 *counted_0026BD30(u32 *object);
void *fill_0034330C(void *start, int byte, u32 count);
void take_row_00117B90(const keeper *object, const u32 *to, int row);

/** 0x001150B0: twelve of an object's pictures given back the palettes it keeps for them, those it has, and all its rows but the first and the seventh to be set again */
void give_palettes_001150B0(keeper *object) {
  u8 *at;
  int i, yes;
  if (object->pictures[0] != 0) take_row_00117B90(object, object->pictures[0], 0);
  if (object->pictures[1] != 0) take_row_00117B90(object, object->pictures[1], 1);
  if (object->pictures[2] != 0) take_row_00117B90(object, object->pictures[2], 2);
  if (object->pictures[3] != 0) take_row_00117B90(object, object->pictures[3], 3);
  if (object->pictures[4] != 0) take_row_00117B90(object, object->pictures[4], 4);
  if (object->pictures[5] != 0) take_row_00117B90(object, object->pictures[5], 5);
  if (object->pictures[6] != 0) take_row_00117B90(object, object->pictures[6], 6);
  if (object->pictures[7] != 0) take_row_00117B90(object, object->pictures[7], 7);
  if (object->pictures[9] != 0) take_row_00117B90(object, object->pictures[9], 8);
  if (object->pictures[10] != 0) take_row_00117B90(object, object->pictures[10], 9);
  if (object->pictures[12] != 0) take_row_00117B90(object, object->pictures[12], 11);
  if (object->pictures[13] != 0) take_row_00117B90(object, object->pictures[13], 12);
  yes = 1;
  i = 12;
  at = object->again + 12;
  do {
    *at-- = yes;
    i--;
  } while (i >= 0);
  object->again[0] = 0;
  object->again[6] = 0;
}

/** 0x00130338: an object started for another, with its table, five more inside it started and its other values cleared, and given back */
u32 *start_00130338(u32 *object, u32 other) {
  object[18] = (u32)table_003AADC0;
  counted_0026BD30(object + 6);
  counted_0026BD30(object + 7);
  counted_0026BD30(object + 8);
  counted_0026BD30(object + 9);
  counted_0026BD30(object + 10);
  object[0] = other;
  object[1] = 0;
  object[11] = 0;
  object[12] = 0;
  object[13] = 0;
  object[14] = 0;
  object[15] = 0;
  object[16] = 0;
  object[17] = 0;
  return object;
}

/** 0x00136DB0: an object started, with its table, four more inside it started and its other values cleared, and given back */
u32 *start_00136DB0(u32 *object) {
  object[1] = 0;
  object[0] = 0;
  counted_0026BD30(object + 3);
  counted_0026BD30(object + 4);
  counted_0026BD30(object + 5);
  counted_0026BD30(object + 6);
  object[2] = (u32)table_003AB670;
  object[7] = 0;
  object[10] = 0;
  object[11] = 0;
  return object;
}

/** 0x00156648: an object's five words cleared, with the one at 0x003D0A04, and the object given back */
u32 *clear_00156648(u32 *object) {
  fill_0034330C(object, 0, 16);
  value_003D0A04 = 0;
  object[4] = 0;
  return object;
}

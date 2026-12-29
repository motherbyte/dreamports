// Twins of three functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run to start three
// small objects. Each is named by its address in the comment above it, with what it reaches where the console keeps it,
// as games/the-sims/c/proof/addresses/logos-calls-small.json names it.
//
// The original reaches values of eight bytes or fewer, as these objects are, from one place it keeps in a register, so
// they're in a file of their own, which `match` builds the same way.

typedef unsigned short u16;
typedef unsigned int u32;

/** an object of a table and sixteen bits, as 0x0023AE30 makes one ready */
typedef struct { const u32 *table; u16 value; } small;

extern small object_003D0880, object_003D0950, object_003D0958;
extern const u32 table_003B8508[], table_003BC220[], table_003BD440[];

// the twin in boot.c that these call
u32 *ready_0023AE30(u32 *object, int value);

/** 0x002139D8: the object at 0x003D0880 started, with 3 and its table, in one step that isn't 0, for everything */
void start_002139D8(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  ready_0023AE30((u32 *)&object_003D0880, 3);
  object_003D0880.table = table_003B8508;
}

/** 0x00252AE0: the object at 0x003D0950 started, with 4 and its table, in one step that isn't 0, for everything */
void start_00252AE0(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  ready_0023AE30((u32 *)&object_003D0950, 4);
  object_003D0950.table = table_003BC220;
}

/** 0x00258DE8: the object at 0x003D0958 started, with 1 and its table, in one step that isn't 0, for everything */
void start_00258DE8(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  ready_0023AE30((u32 *)&object_003D0958, 1);
  object_003D0958.table = table_003BD440;
}

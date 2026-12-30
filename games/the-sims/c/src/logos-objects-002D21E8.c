// A twin of a function of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x002D21E8 and
// that calls another, already made: an object started with a table of its own. It's named by its address in the
// comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-objects-002D21E8.json names it.

typedef unsigned int u32;

/** an object with a table, as logos-objects-002A8A30.c lays it out */
typedef struct { const u32 *table; } pictured;

// the table this object is given, which no twin rewrites
extern const u32 table_003C64B0[];

// a twin in another of the version's files that this calls
pictured *start_002CDCB0(pictured *object);

/** 0x002D21E8: an object started as 0x002CDCB0 starts one, with the table at 0x003C64B0, and given back */
pictured *start_002D21E8(pictured *object) {
  start_002CDCB0(object);
  object->table = table_003C64B0;
  return object;
}

// A twin of a function of The Sims's boot program, SLUS_205.73, that switching on and the logos run and that starts an
// object with its table and subobjects. It's named by its address in the comment above it, with what it reaches where
// the console keeps it, as games/the-sims/c/proof/addresses/logos-starts-002FF2E8.json names it.

typedef unsigned int u32;

// the table the object is given, which no twin rewrites, and where the object is kept once it's made
extern const u32 table_003CA360[];
extern u32 *object_003D05F0;

// twins in the version's other files that this calls
u32 *start_00317978(u32 *object);
u32 *start_003231D8(u32 *object);
u32 *made_001EF698(u32 *object);
u32 *clear_first_002DC748(u32 *object);

/** 0x002FF2E8: an object started as 0x00317978 does, given a table of its own, with objects at words 98, 113, 171 and
 *  173 started and cleared, two words cleared, kept, and given back */
u32 *start_002FF2E8(u32 *object) {
  start_00317978(object);
  object[7] = (u32)table_003CA360;
  start_003231D8(object + 98);
  made_001EF698(object + 113);
  clear_first_002DC748(object + 171);
  clear_first_002DC748(object + 173);
  object_003D05F0 = object;
  object[22] = 0;
  object[172] = 0;
  return object;
}

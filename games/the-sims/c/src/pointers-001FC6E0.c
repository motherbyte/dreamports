// Twins of two functions of The Sims's boot program, SLUS_205.73, that reach inside an object: 12 bytes into it, and
// its word at 0 plus sixteen times its word at 84. Each is named by its address in the comment above it.

typedef unsigned int u32;

/** 0x001FC6E0: 12 bytes into an object, and where that is */
u32 pointer_at_12_001FC6E0(u32 object) { return object + 12; }

/** 0x001FC770: an object's word at 0 plus its word at 84 sixteen times over */
u32 pointer_at_84_001FC770(const u32 *object) { return object[0] + (object[21] << 4); }

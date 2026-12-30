// Twins of functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002F8F78 to
// 0x0030DCA0: six that ask an already made function to put an object in the tree as the program starts, and one that
// starts an object with its table and subobjects. Each is named by its address in the comment above it, with what it
// reaches where the console keeps it, as games/the-sims/c/proof/addresses/logos-starts-002F8F78.json names it.

typedef unsigned int u32;

// the table the object 0x002FCA10 starts is given, which no twin rewrites
extern const u32 table_003C9F60[];

// twins in the version's other files that these call
void start_002F8E18(int starting, int order);
void start_002FC890(int starting, int order);
u32 *start_0032D668(u32 *object);
u32 *start_003231D8(u32 *object);
u32 *clear_first_002DC748(u32 *object);
void start_00308AB0(int starting, int order);
void start_0030A4C0(int starting, int order);
void start_0030D3B8(int starting, int order);
void start_0030DB20(int starting, int order);

/** 0x002F8F78: what 0x002F8E18 does as the program starts */
void start_002F8F78(void) { start_002F8E18(1, 0xFFFF); }

/** 0x002FC9F0: what 0x002FC890 does as the program starts */
void start_002FC9F0(void) { start_002FC890(1, 0xFFFF); }

/** 0x002FCA10: an object started as 0x0032D668 does, given a table of its own, with an object at word 8 and a cleared
 *  object at word 23, and given back */
u32 *start_002FCA10(u32 *object) {
  start_0032D668(object);
  object[7] = (u32)table_003C9F60;
  start_003231D8(object + 8);
  clear_first_002DC748(object + 23);
  object[24] = 0;
  return object;
}

/** 0x00308CB8: what 0x00308AB0 does as the program starts */
void start_00308CB8(void) { start_00308AB0(1, 0xFFFF); }

/** 0x0030A670: what 0x0030A4C0 does as the program starts */
void start_0030A670(void) { start_0030A4C0(1, 0xFFFF); }

/** 0x0030D898: what 0x0030D3B8 does as the program starts */
void start_0030D898(void) { start_0030D3B8(1, 0xFFFF); }

/** 0x0030DCA0: what 0x0030DB20 does as the program starts */
void start_0030DCA0(void) { start_0030DB20(1, 0xFFFF); }

// Twins of functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002F6F40 to
// 0x00316C80 and that call an already made function as the program starts, putting an object in the tree. Each is named
// by its address in the comment above it. The original built them with -G8, as the files of their addresses in
// games/the-sims/proof/stretches/ say.

// twins in the version's other files that these call
void start_002F6D98(int starting, int order);
void start_002F8028(int starting, int order);
void start_002F88A0(int starting, int order);
void start_002FC070(int starting, int order);
void start_00307470(int starting, int order);
void start_00307B70(int starting, int order);
void start_003084E0(int starting, int order);
void start_00315B90(int starting, int order);
void start_00315F60(int starting, int order);
void start_00316340(int starting, int order);
void start_003166F8(int starting, int order);
void start_00316AC0(int starting, int order);

/** 0x002F6F40: what 0x002F6D98 does as the program starts */
void start_002F6F40(void) { start_002F6D98(1, 0xFFFF); }

/** 0x002F81E0: what 0x002F8028 does as the program starts */
void start_002F81E0(void) { start_002F8028(1, 0xFFFF); }

/** 0x002F8A00: what 0x002F88A0 does as the program starts */
void start_002F8A00(void) { start_002F88A0(1, 0xFFFF); }

/** 0x002FC1E0: what 0x002FC070 does as the program starts */
void start_002FC1E0(void) { start_002FC070(1, 0xFFFF); }

/** 0x00307678: what 0x00307470 does as the program starts */
void start_00307678(void) { start_00307470(1, 0xFFFF); }

/** 0x00307D78: what 0x00307B70 does as the program starts */
void start_00307D78(void) { start_00307B70(1, 0xFFFF); }

/** 0x003086E8: what 0x003084E0 does as the program starts */
void start_003086E8(void) { start_003084E0(1, 0xFFFF); }

/** 0x00315D50: what 0x00315B90 does as the program starts */
void start_00315D50(void) { start_00315B90(1, 0xFFFF); }

/** 0x00316120: what 0x00315F60 does as the program starts */
void start_00316120(void) { start_00315F60(1, 0xFFFF); }

/** 0x00316500: what 0x00316340 does as the program starts */
void start_00316500(void) { start_00316340(1, 0xFFFF); }

/** 0x003168B8: what 0x003166F8 does as the program starts */
void start_003168B8(void) { start_003166F8(1, 0xFFFF); }

/** 0x00316C80: what 0x00316AC0 does as the program starts */
void start_00316C80(void) { start_00316AC0(1, 0xFFFF); }

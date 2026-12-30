// Twins of fourteen functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run between
// 0x001C0BD8 and 0x002CC128: each asks an already made start-up step to do what it does as the program starts. Each is
// named by its address in the comment above it.

// twins in the version's other files that these call
void start_001C0A70(int starting, int order);
void start_0029CC88(int starting, int order);
void start_002A87D8(int starting, int order);
void start_002A91D8(int starting, int order);
void start_002ABD98(int starting, int order);
void start_002B0860(int starting, int order);
void start_002B0F30(int starting, int order);
void start_002B11B8(int starting, int order);
void start_002B2240(int starting, int order);
void start_002B27C8(int starting, int order);
void start_002C50A0(int starting, int order);
void start_002C5D80(int starting, int order);
void start_002CADC8(int starting, int order);
void start_002CBF78(int starting, int order);

/** 0x001C0BD8: what 0x001C0A70 does as the program starts */
void start_001C0BD8(void) { start_001C0A70(1, 0xFFFF); }

/** 0x0029CDE8: what 0x0029CC88 does as the program starts */
void start_0029CDE8(void) { start_0029CC88(1, 0xFFFF); }

/** 0x002A89B0: what 0x002A87D8 does as the program starts */
void start_002A89B0(void) { start_002A87D8(1, 0xFFFF); }

/** 0x002A9388: what 0x002A91D8 does as the program starts */
void start_002A9388(void) { start_002A91D8(1, 0xFFFF); }

/** 0x002ABF58: what 0x002ABD98 does as the program starts */
void start_002ABF58(void) { start_002ABD98(1, 0xFFFF); }

/** 0x002B09F8: what 0x002B0860 does as the program starts */
void start_002B09F8(void) { start_002B0860(1, 0xFFFF); }

/** 0x002B10B0: what 0x002B0F30 does as the program starts */
void start_002B10B0(void) { start_002B0F30(1, 0xFFFF); }

/** 0x002B1330: what 0x002B11B8 does as the program starts */
void start_002B1330(void) { start_002B11B8(1, 0xFFFF); }

/** 0x002B2518: what 0x002B2240 does as the program starts */
void start_002B2518(void) { start_002B2240(1, 0xFFFF); }

/** 0x002B29F8: what 0x002B27C8 does as the program starts */
void start_002B29F8(void) { start_002B27C8(1, 0xFFFF); }

/** 0x002C5358: what 0x002C50A0 does as the program starts */
void start_002C5358(void) { start_002C50A0(1, 0xFFFF); }

/** 0x002C5F30: what 0x002C5D80 does as the program starts */
void start_002C5F30(void) { start_002C5D80(1, 0xFFFF); }

/** 0x002CAF88: what 0x002CADC8 does as the program starts */
void start_002CAF88(void) { start_002CADC8(1, 0xFFFF); }

/** 0x002CC128: what 0x002CBF78 does as the program starts */
void start_002CC128(void) { start_002CBF78(1, 0xFFFF); }

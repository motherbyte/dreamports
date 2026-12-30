// Twins of five functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run to start what
// earlier steps start, as the program starts.

// twins in the version's other files that these call
void start_00134F30(int starting, int order);
void start_0014BDC8(int starting, int order);
void start_00154ED8(int starting, int order);
void start_00174ED0(int starting, int order);
void start_00175538(int starting, int order);

/** 0x001350B0: what 0x00134F30 starts as the program starts */
void start_all_001350B0(void) { start_00134F30(1, 0xFFFF); }

/** 0x0014C2A8: what 0x0014BDC8 starts as the program starts */
void start_all_0014C2A8(void) { start_0014BDC8(1, 0xFFFF); }

/** 0x001551E0: what 0x00154ED8 starts as the program starts */
void start_all_001551E0(void) { start_00154ED8(1, 0xFFFF); }

/** 0x001750E0: what 0x00174ED0 starts as the program starts */
void start_all_001750E0(void) { start_00174ED0(1, 0xFFFF); }

/** 0x001756C8: what 0x00175538 starts as the program starts */
void start_all_001756C8(void) { start_00175538(1, 0xFFFF); }

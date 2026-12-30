// Twins of ten functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x002CEC28,
// 0x002D1A18, 0x002D2020, 0x002D23F8, 0x002D2A00, 0x002D35B0, 0x002D3A00, 0x002D3D00, 0x002F2328 and 0x002F3150 and
// that call another, already made: each does, as the program starts, what a tree start does. Each is named by its
// address in the comment above it.

// twins in the version's other files that these call
void start_002CE990(int starting, int order);
void start_002D17E0(int starting, int order);
void start_002D1E58(int starting, int order);
void start_002D2280(int starting, int order);
void start_002D2880(int starting, int order);
void start_002D33E0(int starting, int order);
void start_002D3868(int starting, int order);
void start_002D3AE8(int starting, int order);
void start_002F20D8(int starting, int order);
void start_002F2CE0(int starting, int order);

/** 0x002CEC28: what 0x002CE990 does as the program starts */
void first_step_002CEC28(void) { start_002CE990(1, 0xFFFF); }

/** 0x002D1A18: what 0x002D17E0 does as the program starts */
void first_step_002D1A18(void) { start_002D17E0(1, 0xFFFF); }

/** 0x002D2020: what 0x002D1E58 does as the program starts */
void first_step_002D2020(void) { start_002D1E58(1, 0xFFFF); }

/** 0x002D23F8: what 0x002D2280 does as the program starts */
void first_step_002D23F8(void) { start_002D2280(1, 0xFFFF); }

/** 0x002D2A00: what 0x002D2880 does as the program starts */
void first_step_002D2A00(void) { start_002D2880(1, 0xFFFF); }

/** 0x002D35B0: what 0x002D33E0 does as the program starts */
void first_step_002D35B0(void) { start_002D33E0(1, 0xFFFF); }

/** 0x002D3A00: what 0x002D3868 does as the program starts */
void first_step_002D3A00(void) { start_002D3868(1, 0xFFFF); }

/** 0x002D3D00: what 0x002D3AE8 does as the program starts */
void first_step_002D3D00(void) { start_002D3AE8(1, 0xFFFF); }

/** 0x002F2328: what 0x002F20D8 does as the program starts */
void first_step_002F2328(void) { start_002F20D8(1, 0xFFFF); }

/** 0x002F3150: what 0x002F2CE0 does as the program starts */
void first_step_002F3150(void) { start_002F2CE0(1, 0xFFFF); }

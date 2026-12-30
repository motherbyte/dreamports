// Twins of four functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x002CCE28,
// 0x002CD820, 0x002D6BD0 and 0x002F0BB0 and that call another, already made: each does, as the program starts, what a
// tree start does. Each is named by its address in the comment above it.

// twins in the version's other files that these call
void start_002CCC78(int starting, int order);
void start_002CD6A0(int starting, int order);
void start_three_002D66C0(int starting, int order);
void start_002F0998(int starting, int order);

/** 0x002CCE28: what 0x002CCC78 does as the program starts */
void first_step_002CCE28(void) { start_002CCC78(1, 0xFFFF); }

/** 0x002CD820: what 0x002CD6A0 does as the program starts */
void first_step_002CD820(void) { start_002CD6A0(1, 0xFFFF); }

/** 0x002D6BD0: what 0x002D66C0 does as the program starts */
void first_step_002D6BD0(void) { start_three_002D66C0(1, 0xFFFF); }

/** 0x002F0BB0: what 0x002F0998 does as the program starts */
void first_step_002F0BB0(void) { start_002F0998(1, 0xFFFF); }

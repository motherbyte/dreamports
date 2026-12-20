# On a computer, a C local can sit just past the work memory, which a test of one end takes for the console's memory.

About: Ice Mountain Zone act 2; sonic-ice-mountain-act-2; 0x08046EAC; 0x0803FA40

Proof: #1889; sonic-ice-mountain-act-2

PlayerSensorPairDown, 0x08046EAC, stores to two locals of its caller, which the original keeps on its stack in the fast work memory, 2 cycles a store. Its C told the clock a pointer's own address whenever it was less than the cartridge's start above the external work memory's, and in the build that plays on a computer the two locals had addresses above the work memory, so the clock timed the stores as 8 and 10 cycles. Those 6 cycles, at line 42 of frame 3576 of `sonic-ice-mountain-act-2`, moved the water's interrupt so that the store switching the waves' DMA on came after the line's H-blank. The C now takes a pointer as the console's only inside the external work memory's 256 KB or the internal's 32 KB, and otherwise times it as the stack, as the original's locals are; PlayerSensorCast, 0x0803FA40, does the same for its rotation.

# A small value of another file is reached by its whole address, even in code built with -G8

About: Switching on and the logos; 002D3E90; 002D3FC0; 002D4418

Proof: #3060

The functions from 0x002D3E90 to 0x002D4598 of SLUS_205.73 are the original's bytes at `-O2 -G8`, and yet they reach the pointers at 0x003D05EC, 0x003D0508 and 0x003D039C by their whole address, in one instruction with a half of it and one with the rest. That is what comes out when the compiler takes a value for small and the assembler, which isn't told its size, writes the address out. The compiler `match` runs says the size of every value it names, so the twin comes out by the distance from `$gp`, and shorter. Said to be of 16 bytes to the assembler, with `asm(".extern name, 16");` under `MATCHING`, each comes out as the original's. An array with no size isn't the same: its address is made apart from the load, and the bytes differ.

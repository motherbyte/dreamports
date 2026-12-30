# Its library for texts and memory comes from another compiler

About: Switching on and the logos; 00343208; 00344A50; 00346058; 00344914

Proof: #2805

No compiler the tools have makes all of the C library's functions for texts and memory, from 0x00343174 to 0x003460AB of SLUS_205.73, as the original's. 0x00344A50 and 0x00346058 come out as its bytes with Sony's 2.9-ee-991111-01 at `-O2 -G0` and with none of SN Systems' builds. 0x00343208 does with SN Systems' 2.95.2-273a at `-O2 -G0 -fno-gcse`, and only with a few empty `asm`s that keep a value in a register of its own: that build fills a short loop up with `nop` and puts a store in its branch's delay slot, as the library does, and Sony's leaves the slot empty. The branch at 0x00343230 is never taken, so calls can't take every way of 0x00343208.

The others use the console's 128-bit instructions, which plain C doesn't come out as. `twin` proves each: 2,000 calls are enough for 0x00343174 and 0x0034330C, 50,000 for 0x00344800, 0x00344914 and 0x00344C60, and 1,500,000 with `--seed 5` for 0x003446BC, which goes on past sixteen bytes only where two different places hold the same sixteen with no text's end in them.

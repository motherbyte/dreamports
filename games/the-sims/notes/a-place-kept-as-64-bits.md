# A copy of a pointer the compiler drops stays when it's kept as a number of 64 bits

About: Switching on and the logos; 003291F0; 0030DB20; 00315B90; 0033C060

Proof: #2920

0x003291F0 of SLUS_205.73 looks for a value in four steps. At each it copies the step's place to another register before it looks for a next one, and where there's none it reads the value through the copy. With SN Systems' 2.95.2-273a at `-O2 -G0` a plain copy is left out or moved, as the compiler takes both for one: none of nine shapes of its C tried has all three where the original does. With the copy in a `long long` made from an `int`, each copy is the original's. Read back with a cast or a union it takes two shifts the original doesn't have, and an empty `asm` that gives back the pointer from it, under `#ifdef MATCHING`, takes them away: the bytes are then the original's.

0x0030DB20 and the seven like it from 0x00315B90 to 0x00317298 keep what they start by its distance from `$gp`, and are the original's bytes at `-O2 -G8`, as in the note on small values. 0x0031D398 and 0x0031D6F0 do the same work and are at `-O2 -G0`. 0x0033C060, just before the small steps of the console's libraries, comes out the same with Sony's EE-GCC 2.9-ee-991111-01 at `-O2 -G0`, as they do.

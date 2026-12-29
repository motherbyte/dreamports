# The library that decodes its films was built by Sony's compiler, not by SN Systems'.

About: Switching on and the logos; 00336658; 00337B00; 00338F18; 00338F38; 0033B010

Proof: #2897

The functions from 0x00335610 to 0x0033B0AF of SLUS_205.73 decode films. With SN Systems' 2.95.2-273a at `-O2 -G0`, 0x00338F38 differs in 33 of 38 words from the C that comes out as the original's bytes with Sony's EE-GCC 2.9-ee-991111-01 at the same flags. The small ones, such as 0x00336658 and 0x003390C0, come out the same with either.

In 0x00337B00 the order of the cases in the last `switch` picks the registers: with 3 before 1 and 2 it's the original's bytes, and with 1, 2, 3 two registers change places. 0x00338F18 makes 64 bits a number of 32 in two shifts, and only an empty `asm` between them leaves the second after the return's jump, as the original has it.

0x0033B010 writes the vector units' control register 28. The emulator the function check uses keeps that at 0x1000FFC0, an address of its own the kit doesn't have, so `twin` finds a difference there that the console hasn't. `match` proves it instead, with the constant 1 in a variable and the wait made with a `goto`, as a `do` loop gets an empty instruction before it.

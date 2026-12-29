# Some stores to a named value come out the same only when the twin says the value is with the small ones.

About: Switching on and the logos; 0015F988

Proof: #2862

In 0x0015F988 of SLUS_205.73 the value at 0x003CFD08 is cleared in one step of the assembler's, which leaves the value's address in a register no other code uses. SN Systems' 2.95.2-273a at `-O2 -G0` works the address out by itself instead, in a register of the function's, and that moves what comes after it. Giving the twin's `extern` for the value `__attribute__((section(".sdata")))` under `#ifdef MATCHING` brings back the original's bytes, with no other flags. In the same function the value at 0x003AB440 is read before bytes that come earlier in the C, and an `extern const` for it does that. Asking for `-G8` instead makes the compiler keep float constants in a section of their own, which the original, as in 0x001E2AF0, doesn't.

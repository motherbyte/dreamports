# One step of a sum in the heap's start comes a store later than the compiler puts it.

About: Switching on and the logos; 00326988

Proof: #2799

0x00326988 of SLUS_205.73 starts a heap with one free block, whose second word is its size moved up a bit with the lowest bit set. The original clears the block's first and fourth words before it sets that bit. SN Systems' 2.95.2-273a at `-O2 -G0` sets it before the fourth word is cleared, in all 24 orders of the four stores with the word made in one line, and in every order tried with it made in two. With a loop that runs once around the step that sets the bit, the order is the original's, but an empty instruction more goes in after the branch. An empty `asm` that takes and gives back the word between its two steps, under `#ifdef MATCHING`, gives the original's bytes.

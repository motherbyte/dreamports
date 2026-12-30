# A word cleared just before a branch stays before it when the store is volatile

About: Switching on and the logos; 002EF190; 002ED1B0

Proof: #2796

In 0x002EF190 of SLUS_205.73 a block's flags are cleared just before the last branch, and the branch's delay slot holds something else. With a plain store SN Systems' 2.95.2-273a at `-O2 -G0` puts the store in the slot, two words other than the original's. A `do` around the store or the lines after it makes the function one instruction longer. With the store made through a `volatile` pointer the twin is the original's bytes, as it is with an empty `asm` after a plain one, and each of the two lists needs a pointer of its own for the registers.

In 0x002ED1B0 a place two numbers are put at may be where the numbers are, so each load and store has to stay in the original's order. Without `may_alias` on the numbers' type the twin read the second number too early, and `twin` found it at its sixth call.

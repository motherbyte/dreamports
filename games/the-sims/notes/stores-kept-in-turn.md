# Stores kept in turn, and a loop with a call made longer

About: Switching on and the logos; 002D87D0; 002DA560

Proof: #2881

0x002D87D0 of SLUS_205.73 clears most of an object and sets its words at 76 and 72 to -1, the first before the zeros and the second after them. With plain stores SN Systems' 2.95.2-273a at `-O2 -G0` puts both together before the zeros, 14 words other than the original's. A `volatile` store of the word at 72 alone changes nothing, and a `do` around it moves another instruction. With every store after the two calls made through one `volatile` pointer, in the original's order, the twin is the original's bytes.

The first loop of 0x002DA560 is six instructions long with a call in it, and the original has a seventh, a `nop` before the branch. The GNU assembler `match` runs leaves that loop as it is. An `asm` of one `nop` under `#ifdef MATCHING` that only takes the loop's pointer gives the original's bytes. One that also gives the pointer back moves the call's delay slot, and one that takes nothing swaps two registers.

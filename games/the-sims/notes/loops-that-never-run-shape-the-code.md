# A do around a macro, or a loop that never runs, changes the bytes both of The Sims's compilers make.

About: Switching on and the logos; 0011DEF0; 00359438

Proof: #2865

Both compilers note where a loop starts and ends, even one that runs once or never, and don't move an instruction across it. 0x0011DEF0 starts four objects alike: with the steps in a macro inside `do` and `while (0)`, 73 of its 75 words differed, and with the same steps in braces alone it came out the same, once the four stores were in the right order (the table, the two words, then the flag).

0x00359438, what's left over of a division of 64 bits, is the other way round. It's the compiler's own library, built by Sony's 2.9-ee-991111-01 at `-O2 -G0`, and its macros do have a `do` around them. The compiler also lines up the place after a loop's start to 8 bytes, so a loop that never runs, in the `else` of an `if (1)` where the zeros at the top are counted, puts in the four empty instructions the original has there. What is left times 65,536 is worked out in 64 bits, and the division by zero is `1 / d0`, the number just found to be 0, not `1 / d1`: that one name gave 65 words in other registers.

So where a twin has the right instructions in another order, or a few empty ones too few, look at which macros had a `do` around them.

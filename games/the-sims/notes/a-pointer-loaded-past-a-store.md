# The console's small libraries come from Sony's compiler, and one function needs its pointer kept as a pointer

About: Switching on and the logos; 0033C248; 0033CD20; 0033DC70; 0033DFA0

Proof: #2898

The functions of SLUS_205.73 from 0x0033C248 that clear the screen, set how memory is moved, fill in lists of commands and work with the vector units, the two for numbers at 0x0033FF60 and 0x00341A08, and 0x00342F60, all come out as the original's bytes with EE-GCC 2.9-ee-991111-01 at `-O2 -G0`.

0x0033CD20 stores five values in the hardware's registers, and loads the fourth of them after the second is stored and before the third is. That compiler moves a load past a `volatile` store only when the two are of different types. With the value kept as a number, every order of the lines tried differed in 16 words or more. With it kept as the pointer it is, the function was the same.

0x0033DC70 and 0x0033DFA0 store two numbers in the hardware's registers, the second in the delay slot of the way back. A `volatile` store is never put there, and a plain one to a fixed address is made in another form. An empty `asm` that takes and gives back the first number and each of the two addresses gives the original's bytes.

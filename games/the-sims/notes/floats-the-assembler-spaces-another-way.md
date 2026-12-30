# Two functions with floats don't come out the same bytes, as the original's assembler spaced them another way

About: Switching on and the logos; 002B1578; 002D7EC0; 002B3EC0; 002C8BB8

Proof: #2904

0x002B1578 and 0x002D7EC0 of SLUS_205.73 compare floats or make them whole numbers. SN Systems' 2.95.2-273a leaves it to the assembler to put an empty instruction where the processor has to wait. The one `match` runs is GNU's. It puts one between a float made a whole number and a branch on that number, twice in 0x002D7EC0, where the original has none. In 0x002B1578 it leaves out two the original has, one between a comparison and its branch and one after a zero is put in a float register. With the C in the right shape, at `-O2 -G8`, those two were what was left. No C tried changes them, so `twin` proves both functions, from plain C.

0x002B3EC0 stores a pointer by its distance from `$gp`, and is the original's bytes at `-O2 -G8`, like those in the note on small values.

0x002C8BB8 finds a list of a size from the object, 96 bytes in. With the list named as part of the object, or its place added in one step, the compiler adds the 96 first. With the size's part and the object added as numbers, made a pointer, and the lists before it added in a step of their own, the bytes are the original's.

# The C library's start comes from Sony's compiler, and a test of two halves at once from one load of 64 bits

About: Switching on and the logos; 0033C818; 0033CC40; 0034AB58; 00352568; 00134F30

Proof: #2905

In SLUS_205.73 the function that starts the C library's own values, 0x0034AB58, the ones that clear and compare the library's versions, such as 0x00352568, and 0x00359978 come out as the original's bytes with EE-GCC 2.9-ee-991111-01 at `-O2 -G0`. SN Systems' 2.95.2-273a makes 0x00359978 five instructions longer, as it calls where Sony's jumps.

0x0033C818 asks whether the first of four values of 16 bits is 1 and the third is 0. As two tests of a `short`, or of 16-bit fields of a 64-bit word, the compiler loads each by itself. With the 64 bits loaded at once and both values kept with one mask, the function is the original's bytes.

0x0033CC40 clears the status of the console's moves by reading it and storing part of it back. The original has that store in the delay slot of the next call, where this compiler never puts a `volatile` one. With the read `volatile` and the store plain, the function is the same.

0x00134F30 stores its answer by its distance from `$gp`, so it's one built by SN Systems' compiler with `-G8`. The section attribute `.sdata` on the declaration at `-G0` left it an instruction longer.

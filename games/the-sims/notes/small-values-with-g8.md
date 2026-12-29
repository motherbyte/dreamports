# Some of the game's own code reaches small values from one register, as a build with -G8 does.

About: Switching on and the logos; 002139D8; 00252AE0; 00258DE8

Proof: #2863

The functions at 0x002139D8, 0x00252AE0 and 0x00258DE8 of SLUS_205.73 reach the eight-byte objects at 0x003D0880, 0x003D0950 and 0x003D0958 by their distance from `$gp`, which the program's start sets to 0x003D78F0. With SN Systems' 2.95.2-273a at `-O2 -G0` their twins come out two instructions longer, as each address is made in full. At `-O2 -G8` all three are the original's bytes, with each object declared as a struct of eight bytes. An `extern` array with no size isn't small to that compiler, so the tables these functions put in the objects are still reached in full, as the original does. A section attribute of `.sdata` on the declaration changes nothing at `-G0`.

# The boot program's sums of doubles were built by Sony's compiler, not by SN Systems' as the code around them.

About: Switching on and the logos; 001EFF90; 001F06A0; 001F0AB8; 001F0BC8; 001F1558

Proof: #2789; #2862

The functions at 0x001EFF90, 0x001F06A0, 0x001F0AB8 and 0x001F0BC8 of SLUS_205.73 work with doubles and floats taken apart. The same C comes out as the original's bytes in all four with EE-GCC 2.9-ee-991111-01 at -O2 -G0. SN Systems' 2.95.2-273a, 2.95.3-114 and 2.95.3-136 gave 0x001EFF90 two instructions fewer from that C, as they turn its first loop into one that counts down, fill the slot after each loop's branch and read the sum's fraction again; the other three, which have no loop, come out the same either way. The functions after them at 0x001F3258 and 0x002018F8 are the other way round: their C is the same bytes with 2.95.2-273a, and differs with Sony's. 0x001F1558, which makes a float a whole number, saves its registers as Sony's does and comes out the same with it. So where a function between 0x001EFF90 and 0x001F15EF, or another of a compiler's own routines, won't match and has a loop, try Sony's first.

# A small bubble that sways one way gives back tiles it never took, which shows a sprite at the screen's corner.

About: Ice Mountain Zone act 1; title-demos; 0x08006C34; 0x08091200; 0x080913E4

Proof: #3036; title-demos

A bubble keeps in one byte what kind it is or how it sways. A big bubble is marked 4 there and takes its tiles from the sprites' heap, so `TaskDestructor_AirBubble` (0x080913E4) gives them back for a 4. A small bubble made by `CreateSmallBubble` (0x08091200) with a sway of 4 bursts as if it were a big one, though its tiles are always the same ones, at 0x06012A20, before the heap's start at 0x06013200.

`VramFree` (0x08006C34) counts from the heap's start in 128-byte stretches and keeps 16 bits of the count, so 16 before the start comes out as 65,520. The 0 it writes there is 128 KB past the heap's table, and the console's fast work memory repeats every 32 KB, so it lands 32 bytes before the table, on the first halfword of sprite 124 in the list that goes to the console. That sprite stops being hidden for the next picture: 8 x 8 pixels at the top left corner, with tile 512. In the fourth title demo it happens on frame 20294.

In C the memory doesn't repeat, so `VramFree` counts with a sign there, which comes to the same place.

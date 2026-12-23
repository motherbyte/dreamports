# A few frames of sound still differ in some acts started from the course select, depending on when A was pressed.

About: The course select; Secret Base Zone act 2; X Zone; Cosmic Angel Zone; Casino Paradise Zone act 1; Special stage 7

Proof: #92; #2640; special-stage-7

With the fade-in in place, act 2 differed by its sound on one frame, 224 frames after the fade ended, when A came at frame 4760, and on none when it came at 4767, in the same recording. Secret Base act 2 and X Zone differ on the fade's last frame and the next by the same amounts, 16.8 steps in the original and 2.4 in the Dreamport around 125 Hz, with A pressed 180 frames apart. Cosmic Angel differs on 7 frames. The original is the louder each time. What the screen's song had reached when it stopped may be why, but that isn't shown yet.

In C, `special-stage-7` has it too, on frames 2234 and 2235, 14 frames after A picks Cosmic Angel Zone at 2220: 16.9 steps in the original and 2.5 in the Dreamport around 125 Hz, on the left. The pictures and the 294,400 bytes of work memory are the same after both frames, so the game and its sound library did the same. The console's time isn't why: the clock was 55 cycles short in frame 2234, and with 32 of them given back, by timing `MP2K_event_lfos` (0x080976A8), the same two frames differed by the same amounts.

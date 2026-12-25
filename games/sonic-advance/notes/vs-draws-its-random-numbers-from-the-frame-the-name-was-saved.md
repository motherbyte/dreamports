# VS draws its random numbers from the frame the name was saved, so a frame lost in that save moves the item boxes.

About: VS, for 2 to 4 players; vs-2-players-round; 0x080595A8; 0x0800E934; 0x0803D25C; 0x0803BC34

Proof: #2647; vs-2-players-round

The first console's seed is the save's player number, at 0x03005164, plus `gFrameCount`, at 0x03001B24, as the wait for the others starts (0x0800E934). The player number is itself `gFrameCount` as a new name is saved (0x080595A8). The seed goes to every console in the packet that starts the round, and the stage draws the next mystery item box's place from it every 512 frames (0x0803D25C).

The original's save with its interrupts off loses one more frame than C with no console time told. The pictures still matched for 6,489 frames, until a box showed at the first player's right edge that the original has elsewhere. With the save's runs told in `Task_80595DC`, the count, the seed and the boxes are the original's. The save after the results (0x0803BC34) needs the same, or the continue screen's colours turn a frame late from frame 15623.

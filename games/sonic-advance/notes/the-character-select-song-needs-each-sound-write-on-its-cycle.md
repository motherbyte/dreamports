# The character select's song matches once the kit takes each write to the sound chip at its own cycle.

About: Time Attack; The character select; time-attack-menu; character-select; time-attack-result

Proof: #550; #2614; #2646; #2741

The Time Attack menu plays the character select's song. Its wave note is slow: one step can last 16,384 cycles, so whether the last step comes just before or just after the write that stops the note decides the level it leaves, which is loud in the low bands. In C, frames 1963 and 2083 of `character-select` and frame 2043 of `time-attack-result` differed by their sound alone, around 125 Hz on the left, the original about 3.3 steps loud and the Dreamport silent. Every instruction of frames 2041 to 2043 already started at the original's cycle, so the game's own timing wasn't the cause. The kit ran the chip to the end of a 256-cycle step before taking a write inside it, and let a stopped channel fall to silence. With #2741 both recordings match in full.

In JavaScript the kit's sound still runs at the frame's start, so there where a press falls can show it. With the menu opened by A at frame 1730 and left alone, frames 2041 and 2048 to 2049 differ by sound alone. In the menu, B at 2017 gave frame 2034, at 2020 frames 2034 to 2037, at 2023 frame 2040, and at 2028 frames 2041 to 2045, and B at 2018, 2019, 2021, 2022 or 2025 gave none.

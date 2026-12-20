# A load can end a frame in the middle of a song start, after the player's song is stored and before its tempo.

About: Ice Mountain Zone act 2; sonic-ice-mountain-act-2; Angel Island Zone act 1; 0x08097F18

Proof: #1889; #2620; sonic-ice-mountain-act-2

As Ice Mountain's act 2 hands over to Angel Island, the game's work runs through the whole of frame 16582 of `sonic-ice-mountain-act-2`, and the frame ends on the instruction at 0x08097F66 in MPlayStart, starting Angel Island's song on the music player at 0x02002540. Its song is stored by then, and its instruments, clock and tempo only in frame 16583. The Dreamport ends its frame after the run a frame's end comes in, and the song start did all its settings in one run, so after that frame the work memory differed in 6 bytes of the player, and matched again one frame later. Each of the song start's settings now starts its own run in the kit's sound library, and the act's 16,962 frames all match.

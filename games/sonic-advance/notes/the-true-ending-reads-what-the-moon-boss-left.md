# The true ending's sprites hold what the Moon Zone's boss and the sound engine left on the stack.

About: The true ending; The Moon Zone; sonic-the-moon; 0x080670C4; 0x08050160

Proof: #2642; sonic-the-moon

`CreateTrueEnding` (0x080670C4) copies structs it fills only in part, so words of its sprites are whatever the console's stack held. The word at 0x030023AC, 0x030023B8 and 0x030023C4 is 6 in frames 11055 to 11085: the second foot's first distance to the ground, which `SuperEggRobo_CheckGround` (0x08050160) still has in r9 at its last call, for the torso, and `GetMetatileId` saves two calls further down. From frame 13487 to 15912 other words are the addresses of a sound channel's registers, which `CgbSound` keeps in its frame.

The build only knows a function's registers when its C comes out as the original's bytes. `SuperEggRobo_CheckGround` does so with three variables each used for two things that don't meet: the first foot's height and the second foot's clearance share one, the second foot's angle and its height another, and both feet's place across and the torso's height a third.

The save the ending opens with keeps the display's H-blank bit on the stack, so the time before it in frame 11041 has to be the console's to a few cycles. The wait for the end of V-blank takes up any difference before it, so only the runs after it count: the boss's last frame, the zone's background, the four divisions through the BIOS and the sound engine's `TrackStop`. A run that ends in a `bl` ends at its second halfword. Ending at the first left 18 of `CreateTrueEnding`'s runs short, and frames 11050 and 11051 differed.

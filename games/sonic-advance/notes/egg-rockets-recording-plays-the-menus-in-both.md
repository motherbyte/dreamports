# Egg Rocket Zone's recording plays the menus in both, 166 frames later than older notes say.

About: Egg Rocket Zone; egg-rocket; 0x08001314; 0x0803F9E8

Proof: #1892; #2661; egg-rocket

Until this step `egg-rocket` left the character select's 166 frames out of the Dreamport. It now plays them in both, with `unlocked=10&character=0&select=1&given=1710`, so a frame an older note names is 166 later, and the part runs from frame 2291 to 38548. In C it matched to frame 1701 before, and now 39,030 frames match.

Three things stopped it. The zone's own start, `0x0803D9C4`, runs in the fade before the part, so no part listed it and it had no twin. On frame 2291 four bytes of the stack at 0x03007DF4 differed: `CreateEntity_Spring_Normal_Up` has 0x480 in r4 at its call of `UpdateSpriteAnimation` when the spring is red, which the stack tool left out until #2661. And from frame 28196, where the stars' glow first shows, lines 100 to 133 differed with the console holding the same: the glow's H-blank callback (0x0803F9E8) acts on the line count `HBlankIntr` reads, and the Dreamport gave it the next line's, a line early. A read of it with the console's time going now gives the line the time is on.

What still differs is the console's time, after the part. After frame 39030, in the save as Cosmic Angel Zone starts, `gFlashNumRemainingBytes` at 0x03006420 was 0xC2 in the original and 0xC0 in the Dreamport, and `prove --computer --time 39030` names `StageBgUpdate_Zone6Act1` (0x0803EE50) as the first function the clock isn't told.

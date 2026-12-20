# The Moon Zone's recording plays the menus in both, 126 frames later than older notes say.

About: The Moon Zone; The true ending; sonic-the-moon; X Zone

Proof: #2634; sonic-the-moon

Until this step `sonic-the-moon` left the character select's 126 frames out of the Dreamport. It now plays them in both, with `select=1&given=1710` and the recording's `sets` on frame 1710, so a frame an older note names in it is 126 later: the Moon Zone is frames 9736 to 11039 and the true ending 11040 to 24448. In C it matched to frame 1701 before, and now 9,718 frames match, through all of X Zone.

Two things stopped the game on the way. X Zone's own start, `0x0803DF24`, runs in the fade before the part's first frame, so no part listed it and it had no twin. And eleven Moon Zone functions had their twin under one name while their callers named another, as `InitMoonZonePlayer` for `SuperSonicInit`: a name in `c/proof/addresses.json` whose address has a twin under another name in `c/src/` is one of these.

What still differs is the console's time. After frame 9720, the last of the save's 14 frames at X Zone's end, `gFlashNumRemainingBytes` at 0x03006420 was 0xAE in the original and 0xAD in the Dreamport, until `StageBgUpdate_Zone7` (0x0803F774) and `TaskDestructor_EggXPart` (0x0803A5D0) said the time of their runs. Two stack bytes, 0x03007DAC and 0x03007DF8, still differ there, and `prove --computer --time 9720` names `Task_EggXOutro` (0x08038524) as the first function the clock isn't told. In the Moon Zone the picture differs from frame 9759 with the console holding the same in both, as none of the zone's files says its time yet.

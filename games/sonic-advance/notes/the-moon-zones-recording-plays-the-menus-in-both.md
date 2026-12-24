# The Moon Zone's recording plays the menus in both, 126 frames later than older notes say.

About: The Moon Zone; The true ending; sonic-the-moon; X Zone

Proof: #2634; sonic-the-moon

Until this step `sonic-the-moon` left the character select's 126 frames out of the Dreamport. It now plays them in both, with `select=1&given=1710` and the recording's `sets` on frame 1710, so a frame an older note names in it is 126 later: the Moon Zone is frames 9736 to 11039 and the true ending 11040 to 24448. In C it matched to frame 1701 before, and now 9,718 frames match, through all of X Zone.

Two things stopped the game on the way. X Zone's own start, `0x0803DF24`, runs in the fade before the part's first frame, so no part listed it and it had no twin. And eleven Moon Zone functions had their twin under one name while their callers named another, as `InitMoonZonePlayer` for `SuperSonicInit`: a name in `c/proof/addresses.json` whose address has a twin under another name in `c/src/` is one of these.

Three things held the zone's frames back after that. `gFlashNumRemainingBytes` at 0x03006420 was one short after frame 9720, the last of the save's 14 frames at X Zone's end, until `StageBgUpdate_Zone7` (0x0803F774) and `TaskDestructor_EggXPart` (0x0803A5D0) said the time of their runs. Two stack bytes, 0x03007DAC and 0x03007DF8, differed there until `Task_EggXOutro` (0x08038524) said its own. And the zone's sprites differed until `SuperEggRoboInitParts` came out as the original's bytes and the stack had the registers handed to a call (#2734).

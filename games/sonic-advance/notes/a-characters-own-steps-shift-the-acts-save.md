# Tails' save at an act's end differs until the rail's end, his tails' angle and the results' last step say their time.

About: Playing as Tails; tails-neo-green-hill; 0x08023C58; 0x08046AC0; 0x08057854

Proof: #2643; tails-neo-green-hill

With his five movement functions the same bytes and timed, every picture and sound of `tails-neo-green-hill` matched, and the work memory differed in 4 frames, 9500, 9503, 9506 and 9508, by one byte of `gFlashNumRemainingBytes` at 0x03006420. Those frames are in the save after the act, which starts in frame 9497 and ends each frame where the console's time says, so anything untimed before it in that frame moves them all.

`prove` with `--time 9497` named three gaps that Sonic's recording of the act doesn't meet. `Task_GrindRailEnd` (0x08023C58) returns at once for Tails and Knuckles, 69 cycles. The tails' sprite (0x08046AC0) asks the BIOS for an angle whenever he moves. And the results' frame (0x08057854) goes to the next act another way for anyone but Sonic, 13 instructions and 53 cycles. With each saying its time, all 11,627 frames match. Knuckles and Amy take the results' same way, and Knuckles passes the rail as Tails does.

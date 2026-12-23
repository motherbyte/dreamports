# The normal ending follows a save, whose time and stack show in it.

About: The normal ending; X Zone; x-zone-credits-an-emerald-short

Proof: #2641; x-zone-credits-an-emerald-short

`x-zone-credits-an-emerald-short` left the character select's 126 frames out of the Dreamport until this step. It now plays the menus in both, with `select=1&given=1710` and its `sets` on frame 1710, so a frame an older note names in it is 126 later: the normal ending is frames 8867 to 19925.

Two functions on the way were in no part, so the game stopped at frame 7884 without them: `CreateEggXNormalClear` (0x0803A564), which X Zone's end calls when an emerald is missing, and its task `Task_EggXNormalClear` (0x080388EC).

The ending's setup, `CreateCongratulationsAnimation` (0x08065850), saves the game before it draws anything, and the save takes 14 frames. Until the setup said the time of all its runs, the first scene started late and the player's sprite was elsewhere on frames 8868 to 8875. Its objects are 4 bytes longer than their fields: the original's compiler rounds the 10-byte `SpriteTransform` up to 12, so it has a field for the rest, without which every later object in 0x03000000 sits 4 bytes early.

Stopping the sound around the save leaves the sound engine's own counters on the stack, at 0x03007DD8 to 0x03007DEC, and starting the ending's song leaves its place in the track list at 0x03007DF8 and 0x03007DFC. A local that a later call saves is only kept there when the C sets it with `=`, never with `++`.

Frames 4037 and 4038, in X Zone, still differ by their sound alone, two frames where the console's sound is quieter. `sonic-the-moon` has the same two.

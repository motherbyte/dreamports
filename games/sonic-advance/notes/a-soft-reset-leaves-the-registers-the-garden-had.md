# A soft reset leaves the registers as they were, so the logos after the garden store an address of the task loop's.

About: Tiny Chao Garden; tiny-chao-garden-exit; 0x080016AC; 0x08063E58

Proof: #3020; tiny-chao-garden-exit

Going back from the garden is a soft reset, and the BIOS leaves r4 to r11 as it finds them. `TasksExec` (0x080016AC) keeps the address of `gCurTask` in r8 while a task runs, the task that starts the garden never comes back, and neither the garden nor the game's start sets r8 before the sound engine saves it on the stack at frame 2716. `sub_8063E8C` (0x08063E58) then hands on a struct it fills only in part, on frame 2871, and the word it never sets is that address, 0x03001F90, at 0x030023A8.

The build knows what a register holds at a call only when the console's compiler and the Dreamport's read the same line for it. `TasksExec` had its loop written twice, once for each, so nothing was known at its calls, and the word was 0. Its two calls are one line each now, with only the times apart.

One word of the work memory, in the stack too, can be compared by itself, to find the first frame a word differs, by naming it alone in `proof/original.json`'s `workMemory` for one run of `prove`; put it back before the next.

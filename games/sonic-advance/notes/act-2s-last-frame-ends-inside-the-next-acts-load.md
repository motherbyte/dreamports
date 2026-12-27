# Neo Green Hill act 2's last frame ends inside the next act's load, so the whole stage load is timed.

About: Neo Green Hill Zone act 2; neo-green-hill-act-2; 0x0803CE20; 0x0803CF68; 0x08001780

Proof: #1883; #2383; neo-green-hill-act-2

After act 2's save, frame 12641 of `neo-green-hill-act-2` ends inside `StageInit_Zone2Act1` (0x0803DD44), in the walk of `IwramMalloc` (0x08001780) for the second `sub_800CF04` (0x0800CF04) task, before Secret Base's song starts. The C ran `CreateGameStage` (0x0803CE20) and all it calls with no TIME, about 27,000 cycles, so the song started a frame early and the music player's flags at 0x02000000 differed. With every run of the load timed, the task and memory allocators, the stage's UI, the player's sprites, the camera and the managers, and the four run-length calls (0x080997FC) timed as the emulator does them at once (#2383), all 13,022 frames matched on 7 December 2026, pictures, sound and work memory.

The save frames before it lined up through three things. A DMA the game starts in work it doesn't time waits in the clock's queue, and a later run of the same channel took that old copy, so `DrawBackground`'s (0x080019C0) copy of a whole background is timed. A run that ends at a `cmp` has to end at its branch, which the clock gives the next address. And `ReadFlash` is 0x08098FB5 in `c/proof/addresses/`, odd for Thumb, as the twins' calls need.

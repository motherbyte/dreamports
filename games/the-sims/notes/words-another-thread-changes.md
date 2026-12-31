# The words another thread may change are volatile, which shows in the bytes.

About: Switching on and the logos; 001EF888; 001EF930; 002C90D0; 002C9138

Proof: #3030

The lock at 0x001EF888 and 0x001EF930 of SLUS_205.73 counts what's left and who waits in words another thread changes. Its last three are `volatile`, so each use reads them again. Its semaphore isn't: the original loads it in the slot after the call, where the compiler never puts a `volatile` word. With the semaphore `volatile` too, both come out four bytes longer. The word at 0x003D0460, which says whether the heap has to be locked, is `volatile` as well: without it the compiler loads it in the slots after 0x002C9138's branches, which the original leaves empty.

At 0x002C9138 the size given back has a variable of its own for a piece of a page, and shares the piece's everywhere else. That leaves five words that differ, in which of two registers holds what. Some forty shapes of the C didn't change them, so `twin` proves it.

The four that call each other, 0x002C85A8, 0x002C8AD8, 0x002C9138 and 0x002C98F8, are proven only once all four are written, as is all that calls them.

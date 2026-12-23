# The C version's start needs `given` beside `unlocked`, the frame the original is given the level.

About: Secret Base Zone act 1; The character select

Proof: #1884; secret-base-act-1

A recording's `sets` give the original a level cleared, 0x03005168 for Sonic, at one frame. The C version's start gives itself the same from `unlocked=N`, but only once it's told which frame, with `given=F`, as its frame F starts (`start_unlocked` and `start_given` in `src/main.c`). With `unlocked=2&select=1` alone, `secret-base-act-1` differed from frame 1710 by that one byte, 2 in the original and 0 in the Dreamport. With `&given=1710` it matched to frame 2016, pictures, sound and work memory, where before it matched to 1709, and then it stopped at frame 2017, as the original goes on into 0x0803DD44, a function Neo Green Hill Zone act 2's task has and the C version hasn't.

Special stages 2 to 5 and 7 differed from frame 1710 by the same byte until their recordings had `given` (#2659, #2636, #2637, #2638, #2640), and special stage 6's gets it in its own task (#2639). A recording's start is the same file for both languages, and a change to a recording in a pull request is shown by a clip, which these frames can't give: they come before the code that's new, so the clip would show the way there, and the code after them isn't in C yet. The `given` goes in with the step that makes the act's own frames match.

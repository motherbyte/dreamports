# Forty older recordings play the menus in both, so the frames older notes name in them are later now.

About: X Zone; Cosmic Angel Zone; The course select; x-zone-the-moon-opens; sonic-cosmic-angel; amy-special-stage

Proof: #2978; x-zone-the-moon-opens

Until this step these recordings left the character select, a title card or the whole way to a level out of the Dreamport, with `onlyInOriginal`. They now play it in both, from power-on, with `select=1&given=F` or `put=F` and the recording's `sets` on that same frame F. A frame an older note names after the place that was left out is later by what was left out there.

From frame 1701, it's 126 for a recording as Sonic with every character's progress and for Tails, 146 for Knuckles, and 166 for Amy, `sonic-cosmic-angel`, `sonic-egg-rocket` and `angel-island-act-2-opening`. From frame 3751 it's 126 for the `course-select-` recordings and `casino-2-opening`, which has 245 more for its card from 4767. `character-select-to-course` has 240 from 1650. `secret-base-act-1-first-frames` and `secret-base-act-2-first` have 126 from 1701, and 113 from 1891 and 119 from 1955 for their cards. Those that opened at a level or a special stage have the whole way added: 4,230 for `neo-green-hill-act-2-itembox`, `-opening`, `-run` and `-slope`, 2,184, 2,204 and 2,224 for Tails', Knuckles' and Amy's special stages.

X Zone is now frames 2299 to 9735 of `x-zone-the-moon-opens`, and Cosmic Angel Zone 2277 to 17058 of `sonic-cosmic-angel`. The rule for the Moon Zone's row in the course select reads the level last played, 0x0300514C, and the one the game was started on, 0x03005124, which `current` and `started` give the C on that frame too.

# Status of every Dreamport

[Back to README](../README.md) · [Make a Dreamport](../README.md#make-a-dreamport) · [How progress is measured](STANDARD.md#how-progress-is-measured)

Each game shows two numbers. **Code ported** is how much of the original game's code has been written again, function by function, and it opens the game's README, which shows its progress map, every version, and its tracking link on any forge. **Gameplay proven** is how much of the game has been played next to the original, with every frame matching, and it opens the game's progress map, with every piece of its code and every part of the game, green once it's done.

Both numbers are of the game's version in C, the language every Dreamport is written in, and the games go from the most code ported to the least. Every game needs your own copy of the original. The proof tools write this table from each Dreamport's entry, so nobody types its numbers. It can be up to three hours behind the site.

<!-- The proof tools write this table from each Dreamport's entry: npm run dp -- readme. -->

| Game | Console | Code ported | Gameplay proven | Lead | Try it |
| :--- | :--- | :--- | :--- | :--- | :--- |
| [Sonic Advance](../games/sonic-advance/c/) | Game Boy Advance | [99.99%](../games/sonic-advance/README.md) | [75.01%, 40 of 40 parts](../docs/progress/sonic-advance-c.svg) | NahuelGenchi | [▶&nbsp;Play](https://dreamports.net/play/sonic-advance/) |
| [Ghosts'n Goblins](../games/ghosts-n-goblins/c/) | NES | [48.08%](../games/ghosts-n-goblins/README.md) | [42.86%, 6 of 14 parts](../docs/progress/ghosts-n-goblins-c.svg) | klaudito70 | [▶&nbsp;Play](https://dreamports.net/play/ghosts-n-goblins/) |
| [Sonic Battle](../games/sonic-battle/c/) | Game Boy Advance | [31.44%](../games/sonic-battle/README.md) | [9.12%, 7 of 20 parts](../docs/progress/sonic-battle-c.svg) | NahuelGenchi | [▶&nbsp;Play](https://dreamports.net/play/sonic-battle/) |
| [Sonic Advance 2](../games/sonic-advance-2/c/) | Game Boy Advance | [7.69%](../games/sonic-advance-2/README.md) | [0.54%, 1 of 44 parts](../docs/progress/sonic-advance-2-c.svg) | NahuelGenchi | [▶&nbsp;Play](https://dreamports.net/play/sonic-advance-2/) |
| [Sonic Advance 3](../games/sonic-advance-3/c/) | Game Boy Advance | [6.97%](../games/sonic-advance-3/README.md) | [0.62%, 2 of 67 parts](../docs/progress/sonic-advance-3-c.svg) | NahuelGenchi | [▶&nbsp;Play](https://dreamports.net/play/sonic-advance-3/) |
| [The Sims](../games/the-sims/c/) | PlayStation 2 | [3.49%](../games/the-sims/README.md) | [0%, 0 of 13 parts](../docs/progress/the-sims-c.svg) | SofiaGenchi | [▶&nbsp;Play](https://dreamports.net/play/the-sims/) |
| [Mega Man](../games/mega-man/c/) | NES | [2.32%](../games/mega-man/README.md) | [7.69%, 1 of 13 parts](../docs/progress/mega-man-c.svg) | NahuelGenchi | [▶&nbsp;Play](https://dreamports.net/play/mega-man/) |
| [Crash Bandicoot Purple: Ripto's Rampage](../games/crash-bandicoot-purple/c/) | Game Boy Advance | [0%](../games/crash-bandicoot-purple/README.md) | [0%, 0 of 24 parts](../docs/progress/crash-bandicoot-purple-c.svg) | NahuelGenchi | [▶&nbsp;Play](https://dreamports.net/play/crash-bandicoot-purple/) |

<!-- End of the table of Dreamports. -->

## Shared code

Some code is in many games of a console without any of them having written it: the console maker's libraries, sound drivers and the helpers its compiler adds. It's written once in the kit, and each Dreamport that has it takes it from there and proves it on its own copy ([Shared libraries](../tools/README.md#shared-libraries)). Each console's map shows its libraries as blocks and their functions as cells: green once proven by the same bytes, blue once proven by the same memory, amber while written and not proven yet, and grey while nobody has written it.

<!-- The proof tools draw these maps from the kit's shared libraries: npm run dp -- readme. -->

![Game Boy Advance: 99.85% of its known shared code proven, 13,518 of 13,538 bytes and 161 of 163 functions, in 5 libraries, taken by 3 games.](../docs/progress/shared.gba.svg)

![PlayStation: 0% of its known shared code proven, 0 of 107,560 bytes and 0 of 523 functions, in 10 libraries, taken by 0 games.](../docs/progress/shared.ps1.svg)

<!-- End of the maps of shared code. -->

## Kits

Every Dreamport is made on its console's kit, what all the games of one console share, such as drawing, sound and controls. A kit is made a task at a time, as a game is, and grows by what a game needs, so anyone can take a piece of one (run `npm run dp -- kit <console>` on any host; [A console's kit](TEAMS.md#a-consoles-kit)). How far each console's tools and kit have got is in [Other consoles](CONSOLES.md#how-far-each-console-has-got).

<!-- The proof tools write this table from kit/: npm run dp -- kit --write. -->

| Console | Its kit | Help with it |
| :--- | :--- | :--- |
| Game Boy Advance | [`kit/gba/`](../kit/gba/README.md) | [Open tasks](https://github.com/motherbyte/dreamports/issues?q=is%3Aissue%20state%3Aopen%20label%3Akit-gba) |
| NES | [`kit/nes/`](../kit/nes/c/README.md) | [Open tasks](https://github.com/motherbyte/dreamports/issues?q=is%3Aissue%20state%3Aopen%20label%3Akit-nes) |
| Super Nintendo | [`kit/snes/`](../kit/snes/c/README.md) | [Open tasks](https://github.com/motherbyte/dreamports/issues?q=is%3Aissue%20state%3Aopen%20label%3Akit-snes) |
| Game Boy | [`kit/gbc/`](../kit/gbc/c/README.md), the Game Boy Color's | [Open tasks](https://github.com/motherbyte/dreamports/issues?q=is%3Aissue%20state%3Aopen%20label%3Akit-gbc) |
| Game Boy Color | [`kit/gbc/`](../kit/gbc/c/README.md) | [Open tasks](https://github.com/motherbyte/dreamports/issues?q=is%3Aissue%20state%3Aopen%20label%3Akit-gbc) |
| Mega Drive | Not started yet | [Open tasks](https://github.com/motherbyte/dreamports/issues?q=is%3Aissue%20state%3Aopen%20label%3Akit-md) |
| Nintendo 64 | [`kit/n64/`](../kit/n64/c/README.md) | [Open tasks](https://github.com/motherbyte/dreamports/issues?q=is%3Aissue%20state%3Aopen%20label%3Akit-n64) |
| PlayStation | [`kit/ps1/`](../kit/ps1/c/README.md) | [Open tasks](https://github.com/motherbyte/dreamports/issues?q=is%3Aissue%20state%3Aopen%20label%3Akit-ps1) |
| PlayStation 2 | [`kit/ps2/`](../kit/ps2/c/README.md) | [Open tasks](https://github.com/motherbyte/dreamports/issues?q=is%3Aissue%20state%3Aopen%20label%3Akit-ps2) |
| Nintendo GameCube | [`kit/gamecube/`](../kit/gamecube/c/README.md) | [Open tasks](https://github.com/motherbyte/dreamports/issues?q=is%3Aissue%20state%3Aopen%20label%3Akit-gamecube) |
| Nintendo DS | [`kit/nds/`](../kit/nds/c/README.md) | [Open tasks](https://github.com/motherbyte/dreamports/issues?q=is%3Aissue%20state%3Aopen%20label%3Akit-nds) |
| PlayStation Portable | [`kit/psp/`](../kit/psp/c/README.md) | [Open tasks](https://github.com/motherbyte/dreamports/issues?q=is%3Aissue%20state%3Aopen%20label%3Akit-psp) |

<!-- End of the table of kits. -->

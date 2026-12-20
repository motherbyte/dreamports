# A whole new game

The `/dreamport` command's step 8.

Write a New Dreamport issue's text to a file in `.dreamports/tmp/`, and run `npm run dp -- forge issue --title "Dreamport: <game>" --body-file <file>` (which opens the issue on whichever writable tier is live: GitHub, Codeberg, or Radicle; on GitHub directly, `gh issue create --repo motherbyte/dreamports --title "Dreamport: <game>" --body-file <file>` does the same). The claims tool reads it by its headings, so write them exactly like this, with the game's own console and the sources you found, and a folder of lowercase letters, numbers and single dashes:

```markdown
### Game

Sonic Battle

### Game folder

sonic-battle

### Console

Game Boy Advance

### Where it starts

Sonic moving in the first arena.

### Ports and sources

_No response_

### Your copy

- [X] I have my own legal copy of the game, and nothing from it, such as its files, saves or pictures, goes in the repository.
```

Run `npm run dp -- claim <the issue's number> --for issue`, which checks immediately whether the game is theirs (no bot wait). If someone was faster, go back to step 7. If it's theirs, make the branch of step 9, then map all of the game before any code (`docs/STANDARD.md`, How progress is measured): write `games/<game>/proof/original.json` from what `npm run dp -- rom <their copy>` says about it, its `console`, the id `rom` gives, such as `gba`, its `name`, such as `Sonic Battle (USA)`, the `title` and `code` in its header, and its `sha1`. Run `rom` on it again, then `npm run dp -- codemap <game>`, with `--from <list>` when a decompilation or a disassembler lists the game's functions. Commit nothing yet. Run `npm run dp -- new <version> --commit --yes`, which writes the game's first files, commits them with its map, and sends that commit as a pull request of its own, which merges by itself so the game's README shows its map. Leave what it writes as it is, and carry on without waiting for that pull request: in C, its entry and license in `games/<game>/` and its only version in `games/<game>/c/`. Open the window for its card, as the end of step 9 says. Write `games/<game>/proof/parts.json`, every part of the game in the order a player meets them, then its other modes. On every console where the tools prove a function, which are the Game Boy Advance, the NES, the Super Nintendo, the Nintendo 64, the Game Boy, the Game Boy Color, the PlayStation, the PlayStation 2, the PlayStation Portable and the Nintendo DS, list only the parts, each by its `name`, as `games/the-sims/proof/parts.json` does, and run `npm run dp -- proofs <version> --start --parts`, and `tasks` opens nothing for a new game there until you have: the game is then made a function at a time, and its tasks are its parts, each with the functions the original runs in it, done when each has its proof and the part's recording matches the original (`tools/commands/parts/part-tasks.md`). It has no foundations, as what many parts build on is in the task of the first part that runs it. On any other console, write its `foundations` too, what many parts build on but no player would call a part, such as a fighting game's fighting, and for each part what it `needs` of those, as `games/sonic-battle/proof/parts.json` does. Commit what you wrote, and run `npm run dp -- tasks <version> --yes` right then, before any of the game's code: its code is made a task at a time, each claimed before it's written, so write no twin and name no compiler until step 7 has given you a task. Once you have your first task, check `npm run dp -- libraries <version> --find` and `npm run dp -- libraries --reuse <other-game>/c <version> --write` (for any same-console Dreamport with proven twins under a compatible license, crediting the source in `entry.md`) so shared library and engine code prove in one batch before porting new functions.

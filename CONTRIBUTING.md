# Contributing

Thanks for helping Dreamports! Keep the work small, traceable, and honest about its current limitations. Agents must also follow [AGENTS.md](AGENTS.md).

## Not a developer? You can still help

You don't need to write code to make Dreamports better. With a free GitHub, Codeberg, or Radicle account you can:

- **Report a problem** on the site: a broken link, a page that looks wrong on your phone, a typo.
- **Report something a game got wrong.** While you play, open the game's settings and choose **Report a problem**. Pick what went wrong and press Send. It sends the buttons you pressed, and nothing else: no save, no copy of the game, nothing about you. You need no account.
- **Share an idea** for something the site could do.
- **Help make a Dreamport.** Each game's tasks carry its plain game label (listed by `npm run dp -- find <game>`). Comment `/claim` on a free one to take it immediately, so nobody else does the same work, as [Claims and teams](docs/TEAMS.md) explains.
- **Try work in progress.** Each game's page in the [Make tab](https://dreamports.net/make/) lists its latest steps, and each step's pull request links a preview of it. Nobody has reviewed them, so play only previews from people you trust, as [Previews](docs/PREVIEWS.md) explains.

Open a new issue and describe it in your own words. If you aren't sure which work type or milestone to pick, leave the defaults; the owner will sort it.

Please never attach ROMs, game files, or anything extracted from a game, and never post private details such as your email address.

## Make a Dreamport

Anyone can make a Dreamport, or help with one, without writing code: a coding agent does the work, guided by one command, `/dreamport <game>`, as the [README](README.md#make-a-dreamport) shows step by step. It starts from one sentence pasted into the agent, `Set up https://dreamports.net/code and help me make <game> Dreamport.`, which gets the folder ready and starts the command. It takes one task from start to finish by itself, with the repository's own tools, which you can also run yourself:

| Step | What it runs |
| :--- | :--- |
| Getting ready | `git clone` and `npm ci` the first time, `npm run dp -- find --take`, which names the task to take, `rom`, which checks your copy, and fork or remote setup on the live host (GitHub, Codeberg, or Radicle) |
| Taking a task | `npm run dp -- claim <id>`, which posts `/claim` and resolves ownership immediately from comments with no bot wait ([Claims and teams](docs/TEAMS.md)). For a new game, a New Dreamport issue, then `codemap`, `new`, and `tasks`, which opens a task for each of its foundations and parts |
| Making it | Recordings written by hand, or found by `route` for a part with somewhere to get to, such as a whole act, `portmap`, and `prove`, which compares every frame with the original, picture and sound, and makes the clip, until every frame of the part matches |
| Sending it | A note on what the step found, `npm run check`, `npm run build`, `share`, for a preview (on GitHub Pages, Codeberg Pages, or a local Radicle preview commit) and the clip for the pull request ([Previews](docs/PREVIEWS.md)), then `team send` or `npm run dp -- forge submit` to send a pull request or patch |

Typing the command or pasting the sentence is your yes to everything public it does in your name, and the agent says so before it starts. It asks only which game, if you didn't say, where your copy is, for you to sign in to the active host, and for your yes before installing a program. When the game is on a console with no kit yet, or its kit can't do something the game needs, it makes that first, as kit tasks anyone can take too ([A console's kit](docs/TEAMS.md#a-consoles-kit)), and never sends you to another game. When a difference stays that it can't explain, it opens a draft pull request that says so. It never says something matches unless `prove` found every frame the same. What it sends is yours alone: no commit or pull request credits the agent, and the Check fails one that does. It follows the part of [AGENTS.md](AGENTS.md) on working on a Dreamport, and [the standard](docs/STANDARD.md).

**How the command is made.** It's written once, in [`tools/commands/`](tools/commands/), and `npm run dp -- commands` writes it in the form each agent reads: `.claude/skills/` for Claude Code, `.agents/skills/` for Codex, which Cursor, Gemini CLI, Antigravity CLI and DeepSeek Harness read too, `.gemini/commands/` for Gemini CLI's own commands, and `.opencode/commands/` for OpenCode's own commands. To change it, change its file in `tools/commands/` and run the tool again. `npm run check` fails when a copy differs from its file. Every copy is set to run only when it's typed, in each agent's own way, and it starts by telling the agent to stop if the person didn't type it, for the agents that could load it by themselves.

**A Dreamport's pull request** shows the Dreamports team what it needs to judge it at a glance: the clips, the two numbers before and after, the preview, and every source used, with its license. The [pull request template](.github/pull_request_template.md) has a part for it.

## Run the site on your computer

You need [Node.js](https://nodejs.org/) 22.23.4 or newer. In a terminal, inside this folder:

```sh
npm ci
npm run dev
```

Then open <http://localhost:4321> in your browser. The page updates as you save files.

**Install scripts.** Since npm 12, `npm ci` runs a package's install scripts only when `package.json` allows them, under `allowScripts`. Two packages have one: esbuild, which builds the site's and the Worker's code, and workerd, which runs the Worker on your computer. Both scripts only put in place a program npm has already installed for your system, as a separate package, and check its version; esbuild and workerd find that program by themselves without them. So `allowScripts` turns both down on purpose, which keeps `npm ci` quiet, and `npm run dev`, `npm run build`, `npm run worker` and `npx wrangler deploy` work without them (#138). If a new package asks for one, `npm install-scripts ls` lists it, and it's allowed only once it's clear what it does and why it's needed.

| Command | What it does |
| :--- | :--- |
| `npm run dev` | Runs the site on your computer while you work on it |
| `npm run check` | Looks for mistakes in the pages, the game files and the Dreamports' entries, and tests the moderation bot's rules |
| `npm run build` | Makes the finished site in the `dist/` folder |
| `npm run test:game` | Tries what every new game starts with in a real browser, with a made-up game: its start screen, frames, keyboard, controller, settings, touch screen and way back to the launcher. Every pull request runs this, `npm run check`, `npm run build` and the two below |
| `npm run test:consoles` | Tries everything the proof tools do on a console that was never made, with a small emulator of it written here |
| `npm run test:real-console` | Tries them on a real NES emulator, built from its makers' source at a fixed commit, with a small program of the project's own, so no game copy is needed |
| `npm run test:real-gb` | Proves the Game Boy's and the Game Boy Color's kit in C against their real emulator, built from its makers' source at a fixed commit, with a small program of the project's own as a game of each: every frame, and then every pixel and every sample of its sound, so no game copy is needed |
| `npm run test:match` | Tries `match` with the Game Boy Advance's own compiler, built from its keepers' source at a fixed commit, and a small program of the project's own, so no game copy is needed |
| `npm run test:same-memory` | Builds a small program of the project's own as a Game Boy Advance cartridge and as a Dreamport from the same C, and has `prove` find every frame and the whole work memory the same, and five wrong lines, so no game copy is needed |
| `npm run test:gba-same` | Writes what the Game Boy Advance's compiler, built on your computer, made of every C file of the project's own programs, the kit's libraries and the games, with `-- --write <file>`, and compares such files with `-- --compare <file>...`, which the Game Boy Advance's workflow does with Linux's, a Mac's and Windows'. That workflow also runs `test:match`, `test:twin`, `test:rebuild`, `test:libraries` and `test:same-memory` on GitHub's Mac and Windows. Not part of Check |
| `npm run test:function-tasks` | Makes a small program of the project's own a game made a function at a time, for as long as it takes, and has `match` and `twin` keep each proof, a changed twin lose its own, and `tasks` and `find` go by them against a stand-in for GitHub, so no game copy is needed and nothing is opened anywhere |
| `npm run test:gamecube-parts` | Makes a made-up GameCube program, on a disc of its own, a game whose tasks are its parts, each made a function at a time, for as long as it takes: `prove` plays it in Dolphin, built with the tools' change to it, which says which functions ran in each frame, and writes what each part runs, `tasks` and `find` hand the parts out against a stand-in for GitHub, `twin` proves each function, and `ready --task` passes only once a part's functions are proven and its frames are the original's. It first shows that the emulator plays the same with that change telling of every instruction and without. Its steps are `tools/test/parts-flow.mjs`. Not part of Check: the GameCube's workflow runs it on Linux, a Mac and Windows |
| `npm run test:function-homes` | Makes up a game of 1,720 functions made a function at a time, for as long as it takes, and has `tasks` open its 401 tasks twenty at a time with plain game labels and deterministic `/claim` comments against a plain REST stand-in for GitHub with zero sub-issues and zero bots, so no compiler or game copy is needed and nothing is opened anywhere |
| `npm run test:libraries` | Puts a small library of the project's own in the kit and in two made-up games, at addresses of each one's own, for as long as it takes, and has the port map, the build, `match` and `twin` take it from each game's `libraries.json`, a change to it make both games' proofs stale, and `libraries --check` refuse what breaks its rules, so no game copy is needed |
| `npm run test:nes-libraries` | Puts a small NES routine of the project's own in the kit and in two made-up programs, at another place and work memory in each, for as long as it takes, proves it in the first, keeps its short hash, and has `libraries --find` find it in the second by that hash, with where that one keeps its values, and `twin` prove it there, so no game copy is needed |
| `npm run test:real-nds` | Tries a small Nintendo DS program of the project's own on melonDS, built from its makers' source, twice, on Linux, a Mac or Windows. Not part of Check, as the emulator takes minutes to build: its own workflow runs it. |
| `npm run test:nds-twin` | Tries the Nintendo DS's function check with a made-up cartridge of the project's own and its twins in C, the original in melonDS's own processors, built from its makers' source, on Linux, a Mac or Windows. Its own workflow runs it. |
| `npm run test:nds-flow` | Takes a made-up Nintendo DS game of the project's own through the new way of making a game, a part at a time, from `proofs --start --parts` to a part done, with a stand-in for GitHub. It runs `ready` three times, the site's check and build each time, so it takes a while. Its own workflow runs it. |
| `npm run test:real-ps2` | Tries a small PlayStation 2 program of the project's own on Play!, built from its makers' source, twice, on Linux or a Mac. Not part of Check, as the emulator takes minutes to build: the Mac workflow runs it and those below on GitHub's Mac with Apple's chip, for pull requests that touch the PlayStation 2's files and every week |
| `npm run test:ps2-3d` | Tries how a 3D game is proven, by its draw list, on a small 3D PlayStation 2 program of the project's own, on Linux or a Mac |
| `npm run test:ps2-kit` | Proves two small PlayStation 2 programs' Dreamports in C on the console's kit, one by its draw list and one by its pictures, on Linux or a Mac |
| `npm run test:ps2-gs` | Proves small PlayStation 2 programs' Dreamports in C on the kit's GS, what it keeps in its memory and draws, by draw list and by pictures against Play!, on Linux or a Mac, and on Linux by every bit of every pixel against PCSX2's software renderer too, which it builds once |
| `npm run test:ps2-ee-vu` | Proves a PlayStation 2 program of the project's own against its Dreamport on the kit's EE, vector units, VIFs, DMA controller and GIF, by its draw list and both vector units' memories every frame, on Linux or a Mac |
| `npm run test:ps2-flow` | Goes through what `/dreamport` does with a new PlayStation 2 game, `rom`, `codemap`, `new`, `capture` and `prove`, on a small program of the project's own, against a stand-in for GitHub, so nothing is sent anywhere. With `-- --safari`, on a Mac, it plays the game's page in Safari and in Chrome and finds every picture and draw list the same |
| `npm run test:ps2-same` | Writes what a proof compares of the small PlayStation 2 programs, each frame's draw list, sound and memory, with `-- --write <file>`, and compares two such files with `-- --compare <file> <file>`, which the Mac workflow does with Linux's and a Mac's |
| `npm run test:big-copy` | Plays a made-up PlayStation 2 disc of 5 GB on a Dreamport's page in Chrome, Firefox and WebKit, read a few sectors at a time, and checks every frame and the browsers' memory, on Linux. Not part of Check |
| `npm run preview` | Opens that finished site, to check it before it goes online |
| `npm run worker` | Makes the finished site and opens it with its profiles, at <http://localhost:8787>, with a database on your computer. Profiles only work here, not with `npm run dev` |
| `npm run dp -- <tool>` | The proof tools, which play the same button presses in the original game and in a Dreamport and compare every frame, picture and sound, `portmap`, which lists the original's functions your code names, `share`, which puts a preview of your work online for anyone to try, `readme`, which writes the table of Dreamports in `docs/STATUS.md` from their entries, and `commands`, which writes the `/dreamport` commands for each coding agent. [`tools/README.md`](tools/README.md) explains them |

## Add a game

Each game page comes from **one Markdown file**. Nothing else needs editing: the menu finds the new file by itself. Dreamports appear in the **dreamports** row. Every Dreamport being made also has a place in the **make** row.

**A Dreamport** keeps every rule in the [Dreamport standard](docs/STANDARD.md), whoever makes it. Its code goes in a folder of its own in [`games/`](games/README.md), and plays at `/play/<game>/`. Its page comes from its **entry**, `entry.md` in the same folder, which says everything about it, from the copy it needs to its lead and its sources, and shows the two numbers the proof tools measured, code ported and gameplay proven. [The entry](games/README.md#the-entry) explains its fields. Its page appears at `/dreamports/<game>-dreamport/`. Before starting one, `npm run dp -- find <game>`, or `/dreamport <game>` in your coding agent, says whether someone already makes it, and a [New Dreamport](docs/TEAMS.md#start-a-dreamport) issue claims it for you, as its lead.

The top of the file, between the two `---` lines, holds the details. Write them as normal sentences and labels: a capital at the start, and names with their own capitals. An entry also has details of its own, which [the entry](games/README.md#the-entry) lists.

| Field | What to write |
| :--- | :--- |
| `title` | The game's name on the site, such as `Sonic Advance Dreamport` |
| `platform` | The short line under the game's name in the menu, such as `Game Boy Advance` |
| `year` | Optional: the year the original game came out |
| `added` | The day it was added, written as `2026-10-27` |
| `summary` | One sentence about the game, shown when its page is shared or found with a search engine |
| `ownCopy` → `confirm` | The words visitors tick, under the game's picture and above its buttons, such as `I own Sonic Advance`. Keep them short |
| `ownCopy` → `links` | The play or download links. Each has a `label`, an `href` starting with `https://`, and an `icon`: `play` or `download`. The first is the main button, usually labelled `Play` |
| `extras` | Optional: what the game adds, one square each on its page. Each has a `name`, an `icon` (one of the names in `src/lib/icons.ts`), a short `text`, `needs` when it needs another game, and a `screen` with its own `clip` and `still`. While an extra is picked, the game's picture plays its recording, or the game's own without one |
| `facts` | The rows under *The game*. Each has a `label` and either a `value` or an `href`, which makes it a link of its own, named by its `label`, under the rows |
| `screen` | Optional, and only a real capture of the game being played, from `npm run dp -- capture`: `clip` (the recording, named without its ending), `still` (its first frame) and, for pixel-art games, `pixelated: true`, which keeps the pixels sharp. See below |
| `share` | Optional: the picture shown when the game's page is shared, such as `/media/my-port-share.png`. See below |
| `glow` | Optional: the colour of the light the game casts on the menu while it's selected, in quotes, such as `'#8fd1ff'` |

Below the second `---` is the page itself, in Markdown. `## ` lines become headings and the "on this page" list, `- ` lines become bullet points, and `1. ` lines become numbered steps.

**A game's recording** is a few seconds of the game being played, looping smoothly. `npm run dp -- capture <game>` makes all of it: you play the original on your computer and choose among the best moments, and when nobody does, the tool takes the one that ranks first ([The proof tools](tools/README.md#a-games-capture)). It's saved in [`public/media/`](public/media/) as two silent MP4 videos at 60 frames a second:

- `my-port.h264.mp4`, in H.264, which every browser plays;
- `my-port.av1.mp4`, in AV1, which is smaller. The site plays it only where the device decodes AV1 smoothly in hardware.

Its first frame goes next to them as a still WebP picture. The menu shows the still until someone selects the game, and keeps showing it when motion is set to calm. Keep the recording short and small, because visitors download it when they select the game: the ones here are 2 to 7 seconds and 0.2 to 1.4 MB each. Scale pixel-art games up by a whole step, such as twice, before encoding, so the pixels stay sharp.

The recordings not made by `capture` were encoded with these settings, which keep pixel art sharp and the files small:

- **H.264:** `libx264`, CRF 24, the `veryslow` preset, `animation` tuning, the `high` profile, and one keyframe every 600 frames.
- **AV1:** SVT-AV1, CRF 44, preset 3, with its screen-content tools on (`scm=1:enable-overlays=1:tune=0`), and one keyframe every 600 frames.
- **Both:** `yuv420p` colour and the file's index at its start (`faststart`), so a video can start before it has all arrived.

In the entry, the recording is named without its ending:

```yaml
screen:
  clip: /media/my-port
  still: /media/my-port-still.webp
share: /media/my-port-share.png
glow: '#8fd1ff'
```

**A game's share picture** is what chat apps and social sites show when someone shares the game's page. It is 1200×630 pixels: the recording's still on the site's navy background (`#050a24`), saved in `public/media/`. Scale pixel-art stills by whole steps, such as three times, so the pixels stay sharp, and save them as PNG. Without a share picture, the page shares the site's own picture.

Recordings are only real play, by the people who make the project: never drawn or generated pictures, box art, logos or pictures from publishers. A game without a recording gets a plain dreamports card.

**Every play or download link goes in `ownCopy` → `links`,** never in the text below, so visitors always confirm they own the game first.

Then run `npm run check` and `npm run build`. If a detail is missing or misspelled, they stop and name it. Finally, look at the menu and the new page in a browser at a phone width and a computer width, in light and dark mode.

## One work item, one delivery trail

1. **Start with an issue.** Reuse the issue that already owns the work, or open the work-item form. Record the goal, scope, completion criteria, dependencies, and milestone before editing files. Bugs, enhancements, documentation, research and repository operations are work items too.
2. **Create a new branch for the issue.** Every work item is developed on its own new branch, created from the latest `main`:

   ```sh
   git fetch origin
   git switch -c feat/3-first-version origin/main
   ```

   Name it `<type>/<issue>-<slug>`. Types are `feat`, `fix`, `enh`, `docs`, `research` and `ops`. One branch holds one issue: never reuse a merged or existing branch for new work, and never mix two features on one branch. Use focused commits such as `feat: add the Dreamports catalog page (#3)`. Do not commit directly to `main`. Delete the branch after its PR merges.
3. **Open a linked PR.** A pull request gets no preview of its own, so share one with `npm run dp -- share` ([Previews](docs/PREVIEWS.md)) and put its link in the PR. Include a standalone `Closes #N` line for each completed, same-repository issue. Include the same `Milestone:` line (or `milestone:<slug>` label) as its primary issue. Split cross-milestone changes into separate PRs. Use `Refs #N` for unfinished parent or related work; it does not replace a closing reference to the scoped issue, though a PR that closes nothing, such as a draft, takes its milestone label from the issue it names.
4. **Record the outcome.** Describe exactly what changed, which checks ran, and what was not run. Close the issue only when its stated scope is complete.

For non-file operations (repository settings, hosting, domains), put sanitized commands and results in the issue. When an operation produces no code change, deliver its lasting decision through a small documentation PR instead of an empty PR.

## What belongs where

**Issues** own scope, decisions, blockers, dependencies, and outcomes. **Milestones** group outcomes. **PRs** own the proposed diff and delivery record. **Documentation** owns reusable knowledge, not duplicate task status.

Every meaningful action must stay discoverable through that chain. Routine reads do not need separate issues. Split genuinely new scope into a linked issue instead of expanding a task indefinitely.

## Checks

A successful site build shows that the site builds, nothing more. Browser checks open the built site: name the browser and version, the pages, the widths (phone and desktop), light and dark mode, and what you saw. Report each separately in the PR's delivery record.

**What a pull request starts.** A pull request starts only the checks its changes can reach. One file, [`.github/checks/checks.mjs`](.github/checks/checks.mjs), decides: it lists the parts of *Check* and the commands in each, and works out each command's files from what its test's script imports and the proof tools it starts. The light part, `npm run check`, runs on every pull request, with the check that nothing credits a coding agent. A change to the docs alone starts nothing else. A change to the site's own files starts the site's build as well. A change inside a game's folder starts the build and the tests of that game's console, read from the `platform` of its entry, and no other console's. A change to a console's kit or tools starts that console's tests, and a change to `kit/c/`, which every console's kit in C is built on, starts every test that builds a game in C. A file the map doesn't know starts everything. So where these docs say a test runs on every pull request, read every pull request that changes a file it can reach.

The last job, *Check*, is the one `main` requires, and it passes when every part that started has. `node .github/checks/checks.mjs --say <file>...` prints what a change to those files would start.

The consoles' own workflows, which run a console's tests again on Mac and Windows, take their paths from the same file: `node .github/checks/checks.mjs --write` writes them, and `npm run check` fails when a workflow's paths aren't what it would write, as after a test starts importing a new file. They start on the console's own kit, tools and tests, on what each system builds for itself, such as `kit/c/` and the emulators' host, and on the shared code their tests name themselves, and never on a game's folder. Each still runs in full once a week. A new test command goes in `PARTS` in that file, with the consoles it is of.

## Private data and game files

Dreamports never hosts ROMs, game files or assets extracted from games, and links only to projects that ask players to bring their own legal copy. Keep ROMs, saves, extracted assets, private email addresses, account IDs and credentials out of commits, issues, and PRs. The ignore rules are an accidental-staging guard, not permission to collect that data. If a secret is exposed, stop sharing it and revoke it. The Dreamports bot deletes or hides posts that break these rules, as [Moderation](docs/MODERATION.md) explains.

Pictures of games on the site are only real play: recordings by the people who make the project, or [a game's capture](docs/STANDARD.md#a-games-capture), which `npm run dp -- capture` makes and the Dreamports team looks at before it appears. Clips that show the original game next to a Dreamport, which `npm run dp -- prove` makes to show a match, may appear in pull requests, and nowhere else, never on the site, in a game's files or in a commit ([Clips](docs/STANDARD.md#clips)). Never present an invented or reconstructed image as a capture.

## License

The project's own files are licensed under the MIT License ([LICENSE](LICENSE)), and contributions are accepted under the same license. Dreamports and the kits they share, in [`games/`](games/README.md) and [`kit/`](games/README.md#the-kits-games-start-from), use GPL-3.0-or-later instead, each with its license file in its own folder, as the [Dreamport standard](docs/STANDARD.md#licenses) explains.

Game names and trademarks belong to their owners. Dreamports is an unofficial fan project, not affiliated with or endorsed by Sega, Nintendo, or any other publisher. A rights holder's notice is handled as [Notices from rights holders](docs/RIGHTS.md) says. Anything bundled from elsewhere, such as fonts or icons, needs a license compatible with MIT, its notices kept next to the files, and a line in the README credits.

## Documentation standard

Write clear English that someone who has never used GitHub can follow. Prefer specific paths and actionable instructions. Distinguish **implemented**, **planned**, **blocked**, and **unknown**. Do not invent commands, measurements, or compatibility. Update documentation in the same PR as the change it describes. Keep `README.md` approachable.

## Tracking automation is not branch protection

The metadata workflow maintains work-type and portable `milestone:<slug>` labels and flags PRs that need tracking. It does not run checks or require GitHub-only Milestone objects. A separate branch ruleset requires a pull request for every change to `main`, and another requires its *Check* and *Clips* checks to pass before it merges. See [docs/TRACKING.md](docs/TRACKING.md).

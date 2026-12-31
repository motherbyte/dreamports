# Claims and teams

[Back to README](../README.md) · [Contribution workflow](../CONTRIBUTING.md) · [Previews](PREVIEWS.md) · [Mirrors and backup](MIRRORS.md)

Every Dreamport has one lead, and each of its tasks one person at a time, so nobody does the same work twice. Claims are plain issues and comments on the active host (GitHub, Codeberg, or Radicle), resolved immediately and deterministically from `/claim` and `/release` comments with no bot needed. Each game has a **New Dreamport** issue for lead ownership and discussion, while every task of the game carries its plain game folder label and `### Game folder` heading. When several people work on one game, the lead's **team build** gathers their finished pieces, and its preview, the **team preview**, shows everyone's work together before the Dreamports team reviews it. With a coding agent, [`/dreamport <game>`](../README.md#make-a-dreamport) takes a free task or a whole new game for you, makes it, and sends it on.

## Where a game stands

```sh
npm run dp -- find sonic battle
```

`find` takes a game's folder or a few words of its name. It shows the game's lead, its game's issue, its two numbers, code ported and gameplay proven, its Make page, its team build and team preview, and the game's tasks (discovered portably by game label and `### Game folder`): who has claimed which, the ones free to start, what the waiting ones need, and how many are done. If nobody makes a Dreamport of the game yet, it says so. With no game, it lists every Dreamport and every game claimed so far. It lists the first three free and waiting pieces of each kind, and `--all` lists every one. `npm run dp -- find <game> --take` says only which task is yours to take next, with the command that claims it, as `/dreamport` asks it. A claim tells people apart, not sessions, so `--take` also keeps a note on your computer of the task it gave each session: a second one you start at the same time is given the next task, and one started in the same folder is told the folder is in use. The note outlives a restart of your computer: for an hour after a tool last ran in its folder the task stays with that folder, and the session carries on there with whatever tool it runs next. `--take` also looks at git itself, so a task whose branch is checked out in another folder of your computer is never given to a second session, note or no note: it says the folder, the branch and its pull request, a draft too, and gives the next task. A branch of yours with commits not pushed yet is named, with how many. And `prove`, `ready` and `update` run one session at a time on a version in a folder: a second session is told to wait.

## Start a Dreamport

Open a New Dreamport issue (via `npm run dp -- forge issue` or the New Dreamport form on the active host). It names the game, its folder in `games/`, such as `sonic-battle`, its console, and where it starts, usually where a player starts. Opening the first open New Dreamport issue for that game claims the whole game: you're its lead, and `npm run dp -- claim <id> --for issue` checks ownership immediately with no bot wait. If the game already has a Dreamport or an earlier open New Dreamport issue claimed it, that earlier claim wins.

The lead maps the whole game first, with its [code map](../tools/README.md#the-code-map-and-the-two-numbers), so its progress map shows all of it from the start. Then `npm run dp -- new <game>/c` writes its first files, as a new game starts in C ([Versions in other languages](../games/README.md#versions-in-other-languages)), with the kit's controller, touch screen, settings and start screen wired in, and its [entry](../games/README.md#the-entry), which names its game's issue as `issue: <number>` (or Radicle issue ID). With `--commit --yes` it sends them as a pull request of their own, which merges by itself so `games/<game>/README.md` shows its progress map. Then the lead lists the game's parts in `proof/parts.json`, `npm run dp -- tasks <game>/c --yes` opens a task for each, and the lead builds the first playable piece. `/dreamport` does all of this, with the window for the [capture](STANDARD.md#a-games-capture) open beside it as soon as the first files are written, and sends the capture as the game's card, apart from the first task's pull request, which takes a normal review.

### A game's first files and its card

A new game's first two pull requests come in with no review of their code, each by itself, from the game's lead. The Dreamports bot, in `.github/workflows/first-entry.yml`, reads them through GitHub's API and runs nothing from them.

**Its first files** are only what `new` wrote, on any console the kits know. The bot writes the page, the code, the license, the entry, the port map, the progress map and the new row in `docs/STATUS.md` again from `proof/original.json` and the claim, and compares them byte by byte. Only `original.json` and the code map are the lead's, so those must have the exact shapes the tools write, with no words of anyone's beyond the game's name. They hold no picture, so nothing in them needs a person: the bot merges that very commit by itself once the pull request's checks and the moderation bot have passed. Someone sending their first pull request here waits for the team to let its checks run, as GitHub asks for that once. The game has no place in the launcher yet.

**Its card** is only what `capture` wrote, for a game on `main` that has none: the capture's four files, which can hold only pictures, and the entry naming them. It gives the game its place in the [Make row](MAKE.md). What the bot can't check is that the capture really is the game, as GitHub has no copy to compare it with. So it asks, in a comment with the capture and a box. Ticking the box takes someone who runs this repository, and merges that very commit once the moderation bot has read the pull request. A new push clears the box.

When anything is other than the tools wrote, the bot says why in a fixed sentence, and the pull request takes a normal review. First files made of exactly the one commit `new --commit` makes, in the tools' own words, keep it when they merge, as nothing else can come along with it, and the first task's branch, which starts from that commit, stays clean. Anything else is squashed, which leaves that branch to be brought up to date by hand. A card whose game's first files aren't on `main` yet goes in with the task's pull request. Later steps, which have code, always take a review: a game's code runs on the same address as players' sessions, and GitHub can't play the game to prove it matches.

## Tasks

A task is one piece of a game: a character, a level, a mode, an achievement, an extra, a foundation, or a difference from the original. Anyone can open one with the Task form or `npm run dp -- tasks`, tagged with the game's plain folder label and `### Game folder` heading so `find`, `tasks`, and the Make pages all discover it identically across GitHub, Codeberg, and Radicle with no GitHub Sub-issues required.

`npm run dp -- tasks <game>` opens a task for each of a game's foundations and parts that has none yet, in each of the game's versions, C's first as it's the default language, so no part has a task in one language and not the other. In each, its foundations come first and then its parts in the order `proof/parts.json` lists them. It attaches the game's plain label directly with no bot wait, and a local lock prevents a second run for the same game from opening duplicates on one computer. When two people on two computers open a game's tasks at the same moment, whoever comes second stops and closes the one they opened twice. Until it's closed, both issues count as one task, held by whoever claimed either first ([#3069](https://github.com/motherbyte/dreamports/issues/3069)). To take a free task, run `npm run dp -- claim <id>` (or comment `/claim` on its issue). The first valid `/claim` comment wins deterministically (`src/lib/claims-state.mjs`), and `/release` gives a task back. On a New Dreamport issue, the same two commands take and give back the lead.

A game made a function at a time has its code map's functions for tasks, not its parts: `npm run dp -- tasks <version>` opens a task for each group of functions that sit together and have something to prove, twenty that nobody has taken at once, in the code map's order, each listing every function with its twin and its proof, and such a task is free as soon as it's open and nobody's, as it waits on no part ([the tools](../tools/README.md#a-functions-proof-and-a-game-made-a-function-at-a-time)). A game is made that way from the day its version's `proof/proofs.json` is started, which its lead decides for a game that has tasks already, and `/dreamport` does for a whole new game on a console whose functions the tools prove.

### Where a big game's tasks go

A game made a function at a time can have hundreds of tasks. `npm run dp -- tasks <version>` keeps twenty open that nobody has taken (`FREE_AT_ONCE = 20`), in code-map order, and opens the next as those are taken. Every task is a plain issue carrying the game's folder label and `### Game folder` heading, with no GitHub Sub-issues and no 100-sub-issue cap or stretch-holder issues needed on GitHub, Codeberg, or Radicle. An open task keeps the functions its issue lists until it's closed, whatever changes meanwhile, such as `codemap --fill` finding more functions, a tool learning to check more, or a part getting its recording: only what no open task lists is cut into new ones ([#3070](https://github.com/motherbyte/dreamports/issues/3070)). A part's task keeps what its recording runs in the same way once somebody has it. `tasks --update --yes` writes again how those functions stand, and never empties the list of a task somebody else has.

A big game whose parts are its tasks, as The Sims is, has each part's functions in tasks of 10 to 20 that name the part, so many people can work on one part at once. The part's own task is for its recording and its frames, and nobody is handed it while its functions are being proven ([the tools](../tools/README.md#a-functions-proof-and-a-game-made-a-function-at-a-time)). Where the game keeps which functions call which, only tasks that can be finished with what's proven now are opened and handed out, and the next open as those are done ([the tools](../tools/README.md#which-functions-call-which)).

`find`, `find --take`, `tasks`, and the Make pages all discover a game's tasks the exact same way: flat by game label and `### Game folder`, ignoring any legacy holder issues (`portablePiecesOf` in `tools/lib/claims.mjs`).

Once every part of a version is played through, its tasks come from what's still untouched of the original ([Done](STANDARD.md#done)), and the same command opens them: one for what's left of each part, the functions its recording ran with instructions or branch ways never played; one for the code most parts share, by where it is in the original; and one for each stretch of code that never ran. Each lists its functions, with the branches gone one way only, and says how to reach them. They're taken and handed out as any task is, after the parts, and one too big for a single pull request closes with what's left opened again by the same command.

### What a task needs

A game's tasks aren't one long line. Some can't be finished before another is, and most can, so a game's `proof/parts.json` says which:

```json
{
  "foundations": [
    { "name": "The fighting", "what": "A fighter moving and attacking against another in an arena." }
  ],
  "parts": [
    { "name": "The main menu" },
    { "name": "Battle mode", "needs": ["The fighting"] }
  ]
}
```

A **foundation** is what many parts build on but no player would call a part, such as a game's fighting. It gets a task of its own, of the kind Foundation, so it can be seen, taken and finished before what needs it, and it doesn't count towards [gameplay proven](STANDARD.md#how-progress-is-measured). `what` says what it is, and an optional `done` says what finishes it. **Needs**, on a foundation or a part, lists what it can't be finished without. A task goes by the same name as what it's for. The tools, the site and `npm run check` stop if a name in `needs` isn't in the file, or if needs go round in a circle.

A task is **free** when it's open, nobody has claimed it (neither by active `/claim` comment nor by native assignee), and everything it needs is finished: its issue is closed, or for a part with no issue, the file names its recording. A need that's in review also lets it start, on top of that need's pull request ([Building on a piece in review](#building-on-a-piece-in-review)). `find` also counts a piece the team build holds as finished, as members start from the team build. It lists what's free in the order work should go in, C first, as it's the default language, then JavaScript, and in each language in the order a player meets the game's parts, with a foundation just before the first part that needs it, so the next part a player would meet comes first. Then it lists each waiting task with what it needs. The Make pages count only what's free. `/dreamport <game>` takes the first free task, and `/dreamport <game> <piece>` takes the piece named when it's free. Anyone can still `/claim` a waiting task to prepare it.

A game's [version in another language](../games/README.md#versions-in-other-languages) has tasks of its own, carrying the same plain game folder label and named after the part with the language after it, as *Task: Title screen in C*. `npm run dp -- tasks <game>/c` opens one for every foundation and part the version hasn't proven, and `find` and the Make pages read every version's tasks from the same flat list. A task in C needs only what its part needs, in C. Every version is written from the original, so a task in one language never waits for the same part in another, and C can follow JavaScript where a game already has a part there. A need with no task in its language is finished: in the main language once the file names its recording, and in another because `tasks` opens one for every part a version hasn't proven. Its issue keeps the game's own folder, and the Task form says to end its title with the language. `npm run dp -- find <game>` lists the free tasks of each language apart, C's first, as C is the default language, and `/dreamport` takes a task in C unless none is free or they ask for JavaScript.

What comes before a part in the game isn't something it needs. A late level can start from a [start point](../tools/README.md#start-points), so `needs` lists only what a piece can't be finished without, and the rest can go in any order.

Two pieces that would write the same new files are the one case where the order matters without that. Two acts of one zone share the zone's own code, its backdrop, its objects and its enemies, and whichever is made first writes it. Made at the same time, both write it, and the second to merge settles it by hand: Ice Mountain Zone's two acts of Sonic Advance in C left 16 to 20 files that way, after the tools had settled the rest. So each act of a zone after its first needs the act before it, as in the three Sonic Advance games' `parts.json`, and starts on top of that act's pull request as soon as it's in review, as below, so it still waits for no review.

### Building on a piece in review

A finished piece can wait a while for its review, and nobody should wait with it. So a task whose needs aren't finished can still start when each of them is **in review**: its task has an open pull request here that isn't a draft and closes it, with a line such as `Closes #626`. A draft isn't finished, so it doesn't count. `find` lists such a task as free, *on top of* those pull requests, and so do the Make pages and `/dreamport`.

Its branch starts from the latest `main` with each of those pull requests merged in: `git fetch upstream pull/<number>/head`, then `git merge --no-edit FETCH_HEAD`. The code still goes in order, as the piece is built on what it needs, but nobody waits for a review or a merge. Its pull request says `Builds on #<number>` for each, and merges after them: the **Builds on** check fails a pull request while one it builds on hasn't merged, as it carries that one's commits, which nobody has reviewed yet. Once they merge, *Update branch* on the pull request, or `npm run dp -- update`, brings in `main`, and the check passes. If one is closed without merging, the piece starts again from the latest `main`, or from whatever replaced it.

When the pull request on top is from this repository, not a fork, and its branch has the newest commit of the one it builds on, that one is tested only through it, as its run tests both. The one below then stops at the first step of Check, Clips and every console's workflow, **Stack**, which names the pull request on top to merge it through, and merging that one merges both. Checks of the one below that had already passed in full stay as they are, so it can still merge first by itself. Only when its checks didn't finish does merging it first need its `Builds on` line taken out of the one on top, and it's then tested in full again. A draft on top carries nothing, as nothing can merge through a draft: the one below is tested in full and merges by itself, until the draft is ready for review ([#2055](https://github.com/motherbyte/dreamports/issues/2055)).

A pull request in review goes on changing, and the piece on top has to keep up with it, or it conflicts with `main` in every file the two share once that one merges. So run `npm run dp -- update` on the piece on top whenever the one below gets new commits, and again once it has merged: it brings in the newest commits of what the branch is built on, then `main`, and settles what the tools can ([Bringing a branch up to date](../tools/README.md#bringing-a-branch-up-to-date)). *Update branch* on GitHub brings in `main` alone.

### A train

When several finished pull requests are ready together, a **train** takes them all to `main` in one merge, so nobody waits for the one in front. It's a pull request from a branch of this repository named `train/<name>`, which starts at `main` and joins each of them, up to eight, with one merge commit at the very commit that passed its checks. Its text names each in a line `Builds on #<number>`, so when it merges, GitHub marks every one of them merged and closes its issue, as it does with a stack.

A train carries nothing of its own, and its checks hold it to that. **Builds on** and **Clips** pass it only when it's exactly what Git gives by joining open pull requests, each of which passed *Check*, *Clips* and *Builds on* by itself at that commit. A file changed by hand, a commit of its own, a draft, a closed pull request or an older commit of one fails it, and the check says which. **Check** then tests all of it together, which finds two changes that are each right and wrong together ([`.github/train/train.mjs`](../.github/train/train.mjs)).

A stack rides whole, through its top one, with every one of its pull requests named. A change to a kit, the tools, the workflows or the site goes by itself, as it starts every test it can reach. A push to a pull request that's aboard means the train is made again, as it no longer has its newest commit. A train is merged with a merge commit, never squashed, or GitHub wouldn't know what it carried.

Whoever has the active `/claim` comment (or is assigned to the issue) has it. Either way, the game's page in the Make tab on dreamports.net shows how many pieces are still free a few minutes later ([The Make pages](MAKE.md)).

## A console's kit

A console's kit is what every Dreamport on that console is made on, in [`kit/`](../games/README.md#the-kits-games-start-from). It's made a task at a time too, so anyone can take a piece of it ([#2125](https://github.com/motherbyte/dreamports/issues/2125)). A kit grows by what a game needs: a task is opened when a game meets something the kit can't do yet, or when someone asks for a game on a console that has no kit, and `/dreamport` then makes the console first instead of stopping.

Anyone can open one with `npm run dp -- kit <console> --task "<what it is>" --done "<what shows it's finished>" --yes` (or the Kit task form). It attaches the plain labels `kit` and `kit-<folder>`, such as `kit-md`, directly with no bot or kit holder issue needed. `npm run dp -- claim <id>` (or `/claim`) takes a free one immediately and `/release` gives it back, as on a game's task, and a quiet claim expires after 14 days. A kit has no lead. Any issue with a kit's label counts as one of its tasks, so work on a kit that was opened another way can be claimed too.

`npm run dp -- kit` lists every console, whether it has a kit in C, and the kit tasks free on any of them, and `npm run dp -- kit <console>` shows one console's in full. A kit task is done when a small program of the project's own shows it, the same as the console's emulator on every frame, as nothing of a game goes in a kit.

## Going quiet

A claim with no activity for 14 days expires deterministically (`src/lib/claims-state.mjs`), or after 7 days for a foundation, as other pieces wait on it. Having an open pull request or patch pauses expiry, and re-commenting `/claim` refreshes it. Nothing done so far is lost: the work and its preview stay where they are, and once a claim expires anyone can take the task with `/claim`, the same person included.

A lead's claim is released the same way. The team build stays in their fork, so the next lead starts from it.

## Team builds

The team build is a branch of the lead's fork, `team/<game>`, that gathers the team's finished pieces. Members start from it, so each one's preview shows the team's game with their own piece. A finished piece goes to the lead as a pull request from the member's fork to the lead's: GitHub allows one between any two forks of this repository. The lead's tools prove each piece before adding it, and the team preview updates once it's in.

| Who | Command | What it does |
| :--- | :--- | :--- |
| The lead | `npm run dp -- team <game> start` | Makes the team build in the lead's fork, from the commit they're on |
| A member | `npm run dp -- team <game> join <branch>` | Starts a branch of their own from the team build as it is now |
| A member | `npm run dp -- team <game> send --task <number>` | Pushes their branch to their fork and opens a pull request to the team build, with the task, the two numbers and, with `--as <preview>`, their preview. The task is one of the pieces under the game's issue, and without `--task` it's the one piece they have. `--draft` opens it as a draft, for a piece that isn't finished |
| The lead | `npm run dp -- team <game> add <number>` | Takes the piece in, as below |

`add` runs on the lead's computer, so it stops before a piece that changes anything outside its game's folder, the kits in `kit/`, the table in `docs/STATUS.md` and the game's progress map, and lists those files. Once the lead has read them, `--all` takes them too. It also stops on a piece with a note that breaks [the rules for notes](NOTES.md#what-a-note-cant-hold), and shows the lead the title of each note a piece brings, since the team's agents read them from then on and the Dreamports bot only sees them when the team build reaches a pull request here. Then it merges the piece into the team build. When the piece and the team build both changed the game's proof files, the table in `docs/STATUS.md` or the progress map, it keeps the team build's, since the next step writes them again, or `main` does. Then it runs `prove`, and only if no frame that matched the original before differs now, no part stops being proven and code ported doesn't drop, it commits the merge and pushes the team build, which shows the pull request as merged. Last, `share` updates the team preview, at `https://<lead>.github.io/<fork>/<game>/`, which the game's entry links as `preview`. If anything got worse, the team build stays as it was, and the pull request is where to say why.

`send` and `add` ask before they push or open anything, and `--yes` answers yes, once the person has said yes. When the team build lives in a fork that isn't the lead's own, such as one of an organisation's, `--team <owner/name>` names it.

When part of the game is ready, the lead sends the team build to this repository as a pull request, which the Dreamports team reviews before it goes live. The repository never builds anyone's unreviewed code: previews and team previews live on contributors' own GitHub Pages.

## How claims and progress maps work

Claims, tasks, and progress maps use only plain features available on GitHub, Codeberg, and Radicle: plain issues, plain labels, `/claim` and `/release` comments, pull requests or patches, and Git files. Neither GitHub Sub-issues nor a claims bot workflow is required.

`npm run dp -- tasks` opens each game task with the game's plain folder label and `### Game folder` heading; `npm run dp -- kit` opens each kit task with `kit` and `kit-<folder>`. `npm run dp -- claim <id>` posts `/claim` and resolves ownership immediately and deterministically from the issue's comments (`src/lib/claims-state.mjs`), where the first `/claim` wins, `/release` gives it back, and quiet claims expire after 14 days (7 days for a foundation) without an open pull request or patch. `find`, `kit`, and the site's Make pages (`src/lib/making.ts`) all compute the exact same state from the same rules.

Each game's [progress map](STANDARD.md#how-progress-is-measured) lives directly in Git: `games/<game>/README.md`, `kit/<console>/README.md`, `docs/STATUS.md`, and `docs/progress/*.svg`, written by `npm run dp -- readme` (and updated automatically on `main` by the Readme workflow or `npm run dp -- forge readme`). Because progress maps live in Git rather than in GitHub issue descriptions, they stay synchronized automatically across GitHub, Codeberg, and Radicle.

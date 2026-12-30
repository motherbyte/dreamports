# The Make pages

[Back to README](../README.md) · [Contribution workflow](../CONTRIBUTING.md) · [Claims and teams](TEAMS.md) · [Built in: #143](https://github.com/motherbyte/dreamports/issues/143)

## In plain words

Every Dreamport being made has a page in the Make tab on [dreamports.net](https://dreamports.net/make/), from when it has [a real capture](STANDARD.md#a-games-capture) for its card until every part of it is proven. A game with no capture stays out, as no card appears without a real picture. Besides its progress and the sentence to paste into a coding agent, it shows two things that live on GitHub: how many of the game's **pieces** are free to take, and its **steps**, the work that has been merged into it, the latest first. Nobody writes them by hand. The site reads them from GitHub each time it's built, and it's built again within a few minutes whenever they change.

## What a page shows

- **Pieces free to take** are the open task issues with the game's label that nobody has claimed (by native assignee or deterministic `/claim` comment) and that [wait on nothing](TEAMS.md#what-a-task-needs). The same number shows under the game's name in the Make row, such as "19 pieces free to take", and nothing shows there while none is free.
- **Steps** are the game's merged pull requests with the game's label (or historical milestone when present), such as `sonic-advance`. Each shows its title without its `feat:` and issue number, the day it merged and a link to it. The page shows the latest one, with the others folded under it.

A game's tasks are opened with the game's label by `npm run dp -- tasks`, and pull requests carry the game's label so steps and pieces show up without any bot or GitHub Sub-issues.

## How it stays current

The [Live site workflow](LIVE-SITE.md) builds the site on GitHub's machines and puts it live, and each build reads GitHub's API through `src/lib/making.ts`. So the pages are as current as the last build, and each of these starts one:

| What happens | What starts the build |
| :--- | :--- |
| A pull request merges | The Live site workflow itself, `.github/workflows/live-site.yml` |
| A task is opened, closed, reopened, assigned, unassigned, deleted, moved, or receives a `/claim` or `/release` comment | The Make pages workflow, `.github/workflows/make-pages.yml`, which starts the Live site workflow |

An update takes a minute or two, so a page shows a claim a few minutes after it's made. While one runs, only the newest waits, so many changes close together make one or two.

From the same answers, every Dreamport's own page takes its contributors, for its credits: the accounts whose pull requests merged into it. Every build also publishes what it read, at [dreamports.net/make/github.json](https://dreamports.net/make/github.json). When GitHub doesn't answer a build, or lists no merged pull request for any Dreamport, as it does for a token that may not read them, the build uses that instead, so the pages keep what they last showed. When neither answers, the build stops and dreamports.net keeps the pages it has. A build on a contributor's computer goes on without steps or pieces.

## Setting it up

There's nothing to set up beyond [the Live site workflow](LIVE-SITE.md#setting-it-up). It reads GitHub with the token every GitHub job gets, which may ask a thousand things an hour, together with the repository's other jobs. A build asks about 60. When fewer than 250 are left in that hour, a build leaves them to the others, says so in its log, and shows what dreamports.net last read.

## Trying a change

`npm run build` reads GitHub the same way, with no token needed, and writes what it read to `dist/make/github.json`. To try a change on a test fork's issues and pull requests, build with that fork's name, such as `DREAMPORTS_REPOSITORY=dreamports/dreamports npm run build`; the games' entries still name their issues by number, so the fork needs issues with those numbers.

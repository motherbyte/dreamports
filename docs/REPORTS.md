# Players' reports

When something in a Dreamport looks wrong, the player opens its settings, chooses **Report a problem**, picks what it was and presses **Send report**. The site gets what they just played, and anyone with their own copy can play exactly that again, next to the original. This page says what a report is, how the site keeps robots and floods out, and how the reports are read.

## What a report is

A report is the buttons the player held at each frame since the game started, which is all a recording is (`tools/README.md`, Recording play), with the game and its version, the address's start point when there is one, the save the game began from when it had one, and which of four reasons the player picked. There is no box to type in, so a report can't carry a message or a link. It holds no copy of the game, and nothing of who sent it beyond what that save holds.

The save goes because the same presses play something else from another save: the first report a player sent matched the original for 1,838 frames and then differed, as its game had begun from a save it didn't carry. It is the save memory as it was when the visit started, which the kit notes before the game writes over it (`kit/gba/save.js`), packed: a cartridge's save memory is mostly bytes never written, so 64 KB comes to a few thousand characters. A save holds the player's progress, records and settings in that game, and any name they typed in it, as Sonic Advance and Sonic Battle ask for one, with the names of those they played against in Sonic Advance. The view says so under its button, and the site's About card too. A report takes 24,000 characters of save at most, and one whose save is bigger, or can't be packed by an old browser, goes without it and says only that the game began from one.

As Send report is pressed the view shows the report going, then how it ended: sent, or not, with the reason picked and what to do next.

The kit keeps the presses in memory while the game runs (`kit/gba/session.js`) and sends nothing until the player presses Send (`kit/gba/ui/report-view.js`). What a report may hold, how its presses are packed and how one is checked are in one file all sides share, `kit/gba/report.js`.

In the native C launcher (`launcher/report.c`, `launcher/report_ui.c`), pressing `F9` during play or opening **Report** (`R`) from the Game Catalog saves the same replayable recording JSON and starting save into `<profile>/reports/` (or via `--save-report <reason> <path>`), excluded from `.dpprofile` exports, and sends it only when the player chooses **Send report** (or `--send-report <reason>`), as [From the launcher](#from-the-launcher) says, keeping that copy however it goes. A game that stops by itself there says so over its last frame, in the in-game sheet's stopped view, where **Send report** sends the visit in one press with the reason `stopped`, what it sends written under the button; a visit that went back to an earlier moment first (`launcher/rewind.c`) is recorded as if the frames after that moment had never been played, so its report still plays the same.

## What the site does with one

The Worker (`worker/index.ts`) takes a report at `POST /api/reports`. It reads it with the same check the tools use, and refuses anything that isn't presses for a named game: a change out of order, a button the report doesn't name, or more than about two hours of play. A save has to unpack to no more than a cartridge's biggest save memory, 128 KB, and is kept beside its report and deleted with it. It keeps it in the accounts' database, in a table of its own, with no address and no player: the sender is kept only as a hash of their address, or of the player signed in to the launcher it came from, with the day and a secret, so one sender can be counted for a day and never followed past it.

## From the launcher

The site takes no report before Turnstile has checked that a person sends it, and that check only runs in a browser, which the launcher doesn't have. So a report leaves it one of two ways.

A player signed in to the site from the launcher is someone it knows already, and their sign-in stands in for the check. It goes with the report, only to the server it was made for, and the Worker counts that player's reports by the player, wherever they send from.

For anyone else, or when the site no longer takes the sign-in, the launcher opens the player's browser on a page it serves itself, at `127.0.0.1` and an address nobody can guess, for two minutes at most (`dp_net_serve_page` in `launcher/net.c`). The page is a form with the report in it, too long for an address, which posts itself to `/report/`. The Worker gives the report back inside that page (`src/pages/report.astro`), whose script has it checked, sends it and says how it went (`src/scripts/report.ts`). The player already pressed Send report, so there's nothing more to press unless Turnstile has something to ask. `/report/` keeps nothing itself, and takes a report from `127.0.0.1` alone, which a browser says of every form: another site's page could otherwise have everyone who opens it send a report of its making. A launcher closed right after waits up to 10 seconds for the browser, its window already gone.

## Keeping robots and floods out

The site runs on Cloudflare's free plan, where the Worker runs at most 100,000 times a day for everything, sign-in included. So the limits start before the Worker:

| Where | Limit |
| :--- | :--- |
| Cloudflare's edge, before the Worker runs | One address can send 5 reports in 10 seconds, and is then blocked for 10 |
| Cloudflare Turnstile | Checks, out of sight, that a person is sending, and shows itself only when it has to |
| One sender, an address or a player signed in to the launcher | 5 reports an hour and 20 a day |
| The whole site | 200 reports a day and 500 MB kept in all |
| Each report | At least five seconds of play, the same report kept once, deleted after 90 days |

The edge rule is the zone's one free rate limiting rule. Since #2166 it counts sign-ins and sign-ups with the reports, as the free plan has no second rule: anything under `/api/oauth/` and `POST /api/sign-up`, 5 in 10 seconds from one address across all three.

No limit is the player's to wait out on the site. Where it can't take a report at that moment, because it has had too many, the check didn't pass or the connection is down, the game keeps the report in the browser's own storage on the player's device and says **Report saved**. The next time a Dreamport opens it sends what waited, out of sight (`kit/gba/report-outbox.js`). Three reports wait at most, for a week at most, and nothing leaves the device until it's sent. Only a report the site says isn't one is turned down for good. A copy of a Dreamport run somewhere that takes no reports saves the presses as a file from the same button. The launcher keeps its copy of every report, and sends none again by itself.

A preview at Cloudflare, while previews are on (they're off since #1659), uses the keys Cloudflare publishes for testing Turnstile, which always pass, and its own database, so the whole way can be tried there and nothing of it reaches the live site.

## Reading them

`npm run dp -- reports` fetches the reports sent since the last time and writes each as a recording in `.dreamports/reports/<game>/`, on the owner's computer, with the save it began from beside it, as `<name>.<key>.sav`: the save memory's bytes, which are the cartridge's own where the Dreamport saves as its cartridge does ([Saves](STANDARD.md#saves)). Only the owner's key reads them: the site holds it as its secret `REPORTS_KEY`, and the tools read it from `.dreamports/reports.key`, which never goes in a commit.

It then plays each new report by itself, next to the original, as `prove --quick` plays a recording, and says in a line the frame where the Dreamport and the original part ways, with where the picture of that frame is, or that they stay the same to the end. Where every frame matches, the Dreamport did what the cartridge does, and there's nothing to fix. Where they part ways, that's a bug worth an issue, which says what the report plays and never what its save holds. `npm run dp -- reports --replay` plays the reports kept on the computer again, all of them or those named, as after a fix, and `--no-replay` only fetches. Playing one needs the owner's copy of its game.

Both games start from the report's save: the Dreamport from each save by its key, kept in memory for the run (`kit/gba/save.js`), and the original from the one that is a cartridge's save memory, which the program that plays a Game Boy Advance's original takes in place of one never written (`tools/gba/original.c`). The original can't be given a save that isn't its cartridge's bytes, or one on another console yet: `prove` says so, and the two may differ from where the game first reads it. Sonic Battle Dreamport in JavaScript, which keeps a name and a language of its own in place of the cartridge's bytes, starts with nothing saved under the tools. So may a report from before saves were carried, which only says its game had one. A report's recording names its saves, and a recording in a game's folder can't: a save is a player's own, and stays in `.dreamports/`, out of every commit.

## What's set up at Cloudflare

- A Turnstile widget, Dreamports reports, for dreamports.net, in managed mode. Its public key is `TURNSTILE_SITEKEY` in `wrangler.jsonc`, and its secret is the Worker's `TURNSTILE_SECRET`.
- The Worker's secret `REPORTS_KEY`.
- A rate limiting rule on the zone for `POST /api/reports`, anything under `/api/oauth/` and `POST /api/sign-up`.

The Dreamports team added reports on 16 November 2026, in [#1354](https://github.com/motherbyte/dreamports/issues/1354), the save a report carries the same day, in [#1440](https://github.com/motherbyte/dreamports/issues/1440), and playing each by itself in [#1441](https://github.com/motherbyte/dreamports/issues/1441).

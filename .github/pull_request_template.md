## Tracking

Closes #<issue-number>
Milestone: <same milestone as the primary issue; also set the GitHub sidebar>
Branch: <type>/<issue>-<slug>, new from the latest main and used only for this issue

<!-- Use one standalone Closes #N line per completed same-repository issue. Use Refs #N for unfinished related work. Add a line Builds on #N for each pull request in review this branch started on top of (docs/TEAMS.md#building-on-a-piece-in-review). -->

## Changes

<!-- Summarize the concrete change and any important decision. Link instead of repeating the issue. -->

## A Dreamport's changes

<!-- For a change to a game in games/ or a kit in kit/. Delete this part for anything else. -->

Clips: <the clips npm run dp -- prove made, the original next to the Dreamport, as npm run dp -- share keeps them in .dreamports/share/clips.md, each a frame and a link, pasted as they are and checked with npm run dp -- share --check; only if you don't want to share them or can't, drag them here; at least one when it changes a game's code or recordings, each at least five seconds of what changed, H.264 MP4 under about 2 MB, never written by hand; for a step that changes a game's code and no frame, the line share gives for the record of its proof, in the same file, and for one that only proves functions of a game with no recording yet, the lines share gives for their proofs>
Code ported: <before, as main has it> → <after, both as ready prints them once everything passes>
Gameplay proven: <before, with its parts> → <after, with its parts, both as ready prints them>
Sources: <every source used, such as a decompilation or a port made elsewhere, with its license and whether code came in from it>
Start points: <for each new recording with one, where the character starts and the frame they can first move, after the game's own opening, or none (tools/README.md#start-points)>
Notes: <the titles of the notes this adds or changes (docs/NOTES.md), or none>

## Delivery record

Site build: <not run, or the exact command and result>
Browser checks: <none, or the browser and version, the pages, phone and desktop widths, light and dark mode, and the result>
Preview: <none, or the link npm run dp -- share gave, for a pull request from a fork; for a Dreamport, its preview or team preview>
Source/diff review: <actual scope>
Private data: none committed (no ROMs, game files, extracted game assets, private email addresses, or credentials)

## Limitations and follow-up

<!-- State real blockers, unverified behavior, and follow-up issue links. Write None only when accurate. -->

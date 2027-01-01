# Game Boy Advance kit

[Back to README](../../README.md) · [Games](../../games/README.md) · [The Dreamport standard](../../docs/STANDARD.md) · [Written in: #76](https://github.com/motherbyte/dreamports/issues/76)

This folder holds what every Game Boy Advance Dreamport shares, so a new one starts with the console already working: reading and checking the player's copy, drawing and sound that work the way the console did, keyboard, controller and touch, settings and saves, achievements, the asset viewer, and what the proof tools need. It came out of [Sonic Advance Dreamport](../../games/sonic-advance/README.md), which runs on it.

The kit is plain JavaScript that the browser runs as it is, with no build step, under [GPL-3.0-or-later](LICENSE). Nothing from any game is in it, and nothing only one game needs: that stays in the game's own folder. The site serves it at `dreamports.net/kit/gba/`, as [games/README.md](../../games/README.md#the-kits-games-start-from) explains.

## What's in it

| Part | Files | What it does |
| :--- | :--- | :--- |
| The player's copy | `rom/rom.js`, `rom/identify.js`, `rom/store.js` | Reads a ROM, checks its header and its SHA-1 against the versions a game supports, and keeps it in the browser |
| Drawing | `video.js`, `canvas.js` | The video hardware: VRAM, palettes, sprites and registers, drawn a line at a time the way mGBA draws them |
| Sound | `sound/` | Nintendo's sound engine (MusicPlayer2000, or "m4a") and the sound hardware, on an audio thread of their own |
| Frames | `clock.js` | How many of the game's frames each of the display's frames runs |
| Buttons | `input.js` | Keyboard, controller and the controller drawn on touch screens, as the game's own buttons |
| Saves | `save.js` | The bytes a cartridge's save memory holds, kept in the browser |
| A session's presses | `session.js` | What the game read at every frame of a visit, kept in memory for a report |
| A player's report | `report.js`, `ui/report-view.js` | What a report holds and how it's checked, and the settings' view that sends one |
| Screens | `ui/` | The start screen with the player's ROMs, the settings, the list of controls, the way out of the game and the asset viewer |
| Achievements | `achievements/` | The game's achievements, kept in the browser and on the player's profile, with their popup and their list |
| Notes | `notes/` | What people found about the console while making games on it, for the next person ([Notes](../../docs/NOTES.md)), which the site leaves out |
| Look | `styles/` | The pages' look, light or dark like the dreamports.net launcher, with its font and icon |
| Proof | `proof.js` | Runs the game a frame at a time from recorded button presses, for the proof tools |
| In C | `c/` | The same hardware layer for a game written in C, built to WebAssembly, on this kit's page and on what [every console's kit in C](../c/README.md) shares ([its README](c/README.md)) |

## Start a new game

A new Game Boy Advance Dreamport is a folder in [`games/`](../../games/README.md), such as `games/my-game/`. Once someone has claimed the game and mapped it, `npm run dp -- new my-game` writes what it starts with, from [`tools/gba/new-game/`](../../tools/gba/new-game/):

- `LICENSE`, a copy of [the kit's](LICENSE), as Dreamports use GPL-3.0-or-later.
- `index.html`, the page, which loads the kit's look and the game, and has the viewport tag and `/no-zoom.js` that keep it from zooming. It starts on the launcher's Opening screen, in the launcher's look, with the game's name, so that a launch runs straight on into it, and the start screen fades in over that once the game's files are in.
- `src/main.js`, the game.
- `entry.md`, its [entry](../../games/README.md#the-entry), which makes its page on the site.

`src/main.js` asks for the player's copy and checks it, then runs the game a frame at a time. The game's own code goes in `createGame`. Here it only paints the screen's backdrop, blue, and green while a button is held, which is enough to see that the frames, the drawing and the buttons work. `GAME` and `LAYOUT` are the game's header, from `proof/original.json`, and its buttons, which it can change. `createTouch()` draws a controller around the game on touch screens, and sizes the screen among its buttons. `createSettings()` gives the page its settings, with the game's controls listed from `LAYOUT`, so the first piece already shows how to play it, on a computer or a phone.

The settings open over the game with the settings button in the top-left corner, <kbd>H</kbd>, or View and Menu together on a controller, and the game waits while they're open. Their Controls list every key and controller button `LAYOUT` gives, and the console's button each presses. Once a button does something in the game, `what` says so, by the button's name in `LAYOUT`, and `dpad` for the d-pad, as Sonic Battle Dreamport's [`src/main.js`](../../games/sonic-battle/src/main.js) does for Start: `createSettings(stage, input, { what: { start: 'Start: skips the logos' } })`. That list is what a player goes by to play the game. Their Quit the game button, under Back to the game, asks first, in the same sheet, then goes back to the launcher the way the start screen's Back does, with the launcher's page colour coming up over the game (`ui/quit-view.js`, `ui/leave.js`).

On a phone or a tablet, `createTouch()` draws the same controller for every game, as Sonic Advance Dreamport has it: an Xbox controller's d-pad, LB, LT, RB, RT, A, B, X, Y, Select and Start, with Select and Start for View and Menu. Each does what the controller's button does in `LAYOUT`'s `pad`, so they match the settings' Controls, and a button the game gives nothing does nothing yet. They step aside while a real controller is connected, and the settings' Button opacity sets how solid they are, kept in the browser under the game's `key`. The screen is sized among them, upright or sideways, so the game doesn't size it itself. Once touch works, the entry's `controls` lists `touch` too.

To try it, serve the repository's folder with any static file server, such as `python -m http.server 8000` run in it, and open `http://localhost:8000/games/my-game/`. The server runs in the repository's folder, not the game's, because the game loads the kit from `kit/gba/`, the way dreamports.net serves it from `/kit/gba/`.

From there the game grows the way [the standard](../../docs/STANDARD.md#always-playable-always-proven) asks: the original's code rewritten piece by piece in `src/`, every piece playable.

## The rest of the page

Sonic Advance Dreamport's [`index.html`](../../games/sonic-advance/index.html) and [`src/main.js`](../../games/sonic-advance/src/main.js) use every part of the kit, and are the place to copy from.

- **Settings.** A game with settings of its own, such as extras to turn on, writes them in its page and makes the sheet itself, instead of `createSettings()`: `ui/sheet.js` opens it over the game with the settings button, <kbd>H</kbd>, or View and Menu together on a controller. While it's open the game waits: `holdClocks()` in `clock.js` holds every clock, and the sound's `held` stops it where it is. It adds `createQuitView(sheet)` and a button under Back to the game that goes to it, `sheet.go('quit')`, so a player can leave, as Sonic Advance Dreamport does.
- **Controls.** `ui/controls-view.js` lists every key and controller button in the settings, from a list the game gives it, like Sonic Advance Dreamport's [`src/ui/controls.js`](../../games/sonic-advance/src/ui/controls.js). `layoutControls()` in `ui/settings.js` makes that list's first part from the game's `LAYOUT`, for a game that writes the rest itself.
- **Touch.** `createTouch()` in `ui/touch.js` draws the controller and sizes a game of one screen among its buttons, and `bindSlider()` on what it returns makes a game's own Button opacity slider set how solid they are. A game with views of its own, such as Sonic Advance Dreamport's widescreen view and its players' screens side by side, writes the page's `touch` part itself, and `input.bindTouch()` makes its buttons press the game's.
- **Saves.** `cartridgeSave()` in `save.js` keeps what the cartridge's save memory holds. What its bytes mean is the game's own.
- **Reports.** `createInput()` keeps what the game read at every frame since it started, in memory, as `input.session` (`session.js`), and the settings have **Report a problem**, a view where the player picks what went wrong and sends those presses to the site (`ui/report-view.js`, [Players' reports](../../docs/REPORTS.md)). A game with settings of its own adds the row with `reportRow()` and the view with `createReportView(sheet, root, input)`. Where the site takes no reports, the same button saves the presses as a recording file. Nothing is kept while a proof tool plays the game.
- **Sound.** `soundLayout()` in `sound/tables.js` finds the sound engine's tables in the player's copy and takes the game's sound mode, from its decompilation's `DEFAULT_SOUND_MODE`. `createSound()` in `sound/audio.js` plays it. A game whose picture depends on how long the console's sound work takes gives it `countCycles: true` and calls `frameDone()` after each of its frames, and `frameCycles()` then says how many cycles the last frame's `SoundMain` took, the same in a player's browser as under the proof tools. A start point that leaves out what led to it calls `framesGoneBy(frames)` first, so the sound's own steps fall where they do in the original. A game with sounds of its own makes its own audio thread from `sound/processor.js`, like Sonic Advance Dreamport's [`src/sound/worklet.js`](../../games/sonic-advance/src/sound/worklet.js).
- **Achievements.** `openAchievements()` in `achievements/store.js` keeps the achievements the game lists in its own `src/achievements/list.js`, and the page loads `/dreamports.js` to send them to the player's profile. The list is all the site needs: the game's page, the profile and the Worker find it, as [Profiles and achievements](../../docs/ACCOUNTS.md#for-a-game-dreamportsjs) explains.
- **Asset viewer.** `ui/assets-view.js` shows what the game reads from the player's copy, in parts the game makes, like Sonic Advance Dreamport's [`src/ui/assets.js`](../../games/sonic-advance/src/ui/assets.js).

## For the proof tools

The [proof tools](../../tools/README.md) play the same button presses in the original and in the Dreamport, and compare every frame, its picture and its sound. The kit gives them what they need from any game whose page calls `proof?.watch(screen, input)` with its screen and its player's buttons, as the example above does:

- With `?proof` in the page's address, the game keeps no time of its own. It runs a frame only when a tool asks for one, with the buttons the tool gives, and hands over the picture it drew.
- Its sound, when it plays through `createSound()`, then runs on the page instead of on an audio thread of its own, with no AudioContext. After each frame the kit plays that frame's sound, as the console mixes it: 65,536 samples a second, in the console's 10-bit steps, without the gain and the filter the speakers get. The game's frames wait while the sound engine starts, so it starts at the same frame every time.
- With `?proof=record`, it plays as usual and keeps the buttons it read at each frame. A tool can give it frames to play first, such as another recording's, and the player's buttons take over after them.

A tool reaches it on the page as `dreamportsProof`. Its `buttons` names the game's buttons, `ready` resolves once the game runs, `step({ held, pressed })` runs one frame and resolves to its picture as `ImageData`, `heard` holds that frame's sound, left and right samples in an `Int16Array`, or `null` for a game with no sound, `video` holds the video hardware that drew it, whose registers, colours, sprites and video memory `prove` compares with the original's, and `frames` holds what was recorded, ready to give back to `step()`. In record mode, `replay(frames)` gives it the frames to play first, each `{ held }` with the console's names for its buttons, before the game starts, and `replaying` says how many are still to run. On a page with several players, each on a console of its own (`watch(screen, input, slot)`), `step({ players })` gives each one's buttons, `pictures()` every screen and `sounds` what each console sounded like, in the order of their slots.

A game can also say that no player could ever see a frame, in `dreamportsProof.neverInPlay`, which `prove` reads after each frame and fails on, as [Start points](../../tools/README.md#start-points) explains. It's for what only a start point can cause, so a game with an opening that holds its character, such as a countdown, keeps a note that a start point moved them and checks it there, as Sonic Advance 2's does. `dreamportsProof` is there only with `?proof`, so the line does nothing for a player:

```js
if (stage.placed && p.flags & FLAG.IN_AIR && globalThis.dreamportsProof) dreamportsProof.neverInPlay = 'Sonic is in the air during the countdown';
```

The tools start the game the way a player does, on the kit's start screen: they give the copy to the first file input in its `.rom` part, wait for `.play` to be ready, and press it. While they play, the picture `step()` hands over has to be the console's 240 by 160 pixels.

## Thanks

- [mGBA](https://mgba.io), the emulator the original games are recorded in, whose software renderer the drawing follows pixel for pixel.
- The [SAT-R](https://github.com/SAT-R) decompilation of Sonic Advance, the reference the sound engine's port follows. None of its code or data is copied here.
- GBATEK and the Pan Docs, the references for the sound hardware.
- [Monocraft](https://github.com/IdreesInc/Monocraft) by Idrees Hassan, the pixel font of the pages. A subset of it is bundled under the SIL Open Font License 1.1 ([styles/fonts/Monocraft-OFL.txt](styles/fonts/Monocraft-OFL.txt)).
- [Pixelarticons](https://github.com/halfmage/pixelarticons) by Gerrit Halfmann, whose gamepad icon is the start screen's controller badge, under the MIT License ([styles/icons/pixelarticons-LICENSE.txt](styles/icons/pixelarticons-LICENSE.txt)).
- Palmaris, the Dreamports team's RetroAchievements project for the Nintendo DSi, whose trophy and 5×7 pixel font the achievement popup uses, and RetroArch, whose achievement popup's movement it follows.

## Shared code map

<!-- dreamports-shared -->

![Game Boy Advance: 99.85% of its known shared code proven, 13,518 of 13,538 bytes and 161 of 163 functions, in 5 libraries, taken by 3 games.](../../docs/progress/shared.gba.svg)

<!-- /dreamports-shared -->

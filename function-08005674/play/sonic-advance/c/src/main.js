// Sonic Advance Dreamport: the player's copy, checked and kept in this browser, then the game a frame at a time, on the Game Boy
// Advance kit (kit/gba/). The game's own code is in C, in main.c, which runs here built to WebAssembly (game.wasm), on
// the kit in C (kit/gba/c/). It has no dreamportsProof.neverInPlay: its start point, ?unlocked (main.c), only gives
// the character progress, the menus open with no countdown, and every frame of them is one a player sees.
//
// Its extras (extras.c) are the JavaScript game's (games/sonic-advance/src/main.js), with the same copies, switches,
// keys and settings: the Widescreen view and the Bug fixes, and from the player's other copies Sonic Advance 2's Boost
// Mode and Mid-air tricks and Sonic Rush's boost. Each is off for the proof tools, which compare the game with the
// original, but the Bug fixes when `?fixes` asks for them, as on the JavaScript game's page.

import '../../../../kit/gba/canvas.js';
import { createRomSetup } from '../../../../kit/gba/ui/rom-setup.js';
import { createRomStore } from '../../../../kit/gba/rom/store.js';
import { Rom } from '../../../../kit/gba/rom/rom.js';
import { identify, namesGame, RomError } from '../../../../kit/gba/rom/identify.js';
import { SCREEN_W, SCREEN_H } from '../../../../kit/gba/video.js';
import { loadGame } from '../../../../kit/gba/c/game.js';
import { createClock, GBA_FRAME_MS } from '../../../../kit/gba/clock.js';
import { createInput, KEY } from '../../../../kit/gba/input.js';
import { proof } from '../../../../kit/gba/proof.js';
import { createSettings } from '../../../../kit/gba/ui/settings.js';
import { createTouch } from '../../../../kit/gba/ui/touch.js';

// the game as its cartridge's header names it, and the version the Dreamport is built from
const GAME = { name: 'Sonic Advance', title: 'SONICADVANCE', codes: { ASOE: 'USA' }, versions: [{ sha1: 'd842afa7dd1e84de08addb94a51506f1bcafd551' }] };

// the player's buttons: the console's own, the keys that press them, and the controller's buttons by their
// numbers in the standard layout (0 A, 1 B, 2 X, 4 LB, 5 RB, 8 View, 9 Menu, 12 to 15 the d-pad), with those two of
// the extras bring, as in the JavaScript game (engine/input.js): the Rush boost's, Shift or L (X on a controller), and
// the Mid-air tricks' E or I, which press R as RB and S do
const LAYOUT = {
  buttons: ['up', 'down', 'left', 'right', 'a', 'b', 'l', 'r', 'start', 'select', 'boost', 'trick'],
  gba: { up: 'UP', down: 'DOWN', left: 'LEFT', right: 'RIGHT', a: 'A', b: 'B', l: 'L', r: 'R', start: 'START', select: 'SELECT' },
  keys: {
    ArrowUp: 'up', ArrowDown: 'down', ArrowLeft: 'left', ArrowRight: 'right', KeyZ: 'a', KeyX: 'b', KeyA: 'l', KeyS: 'r', Enter: 'start', Backspace: 'select',
    ShiftLeft: 'boost', ShiftRight: 'boost', KeyL: 'boost', KeyE: 'trick', KeyI: 'trick',
  },
  pad: { a: [0], b: [1], l: [4], r: [5], select: [8], start: [9], up: [12], down: [13], left: [14], right: [15], boost: [], trick: [] },
  extras: { rush: { buttons: ['boost'], pad: { boost: [2] } }, tricks: { buttons: ['trick'] } },
};
// the key bit the game reads for the Rush boost, above the console's ten (extras.c SA_KEY_RUSH_BOOST)
const RUSH_BOOST_KEY = 0x400;

// the extras, by their places in extras.c (entry.md's order), each remembered as the JavaScript game remembers it, so
// one chosen on either page is chosen on both
const EXTRA = { wide: 0, rush: 1, boost: 2, tricks: 3, fixes: 4 };
const STORED = { wide: 'onsoku.widescreen', rush: 'onsoku.rushBoost', boost: 'onsoku.boostMode', tricks: 'onsoku.sa2Tricks', fixes: 'onsoku.fixBugs' };
const params = new URLSearchParams(location.search);
const on = {};
for (const name of Object.keys(EXTRA)) {
  try { on[name] = proof ? name === 'fixes' && params.has('fixes') : localStorage.getItem(STORED[name]) === '1'; } catch { on[name] = false; }
}
// the player's other copies the extras read, by their slots in extras.c: Sonic Rush's and Sonic Advance 2's
const SLOT = { rush: 1, sa2: 2 };
const copies = { rush: null, sa2: null };
// the copy each extra reads, if any, and its name for the player
const NEEDS = { rush: 'rush', boost: 'sa2', tricks: 'sa2' };
const COPY_NAMES = { rush: 'Sonic Rush', sa2: 'Sonic Advance 2' };
// the widescreen view's largest size, the JavaScript game's (engine/constants.js VIEW_MAX_W, VIEW_MAX_H)
const VIEW_MAX_W = 368, VIEW_MAX_H = 208;

const picker = document.getElementById('picker');
const stage = document.getElementById('stage');
const screen = document.getElementById('screen');
const input = createInput(LAYOUT);
proof?.watch(screen, input);   // for the proof tools: ?proof plays recorded buttons, ?proof=record keeps them
let rom = null, game = null, setup = null;

// the view: the original screen at the largest sharp scale it fits at; the widescreen view then fills what the room has
// around it at that scale, up to its largest size, as the JavaScript game's fitScreen does
let view = [SCREEN_W, SCREEN_H];
function viewFor(room) {
  if (!room) return view;
  const dpr = devicePixelRatio || 1, fits = Math.min(room.width / SCREEN_W, room.height / SCREEN_H);
  const scale = fits * dpr >= 1 ? Math.floor(fits * dpr) / dpr : Math.max(fits, 0.25);
  const along = (space, min, max) => (on.wide ? Math.max(min, Math.min(max, Math.floor(space / scale) & ~1)) : min);
  view = [along(room.width, SCREEN_W, VIEW_MAX_W), along(room.height, SCREEN_H, VIEW_MAX_H)];
  game?.video.view(view[0], view[1]);
  return [...view, scale];
}
// on touch screens the controller drawn around the game, with the screen sized among its buttons, and the settings,
// with the controls the layout gives and the extras' switches
const touch = createTouch(stage, input, { screen, key: 'sonic-advance', size: viewFor });

// an extra turned on or off: one that needs a copy the player hasn't given stays off
function setExtra(name, turnOn) {
  if (turnOn && NEEDS[name] && !copies[NEEDS[name]]) return;
  on[name] = turnOn;
  if (!proof) try { localStorage.setItem(STORED[name], turnOn ? '1' : '0'); } catch { /* not remembered */ }
  showExtras();
}
// the extras as they are: in the game, in its buttons and in the settings and the start screen
function showExtras() {
  for (const [name, index] of Object.entries(EXTRA)) game?.game.dp_extra_set(index, on[name] ? 1 : 0);
  input.setExtra('rush', on.rush);
  input.setExtra('tricks', on.tricks);
  touch.fit();
  sheet.showExtras?.();
  setup?.refresh();
}
const extra = (name, label, hint, key) => ({
  label, hint, key, get: () => on[name], set: turnOn => setExtra(name, turnOn),
  needs: () => (NEEDS[name] && !copies[NEEDS[name]] ? COPY_NAMES[NEEDS[name]] : null),
});
const sheet = createSettings(stage, input, {
  touch,
  what: { boost: 'Rush boost, with Rush boost on', trick: 'Mid-air trick (R), with Mid-air tricks on' },
  extras: [
    extra('wide', 'Widescreen', 'See more of the stage', 'V'),
    extra('rush', 'Rush boost', 'A burst of speed', 'R'),
    extra('boost', 'Boost Mode', 'Keep running at top speed', 'B'),
    extra('tricks', 'Mid-air tricks', 'Flips and dives in the air', 'T'),
    extra('fixes', 'Bug fixes', "Fix the original game's bugs", 'N'),
  ],
});
// and each switched in the game by its key, as in the JavaScript game
const KEYS = { KeyV: 'wide', KeyR: 'rush', KeyB: 'boost', KeyT: 'tricks', KeyN: 'fixes' };
addEventListener('keydown', e => {
  const name = KEYS[e.code];
  if (!name || proof || stage.hidden || e.repeat || e.ctrlKey || e.metaKey || e.altKey) return;
  setExtra(name, !on[name]);
});

// a copy's region, from its game code: the last letter of a Game Boy Advance or Nintendo DS cartridge's code
const REGIONS = { E: 'USA', J: 'Japan', P: 'Europe' };
const codeAt = (buffer, at) => String.fromCharCode(...new Uint8Array(buffer, at, 4));
const regionOf = code => REGIONS[code[3]] ?? code;
// Sonic Advance 2, by its header (A2NE, A2NJ, A2NP), and Sonic Rush, a Nintendo DS cartridge, by its own (ASCE and
// the rest), as extras.c reads them
const isSa2 = buffer => namesGame(buffer, 'SONICADVANC2') && codeAt(buffer, 0xAC).startsWith('A2N');
function isRush(buffer) {
  if (buffer.byteLength < 0x200) return false;
  const bytes = new Uint8Array(buffer, 0, 0x200);
  return (bytes[0x15C] | bytes[0x15D] << 8) === 0xCF56 && String.fromCharCode(...bytes.subarray(0, 10)) === 'SONIC RUSH' && codeAt(buffer, 0x0C).startsWith('ASC');
}
const MAX_GBA_BYTES = 32 * 1024 * 1024;   // largest Game Boy Advance cartridge
// a copy of the player's other games, kept for the extras that read it
function useCopy(name, buffer, ok, what) {
  if (!ok(buffer)) throw new RomError(`This file is not ${what}.`);
  copies[name] = new Uint8Array(buffer);
}
function dropCopy(name) {
  copies[name] = null;
  for (const [extraName, needs] of Object.entries(NEEDS)) if (needs === name && on[extraName]) setExtra(extraName, false);
  showExtras();
}

setup = createRomSetup(picker, {
  brand: 'Sonic Advance Dreamport',
  home: 'https://dreamports.net/dreamports/sonic-advance-dreamport/',
  roms: createRomStore('sonic-advance'),
  heading: 'Insert cartridge',
  intro: 'Your ROMs stay on this device.',
  slots: [
    {
      key: 'game', store: 'rom', title: GAME.name, required: true, accept: '.gba',
      claims: buffer => namesGame(buffer, GAME.title),
      async read(buffer) {
        const { region, known } = await identify(new Rom(buffer), GAME);
        rom = new Rom(buffer);
        return `${region} · ${known ? 'tested version' : 'untested version'}`;
      },
      unload() { rom = null; },
      extras: [{ label: 'Widescreen view', hint: 'See more of the stage', key: 'V', get: () => on.wide, set: turnOn => setExtra('wide', turnOn) }],
    },
    {
      key: 'sa2', store: 'sa2', title: 'Sonic Advance 2', required: false,
      accept: '.gba,.agb,.bin', claims: isSa2,
      read(buffer) {
        if (buffer.byteLength > MAX_GBA_BYTES) throw new RomError('This file is too large to be a Game Boy Advance ROM.');
        useCopy('sa2', buffer, isSa2, 'Sonic Advance 2');
        showExtras();
        return regionOf(codeAt(buffer, 0xAC));
      },
      unload() { dropCopy('sa2'); },
      extras: [
        { label: 'Boost Mode', hint: 'Keep running at top speed', key: 'B', get: () => on.boost, set: turnOn => setExtra('boost', turnOn), auto: true },
        { label: 'Mid-air tricks', hint: 'Flips and dives in the air', keys: 'with E or I (RB on a controller)', key: 'T', get: () => on.tricks, set: turnOn => setExtra('tricks', turnOn), auto: true },
      ],
    },
    {
      key: 'rush', store: 'rush', title: 'Sonic Rush', required: false,
      console: 'Nintendo DS', maxBytes: 512 * 1024 * 1024,   // the largest Nintendo DS cartridge
      accept: '.nds', claims: isRush,
      read(buffer) {
        useCopy('rush', buffer, isRush, 'Sonic Rush');
        showExtras();
        return regionOf(codeAt(buffer, 0x0C));
      },
      unload() { dropCopy('rush'); },
      extras: [{ label: 'Rush boost', hint: 'A burst of speed', keys: 'with Shift or L (X on a controller)', key: 'R', get: () => on.rush, set: turnOn => setExtra('rush', turnOn), auto: true }],
    },
  ],
  onPlay: start,
});
// a setting left on from an earlier visit goes off when its copy isn't kept any more
setup.restored.then(() => {
  for (const [name, needs] of Object.entries(NEEDS)) if (on[name] && !copies[needs]) setExtra(name, false);
  setup.refresh();
});

async function start() {
  // the game's own code (main.c), with its save memory kept in this browser, and the player's other copies the extras
  // read, which its sound on the audio thread reads too
  const optionals = { [SLOT.rush]: copies.rush, [SLOT.sa2]: copies.sa2 };
  game = await loadGame(new URL('./game.wasm', import.meta.url), rom, { save: 'onsoku.save', optionals });
  const video = game.video;
  picker.hidden = true;
  stage.hidden = false;
  showExtras();   // the extras in the game, and its view sized for the room it has now
  const out = screen.getContext('2d', { alpha: false });
  let image = null, pixels = null;
  // the canvas has the frame's size, the view's, which the widescreen view changes
  function sized(width, height) {
    if (image && screen.width === width && screen.height === height) return;
    screen.width = width;
    screen.height = height;
    image = out.createImageData(width, height);
    pixels = new Uint32Array(image.data.buffer);
  }
  sized(SCREEN_W, SCREEN_H);
  // at the console's own rate: each of the display's frames runs the game's frames that are due, then draws
  const clock = createClock(GBA_FRAME_MS);
  clock.reset();
  input.enabled = true;
  requestAnimationFrame(function loop(now) {
    let ran = false;
    for (let n = clock.steps(now); n > 0; n--) {
      input.poll();
      // with an extra on, its button: the Rush boost's key bit, and the trick's, which is R
      const keys = input.gbaKeys() | (on.rush && input.boost ? RUSH_BOOST_KEY : 0) | (on.tricks && input.trick ? KEY.R : 0);
      game.step(keys);
      ran = true;
    }
    if (ran) {
      const frame = video.draw();
      sized(frame.width, frame.height);
      pixels.set(frame.pixels);
      out.putImageData(image, 0, 0);
    }
    requestAnimationFrame(loop);
  });
  screen.focus();
}

// Sonic Advance 3 Dreamport: the player's copy, checked and kept in this browser, then the game a frame at a time, on the Game Boy
// Advance kit (kit/gba/). The game's own code is in C, in main.c, which runs here built to WebAssembly (game.wasm), on
// the kit in C (kit/gba/c/).

import '../../../../kit/gba/canvas.js';
import { createRomSetup } from '../../../../kit/gba/ui/rom-setup.js';
import { createRomStore } from '../../../../kit/gba/rom/store.js';
import { Rom } from '../../../../kit/gba/rom/rom.js';
import { identify, namesGame } from '../../../../kit/gba/rom/identify.js';
import { SCREEN_W, SCREEN_H } from '../../../../kit/gba/video.js';
import { loadGame } from '../../../../kit/gba/c/game.js';
import { createClock, GBA_FRAME_MS } from '../../../../kit/gba/clock.js';
import { createInput } from '../../../../kit/gba/input.js';
import { proof } from '../../../../kit/gba/proof.js';
import { createSettings } from '../../../../kit/gba/ui/settings.js';
import { createTouch } from '../../../../kit/gba/ui/touch.js';

// the game as its cartridge's header names it, and the version the Dreamport is built from
const GAME = { name: 'Sonic Advance 3', title: 'SONICADVANC3', codes: { B3SE: 'USA' }, versions: [{ sha1: '30db467effa5014806d42db57e2299398a51355b' }] };

// the player's buttons: the console's own, the keys that press them, and the controller's buttons by their
// numbers in the standard layout (0 A, 1 B, 4 LB, 5 RB, 8 View, 9 Menu, 12 to 15 the d-pad)
const LAYOUT = {
  buttons: ['up', 'down', 'left', 'right', 'a', 'b', 'l', 'r', 'start', 'select'],
  gba: { up: 'UP', down: 'DOWN', left: 'LEFT', right: 'RIGHT', a: 'A', b: 'B', l: 'L', r: 'R', start: 'START', select: 'SELECT' },
  keys: { ArrowUp: 'up', ArrowDown: 'down', ArrowLeft: 'left', ArrowRight: 'right', KeyZ: 'a', KeyX: 'b', KeyA: 'l', KeyS: 'r', Enter: 'start', Backspace: 'select' },
  pad: { a: [0], b: [1], l: [4], r: [5], select: [8], start: [9], up: [12], down: [13], left: [14], right: [15] },
};

const picker = document.getElementById('picker');
const stage = document.getElementById('stage');
const screen = document.getElementById('screen');
const input = createInput(LAYOUT);
proof?.watch(screen, input);   // for the proof tools: ?proof plays recorded buttons, ?proof=record keeps them
// No dreamportsProof.neverInPlay here: the game plays a start point's own frames from power-on (main.c), so every frame
// it shows is one a player sees
// on touch screens the controller drawn around the game, with the screen sized among its buttons, and the settings,
// with the controls the layout gives
const touch = createTouch(stage, input, { screen, key: 'sonic-advance-3' });
createSettings(stage, input, { touch });
let rom = null;

createRomSetup(picker, {
  brand: 'Sonic Advance 3 Dreamport',
  home: 'https://dreamports.net/dreamports/sonic-advance-3-dreamport/',
  roms: createRomStore('sonic-advance-3'),
  heading: 'Insert cartridge',
  intro: 'Your ROM stays on this device.',
  slots: [{
    key: 'game', store: 'rom', title: GAME.name, required: true, accept: '.gba',
    claims: buffer => namesGame(buffer, GAME.title),
    async read(buffer) {
      const { region, known } = await identify(new Rom(buffer), GAME);
      rom = new Rom(buffer);
      return `${region} · ${known ? 'tested version' : 'untested version'}`;
    },
    unload() { rom = null; },
  }],
  onPlay: start,
});

async function start() {
  // the game's own code (main.c), with its save memory kept in this browser
  const game = await loadGame(new URL('./game.wasm', import.meta.url), rom, { save: 'sonic-advance-3-c-save' }), video = game.video;
  picker.hidden = true;
  stage.hidden = false;
  const out = screen.getContext('2d', { alpha: false });
  screen.width = SCREEN_W;
  screen.height = SCREEN_H;
  const image = out.createImageData(SCREEN_W, SCREEN_H), pixels = new Uint32Array(image.data.buffer);
  // at the console's own rate: each of the display's frames runs the game's frames that are due, then draws
  const clock = createClock(GBA_FRAME_MS);
  clock.reset();
  input.enabled = true;
  requestAnimationFrame(function loop(now) {
    let ran = false;
    for (let n = clock.steps(now); n > 0; n--) {
      input.poll();
      game.step(input.gbaKeys());
      ran = true;
    }
    if (ran) {
      video.drawFrame(pixels);
      out.putImageData(image, 0, 0);
    }
    requestAnimationFrame(loop);
  });
  screen.focus();
}

// The page a quick round of prove plays a Game Boy Advance game in C on, when its C waits for the screen from inside its
// own functions (#2666). It's the game's own C on the kit in C, loaded, pressed, drawn and heard as the game's page does
// it under the proof tools (kit/c/game.js, kit/gba/c/game.js, kit/gba/proof.js). What differs is who puts a waiting
// function away: the module comes without the pass that does it in the game a player gets, as the browser can do it by
// itself (JavaScript Promise Integration, in Chrome since 137). So a frame ends once its promise does. There's no start
// screen and no extra, as every extra is off in a proof.

import '../../kit/gba/canvas.js';
import { openGame } from '../../kit/c/game.js';
import { proof } from '../../kit/gba/proof.js';
import { createClock, GBA_FRAME_MS } from '../../kit/gba/clock.js';
import { createInput } from '../../kit/gba/input.js';

const BUTTONS = ['UP', 'DOWN', 'LEFT', 'RIGHT', 'A', 'B', 'L', 'R', 'START', 'SELECT'];
const LAYOUT = { buttons: BUTTONS.map(name => name.toLowerCase()), gba: Object.fromEntries(BUTTONS.map(name => [name.toLowerCase(), name])), keys: {}, pad: {} };
const MIX_RATE = 65536;   // the rate the console mixes its sound at, in its own 10-bit steps (kit/gba/c/game.js)

// quick-waits.c's two calls: the game waits until it's let go on, and whoever let it go on waits until it waits again
// or ends
let begin = null, goOn = null, back = null, failed = null;
const waits = {
  run: new WebAssembly.Suspending((game, stack) => new Promise((resolve, reject) => {
    [back, failed] = [resolve, reject];
    if (goOn) goOn();
    else begin(game, stack).then(() => { goOn = null; back(); }, error => { goOn = null; failed(error); });
  })),
  wait: new WebAssembly.Suspending(() => new Promise(resolve => {
    goOn = resolve;
    back();
  })),
};
const instantiate = WebAssembly.instantiate;
WebAssembly.instantiate = (code, imports) => instantiate(code, { ...imports, waits });

const bytesOf = async path => {
  const response = await fetch(path);
  if (!response.ok) throw new Error(`The tools' server has no ${path} (${response.status}).`);
  return new Uint8Array(await response.arrayBuffer());
};

/** Starts the game the tools' server holds, with the copy it holds, and resolves once it's ready for its first frame.
 *  `next` says the game's page tells it what each frame's V-blank finds held (input.js nextGbaKeys). */
globalThis.startQuick = async ({ next }) => {
  const screen = document.getElementById('screen'), input = createInput(LAYOUT);
  proof.watch(screen, input);
  const { game } = await openGame('/proof/game.wasm', await bytesOf('/proof/copy'), { save: 'quick' });
  begin = WebAssembly.promising(game.waits_start);
  const step = WebAssembly.promising(game.dp_step), memory = () => game.memory.buffer;

  // the game's start, which may wait for the screen too, and its sound if it has any
  game.dp_sound_output(MIX_RATE, 1);
  await WebAssembly.promising(game.dp_start)();
  const max = game.dp_sound_render_max();
  if (game.dp_sound_running()) {
    proof.listen((left, right) => {
      const at = game.dp_sound_render(left.length) >> 2, samples = new Float32Array(memory());
      left.set(samples.subarray(at, at + left.length));
      right.set(samples.subarray(at + max, at + max + right.length));
    }, MIX_RATE);
  }

  // what prove compares besides the picture and the sound: the video hardware, read only when it's asked for, and the
  // work memory of a game that keeps it at the console's addresses
  const video = {
    get vram() { return new Uint8Array(memory(), game.dp_vram(), 0x18000); },
    get pal() { return new Uint16Array(memory(), game.dp_pal(), 512); },
    get oam() { return new Uint16Array(memory(), game.dp_oam(), 512); },
    get io() { return new Uint16Array(memory(), game.dp_io(), 0x58 >> 1); },
  };
  const held = (address, bytes) => (address + bytes <= memory().byteLength ? new Uint8Array(memory(), address, bytes) : null);

  // a game that stops says why in place of its frame, as one that stops on its own page does to the tools
  let stopped = null;
  const stepped = dreamportsProof.step;
  dreamportsProof.step = async frame => {
    const drawn = await stepped(frame);
    if (stopped) throw stopped;
    return drawn;
  };
  const out = screen.getContext('2d', { alpha: false }), image = out.createImageData(screen.width, screen.height), pixels = new Uint32Array(image.data.buffer);
  const clock = createClock(GBA_FRAME_MS);
  input.enabled = true;
  requestAnimationFrame(function loop(now) {
    if (clock.steps(now)) {
      input.poll();
      if (next) game.dp_vblank_keys(input.nextGbaKeys());
      proof.hold(step(input.gbaKeys()).then(() => {
        pixels.set(new Uint32Array(memory(), game.dp_draw(), pixels.length));
        out.putImageData(image, 0, 0);
        Object.assign(dreamportsProof, { video, memory: held });
      }).catch(error => { stopped = error; }));
    }
    requestAnimationFrame(loop);
  });
  await dreamportsProof.ready;
};

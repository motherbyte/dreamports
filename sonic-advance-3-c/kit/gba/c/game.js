// A game written in C, built to WebAssembly, on the JavaScript kit's page: it hands the game the player's copy, runs
// its frames with the buttons held, and draws them, while the page around it (the start screen, settings, touch
// controller, achievements and the proof tools' part, proof.js) stays the JavaScript kit's. Loading the game and its
// audio thread are what every console's kit in C shares (kit/c/game.js). What it gives back is what a JavaScript game's
// page has: `video`, the video hardware as video.js's (its VRAM, colours, OAM and registers, which the proof tools
// compare with the original's) with `drawFrame`, `step(keys)`, the game's frame, and `sound`, and `game`, what its
// WebAssembly exports, for what is the game's own, such as a link cable between several GBAs on one page.
//
// The game's sound (sound.c) plays as the JavaScript kit's does (sound/audio.js). For a player, the game hands its calls
// over after each frame, and a second copy of the same WebAssembly plays them on an audio thread of its own
// (worklet.js), keeping its own time. A game that runs the console's own sound engine makes no such calls, as its sound
// comes from what it writes to the chip as it runs: the page makes a frame of it after each of the game's frames, and an
// audio thread plays the samples as they come (kit/c/worklet.js). For the proof tools it plays on the page the same
// way, as the console mixes it: 65,536 samples a second, in the console's 10-bit steps, without the gain and the
// filter the speakers get.

import { proof } from '../proof.js';
import { createAudio, openGame } from '../../c/game.js';

const PROOF_RATE = 65536;   // the rate the console mixes its sound at once the sound library has started
const PLAYER_RATE = 48000;  // the rate the page makes a player's sound at, when the game runs the console's own engine
const FRAME_SECONDS = 280896 / 16777216;   // a GBA frame: its CPU cycles at the console's clock
const CALL_WORDS = 5;

/**
 * Loads the game's WebAssembly from `url` and starts it with `rom` (rom/rom.js), its save memory kept in the browser
 * under `save` (save.js), and the words of the page's address in `query`, which gba_start_point reads (a recording's
 * start point under the proof tools, such as ?proof&unlocked=1), and returns { video, step(keys) }. `slot` is
 * which GBA it is on a page with several on one link: a player hears only the first one's sound, and the proof tools
 * every one's (proof.js).
 * `optionals` holds the player's other copies an extra reads, by their slots (kit_optional_read), as Uint8Arrays.
 */
export async function loadGame(url, rom, { save = null, query = globalThis.location?.search ?? '', slot = 0, optionals = null } = {}) {
  const { game, code } = await openGame(url, rom.bytes, { save, query, optionals });
  const memory = game.memory;

  // the views onto the game's memory, made again whenever it grows, which leaves the old ones empty
  let views = null;
  const view = () => {
    if (views?.buffer !== memory.buffer) {
      const buffer = memory.buffer;
      views = {
        buffer,
        vram: new Uint8Array(buffer, game.dp_vram(), 0x18000),
        pal: new Uint16Array(buffer, game.dp_pal(), 512),
        oam: new Uint16Array(buffer, game.dp_oam(), 512),
        io: new Uint16Array(buffer, game.dp_io(), 0x58 >> 1),
      };
    }
    return views;
  };

  const sound = slot === 0 || proof?.mode === 'play' ? createSound(game, code, rom, slot) : SILENT;
  game.dp_start();
  sound.started();
  // the work memory of a game that keeps it at the console's addresses (memory.c): the bytes there now, or null where
  // the game's memory doesn't reach
  const held = (address, bytes) => (address + bytes <= memory.buffer.byteLength ? new Uint8Array(memory.buffer, address, bytes) : null);

  const video = {
    get vram() { return view().vram; },
    get pal() { return view().pal; },
    get oam() { return view().oam; },
    get io() { return view().io; },
    underlay: null,
    /** Draws the frame into `out`, 240 × 160 words as an ImageData holds them. */
    drawFrame(out) {
      out.set(new Uint32Array(memory.buffer, game.dp_draw(), out.length));
      proofSees();
    },
    /** Asks for a view of `width` × `height`, wider or taller than the console's screen for a widescreen view, which
     *  the frames drawn from the next one on have (gba.c dp_view_set). */
    view(width, height) { game.dp_view_set(width, height); },
    /** Draws the frame, and gives its words as an ImageData holds them, with its size: the view's (view). */
    draw() {
      const at = game.dp_draw(), width = game.dp_width(), height = game.dp_height();
      proofSees();
      return { pixels: new Uint32Array(memory.buffer, at, width * height), width, height };
    },
  };
  // with ?proof, what prove compares with the original's (proof.js): the video hardware, and the work memory
  function proofSees() {
    if (!globalThis.dreamportsProof) return;
    dreamportsProof.video = video;
    dreamportsProof.memory = held;
  }
  // `next`, when given, is what the frame's V-blank finds held (input.js nextGbaKeys), for gba_vblank_keys
  // a frame that stops partway through for the link cable goes on with goOn (link.js), with the same buttons
  let buttons = 0;
  const run = () => { game.dp_step(buttons); if (!game.dp_link_waits()) sound.frameDone(); };
  return { game, video, sound, step: (keys, next) => { if (next !== undefined) game.dp_vblank_keys(next); buttons = keys; run(); }, goOn: run };
}

// a game that plays no sound: its calls stay with it, and nothing hears them
const SILENT = { started() {}, frameDone() {}, muted: false, held: false };

// The game's sound: on the page for the proof tools, or for a player as the game makes it (`chosen`, once it has started).
function createSound(game, code, rom, slot) {
  const memory = () => game.memory.buffer;
  if (proof?.mode === 'play') {
    game.dp_sound_output(PROOF_RATE, 1);
    const max = game.dp_sound_render_max();
    return {
      started() {
        if (!game.dp_sound_running()) return;
        proof.listen((left, right) => {
          const at = game.dp_sound_render(left.length) >> 2, samples = new Float32Array(memory());
          left.set(samples.subarray(at, at + left.length));
          right.set(samples.subarray(at + max, at + max + right.length));
        }, PROOF_RATE, undefined, slot);
      },
      frameDone() {},
      muted: false, held: false,
    };
  }

  // the calls the game makes as it starts wait for the page, until it's known which way its sound goes
  game.dp_sound_hand_over(1);
  let chosen = SILENT;
  return {
    started() {
      chosen = game.dp_sound_console() ? samplesOf(game) : callsOf(game, code, rom);
      chosen.started();
    },
    frameDone() { chosen.frameDone(); },
    get muted() { return chosen.muted; },
    set muted(value) { chosen.muted = value; },
    get held() { return chosen.held; },
    set held(value) { chosen.held = value; },
  };
}

// The game's calls, handed over after each frame to a second copy of it on the audio thread (worklet.js).
function callsOf(game, code, rom) {
  const memory = () => game.memory.buffer;
  const audio = createAudio({ module: new URL('./worklet.js', import.meta.url), processor: 'gba-c-sound', first: gain => ({ type: 'start', code, rom: rom.bytes.slice().buffer, gain }) });
  const calls = () => {
    const count = game.dp_sound_taken_count();
    return count ? Array.from(new Int32Array(memory(), game.dp_sound_taken(), count * CALL_WORDS)) : null;
  };
  return {
    /** Once the game has started: its sound starts too, if it has any and the browser plays sound. */
    started() {
      const first = calls();
      if (!game.dp_sound_running() || !globalThis.AudioWorkletNode) return;
      if (first) audio.post({ type: 'calls', calls: first });
      audio.open();
    },
    /** After each of the game's frames: the calls it made go to the audio thread. */
    frameDone() {
      const made = calls();
      if (made && game.dp_sound_running()) audio.post({ type: 'calls', calls: made });
    },
    get muted() { return audio.muted; },
    set muted(value) { audio.muted = value; },
    /** Stops the sound where it is while the game is held (its settings are open), and goes on with it after */
    get held() { return audio.held; },
    set held(value) { audio.held = value; },
  };
}

// The sound of a game that runs the console's own sound engine (sound.c gba_sound_console): made on the page after each
// of its frames, a frame's time of it, as the proof tools hear it, and played on the audio thread as it comes
// (kit/c/worklet.js), louder or muted there.
function samplesOf(game) {
  game.dp_sound_hand_over(0);
  game.dp_sound_taken_count();
  game.dp_sound_output(PLAYER_RATE, 0);
  game.dp_sound_gain(1);
  const max = game.dp_sound_render_max(), step = PLAYER_RATE * FRAME_SECONDS;
  const audio = createAudio({ module: new URL('../../c/worklet.js', import.meta.url), processor: 'dp-c-sound', sampleRate: PLAYER_RATE, first: gain => ({ type: 'start', rate: PLAYER_RATE, gain }) });
  const plays = !!globalThis.AudioWorkletNode;
  let played = 0;
  return {
    /** Once the game has started: its sound starts too, if the browser plays sound. */
    started() { if (plays) audio.open(); },
    /** After each of the game's frames: the samples its time holds go to the audio thread. */
    frameDone() {
      if (!plays) return;
      const count = Math.floor((played + 1) * step) - Math.floor(played * step);
      played++;
      const left = new Float32Array(count), right = new Float32Array(count);
      for (let done = 0; done < count;) {
        const part = Math.min(max, count - done), at = game.dp_sound_render(part) >> 2, samples = new Float32Array(game.memory.buffer);
        left.set(samples.subarray(at, at + part), done);
        right.set(samples.subarray(at + max, at + max + part), done);
        done += part;
      }
      audio.post({ type: 'samples', left, right }, [left.buffer, right.buffer]);
    },
    get muted() { return audio.muted; },
    set muted(value) { audio.muted = value; },
    get held() { return audio.held; },
    set held(value) { audio.held = value; },
  };
}

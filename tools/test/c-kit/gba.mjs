// A Game Boy Advance game in C played two ways, a frame at a time and in the same order: by the kit's program for a
// computer (kit/gba/c/native.c), and as WebAssembly in Node, as the program plays it. Each frame's picture, its sound as
// the proof tools hear it, and, for a game whose memory is at the console's addresses, its work memory after the frame,
// each kept as a SHA-1, as 600 frames of them take hundreds of MB. test:c-kit's checks of the kit both ways
// (both-ways.mjs) and test:same-memory use it.

import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { closeSync, existsSync, openSync, readFileSync, readSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

/** A frame's picture, 240 × 160 words, and the work memory the program writes after it: 256 KB, then 32 KB. */
export const PICTURE = 240 * 160 * 4, MEMORY = 0x40000 + 0x8000;
const sha1 = bytes => createHash('sha1').update(bytes).digest('hex');
/** The samples a frame's time holds, 1097.25 of them, as kit/gba/c/native.c and proof.js count them. */
export const samplesOf = frame => Number((BigInt(frame) + 1n) * 109725n / 100n - BigInt(frame) * 109725n / 100n);
// a sample as kit/gba/c/native.c writes it, in its 10-bit steps, rounded as C rounds it in a float
const step = sample => {
  const v = Math.fround(sample * 512);
  return Math.trunc(Math.fround(v < 0 ? v - 0.5 : v + 0.5));
};
/** Each button as KEYINPUT has it (kit/gba/input.js KEY, a page's file that can't be read outside one). */
export const KEY = { A: 0x1, B: 0x2, SELECT: 0x4, START: 0x8, RIGHT: 0x10, LEFT: 0x20, UP: 0x40, DOWN: 0x80, R: 0x100, L: 0x200 };

/** The module in the file `module` opened in Node with the copy `rom` and the start point's `words`, not started yet: its
 *  exports, and its memory's `bytes(at, n)`. */
export function openPage(module, rom, words = '') {
  const { exports: game } = new WebAssembly.Instance(new WebAssembly.Module(readFileSync(module)), {
    env: new Proxy({}, {
      get: (_, name) => (name === 'kit_no_twin'
        ? address => { throw new Error(`The game called 0x${(address >>> 0).toString(16).toUpperCase().padStart(8, '0')}, which has no code in it yet.`); }
        : () => { throw new Error(`The game called ${String(name)}, which has no code in it yet.`); }),
    }),
    dreamports: { save_read() {}, save_write() {}, unlock() {} },
  });
  const bytes = (at, n) => new Uint8Array(game.memory.buffer, at, n);
  bytes(game.dp_rom(rom.length), rom.length).set(rom);
  const text = new TextEncoder().encode(words);
  bytes(game.dp_start_point(text.length), text.length).set(text);
  return { game, bytes };
}

/**
 * The module in the file `module` as the program for a computer plays it, in Node: the copy `rom` and the start point's
 * `words` given, the sound mixed as the proof tools hear it, then each frame with `keys[f]` held, the buttons the next
 * frame's V-blank finds held said first, then its sound, its picture, and with `memory` the work memory. A call into the
 * page for a function with no C, or for an address with no twin, stops it, naming it as the page does (kit/c/game.js).
 * Gives each frame's SHA-1s and where it stopped, if it did.
 */
export function playPage(module, rom, keys, { words = '', memory = false } = {}) {
  const { game, bytes } = openPage(module, rom, words);
  game.dp_sound_output(65536, 1);
  game.dp_start();
  const hashes = { picture: [], sound: [], memory: [] };
  let stoppedAt = null, why = null, loudest = 0;
  for (let f = 0; f < keys.length; f++) {
    try {
      if (f + 1 < keys.length) game.dp_vblank_keys(keys[f + 1]);
      game.dp_step(keys[f]);
      const count = samplesOf(f), max = game.dp_sound_render_max(), at = game.dp_sound_render(count) / 4, floats = new Float32Array(game.memory.buffer);
      const heard = Buffer.alloc(count * 4);
      for (let i = 0; i < count; i++) {
        for (const side of [0, 1]) {
          const sample = step(floats[at + side * max + i]);
          loudest = Math.max(loudest, Math.abs(sample));
          heard.writeInt16LE(sample, i * 4 + side * 2);
        }
      }
      hashes.sound.push(sha1(heard));
      hashes.picture.push(sha1(bytes(game.dp_draw(), PICTURE)));
      if (memory) hashes.memory.push(sha1(Buffer.concat([bytes(0x02000000, 0x40000), bytes(0x03000000, 0x8000)])));
    } catch (error) {
      stoppedAt = f;
      why = error.message;
      break;
    }
  }
  return { hashes, stoppedAt, why, loudest };
}

// each frame's SHA-1 of a file the program wrote, its frames `size(frame)` bytes each, read a frame at a time, and the
// file removed
function hashesIn(path, size) {
  const hashes = [];
  if (!existsSync(path)) return hashes;
  const file = openSync(path, 'r'), total = statSync(path).size;
  for (let at = 0, f = 0; at < total; f++) {
    const bytes = Buffer.alloc(Math.min(size(f), total - at));
    readSync(file, bytes, 0, bytes.length, at);
    hashes.push(sha1(bytes));
    at += bytes.length;
  }
  closeSync(file);
  rmSync(path, { force: true });
  return hashes;
}

/**
 * The kit's program for a computer, `program`, played with the copy in the file `copy`, each frame's buttons `keys`
 * and the start point's `words`, its files in `work` named after `name`; with `memory`, the work memory too, which only
 * a game built from its module has. Gives each frame's SHA-1s, how it ended and what it said.
 */
export function playProgram(program, copy, keys, { work, name, words = '', memory = false }) {
  writeFileSync(join(work, `${name}-buttons`), `${keys.join('\n')}\n`);
  const out = join(work, `${name}.out`), heard = join(work, `${name}.sound`), kept = join(work, `${name}.memory`);
  rmSync(`${out}.sav`, { force: true });
  const ran = spawnSync(program, [copy, join(work, `${name}-buttons`), out, words, heard, ...(memory ? [kept] : [])], { encoding: 'utf8' });
  const hashes = { picture: hashesIn(out, () => PICTURE), sound: hashesIn(heard, f => samplesOf(f) * 4), memory: hashesIn(kept, () => MEMORY) };
  return { status: ran.status, frames: hashes.picture.length, said: `${ran.stdout}${ran.stderr}`.trim(), hashes };
}

/** The first frame where two plays differ, for each of picture, sound and memory, or null where none does. */
export function firstDifferences(ours, theirs) {
  const first = {};
  for (const part of ['picture', 'sound', 'memory']) {
    const a = ours.hashes[part], b = theirs.hashes[part];
    let f = 0;
    while (f < a.length && f < b.length && a[f] === b[f]) f++;
    first[part] = f === a.length && f === b.length ? null : f;
  }
  return first;
}

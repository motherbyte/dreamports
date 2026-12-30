// npm run test:c-kit: tries the Game Boy Advance kit in C (kit/gba/c/) against the JavaScript kit it was written from,
// and the base every console's kit in C shares (kit/c/) on a console with no kit of its own.
// It draws hundreds of made-up scenes, every mode, layer, window, colour effect and kind of sprite, with H-blanks that
// change registers and colours between lines, with the C as WebAssembly and built for this computer, and with
// kit/gba/video.js, and a line at a time as a game on the console's clock draws it, and fails on any pixel that
// differs. Then it builds a new game's starting point in C and runs it
// with a made-up cartridge (made-up-game.mjs), built for this computer and in a real browser, where the proof tools
// play it a frame at a time as they play the JavaScript starting point, and fails on any frame whose picture or video
// hardware differs. It checks that a game in C reads a recording's start point, the words of the page's address, as
// the page's URLSearchParams and Number read them. It needs nothing from any game and no account, so it runs on any
// pull request. Last it builds a game for the made-up console (made-up-game.c) and the starting point there, the Game
// Boy Advance kit's own test games, and on the NES kit in C the made-up NES program's Dreamport (made-up-nes.c) and the
// NES's starting point, for this computer and as WebAssembly, and fails on any frame or sound sample that differs
// between the two (c-kit/both-ways.mjs).

import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { LOCAL, gameFolder } from '../lib/paths.mjs';
import { serveRepository } from '../lib/server.mjs';
import { openChrome, until } from '../lib/chrome.mjs';
import { openDreamport } from '../lib/dreamport.mjs';
import { startingFiles } from '../lib/new-game.mjs';
import { createVideo, color555 } from '../../kit/gba/video.js';
import { C_BASE, buildGame, buildNative, buildWasm, cKit } from '../lib/c.mjs';
import { SEED, bothWaysChecks, random } from './c-kit/both-ways.mjs';
import { linkChecks } from './c-kit/link.mjs';
import { madeUpGame } from './made-up-game.mjs';
import { madeUpSongs, playBoth, randomCall, randomTimedCall, SONIC_ADVANCE_TIMING } from './c-kit/songs.mjs';
import { copyOf } from '../lib/copies.mjs';
import { Rom } from '../../kit/gba/rom/rom.js';

const SCENES = Number(process.env.SCENES || 400);
const W = 240, H = 160, IO_BYTES = 0x58;
const HERE = fileURLToPath(new URL('./c-kit/', import.meta.url));
// the Game Boy Advance's kit in C, on the base every console's shares
const GBA = cKit('gba'), C_KIT = GBA.folders[1], KIT_SOURCES = GBA.sources;
const exe = name => join(work, process.platform === 'win32' ? `${name}.exe` : name);
const work = join(LOCAL, 'tmp', 'c-kit');
rmSync(work, { recursive: true, force: true });
mkdirSync(work, { recursive: true });

const failures = [];
const check = (ok, what) => {
  console.log(`  ${ok ? 'ok' : 'FAILED'}: ${what}`);
  if (!ok) failures.push(what);
};

// a scene as video.c's test reads it (c-kit/scene.c), and as video.js is given it
function makeScene(r, n) {
  const io = new Uint16Array(IO_BYTES >> 1), pal = new Uint16Array(512), oam = new Uint16Array(512), vram = new Uint8Array(0x18000);
  const reg = (at, value) => { io[at >> 1] = value & 0xFFFF; };
  const any = () => r.int(0x10000);
  const mode = r.pick([0, 0, 0, 1, 1, 2, 2, 4, 3, 5]);
  // the layers on, the sprites mostly on, the windows now and then, and now and then a forced blank
  let dispcnt = mode | (r.int(16) << 8) | (r.chance(0.85) ? 0x1000 : 0) | (r.chance(0.5) ? 0x40 : 0) | (r.chance(0.2) ? 0x20 : 0)
    | (r.chance(0.5) ? 0x10 : 0) | (r.chance(0.3) ? 0x2000 : 0) | (r.chance(0.3) ? 0x4000 : 0) | (r.chance(0.05) ? 0x8000 : 0);
  if (r.chance(0.02)) dispcnt |= 0x80;
  reg(0x00, dispcnt);
  for (let b = 0; b < 4; b++) reg(0x08 + b * 2, any());
  for (let k = 0x10; k < 0x20; k += 2) reg(k, r.chance(0.3) ? r.int(16) : any());
  for (const base of [0x20, 0x30]) {
    // rotations near none, or anything
    const near = r.chance(0.6);
    const p = () => near ? (r.int(64) - 32) & 0xFFFF : any();
    reg(base, near ? 256 + r.int(128) - 64 : any()); reg(base + 2, p()); reg(base + 4, p()); reg(base + 6, near ? 256 + r.int(128) - 64 : any());
    // reference points mostly near the screen, where a picture shows, else anywhere
    for (const k of [8, 12]) {
      const point = r.chance(0.7) ? (r.int(384) - 64) * 256 + r.int(256) : r.int(0x10000000);
      reg(base + k, point & 0xFFFF); reg(base + k + 2, (point >>> 16) & 0xFFFF);
    }
  }
  for (let k = 0x40; k < 0x48; k += 2) reg(k, r.chance(0.7) ? (r.int(256) << 8) | r.int(256) : any());
  reg(0x48, any()); reg(0x4A, any()); reg(0x4C, any());
  reg(0x50, any()); reg(0x52, r.chance(0.1) ? 0x0010 : r.chance(0.7) ? (r.int(17) << 8) | r.int(17) : any()); reg(0x54, r.int(32));
  for (let i = 0; i < 512; i++) pal[i] = any() & 0x7FFF | (r.chance(0.1) ? 0x8000 : 0);
  // sprites mostly where they show, some of them rotated, with rotations near none or anything
  for (let i = 0; i < 128; i++) {
    const y = r.chance(0.8) ? r.int(176) : r.int(256), x = r.chance(0.8) ? (r.int(300) - 40) & 0x1FF : r.int(512);
    const affine = r.chance(0.3), double = affine && r.chance(0.4), hidden = !affine && r.chance(0.1);
    const a = y | (affine ? 0x100 : 0) | (double || hidden ? 0x200 : 0) | (r.pick([0, 0, 0, 1, 1, 2, 3]) << 10) | (r.chance(0.1) ? 0x1000 : 0)
      | (r.chance(0.3) ? 0x2000 : 0) | (r.int(4) << 14);
    const b = x | (affine ? r.int(32) << 9 : (r.int(4) << 12)) | (r.int(4) << 14);
    oam[i * 4] = a; oam[i * 4 + 1] = b; oam[i * 4 + 2] = any();
    oam[i * 4 + 3] = r.chance(0.6) ? (256 + r.int(256) - 128) & 0xFFFF : any();
  }
  // VRAM with clear pixels among the rest, as a scene's tiles have them
  const clear = r.next() * 0.6;
  for (let i = 0; i < vram.length; i++) vram[i] = r.chance(clear) ? 0 : r.int(256);
  // the H-blanks' writes: scrolls, rotations, windows, effects and colours, on lines anywhere
  const writes = [];
  const count = r.chance(0.3) ? 0 : r.int(60);
  for (let i = 0; i < count; i++) {
    const line = r.int(H);
    if (r.chance(0.2)) writes.push({ line, colour: true, at: r.int(512), value: any() & 0x7FFF });
    else writes.push({ line, colour: false, at: r.pick([0x00, 0x08, 0x0A, 0x0C, 0x0E, 0x10, 0x12, 0x14, 0x16, 0x18, 0x1A, 0x1C, 0x1E, 0x20, 0x22, 0x24, 0x26, 0x28, 0x2A, 0x2C, 0x2E, 0x30, 0x36, 0x38, 0x3A, 0x40, 0x42, 0x44, 0x46, 0x48, 0x4A, 0x50, 0x52, 0x54]), value: any() });
  }
  const underlay = r.chance(0.1) ? Uint32Array.from({ length: W * H }, () => r.int(0x1000000) | 0xFF000000) : null;
  return { n, io, pal, oam, vram, writes, underlay };
}

function sceneBytes(s) {
  const head = IO_BYTES + 1024 + 1024 + 0x18000, writes = 4 + s.writes.length * 6;
  const padded = (head + writes + 3) & ~3, size = padded + 4 + (s.underlay ? W * H * 4 : 0);
  const out = Buffer.alloc(size);
  Buffer.from(s.io.buffer).copy(out, 0);
  Buffer.from(s.pal.buffer).copy(out, IO_BYTES);
  Buffer.from(s.oam.buffer).copy(out, IO_BYTES + 1024);
  Buffer.from(s.vram.buffer).copy(out, IO_BYTES + 2048);
  out.writeUInt32LE(s.writes.length, head);
  s.writes.forEach((w, i) => {
    const at = head + 4 + i * 6;
    out[at] = w.line; out[at + 1] = w.colour ? 1 : 0; out.writeUInt16LE(w.at, at + 2); out.writeUInt16LE(w.value, at + 4);
  });
  out[padded] = s.underlay ? 1 : 0;
  if (s.underlay) Buffer.from(s.underlay.buffer).copy(out, padded + 4);
  return out;
}

// what video.js draws of a scene
function drawJs(s) {
  const video = createVideo();
  for (let at = 0; at < IO_BYTES; at += 2) video.write(at, s.io[at >> 1]);
  video.pal.set(s.pal); video.oam.set(s.oam); video.vram.set(s.vram);
  video.underlay = s.underlay;
  const out = new Uint32Array(W * H);
  video.drawFrame(out, y => {
    let colours = false;
    for (const w of s.writes) {
      if (w.line !== y) continue;
      if (w.colour) { video.pal[w.at] = w.value; colours = true; } else video.write(w.at, w.value);
    }
    if (colours) video.updateColors();
  });
  return out;
}

// the first scene each way of drawing it differs on, and where
function compare(what, frames, expected) {
  for (let n = 0; n < expected.length; n++) {
    const ours = frames(n), theirs = expected[n];
    let differ = 0, first = -1;
    for (let i = 0; i < W * H; i++) if (ours[i] !== theirs[i]) { differ++; if (first < 0) first = i; }
    if (differ) {
      check(false, `${what}: scene ${n} differs at ${differ} pixel${differ > 1 ? 's' : ''}, first at x ${first % W}, y ${Math.floor(first / W)} (0x${(ours[first] >>> 0).toString(16)} for 0x${(theirs[first] >>> 0).toString(16)}); SEED=${SEED} SCENES=${n + 1} draws it`);
      return;
    }
  }
  check(true, `${what}: all ${expected.length} scenes drawn exactly as video.js draws them`);
}

console.log('The C kit\'s drawing');
const r = random(SEED);
const scenes = Array.from({ length: SCENES }, (_, n) => makeScene(r, n));
const expected = scenes.map(drawJs);
const file = join(work, 'scenes.bin');
writeFileSync(file, Buffer.concat(scenes.map(sceneBytes)));

// built for this computer
const native = buildNative([join(HERE, 'scene.c'), join(C_KIT, 'video.c')], exe('scene'), GBA);
execFileSync(native, [file, join(work, 'native.out')]);
const nativeFrames = readFileSync(join(work, 'native.out'));
compare('built for this computer', n => new Uint32Array(nativeFrames.buffer, nativeFrames.byteOffset + n * W * H * 4, W * H), expected);

// as WebAssembly
const wasm = await buildWasm([join(HERE, 'scene.c'), join(C_KIT, 'video.c'), join(C_BASE, 'libc.c')], join(work, 'scene.wasm'), GBA);
const { instance } = await WebAssembly.instantiate(readFileSync(wasm), {});
const memory = instance.exports.memory;
const input = instance.exports.input();
const bytes = scenes.map(sceneBytes);
const wasmFrames = bytes.map(b => {
  new Uint8Array(memory.buffer, input, b.length).set(b);
  return new Uint32Array(memory.buffer, instance.exports.draw(), W * H).slice();
});
compare('as WebAssembly', n => wasmFrames[n], expected);
// a line at a time, as a game on the console's clock draws each when its time reaches it, each line's writes made by
// the game after it: the same picture
const lineFrames = bytes.map(b => {
  new Uint8Array(memory.buffer, input, b.length).set(b);
  return new Uint32Array(memory.buffer, instance.exports.drawLines(), W * H).slice();
});
compare('a line at a time, as WebAssembly', n => lineFrames[n], expected);

// widescreen view: 60 scenes across multiple sizes, window shapes, layer edge/wrap rules, margin sprites and H-blank scroll deltas
const WIDE_SCENES = Number(process.env.WIDE_SCENES || 60);
const WIDE_SIZES = [[480, 270], [368, 208], [320, 180], [288, 160], [240, 208]];
const NO_TRUE_SCROLL = -0x80000000;
function makeWideScene(rn, n) {
  const base = makeScene(rn, n);
  const [w, h] = WIDE_SIZES[n % WIDE_SIZES.length];
  const ioTrueInit = new Int32Array(IO_BYTES >> 1).fill(NO_TRUE_SCROLL);
  for (let k = 0x10; k < 0x20; k += 2) {
    if (rn.chance(0.5)) {
      const tv = rn.int(800) - 400;
      ioTrueInit[k >> 1] = tv;
      base.io[k >> 1] = tv & 0x1FF;
    }
  }
  const axis = () => {
    const once = rn.chance(0.5), hasBox = once && rn.chance(0.5);
    const box = hasBox ? [rn.int(128), 128 + rn.int(128)] : null;
    const edge = once && rn.chance(0.5);
    return { once, ...(box ? { box } : {}), edge };
  };
  const layers = [0, 1, 2, 3].map(() => ({ x: axis(), y: axis() }));
  const winShapes = [0, 1].map(() => (rn.chance(0.35) ? {
    l0: rn.int(120) - 40, ls: rn.int(3) - 1, r0: 140 + rn.int(120), rs: rn.int(3) - 1,
  } : null));
  const wsCount = rn.int(7);
  const wideSprites = Array.from({ length: wsCount }, () => {
    const affine = rn.chance(0.35), dbl = affine && rn.chance(0.4), hidden = !affine && rn.chance(0.15);
    const a = (rn.int(256)) | (affine ? 0x100 : 0) | (dbl || hidden ? 0x200 : 0) | (rn.pick([0, 0, 1, 2]) << 10) | (rn.chance(0.3) ? 0x2000 : 0) | (rn.int(4) << 14);
    const b = (rn.int(512)) | (affine ? rn.int(32) << 9 : (rn.int(4) << 12)) | (rn.int(4) << 14);
    const c = rn.int(0x10000);
    return { a, b, c, trueX: rn.int(440) - 80, trueY: rn.int(240) - 40 };
  });
  const trueWrites = Array.from({ length: rn.chance(0.3) ? 0 : rn.int(12) }, () => {
    const tv = rn.int(800) - 400;
    return { line: rn.int(H), reg: rn.pick([0x10, 0x12, 0x14, 0x16, 0x18, 0x1A, 0x1C, 0x1E]), trueVal: tv, val: tv & 0x1FF };
  });
  return { ...base, w, h, ioTrueInit, layers, winShapes, wideSprites, trueWrites };
}
function wideSceneBytes(s) {
  const baseBuf = sceneBytes(s);
  const head = 8 + (IO_BYTES >> 1) * 4 + 4 * 40 + 2 * 20 + 4 + s.wideSprites.length * 16 + 4 + s.trueWrites.length * 12;
  const out = Buffer.alloc(head + baseBuf.length);
  let p = 0;
  out.writeInt32LE(s.w, p); out.writeInt32LE(s.h, p + 4); p += 8;
  for (let i = 0; i < (IO_BYTES >> 1); i++) { out.writeInt32LE(s.ioTrueInit[i], p); p += 4; }
  for (const l of s.layers) {
    for (const ax of [l.x, l.y]) {
      out.writeInt32LE(ax.once ? 1 : 0, p);
      out.writeInt32LE(ax.box ? 1 : 0, p + 4);
      out.writeInt32LE(ax.box ? ax.box[0] : 0, p + 8);
      out.writeInt32LE(ax.box ? ax.box[1] : 0, p + 12);
      out.writeInt32LE(ax.edge ? 1 : 0, p + 16);
      p += 20;
    }
  }
  for (const sh of s.winShapes) {
    out.writeInt32LE(sh ? 1 : 0, p);
    out.writeInt32LE(sh ? sh.l0 : 0, p + 4);
    out.writeInt32LE(sh ? sh.ls : 0, p + 8);
    out.writeInt32LE(sh ? sh.r0 : 0, p + 12);
    out.writeInt32LE(sh ? sh.rs : 0, p + 16);
    p += 20;
  }
  out.writeUInt32LE(s.wideSprites.length, p); p += 4;
  for (const sp of s.wideSprites) {
    out.writeUInt16LE(sp.a, p); out.writeUInt16LE(sp.b, p + 2); out.writeUInt16LE(sp.c, p + 4); out.writeUInt16LE(0, p + 6);
    out.writeInt32LE(sp.trueX, p + 8); out.writeInt32LE(sp.trueY, p + 12);
    p += 16;
  }
  out.writeUInt32LE(s.trueWrites.length, p); p += 4;
  for (const tw of s.trueWrites) {
    out.writeUInt16LE(tw.line, p); out.writeUInt16LE(tw.reg, p + 2);
    out.writeInt32LE(tw.trueVal, p + 4); out.writeUInt16LE(tw.val, p + 8); out.writeUInt16LE(0, p + 10);
    p += 12;
  }
  baseBuf.copy(out, p);
  return out;
}
function drawJsWide(s) {
  const video = createVideo();
  for (let at = 0; at < IO_BYTES; at += 2) {
    const tv = s.ioTrueInit[at >> 1];
    video.write(at, s.io[at >> 1], tv === NO_TRUE_SCROLL ? NaN : tv);
  }
  video.pal.set(s.pal); video.oam.set(s.oam); video.vram.set(s.vram);
  video.underlay = s.underlay;
  const wide = {
    w: s.w, h: s.h, layers: s.layers, sprites: s.wideSprites,
    windows: s.winShapes.map(sh => (sh ? { left: y => sh.l0 + sh.ls * y, right: y => sh.r0 + sh.rs * y } : null)),
  };
  const out = new Uint32Array(s.w * s.h);
  video.drawFrame(out, y => {
    let colours = false;
    for (const w of s.writes) {
      if (w.line !== y) continue;
      if (w.colour) { video.pal[w.at] = w.value; colours = true; } else video.write(w.at, w.value);
    }
    for (const tw of s.trueWrites) {
      if (tw.line !== y) continue;
      video.write(tw.reg, tw.val, tw.trueVal);
    }
    if (colours) video.updateColors();
  }, wide);
  return out;
}
const wideScenes = Array.from({ length: WIDE_SCENES }, (_, n) => makeWideScene(r, n));
const expectedWide = wideScenes.map(drawJsWide);
const wideBytes = wideScenes.map(wideSceneBytes);
const wideFile = join(work, 'wide-scenes.bin');
writeFileSync(wideFile, Buffer.concat(wideBytes));
execFileSync(native, ['--wide', wideFile, join(work, 'native-wide.out')]);
const nativeWideBuf = readFileSync(join(work, 'native-wide.out'));
function compareWide(what, frames) {
  let offset = 0;
  for (let n = 0; n < wideScenes.length; n++) {
    const s = wideScenes[n], total = s.w * s.h;
    const ours = frames(n, offset, total), theirs = expectedWide[n];
    offset += total * 4;
    let differ = 0, first = -1;
    for (let i = 0; i < total; i++) if (ours[i] !== theirs[i]) { differ++; if (first < 0) first = i; }
    if (differ) {
      check(false, `${what}: wide scene ${n} (${s.w}x${s.h}) differs at ${differ} pixel${differ > 1 ? 's' : ''}, first at x ${first % s.w}, y ${Math.floor(first / s.w)} (0x${(ours[first] >>> 0).toString(16)} for 0x${(theirs[first] >>> 0).toString(16)})`);
      return;
    }
  }
  check(true, `${what}: all ${wideScenes.length} wideview scenes drawn exactly as video.js draws them`);
}
compareWide('wideview built for this computer', (n, off, total) => new Uint32Array(nativeWideBuf.buffer, nativeWideBuf.byteOffset + off, total));
// the original screen put at a corner of the view, not its middle (GbaWideView.placed): its own pixels are the same
// wherever it sits, and a view that asks for its middle is the view that asks for nothing
for (const [what, at] of [['its top left corner', () => [0, 0]], ['its bottom right corner', () => [9999, 9999]], ['its middle', s => [(s.w - W) >> 1, (s.h - H) >> 1]]]) {
  let offset = 0, wrong = null;
  for (let n = 0; n < wideScenes.length && !wrong; n++) {
    const s = wideScenes[n], total = s.w * s.h, [ax, ay] = at(s);
    const one = join(work, 'wide-one.bin');
    writeFileSync(one, wideBytes[n]);
    execFileSync(native, ['--wide', '--at', String(ax), String(ay), one, join(work, 'native-wide-at.out')]);
    const placedBuf = readFileSync(join(work, 'native-wide-at.out'));
    const placed = new Uint32Array(placedBuf.buffer, placedBuf.byteOffset, total);
    const middle = new Uint32Array(nativeWideBuf.buffer, nativeWideBuf.byteOffset + offset, total);
    offset += total * 4;
    const mx = (s.w - W) >> 1, my = (s.h - H) >> 1, px = Math.min(ax, s.w - W), py = Math.min(ay, s.h - H);
    for (let y = 0; y < H && !wrong; y++) for (let x = 0; x < W; x++) {
      if (placed[(y + py) * s.w + x + px] !== middle[(y + my) * s.w + x + mx]) { wrong = `scene ${n} (${s.w}x${s.h}) at x ${x}, y ${y}`; break; }
    }
    if (!wrong && px === mx && py === my) for (let i = 0; i < total; i++) if (placed[i] !== middle[i]) { wrong = `scene ${n} (${s.w}x${s.h}) at word ${i}`; break; }
  }
  check(!wrong, wrong ? `wideview with the original screen at ${what}: its pixels differ in ${wrong}` : `wideview with the original screen at ${what}: its own pixels are the same in all ${wideScenes.length} scenes`);
}
const wasmWideFrames = wideBytes.map((b, n) => {
  new Uint8Array(memory.buffer, input, b.length).set(b);
  return new Uint32Array(memory.buffer, instance.exports.drawWide(), wideScenes[n].w * wideScenes[n].h).slice();
});
compareWide('wideview as WebAssembly', n => wasmWideFrames[n]);
const wasmWideLineFrames = wideBytes.map((b, n) => {
  new Uint8Array(memory.buffer, input, b.length).set(b);
  return new Uint32Array(memory.buffer, instance.exports.drawWideLines(), wideScenes[n].w * wideScenes[n].h).slice();
});
compareWide('wideview a line at a time, as WebAssembly', n => wasmWideLineFrames[n]);

// the sound: the C engine and the JavaScript one play the same songs with the same calls, a frame at a time, and every
// sample of the console's mix has to be the same. Made-up songs on every pull request, and with a copy of a game here
// whose sound the kit plays, every one of its songs, its copy read where it is and nothing from it kept
console.log('\nThe C kit\'s sound');
const soundModule = new WebAssembly.Module(readFileSync(await buildWasm([join(HERE, 'sound.c'), ...KIT_SOURCES], join(work, 'sound.wasm'), GBA)));
const withCopy = bytes => {
  const nothing = () => {};
  const { exports } = new WebAssembly.Instance(soundModule, { dreamports: { save_read: nothing, save_write: nothing, unlock: nothing } });
  // room for the copy first, as making it grows the memory, which leaves an earlier view of it empty
  const at = exports.dp_rom(bytes.length);
  new Uint8Array(exports.memory.buffer, at, bytes.length).set(bytes);
  return exports;
};
const SONG_RUNS = Number(process.env.SONG_RUNS || 8), SONG_FRAMES = 900;
const playEach = (bytes, layout, frames, what) => {
  for (let n = 0; n < layout.songs; n++) {
    const at = playBoth(bytes, layout, withCopy(bytes), frames, f => (f === 0 ? [['songStart', n]] : []));
    if (at >= 0) { check(false, `${what}: song ${n} sounds different from frame ${at}`); return; }
  }
  check(true, `${what}: each of its ${layout.songs} songs, ${frames} frames of it, sounds the same to the sample`);
};
const playWithCalls = (bytes, layout, runs, what) => {
  for (let k = 0; k < runs; k++) {
    const r = random(SEED + 200 + k);
    const at = playBoth(bytes, layout, withCopy(bytes), SONG_FRAMES, f => (f === 0 ? [['songStart', k % layout.songs]] : r.chance(0.06) ? [randomCall(r, layout)] : []));
    if (at >= 0) { check(false, `${what}: with a game's calls, run ${k} sounds different from frame ${at}`); return; }
  }
  check(true, `${what}: ${runs} runs of ${SONG_FRAMES} frames with a game's calls between them sound the same to the sample`);
};
// as Sonic Advance's version of the library, with its squares' writes on the original's cycles (#1240): the calls that
// move SoundMain late and turn the H-blank DMA on come among the others
const playTimed = (bytes, layout, runs, what) => {
  for (let k = 0; k < runs; k++) {
    const r = random(SEED + 300 + k);
    const at = playBoth(bytes, layout, withCopy(bytes), SONG_FRAMES, f => (f === 0 ? [['songStart', k % layout.songs]] : r.chance(0.1) ? [randomTimedCall(r, layout)] : []), SONIC_ADVANCE_TIMING);
    if (at >= 0) { check(false, `${what}: timed as Sonic Advance's, run ${k} sounds different from frame ${at}`); return; }
  }
  check(true, `${what}: ${runs} runs of ${SONG_FRAMES} frames timed as Sonic Advance's sound the same to the sample`);
};
for (let k = 0; k < SONG_RUNS; k++) {
  const { rom: songs, layout } = madeUpSongs(random(SEED + 100 + k));
  const bytes = new Uint8Array(songs);
  const at = playBoth(bytes, layout, withCopy(bytes), SONG_FRAMES, f => (f === 0 ? [['songStart', k % layout.songs]] : []));
  if (at >= 0) { check(false, `made-up songs, cartridge ${k}: sounds different from frame ${at}`); break; }
  if (k === SONG_RUNS - 1) check(true, `made-up songs: ${SONG_RUNS} cartridges of them, ${SONG_FRAMES} frames each, sound the same to the sample`);
}
{
  const { rom: songs, layout } = madeUpSongs(random(SEED + 99));
  const bytes = new Uint8Array(songs);
  playEach(bytes, layout, 600, 'made-up songs');
  playWithCalls(bytes, layout, SONG_RUNS, 'made-up songs');
  playTimed(bytes, layout, SONG_RUNS, 'made-up songs');
}
// the games whose sound layout the test knows, with the copy their proof uses
const GAMES_WITH_SOUND = {
  'sonic-advance': { sha1: 'd842afa7dd1e84de08addb94a51506f1bcafd551', async layout(rom) {
    const sound = await import('../../games/sonic-advance/src/rom/sound.js');
    return sound.soundLayout(rom, sound.findMusicPlayers(rom));
  } },
};
for (const [game, { sha1, layout: layoutOf }] of Object.entries(GAMES_WITH_SOUND)) {
  const copy = copyOf(game, sha1);
  if (!copy) { console.log(`  (no copy of ${game} here: its songs aren't tried)`); continue; }
  const bytes = new Uint8Array(readFileSync(copy.path));
  const layout = await layoutOf(new Rom(bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.length)));
  playEach(bytes, layout, Number(process.env.COPY_FRAMES || 240), game);
  playWithCalls(bytes, layout, SONG_RUNS, game);
  playTimed(bytes, layout, SONG_RUNS, game);
}

// a new game's starting point in JavaScript, and its version in C in the game's c/, with a second game in C that keeps
// a save, in folders of their own that the test removes after
console.log('A new game\'s starting point in C');
const JS_GAME = 'made-up-game', C_GAME = 'made-up-game/c', SAVES = 'made-up-saves/c', START = 'made-up-start/c';
const FOLDERS = [JS_GAME, 'made-up-saves', 'made-up-start'];
for (const game of FOLDERS) {
  if (existsSync(gameFolder(game))) throw new Error(`games/${game}/ is already there, and this test makes and removes a folder of that name.`);
}
// as big as a real cartridge, as a copy that makes the game's memory grow is what a real game has
const { rom, sha1 } = madeUpGame({ size: 8 << 20 });
const original = { console: 'gba', name: 'Made Up Game (USA)', title: 'MADE UP GAME', code: 'MADE', sha1 };
const copy = join(work, 'made-up.gba');
writeFileSync(copy, rom);
// the buttons held at each frame, by their names in the starting point's layout and as KEYINPUT's bits
const NAMES = ['up', 'down', 'left', 'right', 'a', 'b', 'l', 'r', 'start', 'select'];
const BITS = { a: 0x1, b: 0x2, select: 0x4, start: 0x8, right: 0x10, left: 0x20, up: 0x40, down: 0x80, r: 0x100, l: 0x200 };
const presses = random(SEED + 1);
const frames = Array.from({ length: 240 }, () => presses.chance(0.4) ? [] : NAMES.filter(() => presses.chance(0.2)));
const BLUE = color555(0x7C00), GREEN = color555(0x03E0);
// a start point with every kind of word: numbers of each kind, words with no value or none at all, the same word twice,
// and + and %XX to decode. c-kit/start.c shows what it reads of NUMBERS and WORDS, and readsStart checks it.
const START_POINT = 'proof&unlocked=1&level=-3&name=a%20b+c%C3%A9&x=0x1F&d=5&d=6&f=2.9&bad=abc&e=1.5e2&big=5000000000&small=-7.9e-1&empty=&sp=+7+&o=0o17&b=0b101&&pct=%zz%4';
const NUMBERS = ['unlocked', 'level', 'x', 'd', 'f', 'bad', 'e', 'big', 'small', 'missing', 'empty', 'proof', 'sp', 'o', 'b'];
const WORDS = ['name', 'proof', 'empty', 'pct', 'missing'];
function readsStart(frame) {
  const params = new URLSearchParams(START_POINT), want = [];
  for (const name of NUMBERS) {
    const value = params.has(name) ? Number(params.get(name)) | 0 : 0x1234;
    want.push(value & 0x7FFF, (value >>> 15) & 0x7FFF, value >>> 30);
  }
  for (const name of WORDS) {
    if (!params.has(name)) { want.push(0x7FFF); continue; }
    const bytes = new TextEncoder().encode(params.get(name));
    want.push(bytes.length, ...bytes);
  }
  const wrong = want.findIndex((c, i) => (frame[i] >>> 0) !== ((color555(c) | 0xFF000000) >>> 0));
  if (wrong >= 0) console.log(`    pixel ${wrong} shows 0x${(frame[wrong] >>> 0).toString(16)} for 0x${((color555(want[wrong]) | 0xFF000000) >>> 0).toString(16)}`);
  return wrong < 0;
}

let server = null, page = null;
try {
  for (const [game, language] of [[JS_GAME, 'js'], [C_GAME, 'c'], [SAVES, 'c'], [START, 'c']]) {
    // the game's proof/original.json, which says its console, and so the kit in C it's built on
    mkdirSync(join(gameFolder(game.split('/')[0]), 'proof'), { recursive: true });
    writeFileSync(join(gameFolder(game.split('/')[0]), 'proof', 'original.json'), JSON.stringify(original));
    for (const [path, text] of Object.entries(startingFiles(game.split('/')[0], original, { language }))) {
      mkdirSync(dirname(join(gameFolder(game), path)), { recursive: true });
      writeFileSync(join(gameFolder(game), path), text);
    }
  }
  await buildGame(gameFolder(C_GAME));
  check(true, 'it builds to WebAssembly');
  // a game that counts its starts in its save memory
  writeFileSync(join(gameFolder(SAVES), 'src', 'main.c'), readFileSync(join(HERE, 'saves.c')));
  await buildGame(gameFolder(SAVES));
  // a game that shows the start point it reads (c-kit/start.c)
  writeFileSync(join(gameFolder(START), 'src', 'main.c'), readFileSync(join(HERE, 'start.c')));
  await buildGame(gameFolder(START));
  const red = count => color555(count) & 0xFF;

  // built for this computer: the backdrop blue, and green while a button is held
  const program = buildNative([join(gameFolder(C_GAME), 'src', 'main.c'), ...GBA.native], exe('game'), GBA);
  writeFileSync(join(work, 'buttons'), frames.map(held => held.reduce((bits, b) => bits | BITS[b], 0)).join('\n') + '\n');
  execFileSync(program, [copy, join(work, 'buttons'), join(work, 'game.out')]);
  const out = readFileSync(join(work, 'game.out'));
  const wrong = frames.findIndex((held, n) => {
    const words = new Uint32Array(out.buffer, out.byteOffset + n * W * H * 4, W * H), want = (held.length ? GREEN : BLUE) | 0xFF000000;
    return words.some(w => (w >>> 0) !== (want >>> 0));
  });
  check(out.length === frames.length * W * H * 4 && wrong < 0, `built for this computer, it plays all ${frames.length} frames as it should${wrong < 0 ? '' : `, but not frame ${wrong}`}`);

  const counter = buildNative([join(gameFolder(SAVES), 'src', 'main.c'), ...GBA.native], exe('saves'), GBA);
  writeFileSync(join(work, 'one'), '0\n');
  const counts = [1, 2].map(() => {
    execFileSync(counter, [copy, join(work, 'one'), join(work, 'saves.out')]);
    return readFileSync(join(work, 'saves.out'))[0];
  });
  check(counts[0] === red(1) && counts[1] === red(2), 'built for this computer, its save memory is kept in a file from one run to the next');

  const starter = buildNative([join(gameFolder(START), 'src', 'main.c'), ...GBA.native], exe('start'), GBA);
  execFileSync(starter, [copy, join(work, 'one'), join(work, 'start.out'), START_POINT]);
  const startFrame = readFileSync(join(work, 'start.out'));
  check(readsStart(new Uint32Array(startFrame.buffer, startFrame.byteOffset, W * H)), 'built for this computer, it reads the start point as the page reads it');

  // in the browser, a frame at a time as the proof tools play it: each frame's picture, and what the video hardware
  // holds, as the proof tools compare them with the original's (lib/in-page.js)
  server = await serveRepository();
  page = await openChrome({ profile: join(LOCAL, 'chrome', 'test-c-kit'), headless: true });
  const played = {};
  for (const game of [JS_GAME, C_GAME]) {
    await openDreamport(page, server, game, copy, { query: '?proof' });
    played[game] = await page.evaluate(`(async () => {
      const digest = async parts => {
        const all = new Uint8Array(parts.reduce((n, p) => n + p.byteLength, 0));
        let at = 0;
        for (const p of parts) { all.set(new Uint8Array(p.buffer, p.byteOffset, p.byteLength), at); at += p.byteLength; }
        return [...new Uint8Array(await crypto.subtle.digest('SHA-256', all))].map(b => b.toString(16).padStart(2, '0')).join('');
      };
      const out = [];
      for (const held of ${JSON.stringify(frames)}) {
        const picture = await dreamportsProof.step({ held });
        const v = dreamportsProof.video;
        out.push({ picture: await digest([picture.data]), state: v ? await digest([v.io, v.pal, v.oam, v.vram]) : null });
      }
      return out;
    })()`);
  }
  // and the save memory, kept in the browser from one visit to the next: written a byte at a time, and kept once, after
  // what the page ran then, as the native host keeps it once after a frame (kit/c/game.js save_write)
  await page.send('Page.addScriptToEvaluateOnNewDocument', { source: `{
    const set = Storage.prototype.setItem;
    Storage.prototype.setItem = function (key, value) {
      if (key === '${SAVES.split('/')[0]}-c-save') globalThis.dreamportsSaveWrites = (globalThis.dreamportsSaveWrites ?? 0) + 1;
      return set.call(this, key, value);
    };
  }` });
  const shows = async count => {
    await openDreamport(page, server, SAVES, copy);
    const shown = await until(page, `(() => { const s = document.getElementById('screen'); return !document.getElementById('stage').hidden && s.width && s.getContext('2d').getImageData(0, 0, 1, 1).data[0] === ${red(count)}; })()`, `the backdrop to show ${count}`, 5000).then(() => true, () => false);
    return shown && (await page.evaluate('globalThis.dreamportsSaveWrites')) === 1;
  };
  check(await shows(1) && await shows(2), 'in the browser, its save memory, written a byte at a time, is kept once a visit and from one visit to the next');
  // and the start point, under the proof tools, as prove opens a recording with one
  await openDreamport(page, server, START, copy, { query: `?${START_POINT}` });
  const startPicture = await page.evaluate(`dreamportsProof.step({ held: [] }).then(p => [...new Uint32Array(p.data.buffer, p.data.byteOffset, ${W * H})])`);
  check(readsStart(startPicture), 'in the browser, under the proof tools, it reads the start point as the page reads it');
  const [js, c] = [played[JS_GAME], played[C_GAME]];
  const first = js.findIndex((f, n) => f.picture !== c[n]?.picture);
  check(first < 0, `under the proof tools its ${frames.length} frames show the same pictures as the JavaScript starting point's${first < 0 ? '' : `, but not frame ${first}`}`);
  const firstState = js.findIndex((f, n) => !f.state || f.state !== c[n]?.state);
  check(firstState < 0, `and its video hardware holds the same at every frame${firstState < 0 ? '' : `, but not at frame ${firstState}`}`);
  if (page.errors.length) check(false, `the pages reported no errors: ${page.errors.join(' | ')}`);
  else check(true, 'the pages reported no errors');
} finally {
  await page?.close();
  await server?.close();
  for (const game of FOLDERS) rmSync(gameFolder(game), { recursive: true, force: true });
}

// a game built for this computer and as WebAssembly, every frame and sample the same: on a console with no kit of its
// own, a game that waits, and the NES's and the Game Boy's kits (c-kit/both-ways.mjs), which test:c-kit-computer runs
// by themselves on other chips
await bothWaysChecks({ work, check, exe });

// two to four consoles on a link cable, each a game that drives the serial port itself (c-kit/link.mjs)
await linkChecks({ work, check });

rmSync(work, { recursive: true, force: true });
if (failures.length) {
  console.error(`\n${failures.length} check${failures.length === 1 ? '' : 's'} failed.`);
  process.exitCode = 1;
} else console.log('\nEvery check passed.');

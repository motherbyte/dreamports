// What prove runs against a Dreamport built for a computer (kit/c/host-prove.c) instead of in a browser page: drives
// the program a frame at a time over stdin and stdout, checks pictures, sound, draw lists, sound lists, hardware state,
// saves and work memory identically to lib/in-page.js, and draws PNG stills and optional H.264 clips.

import { spawn, spawnSync } from 'node:child_process';
import { copyFileSync, mkdirSync, readFileSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { threadId } from 'node:worker_threads';
import { LOCAL } from './paths.mjs';
import { png } from './png.mjs';
import { makeFilter, samplesHash } from './sound.mjs';

const STATE_BYTES = 0x58 + 0x400 + 0x400 + 0x18000;
const SCALE = 2, BAR = 20;
const TOUCH = /^TOUCH@(\d+),(\d+)$/;

// 15-bit colour table matching lib/in-page.js
const RGBA = new Uint32Array(32768);
for (let c = 0; c < 32768; c++) {
  const r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
  RGBA[c] = (0xFF << 24 | (b << 3 | b >> 2) << 16 | (g << 3 | g >> 2) << 8 | r << 3 | r >> 2) >>> 0;
}

// Minimal 5x7 font for the status bar on stills and clips (Original, Dreamport, differs, sound too, frame <n>).
const FONT = {
  ' ': [0, 0, 0, 0, 0, 0, 0], ',': [0, 0, 0, 0, 0, 12, 8], '0': [14, 17, 19, 21, 25, 17, 14],
  '1': [4, 12, 4, 4, 4, 4, 14], '2': [14, 17, 1, 2, 4, 8, 31], '3': [31, 2, 4, 2, 1, 17, 14],
  '4': [2, 6, 10, 18, 31, 2, 2], '5': [31, 16, 30, 1, 1, 17, 14], '6': [6, 8, 16, 30, 17, 17, 14],
  '7': [31, 1, 2, 4, 8, 8, 8], '8': [14, 17, 17, 14, 17, 17, 14], '9': [14, 17, 17, 15, 1, 2, 12],
  'D': [28, 18, 17, 17, 17, 18, 28], 'O': [14, 17, 17, 17, 17, 17, 14],
  'a': [0, 0, 14, 1, 15, 17, 15], 'd': [1, 1, 13, 19, 17, 19, 13], 'e': [0, 0, 14, 17, 31, 16, 14],
  'f': [6, 9, 8, 28, 8, 8, 8], 'g': [0, 0, 15, 17, 15, 1, 14], 'i': [4, 0, 12, 4, 4, 4, 14],
  'l': [12, 4, 4, 4, 4, 4, 14], 'm': [0, 0, 26, 21, 21, 21, 17], 'n': [0, 0, 22, 25, 17, 17, 17],
  'o': [0, 0, 14, 17, 17, 17, 14], 'p': [0, 0, 28, 18, 28, 16, 16], 'r': [0, 0, 22, 25, 16, 16, 16],
  's': [0, 0, 15, 16, 14, 1, 30], 't': [8, 8, 28, 8, 8, 9, 6], 'u': [0, 0, 17, 17, 17, 19, 13],
};

function drawText(rgba, strideWidth, text, x0, y0, r, g, b, rightAlign = false) {
  const start = rightAlign ? x0 - text.length * 6 : x0;
  for (let i = 0; i < text.length; i++) {
    const glyph = FONT[text[i]];
    if (!glyph) continue;
    for (let row = 0; row < 7; row++) {
      const bits = glyph[row], y = y0 + row;
      if (y < 0) continue;
      for (let col = 0; col < 5; col++) {
        if (!(bits & (16 >> col))) continue;
        const x = start + i * 6 + col;
        if (x < 0 || x >= strideWidth) continue;
        const at = (y * strideWidth + x) * 4;
        rgba[at] = r; rgba[at + 1] = g; rgba[at + 2] = b; rgba[at + 3] = 255;
      }
    }
  }
}

let cachedFfmpeg;
function hasFfmpeg() {
  if (cachedFfmpeg !== undefined) return cachedFfmpeg;
  const check = spawnSync('ffmpeg', ['-hide_banner', '-encoders'], { encoding: 'utf8' });
  cachedFfmpeg = check.status === 0 && /\blibx264\b/.test(check.stdout);
  return cachedFfmpeg;
}

class BinaryPipe {
  constructor(child) {
    this.child = child;
    this.chunks = [];
    this.buffered = 0;
    this.ended = false;
    this.error = null;
    this.waiter = null;
    this.stderr = [];
    child.stderr.on('data', chunk => this.stderr.push(chunk));
    child.stdout.on('data', chunk => {
      this.chunks.push(chunk);
      this.buffered += chunk.length;
      this.wake();
    });
    child.on('error', err => {
      this.error = err;
      this.ended = true;
      this.wake();
    });
    child.on('close', (code, signal) => {
      this.code = code;
      this.signal = signal;
      this.ended = true;
      this.wake();
    });
  }
  wake() {
    if (this.waiter && (this.buffered >= this.waiter.need || this.ended)) {
      const { resolve } = this.waiter;
      this.waiter = null;
      resolve();
    }
  }
  async read(n) {
    while (this.buffered < n) {
      if (this.error) throw this.error;
      if (this.ended) {
        const err = Buffer.concat(this.stderr).toString('utf8').trim();
        throw new Error(err || `The computer build ended unexpectedly (${this.signal ?? this.code}).`);
      }
      await new Promise(resolve => { this.waiter = { need: n, resolve }; });
    }
    if (n === 0) return Buffer.alloc(0);
    const out = Buffer.allocUnsafe(n);
    let filled = 0;
    while (filled < n) {
      const head = this.chunks[0];
      const take = Math.min(n - filled, head.length);
      head.copy(out, filled, 0, take);
      filled += take;
      this.buffered -= take;
      if (take === head.length) this.chunks.shift();
      else this.chunks[0] = head.subarray(take);
    }
    return out;
  }
  async u8() { return (await this.read(1))[0]; }
  async u32() { return (await this.read(4)).readUInt32LE(0); }
}

let runnerCount = 0;

/** Opens a native Dreamport executable under `--prove` and exposes the same runner interface prove uses for pages. */
export async function openNativeRunner({ program, copy, start, startSave = null, machine, keyMap, usesVblankKeys = false, quick = false, asked = [], drawLists = false, soundLists = false, memory = null }) {
  const [WIDTH, HEIGHT] = machine.screen, PIXELS = WIDTH * HEIGHT;
  const RING = Math.min(400, Math.floor(0x4000000 / (PIXELS * 2)));
  const STEP = machine.sound * machine.frame[0] / machine.frame[1];
  const SILENCE = Math.floor(STEP);
  const filter = makeFilter(machine.sound);
  const tmpDir = join(LOCAL, 'tmp');
  mkdirSync(tmpDir, { recursive: true });
  const saveFile = join(tmpDir, `prove-save-${process.pid}-${threadId}-${Date.now()}-${++runnerCount}.sav`);
  rmSync(saveFile, { force: true });
  if (startSave) copyFileSync(startSave, saveFile);

  const child = spawn(program, ['--prove', copy, start, saveFile], { stdio: ['pipe', 'pipe', 'pipe'] });
  const pipe = new BinaryPipe(child);
  // a program that is gone already, as after a stop, can't be written to: reading from it says how it ended
  child.stdin.on('error', () => {});

  const initTag = await pipe.u8();
  if (initTag === 69) { // 'E'
    const len = await pipe.u32();
    const msg = (await pipe.read(len)).toString('utf8');
    child.stdin.end();
    rmSync(saveFile, { force: true });
    rmSync(`${saveFile}.tmp`, { force: true });
    throw new Error(msg);
  }
  if (initTag !== 82) throw new Error(`The computer build sent an unexpected startup marker (${initTag}).`); // 'R'
  const hasDrawList = (await pipe.u8()) === 1;
  const hasSoundList = (await pipe.u8()) === 1;
  const hasVideoState = (await pipe.u8()) === 1;
  const initSaveLen = await pipe.u32();
  const initialSave = initSaveLen ? await pipe.read(initSaveLen) : null;

  let ring = new Uint16Array(quick ? PIXELS : PIXELS * RING), lastPlayed = -1;
  const kept = new Map(), originals = new Map(), keptStates = new Map(), wantedStates = new Set(asked);
  const askedFrames = new Set(asked);
  const soundDiffers = new Set();
  let heard = false, pictureDiffered = false, memoryDiffered = false, firstList = null, firstMemory = null, ownWidth = 0, ownHeight = 0, savesSeen = false, playedSamples = 0;

  const consoleButtons = machine.buttons;
  const bitOf = new Map(Object.entries(keyMap ?? {}).map(([b, bit]) => [b, bit]));
  if (!keyMap) consoleButtons.forEach((name, bit) => bitOf.set(name, (1 << bit) >>> 0));

  const namedButtons = [...bitOf.keys()];
  const toMaskAndTouch = list => {
    let mask = 0, touchX = 0, touchY = 0, touchDown = 0;
    for (const b of list) {
      if (machine.touch !== undefined) {
        const m = TOUCH.exec(b);
        if (m) {
          touchX = Number(m[1]);
          touchY = Number(m[2]);
          touchDown = 1;
          continue;
        }
      }
      mask = (mask | (bitOf.get(b) ?? 0)) >>> 0;
    }
    return { mask, touchX, touchY, touchDown };
  };

  const memorySpecBuf = (() => {
    const list = memory ?? [];
    const buf = Buffer.alloc(4 + list.length * 12);
    buf.writeUInt32LE(list.length, 0);
    list.forEach(({ memory: m = 0, address, bytes }, idx) => {
      buf.writeUInt32LE(m >>> 0, 4 + idx * 12);
      buf.writeUInt32LE(address >>> 0, 4 + idx * 12 + 4);
      buf.writeUInt32LE(bytes >>> 0, 4 + idx * 12 + 8);
    });
    return buf;
  })();

  const writeCommand = buf => {
    if (!child.stdin.writable) throw new Error('The computer build closed its input.');
    child.stdin.write(buf);
  };

  const storePixels = (frame, pixels15, width, height) => {
    const slot = quick ? 0 : (frame % RING) * PIXELS;
    const fits = width === WIDTH && height === HEIGHT;
    if (!fits) ring.fill(0, slot, slot + PIXELS);
    if (fits) ring.set(pixels15, slot);
    else {
      for (let y = 0; y < Math.min(HEIGHT, height); y++) {
        for (let x = 0; x < Math.min(WIDTH, width); x++) {
          ring[slot + y * WIDTH + x] = pixels15[y * width + x];
        }
      }
    }
    lastPlayed = frame;
  };

  const fetchPixels = async (frame, width, height) => {
    writeCommand(Buffer.from([80])); // 'P'
    const tag = await pipe.u8();
    if (tag !== 80) throw new Error('The computer build failed to hand back a frame picture.');
    const w = await pipe.u32(), h = await pipe.u32();
    const raw = await pipe.read(w * h * 2);
    const pixels15 = new Uint16Array(w * h);
    for (let p = 0; p < pixels15.length; p++) pixels15[p] = raw.readUInt16LE(p * 2);
    const fits = w === WIDTH && h === HEIGHT;
    if (fits) {
      kept.set(frame, pixels15);
      return pixels15;
    }
    const cropped = new Uint16Array(PIXELS);
    for (let y = 0; y < Math.min(HEIGHT, h); y++) {
      for (let x = 0; x < Math.min(WIDTH, w); x++) cropped[y * WIDTH + x] = pixels15[y * w + x];
    }
    kept.set(frame, cropped);
    return cropped;
  };

  const inRing = frame => frame <= lastPlayed && frame > lastPlayed - (quick ? 1 : RING);
  const fromRing = frame => {
    const at = quick ? 0 : (frame % RING) * PIXELS;
    return ring.slice(at, at + PIXELS);
  };

  function differences(original, dreamport) {
    const out = new Uint8ClampedArray(PIXELS * 4);
    let pixels = 0, left = WIDTH, top = HEIGHT, right = -1, bottom = -1;
    for (let p = 0, at = 0; p < PIXELS; p++, at += 4) {
      out[at + 3] = 255;
      if (original[p] !== dreamport[p]) {
        const x = p % WIDTH, y = p / WIDTH | 0;
        pixels++;
        left = Math.min(left, x); top = Math.min(top, y); right = Math.max(right, x); bottom = Math.max(bottom, y);
        out[at] = 255; out[at + 1] = 0; out[at + 2] = 255;
      } else {
        const c = original[p], grey = ((c & 31) * 3 + (c >> 5 & 31) * 6 + (c >> 10 & 31)) * 0.8;
        out[at] = grey; out[at + 1] = grey; out[at + 2] = grey;
      }
    }
    return { rgba: out, pixels, box: pixels ? [left, top, right, bottom] : null };
  }

  function renderComposite(frame, { difference = false, alone = false, scale = SCALE } = {}) {
    const original = alone ? null : originals.get(frame), dreamport = kept.get(frame);
    const panes = alone ? 1 : difference ? 3 : 2;
    const totalW = WIDTH * scale * panes, totalH = HEIGHT * scale + BAR;
    const canvas = new Uint8ClampedArray(totalW * totalH * 4);
    for (let y = 0; y < BAR; y++) {
      for (let x = 0; x < totalW; x++) {
        const at = (y * totalW + x) * 4;
        canvas[at] = 0x10; canvas[at + 1] = 0x14; canvas[at + 2] = 0x1c; canvas[at + 3] = 255;
      }
    }
    let same = true;
    if (!alone) for (let p = 0; p < PIXELS && same; p++) same = original[p] === dreamport[p];
    if (!alone) drawText(canvas, totalW, 'Original', 8, 6, 0xe8, 0xec, 0xf4);
    drawText(canvas, totalW, 'Dreamport', alone ? 8 : WIDTH * scale + 8, 6, 0xe8, 0xec, 0xf4);
    drawText(canvas, totalW, `frame ${frame}`, totalW - 8, 6, 0xe8, 0xec, 0xf4, true);
    const loud = !alone && soundDiffers.has(frame);
    const status = !same ? (loud ? 'differs, sound too' : 'differs') : loud ? 'sound differs' : '';
    if (status) drawText(canvas, totalW, status, totalW - 76, 6, 0xff, 0x5c, 0xf0, true);

    const blit = (pixels15, paneIndex) => {
      const xOff = paneIndex * WIDTH * scale;
      for (let y = 0; y < HEIGHT; y++) {
        for (let sy = 0; sy < scale; sy++) {
          const dstY = BAR + y * scale + sy;
          for (let x = 0; x < WIDTH; x++) {
            const c = RGBA[pixels15[y * WIDTH + x]];
            const r = c & 0xFF, g = c >> 8 & 0xFF, b = c >> 16 & 0xFF;
            for (let sx = 0; sx < scale; sx++) {
              const at = (dstY * totalW + xOff + x * scale + sx) * 4;
              canvas[at] = r; canvas[at + 1] = g; canvas[at + 2] = b; canvas[at + 3] = 255;
            }
          }
        }
      }
    };

    const blitRgba = (rgba, paneIndex) => {
      const xOff = paneIndex * WIDTH * scale;
      for (let y = 0; y < HEIGHT; y++) {
        for (let sy = 0; sy < scale; sy++) {
          const dstY = BAR + y * scale + sy;
          for (let x = 0; x < WIDTH; x++) {
            const srcAt = (y * WIDTH + x) * 4;
            for (let sx = 0; sx < scale; sx++) {
              const at = (dstY * totalW + xOff + x * scale + sx) * 4;
              canvas[at] = rgba[srcAt]; canvas[at + 1] = rgba[srcAt + 1]; canvas[at + 2] = rgba[srcAt + 2]; canvas[at + 3] = 255;
            }
          }
        }
      }
    };

    if (alone) {
      blit(dreamport, 0);
      return { width: totalW, height: totalH, canvas, found: null };
    }
    blit(original, 0);
    blit(dreamport, 1);
    let found = null;
    if (difference) {
      found = differences(original, dreamport);
      blitRgba(found.rgba, 2);
    }
    return { width: totalW, height: totalH, canvas, found };
  }

  return {
    buttons: namedButtons.map(name => ({ name, console: name, gba: machine.id === 'gba' ? name : null })),
    errors: [],
    heard() { return heard; },
    wantStates(frames) { for (const frame of frames) wantedStates.add(frame); },
    soundDiffers(frames) { for (const frame of frames) soundDiffers.add(frame); },
    keep(frames) {
      for (const frame of frames) if (!kept.has(frame) && inRing(frame)) kept.set(frame, fromRing(frame));
      return frames.filter(frame => kept.has(frame));
    },
    originals(frames, bufferMap) {
      ring = null;
      for (const frame of frames) originals.set(frame, bufferMap.get(frame));
    },
    apart(frames) {
      return frames.filter(frame => {
        const original = originals.get(frame), dreamport = kept.get(frame);
        let pixels = 0;
        for (let p = 0; p < PIXELS; p++) if (original[p] !== dreamport[p]) pixels++;
        return pixels > PIXELS / 2;
      });
    },
    plainness(frames) {
      let oneColour = 0, same = 0;
      frames.forEach((frame, i) => {
        const picture = kept.get(frame), before = i > 0 && frames[i - 1] === frame - 1 ? kept.get(frame - 1) : null;
        let plain = true, unchanged = !!before;
        for (let p = 1; p < PIXELS && plain; p++) plain = picture[p] === picture[0];
        for (let p = 0; p < PIXELS && unchanged; p++) unchanged = picture[p] === before[p];
        if (plain) oneColour++;
        if (unchanged) same++;
      });
      return { oneColour, same };
    },
    drawList() { return firstList?.bytes ? { frame: firstList.frame, bytes: Buffer.from(firstList.bytes).toString('base64') } : null; },
    memory() { return firstMemory; },
    state(frame) { return keptStates.get(frame) ?? null; },
    still(frame, difference = false, alone = false) {
      if (!kept.has(frame)) return null;
      const { width, height, canvas, found } = renderComposite(frame, { difference, alone, scale: SCALE });
      return { png: png(width, height, canvas), pixels: found?.pixels ?? 0, box: found?.box ?? null };
    },
    encodeClip(clipFrames, { alone = false, limit, target, maxRate }) {
      if (!clipFrames.length || !hasFfmpeg()) return null;
      const width = WIDTH * (alone ? 1 : 2), height = HEIGHT + BAR;
      const length = clipFrames.length * machine.frame[0] / machine.frame[1];
      let bitrate = Math.round(Math.min(maxRate, target * 8 / length) / (alone ? 2 : 1)), file = null;
      const raw = Buffer.concat(clipFrames.map(frame => {
        const { canvas } = renderComposite(frame, { alone, scale: 1 });
        return Buffer.from(canvas.buffer, canvas.byteOffset, canvas.byteLength);
      }));
      const outMp4 = join(tmpDir, `prove-clip-${process.pid}-${threadId}-${Date.now()}.mp4`);
      try {
        for (let tries = 0; tries < 5; tries++) {
          rmSync(outMp4, { force: true });
          const res = spawnSync('ffmpeg', [
            '-loglevel', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgba', '-s', `${width}x${height}`,
            '-r', `${machine.frame[1]}/${machine.frame[0]}`, '-i', 'pipe:0',
            '-an', '-c:v', 'libx264', '-profile:v', 'baseline', '-level', '3.1', '-pix_fmt', 'yuv420p',
            '-b:v', String(bitrate), '-g', '300', '-movflags', '+faststart', outMp4,
          ], { input: raw, encoding: 'utf8' });
          if (res.status !== 0) return null;
          file = readFileSync(outMp4);
          if (file.length <= limit) break;
          bitrate = Math.round(bitrate * target / file.length);
        }
        return { file, bitrate };
      } finally {
        rmSync(outMp4, { force: true });
      }
    },
    async run(from, held, expected, stopsFrom = Infinity, after = null, expectedMemory = null) {
      const hashes = [], sound = [], neverInPlay = [], sizes = [], saves = [], memoryHashes = [];
      if (!savesSeen && initialSave) saves.push({ frame: from - 1, bytes: initialSave });
      savesSeen = true;

      for (let i = 0; i < held.length; i++) {
        const frame = from + i;
        const { mask, touchX, touchY, touchDown } = toMaskAndTouch(held[i]);
        const nextList = held[i + 1] ?? after ?? null;
        const nextMask = nextList ? toMaskAndTouch(nextList).mask : 0;
        const hasNext = usesVblankKeys && nextList !== null ? 1 : 0;
        const wantPixels = quick ? 0 : 1;
        const count = Math.floor((playedSamples + 1) * STEP) - Math.floor(playedSamples * STEP);
        playedSamples++;

        const cmd = Buffer.alloc(31 + memorySpecBuf.length);
        cmd[0] = 83; // 'S'
        cmd.writeUInt32LE(mask >>> 0, 1);
        cmd.writeUInt32LE(nextMask >>> 0, 5);
        cmd[9] = hasNext;
        cmd.writeInt32LE(touchX | 0, 10);
        cmd.writeInt32LE(touchY | 0, 14);
        cmd[18] = touchDown;
        cmd[19] = wantPixels;
        cmd[20] = 1; // wantSound
        cmd.writeUInt32LE(count >>> 0, 21);
        memorySpecBuf.copy(cmd, 25);
        writeCommand(cmd.subarray(0, 25 + memorySpecBuf.length));

        const tag = await pipe.u8();
        if (tag === 88) { // 'X'
          const len = await pipe.u32();
          const msg = (await pipe.read(len)).toString('utf8');
          return { hashes, sound, neverInPlay, sizes, saves, memory: memoryHashes, stopped: msg };
        }
        if (tag !== 70) throw new Error(`The computer build sent an unexpected frame marker (${tag}).`); // 'F'

        const width = await pipe.u32(), height = await pipe.u32(), picHash = await pipe.u32();
        const dlHash = await pipe.u32(), dlCount = await pipe.u32();
        const slHash = await pipe.u32(), slCount = await pipe.u32(), slPairs = await pipe.u32();
        const slBytes = slPairs ? await pipe.read(slPairs * 4) : null;
        const memOk = (await pipe.u8()) === 1, memHash = await pipe.u32(), memBad = await pipe.u32();
        const soundPairs = await pipe.u32();
        const soundRaw = soundPairs ? await pipe.read(soundPairs * 4) : null;
        const frameSaveLen = await pipe.u32();
        const frameSave = frameSaveLen ? await pipe.read(frameSaveLen) : null;
        const rawPixels = wantPixels && width > 0 && height > 0 ? await pipe.read(width * height * 2) : null;

        if (machine.id === 'gba' && (width !== WIDTH || height !== HEIGHT)) {
          throw new Error(`The game's screen is ${width} x ${height}, not the console's ${WIDTH} x ${HEIGHT}: proof needs it as the console had it.`);
        }
        if (width !== ownWidth || height !== ownHeight) {
          [ownWidth, ownHeight] = [width, height];
          sizes.push([frame, ownWidth, ownHeight]);
        }
        if (drawLists && !hasDrawList) throw new Error('The game is proven by draw lists, and its kit keeps none.');
        const hash = drawLists ? dlHash : picHash;
        const first = !pictureDiffered && hash !== expected[i];
        hashes.push(hash);
        if (first) pictureDiffered = true;

        if (rawPixels) {
          const pixels15 = new Uint16Array(width * height);
          for (let p = 0; p < pixels15.length; p++) pixels15[p] = rawPixels.readUInt16LE(p * 2);
          storePixels(frame, pixels15, width, height);
          if (first) kept.set(frame, fromRing(frame));
        } else if (first || askedFrames.has(frame) || (memory && !memoryDiffered && expectedMemory && memHash !== expectedMemory[i])) {
          await fetchPixels(frame, width, height);
        }

        if ((first || wantedStates.has(frame)) && hasVideoState) {
          writeCommand(Buffer.from([86])); // 'V'
          if ((await pipe.u8()) !== 86) throw new Error('The computer build failed to hand back hardware state.');
          const stateLen = await pipe.u32();
          if (stateLen === STATE_BYTES) keptStates.set(frame, await pipe.read(stateLen));
          else if (stateLen) await pipe.read(stateLen);
        }

        if (first && drawLists) {
          writeCommand(Buffer.from([68])); // 'D'
          if ((await pipe.u8()) !== 68) throw new Error('The computer build failed to hand back draw list.');
          const size = await pipe.u32();
          firstList = { frame, bytes: size === 0xFFFFFFFF ? null : await pipe.read(size) };
        }

        if (memory) {
          if (!memOk) {
            const bad = memory[memBad];
            const hexAddr = bad.address.toString(16).toUpperCase().padStart(8, '0');
            throw new Error(`The game's original.json lists work memory to compare, and the game doesn't keep its memory at the console's addresses: nothing of it reaches 0x${hexAddr}. A game does with the kit's ${machine.id === 'ps2' ? 'ps2_console_memory (kit/ps2/c/ps2.h)' : 'gba_console_memory (kit/gba/c/gba.h)'}.`);
          }
          memoryHashes.push(memHash);
          if (!memoryDiffered && expectedMemory && memHash !== expectedMemory[i]) {
            memoryDiffered = true;
            writeCommand(Buffer.from([77])); // 'M'
            if ((await pipe.u8()) !== 77) throw new Error('The computer build failed to hand back work memory.');
            const total = await pipe.u32();
            firstMemory = { frame, bytes: await pipe.read(total) };
          }
        }

        if (frameSave) saves.push({ frame, bytes: frameSave });
        const energies = new Float64Array(16);
        if (soundRaw) {
          const samples = new Int16Array(soundPairs * 2);
          for (let s = 0; s < samples.length; s++) samples[s] = soundRaw.readInt16LE(s * 2);
          filter(samples, energies);
          heard = true;
        }
        const frameSound = { energies: Array.from(energies), samples: soundRaw ? soundPairs : SILENCE };
        if (soundLists && hasSoundList) {
          const samples16 = slBytes ? new Int16Array(slBytes.buffer, slBytes.byteOffset, slBytes.byteLength / 2) : new Int16Array(0);
          Object.assign(frameSound, { list: slHash >>> 0, listCount: slCount >>> 0, exact: samplesHash(slBytes ?? Buffer.alloc(0)), exactCount: slPairs >>> 0 });
          for (let s = 0; s < samples16.length; s++) {
            if (samples16[s] !== 0) { heard = true; break; }
          }
        }
        sound.push(frameSound);
        if (frame >= stopsFrom && (hash !== expected[i] || (memory && expectedMemory && memHash !== expectedMemory[i]))) break;
      }

      return { hashes, sound, neverInPlay, sizes, saves, memory: memoryHashes };
    },
    async close() {
      try {
        if (child.stdin.writable) {
          child.stdin.write(Buffer.from([81])); // 'Q'
          child.stdin.end();
        }
      } catch {}
      await new Promise(resolve => {
        if (pipe.ended) return resolve();
        const timer = setTimeout(() => { try { child.kill(); } catch {} resolve(); }, 3000);
        child.once('close', () => { clearTimeout(timer); resolve(); });
      });
      rmSync(saveFile, { force: true });
      rmSync(`${saveFile}.tmp`, { force: true });
    },
  };
}

/*
 * Generates multi-size PNG, Windows .ico, and macOS .icns application icons, and the Android and handheld
 * packages' icons, all the web app's Home Screen tile (`tile()` in src/lib/mark-icons.ts) drawn by icon_dump.c
 * from the La Plata dolphin mark (launcher/mark.c). Zero third-party dependencies or external artwork tools required.
 *
 * SPDX-License-Identifier: MIT
 */

import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { deflateSync } from 'node:zlib';
import { LOCAL } from '../../tools/lib/paths.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const LAUNCHER_DIR = dirname(HERE);

const CRC_TABLE = (() => {
  const table = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) {
      c = (c & 1) ? (0xEDB88320 ^ (c >>> 1)) : (c >>> 1);
    }
    table[n] = c >>> 0;
  }
  return table;
})();

function crc32(buf) {
  let c = 0xFFFFFFFF;
  for (let i = 0; i < buf.length; i++) {
    c = CRC_TABLE[(c ^ buf[i]) & 0xFF] ^ (c >>> 8);
  }
  return (c ^ 0xFFFFFFFF) >>> 0;
}

function pngChunk(type, data) {
  const typeBuf = Buffer.from(type, 'ascii');
  const lenBuf = Buffer.alloc(4);
  lenBuf.writeUInt32BE(data.length, 0);
  const crcBuf = Buffer.alloc(4);
  crcBuf.writeUInt32BE(crc32(Buffer.concat([typeBuf, data])), 0);
  return Buffer.concat([lenBuf, typeBuf, data, crcBuf]);
}

/** Encodes raw width * height * 4 RGBA bytes into a standard 8-bit RGBA PNG buffer. */
export function encodePngRgba(width, height, rgba) {
  if (rgba.length !== width * height * 4) {
    throw new Error(`Expected ${width * height * 4} RGBA bytes, got ${rgba.length}.`);
  }
  const stride = width * 4;
  const raw = Buffer.alloc((stride + 1) * height);
  for (let y = 0; y < height; y++) {
    const rowOff = y * (stride + 1);
    raw[rowOff] = 0;
    rgba.copy(raw, rowOff + 1, y * stride, (y + 1) * stride);
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(width, 0);
  ihdr.writeUInt32BE(height, 4);
  ihdr[8] = 8;
  ihdr[9] = 6;
  ihdr[10] = 0;
  ihdr[11] = 0;
  ihdr[12] = 0;

  const compressed = deflateSync(raw, { level: 9 });
  return Buffer.concat([
    Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]),
    pngChunk('IHDR', ihdr),
    pngChunk('IDAT', compressed),
    pngChunk('IEND', Buffer.alloc(0)),
  ]);
}

/** Encodes `{ size, png }[]` PNG buffers into a Windows PNG-in-ICO container. */
export function encodeIcoFromPngs(entries) {
  const count = entries.length;
  const header = Buffer.alloc(6);
  header.writeUInt16LE(0, 0);
  header.writeUInt16LE(1, 2);
  header.writeUInt16LE(count, 4);

  const dir = Buffer.alloc(16 * count);
  let offset = 6 + 16 * count;
  const payloads = [];
  for (let i = 0; i < count; i++) {
    const { size, png } = entries[i];
    const slot = dir.subarray(i * 16, (i + 1) * 16);
    slot[0] = size >= 256 ? 0 : size;
    slot[1] = size >= 256 ? 0 : size;
    slot[2] = 0;
    slot[3] = 0;
    slot.writeUInt16LE(1, 4);
    slot.writeUInt16LE(32, 6);
    slot.writeUInt32LE(png.length, 8);
    slot.writeUInt32LE(offset, 12);
    offset += png.length;
    payloads.push(png);
  }
  return Buffer.concat([header, dir, ...payloads]);
}

function buildIconDumper(workDir) {
  const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
  const bin = join(workDir, process.platform === 'win32' ? 'icon_dump.exe' : 'icon_dump');
  const res = spawnSync(cc, [
    '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
    '-I', LAUNCHER_DIR,
    '-o', bin,
    join(HERE, 'icon_dump.c'),
    join(LAUNCHER_DIR, 'mark.c'),
    join(LAUNCHER_DIR, 'canvas.c'),
    join(LAUNCHER_DIR, 'media.c'),
    join(LAUNCHER_DIR, 'theme.c'),
    '-lm',
  ], { encoding: 'utf8' });
  if (res.error?.code === 'ENOENT') {
    throw new Error(`Icon generator requires ${cc}, which is not installed.`);
  }
  if (res.status !== 0) {
    throw new Error(`Failed compiling icon_dump.c:\n${res.stderr || res.stdout}`);
  }
  return bin;
}

let dumperDir = null;
let dumperBin = null;

/** Builds icon_dump once for this process, removed again when it exits. */
function iconDumper() {
  if (dumperBin) return dumperBin;
  dumperDir = join(LOCAL, 'tmp', `icon-dump-${process.pid}`);
  rmSync(dumperDir, { recursive: true, force: true });
  mkdirSync(dumperDir, { recursive: true });
  process.once('exit', () => rmSync(dumperDir, { recursive: true, force: true }));
  dumperBin = buildIconDumper(dumperDir);
  return dumperBin;
}

/**
 * The app icon as a PNG, `width` by `height`. `rounded` draws iOS's corners and a computer's margin, for an app
 * list that shows the icon as it is; `full` fills the picture, for a console that crops or frames it itself.
 */
export function renderIconPng(width, height = width, shape = 'rounded') {
  const dumper = iconDumper();
  const rgbaPath = join(dumperDir, `icon-${width}x${height}-${shape}.rgba`);
  const run = spawnSync(dumper, [String(width), String(height), rgbaPath, shape], { encoding: 'utf8' });
  if (run.status !== 0) {
    throw new Error(`icon_dump ${width}x${height} ${shape} failed:\n${run.stderr || run.stdout}`);
  }
  const png = encodePngRgba(width, height, readFileSync(rgbaPath));
  rmSync(rgbaPath, { force: true });
  return png;
}

/** Generates Dreamports PNGs (`16..512`), `Dreamports.ico`, and on macOS `Dreamports.icns` into `outDir`. */
export function generateLauncherIcons(outDir, { sizes = [16, 32, 48, 64, 128, 256, 512] } = {}) {
  mkdirSync(outDir, { recursive: true });
  const work = join(LOCAL, 'tmp', `icons-${process.pid}-${Date.now()}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });

  try {
    const pngMap = new Map();
    for (const size of sizes) {
      const png = renderIconPng(size, size, 'rounded');
      const pngPath = join(outDir, `dreamports-${size}.png`);
      writeFileSync(pngPath, png);
      pngMap.set(size, { size, path: pngPath, png });
    }

    const icoSizes = [16, 32, 48, 64, 128, 256].filter(s => pngMap.has(s));
    const icoPath = join(outDir, 'Dreamports.ico');
    writeFileSync(icoPath, encodeIcoFromPngs(icoSizes.map(s => pngMap.get(s))));

    let icnsPath = null;
    if (process.platform === 'darwin') {
      const iconset = join(work, 'Dreamports.iconset');
      mkdirSync(iconset, { recursive: true });
      const mapping = [
        ['icon_16x16.png', 16],
        ['icon_16x16@2x.png', 32],
        ['icon_32x32.png', 32],
        ['icon_32x32@2x.png', 64],
        ['icon_128x128.png', 128],
        ['icon_128x128@2x.png', 256],
        ['icon_256x256.png', 256],
        ['icon_256x256@2x.png', 512],
        ['icon_512x512.png', 512],
      ];
      for (const [name, sz] of mapping) {
        const entry = pngMap.get(sz);
        if (entry) writeFileSync(join(iconset, name), entry.png);
      }
      icnsPath = join(outDir, 'Dreamports.icns');
      const iconutil = spawnSync('iconutil', ['-c', 'icns', iconset, '-o', icnsPath], { encoding: 'utf8' });
      if (iconutil.status !== 0 || !existsSync(icnsPath)) {
        throw new Error(`iconutil failed generating ${icnsPath}:\n${iconutil.stderr || iconutil.stdout}`);
      }
    }

    return {
      png256: pngMap.get(256)?.path ?? null,
      ico: icoPath,
      icns: icnsPath,
      pngs: Object.fromEntries([...pngMap.entries()].map(([k, v]) => [k, v.path])),
    };
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
}

/*
 * Per-game native packager and verifier for PlayStation Vita (.vpk),
 * PlayStation Portable (EBOOT.PBP), and Nintendo 3DS (.3dsx + .smdh),
 * starting with Game Boy Advance and NES Dreamports.
 *
 * SPDX-License-Identifier: MIT
 */

import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import {
  chmodSync,
  existsSync,
  mkdirSync,
  readFileSync,
  rmSync,
  writeFileSync,
} from 'node:fs';
import { dirname, join, relative, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { deflateRawSync, inflateRawSync } from 'node:zlib';
import { gameModuleMeta, moduleMetaHeader, partsOf } from '../../tools/lib/c.mjs';
import { LOCAL, REPO } from '../../tools/lib/paths.mjs';
import { renderIconPng } from '../packaging/icons.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const LAUNCHER_DIR = dirname(HERE);

const DOCKER_IMAGES = {
  vita: 'vitasdk/vitasdk:latest',
  psp: 'pspdev/pspdev:latest',
  '3ds': 'devkitpro/devkitarm:latest',
};

// Consoles whose C kits build on the handheld hosts. A console with a plain kit (no GBA-only sound or vblank calls)
// needs only its name, short label, example game and copy extension here.
const HANDHELD_CONSOLES = {
  gba: { name: 'Game Boy Advance', label: 'GBA', example: 'sonic-battle', ext: '.gba', kit: 'gba' },
  nes: { name: 'NES', label: 'NES', example: 'mega-man', ext: '.nes', kit: 'plain' },
};

const CRC_TABLE = (() => {
  const table = new Uint32Array(256);
  for (let i = 0; i < 256; i++) {
    let c = i;
    for (let k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320 ^ (c >>> 1)) : (c >>> 1);
    table[i] = c >>> 0;
  }
  return table;
})();

function crc32(buf) {
  let c = 0xFFFFFFFF;
  for (let i = 0; i < buf.length; i++) c = CRC_TABLE[(c ^ buf[i]) & 0xFF] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}

/** Computes a deterministic 9-character PS Vita / PSP Title ID (`DPGM` + 5 decimal digits) from `gameId`. */
export function vitaTitleId(gameId) {
  const digest = createHash('sha256').update(String(gameId || 'game')).digest();
  const num = digest.readUInt32BE(0) % 100000;
  return `DPGM${String(num).padStart(5, '0')}`;
}

/** The app icon at `width x height`: the web app's Home Screen tile filling the picture, which the console frames. */
export function makeHandheldIconPng(width, height) {
  return renderIconPng(width, height, 'full');
}

/** Builds a Sony `\0PSF` v1.1 `param.sfo` buffer cleanly for PS Vita or PSP packages. */
export function buildParamSfo(fields) {
  const keys = Object.keys(fields).sort();
  const keyParts = [];
  const dataParts = [];
  const entries = [];
  let keyOff = 0;
  let dataOff = 0;

  for (const key of keys) {
    const val = fields[key];
    const kbuf = Buffer.from(`${key}\0`, 'utf8');
    const isInt = typeof val === 'number';
    let fmt;
    let raw;
    let maxLen;
    if (isInt) {
      fmt = 0x0404;
      raw = Buffer.alloc(4);
      raw.writeUInt32LE(val >>> 0, 0);
      maxLen = 4;
    } else {
      fmt = 0x0204;
      const str = Buffer.from(`${val}\0`, 'utf8');
      maxLen = Math.max(4, (str.length + 3) & ~3);
      raw = Buffer.alloc(maxLen);
      str.copy(raw);
    }
    entries.push({ keyOff, fmt, len: isInt ? 4 : Buffer.byteLength(`${val}\0`, 'utf8'), maxLen, dataOff });
    keyParts.push(kbuf);
    dataParts.push(raw);
    keyOff += kbuf.length;
    dataOff += maxLen;
  }

  const keyRaw = Buffer.concat(keyParts);
  const keyAlignedLen = (keyRaw.length + 3) & ~3;
  const keyTable = Buffer.alloc(keyAlignedLen);
  keyRaw.copy(keyTable);
  const dataTable = Buffer.concat(dataParts);

  const headerSize = 20;
  const indexSize = entries.length * 16;
  const keyStart = headerSize + indexSize;
  const dataStart = keyStart + keyTable.length;

  const header = Buffer.alloc(headerSize);
  header.write('\0PSF', 0, 'ascii');
  header.writeUInt32LE(0x00000101, 4);
  header.writeUInt32LE(keyStart, 8);
  header.writeUInt32LE(dataStart, 12);
  header.writeUInt32LE(entries.length, 16);

  const indexBuf = Buffer.alloc(indexSize);
  entries.forEach((e, i) => {
    const o = i * 16;
    indexBuf.writeUInt16LE(e.keyOff, o);
    indexBuf.writeUInt16LE(e.fmt, o + 2);
    indexBuf.writeUInt32LE(e.len, o + 4);
    indexBuf.writeUInt32LE(e.maxLen, o + 8);
    indexBuf.writeUInt32LE(e.dataOff, o + 12);
  });
  return Buffer.concat([header, indexBuf, keyTable, dataTable]);
}

/** Parses a `\0PSF` `param.sfo` buffer into key-value pairs cleanly. */
export function parseParamSfo(buf) {
  if (!Buffer.isBuffer(buf) || buf.length < 20) throw new Error('Invalid param.sfo (too short).');
  if (buf.subarray(0, 4).toString('ascii') !== '\0PSF') throw new Error('Missing \\0PSF magic in param.sfo.');
  const keyStart = buf.readUInt32LE(8);
  const dataStart = buf.readUInt32LE(12);
  const count = buf.readUInt32LE(16);
  const out = {};
  for (let i = 0; i < count; i++) {
    const o = 20 + i * 16;
    const keyOff = buf.readUInt16LE(o);
    const fmt = buf.readUInt16LE(o + 2);
    const len = buf.readUInt32LE(o + 4);
    const dataOff = buf.readUInt32LE(o + 12);
    let kend = keyStart + keyOff;
    while (kend < dataStart && buf[kend] !== 0) kend++;
    const key = buf.subarray(keyStart + keyOff, kend).toString('utf8');
    if (fmt === 0x0404) {
      out[key] = buf.readUInt32LE(dataStart + dataOff);
    } else {
      const slice = buf.subarray(dataStart + dataOff, dataStart + dataOff + len);
      const nul = slice.indexOf(0);
      out[key] = (nul >= 0 ? slice.subarray(0, nul) : slice).toString('utf8');
    }
  }
  return out;
}

/** Packs a `.pbp` container cleanly from `param.sfo`, `icon0.png`, and `data.psp` ELF bytes. */
export function buildPbpBuffer({ paramSfo, icon0Png, elfBuf }) {
  const hdr = Buffer.alloc(40);
  hdr.write('\0PBP', 0, 'ascii');
  hdr.writeUInt32LE(0x00010000, 4);
  const o0 = 40;
  const o1 = o0 + paramSfo.length;
  const o6 = o1 + icon0Png.length;
  hdr.writeUInt32LE(o0, 8);
  hdr.writeUInt32LE(o1, 12);
  hdr.writeUInt32LE(o6, 16);
  hdr.writeUInt32LE(o6, 20);
  hdr.writeUInt32LE(o6, 24);
  hdr.writeUInt32LE(o6, 28);
  hdr.writeUInt32LE(o6, 32);
  hdr.writeUInt32LE(o6 + elfBuf.length, 36);
  return Buffer.concat([hdr, paramSfo, icon0Png, elfBuf]);
}

function writeZipArchive(items, outPath) {
  const localParts = [];
  const cdParts = [];
  let offset = 0;
  for (const item of items) {
    const nameBuf = Buffer.from(item.name, 'utf8');
    const method = item.store ? 0 : 8;
    const rawData = item.data;
    const payload = item.store ? rawData : deflateRawSync(rawData);
    const crc = crc32(rawData);

    const lfh = Buffer.alloc(30);
    lfh.writeUInt32LE(0x04034b50, 0);
    lfh.writeUInt16LE(20, 4);
    lfh.writeUInt16LE(method, 8);
    lfh.writeUInt32LE(crc, 14);
    lfh.writeUInt32LE(payload.length, 18);
    lfh.writeUInt32LE(rawData.length, 22);
    lfh.writeUInt16LE(nameBuf.length, 26);
    localParts.push(lfh, nameBuf, payload);

    const cd = Buffer.alloc(46);
    cd.writeUInt32LE(0x02014b50, 0);
    cd.writeUInt16LE(20, 4);
    cd.writeUInt16LE(20, 6);
    cd.writeUInt16LE(method, 10);
    cd.writeUInt32LE(crc, 16);
    cd.writeUInt32LE(payload.length, 20);
    cd.writeUInt32LE(rawData.length, 24);
    cd.writeUInt16LE(nameBuf.length, 28);
    cd.writeUInt32LE(offset, 42);
    cdParts.push(cd, nameBuf);
    offset += 30 + nameBuf.length + payload.length;
  }
  const cdBuf = Buffer.concat(cdParts);
  const eocd = Buffer.alloc(22);
  eocd.writeUInt32LE(0x06054b50, 0);
  eocd.writeUInt16LE(items.length, 8);
  eocd.writeUInt16LE(items.length, 10);
  eocd.writeUInt32LE(cdBuf.length, 12);
  eocd.writeUInt32LE(offset, 16);
  mkdirSync(dirname(outPath), { recursive: true });
  writeFileSync(outPath, Buffer.concat([...localParts, cdBuf, eocd]));
}

function readZipEntries(buf) {
  let eocdOff = -1;
  const minOff = Math.max(0, buf.length - 65557);
  for (let i = buf.length - 22; i >= minOff; i--) {
    if (buf.readUInt32LE(i) === 0x06054b50) {
      eocdOff = i;
      break;
    }
  }
  if (eocdOff < 0) throw new Error('Invalid .vpk ZIP archive (missing EOCD).');
  const cdCount = buf.readUInt16LE(eocdOff + 10);
  const cdOffset = buf.readUInt32LE(eocdOff + 16);
  const entries = new Map();
  let cur = cdOffset;
  for (let i = 0; i < cdCount; i++) {
    if (buf.readUInt32LE(cur) !== 0x02014b50) throw new Error('Corrupt ZIP central directory.');
    const method = buf.readUInt16LE(cur + 10);
    const compSize = buf.readUInt32LE(cur + 20);
    const nameLen = buf.readUInt16LE(cur + 28);
    const extraLen = buf.readUInt16LE(cur + 30);
    const commentLen = buf.readUInt16LE(cur + 32);
    const lfhOff = buf.readUInt32LE(cur + 42);
    const name = buf.subarray(cur + 46, cur + 46 + nameLen).toString('utf8');
    cur += 46 + nameLen + extraLen + commentLen;
    const lfhNameLen = buf.readUInt16LE(lfhOff + 26);
    const lfhExtraLen = buf.readUInt16LE(lfhOff + 28);
    const dataStart = lfhOff + 30 + lfhNameLen + lfhExtraLen;
    const raw = buf.subarray(dataStart, dataStart + compSize);
    const data = method === 0 ? Buffer.from(raw) : inflateRawSync(raw);
    entries.set(name, { name, data });
  }
  return entries;
}

/** Verifies a PS Vita `.vpk` bundle contains valid `eboot.bin`, `sce_sys/param.sfo`, and `sce_sys/icon0.png`. */
export function verifyVpk(vpkPath, expectedTitleId = null) {
  const entries = readZipEntries(readFileSync(vpkPath));
  for (const req of ['eboot.bin', 'sce_sys/param.sfo', 'sce_sys/icon0.png']) {
    if (!entries.has(req) || entries.get(req).data.length === 0) {
      throw new Error(`Vita .vpk missing required entry: ${req}`);
    }
  }
  const sfo = parseParamSfo(entries.get('sce_sys/param.sfo').data);
  if (!/^DPGM\d{5}$/.test(sfo.TITLE_ID || '')) {
    throw new Error(`Invalid Vita TITLE_ID in param.sfo: ${sfo.TITLE_ID}`);
  }
  if (expectedTitleId && sfo.TITLE_ID !== expectedTitleId) {
    throw new Error(`Unexpected Vita TITLE_ID ${sfo.TITLE_ID}, expected ${expectedTitleId}`);
  }
  const png = entries.get('sce_sys/icon0.png').data;
  if (png.subarray(0, 4).toString('hex') !== '89504e47') throw new Error('Vita icon0.png is not PNG.');
  const eboot = entries.get('eboot.bin').data;
  if (eboot.subarray(0, 4).toString('ascii') !== 'SCE\0') {
    throw new Error('Vita eboot.bin does not start with SCE\\0 FSELF magic.');
  }
  return { titleId: sfo.TITLE_ID, title: sfo.TITLE, entriesCount: entries.size };
}

/** Verifies a PSP `EBOOT.PBP` package (`\0PBP`, `\0PSF`, PNG icon, and stripped MIPS32 ELF). */
export function verifyPbp(pbpPath) {
  const buf = readFileSync(pbpPath);
  if (buf.length < 40 || buf.subarray(0, 4).toString('ascii') !== '\0PBP') {
    throw new Error('Invalid PSP EBOOT.PBP (missing \\0PBP header).');
  }
  const offSfo = buf.readUInt32LE(8);
  const offIcon = buf.readUInt32LE(12);
  const offElf = buf.readUInt32LE(32);
  const offPsar = buf.readUInt32LE(36);
  const sfo = parseParamSfo(buf.subarray(offSfo, offIcon));
  const png = buf.subarray(offIcon, offElf);
  if (png.subarray(0, 4).toString('hex') !== '89504e47') throw new Error('PSP ICON0.PNG is not PNG.');
  const elf = buf.subarray(offElf, offPsar);
  if (elf.length < 52 || elf[0] !== 0x7f || elf[1] !== 0x45 || elf[2] !== 0x4c || elf[3] !== 0x46) {
    throw new Error('PSP DATA.PSP is not an ELF binary.');
  }
  if (elf[4] !== 1 || elf.readUInt16LE(18) !== 8) {
    throw new Error(`PSP DATA.PSP expected 32-bit MIPS ELF (machine=8), got class=${elf[4]} machine=${elf.readUInt16LE(18)}.`);
  }
  return { title: sfo.TITLE, category: sfo.CATEGORY, elfBytes: elf.length };
}

/** Verifies Nintendo 3DS `.3dsx` and `.smdh` binaries (`3DSX` and `SMDH` headers). */
export function verify3dsx(dsxPath, smdhPath) {
  const dsx = readFileSync(dsxPath);
  if (dsx.length < 32 || dsx.subarray(0, 4).toString('ascii') !== '3DSX') {
    throw new Error('Invalid 3DS .3dsx file (missing 3DSX magic).');
  }
  const smdh = readFileSync(smdhPath);
  if (smdh.length < 0x36C0 || smdh.subarray(0, 4).toString('ascii') !== 'SMDH') {
    throw new Error('Invalid 3DS .smdh file (missing SMDH magic or truncated).');
  }
  return { dsxBytes: dsx.length, smdhBytes: smdh.length };
}

/**
 * Generates `module-meta.h` + `handheld_entry.c` for a supported C Dreamport
 * and collects exact compiler source/include lists without bundling any ROM.
 */
export async function generateHandheldSources(gameId, target, outDir) {
  const gameFolder = join(REPO, 'games', gameId, 'c');
  if (!existsSync(gameFolder)) throw new Error(`Missing game C folder: ${gameFolder}`);

  const meta = await gameModuleMeta(gameFolder);
  const handheld = HANDHELD_CONSOLES[meta.consoleId];
  if (!handheld) {
    const supported = Object.entries(HANDHELD_CONSOLES)
      .map(([id, each]) => `${each.name} (${id})`)
      .join(' and ');
    const examples = Object.values(HANDHELD_CONSOLES).map(each => each.example).join(' and ');
    throw new Error(`${gameId} targets ${meta.consoleId}; handheld Step 29 builds direct-C ${supported} kit games such as ${examples}.`);
  }
  const parts = await partsOf(gameFolder);
  if (parts.twins) {
    throw new Error(`${gameId} uses console-fixed addresses (wasm2c); select a direct-C ${handheld.name} game such as ${handheld.example}.`);
  }

  const hasExtraSet = parts.own.some(f => /\bdp_extra_set\s*\(/.test(readFileSync(f, 'utf8')));
  const fullMeta = { ...meta, hasExtraSet };
  mkdirSync(outDir, { recursive: true });
  writeFileSync(join(outDir, 'module-meta.h'), moduleMetaHeader(fullMeta));

  const fnSuffix = target === '3ds' ? '3ds' : target;
  writeFileSync(
    join(outDir, 'handheld_entry.c'),
    `/* Generated handheld main entry for ${meta.gameId} (${target}). SPDX-License-Identifier: MIT */\n` +
    `#include "module-meta.h"\n` +
    `#if DP_META_HAS_EXTRA_SET\nvoid dp_extra_set(uint32_t index, int32_t enabled);\n#endif\n` +
    `int dp_handheld_main_${fnSuffix}(const dp_module_info *info, void (*extra_set)(uint32_t, int32_t));\n` +
    `int main(void) {\n` +
    `  return dp_handheld_main_${fnSuffix}(&dp_meta_info,\n` +
    `#if DP_META_HAS_EXTRA_SET\n    dp_extra_set\n#else\n    NULL\n#endif\n  );\n` +
    `}\n`
  );

  const gbaSources = parts.kit.sources.filter(f => !f.endsWith('libc.c'));
  const kitHost = join(REPO, 'kit', 'c', 'host.c');
  const handheldSources = [
    join(HERE, 'handheld_core.c'),
    join(LAUNCHER_DIR, 'disc_hash.c'),
    join(LAUNCHER_DIR, 'achievements.c'),
    join(LAUNCHER_DIR, 'theme.c'),
    join(LAUNCHER_DIR, 'host', `${target}.c`),
    join(outDir, 'handheld_entry.c'),
  ];
  const gameSources = [
    ...parts.own,
    ...parts.libraries.flatMap(lib => lib.files),
  ];

  const defines = [
    ...parts.flags.filter(f => f.startsWith('-D')),
    `-DDP_HH_CONSOLE_GBA=${handheld.kit === 'gba' ? 1 : 0}`,
    `-DDP_HH_CONSOLE_ID=${meta.consoleId}`,
    `-DDP_HH_EXT=${handheld.ext.replace(/^\./, '')}`,
    `-DDP_HH_SOUND_RATE=${Math.round(meta.soundRate)}`,
  ];
  const includes = [...new Set([LAUNCHER_DIR, ...parts.folders, join(gameFolder, 'src'), outDir])];
  return {
    meta: fullMeta,
    defines,
    includes,
    kitSources: [...gbaSources, kitHost],
    gameSources,
    handheldSources,
  };
}

function runShell(cmd, args, what, cwd = REPO) {
  const res = spawnSync(cmd, args, {
    cwd,
    stdio: ['ignore', 'pipe', 'pipe'],
    encoding: 'utf8',
    maxBuffer: 1 << 25,
  });
  if (res.error) throw new Error(`${what} failed to run ${cmd}: ${res.error.message}`);
  if (res.status !== 0) {
    const tail = `${res.stdout ?? ''}\n${res.stderr ?? ''}`.trim().split('\n').slice(-100).join('\n');
    throw new Error(`${what} failed (${cmd}):\n${tail}`);
  }
  return res;
}

const shQuote = value => `'${String(value).replace(/'/g, "'\\''")}'`;

function emitTargetScript({ target, plan, workDir, artifactOut, inContainer }) {
  const toContainer = p => (inContainer ? `/work/${relative(REPO, p).replace(/\\/g, '/')}` : p);
  const incFlags = plan.includes.map(d => `-I ${shQuote(toContainer(d))}`).join(' ');
  const defFlags = plan.defines.map(d => shQuote(d)).join(' ');
  const objDir = join(workDir, 'obj');
  mkdirSync(objDir, { recursive: true });

  const lines = ['#!/bin/sh', 'set -eu'];
  let cc = '';
  let cflags = '';
  let lflags = '';

  if (target === 'vita') {
    lines.push('VITASDK="${VITASDK:-/usr/local/vitasdk}"', 'export PATH="$VITASDK/bin:$PATH"');
    cc = 'arm-vita-eabi-gcc';
    cflags = '-std=gnu11 -O2 -mfloat-abi=hard -fwrapv -ffp-contract=off -Wall -Wextra -Wno-unused-parameter';
    lflags = '-Wl,-q -lSceDisplay_stub -lSceCtrl_stub -lSceAudio_stub -lSceSysmem_stub -lm';
  } else if (target === 'psp') {
    lines.push(
      'PSPDEV="${PSPDEV:-/usr/local/pspdev}"',
      'export PATH="$PSPDEV/bin:$PATH"',
      'PSPSDK="$(psp-config --pspsdk-path)"'
    );
    cc = 'psp-gcc';
    cflags = '-std=gnu11 -O2 -G0 -fwrapv -ffp-contract=off -Wall -Wextra -Wno-unused-parameter -I "$PSPSDK/include"';
    lflags = '-G0 -L "$PSPSDK/lib" -lpspdisplay -lpspge -lpspctrl -lpspaudio -lpsppower -lpspuser -lm';
  } else {
    lines.push(
      'DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"',
      'DEVKITARM="${DEVKITARM:-$DEVKITPRO/devkitARM}"',
      'export PATH="$DEVKITPRO/tools/bin:$DEVKITARM/bin:$PATH"'
    );
    cc = 'arm-none-eabi-gcc';
    cflags = '-std=gnu11 -O2 -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -mword-relocations -fno-ivopts -fno-section-anchors -ffunction-sections -fdata-sections -D_3DS -D__3DS__ -fwrapv -ffp-contract=off -Wall -Wextra -Wno-unused-parameter -I "$DEVKITPRO/libctru/include"';
    lflags = '-specs=3dsx.specs -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -Wl,--gc-sections -L "$DEVKITPRO/libctru/lib" -lctru -lm';
  }

  const allSources = [
    ...plan.kitSources,
    ...plan.gameSources,
    ...plan.handheldSources,
  ];
  const objs = [];
  allSources.forEach((src, idx) => {
    const obj = join(objDir, `${String(idx).padStart(3, '0')}.o`);
    objs.push(toContainer(obj));
    lines.push(`${cc} ${cflags} ${defFlags} ${incFlags} -c ${shQuote(toContainer(src))} -o ${shQuote(toContainer(obj))}`);
  });

  const elf = join(workDir, `${plan.meta.gameId}-${target}.elf`);
  const link = (extra = '') => `${cc} -o ${shQuote(toContainer(elf))} ${objs.map(shQuote).join(' ')} ${extra}${lflags}`;
  lines.push(link());

  if (target === 'vita') {
    const velf = join(workDir, `${plan.meta.gameId}.velf`);
    const room = join(workDir, 'room');
    const eboot = join(workDir, 'eboot.bin');
    lines.push(
      // it writes a table of its own after the code, which finds no room when the code ends just before the 64 KB line the
      // data starts at: 4 KB more of it, never read, take it past that line (it crashes then, so no core file is kept)
      'ulimit -c 0',
      `if ! vita-elf-create ${shQuote(toContainer(elf))} ${shQuote(toContainer(velf))}; then`,
      `  echo '__attribute__((used)) static const char room[4096] = {1};' > ${shQuote(toContainer(room))}.c`,
      `  ${cc} ${cflags} -c ${shQuote(toContainer(room))}.c -o ${shQuote(toContainer(room))}.o`,
      `  ${link(`${shQuote(toContainer(room))}.o `)}`,
      `  vita-elf-create ${shQuote(toContainer(elf))} ${shQuote(toContainer(velf))}`,
      'fi',
      `vita-make-fself -s ${shQuote(toContainer(velf))} ${shQuote(toContainer(eboot))}`
    );
  } else if (target === 'psp') {
    const fixedElf = join(workDir, `${plan.meta.gameId}.psp.elf`);
    lines.push(
      `cp ${shQuote(toContainer(elf))} ${shQuote(toContainer(fixedElf))}`,
      `psp-fixup-imports ${shQuote(toContainer(fixedElf))}`,
      `psp-strip ${shQuote(toContainer(fixedElf))}`
    );
  } else {
    const icon = join(workDir, 'icon48.png');
    const smdh = join(dirname(artifactOut), `${plan.meta.gameId}.smdh`);
    mkdirSync(dirname(smdh), { recursive: true });
    writeFileSync(icon, makeHandheldIconPng(48, 48));
    lines.push(
      `smdhtool --create ${shQuote(plan.meta.title)} ${shQuote(`Dreamports ${(HANDHELD_CONSOLES[plan.meta.consoleId] ?? HANDHELD_CONSOLES.gba).label} Dreamport`)} ${shQuote('Dreamports')} ${shQuote(toContainer(icon))} ${shQuote(toContainer(smdh))}`,
      `if ! out=$(3dsxtool ${shQuote(toContainer(elf))} ${shQuote(toContainer(artifactOut))} --smdh=${shQuote(toContainer(smdh))} 2>&1); then`,
      `  printf '%s\\n' "$out" >&2`,
      `  hex=$(printf '%s\\n' "$out" | sed -n 's/.*relSrc=\\([0-9A-Fa-f]*\\).*/\\1/p' | head -n 1)`,
      `  if [ -n "$hex" ]; then`,
      `    arm-none-eabi-objdump -dr ${shQuote(toContainer(elf))} | grep -B 4 -A 4 -i "$hex" | head -n 40 >&2 || true`,
      `  fi`,
      `  exit 1`,
      `fi`
    );
  }

  const scriptPath = join(workDir, 'build.sh');
  writeFileSync(scriptPath, `${lines.join('\n')}\n`);
  chmodSync(scriptPath, 0o755);
  return { scriptPath, elf };
}

/** Cross-compiles, packages, and optionally verifies one game for `vita`, `psp`, or `3ds`. */
export async function buildHandheldTarget({
  target,
  game = 'sonic-battle',
  outDir = join(LOCAL, 'packages', 'handhelds'),
  useDocker = false,
  verify = false,
} = {}) {
  if (!['vita', 'psp', '3ds'].includes(target)) {
    throw new Error(`Unsupported handheld target: ${target}`);
  }
  mkdirSync(outDir, { recursive: true });
  const workDir = join(LOCAL, 'tmp', `handheld-${target}-${game}-${process.pid}`);
  rmSync(workDir, { recursive: true, force: true });
  mkdirSync(workDir, { recursive: true });

  const plan = await generateHandheldSources(game, target, workDir);
  const titleId = vitaTitleId(plan.meta.gameId);

  let artifactOut = '';
  let smdhOut = null;
  if (target === 'vita') artifactOut = join(outDir, `${plan.meta.gameId}-vita.vpk`);
  else if (target === 'psp') artifactOut = join(outDir, `${plan.meta.gameId}-psp`, 'EBOOT.PBP');
  else {
    artifactOut = join(outDir, `${plan.meta.gameId}.3dsx`);
    smdhOut = join(outDir, `${plan.meta.gameId}.smdh`);
  }
  mkdirSync(dirname(artifactOut), { recursive: true });

  const { scriptPath } = emitTargetScript({
    target,
    plan,
    workDir,
    artifactOut,
    inContainer: useDocker,
  });

  if (useDocker) {
    const relScript = `/work/${relative(REPO, scriptPath).replace(/\\/g, '/')}`;
    const uid = typeof process.getuid === 'function' ? process.getuid() : 1000;
    const gid = typeof process.getgid === 'function' ? process.getgid() : 1000;
    runShell(
      'docker',
      ['run', '--rm', '--user', `${uid}:${gid}`, '-v', `${REPO}:/work`, '-w', '/work', DOCKER_IMAGES[target], 'sh', relScript],
      `build ${game} for ${target} in ${DOCKER_IMAGES[target]}`
    );
  } else {
    runShell('sh', [scriptPath], `build ${game} for ${target}`);
  }

  let report = null;
  if (target === 'vita') {
    const sfo = buildParamSfo({
      APP_VER: '01.00',
      ATTRIBUTE: 0,
      CATEGORY: 'gd',
      PSP2_DISP_VER: '01.000',
      STITLE: plan.meta.title.slice(0, 51),
      TITLE: plan.meta.title.slice(0, 127),
      TITLE_ID: titleId,
    });
    const icon = makeHandheldIconPng(128, 128);
    const eboot = readFileSync(join(workDir, 'eboot.bin'));
    writeZipArchive(
      [
        { name: 'eboot.bin', data: eboot, store: false },
        { name: 'sce_sys/param.sfo', data: sfo, store: false },
        { name: 'sce_sys/icon0.png', data: icon, store: false },
      ],
      artifactOut
    );
    if (verify) report = verifyVpk(artifactOut, titleId);
  } else if (target === 'psp') {
    const sfo = buildParamSfo({
      BOOTABLE: 1,
      CATEGORY: 'MG',
      DISC_ID: titleId,
      DISC_VERSION: '1.00',
      PSP_SYSTEM_VER: '1.00',
      TITLE: plan.meta.title.slice(0, 127),
    });
    const icon = makeHandheldIconPng(144, 80);
    const elfBuf = readFileSync(join(workDir, `${plan.meta.gameId}.psp.elf`));
    writeFileSync(artifactOut, buildPbpBuffer({ paramSfo: sfo, icon0Png: icon, elfBuf }));
    if (verify) report = verifyPbp(artifactOut);
  } else if (verify) {
    report = verify3dsx(artifactOut, smdhOut);
  }

  rmSync(workDir, { recursive: true, force: true });
  return { target, game: plan.meta.gameId, out: artifactOut, smdh: smdhOut, report };
}

function parseCli(argv) {
  const opts = {
    target: 'all',
    game: 'sonic-battle',
    outDir: join(LOCAL, 'packages', 'handhelds'),
    useDocker: false,
    verify: false,
  };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--target' && argv[i + 1]) opts.target = argv[++i];
    else if (a === '--game' && argv[i + 1]) opts.game = argv[++i];
    else if (a === '--out' && argv[i + 1]) opts.outDir = resolve(argv[++i]);
    else if (a === '--docker') opts.useDocker = true;
    else if (a === '--verify') opts.verify = true;
    else throw new Error(`Unknown or incomplete option: ${a}`);
  }
  return opts;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const opts = parseCli(process.argv.slice(2));
  const targets = opts.target === 'all' ? ['vita', 'psp', '3ds'] : [opts.target];
  const results = [];
  for (const t of targets) {
    results.push(await buildHandheldTarget({ ...opts, target: t }));
  }
  console.log(JSON.stringify({ ok: true, results }, null, 2));
}

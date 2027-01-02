// Builds a game written in C on its console's kit in C (kit/c/README.md): to WebAssembly, which its page runs, and for
// this computer, which runs the same C with no browser. Every console's kit is the base every console shares, kit/c/,
// with the console's own on top where it has one, as the Game Boy Advance has kit/gba/c/, the NES kit/nes/c/, the Game Boy and the Game Boy Color kit/gbc/c/, the
// PlayStation kit/ps1/c/, the PlayStation 2 kit/ps2/c/, the Super Nintendo kit/snes/c/, the Nintendo 64 kit/n64/c/ and
// the GameCube kit/gamecube/c/, and
// with console.h, made here from kit/consoles.js, on every console but the Game Boy Advance. WebAssembly is built with Clang and its linker as WebAssembly themselves,
// from npm (@yowasp/clang), so it needs nothing installed beyond `npm ci`, the same on every computer. A build for this
// computer needs its own C compiler, the one the proof tools already need (tools/README.md).
//
// Two things are done only for a game that asks for them, by what its C uses, and change nothing for one that doesn't
// (tools/README.md, The same-memory build). A game that includes "twins.h" gets it written from the addresses its
// functions' comments name: each twin's address in the original, and the table from an address to its twin. And a game
// that waits for the screen from inside a function, with the kit's kit_wait_frame, gets Binaryen's Asyncify pass over
// its WebAssembly, which is what lets C leave a function halfway and come back (kit/c/pause.c, lib/binaryen.mjs).

import { spawn, spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { copyFileSync, existsSync, mkdirSync, readFileSync, readdirSync, renameSync, rmSync, statSync, utimesSync, writeFileSync } from 'node:fs';
import { basename, dirname, isAbsolute, join, relative, resolve, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Worker, threadId } from 'node:worker_threads';
import { buildJobs } from './jobs.mjs';
import { hardwareJobs } from './at-once.mjs';
import { CONSOLES } from '../../kit/consoles.js';
import { loadClang } from './clang.mjs';
import { HERE } from './files.mjs';
import { LOCAL, REPO } from './paths.mjs';
import { ADDRESSES, pathsOf, PROOFS } from './proof-pieces.mjs';
import { stretchFiles } from './stretches.mjs';
import { librariesFile, versionLibraries } from './libraries.mjs';
import { BINARYEN_VERSION, binaryen } from './binaryen.mjs';
import { TABLE, twinTable, WRITES_TABLE } from './twin-table.mjs';
import { WASM2C_RUNTIME, runtimeSources, wasm2c } from './wasm2c.mjs';
import { readOriginal } from './proof-files.mjs';
import { scopeTwinsInTree } from './twins.mjs';
import { parseAchievementsList } from '../../src/lib/achievements-parse.mjs';

// a version's original.json as it reads it, or null for one that has none
const readOriginalOf = game => {
  try {
    return readOriginal(game);
  } catch {
    return null;
  }
};

/** The base every console's kit in C shares: kit.h, the copy, the save memory, the start point's words, memory and
 *  the picture, and what a console with no kit of its own runs on (console.c, native.c). */
export const C_BASE = fileURLToPath(new URL('../../kit/c/', import.meta.url));
export const LAUNCHER_DIR = fileURLToPath(new URL('../../launcher/', import.meta.url));
export const sharedLibExt = (target = process.platform) => (target === 'win32' ? '.dll' : target === 'darwin' ? '.dylib' : '.so');
/** Flags to build a shared library on `target`, defaulting to this computer; a Windows module links its compiler's
 *  own runtime statically so it needs only files Windows itself has beside it (docs/history/2938.md). */
export function sharedLibFlags(target = process.platform) {
  return target === 'win32'
    ? ['-shared', '-static']
    : target === 'darwin'
      ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden']
      : target === 'android'
        ? ['-shared', '-fPIC', '-fvisibility=hidden', '-Wl,-z,max-page-size=16384']
        : ['-shared', '-fPIC', '-fvisibility=hidden'];
}

// the consoles with a kit in C of their own, on top of the base: its folder and its sources. One with `header` also has
// console.h, and runs on a computer with the base's program for one (native.c), as a console with no kit of its own does
const OWN = {
  gba: {
    folder: fileURLToPath(new URL('../../kit/gba/c/', import.meta.url)), sources: ['gba.c', 'video.c', 'apu.c', 'm4a.c', 'sound.c', 'memory.c', 'bus.c', 'clock.c', 'stack.c', 'link.c'],
    // what the console's compiler takes for granted, which C written for it leans on: a char with no sign, and code
    // that reads a value through a pointer of another type or through address 0; and, as twins keep every value where
    // the console does, the colours, the video memory and the sprites' list at the console's addresses (gba.h)
    twinFlags: ['-funsigned-char', '-fno-strict-aliasing', '-fno-delete-null-pointer-checks', '-DGBA_CONSOLE_ADDRESSES'],
    // and in the function check, a game's own table of twins leaves an address with no twin to the check (twinsHeader)
    checkFlags: ['-DDP_TWIN_CHECK'],
    // a game keeps its own values above the BIOS's addresses, 0 to 0x3FFF, where the console's stack keeps what the
    // console's processor reads there (kit/gba/c/stack.c)
    gameFlags: ['-Wl,--global-base=16384'],
  },
  nds: { folder: fileURLToPath(new URL('../../kit/nds/c/', import.meta.url)), sources: ['nds.c', 'video.c', 'ipc.c', 'irq.c', 'dma.c', 'math.c', 'cart.c', 'sound.c'], header: true },
  nes: { folder: fileURLToPath(new URL('../../kit/nes/c/', import.meta.url)), sources: ['nes.c', 'ppu.c', 'apu.c'], header: true },
  gb: { folder: fileURLToPath(new URL('../../kit/gbc/c/', import.meta.url)), sources: ['gb.c', 'lcd.c', 'apu.c'], header: true },
  ps2: { folder: fileURLToPath(new URL('../../kit/ps2/c/', import.meta.url)), sources: ['ps2.c', 'gs.c', 'gs-memory.c', 'gif.c', 'ee.c', 'ee-kernel.c', 'floats.c', 'vu.c', 'bus.c', 'dmac.c', 'vif.c', 'mmi.c', 'iop.c', 'iop-bios.c', 'sif.c', 'spu2.c', 'pad.c', 'cdvd.c', 'mc.c'], header: true, checkFlags: ['-DDP_TWIN_CHECK'] },
  ps1: { folder: fileURLToPath(new URL('../../kit/ps1/c/', import.meta.url)), sources: ['ps1.c', 'gpu.c', 'draw.c', 'sound.c', 'pad.c', 'clock.c', 'cd.c'], header: true,
    // psx_gpu, which draw.c builds as one with itself, dfsound, which sound.c does, and the emulator's CD drive, which
    // cd.c does, each in a folder of its own that isn't on the include path
    trees: ['psx_gpu', 'dfsound', 'cdrom'],
    // what never waits for the disc or the screen, as it never reaches the game's code, the clock or the disc: psx_gpu
    // and dfsound, which the pass that makes waits work leaves as they are, as it takes most of a build's time
    // otherwise and slows drawing and mixing (withWaits)
    neverWait: ['draw.c', 'sound.c'],
    // the few C library headers psx_gpu, dfsound and the CD drive take, which the kit built to WebAssembly has no other of
    includes: ['libc'] },
  // the function check builds it noting each read and write of the hardware, to compare with the original's; and a game
  // keeps its own values above the console's 16 MB, as its C keeps the console's at their own addresses (snes.h)
  snes: { folder: fileURLToPath(new URL('../../kit/snes/c/', import.meta.url)), sources: ['snes.c', 'ppu.c', 'dma.c', 'apu.c', 'dsp.c', 'timing.c', 'frame.c'], header: true, checkFlags: ['-DDP_TWIN_CHECK'], gameFlags: ['-Wl,--global-base=16777216', '-Wl,--initial-memory=33554432'] },
  // a game keeps its own values above the console's memory, which is at the console's own addresses, the scratchpad
  // from 64 KB, the video memory from 64 MB and the main memory up to 192 MB (kit/psp/c/memory.c)
  psp: { folder: fileURLToPath(new URL('../../kit/psp/c/', import.meta.url)), sources: ['psp.c', 'memory.c', 'kernel.c', 'display.c', 'ctrl.c', 'audio.c', 'ge.c', 'sync.c', 'mutex.c', 'vfpu.c'], header: true, trees: ['vfpu'], gameFlags: ['-Wl,--global-base=201326592', '-Wl,--initial-memory=218103808'] },
  n64: {
    folder: fileURLToPath(new URL('../../kit/n64/c/', import.meta.url)), sources: ['n64.c', 'rsp.c', 'vu.c', 'rdp.c', 'vi.c'], header: true,
    // the function check builds it with each read and write the processor's own load or store, which its pass over
    // the module sends to the console's memory, so a twin written on the kit is checked as it plays (n64.c)
    checkFlags: ['-DDP_TWIN_CHECK'],
    // a char with no sign, as IDO, which most of its games were built with, has it, code that reads a value through a
    // pointer of another type or through address 0, and no two stores the compiler sees side by side made into one, as
    // the fold pass turns round each number by its own size, which two merged in the module's own order would undo
    // (wasm-fold.mjs)
    twinFlags: ['-funsigned-char', '-fno-strict-aliasing', '-fno-delete-null-pointer-checks', '-mllvm', '-combiner-store-merging=false'],
  },
  gamecube: {
    folder: fileURLToPath(new URL('../../kit/gamecube/c/', import.meta.url)), sources: ['gamecube.c', 'vi.c', 'audio.c', 'si.c', 'floats.c'], header: true,
    // the function check builds it with each read and write the processor's own load or store, which its pass over
    // the module sends to the console's memory, so a twin written on the kit is checked as it plays (gamecube.c); and
    // no two stores the compiler sees side by side made into one, as the fold pass turns round each number by its own
    // size, which two merged in the module's own order would undo (wasm-fold.mjs)
    checkFlags: ['-DDP_TWIN_CHECK'],
    twinFlags: ['-mllvm', '-combiner-store-merging=false'],
  },
};

// the Game Boy Color's kit is the Game Boy's: one kit for both, as they share nearly all their hardware
OWN.gbc = OWN.gb;

const ident = name => name.toUpperCase().replace(/[^A-Z0-9]/g, '_');

/** console.h for a console with no kit in C of its own, from what kit/consoles.js says of it. */
export function consoleHeader(id) {
  const machine = CONSOLES[id];
  const [width, height] = machine.screen, [ticks, clock] = machine.frame;
  return `// The ${machine.name} as kit/consoles.js has it, for a game in C on it (kit/c/README.md). The build writes this from
// kit/consoles.js, so the two always agree, and nothing of it is kept in the repository.

#ifndef DREAMPORTS_CONSOLE_H
#define DREAMPORTS_CONSOLE_H

#include "kit.h"

#define CONSOLE "${id}"
// its screen, unless the game's original.json says another
#define SCREEN_W ${width}
#define SCREEN_H ${height}
// a frame lasts CONSOLE_FRAME_TICKS ticks of a clock of CONSOLE_CLOCK a second
#define CONSOLE_FRAME_TICKS ${ticks}
#define CONSOLE_CLOCK ${clock}
// how many sound samples it plays a second
#define CONSOLE_SOUND_RATE ${machine.sound}
// and the most a second can hold, a whole number, where the rate isn't one, as the Nintendo DS's
#define CONSOLE_SOUND_MOST ${Math.ceil(machine.sound)}
${machine.screens ? `
// its screens in the picture, one above the other, and the one that's touched (kit_touch, kit.h)
#define SCREEN_COUNT ${machine.screens.length}
${machine.screens.map(([left, top, across, down], n) => `#define SCREEN_${n}_X ${left}\n#define SCREEN_${n}_Y ${top}\n#define SCREEN_${n}_W ${across}\n#define SCREEN_${n}_H ${down}`).join('\n')}
#define TOUCHED_SCREEN ${machine.touch}
` : ''}
// its buttons as game_step gets them, a bit each, held or not
enum {
${machine.buttons.map((name, bit) => `  BUTTON_${ident(name)} = 1 << ${bit},`).join('\n')}
};
#define BUTTON_COUNT ${machine.buttons.length}

// what a game defines, which the kit calls:
/** once, with the player's copy in kit_copy */
void game_start(void);
/** every frame, with the buttons held */
void game_step(uint32_t buttons);
/** after the frames the page runs at once, to show the last of them: into kit_screen(width, height), at the game's size */
void game_draw(void);
/** \`count\` samples of what plays next, left and right, each -1 to 1, which start as silence */
void game_sound(float *left, float *right, int count);

#endif
`;
}

/** A console's kit in C: the folders a game's C includes it from, the kit's sources a game is built with besides its
 *  own (`native` also has its program for this computer, and leaves out what only WebAssembly needs), `own`, whether
 *  the console has a kit of its own, and `twinFlags`, what the compiler is also asked for C written as the console's
 *  own compiler reads it, a game's twins: by the build, for a game that includes "twins.h", and by the function check. */
export function cKit(id) {
  const kit = kitOf(id);
  // The computer's side of `native`: the host, which does what the page does, and the kit's program for a computer. A
  // program built from the game's own module (buildNative's `module`), `forModule`, has that alone, with what calls the
  // module (host-module.c), as the game and its kit are in the module; a test with its own program and page side takes
  // the rest, `kitAlone`.
  const computer = file => /[\\/](host[^\\/]*|native)\.c$/.test(file);
  const hostFiles = kit.native.filter(file => /[\\/]host(-disc|-unpack)?\.c$/.test(file));
  const nonNative = kit.native.filter(file => !/[\\/](native|host-prove)\.c$/.test(file));
  return {
    ...kit,
    forModule: [...kit.native.filter(computer), join(C_BASE, 'host-module.c')],
    kitAlone: kit.native.filter(file => !computer(file)),
    launcherHost: {
      direct: [...nonNative, join(C_BASE, 'host-launcher.c')],
      module: [...hostFiles, join(C_BASE, 'host-module.c'), join(C_BASE, 'host-launcher.c')],
    },
  };
}

function kitOf(id) {
  if (!CONSOLES[id]) throw new Error(`There's no console called ${id} in kit/consoles.js, so there's no kit in C for it.`);
  const own = OWN[id];
  const base = name => join(C_BASE, name);
  // the player's disc, for a console whose games come on one (disc.h)
  const disc = CONSOLES[id].disc ? [base('disc.c')] : [];
  // and what reads it from a file on a computer, where the page reads it in the browser (host-disc.h), and unpacks a
  // CSO's or a CHD's pieces (host-unpack.h), with the word
  // that tells the program for a computer it has one
  const hostDisc = CONSOLES[id].disc ? [base('host-disc.c'), base('host-unpack.c')] : [], computerFlags = CONSOLES[id].disc ? ['-DKIT_DISC'] : [];
  if (own && !own.header) {
    const sources = [base('kit.c'), base('pause.c'), base('libc.c'), ...disc, ...own.sources.map(name => join(own.folder, name))];
    return { id, own: true, folders: [C_BASE, own.folder, ...(own.includes ?? []).map(name => join(own.folder, name))], trees: (own.trees ?? []).map(name => join(own.folder, name)), sources, native: [...sources.filter(f => !f.endsWith('libc.c')), base('host.c'), base('host-prove.c'), ...hostDisc, join(own.folder, 'native.c')], computerFlags, twinFlags: own.twinFlags ?? [], checkFlags: own.checkFlags ?? [], gameFlags: own.gameFlags ?? [], neverWait: (own.neverWait ?? []).map(name => join(own.folder, name)) };
  }
  // console.h, written where the tools keep what they make, once it says something new
  const made = join(LOCAL, 'c', id);
  const header = join(made, 'console.h'), text = consoleHeader(id);
  if (!existsSync(header) || readFileSync(header, 'utf8') !== text) {
    mkdirSync(made, { recursive: true });
    writeFileSync(header, text);
  }
  if (own) {
    const sources = [base('kit.c'), base('pause.c'), base('libc.c'), ...disc, ...(own.generalPage ? [base('console.c')] : []), ...own.sources.map(name => join(own.folder, name))];
    return { id, own: true, folders: [C_BASE, made, own.folder, ...(own.includes ?? []).map(name => join(own.folder, name))], trees: (own.trees ?? []).map(name => join(own.folder, name)), sources, native: [...sources.filter(f => !f.endsWith('libc.c')), base('host.c'), base('host-prove.c'), ...hostDisc, base('native.c')], computerFlags, twinFlags: own.twinFlags ?? [], checkFlags: own.checkFlags ?? [], gameFlags: own.gameFlags ?? [], neverWait: (own.neverWait ?? []).map(name => join(own.folder, name)) };
  }
  const sources = [base('kit.c'), base('pause.c'), base('libc.c'), ...disc, base('console.c')];
  return { id, own: false, folders: [C_BASE, made], sources, native: [base('kit.c'), base('pause.c'), ...disc, base('console.c'), base('host.c'), base('host-prove.c'), ...hostDisc, base('native.c')], computerFlags, twinFlags: [] };
}

/** How every build of a game's C works it out, the function check's too (../gba/twin.mjs): made fast the same way, and
 *  with the same arithmetic everywhere. */
export const SAME_FLAGS = ['-O2', '-fwrapv'];
/** What every build to WebAssembly asks for: no library but the kit's, and the instructions every browser the site
 *  supports has. */
export const WASM_FLAGS = ['--target=wasm32', '-ffreestanding', '-nostdlib', '-mbulk-memory', '-msign-ext', '-mnontrapping-fptoint'];
// what a game's builds ask of its C besides: C11, and warnings that catch a slip
const FLAGS = ['-std=c11', ...SAME_FLAGS, '-Wall', '-Wextra', '-Wno-unused-parameter'];
const inRepo = path => relative(REPO, path).split(sep).join('/');

// a kit's folders that its own files include from by their path, without them being on the include path
const TREES = Object.values(OWN).flatMap(own => (own.trees ?? []).map(name => ({ kit: resolve(own.folder), folder: join(own.folder, name) })));

// every .c and .h file in the folders the sources are in and in the kit's, and in the folders a kit's own files include
// from by their path, in folders as they are in the repository, for the compiler's own
function filesFor(sources, folders) {
  const tree = {}, all = [...folders, ...sources.map(dirname)];
  const trees = TREES.filter(each => all.some(folder => resolve(folder) === each.kit)).map(each => each.folder);
  for (const folder of new Set([...all, ...trees])) {
    let place = tree;
    for (const part of relative(REPO, folder).split(sep).filter(Boolean)) place = place[part] ??= {};
    // and the tables a kit's C takes in whole with #embed, as the PlayStation Portable's vector unit's
    for (const name of readdirSync(folder)) if (/\.([ch]|dat)$/.test(name)) place[name] = readFileSync(join(folder, name));
  }
  return tree;
}

const sha1 = bytes => createHash('sha1').update(bytes).digest('hex');

// What each module built inside the repository came from, and what came out, so the same C is never built twice:
// .dreamports/c/built.json, on this computer only. A whole game's proof opens the game once per recording, and a
// large game takes seconds to build each time.
const BUILT = join(LOCAL, 'c', 'built.json');
function readBuilt() {
  try {
    return JSON.parse(readFileSync(BUILT, 'utf8'));
  } catch {
    return {};
  }
}
function remember(key, row) {
  const built = readBuilt();
  built[key] = row;
  for (const other of Object.keys(built)) if (!existsSync(join(REPO, other))) delete built[other];
  mkdirSync(dirname(BUILT), { recursive: true });
  const part = `${BUILT}.${process.pid}-${threadId}.part`;
  writeFileSync(part, `${JSON.stringify(built, null, 2)}\n`);
  renameSync(part, BUILT);
}

// the compiler's own version, or null when it isn't installed
function compilerVersion() {
  try {
    return JSON.parse(readFileSync(join(REPO, 'node_modules', '@yowasp', 'clang', 'package.json'), 'utf8')).version;
  } catch {
    return null;
  }
}

/** Everything a build to WebAssembly comes from, as one hash: every file the compiler is given (`files`, folders of
 *  names and bytes, as filesFor makes them), how it's asked (`args`) and which compiler it is. */
export function buildFingerprint(files, args, compiler) {
  const hash = createHash('sha1').update(JSON.stringify([compiler, args]));
  const walk = (folder, path) => {
    for (const name of Object.keys(folder).sort()) {
      const at = `${path}/${name}`;
      if (Buffer.isBuffer(folder[name])) hash.update(`\0${at}\0${folder[name].length}\0`).update(folder[name]);
      else walk(folder[name], at);
    }
  };
  walk(files, '');
  return hash.digest('hex');
}

// the builds going on now, by what they write, so two that ask for the same one at once share it
const building = new Map();

// Each kit source built to an object once, and kept by everything it's built from, so every game's build, and every
// run of the function check, links it as it is: the PlayStation's draw.c, which builds psx_gpu, takes a minute and a
// half to build to WebAssembly, the same in every game. A kept object no build has asked for in two weeks goes.
const OBJECTS = join(LOCAL, 'c', 'objects');
const MODULES = join(LOCAL, 'c', 'modules');
const KEPT_DAYS = 14;

const prunedFolders = new Set();

function writeKeptFile(folder, file, bytes) {
  mkdirSync(folder, { recursive: true });
  const part = `${file}.${process.pid}-${threadId}.part`;
  writeFileSync(part, bytes);
  renameSync(part, file);
  if (prunedFolders.has(folder)) return;
  prunedFolders.add(folder);
  const old = Date.now() - KEPT_DAYS * 24 * 3600 * 1000;
  for (const name of readdirSync(folder)) {
    try {
      if (statSync(join(folder, name)).mtimeMs < old) rmSync(join(folder, name), { force: true });
    } catch {}
  }
}

// Flatten a nested filesFor tree into a Map<repoRelPath, Buffer>.
function flattenTree(tree, prefix = '', out = new Map()) {
  for (const [name, value] of Object.entries(tree)) {
    const at = prefix ? `${prefix}/${name}` : name;
    if (Buffer.isBuffer(value)) out.set(at, value);
    else flattenTree(value, at, out);
  }
  return out;
}

// Conservative set of files in `flat` reachable from `start` via #include / #embed / __has_include.
// Mirrors tools/gba/stack.mjs reachedFrom: matches by basename (superset of what clang can include),
// falling back to all files if a dynamic macro include is present.
function reachedFromFiles(start, flat) {
  const named = new Map();
  for (const path of flat.keys()) {
    const name = path.split('/').pop();
    if (!named.has(name)) named.set(name, []);
    named.get(name).push(path);
  }
  const found = new Set([start]), queue = [start];
  while (queue.length) {
    const buf = flat.get(queue.pop());
    if (!buf) continue;
    const text = buf.toString('latin1').replace(/\\\r?\n/g, '');
    const take = target => {
      for (const path of named.get((target[1] ?? target[2]).split(/[\\/]/).pop()) ?? []) {
        if (found.has(path)) continue;
        found.add(path);
        queue.push(path);
      }
    };
    for (const [code, strict] of [[text, false], [text.replace(/\/\*[^]*?\*\/|\/\/[^\n]*/g, ' '), true]]) {
      for (const [, rest] of code.matchAll(/(?:#|%:)[ \t]*(?:include_next|include|import|embed)\b([^\n]*)/g)) {
        const target = /^[ \t]*(?:"([^"\n]+)"|<([^>\n]+)>)/.exec(rest);
        if (target) take(target);
        else if (strict) return [...flat.keys()].sort();
      }
      for (const asked of code.matchAll(/__has_(?:include_next|include|embed)\b/g)) {
        const target = /^\s*\(\s*(?:"([^"\n]+)"|<([^>\n]+)>)/.exec(code.slice(asked.index + asked[0].length));
        if (target) take(target);
        else if (strict && !/(?:defined\s*\(?\s*|(?:#|%:)\s*ifn?def\s+)$/.test(code.slice(Math.max(0, asked.index - 40), asked.index))) return [...flat.keys()].sort();
      }
    }
  }
  return [...found].sort();
}

function subsetTree(paths, flat) {
  const tree = {};
  for (const path of paths) {
    const parts = path.split('/');
    let place = tree;
    for (let i = 0; i < parts.length - 1; i++) place = place[parts[i]] ??= {};
    place[parts.at(-1)] = flat.get(path);
  }
  return tree;
}

/** The object `make()` builds, `{ made }`, or what went wrong, `{ error }`, from the compiler's file tree `files` and
 *  what it's asked, `args`: kept in .dreamports/c/objects/ by all three and the compiler's version, so it's made once,
 *  and again only when one of those changes. The compiler runs with no file but those in `files`, every file of each
 *  folder on its include path and of the kit's own folders it includes from by their path, so every header a source
 *  can include is in the key, as is every flag and define in `args`. With no compiler installed, nothing is kept. */
export async function keptObject(files, args, make, keyFiles = files) {
  const compiler = compilerVersion(), file = compiler ? join(OBJECTS, `${buildFingerprint(keyFiles, args, compiler)}.o`) : null;
  if (file && existsSync(file)) {
    // a kept object's time is when a build last took it
    const now = new Date();
    utimesSync(file, now, now);
    return { made: readFileSync(file) };
  }
  const built = await make();
  if (file && built.made) writeKeptFile(OBJECTS, file, built.made);
  return built;
}

// whether a source is the kit's own, the base's or a console's, which keptObject keeps the object of
const KIT_FOLDERS = [C_BASE, ...Object.values(OWN).map(own => own.folder)].map(folder => resolve(folder));
const ofKit = source => KIT_FOLDERS.some(folder => !relative(folder, resolve(source)).startsWith('..'));

/** Builds `sources` (paths of .c files) to the WebAssembly module `out`, with the kit's `folders` to include it from,
 *  as cKit gives them, `flags`, anything more the compiler is asked, and `addressOf(name)`, where the console keeps a
 *  value the C names and doesn't define, or null. The kit's own sources come from their kept objects (keptObject). A
 *  module inside the repository that was built from the same files, asked the same way of the same compiler, is left
 *  as it is, with nothing printed. `as` asks for something else of the same C: 'marked', the module saying which of its
 *  functions ran, or 'functions', what they are, as JSON, for which nothing past the linker runs (wasm-functions.mjs). */
export function buildWasm(sources, out, kit) {
  if (!building.has(out)) building.set(out, build(sources, out, kit).finally(() => building.delete(out)));
  return building.get(out);
}

// what a build of another kind than the game's own is asked besides, which names it apart: its kind and what makes it
const otherKind = as => (as === 'game' ? [] : ['--as', as, sha1(`${readFileSync(new URL('./wasm-functions.mjs', import.meta.url))}${tableIn}`)]);

async function build(sources, out, { folders, flags = [], addressOf = null, codeOf = null, neverWait = [], cacheKey, table = null, as = 'game' }) {
  // the compiler runs in a folder of its own, with the repository's C at the same paths
  const files = filesFor(sources, folders), name = basename(out);
  const linkArgs = ['clang', ...WASM_FLAGS, ...FLAGS, ...flags,
    // with addresses to place, the linker leaves what says where each one goes, and a name nothing defines for them
    ...folders.flatMap(folder => ['-I', inRepo(folder)]), '-Wl,--no-entry', '-Wl,-z,stack-size=1048576', ...(addressOf ? ['-Wl,--emit-relocs', '-Wl,--allow-undefined'] : as === 'game' ? ['-Wl,--strip-all'] : ['-Wl,--emit-relocs'])];
  const args = [...linkArgs, '-o', name, ...sources.map(inRepo)];
  // canonical cache args independent of output path/filename so site/share/temp builds reuse cached modules, and how
  // the wait pass takes the page's imports, which a module built before #2244 took as able to wait (withWaits)
  const cacheArgs = [...linkArgs, '-o', 'game.wasm', ...sources.map(inRepo), ...(addressOf ? ['--twins', cacheKey ?? ''] : []), ...(neverWait.length ? ['--never-wait', ...neverWait.map(inRepo)] : []), '--binaryen', BINARYEN_VERSION, ...otherKind(as), '--imports-never-wait'];
  // only what's built inside the repository is remembered: anywhere else, such as a test's own folder, it's built each time
  const key = relative(REPO, out).split(sep).join('/'), compiler = compilerVersion();
  const from = compiler && !key.startsWith('../') && !isAbsolute(key) ? buildFingerprint(files, cacheArgs, compiler) : null;
  if (from && existsSync(out)) {
    const was = readBuilt()[key];
    if (was?.from === from && was.module === sha1(readFileSync(out)) && (was.pass ?? BINARYEN_VERSION) === BINARYEN_VERSION) return out;
  }
  const cached = from && ((!addressOf && !codeOf) || cacheKey !== undefined) ? join(MODULES, `${from}.${as === 'functions' ? 'json' : 'wasm'}`) : null;
  if (cached && existsSync(cached)) {
    const now = new Date();
    utimesSync(cached, now, now);
    const bytes = readFileSync(cached);
    mkdirSync(dirname(out), { recursive: true });
    writeFileSync(out, bytes);
    remember(key, { from, module: sha1(bytes), pass: BINARYEN_VERSION });
    return out;
  }
  const { runClang } = await loadClang();
  let made, said = '';
  const stderr = bytes => { if (bytes) said += Buffer.from(bytes).toString('utf8'); };
  // Every C source (kit, shared library, and game) is compiled to its own cached object keyed only by
  // the file itself plus headers it can include, so editing one C file in a 169-file game compiles only 1 file.
  // When multiple files miss the disk cache (e.g. cold build or header edit), compile misses in parallel workers.
  const compileArgs = [...WASM_FLAGS.filter(flag => flag !== '-nostdlib'), ...FLAGS, ...flags.filter(flag => !flag.startsWith('-Wl,')), ...folders.flatMap(folder => ['-I', inRepo(folder)])];
  const flatFiles = flattenTree(files);
  const forcedInclude = compileArgs.some(arg => /^-(include|imacros)/.test(arg));
  const objects = {}, own = [];
  // the functions the kit's sources that never wait define, as many times as each name is defined there
  const never = new Map(), neverFrom = new Map(), waitless = neverWait.map(source => resolve(source));
  const units = [];
  const misses = [];
  const now = new Date();
  for (const source of sources) {
    const rel = inRepo(source);
    if (!flatFiles.has(rel)) {
      own.push(rel);
      continue;
    }
    const reachedPaths = forcedInclude ? [...flatFiles.keys()].sort() : reachedFromFiles(rel, flatFiles);
    const tree = forcedInclude ? files : subsetTree(reachedPaths, flatFiles);
    const keyFlat = scopeTwinsInTree(reachedPaths, flatFiles);
    const keyTree = keyFlat === flatFiles ? tree : subsetTree(reachedPaths, keyFlat);
    const ask = ['clang', ...compileArgs, '-c', rel, '-o', 'object.o'];
    const cacheFile = compiler ? join(OBJECTS, `${buildFingerprint(keyTree, ask, compiler)}.o`) : null;
    const slot = units.length;
    if (cacheFile && existsSync(cacheFile)) {
      try { utimesSync(cacheFile, now, now); } catch {}
      units.push({ source, rel, made: readFileSync(cacheFile), cacheFile });
    } else {
      const entry = { source, rel, tree, ask, cacheFile, made: null, error: null, said: '' };
      units.push(entry);
      misses.push(slot);
    }
  }
  if (misses.length >= 4) {
    const workersCount = hardwareJobs({ wanted: misses.length, max: 6, bytesEach: 220 * 1024 * 1024 });
    const workerUrl = new URL('./wasm-compile-worker.mjs', import.meta.url);
    const queue = [...misses];
    await new Promise((resolveAll, rejectAll) => {
      const pool = [];
      let remaining = misses.length, done = false;
      const cleanup = () => { for (const w of pool) w.terminate(); };
      for (let i = 0; i < workersCount; i++) {
        const w = new Worker(workerUrl);
        pool.push(w);
        const dispatch = () => {
          if (done || !queue.length) return;
          const idx = queue.shift();
          const u = units[idx];
          w.postMessage({ index: idx, ask: u.ask, tree: u.tree });
        };
        w.on('message', msg => {
          if (msg.ready) return dispatch();
          const u = units[msg.index];
          if (msg.error) u.error = msg.error;
          else {
            u.made = Buffer.from(msg.made);
            u.said = msg.said || '';
            if (u.cacheFile) writeKeptFile(OBJECTS, u.cacheFile, u.made);
          }
          remaining--;
          if (remaining === 0) {
            done = true;
            cleanup();
            resolveAll();
          } else dispatch();
        });
        w.on('error', err => {
          if (done) return;
          done = true;
          cleanup();
          rejectAll(err);
        });
      }
    });
  } else {
    for (const idx of misses) {
      const u = units[idx];
      let object, unitSaid = '';
      const unitStderr = bytes => { if (bytes) unitSaid += Buffer.from(bytes).toString('utf8'); };
      try {
        object = await runClang(u.ask, u.tree, { stdout: unitStderr, stderr: unitStderr });
      } catch (error) {
        u.error = unitSaid.trim() || String(error.message ?? error).trim();
        continue;
      }
      u.said = unitSaid.trim();
      if (object?.['object.o']) {
        u.made = Buffer.from(object['object.o']);
        if (u.cacheFile) writeKeptFile(OBJECTS, u.cacheFile, u.made);
      } else {
        u.error = unitSaid.trim() || 'the compiler wrote nothing.';
      }
    }
  }
  for (const u of units) {
    if (u.error) throw new Error(`The C didn't build to WebAssembly:\n${u.error}`);
    if (u.said) said += `${u.said}\n`;
    objects[`${Object.keys(objects).length}.o`] = u.made;
    if (waitless.includes(resolve(u.source))) {
      for (const name of definedFunctions(u.made)) {
        never.set(name, (never.get(name) ?? 0) + 1);
        neverFrom.set(name, u.rel);
      }
    }
  }
  const link = [...args.slice(0, args.length - sources.length), ...own, ...Object.keys(objects).map(object => `__kit_objects/${object}`)];
  const linkTree = own.length ? { ...files, __kit_objects: objects } : { __kit_objects: objects };
  try {
    made = await runClang(link, linkTree, { stdout: stderr, stderr });
  } catch (error) {
    throw new Error(`The C didn't build to WebAssembly:\n${said.trim() || String(error.message ?? error).trim()}`);
  }
  // the marked one is built beside the game's own, which says it all
  if (said.trim() && as !== 'marked' && as !== 'relocs') console.log(said.trim());
  if (!made?.[name]) throw new Error('The C didn\'t build to WebAssembly, and the compiler didn\'t say why.');
  const functions = as === 'game' || as === 'relocs' ? null : await import('./wasm-functions.mjs');
  if (as === 'relocs') {
    const bytes = Buffer.from(made[name]);
    mkdirSync(dirname(out), { recursive: true });
    writeFileSync(out, bytes);
    if (cached) writeKeptFile(MODULES, cached, bytes);
    if (from) remember(key, { from, module: sha1(bytes) });
    return out;
  }
  if (as === 'functions') {
    const found = functions.functionsOf(made[name], { addressOf: addressOf ?? undefined, codeOf: codeOf ?? undefined, table: codeOf ? TWIN_FINDER : null });
    const said = Buffer.from(JSON.stringify({ ...found, ...table }));
    mkdirSync(dirname(out), { recursive: true });
    writeFileSync(out, said);
    if (cached) writeKeptFile(MODULES, cached, said);
    if (from) remember(key, { from, module: sha1(said) });
    return out;
  }
  let linked = addressOf ? await atAddresses(made[name], addressOf, codeOf) : made[name];
  if (as === 'marked') linked = functions.markedModule(linked);
  const waits = waitsInside(linked);
  let module = linked;
  if (waits && never.size) {
    // the pass finds the functions by their names, which the linker drops, so the module is linked again with them
    const named = addressOf || as !== 'game' ? linked : (await runClang(link.filter(arg => arg !== '-Wl,--strip-all'), linkTree, { stdout: stderr, stderr }))[name];
    // a name defined anywhere else too, in the game's own C, isn't left out, as that function may wait
    const graph = callGraph(named), counts = functionNames(graph);
    const leftOut = [...never].filter(([each, times]) => counts.get(each) === times).map(([each]) => each);
    // and what the kit says never waits mustn't reach a wait, through anything it calls: if it did, the pass would leave
    // it as it is, and a wait under it would break the game's stack
    const waiting = waitingAfterAll(graph, leftOut);
    if (waiting) {
      throw new Error(`The C didn't build to WebAssembly: ${neverFrom.get(waiting.name)} is among the kit's sources that never wait (neverWait in tools/lib/c.mjs), but its ${waiting.name} can wait: ${waiting.way.join(' → ')}.`);
    }
    module = await withWaits(named, leftOut);
  } else if (waits) {
    module = await withWaits(linked);
  }
  mkdirSync(dirname(out), { recursive: true });
  writeFileSync(out, module);
  if (cached) writeKeptFile(MODULES, cached, module);
  if (from) remember(key, { from, module: sha1(module), ...(waits ? { pass: BINARYEN_VERSION } : {}) });
  return out;
}

// A module whose C names values it doesn't define, each put where the console keeps it, as the function check puts
// them (wasm-addresses.mjs): so a twin names a value of the console's memory as plain C does, with `extern`, in the
// game's build too. A name with no address stops the build, as a linker would.
// what a game's twins.h calls for an address with no twin, which the page gives (kit/c/game.js) and a computer's
// program too (moduleNames): it stops the game, naming the address
const NO_TWIN = 'kit_no_twin';
export const TWIN_FINDER = 'kit_twin';

async function atAddresses(module, addressOf, codeOf = null) {
  const { placeAddresses } = await import('./wasm-addresses.mjs');
  // a game of twins keeps a function's address as the original's and calls through it to the twin, through its table
  // (twins.h's TWIN_TABLE), as the function check does: so the same C keeps the same memory in the game too
  const placed = placeAddresses({ module, addressOf, ...(codeOf ? { codeOf, translate: TWIN_FINDER, own: name => name === TWIN_FINDER } : {}) });
  // a function of the original the C calls and doesn't define yet is left for the page, which stops the game if it's
  // ever called (kit/c/game.js), as it does for an address with no twin, through kit_no_twin (twins.h)
  const called = WebAssembly.Module.imports(new WebAssembly.Module(placed.module)).filter(each => each.module === 'env' && each.name !== NO_TWIN && addressOf(each.name) === null).map(each => each.name);
  if (placed.missing.length || called.length) {
    throw new Error(`The C didn't build to WebAssembly: nothing defines ${[...placed.missing, ...called].join(', ')}${placed.missing.length ? ', and the game\'s proof/addresses/ gives no address for a value of that name' : ''}.`);
  }
  return Buffer.from(placed.module);
}

// whether a module's C waits from inside a function: the kit's pause.c is in it, with the four calls it makes to the pass
const waitsInside = module => WebAssembly.Module.imports(new WebAssembly.Module(module)).some(each => each.module === 'asyncify');

// the functions a WebAssembly object of the compiler's defines, by name, from its symbol table (the linking section's,
// as WebAssembly's tool conventions write it)
function definedFunctions(object) {
  const sections = WebAssembly.Module.customSections(new WebAssembly.Module(object), 'linking');
  const names = [];
  if (!sections.length) return names;
  const bytes = new Uint8Array(sections[0]);
  let at = 0;
  const number = () => {
    let value = 0, shift = 0, byte;
    do {
      byte = bytes[at++];
      value += (byte & 0x7F) * 2 ** shift;
      shift += 7;
    } while (byte & 0x80);
    return value;
  };
  const text = () => {
    const length = number();
    at += length;
    return Buffer.from(bytes.subarray(at - length, at)).toString('utf8');
  };
  number();
  while (at < bytes.length) {
    const kind = bytes[at++], end = number() + at;
    // the symbol table: a function's, a global's, an event's or a table's index, and its name when it's defined or
    // named; a value's name and, when defined, where; a section's index
    if (kind === 8) {
      for (let count = number(); count > 0; count--) {
        const type = bytes[at++], flags = number(), defined = !(flags & 0x10);
        if (type === 1) {
          text();
          if (defined) number(), number(), number();
        } else if (type === 3) {
          number();
        } else {
          number();
          if (defined || flags & 0x40) {
            const name = text();
            if (type === 0 && defined) names.push(name);
          }
        }
      }
    }
    at = end;
  }
  return names;
}

// A module's functions as their calls join them: each function's name, from its name section, the functions it calls,
// and the types it calls through a pointer, which can be any function of the table of that type; the table's
// functions by type; and which functions are the imports a wait ends a frame with (kit/c/pause.c's
// asyncify.start_unwind). Every instruction is read, so a call can't be missed: one this doesn't know stops the build.
function callGraph(module) {
  const bytes = new Uint8Array(module), types = [], imports = [], kinds = [], calls = [], through = [], table = new Map();
  const names = new Map();
  let at = 8;
  const number = () => {
    let value = 0, shift = 0, byte;
    do {
      byte = bytes[at++];
      value += (byte & 0x7F) * 2 ** shift;
      shift += 7;
    } while (byte & 0x80);
    return value;
  };
  const text = () => {
    const length = number();
    at += length;
    return Buffer.from(bytes.subarray(at - length, at)).toString('utf8');
  };
  const limits = () => { if (bytes[at++] & 1) number(); number(); };
  // a constant expression, to its end, giving the function a ref.func names
  const constant = () => {
    let refers = null;
    for (;;) {
      const op = bytes[at++];
      if (op === 0x0B) return refers;
      if (op === 0xD2) refers = number();
      else if (op === 0x44) at += 8;
      else if (op === 0x43) at += 4;
      else if (op === 0xD0) at++;
      else number();
    }
  };
  // a function's code: what it calls, and the types it calls through a pointer
  const code = (end, called, typed) => {
    const count = number();
    for (let i = 0; i < count; i++) number(), at++;
    while (at < end) {
      const op = bytes[at++];
      if (op === 0x02 || op === 0x03 || op === 0x04) {
        if (bytes[at] === 0x40 || (bytes[at] >= 0x6F && bytes[at] <= 0x7F)) at++;
        else number();
      } else if (op === 0x0C || op === 0x0D || (op >= 0x20 && op <= 0x26) || op === 0xD2) {
        number();
      } else if (op === 0x0E) {
        for (let n = number() + 1; n > 0; n--) number();
      } else if (op === 0x10 || op === 0x12) {
        called.add(number());
      } else if (op === 0x11 || op === 0x13) {
        typed.add(types[number()]);
        number();
      } else if (op === 0x1C) {
        at += number();
      } else if (op >= 0x28 && op <= 0x3E) {
        number(), number();
      } else if (op === 0x3F || op === 0x40 || op === 0xD0) {
        at++;
      } else if (op === 0x41 || op === 0x42) {
        number();
      } else if (op === 0x43) {
        at += 4;
      } else if (op === 0x44) {
        at += 8;
      } else if (op === 0xFC) {
        const sub = number();
        if (sub === 8) number(), at++;
        else if (sub === 9 || sub === 13 || (sub >= 15 && sub <= 17)) number();
        else if (sub === 10 || sub === 12 || sub === 14) number(), number();
        else if (sub === 11) at++;
        else if (sub > 7) throw new Error(`the module has an instruction the wait check can't read (0xFC ${sub})`);
      } else if (!(op <= 0x01 || op === 0x05 || op === 0x0B || op === 0x0F || op === 0x1A || op === 0x1B || op === 0xD1 || (op >= 0x45 && op <= 0xC4))) {
        throw new Error(`the module has an instruction the wait check can't read (0x${op.toString(16)})`);
      }
    }
  };
  while (at < bytes.length) {
    const id = bytes[at++], size = number(), end = at + size;
    if (id === 1) {
      for (let n = number(); n > 0; n--) {
        at++;
        const params = [];
        for (let p = number(); p > 0; p--) params.push(bytes[at++]);
        const results = [];
        for (let r = number(); r > 0; r--) results.push(bytes[at++]);
        types.push(`${params.join(',')}>${results.join(',')}`);
      }
    } else if (id === 2) {
      for (let n = number(); n > 0; n--) {
        const from = text(), field = text(), kind = bytes[at++];
        if (kind === 0) {
          kinds.push(types[number()]);
          imports.push(`${from}.${field}`);
        } else if (kind === 1) {
          at++;
          limits();
        } else if (kind === 2) {
          limits();
        } else {
          at += 2;
        }
      }
    } else if (id === 3) {
      for (let n = number(); n > 0; n--) kinds.push(types[number()]);
    } else if (id === 9) {
      for (let n = number(); n > 0; n--) {
        const flags = number(), functions = [];
        if (flags & 2 && !(flags & 1)) number();
        if (!(flags & 1)) constant();
        if (flags & 3) at++;
        for (let e = number(); e > 0; e--) functions.push(flags & 4 ? constant() : number());
        for (const each of functions) if (each !== null) (table.get(kinds[each]) ?? table.set(kinds[each], new Set()).get(kinds[each])).add(each);
      }
    } else if (id === 10) {
      for (let n = number(), index = imports.length; n > 0; n--, index++) {
        const body = number() + at, called = new Set(), typed = new Set();
        code(body, called, typed);
        calls[index] = called;
        through[index] = typed;
        at = body;
      }
    } else if (id === 0 && text() === 'name') {
      while (at < end) {
        const kind = bytes[at++], part = number() + at;
        if (kind === 1) for (let n = number(); n > 0; n--) names.set(number(), text());
        at = part;
      }
    }
    at = end;
  }
  for (let i = 0; i < imports.length; i++) names.set(i, imports[i]);
  const waits = new Set(imports.flatMap((each, i) => (each === 'asyncify.start_unwind' ? [i] : [])));
  return { names, waits, callees: index => [...(calls[index] ?? []), ...[...(through[index] ?? [])].flatMap(type => [...(table.get(type) ?? [])])] };
}

// how many functions of a module have each name
function functionNames(graph) {
  const counts = new Map();
  for (const name of graph.names.values()) counts.set(name, (counts.get(name) ?? 0) + 1);
  return counts;
}

// Of the functions named `never`, the first that can reach a wait after all, through what it calls directly or through
// a pointer to any function of the table of that pointer's type, and the way it gets there, by name; or null.
function waitingAfterAll(graph, never) {
  const asked = new Set(never);
  for (const [index, name] of graph.names) {
    if (!asked.has(name)) continue;
    const from = new Map([[index, null]]), queue = [index];
    while (queue.length) {
      const at = queue.shift();
      if (graph.waits.has(at)) {
        const way = [];
        for (let step = at; step !== null; step = from.get(step)) way.unshift(graph.names.get(step) ?? `function ${step}`);
        return { name, way };
      }
      for (const next of graph.callees(at)) {
        if (!from.has(next)) {
          from.set(next, at);
          queue.push(next);
        }
      }
    }
  }
  return null;
}

/** A module whose C calls kit_wait_frame, after the pass that makes the wait work: Binaryen's Asyncify, which gives
 *  every function on the way to a wait a way to put its values away and come back to them, and takes the four calls
 *  the kit makes to it (kit/c/pause.c) as its own, so the module that comes out imports nothing new. The functions
 *  named in `neverWait`, which can't reach a wait, are left as they are; the module that comes out keeps no names. */
export async function withWaits(module, neverWait = []) {
  const tools = await binaryen();
  const parsed = tools.readBinary(module);
  try {
    // what the compiler was asked for above, and the part of bulk memory the pass's own code uses
    parsed.setFeatures(tools.Features.MutableGlobals | tools.Features.BulkMemory | tools.Features.BulkMemoryOpt | tools.Features.SignExt | tools.Features.NontrappingFPToInt);
    tools.setOptimizeLevel(2);
    tools.setShrinkLevel(0);
    // only the kit's wait ends a frame: nothing the page gives the game, such as its save memory or the stop at an
    // address with no twin (kit_no_twin), does. The pass asks only whether the argument is there, and Binaryen's
    // JavaScript drops one whose value is empty, so it has one: with none, kit_twin, which the kit's frame calls
    // while a game comes back from a wait, would put its values away as if it could wait, and read the game's (#2244)
    tools.setPassArgument('asyncify-ignore-imports', 'true');
    tools.setPassArgument('asyncify-removelist', neverWait.length ? neverWait.join(',') : null);
    parsed.runPasses(['asyncify']);
    // the pass leaves a lot to tidy, which is most of what it would cost a game otherwise
    parsed.optimize();
    return Buffer.from(parsed.emitBinary());
  } finally {
    parsed.dispose();
  }
}

/** What a build for a computer asks for besides: a multiply and an add stay two steps, each rounded, as WebAssembly
 *  has them. A processor with one instruction for both, an ARM one or a newer Intel one, rounds once, and a compiler
 *  that joins them, as Clang does unless told, gives other last bits than the same C in the browser. It isn't among
 *  the flags every build shares, as WebAssembly has no such instruction and every game's module is kept by how it
 *  was asked for. */
export const COMPUTER_FLAGS = ['-ffp-contract=off'];

/** Builds `sources` (paths of .c files) to the program `out` for this computer, with its C compiler ($CC, or cc), with
 *  the kit's `folders` to include it from, and what else the kit asks of such a build, `computerFlags` (cKit). With
 *  `module`, the path of a game's module, the program is built from that module turned into C instead (fromModule),
 *  `sources` are the computer's side alone (cKit's `forModule`), and it gives a promise. */
export function buildNative(sources, out, { folders, computerFlags = [], module = null, paused = 'dp_paused' }) {
  if (module) return fromModule(module, sources, out, { folders, computerFlags, paused });
  compile([...FLAGS, ...COMPUTER_FLAGS, ...computerFlags, ...folders.flatMap(folder => ['-I', folder]), '-o', out, ...sources]);
  return out;
}

function compile(args) {
  const compiler = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
  const result = spawnSync(compiler, args, { encoding: 'utf8', maxBuffer: 1 << 26 });
  if (result.error?.code === 'ENOENT') throw new Error(`There's no C compiler here (${compiler}): tools/README.md says how to get one.`);
  if (result.status !== 0) throw new Error(`The C didn't build: ${(result.stderr || '').trim()}`);
  if (result.stderr.trim()) console.log(result.stderr.trim());
}

function compileAsync(args) {
  const compiler = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
  return new Promise((resolve, reject) => {
    const child = spawn(compiler, args, { stdio: ['ignore', 'ignore', 'pipe'] });
    const err = [];
    child.stderr.on('data', chunk => err.push(chunk));
    child.on('error', error => {
      if (error?.code === 'ENOENT') reject(new Error(`There's no C compiler here (${compiler}): tools/README.md says how to get one.`));
      else reject(error);
    });
    child.on('close', status => {
      const text = Buffer.concat(err).toString('utf8').trim();
      if (status !== 0) reject(new Error(`The C didn't build: ${text}`));
      else {
        if (text) console.log(text);
        resolve();
      }
    });
  });
}

function wasm2cOutputs(modulePath) {
  try {
    if (statSync(modulePath).size < 128 * 1024) return 1;
  } catch {
    return 1;
  }
  return hardwareJobs({ wanted: 8, max: 8, bytesEach: 256 * 1024 * 1024 });
}

async function compileMany(argLists, concurrency) {
  if (concurrency <= 1 || argLists.length <= 1) {
    for (const args of argLists) compile(args);
    return;
  }
  let next = 0;
  let firstErr = null;
  const worker = async () => {
    while (next < argLists.length && !firstErr) {
      const args = argLists[next++];
      try {
        await compileAsync(args);
      } catch (err) {
        firstErr ??= err;
      }
    }
  };
  await Promise.all(Array.from({ length: Math.min(concurrency, argLists.length) }, () => worker()));
  if (firstErr) throw firstErr;
}

// A game's own WebAssembly module, the one the page runs, built for this computer (buildNative's `module`): wasm2c
// turns it into C (wasm2c.mjs), which is built as wasm2c's own guide builds it, with nothing said of how it's
// written as it isn't the project's, beside its runtime, whose default is a read or write outside the module's memory
// stopping the game, as in the browser: 4 GB of addresses kept for it with nothing behind them, on a 64-bit computer.
// Then the computer's side, `sources` (cKit's `forModule`), with the project's own flags and warnings, and what the build
// says of the module (moduleNames). It needs no coroutine: a module that waits carries the Asyncify pass's own way of
// stopping and going on (#2196). `paused` is the module's function that says the game is paused partway through its
// frame. Its files are made in a folder beside `out`.
async function fromModule(module, sources, out, { folders, computerFlags, paused }) {
  const compiler = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
  const metaFile = `${out}.meta.json`;
  const rtSources = runtimeSources();
  const computeFingerprint = () => {
    const h = createHash('sha1').update(JSON.stringify([compiler, FLAGS, COMPUTER_FLAGS, computerFlags, paused]));
    h.update(readFileSync(module));
    for (const file of [...sources, ...rtSources].sort()) h.update(`\0${file}\0`).update(readFileSync(file));
    for (const folder of folders) {
      if (!existsSync(folder)) continue;
      for (const name of readdirSync(folder).filter(n => n.endsWith('.h')).sort()) {
        h.update(`\0${folder}/${name}\0`).update(readFileSync(join(folder, name)));
      }
    }
    return h.digest('hex');
  };
  let fingerprint = existsSync(out) && existsSync(metaFile) && rtSources.every(existsSync) ? computeFingerprint() : null;
  if (fingerprint) {
    try {
      const prev = JSON.parse(readFileSync(metaFile, 'utf8'));
      if (prev.fingerprint === fingerprint) return out;
    } catch {}
  }
  const work = `${out}.module`;
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  const numOutputs = wasm2cOutputs(module);
  await wasm2c(module, join(work, 'game.c'), undefined, { numOutputs });
  if (!fingerprint) fingerprint = computeFingerprint();
  writeFileSync(join(work, 'module-names.h'), moduleNames(readFileSync(join(work, 'game.h'), 'utf8'), { paused }));
  const rtCacheDir = join(LOCAL, 'c', 'wasm2c-rt');
  mkdirSync(rtCacheDir, { recursive: true });
  const gameSources = readdirSync(work).filter(n => /^game(?:_\d+)?\.c$/.test(n)).sort().map(n => join(work, n));
  const gameObjects = gameSources.map(src => join(work, `${basename(src, '.c')}.o`));
  await compileMany(
    gameSources.map((src, i) => [...SAME_FLAGS, ...COMPUTER_FLAGS, '-w', '-I', WASM2C_RUNTIME, '-I', work, '-c', src, '-o', gameObjects[i]]),
    numOutputs,
  );
  const rtObjects = rtSources.map(source => {
    const rtKey = sha1(JSON.stringify([compiler, SAME_FLAGS, COMPUTER_FLAGS, basename(source)]) + sha1(readFileSync(source)));
    const cachedObj = join(rtCacheDir, `${rtKey}.o`);
    if (existsSync(cachedObj)) return cachedObj;
    const tmpObj = `${cachedObj}.${process.pid}-${threadId}.part`;
    compile([...SAME_FLAGS, ...COMPUTER_FLAGS, '-w', '-I', WASM2C_RUNTIME, '-c', source, '-o', tmpObj]);
    try {
      renameSync(tmpObj, cachedObj);
    } catch (error) {
      rmSync(tmpObj, { force: true });
      if (!existsSync(cachedObj)) throw error;
    }
    return cachedObj;
  });
  compile([...FLAGS, ...COMPUTER_FLAGS, ...computerFlags, '-DKIT_MODULE', ...folders.flatMap(folder => ['-I', folder]), '-isystem', WASM2C_RUNTIME, '-isystem', work,
    '-o', out, ...sources, ...gameObjects, ...rtObjects, '-lm']);
  writeFileSync(metaFile, JSON.stringify({ fingerprint }) + '\n');
  return out;
}

/**
 * What host-module.c needs to know of a module, from the header wasm2c made of it (`header`): the names wasm2c gave its
 * functions, as MODULE_<name>, how to make it ready, `paused`'s function as MODULE_PAUSED, and a function for each the
 * module asks the page for: the save memory's two, and a stand-in for each function of the original with no C yet,
 * which stops the game naming it, as the page's does (kit/c/game.js). A module that asks for anything else isn't one a
 * computer can run, and says what.
 */
export function moduleNames(header, { paused = 'dp_paused' } = {}) {
  const lines = header.split('\n'), out = ['// What this game\'s module has, as wasm2c named it, made by the build for host-module.c (tools/lib/c.mjs).', '#include <stddef.h>', '#include "game.h"', ''];
  const exports = new Map(), imports = [];
  lines.forEach((line, i) => {
    const exported = /^\/\* export: '([^']*)' \*\/$/.exec(line), imported = /^\/\* import: '([^']*)' '([^']*)' \*\/$/.exec(line);
    const declared = /^(\w[\w ]*?\*?)\s*(\w+)\(([^)]*)\);$/.exec(lines[i + 1] ?? '');
    if (exported && declared) exports.set(exported[1], declared[2]);
    if (imported) {
      if (!declared) throw new Error(`The game's module asks the page for ${imported[1]}.${imported[2]}, which isn't a function, and a computer gives none.`);
      imports.push({ module: imported[1], name: imported[2], type: declared[1].trim(), symbol: declared[2], params: declared[3].split(',').map(part => part.trim()) });
    }
  });
  const instance = /^typedef struct (\w+) \{/m.exec(header)?.[1], ready = /^void (wasm2c_\w+_instantiate)\(([^)]*)\);$/m.exec(header);
  const cleanup = /^void (wasm2c_\w+_free)\([^)]*\);$/m.exec(header);
  if (!instance || !ready || !exports.has('memory')) throw new Error('What wasm2c made of the game\'s module isn\'t what host-module.c can call.');
  out.push(`#define MODULE_INSTANCE ${instance}`, `#define MODULE_MEMORY(instance) ${exports.get('memory')}(instance)`);
  out.push(`#define MODULE_INSTANTIATE(instance) ${ready[1]}(${['instance', ...ready[2].split(',').slice(1).map(() => 'NULL')].join(', ')})`);
  if (cleanup) out.push(`#define MODULE_FREE(instance) ${cleanup[1]}(instance)`);
  for (const [name, symbol] of exports) if (name !== 'memory' && /^[A-Za-z_]\w*$/.test(name)) out.push(`#define MODULE_${name} ${symbol}`);
  if (exports.has(paused)) out.push(`#define MODULE_PAUSED ${exports.get(paused)}`);
  out.splice(1, 0, '#include <stdio.h>');
  out.push('', 'void kit_module_save_read(uint32_t at, uint32_t size);', 'void kit_module_save_write(uint32_t at, uint32_t size);', 'void kit_module_unlock(uint32_t at, uint32_t size);', 'uint32_t kit_module_optional_size(uint32_t slot);', 'uint32_t kit_module_optional_read(uint32_t slot, uint32_t offset, uint32_t at, uint32_t size);', 'void kit_module_missing(const char *name);', '');
  const unknown = imports.filter(each => each.module !== 'env' && !(each.module === 'dreamports' && ['save_read', 'save_write', 'unlock', 'optional_size', 'optional_read'].includes(each.name)));
  if (unknown.length) throw new Error(`The game's module asks the page for ${unknown.map(each => `${each.module}.${each.name}`).join(', ')}, which a computer doesn't give.`);
  for (const each of imports) {
    const params = each.params.map((type, n) => (n ? `${type} a${n}` : `${type} with`));
    const unused = params.map((_, n) => (n ? `(void)a${n};` : '(void)with;')).join(' ');
    const argList = params.slice(1).map((_, n) => `a${n + 1}`).join(', ');
    // an address with no twin is named by its number, as the page names it
    const missing = each.name === NO_TWIN ? '{ char name[16]; snprintf(name, sizeof name, "0x%08X", (unsigned)a1); kit_module_missing(name); }' : `kit_module_missing(${JSON.stringify(each.name)});`;
    const body = each.module === 'dreamports'
      ? `${each.type === 'void' ? '' : 'return '}kit_module_${each.name}(${argList});`
      : `${missing}${each.type === 'void' ? '' : ' return 0;'}`;
    out.push(`${each.type} ${each.symbol}(${params.join(', ')}) { ${each.module === 'dreamports' ? '(void)with;' : unused} ${body} }`);
  }
  return `${out.join('\n')}\n`;
}

/** The consoles whose games are built for a computer from their module: each keeps a game's values at the console's own
 *  addresses or above its memory (gameFlags), as only a module of 32-bit addresses can. */
export const FROM_MODULE = ['ps1', 'n64', 'ps2', 'psp', 'gamecube', 'snes'];

/** How the game in `folder` is built for a computer: 'module', from its own module turned into C, for a game of twins,
 *  whose pointers are 32 bits and whose values are at the console's addresses, and on a console in FROM_MODULE;
 *  'direct' from its C for any other. */
export async function nativeWayOf(folder) {
  const { kit, twins } = await partsOf(folder);
  return twins || FROM_MODULE.includes(kit.id) ? 'module' : 'direct';
}

/** Builds the game in `folder` for this computer, as the program `out`, the way nativeWayOf says unless `way` says
 *  another, with the kit's program for a computer (native.c). From its module, the module is the one the page runs,
 *  built first if it isn't. */
export async function buildGameNative(folder, out, { way = null } = {}) {
  const parts = await partsOf(folder), chosen = way ?? (parts.twins || FROM_MODULE.includes(parts.kit.id) ? 'module' : 'direct');
  if (chosen === 'module') return buildNative(parts.kit.forModule, out, { ...parts.kit, module: await buildGame(folder) });
  const defines = parts.flags.filter(flag => flag.startsWith('-D'));
  return buildNative([...parts.own, ...parts.libraries.flatMap(library => library.files), ...parts.kit.native], out, { ...parts.kit, folders: parts.folders, computerFlags: [...(parts.kit.computerFlags ?? []), ...defines] });
}

const cStr = value => JSON.stringify(String(value ?? ''));
const slugify = value => String(value ?? '').toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-+|-+$/g, '') || 'item';

function findGameFile(folder, name) {
  for (const place of [folder, dirname(folder)]) {
    const file = join(place, name);
    if (existsSync(file)) return file;
  }
  return null;
}

async function readEntryFrontMatter(file) {
  if (!file || !existsSync(file)) return {};
  const match = /^---\r?\n([\s\S]*?)\r?\n---/.exec(readFileSync(file, 'utf8'));
  if (!match) return {};
  const { parse } = await import('yaml');
  return parse(match[1]) ?? {};
}

/** Module metadata derived from a Dreamport folder's console, `proof/original.json`, and `entry.md`. */
export async function gameModuleMeta(folder) {
  const consoleId = consoleOfFolder(folder), machine = CONSOLES[consoleId];
  const parentOriginalFile = join(dirname(folder), 'proof', 'original.json');
  const ownOriginalFile = join(folder, 'proof', 'original.json');
  const original = {
    ...(parentOriginalFile !== ownOriginalFile && existsSync(parentOriginalFile) ? JSON.parse(readFileSync(parentOriginalFile, 'utf8')) : {}),
    ...(existsSync(ownOriginalFile) ? JSON.parse(readFileSync(ownOriginalFile, 'utf8')) : {}),
  };
  const entryFile = findGameFile(folder, 'entry.md');
  const entry = await readEntryFrontMatter(entryFile);
  const gameId = entryFile ? basename(dirname(entryFile)) : basename(folder);
  const copies = [{
    id: 'main',
    label: entry.needs || original.name || `${machine.name} copy`,
    kind: machine.disc ? 'disc' : 'cartridge',
    required: true,
    extensions: machine.files.join(','),
    maxBytes: machine.largest,
    versions: original.sha1 ? [{
      name: original.name || '',
      sha1: String(original.sha1),
      title: original.title || '',
      code: original.code || '',
      sizeBytes: Number(original.sizeBytes ?? 0),
    }] : [],
  }];
  const seenCopy = new Set(['main']);
  for (const extra of entry.extras ?? []) {
    if (!extra?.needs) continue;
    const slotId = slugify(extra.needs);
    if (seenCopy.has(slotId)) continue;
    seenCopy.add(slotId);
    let optConsoleId = consoleId;
    if (typeof extra.kit === 'string' && CONSOLES[extra.kit]) {
      optConsoleId = extra.kit;
    } else {
      const siblingEntryFile = join(REPO, 'games', slotId, 'entry.md');
      const siblingEntry = await readEntryFrontMatter(siblingEntryFile);
      if (typeof siblingEntry.kit === 'string' && CONSOLES[siblingEntry.kit]) {
        optConsoleId = siblingEntry.kit;
      }
    }
    const optMachine = CONSOLES[optConsoleId];
    copies.push({
      id: slotId,
      label: String(extra.needs),
      kind: optMachine.disc ? 'disc' : 'cartridge',
      required: false,
      extensions: optMachine.files.join(','),
      maxBytes: optMachine.largest,
      versions: [],
    });
  }
  const seenExtra = new Set();
  const extras = (entry.extras ?? []).map(extra => {
    let id = slugify(extra?.name);
    if (seenExtra.has(id)) {
      let n = 2;
      while (seenExtra.has(`${id}-${n}`)) n++;
      id = `${id}-${n}`;
    }
    seenExtra.add(id);
    return {
      id,
      name: String(extra?.name ?? ''),
      description: String(extra?.text ?? ''),
      needsCopy: extra?.needs ? slugify(extra.needs) : null,
      defaultOn: Boolean(extra?.defaultOn ?? false),
    };
  });
  const achievementFile = [
    findGameFile(folder, join('src', 'achievements', 'list.js')),
    findGameFile(folder, join('achievements', 'list.js')),
  ].find(Boolean);
  const achievements = achievementFile
    ? parseAchievementsList(readFileSync(achievementFile, 'utf8'), relative(REPO, achievementFile)).map(a => ({
        id: a.id,
        title: a.title,
        description: a.description,
        beaten: Boolean(a.beaten),
      }))
    : [];
  return {
    gameId,
    title: String(entry.title || original.name || gameId),
    consoleId,
    consoleName: machine.name,
    screenWidth: Number(original.screen?.[0] ?? machine.screen[0]),
    screenHeight: Number(original.screen?.[1] ?? machine.screen[1]),
    frameTicks: machine.frame[0],
    frameClock: machine.frame[1],
    soundRate: machine.sound,
    hasTouch: machine.touch !== undefined,
    usesDisc: Boolean(machine.disc),
    buttons: machine.buttons,
    copies,
    extras,
    achievements,
    hasExtraSet: false,
  };
}

/** Generates `module-meta.h` consumed by `kit/c/host-launcher.c` when building a shared-library game module. */
export function moduleMetaHeader(meta) {
  const buttons = meta.buttons ?? [], copies = meta.copies ?? [], extras = meta.extras ?? [], achievements = meta.achievements ?? [];
  const lines = [
    '// Generated by tools/lib/c.mjs for kit/c/host-launcher.c.',
    '#ifndef DREAMPORTS_MODULE_META_H',
    '#define DREAMPORTS_MODULE_META_H',
    '',
    '#include "module.h"',
    '',
    `#define DP_META_IS_GBA ${meta.consoleId === 'gba' ? 1 : 0}`,
    `#define DP_META_COPY_COUNT ${copies.length}`,
    `#define DP_META_EXTRA_COUNT ${extras.length}`,
    `#define DP_META_ACHIEVEMENT_COUNT ${achievements.length}`,
    `#define DP_META_HAS_EXTRA_SET ${meta.hasExtraSet ? 1 : 0}`,
    `#define DP_META_HAS_VIEW_SET ${meta.hasViewSet ? 1 : 0}`,
    '',
  ];
  if (buttons.length) {
    lines.push('static const char *const dp_meta_buttons[] = {');
    for (const btn of buttons) lines.push(`  ${cStr(btn)},`);
    lines.push('};', '');
  }
  copies.forEach((copy, i) => {
    const versions = copy.versions ?? [];
    if (!versions.length) return;
    lines.push(`static const dp_copy_version dp_meta_copy_${i}_versions[] = {`);
    for (const v of versions) {
      lines.push(`  { ${cStr(v.name)}, ${cStr(v.sha1)}, ${cStr(v.title)}, ${cStr(v.code)}, ${Number(v.sizeBytes ?? 0)}ULL },`);
    }
    lines.push('};', '');
  });
  if (copies.length) {
    lines.push('static const dp_copy_slot dp_meta_copies[] = {');
    copies.forEach((copy, i) => {
      const versions = copy.versions ?? [];
      const kind = copy.kind === 'disc' ? 'DP_COPY_DISC' : 'DP_COPY_CARTRIDGE';
      lines.push(`  { ${cStr(copy.id)}, ${cStr(copy.label)}, ${kind}, ${copy.required ? 1 : 0}, ${cStr(copy.extensions)}, ${Number(copy.maxBytes ?? 0)}ULL, ${versions.length ? `dp_meta_copy_${i}_versions` : 'NULL'}, ${versions.length}u },`);
    });
    lines.push('};', '');
  } else {
    lines.push('static const dp_copy_slot dp_meta_copies[1] = {{0}};', '');
  }
  if (extras.length) {
    lines.push('static const dp_extra_desc dp_meta_extras[] = {');
    for (const ex of extras) {
      lines.push(`  { ${cStr(ex.id)}, ${cStr(ex.name)}, ${cStr(ex.description)}, ${ex.needsCopy ? cStr(ex.needsCopy) : 'NULL'}, ${ex.defaultOn ? 1 : 0} },`);
    }
    lines.push('};', '');
  } else {
    lines.push('static const dp_extra_desc dp_meta_extras[1] = {{0}};', '');
  }
  if (achievements.length) {
    lines.push('static const dp_achievement_desc dp_meta_achievements[] = {');
    for (const a of achievements) {
      lines.push(`  { ${cStr(a.id)}, ${cStr(a.title)}, ${cStr(a.description)}, ${a.beaten ? 1 : 0} },`);
    }
    lines.push('};', '');
  }
  lines.push(
    'static const dp_module_info dp_meta_info = {',
    `  ${cStr(meta.gameId)},`,
    `  ${cStr(meta.title)},`,
    `  ${cStr(meta.consoleId)},`,
    `  ${cStr(meta.consoleName)},`,
    '  NULL,',
    `  ${Number(meta.screenWidth)},`,
    `  ${Number(meta.screenHeight)},`,
    `  ${Number(meta.frameTicks)}u,`,
    `  ${Number(meta.frameClock)}u,`,
    `  ${Number(meta.soundRate).toFixed(6)},`,
    `  ${meta.hasTouch ? 1 : 0},`,
    `  ${meta.usesDisc ? 1 : 0},`,
    `  ${buttons.length ? 'dp_meta_buttons' : 'NULL'},`,
    `  ${buttons.length}u,`,
    `  ${copies.length ? 'dp_meta_copies' : 'NULL'},`,
    `  ${copies.length}u,`,
    `  ${extras.length ? 'dp_meta_extras' : 'NULL'},`,
    `  ${extras.length}u,`,
    `  ${achievements.length ? 'dp_meta_achievements' : 'NULL'},`,
    `  ${achievements.length}u,`,
    '};',
    '',
    '#endif',
    '',
  );
  return lines.join('\n');
}

/**
 * Builds `sources` as a shared library (`out`) exporting `dp_module_describe` across `launcher/module.h`,
 * either directly from C or (when `module` is set) from its `wasm2c` translation.
 */
export async function buildModule(sources, out, { folders, computerFlags = [], module = null, paused = 'dp_paused', meta, target = null }) {
  const compiler = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
  const hostTarget = target ?? (/mingw/i.test(compiler) ? 'win32' : process.platform);
  const sharedFlags = sharedLibFlags(hostTarget);
  const work = `${out}.module`;
  rmSync(work, { recursive: true, force: true });
  mkdirSync(dirname(out), { recursive: true });
  mkdirSync(work, { recursive: true });
  writeFileSync(join(work, 'module-meta.h'), moduleMetaHeader(meta));
  if (module) {
    const numOutputs = wasm2cOutputs(module);
    await wasm2c(module, join(work, 'game.c'), undefined, { numOutputs });
    writeFileSync(join(work, 'module-names.h'), moduleNames(readFileSync(join(work, 'game.h'), 'utf8'), { paused }));
    const pic = hostTarget === 'win32' ? [] : ['-fPIC', '-fvisibility=hidden'];
    const gameSources = readdirSync(work).filter(n => /^game(?:_\d+)?\.c$/.test(n)).sort().map(n => join(work, n));
    const allSources = [...gameSources, ...runtimeSources()];
    const objects = allSources.map(source => join(work, `${basename(source, '.c')}.o`));
    await compileMany(
      allSources.map((source, i) => [...SAME_FLAGS, ...COMPUTER_FLAGS, ...pic, '-w', '-I', WASM2C_RUNTIME, '-I', work, '-c', source, '-o', objects[i]]),
      Math.max(numOutputs, 1),
    );
    compile([...FLAGS, ...COMPUTER_FLAGS, ...sharedFlags, ...computerFlags, '-DKIT_MODULE', '-DDP_MODULE_BUILDING', '-I', LAUNCHER_DIR, '-I', work, ...folders.flatMap(folder => ['-I', folder]), '-isystem', WASM2C_RUNTIME, '-isystem', work,
      '-o', out, ...sources, ...objects, '-lm']);
    return out;
  }
  compile([...FLAGS, ...COMPUTER_FLAGS, ...sharedFlags, ...computerFlags, '-DDP_MODULE_BUILDING', '-I', LAUNCHER_DIR, '-I', work, ...folders.flatMap(folder => ['-I', folder]), '-o', out, ...sources, '-lm']);
  return out;
}

/** Builds a Dreamport folder (`games/<game>/c`) as a shared library `out` using either `'direct'` or `'module'` (`wasm2c`). */
export async function buildGameModule(folder, out, { way = null, meta = null, target = null } = {}) {
  const parts = await partsOf(folder), chosen = way ?? (parts.twins || FROM_MODULE.includes(parts.kit.id) ? 'module' : 'direct');
  const hasExtraSet = chosen === 'direct' && parts.own.some(file => /\bdp_extra_set\s*\(/.test(readFileSync(file, 'utf8')));
  const hasViewSet = chosen === 'direct' && parts.sources.some(file => /\bdp_view_set\s*\(/.test(readFileSync(file, 'utf8')));
  const fullMeta = { ...(await gameModuleMeta(folder)), hasExtraSet, hasViewSet, ...(meta ?? {}) };
  if (chosen === 'module') return buildModule(parts.kit.launcherHost.module, out, { ...parts.kit, module: await buildGame(folder), meta: fullMeta, target });
  const defines = parts.flags.filter(flag => flag.startsWith('-D'));
  return buildModule([...parts.own, ...parts.libraries.flatMap(library => library.files), ...parts.kit.launcherHost.direct], out, { ...parts.kit, folders: parts.folders, computerFlags: [...(parts.kit.computerFlags ?? []), ...defines], meta: fullMeta, target });
}

/** Finds SDL3 headers and link flags via SDL3_PREFIX / .dreamports/sdl3/ or pkg-config. */
export function sdl3Flags() {
  const prefixCandidates = [process.env.SDL3_PREFIX, join(LOCAL, 'sdl3')].filter(Boolean);
  for (const prefix of prefixCandidates) {
    const inc = join(prefix, 'include');
    if (!existsSync(join(inc, 'SDL3', 'SDL.h'))) continue;
    const libDir = ['lib', 'lib64']
      .map(sub => join(prefix, sub))
      .find(dir => existsSync(dir) && readdirSync(dir).some(name => /^libSDL3\b/.test(name)));
    if (!libDir) continue;
    const pc = join(libDir, 'pkgconfig', 'sdl3.pc');
    const verMatch = existsSync(pc) ? /^Version:\s*(.+)$/m.exec(readFileSync(pc, 'utf8')) : null;
    const version = verMatch ? verMatch[1].trim() : '3.4.22';
    const binDir = join(prefix, 'bin');
    const dllPath = existsSync(join(binDir, 'SDL3.dll')) ? join(binDir, 'SDL3.dll') : null;
    const rpath = process.platform === 'linux' || process.platform === 'darwin' ? [`-Wl,-rpath,${libDir}`] : [];
    return {
      version,
      prefix,
      libDir,
      binDir: existsSync(binDir) ? binDir : null,
      dllPath,
      cflags: ['-I', inc],
      libs: ['-L', libDir, '-lSDL3', ...rpath],
    };
  }
  const ver = spawnSync('pkg-config', ['--modversion', 'sdl3'], { encoding: 'utf8' });
  if (ver.error || ver.status !== 0) return null;
  const cf = spawnSync('pkg-config', ['--cflags', 'sdl3'], { encoding: 'utf8' });
  const lb = spawnSync('pkg-config', ['--libs', 'sdl3'], { encoding: 'utf8' });
  if (cf.status !== 0 || lb.status !== 0) return null;
  const split = text => text.trim().split(/\s+/).filter(Boolean);
  const libs = split(lb.stdout).filter(flag => flag !== '-mwindows');
  let dllPath = null;
  if (process.platform === 'win32') {
    const varBin = spawnSync('pkg-config', ['--variable=bindir', 'sdl3'], { encoding: 'utf8' });
    const cand = varBin.status === 0 && varBin.stdout.trim() ? join(varBin.stdout.trim(), 'SDL3.dll') : null;
    if (cand && existsSync(cand)) dllPath = cand;
  }
  return { version: ver.stdout.trim(), cflags: split(cf.stdout), libs, dllPath };
}

/** Compiles the native SDL3 CLI launcher (`launcher/main.c`) into `out`. Requires SDL3. */
/** Linker flags for pure-C HTTPS, TLS, sockets, and OS CSPRNG inside launcher/. */
export function launcherNetLibs() {
  if (process.platform === 'linux') return ['-lssl', '-lcrypto'];
  if (process.platform === 'darwin') return ['-lcurl'];
  if (process.platform === 'win32') return ['-lwinhttp', '-lws2_32', '-lbcrypt'];
  return [];
}

function findWindowsResourceCompiler() {
  const compiler = process.env.CC || 'gcc';
  const dir = dirname(compiler);
  const windresCands = [
    ...(dir && dir !== '.' ? [join(dir, 'windres.exe'), join(dir, 'llvm-windres.exe')] : []),
    'windres.exe',
    'windres',
    'x86_64-w64-mingw32-windres',
    'llvm-windres.exe',
    'llvm-windres',
  ];
  for (const cmd of windresCands) {
    const res = spawnSync(cmd, ['--version'], { stdio: 'ignore' });
    if (!res.error && res.status === 0) return { kind: 'windres', cmd };
  }
  const llvmRcCands = [
    ...(dir && dir !== '.' ? [join(dir, 'llvm-rc.exe')] : []),
    'llvm-rc.exe',
    'llvm-rc',
  ];
  for (const cmd of llvmRcCands) {
    const res = spawnSync(cmd, ['/?'], { stdio: 'ignore' });
    if (!res.error && res.status === 0) return { kind: 'llvm-rc', cmd };
  }
  return null;
}

function compileWindowsLauncherResource(stageDir) {
  const rcTool = findWindowsResourceCompiler();
  if (!rcTool) return null;
  const pkgDir = join(LAUNCHER_DIR, 'packaging');
  const rcSrc = join(pkgDir, 'windows.rc');
  const manifestSrc = join(pkgDir, 'windows.manifest');
  if (!existsSync(rcSrc) || !existsSync(manifestSrc)) return null;

  mkdirSync(stageDir, { recursive: true });
  copyFileSync(manifestSrc, join(stageDir, 'windows.manifest'));
  let rcText = readFileSync(rcSrc, 'utf8');
  const icoSrc = join(pkgDir, 'Dreamports.ico');
  if (existsSync(icoSrc)) {
    copyFileSync(icoSrc, join(stageDir, 'Dreamports.ico'));
  } else {
    /* Local dev builds without a pre-generated .ico still embed the PerMonitorV2 DPI + UTF-8 manifest and version info. */
    rcText = rcText.replace(/^\s*1\s+ICON\s+"Dreamports\.ico"\s*\r?\n?/m, '');
  }
  writeFileSync(join(stageDir, 'windows.rc'), rcText);

  const resObj = join(stageDir, rcTool.kind === 'windres' ? 'windows.res.o' : 'windows.res');
  const args = rcTool.kind === 'windres'
    ? ['-O', 'coff', '-i', 'windows.rc', '-o', resObj]
    : ['/fo', resObj, 'windows.rc'];
  const r = spawnSync(rcTool.cmd, args, { cwd: stageDir, encoding: 'utf8' });
  return (!r.error && r.status === 0 && existsSync(resObj)) ? resObj : null;
}

export function buildLauncher(out, { extraObjects = [], rpaths = null } = {}) {
  const sdl = sdl3Flags();
  if (!sdl) throw new Error('SDL3 is required to build the launcher: run node launcher/sdl3.mjs or install libsdl3-dev.');
  mkdirSync(dirname(out), { recursive: true });
  let winResDir = null;
  const resolvedExtra = [...extraObjects];
  if (process.platform === 'win32' && !resolvedExtra.some(o => /\.(res|res\.o|rc\.o)$/i.test(String(o)))) {
    winResDir = join(LOCAL, 'tmp', `win-rc-${process.pid}-${Date.now()}`);
    const resObj = compileWindowsLauncherResource(winResDir);
    if (resObj) resolvedExtra.push(resObj);
  }
  const filteredSdlLibs = [];
  for (let i = 0; i < sdl.libs.length; i++) {
    const flag = sdl.libs[i];
    if (Array.isArray(rpaths)) {
      if (flag.startsWith('-Wl,-rpath,')) continue;
      if (flag === '-Wl,-rpath' && i + 1 < sdl.libs.length) {
        i++;
        continue;
      }
      if (flag === '-rpath' && i + 1 < sdl.libs.length) {
        i++;
        continue;
      }
    }
    filteredSdlLibs.push(flag);
  }
  const rpathFlags = Array.isArray(rpaths) ? rpaths.map(r => `-Wl,-rpath,${r}`) : [];
  const libs = [
    ...filteredSdlLibs,
    ...rpathFlags,
    '-lm',
    ...(process.platform === 'linux' ? ['-ldl', '-lpthread'] : process.platform === 'darwin' ? ['-lpthread'] : []),
    ...launcherNetLibs(),
  ];
  try {
    compile([
      ...FLAGS, ...COMPUTER_FLAGS,
      '-I', LAUNCHER_DIR,
      ...sdl.cflags,
      '-o', out,
      join(LAUNCHER_DIR, 'main.c'),
      join(LAUNCHER_DIR, 'gpu.c'),
      join(LAUNCHER_DIR, 'loader.c'),
      join(LAUNCHER_DIR, 'apart.c'),
      join(LAUNCHER_DIR, 'ed25519.c'),
      join(LAUNCHER_DIR, 'verify.c'),
      join(LAUNCHER_DIR, 'downloads.c'),
      join(LAUNCHER_DIR, 'downloads_ui.c'),
      join(LAUNCHER_DIR, 'audio.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'profile.c'),
      join(LAUNCHER_DIR, 'profile_archive.c'),
      join(LAUNCHER_DIR, 'net.c'),
      join(LAUNCHER_DIR, 'sync.c'),
      join(LAUNCHER_DIR, 'report.c'),
      join(LAUNCHER_DIR, 'report_ui.c'),
      join(LAUNCHER_DIR, 'rewind.c'),
      join(LAUNCHER_DIR, 'controls.c'),
      join(LAUNCHER_DIR, 'controls_ui.c'),
      join(LAUNCHER_DIR, 'catalog.c'),
      join(LAUNCHER_DIR, 'catalog_ui.c'),
      join(LAUNCHER_DIR, 'osk_ui.c'),
      join(LAUNCHER_DIR, 'video.c'),
      join(LAUNCHER_DIR, 'h264.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'canvas.c'),
      join(LAUNCHER_DIR, 'labels_bg.c'),
      join(LAUNCHER_DIR, 'label_scenes.c'),
      join(LAUNCHER_DIR, 'setup_ui.c'),
      join(LAUNCHER_DIR, 'settings_ui.c'),
      join(LAUNCHER_DIR, 'pause_ui.c'),
      join(LAUNCHER_DIR, 'about_ui.c'),
      join(LAUNCHER_DIR, 'profile_ui.c'),
      join(LAUNCHER_DIR, 'viewer.c'),
      join(LAUNCHER_DIR, 'viewer_ui.c'),
      join(LAUNCHER_DIR, 'achievements.c'),
      join(LAUNCHER_DIR, 'achievements_ui.c'),
      join(LAUNCHER_DIR, 'touch_ui.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      join(LAUNCHER_DIR, 'host', 'gles2.c'),
      join(LAUNCHER_DIR, 'host', 'sdl3_gpu.c'),
      join(LAUNCHER_DIR, 'host', 'sdl3.c'),
      join(LAUNCHER_DIR, 'host', 'sdl3_canvas.c'),
      ...resolvedExtra,
      ...libs,
    ]);
  } finally {
    if (winResDir) rmSync(winResDir, { recursive: true, force: true });
  }
  if (process.platform === 'win32' && sdl.dllPath && existsSync(sdl.dllPath)) {
    copyFileSync(sdl.dllPath, join(dirname(out), 'SDL3.dll'));
  }
  return out;
}

/** The console of the game whose folder, or whose version's, such as games/<game>/c/, is `folder`, from the game's
 *  proof/original.json. A version's own proof/original.json, as a trial has (src/lib/languages.mjs), names no console:
 *  the game's does. */
export function consoleOfFolder(folder) {
  for (const place of [folder, dirname(folder)]) {
    const file = join(place, 'proof', 'original.json');
    const console = existsSync(file) ? JSON.parse(readFileSync(file, 'utf8')).console : undefined;
    if (console !== undefined) return console;
  }
  throw new Error(`${relative(REPO, folder)} has no proof/original.json, nor has the game it's a version of, so its console, and its kit in C, aren't known.`);
}

/** The game's own C files, every .c file in its folder's src/. */
export function ownSources(folder) {
  const src = join(folder, 'src');
  const own = existsSync(src) ? readdirSync(src).filter(name => name.endsWith('.c')).map(name => join(src, name)) : [];
  if (!own.length) throw new Error(`${relative(REPO, src)} has no C.`);
  return own;
}

/** The shared libraries the version of a game whose folder is `folder` takes, as versionLibraries gives them
 *  (libraries.mjs), on the console `id`: none for a folder outside games/ or a version that takes none. */
function librariesOfFolder(folder, id) {
  const game = relative(join(REPO, 'games'), folder).split(sep).join('/');
  if (!game || game.startsWith('..') || isAbsolute(game) || !existsSync(librariesFile(game))) return [];
  return versionLibraries(game, id);
}

// What a game's build is made of: its kit, its own C, the shared libraries it takes, every source and folder, the
// defines a library's values need, and, for a game of twins, its twins.h's folder and what the compiler is asked for it
export async function partsOf(folder) {
  const kit = cKit(consoleOfFolder(folder)), own = ownSources(folder);
  const libraries = librariesOfFolder(folder, kit.id);
  const sources = [...own, ...libraries.flatMap(library => library.files), ...kit.sources], folders = [...kit.folders, ...libraries.map(library => library.library.folder)];
  // where the copy keeps each value a library names, as ADDRESS_<name>, on a console whose game has no twins.h to say it
  const defines = kit.id === 'gba' ? [] : libraries.flatMap(library => [...library.values].map(([name, value]) => `-DADDRESS_${name}=0x${value.toString(16).toUpperCase()}`));
  const twins = await twinsFolder(folder);
  // the table the build writes, right after the game's main.c, where a game that writes its own has it
  if (twins?.tableFile) sources.splice(own.findIndex(file => basename(file) === 'main.c') + 1 || own.length, 0, twins.tableFile);
  const gameFlags = kit.gameFlags ?? [];
  // a game of twins is C written as the console's compiler reads it, and is built as the function check builds it:
  // with what that compiler takes for granted, and each value it names where the console keeps it
  const flags = twins ? [...kit.twinFlags, ...gameFlags, ...defines, '-Wl,--export-if-defined=kit_twin'] : [...gameFlags, ...defines];
  return { kit, own, libraries, sources, folders, twins, flags, all: twins ? [...folders, twins.folder] : folders };
}

// A game of twins on the Game Boy Advance that matches the console's work memory has the console's stack too, as its
// functions proven by the same bytes leave it (../gba/stack.mjs): its own files, and its shared libraries', are built
// from copies with the stack's calls in. Each such file's copy, and the folders they're built with, or null. A copy
// is kept from one run to the next, and made again only when something it's made from changes (#2070).
// whether a version's build takes the console's stack: the game as the tools name it, or null
function stackedGame(folder, kit) {
  const game = relative(join(REPO, 'games'), folder).split(sep).join('/');
  return kit.id !== 'gba' || game.startsWith('..') || isAbsolute(game) || !readOriginalOf(game)?.workMemory ? null : game;
}

// what a version's copies are asked with (openStacks in ../gba/stack.mjs), and the folders its build then includes from,
// or null for a version built from its files as they are
function stacking(folder, { kit, sources, flags, all }) {
  const game = stackedGame(folder, kit);
  if (!game) return null;
  const folders = [...all, join(folder, 'src')];
  const args = [...WASM_FLAGS, ...FLAGS, ...flags.filter(f => !f.startsWith('-Wl')), ...folders.flatMap(f => ['-I', inRepo(f)])];
  return { folders, version: { game, folder, args, filesTree: filesFor(sources, folders), out: join(LOCAL, 'c', 'stack', ...game.split('/')), repo: REPO, clang: compilerVersion() } };
}

async function stackedOf(folder, parts) {
  const stack = stacking(folder, parts);
  if (!stack) return null;
  const { stackSources } = await import('../gba/stack.mjs');
  const files = [...parts.own, ...parts.libraries.flatMap(library => library.files)];
  const { sources } = await stackSources({ ...stack.version, own: files });
  return { copies: new Map(files.map((file, i) => [file, sources[i]])), folders: stack.folders };
}

/** For the function check (../gba/twin.mjs): the copy of each of a version's files, its own and its shared libraries',
 *  that its build takes, with the console's stack's calls in, as a Map, or null for a version built from its files as
 *  they are. */
export async function stackedCopies(folder) {
  const parts = await partsOf(folder);
  return parts.twins ? (await stackedOf(folder, parts))?.copies ?? null : null;
}

/**
 * The same copies, each made when it's asked for, for a check of a few of a version's functions: only the files that
 * check builds are made, on a computer that has none kept. What they're made from is read once, and those asked for at
 * the same time are made at the same time (#2666).
 */
export async function lazyStackedCopies(folder) {
  const parts = await partsOf(folder), stack = parts.twins ? stacking(folder, parts) : null;
  if (!stack) return null;
  const { openStacks } = await import('../gba/stack.mjs');
  const stacks = await openStacks(stack.version), found = new Map(), asked = new Map();
  let together = null;
  const make = async () => {
    // every file asked for before this turn of the program ends
    await new Promise(done => setImmediate(done));
    const files = together.files;
    together = null;
    return stacks ? stacks.each(files) : new Map();
  };
  return {
    get: file => found.get(file),
    has: file => found.has(file),
    keys: () => found.keys(),
    ensure(file) {
      if (!asked.has(file)) {
        together ??= { files: [], made: make() };
        together.files.push(file);
        asked.set(file, together.made.then(copies => copies.get(file)).then(copied => {
          found.set(file, copied?.copy ?? file);
          return found.get(file);
        }));
      }
      return asked.get(file);
    },
  };
}

/** Fast cache lookup for sibling games during game-scoped `ready` builds: copies an already-built
 *  stacked WASM from disk if present without compiling from scratch. Returns true on hit. */
export async function copyWarmBuild(folder, out) {
  const parts = await partsOf(folder);
  if (!parts.twins) return false;
  const game = stackedGame(folder, parts.kit);
  const kept = game ? keptStacked(game, parts) : null;
  if (!kept || !existsSync(kept)) return false;
  const now = new Date();
  try { utimesSync(kept, now, now); } catch {}
  mkdirSync(dirname(out), { recursive: true });
  writeFileSync(out, readFileSync(kept));
  return true;
}

// Where a game built with the console's stack is kept: named by all it's built from, which is its files and every
// file they can take in, what the compiler is asked, both compilers, the game's proofs, which say the functions the
// stack is read from, its original.json and its names, and the tools that make the copies and the module.
function keptStacked(game, { sources, flags, all, twins }, as = 'game') {
  const compiler = compilerVersion();
  if (!compiler) return null;
  const hash = createHash('sha1').update(buildFingerprint(filesFor(sources, [...all, join(gameFolderOf(game), 'src')]), ['stacked', ...WASM_FLAGS, ...FLAGS, ...flags, twins.cacheKey ?? '', BINARYEN_VERSION], compiler));
  const proofs = [...new Set([game, game.split('/')[0]])].map(each => `games/${each}/proof`);
  const made = [...['original.json', 'libraries.json'].flatMap(name => proofs.map(folder => join(REPO, folder, name))),
    ...[PROOFS, ADDRESSES].flatMap(name => proofs.flatMap(folder => pathsOf(HERE, folder, name))).map(path => join(REPO, path)),
    join(gameFolderOf(game.split('/')[0]), 'proof', 'names.json'),
    ...stretchFiles(join(gameFolderOf(game.split('/')[0]), 'proof')),
    ...['gba/stack.mjs', 'gba/stack-worker.mjs', 'gba/stack-map.mjs', 'gba/thumb.mjs', 'gba/agbcc.mjs', 'gba/match.mjs', 'lib/c.mjs', 'lib/clang.mjs', 'lib/twins.mjs', 'lib/wasm-addresses.mjs', 'lib/binaryen.mjs'].map(name => join(REPO, 'tools', name))];
  for (const file of made) hash.update(`\0${relative(REPO, file)}\0`).update(existsSync(file) ? readFileSync(file) : '');
  for (const text of otherKind(as)) hash.update(`\0${text}`);
  return join(MODULES, `stacked-${hash.digest('hex')}.${as === 'functions' ? 'json' : 'wasm'}`);
}
const gameFolderOf = game => join(REPO, 'games', ...game.split('/'));

// what stands in for the kit's pause.c in a build for a quick round of prove, which needs no wait pass (quick-page.js)
const QUICK_WAITS = fileURLToPath(new URL('./quick-waits.c', import.meta.url));

/** Whether a quick round of prove can play a version from a build with no wait pass, which takes longer than everything
 *  else that round does after an edit (#2666): a Game Boy Advance game whose own C runs under kit_run, with nothing
 *  beside it. The other consoles' kits that run a game so read a disc too, and no such game has a recording yet. */
export function buildsQuickly(folder) {
  if (consoleOfFolder(folder) !== 'gba') return false;
  const calls = ownSources(folder).flatMap(file => [...readFileSync(file, 'utf8').matchAll(/\bkit_(run|run_beside|pause)\s*\(/g)].map(([, name]) => name));
  return calls.length > 0 && calls.every(name => name === 'run');
}

/** A game's own C, every .c file in its folder's src/, such as games/<game>/c/src/, built with its console's kit to
 *  src/game.wasm there, or to `out`, with the files of the shared libraries it takes, from their folders in the kit.
 *  `quick` builds it for a quick round of prove instead (buildsQuickly), which only quick-page.js can play, and `as`
 *  asks for something else of the same C, as buildWasm says. */
export async function buildGame(folder, out = join(folder, 'src', 'game.wasm'), { quick = false, as = 'game' } = {}) {
  const parts = await partsOf(folder);
  if (quick) parts.sources = parts.sources.map(file => (file === join(C_BASE, 'pause.c') ? QUICK_WAITS : file));
  const { kit, sources, folders, twins, flags, all } = parts;
  if (!twins) return buildWasm(sources, out, { ...kit, folders, ...(flags.length ? { flags } : {}), as });
  // The copies with the stack's calls in take minutes to make on a computer that has none kept, as the site's build
  // and a pull request's checks start. So a game built with them is kept by everything it was built from, before any
  // copy is made, and the same game is taken from there (#2507).
  const game = stackedGame(folder, kit), kept = game ? keptStacked(game, parts, as) : null;
  if (kept && existsSync(kept)) {
    const now = new Date();
    utimesSync(kept, now, now);
    mkdirSync(dirname(out), { recursive: true });
    writeFileSync(out, readFileSync(kept));
    return out;
  }
  const stacked = await stackedOf(folder, parts), asked = { flags, addressOf: twins.addressOf, codeOf: twins.codeOf, cacheKey: twins.cacheKey, table: twins.table, as };
  if (stacked && kept) {
    await buildWasm(sources.map(file => stacked.copies.get(file) ?? file), out, { ...kit, folders: stacked.folders, ...asked });
    writeKeptFile(MODULES, kept, readFileSync(out));
    return out;
  }
  if (stacked) return buildWasm(sources.map(file => stacked.copies.get(file) ?? file), out, { ...kit, folders: stacked.folders, ...asked });
  return buildWasm(sources, out, { ...kit, folders: all, ...asked });
}

/** Everything a game's C is built from, its kit's and its libraries' among it, as one SHA-1. */
export async function sourcesOf(folder) {
  const { sources, all } = await partsOf(folder), hash = createHash('sha1');
  for (const [path, bytes] of flattenTree(filesFor(sources, [...all, join(folder, 'src')]))) hash.update(`\0${path}\0`).update(bytes);
  return hash.digest('hex');
}

/** What isn't in the C and still decides how a built game plays: what's done to its module past the linker, by which
 *  tools (#2666). Two builds whose functions are the same (wasm-functions.mjs) play the same only while this is too. */
export function pastTheLinker() {
  const hash = createHash('sha1').update(`${BINARYEN_VERSION}\0${withWaits}\0${atAddresses}\0`);
  for (const file of [join(C_BASE, 'pause.c'), fileURLToPath(new URL('./wasm-addresses.mjs', import.meta.url))]) hash.update(readFileSync(file)).update('\0');
  return hash.digest('hex');
}

// a file of the game's own that includes twins.h
const ASKS_FOR_TWINS = /^[ \t]*#[ \t]*include[ \t]*"twins\.h"/m;

/**
 * twins.h for a game, from `twins`, each function's { name, address, own } as its comment names it, and `named`, a Map of
 * the names the game gives addresses (its proof/addresses/): each one's address in the original as memory keeps
 * it, ADDRESS_<name>, and what turns an address kept in memory into the twin to call, for every twin but a file's own
 * static ones, which no table in another file can name. A function of the cartridge is Thumb code, whose address is
 * kept odd, unless the game's own names say otherwise. So is one of a program a Game Boy Advance game unpacks into its
 * slow work memory, with `unpacked` (#3020): the functions its comments name there are Thumb code too.
 */
export function twinsHeader(twins, named = new Map(), sizeOf = () => null, unpacked = false) {
  const addresses = new Map(named);
  const listed = [], code = [];
  for (const { name, address, own } of twins) {
    if (address === null) continue;
    if (!addresses.has(name)) addresses.set(name, address >= 0x08000000 || (unpacked && address >>> 24 === 2) ? address | 1 : address);
    if (!own && !listed.includes(name)) listed.push(name);
    // a twin of the cartridge's code, with how long the original's is, for a copy of it the game runs elsewhere
    const size = sizeOf(address & ~1);
    if (!own && address >= 0x08000000 && size && !code.some(each => each.name === name)) code.push({ name, address: address & ~1, size: Math.min(size, 512) });
  }
  const hex = value => `0x${(value >>> 0).toString(16).toUpperCase().padStart(8, '0')}u`;
  return `// The game's twins, by their addresses in the original. The build writes this from the comment above each function of
// the game's C, which names the function of the original it's the twin of, as the port map reads them
// (tools/README.md, The same-memory build), so nothing of it is kept in the repository.

#ifndef DREAMPORTS_TWINS_H
#define DREAMPORTS_TWINS_H

#include <stdint.h>

// each name's address in the original, as its memory keeps it
${[...addresses].map(([name, address]) => `#define ADDRESS_${name} ${hex(address)}`).join('\n')}

// every twin the table has
#define TWINS(TWIN_OF) ${listed.map(name => `TWIN_OF(${name})`).join(' ')}

// every twin of the cartridge's code, where the original has it and how long it is, to know a copy of it the game runs
// from elsewhere, as one that can't run from the cartridge while it reads the flash
#define TWIN_CODE(CODE_OF) ${code.map(({ name, address, size }) => `CODE_OF(${name}, ${hex(address)}, ${size}u)`).join(' ')}

/** The twin of the function the original has at \`address\`, as memory keeps it. It stops the game if there's none. */
void *kit_twin(uint32_t address);
/** The address the original has \`function\` at, as a pointer of the function's own kind, for a value kept in memory. */
#define TWIN_ADDRESS(function) ((__typeof__(&function))(uintptr_t)ADDRESS_##function)
/** The twin that a pointer kept in memory names, to call. */
#define TWIN(pointer) ((__typeof__(pointer))kit_twin((uint32_t)(uintptr_t)(pointer)))
/** Whether the \`size\` bytes at \`at\` are the original's code at \`from\`, a copy of it, and all in the module's memory. */
#define TWIN_SAME_CODE \\
  static int kit_twin_copy_of(uint32_t at, uint32_t from, uint32_t size) { \\
    if (at + size < at || at + size > __builtin_wasm_memory_size(0) * 65536u) return 0; \\
    for (uint32_t i = 0; i < size; i++) \\
      if (((const volatile uint8_t *)(uintptr_t)at)[i] != ((const volatile uint8_t *)(uintptr_t)from)[i]) return 0; \\
    return 1; \\
  }
#ifdef DP_TWIN_CHECK
/** In the function check, an address with no twin is the check's to name, as one a twin can't follow (gba/twin.mjs). */
void *__twin_no_code(uint32_t address);
#define TWIN_NONE(address) return __twin_no_code(address);
#else
/** In the game, an address with no twin stops it naming the address, as a function with no C stops it naming the
 *  function: the page gives kit_no_twin, and it throws (kit/c/game.js), as a computer's does (host-module.c). */
void *kit_no_twin(uint32_t address);
#define TWIN_NONE(address) return kit_no_twin(address);
#endif
/** How kit_twin is built: with nothing of clang's optimizer, which turns a switch whose cases sit evenly apart, as
 *  twins at addresses 0x40 apart do, into a table of the functions in the module's data, where the build gives each
 *  function's address in the original as any value in data, and the twin's number is lost (#1952). */
#if defined(__clang__)
#define TWIN_KEEPS_NUMBERS __attribute__((optnone, noinline))
#else
#define TWIN_KEEPS_NUMBERS
#endif
/** Defines kit_twin: write it once, in a file that declares every twin. A small number is a function of the module's
 *  own, as C keeps its pointers. A function of the cartridge is its twin with its Thumb bit or without, as memory keeps
 *  it odd and a game's names may give it even. An address with no twin in the work memory, where the game copied one
 *  of the cartridge's functions, is that function's twin, as the console runs the copy as it would the original. One in
 *  the cartridge is never a copy, however its first bytes look, as a twin's code can be a few bytes long (#2234). */
#define TWIN_TABLE \\
  TWIN_SAME_CODE \\
  TWIN_KEEPS_NUMBERS void *kit_twin(uint32_t address) { \\
    if (address < 0x10000u) return (void *)(uintptr_t)address; \\
    { uint32_t twin_thumb = TWIN_THUMB(address); (void)twin_thumb; TWINS(TWIN_CASE) } \\
    if (address < 0x08000000u) { TWIN_CODE(TWIN_COPY) } \\
    if (address < 0x02000000u) return (void *)(uintptr_t)address; \\
    TWIN_NONE(address) \\
  }
/** An address of the cartridge${unpacked ? ', or of a program unpacked into the slow work memory,' : ''} with its Thumb bit, as memory keeps a function's there. */
#define TWIN_THUMB(address) ((address) >= 0x08000000u${unpacked ? ' || (address) >> 24 == 2u' : ''} ? (address) | 1u : (address))
#define TWIN_CASE(name) if (twin_thumb == TWIN_THUMB(ADDRESS_##name)) return (void *)name;
#define TWIN_COPY(name, from, size) if (kit_twin_copy_of(address & ~1u, from, size)) return (void *)name;

#endif
`;
}

// writes a file the build makes if what it says is new
function writeMade(file, text) {
  if (existsSync(file) && readFileSync(file, 'utf8') === text) return;
  mkdirSync(dirname(file), { recursive: true });
  writeFileSync(file, text);
}

/** A game's twins.h, written if what it would say is new, as { folder, named, addressOf }, the folder it's in, the
 *  names the game gives addresses, and where the console keeps what a name names, as match and the function check
 *  read it, a label by its own address among them, or null for a game that doesn't include it: `folder` is the
 *  game's, or its version's. `table` is what its list of functions says of kit_twin besides (tableIn), and `tableFile`
 *  the file with the table itself, written beside it (twin-table.mjs), or null for a game that writes its own. */
export async function twinsFolder(folder) {
  const src = join(folder, 'src');
  if (!existsSync(src)) return null;
  const own = readdirSync(src).filter(name => /\.[ch]$/.test(name)).map(name => join(src, name));
  if (!own.some(file => ASKS_FOR_TWINS.test(readFileSync(file, 'utf8')))) return null;
  // the twins and the names' addresses are read as match and the function check read them (twins.mjs)
  const { versionTwins } = await import('./twins.mjs');
  const game = relative(join(REPO, 'games'), folder).split(sep).join('/');
  const { twinsOf, named, twins, shifts, libraries } = versionTwins(game);
  const { addressFinder } = await import('../gba/match.mjs');
  // how long each of the original's functions is, from the game's code map, to know a copy of one
  const { namedByAddress, readCodeMap } = await import('./proof-files.mjs');
  const sizes = new Map((codeMap => (codeMap ? namedByAddress(codeMap) : []))(readCodeMap(game)).map(f => [f.address, f.size]));
  const text = twinsHeader([...own.filter(file => file.endsWith('.c')), ...libraries.flatMap(library => library.files)].flatMap(file => twinsOf.get(file) ?? []), named, address => sizes.get(address) ?? null, consoleOfFolder(folder) === 'gba');
  const made = join(LOCAL, 'c', 'twins', ...game.split('/'));
  writeMade(join(made, 'twins.h'), text);
  const table = tableIn(text), sources = [...own.filter(file => file.endsWith('.c')), ...libraries.flatMap(library => library.files)], read = files => new Map(files.map(file => [file, readFileSync(file, 'utf8')]));
  const texts = read(sources), tableFile = [...texts.values()].some(each => WRITES_TABLE.test(each)) ? null : join(made, TABLE);
  if (tableFile) {
    const theirs = libraries.map(library => library.library.folder).flatMap(each => readdirSync(each).filter(name => name.endsWith('.h')).map(name => join(each, name)));
    writeMade(tableFile, twinTable(table.twins.map(([name]) => name), texts, read([...own.filter(file => file.endsWith('.h')), ...theirs])));
  } else rmSync(join(made, TABLE), { force: true });
  return { folder: made, tableFile, named, addressOf: addressFinder({ named, twins, shifts }), codeOf: name => (twins.get(name)?.size === 1 ? [...twins.get(name)][0] | 1 : null), cacheKey: JSON.stringify(shifts), table };
}

// what kit_twin goes through, in its order, as twins.h has it: `twins`, every twin's name with the address it answers to,
// and `copies`, where the original has the code a copy of one is known by and how long that is
function tableIn(header) {
  const at = new Map([...header.matchAll(/^#define ADDRESS_(\w+) 0x([0-9A-F]{8})u$/gm)].map(([, name, address]) => [name, parseInt(address, 16)]));
  return {
    twins: [...header.matchAll(/ TWIN_OF\((\w+)\)/g)].map(([, name]) => [name, at.get(name) >= 0x08000000 ? (at.get(name) | 1) >>> 0 : at.get(name)]),
    copies: [...header.matchAll(/ CODE_OF\(\w+, 0x([0-9A-F]{8})u, (\d+)u\)/g)].map(([, address, size]) => [parseInt(address, 16), Number(size)]),
  };
}

/** The folders under kit/ a game's build reads on `console`, as the repository has them, such as kit/c/ and kit/gba/c/. */
export const kitPaths = id => [C_BASE, ...(OWN[id] ? [OWN[id].folder] : [])].map(folder => `${inRepo(folder).replace(/\/$/, '')}/`);

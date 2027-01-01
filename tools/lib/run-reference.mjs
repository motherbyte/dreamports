// Runs what plays the original, for any console: the program writes each frame's picture hash, its one colour, the
// functions that ran in it and the pictures and states asked for, and its sound to a file (gba/original.c, libretro/host.c).

import { threadId } from 'node:worker_threads';
import { createHash } from 'node:crypto';
import { spawn } from 'node:child_process';
import { closeSync, copyFileSync, existsSync, mkdirSync, openSync, readFileSync, readSync, readdirSync, renameSync, rmSync, statSync, statfsSync, utimesSync, writeFileSync } from 'node:fs';
import { basename, isAbsolute, join, relative } from 'node:path';
import { LOCAL, REPO } from './paths.mjs';
import { samplesHash } from './sound.mjs';
import { mainRepoOf } from './workspace.mjs';

/** Where the original's kept plays are for the copy of the repository in `folder`: the main folder's, which every linked
 *  worktree shares, however it was made. */
export const keptPlaysOf = folder => join(mainRepoOf(folder), '.dreamports', 'reference');

const REF_CACHE_DIR = keptPlaysOf(REPO);
const REF_CACHE_DAYS = 14;
// a whole proof of the longest game here takes about 13 GB, and every folder of the repository shares them: they take
// no more than this, and leave the disk at least this much, looked at again each time so much more has been written
const REF_CACHE_BYTES = 80e9, REF_DISK_FREE = 40e9, REF_LOOK_AGAIN = 4e9;
const REF_CACHE_VERSION = 'REF_CACHE_V2';
// what asks a program to write a file of its own too, which a kept play wouldn't
const WRITES_ITS_OWN = ['DP_TIME', 'DP_TIME_CLOCK', 'DP_STARTS', 'DP_DRAW_DUMP', 'DP_WHY'];
let refCacheWritten = Infinity;

function pruneRefCache(written) {
  refCacheWritten += written;
  if (refCacheWritten < REF_LOOK_AGAIN) return;
  refCacheWritten = 0;
  try {
    const { bavail, bsize } = statfsSync(REF_CACHE_DIR);
    makeRoom(REF_CACHE_DIR, { days: REF_CACHE_DAYS, bytes: REF_CACHE_BYTES, short: REF_DISK_FREE - bavail * bsize });
  } catch {}
}

/** Clears the kept plays in `folder`, each a folder of its own, that nothing has used in `days` days, then as many of
 *  the longest unused as it takes for the rest to hold no more than `bytes`, and to give back the `short` bytes the
 *  disk needs. One used in the last hour stays, as a proof may be reading it, and so does one that can't be cleared. */
export function makeRoom(folder, { days, bytes, short = 0, now = Date.now() }) {
  const plays = readdirSync(folder).flatMap(name => {
    const path = join(folder, name);
    try {
      return [{ path, used: statSync(path).mtimeMs, bytes: readdirSync(path).reduce((sum, file) => sum + statSync(join(path, file)).size, 0) }];
    } catch { return []; }
  }).sort((a, b) => a.used - b.used);
  let over = Math.max(plays.reduce((sum, play) => sum + play.bytes, 0) - bytes, short);
  for (const play of plays) {
    if (play.used > now - 3600 * 1000 || (over <= 0 && play.used >= now - days * 24 * 3600 * 1000)) break;
    try {
      rmSync(play.path, { recursive: true, force: true });
      over -= play.bytes;
    } catch {}
  }
}

// what a file of the tools' own holds, read once for as long as it's the same file
const contents = new Map();
function contentOf(path, { size, mtimeMs }) {
  const key = `${path}\0${size}\0${mtimeMs}`;
  if (!contents.has(key)) contents.set(key, createHash('sha1').update(readFileSync(path)).digest('hex'));
  return contents.get(key);
}

/**
 * What a program is told, or the program itself, as a kept play's name has it. Every folder of the repository has its
 * own copy of the tools' programs, made at another time, so a file of the tools' own is known by its name and what it
 * holds, and a folder of theirs by its files', and every folder on the computer finds the plays any of them kept
 * (#2666). Any other file, as a person's copy of a game, which can be a disc of several gigabytes, is known by where it
 * is, its size and its date, and what names no file by its text.
 */
export function toldAs(text) {
  let at = null;
  try {
    if (typeof text === 'string' && isAbsolute(text)) at = statSync(text);
  } catch {
    // it names no file
  }
  if (!at) return text;
  const own = !/^\.\.|^[A-Za-z]:/.test(relative(LOCAL, text));
  if (at.isFile()) return own ? [basename(text), contentOf(text, at)] : [text, at.size, Math.trunc(at.mtimeMs)];
  if (!own || !at.isDirectory()) return text;
  return [basename(text), readdirSync(text, { recursive: true }).map(String).sort().map(name => {
    const file = join(text, name), inside = statSync(file, { throwIfNoEntry: false });
    return inside?.isFile() ? [name, contentOf(file, inside)] : name;
  })];
}

function buildRefCacheKey({ program, args, env, stands, width, height, stateBytes, buttonBytes, frames, ramCode, played, saves, sound, draws, soundLists, entries, registers, buffers }) {
  const canonical = {
    buttons: '__dp_buttons__', functions: '__dp_functions__', pictures: '__dp_pictures__',
    sound: sound ? '__dp_sound__' : '-', sets: '__dp_sets__', states: '__dp_states__',
    reads: '__dp_reads__', draws: '__dp_draws__', ramCode: '__dp_ramCode__', unpacks: '__dp_unpacks__',
    played: '__dp_played__', playedCode: '__dp_playedCode__', content: '__dp_content__', modules: '__dp_modules__',
    saves: '__dp_saves__', memory: '__dp_memory__', memoryOut: '__dp_memoryOut__',
    entries: '__dp_entries__', registers: '__dp_registers__', soundLists: '__dp_soundLists__', exact: '__dp_exact__',
  };
  const told = text => toldAs(Object.hasOwn(stands ?? {}, text) ? stands[text] : text);
  const hash = createHash('sha1').update(JSON.stringify([
    REF_CACHE_VERSION, toldAs(program), args(canonical).map(told), Object.entries(env ?? {}).sort(([a], [b]) => (a < b ? -1 : 1)).map(([name, value]) => [name, told(value)]),
    width, height, stateBytes, buttonBytes, frames, Boolean(ramCode), Boolean(played),
    Boolean(saves), Boolean(sound), Boolean(draws), Boolean(soundLists), Boolean(entries), Boolean(registers),
  ]));
  for (const buf of buffers) {
    hash.update('\0').update(String(buf ? buf.length : -1)).update('\0');
    if (buf && buf.length) hash.update(buf);
  }
  return hash.digest('hex');
}

function parseReferenceResult({ data, received, size, frames, width, height, stateBytes, functions, pictures, states, draws, soundLists, ramCode, played, saves, memory, entries, registers, stderr, aux }) {
  const broken = what => new Error(`The original's emulator handed over ${received.toLocaleString('en')} bytes, which don't hold its ${frames} frames as the tools read them: ${what}. That's the program that runs the original, not the game.`);
  if (size && received !== size) throw broken(`${size.toLocaleString('en')} were wanted`);
  const words = data.byteOffset % 4 ? data.buffer.slice(data.byteOffset, data.byteOffset + data.length) : data.buffer, origin = data.byteOffset % 4 ? 0 : data.byteOffset;
  const hashes = new Uint32Array(frames), plain = new Int32Array(frames), ran = new Array(frames), shown = new Map(), held = new Map();
  const wanted = new Set(pictures), wantedStates = new Set(states);
  let at = 0;
  for (let frame = 0; frame < frames; frame++) {
    if (at + 12 > data.length) throw broken(`it ends before frame ${frame}`);
    hashes[frame] = data.readUInt32LE(at);
    plain[frame] = data.readInt32LE(at + 4);
    const count = data.readUInt32LE(at + 8);
    if (at + 12 + count * 4 > data.length) throw broken(`frame ${frame} says ${count.toLocaleString('en')} functions ran, more than what's left holds`);
    ran[frame] = new Uint32Array(words, origin + at + 12, count);
    at += 12 + count * 4;
    if (wanted.has(frame)) {
      if (at + width * height * 2 > data.length) throw broken(`it ends in frame ${frame}'s picture`);
      shown.set(frame, new Uint16Array(words, origin + at, width * height));
      at += width * height * 2;
    }
    if (wantedStates.has(frame)) {
      if (at + stateBytes > data.length) throw broken(`it ends in frame ${frame}'s state`);
      held.set(frame, data.subarray(at, at + stateBytes));
      at += stateBytes;
    }
  }
  if (at !== data.length) throw broken(`${(data.length - at).toLocaleString('en')} bytes are left after the last frame`);
  let drawn = null;
  if (draws) {
    const pairs = new Uint32Array(new Uint8Array(readFileSync(aux.draws)).buffer);
    drawn = { hashes: pairs.filter((_, i) => i % 2 === 0), counts: pairs.filter((_, i) => i % 2 === 1) };
  }
  const heard = soundLists ? soundListsIn(aux.soundLists, aux.exact, frames) : null;
  let codeInRam = null, unpacked = null;
  if (ramCode) {
    const ramWords = new Uint32Array(new Uint8Array(readFileSync(aux.ramCode)).buffer);
    codeInRam = [];
    for (let i = 0; i + 3 <= ramWords.length; i += 3) codeInRam.push({ frame: ramWords[i], address: ramWords[i + 1] & ~1, thumb: !!(ramWords[i + 1] & 1), code: ramWords[i + 2] });
    const calls = existsSync(aux.unpacks) ? new Uint32Array(new Uint8Array(readFileSync(aux.unpacks)).buffer) : new Uint32Array(0);
    unpacked = [];
    for (let i = 0; i + 4 <= calls.length; i += 4) unpacked.push({ frame: calls[i], call: calls[i + 1], source: calls[i + 2], target: calls[i + 3] });
  }
  let whatPlayed = null;
  if (played) {
    const code = new Uint32Array(new Uint8Array(readFileSync(aux.playedCode)).buffer), made = [];
    for (let i = 0; i + 3 <= code.length;) {
      const [index, address, pieceSize] = code.subarray(i, i + 3), wordCount = Math.ceil(pieceSize / 4);
      made.push({ index, address, bytes: new Uint8Array(code.buffer, (i + 3) * 4, pieceSize) });
      i += 3 + wordCount;
    }
    const loads = existsSync(aux.modules) ? new Uint32Array(new Uint8Array(readFileSync(aux.modules)).buffer) : new Uint32Array(0);
    const modules = Array.from({ length: loads.length / 4 }, (_, i) => ({ frame: loads[i * 4], base: loads[i * 4 + 1], end: loads[i * 4 + 2], hash: loads[i * 4 + 3] }));
    whatPlayed = { records: new Uint32Array(new Uint8Array(readFileSync(aux.played)).buffer), made, content: new Uint32Array(new Uint8Array(readFileSync(aux.content)).buffer), modules };
  }
  let saved = null;
  if (saves) {
    const all = new Uint8Array(readFileSync(aux.saves)), view = new DataView(all.buffer);
    saved = [];
    for (let pos = 0; pos + 8 <= all.length;) {
      const frame = view.getUint32(pos, true), pieceSize = view.getUint32(pos + 4, true);
      saved.push({ frame, bytes: all.slice(pos + 8, pos + 8 + pieceSize) });
      pos += 8 + Math.ceil(pieceSize / 4) * 4;
    }
  }
  let workMemory = null;
  if (memory) {
    const all = readFileSync(aux.memoryOut);
    if (all.length < frames * 4) throw new Error('The program that runs the original wrote nothing of its work memory: npm run dp -- setup builds it again.');
    workMemory = { hashes: new Uint32Array(new Uint8Array(all.subarray(0, frames * 4)).buffer), bytes: all.length > frames * 4 ? all.subarray(frames * 4) : null };
  }
  const wordsOf = file => new Uint32Array(new Uint8Array(readFileSync(file)).buffer);
  const entryWords = entries ? wordsOf(aux.entries) : null;
  const sent = !entryWords ? null : Array.from({ length: Math.floor(entryWords.length / 3) }, (_, i) => {
    const [address, way, frame] = entryWords.subarray(i * 3, i * 3 + 3);
    return { address, way: [null, 'called', 'jumped', 'returned'][way & 0xFF], mode: way >>> 8, frame };
  });
  const registerWords = registers ? wordsOf(aux.registers) : null;
  const heldAt = !registerWords ? null : Array.from({ length: Math.floor(registerWords.length / 3) }, (_, i) => {
    const [index, axys, rest] = registerWords.subarray(i * 3, i * 3 + 3);
    return { index, a: axys & 0xFF, x: axys >> 8 & 0xFF, y: axys >> 16 & 0xFF, s: axys >>> 24, p: rest & 0xFF, frame: rest >>> 8 };
  });
  const outside = JSON.parse(stderr.split('\n').pop());
  return { ...(sent ? { entries: sent } : {}), ...(heldAt ? { registers: heldAt } : {}), ...(workMemory ? { memory: workMemory } : {}), ...(saved ? { saves: saved } : {}), ...(whatPlayed ? { played: whatPlayed } : {}), hashes, plain, ran, pictures: shown, states: held, draws: drawn, ...(heard ? { soundLists: heard } : {}), ...(codeInRam ? { ramCode: codeInRam, unpacks: unpacked } : {}), outside };
}

// how many runs this thread has started, which with its number keeps the files of two at once apart
let runs = 0;

// each frame's sound, from the file the original wrote, read as it's needed: a long recording's holds tens of
// megabytes. Once this has opened it, nothing else needs its name, so it goes as runReference ends
export function soundIn(file, frames) {
  const fd = openSync(file, 'r'), lengths = new Uint32Array(frames), at = new Float64Array(frames), word = Buffer.alloc(4);
  for (let frame = 0, position = 0; frame < frames; frame++) {
    readSync(fd, word, 0, 4, position);
    lengths[frame] = word.readUInt32LE();
    at[frame] = position + 4;
    position += 4 + lengths[frame] * 4;
  }
  let samples = new Int16Array(4096);
  return {
    lengths,
    read(frame) {
      const count = lengths[frame] * 2;
      if (samples.length < count) samples = new Int16Array(count);
      readSync(fd, samples, 0, count * 2, at[frame]);
      return samples.subarray(0, count);
    },
    close: () => closeSync(fd),
  };
}

// each frame's sound list, and its samples as the core made them, for a console whose emulator keeps sound lists
// (libretro/host.c): { hashes, counts } of the lists, and the samples' { pairs, hashes, read(frame) }, hashed as
// lib/sound.mjs's samplesHash does
function soundListsIn(listsFile, exactFile, frames) {
  const pairs = new Uint32Array(new Uint8Array(readFileSync(listsFile)).buffer);
  const bytes = readFileSync(exactFile), at = new Float64Array(frames), counts = new Uint32Array(frames), hashes = new Uint32Array(frames);
  for (let frame = 0, position = 0; frame < frames; frame++) {
    counts[frame] = bytes.readUInt32LE(position);
    at[frame] = position + 4;
    hashes[frame] = samplesHash(bytes.subarray(position + 4, position + 4 + counts[frame] * 4));
    position += 4 + counts[frame] * 4;
  }
  return {
    hashes: pairs.filter((_, i) => i % 2 === 0), counts: pairs.filter((_, i) => i % 2 === 1),
    samples: { pairs: counts, hashes, read: frame => new Int16Array(bytes.buffer.slice(bytes.byteOffset + at[frame], bytes.byteOffset + at[frame] + counts[frame] * 4)) },
  };
}

/**
 * Runs `frames` frames of the original from power-on. `buttons` holds each frame's buttons as bits, `functions` where
 * the code map's functions run ({ address, size, index, bytes }, as watchesOf in proof-files.mjs makes them: `index`
 * its place in the code map, by default its place here, and `bytes` its first 8 bytes as two words when it only counts
 * with those there), `ramCode` whether to list the code that runs in the work RAM, `pictures` the frames whose whole picture is wanted, in order, `sets` the values to write to
 * the work RAM as a frame starts ({ frame, address, bytes, value }), in the order of their frames, and `states` the
 * frames whose state is wanted, in order, and `reads` the values to read from the work RAM as a frame ends
 * ({ frame, address, bytes }), in the order of their frames. `program` and `args(files)` say what to run, and `width`, `height`,
 * `stateBytes` and `buttonBytes` what it writes and reads. What a run finds is kept, for the next that's asked the same (toldAs):
 * `stands` says what each name this run alone has for something, among `args` and `env`, stands for, and `cache` false keeps nothing.
 * Resolves to { hashes, plain, ran, pictures, states, sound, outside }: each frame's picture hash, its one colour when every
 * pixel has the same (15-bit) or else -1, the places in `functions` of those that ran in it, the pictures asked for
 * (15-bit colour, width x height), the states asked for (bytes), with `sound` { lengths, read(frame), close() }, each
 * frame's sound as it's needed (an Int16Array, overwritten by the next, of left and right samples, in 10-bit units
 * around the bias) or else null, and the last line the program wrote to stderr, as JSON, with the values `reads` asked
 * for under `reads`, in its order. With `ramCode`, also `ramCode`: { frame, address, thumb, code } for each time an
 * instruction ran at an address of the work RAM with other bytes than the last time, and `unpacks`: { frame, call,
 * source, target } for each time the BIOS unpacked the cartridge's data into the work RAM. With `saves`, also `saves`: the
 * cartridge's save memory each time a frame left other bytes in it, as { frame, bytes }. With `played`, also `played`:
 * { records, made, content }, what ran as the program writes it for DP_PLAYED, five words a record, the functions the
 * game made in memory as { index, address, bytes }, the cartridge's data it used, as written for DP_CONTENT, three
 * words a record, and `modules`, each module a PlayStation 2's IOP loaded, as { frame, base, end, hash } (libretro/ran-ps2.h). With `draws`, for a console whose emulator keeps draw lists (libretro/host.c), also
 * `draws` { hashes, counts }: for each frame, the hash of what the console gave its graphics chip and how many things.
 * With `memory`, { spec } as lib/memory.mjs makes it for a program that compares work memory (gba/original.c), also
 * `memory` { hashes, bytes }: the hash of the stretches' bytes as each frame ended, and the bytes at the frame the spec
 * names, or null. With `soundLists`, for a console whose emulator keeps sound lists (libretro/host.c), also `soundLists`:
 * for each frame, the hash of what the console gave its sound chip and how many things, and its samples exactly as the
 * emulator made them, as soundListsIn says. With `entries`, on a console whose program says them (libretro/ran.h), also `entries`: where the
 * processor was sent in ways only play shows, each { address, way, mode, frame }, `way` being 'called', 'jumped' through a
 * pointer or 'returned' to, and `mode` the processor's mode there as its emulator says it, 0 on a console with none. With `registers`, there too, also `registers`: what the processor held as functions of
 * `functions` started, each { index, a, x, y, s, p, frame }, a few for each function.
 */
export async function runReference({ program, args, env, stands = null, width, height, stateBytes = 0, buttonBytes = 2, frames, buttons, functions = [], ramCode = false, played = false, saves = false, pictures = [], sound = false, sets = [], states = [], reads = [], draws = false, soundLists = false, memory = null, entries = false, registers = false, progress = null, cache = true }) {
  const folder = join(LOCAL, 'tmp');
  mkdirSync(folder, { recursive: true });
  const id = `${process.pid}-${threadId}-${Date.now()}-${++runs}`;
  const files = {
    buttons: join(folder, `buttons-${id}.bin`), functions: join(folder, `functions-${id}.bin`), pictures: join(folder, `pictures-${id}.bin`),
    sound: join(folder, `sound-${id}.bin`), sets: join(folder, `sets-${id}.bin`), states: join(folder, `states-${id}.bin`),
    reads: join(folder, `reads-${id}.bin`), draws: join(folder, `draws-${id}.bin`), ramCode: join(folder, `ram-code-${id}.bin`), unpacks: join(folder, `unpacks-${id}.bin`),
    played: join(folder, `played-${id}.bin`), playedCode: join(folder, `played-code-${id}.bin`), content: join(folder, `content-${id}.bin`), modules: join(folder, `modules-${id}.bin`), saves: join(folder, `saves-${id}.bin`),
    memory: join(folder, `memory-${id}.bin`), memoryOut: join(folder, `memory-${id}.bin.out`),
    entries: join(folder, `entries-${id}.bin`), registers: join(folder, `registers-${id}.bin`),
    soundLists: join(folder, `sound-lists-${id}.bin`), exact: join(folder, `exact-${id}.bin`),
  };
  const buttonsBuf = new Uint8Array((buttonBytes === 4 ? Uint32Array : Uint16Array).from(buttons).buffer);
  const list = new Uint32Array(functions.length * 6);
  functions.forEach((f, i) => list.set([f.address, f.size, f.index ?? i, (f.bytes ? 1 : 0) | (f.arm7 ? 2 : 0), f.bytes?.[0] ?? 0, f.bytes?.[1] ?? 0], i * 6));
  const functionsBuf = new Uint8Array(list.buffer);
  const picturesBuf = new Uint8Array(Uint32Array.from(pictures).buffer);
  const setsBuf = new Uint8Array(Uint32Array.from(sets.flatMap(({ frame, address, bytes, value }) => [frame, address, bytes, value])).buffer);
  const statesBuf = new Uint8Array(Uint32Array.from(states).buffer);
  const readsBuf = new Uint8Array(Uint32Array.from(reads.flatMap(({ frame, address, bytes }) => [frame, address, bytes])).buffer);
  const size = functions.length ? 0 : frames * 12 + pictures.length * width * height * 2 + states.length * stateBytes;
  const cacheEnabled = cache !== false && !process.env.DP_NO_REF_CACHE && !WRITES_ITS_OWN.some(name => env?.[name] ?? process.env[name]);
  const cacheKey = cacheEnabled ? buildRefCacheKey({
    program, args, env, stands, width, height, stateBytes, buttonBytes, frames, ramCode, played, saves, sound, draws, soundLists, entries, registers,
    buffers: [buttonsBuf, functionsBuf, picturesBuf, setsBuf, statesBuf, readsBuf, memory?.spec ?? null],
  }) : null;
  const cacheDir = cacheKey ? join(REF_CACHE_DIR, cacheKey) : null;
  const auxKeys = [
    ...(draws ? ['draws'] : []),
    ...(soundLists ? ['soundLists', 'exact'] : []),
    ...(ramCode ? ['ramCode', 'unpacks'] : []),
    ...(played ? ['played', 'playedCode', 'content', 'modules'] : []),
    ...(saves ? ['saves'] : []),
    ...(memory ? ['memoryOut'] : []),
    ...(entries ? ['entries'] : []),
    ...(registers ? ['registers'] : []),
    ...(sound ? ['sound'] : []),
  ];

  if (cacheDir && existsSync(join(cacheDir, 'meta.json')) && existsSync(join(cacheDir, 'stdout.bin'))) {
    try {
      const meta = JSON.parse(readFileSync(join(cacheDir, 'meta.json'), 'utf8'));
      const data = readFileSync(join(cacheDir, 'stdout.bin'));
      const aux = Object.fromEntries(auxKeys.map(k => [k, join(cacheDir, `${k}.bin`)]));
      const parsed = parseReferenceResult({ data, received: data.length, size, frames, width, height, stateBytes, functions, pictures, states, draws, soundLists, ramCode, played, saves, memory, entries, registers, stderr: meta.stderr, aux });
      const now = new Date();
      try { utimesSync(cacheDir, now, now); } catch {}
      progress?.(1);
      return { ...parsed, sound: sound ? soundIn(aux.sound, frames) : null };
    } catch {
      try { rmSync(cacheDir, { recursive: true, force: true }); } catch {}
    }
  }

  writeFileSync(files.buttons, buttonsBuf);
  writeFileSync(files.functions, functionsBuf);
  writeFileSync(files.pictures, picturesBuf);
  writeFileSync(files.sets, setsBuf);
  writeFileSync(files.states, statesBuf);
  if (memory) writeFileSync(files.memory, memory.spec);
  writeFileSync(files.reads, readsBuf);
  try {
    // its files by their plain names, from their folder: only the copy's path has to survive the trip whatever it's called
    const names = Object.fromEntries(Object.entries(files).map(([key, file]) => [key, basename(file)]));
    if (!sound) names.sound = '-';
    const child = spawn(program, args(names), { cwd: folder, stdio: ['ignore', 'pipe', 'pipe'], env: { ...process.env, ...env, ...(reads.length ? { DP_READS: names.reads } : {}), ...(draws ? { DP_DRAWS: names.draws } : {}), ...(soundLists ? { DP_SOUNDS: names.soundLists, DP_SOUND_EXACT: names.exact } : {}), ...(memory ? { DP_MEMORY: names.memory } : {}), ...(saves ? { DP_SAVES: names.saves } : {}), ...(played ? { DP_PLAYED: names.played, DP_PLAYED_CODE: names.playedCode, DP_CONTENT: names.content, DP_MODULES: names.modules } : {}), ...(ramCode ? { DP_RAM_CODE: names.ramCode, DP_UNPACKS: names.unpacks } : {}), ...(entries ? { DP_ENTRIES: names.entries } : {}), ...(registers ? { DP_REGISTERS: names.registers } : {}) } });
    // with no functions, its size is known, and it needs no second copy of itself to end up in one piece
    const out = [], err = [], whole = Buffer.allocUnsafeSlow(size);
    let filled = 0, received = 0;
    child.stdout.on('data', chunk => {
      received += chunk.length;
      if (size) filled += chunk.copy(whole, filled);
      else out.push(chunk);
      // how far it has got, for a run someone waits on, when what it writes has a known size
      if (size) progress?.(Math.min(1, received / size));
    });
    child.stderr.on('data', chunk => err.push(chunk));
    const { code, signal } = await new Promise((resolve, reject) => { child.once('error', reject); child.once('close', (code, signal) => resolve({ code, signal })); });
    const stderr = Buffer.concat(err).toString('utf8').trim();
    if (signal) throw new Error(`The original's emulator stopped partway, with ${signal}, as one can on a copy it can't run.`);
    if (code !== 0) throw new Error(`The original didn't run: ${stderr}`);
    const data = size ? whole : Buffer.concat(out);
    out.length = 0;
    const parsed = parseReferenceResult({ data, received, size, frames, width, height, stateBytes, functions, pictures, states, draws, soundLists, ramCode, played, saves, memory, entries, registers, stderr, aux: files });
    let soundPath = files.sound;
    if (cacheDir) {
      const tmpCache = `${cacheDir}.${id}.tmp`;
      try {
        mkdirSync(tmpCache, { recursive: true });
        writeFileSync(join(tmpCache, 'stdout.bin'), data);
        for (const k of auxKeys) if (existsSync(files[k])) copyFileSync(files[k], join(tmpCache, `${k}.bin`));
        writeFileSync(join(tmpCache, 'meta.json'), JSON.stringify({ stderr }));
        try {
          renameSync(tmpCache, cacheDir);
        } catch {
          rmSync(tmpCache, { recursive: true, force: true });
        }
        if (sound && existsSync(join(cacheDir, 'sound.bin'))) soundPath = join(cacheDir, 'sound.bin');
        pruneRefCache(Object.values(files).reduce((sum, file) => sum + (existsSync(file) ? statSync(file).size : 0), data.length));
      } catch {
        try { rmSync(tmpCache, { recursive: true, force: true }); } catch {}
      }
    }
    return { ...parsed, sound: sound ? soundIn(soundPath, frames) : null };
  } finally {
    for (const file of Object.values(files)) rmSync(file, { force: true });
  }
}

/**
 * Runs the original along with a person, from power-on: `frame(buttons)` plays one frame with those bits held and
 * resolves to { picture, sound }, its picture as `runReference` gives one and its sound as bytes of left and right
 * samples, as `runReference` gives them too, and with `sized`, for a program that writes each picture's own width and
 * height after it, `size`. `end()` stops it. The same buttons at the same frames give `runReference` the same pictures.
 */
export function playReference({ program, args, cwd, env, width, height, buttonBytes = 2, sized = false }) {
  const child = spawn(program, args, { cwd, stdio: ['pipe', 'pipe', 'pipe'], env: { ...process.env, ...env } });
  const PICTURE = width * height * 2, COUNT = PICTURE + (sized ? 8 : 0);
  let data = Buffer.alloc(0), waiting = null, ended = null, stderr = '';
  const settle = () => {
    if (!waiting || data.length < COUNT + 4) return;
    const whole = COUNT + 4 + data.readUInt32LE(COUNT) * 4;
    if (data.length < whole) return;
    const { resolve } = waiting;
    waiting = null;
    resolve({
      picture: new Uint16Array(data.buffer.slice(data.byteOffset, data.byteOffset + PICTURE)),
      sound: data.subarray(COUNT + 4, whole),
      ...(sized ? { size: [data.readUInt32LE(PICTURE), data.readUInt32LE(PICTURE + 4)] } : {}),
    });
    data = data.subarray(whole);
  };
  child.stdout.on('data', chunk => {
    data = Buffer.concat([data, chunk]);
    settle();
  });
  child.stderr.on('data', chunk => { stderr += chunk; });
  child.stdin.on('error', () => {});   // it has gone, which the next line says
  child.once('close', () => {
    ended = new Error(`The original stopped running. ${stderr.trim()}`.trim());
    waiting?.reject(ended);
    waiting = null;
  });
  child.once('error', error => { ended = error; waiting?.reject(error); waiting = null; });
  const pack = buttonBytes === 4 ? Uint32Array : Uint16Array;
  return {
    frame: buttons => new Promise((resolve, reject) => {
      if (ended) return reject(ended);
      waiting = { resolve, reject };
      child.stdin.write(Buffer.from(pack.of(buttons).buffer));
    }),
    // resolves once it has ended, and let go of its files
    end: () => new Promise(resolve => {
      if (child.exitCode !== null || child.signalCode !== null) return resolve();
      child.once('close', resolve);
      child.stdin.end();
      child.kill();
    }),
  };
}

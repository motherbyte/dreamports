// Which of a game's recordings a step has to play again, and what each play found, kept for when it hasn't (#2666).
//
// A step changes a few functions of a game, and each of its recordings runs some of them. So a plain play of a game in C
// is kept with what it ran: every function of the built game, which a second play of the recording on a build that marks
// them says (follow.mjs). What it found stands while all that decided it is the same: the functions it ran, each made of
// the same code and values and found at the same address, wherever the linker puts them (wasm-functions.mjs), the page's
// own files, the recording, the original and what plays it, and the tools that compare the two. If it stopped for want
// of a function, that function still has to be missing. Anything else of the game can change, and nothing it found does.
//
// They're kept on this computer only, for every folder of the repository on it, as they hold what the original ran.

import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, readdirSync, renameSync, rmSync, statSync, utimesSync, writeFileSync } from 'node:fs';
import { dirname, join, relative, resolve } from 'node:path';
import { deserialize, serialize } from 'node:v8';
import { gunzipSync, gzipSync } from 'node:zlib';
import { buildGame, pastTheLinker, sourcesOf } from './c.mjs';
import { LOCAL, REPO, gameFolder, proofFolder, resultFolder, sharedProofFolder } from './paths.mjs';
import { cartridgeOf, readParts } from './proof-files.mjs';
import { startSavesOf } from './recording.mjs';
import { toldAs } from './run-reference.mjs';
import { fileServed } from './server.mjs';
import { mainRepoOf } from './workspace.mjs';

// how many plays of a recording are kept, the newest, as steps going on at the same time have it run different code, and
// for how many days after a step last asked for one
const EACH = 8, DAYS = 14;

// where a cartridge starts, on the one console whose games find their functions by address (c.mjs's twins.h)
const CARTRIDGE = 0x08000000;

// the tools a proof takes that decide nothing of what a recording finds, so neither they nor what only they take count:
// the builds of the game and of what plays its original, which are known by what they made, and what's said of a whole
// proof. Everything else the proof takes counts, and so does whatever it comes to take
const APART = [
  'tools/lib/c.mjs', 'tools/gba/build.mjs', 'tools/libretro/build.mjs', 'tools/lib/native-prove.mjs', 'tools/lib/recording-cache.mjs', 'tools/lib/at-once.mjs',
  'tools/lib/proofs.mjs', 'tools/lib/as-before.mjs', 'tools/lib/same-proof.mjs', 'tools/readme.mjs', 'tools/notes.mjs',
].map(file => join(REPO, file));

const sha1 = bytes => createHash('sha1').update(bytes).digest('hex');
const textOf = file => (existsSync(file) ? readFileSync(file, 'utf8') : null);

// where they start: the proof, and what says which functions a play ran and what each is made of, which only the build names
const PROOF = ['tools/prove.mjs', 'tools/lib/wasm-functions.mjs'].map(file => join(REPO, file));

/** The files of the tools that decide what a recording finds: `from` and every file they name, those those name, and on. */
export function toolsIn(from = PROOF, apart = APART) {
  const found = new Set(), left = [...from];
  while (left.length) {
    const file = left.pop();
    if (found.has(file) || apart.includes(file)) continue;
    found.add(file);
    if (!/\.m?js$/.test(file)) continue;
    for (const [, path] of readFileSync(file, 'utf8').matchAll(/['"`](\.{1,2}\/[^'"`\s$]+\.\w+)['"`]/g)) {
      const named = resolve(dirname(file), path);
      if (statSync(named, { throwIfNoEntry: false })?.isFile()) left.push(named);
    }
  }
  return [...found].sort();
}

/** What a play stopped for want of, from what the game threw (kit/c/game.js): { address } or { name }, null when it's
 *  something else, which the code that ran decides alone, and undefined when nothing here can tell. */
export function wantedBy(threw) {
  const [, address, name] = /called (?:0x([0-9A-F]{8})|(\w+)), which has no code/.exec(threw) ?? [];
  if (address) return { address: parseInt(address, 16) };
  if (name) return { name };
  // a call through a pointer that isn't one, or memory that isn't there, can come out otherwise in another module
  return /^\w*RuntimeError|^RangeError/.test(threw) ? undefined : null;
}

/** Whether a copy of a function in memory is still taken for the function it was, now that kit_twin goes through `now` in
 *  place of `was`, each [address, size] of the cartridge's code in its order: none is gone or moved, and no new one's
 *  code starts as an old one's does, or the other way round. `bytesAt(address, size)` is the cartridge's. */
export function sameCopies(was, now, bytesAt) {
  const added = [];
  let at = 0;
  for (const each of now) {
    if (at < was.length && was[at][0] === each[0] && was[at][1] === each[1]) at++;
    else added.push(each);
  }
  if (at < was.length) return false;
  const old = was.map(([address, size]) => Buffer.from(bytesAt(address, size)));
  return added.every(([address, size]) => {
    const own = Buffer.from(bytesAt(address, size));
    return old.every(bytes => bytes.compare(own, 0, Math.min(own.length, bytes.length), 0, Math.min(own.length, bytes.length)) !== 0);
  });
}

/**
 * The plays kept of `game`, for the game as its C is now, which is compiled for it. `find(recording)` resolves to
 * { play }, what a kept play that still stands found, as `keep` was given it, or to { changed }, the functions and files
 * that keep the newest from standing, if there's any. `keep(recording, found, told, lines)` keeps one: `told` is what the
 * second play said (prove.mjs). `playedOn(module)` says whether any was played on that very build of the game.
 */
export async function openPlays(game, { original, reference, copy }) {
  const out = join(LOCAL, 'c', 'functions', ...game.split('/'), 'functions.json'), from = await sourcesOf(gameFolder(game));
  mkdirSync(dirname(out), { recursive: true });
  const built = JSON.parse(readFileSync(await buildGame(gameFolder(game), out, { as: 'functions' }), 'utf8'));
  // each function by its name: how it's made, where the original has it, and the address kit_twin finds it by, if it's
  // the first there. Those of one name, as a header's in several files, are one here
  const first = new Map(), foundBy = new Map(), each = new Map();
  for (const [name, address] of built.twins ?? []) if (!first.has(address)) first.set(address, name);
  for (const [address, name] of first) foundBy.set(name, address);
  for (const { name, made, address } of built.functions) each.set(name, `${each.get(name) ?? ''}${made} ${address} ${foundBy.get(name)}\n`);
  const functions = new Map([...each].map(([name, text]) => [name, sha1(text).slice(0, 16)]));
  // what the page can call is asked for whether or not a play ran it, as the proof itself may have
  const given = built.functions.filter(f => f.given).map(f => f.name);
  // what decides which function a call into the console's own memory reaches: those the game has there, and the copies
  const inMemory = built.twins && { twins: built.twins.filter(([, address]) => address < CARTRIDGE), copies: built.copies };

  const proofs = [...new Set([sharedProofFolder(game), proofFolder(game)])];
  const base = sha1(JSON.stringify([
    process.version, original.sha1, pastTheLinker(), built.outside, reference.playedBy().map(toldAs),
    proofs.map(folder => ['original.json', 'code-map.json', 'route.json', 'saves.json'].map(name => textOf(join(folder, name)))),
    toolsIn().map(file => [relative(REPO, file), sha1(readFileSync(file))]),
  ]));
  const parts = readParts(game);
  const keyOf = recording => sha1(JSON.stringify([
    base, readFileSync(recording.file, 'utf8').replaceAll('\r\n', '\n'), Object.entries(startSavesOf(recording) ?? {}).map(([key, { bytes }]) => [key, sha1(bytes)]), parts.filter(part => part.recording === recording.name),
  ]));

  const cacheRoot = existsSync(join(LOCAL, 'proofs', 'recording-cache')) ? join(LOCAL, 'proofs', 'recording-cache') : join(mainRepoOf(REPO), '.dreamports', 'proofs', 'recording-cache');
  const kept = join(cacheRoot, ...game.split('/'), 'played'), recordings = join(kept, 'recordings'), modules = join(kept, 'modules');
  const files = new Map();
  const heldAt = async path => {
    if (!files.has(path)) {
      const file = await fileServed(path);
      files.set(path, file && sha1(readFileSync(file)));
    }
    return files.get(path);
  };
  // each kept play's file is its length, what it stands by, then what it found, so only the first is read to know
  const readHead = bytes => deserialize(gunzipSync(bytes.subarray(4, 4 + bytes.readUInt32LE(0))));
  const readBody = bytes => deserialize(gunzipSync(bytes.subarray(4 + bytes.readUInt32LE(0))));
  const playsOf = recording => {
    const folder = join(recordings, recording.name);
    if (!existsSync(folder)) return [];
    return readdirSync(folder).filter(name => name.endsWith('.play')).map(name => ({ name, file: join(folder, name), time: statSync(join(folder, name), { throwIfNoEntry: false })?.mtimeMs ?? 0 })).sort((a, b) => b.time - a.time);
  };
  const bytesAt = (address, size) => (bytesAt.cartridge ??= cartridgeOf(copy, original.console))(address, size);
  const same = (was, now) => JSON.stringify(was) === JSON.stringify(now);
  // what keeps a play from standing now, by name, or nothing
  async function changedSince({ ran, page, wanted, reached }) {
    const changed = ran.filter(([name, made]) => functions.get(name) !== made).map(([name]) => name);
    for (const [path, was] of page) if (await heldAt(path) !== was) changed.push(path);
    if (wanted?.name && functions.has(wanted.name)) changed.push(wanted.name);
    if (wanted?.address) for (const at of new Set([wanted.address, (wanted.address | 1) >>> 0])) if (first.has(at)) changed.push(first.get(at));
    // a call into memory that stopped the game for want of a function may find any new one
    if (reached && !(same(reached.twins, inMemory.twins) && (wanted?.address < CARTRIDGE ? same(reached.copies, inMemory.copies) : sameCopies(reached.copies, inMemory.copies, bytesAt)))) changed.push('kit_twin');
    return changed;
  }

  return {
    // how many functions the build has, and what it was built from
    functions: built.functions.length,
    from,
    async find(recording) {
      const key = keyOf(recording);
      let changed = null;
      for (const { name, file } of playsOf(recording)) {
        if (!name.startsWith(key)) continue;
        try {
          const bytes = readFileSync(file), since = await changedSince(readHead(bytes));
          if (since.length) {
            changed ??= since;
            continue;
          }
          const now = new Date(), play = readBody(bytes);
          utimesSync(file, now, now);
          return { play };
        } catch {
          // gone, or cut short: it's played again
        }
      }
      return { changed: changed ?? [] };
    },
    async keep(recording, found, told, lines) {
      const { ran, paths, stopped } = told, wanted = stopped ? wantedBy(stopped.error) : null, folder = resultFolder(game, recording.name);
      if (wanted === undefined || (wanted?.address && !inMemory) || found.wrong || found.unreached?.length || found.neverInPlay.length) return;
      const files = Object.fromEntries(['report.json', 'registers.json'].map(name => [name, textOf(join(folder, name))]).filter(([, text]) => text !== null));
      const names = [...new Set([...ran.map(at => built.functions[at].name), ...given])].sort();
      const reached = wanted?.address < CARTRIDGE || names.some(name => name.startsWith('kit_twin_copy_of')) ? inMemory : null;
      const page = [];
      for (const path of paths) page.push([path, await heldAt(path)]);
      const head = gzipSync(serialize({ ran: names.map(name => [name, functions.get(name)]), page, wanted, reached }));
      const body = gzipSync(serialize({ found, lines, change: told.change, clip: told.clip, files }));
      const length = Buffer.alloc(4), into = join(recordings, recording.name), file = join(into, `${keyOf(recording)}-${sha1(head).slice(0, 12)}.play`);
      length.writeUInt32LE(head.length);
      mkdirSync(into, { recursive: true });
      writeFileSync(`${file}.${process.pid}.part`, Buffer.concat([length, head, body]));
      renameSync(`${file}.${process.pid}.part`, file);
      const old = Date.now() - DAYS * 24 * 3600 * 1000;
      for (const [at, each] of playsOf(recording).entries()) if (at >= EACH || each.time < old) rmSync(each.file, { force: true });
    },
    /** Leaves nothing kept of the game. */
    forget() {
      rmSync(recordings, { recursive: true, force: true });
    },
    playedOn(module) {
      return existsSync(join(modules, sha1(readFileSync(module))));
    },
    /** Notes that a recording was played on this very build of the game, and came out as any kept of it had. */
    playedNow(module) {
      mkdirSync(modules, { recursive: true });
      writeFileSync(join(modules, sha1(readFileSync(module))), '');
      const old = Date.now() - DAYS * 24 * 3600 * 1000;
      for (const name of readdirSync(modules)) if ((statSync(join(modules, name), { throwIfNoEntry: false })?.mtimeMs ?? Infinity) < old) rmSync(join(modules, name), { force: true });
    },
  };
}

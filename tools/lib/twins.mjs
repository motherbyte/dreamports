// What match, the function check and the build each need to know of a game's version in C before they build it
// (../match.mjs, ../twin.mjs, c.mjs): every function its files define, with the function of the original each is the
// twin of, and the address of every name the game gives one, so the three never read them differently. The shared
// libraries a version takes (libraries.mjs) are read here too, so each tool takes their twins as the version's own.

import { existsSync, readFileSync } from 'node:fs';
import { dirname, join, relative, sep } from 'node:path';
import { HERE } from './files.mjs';
import { gameFolder, REPO } from './paths.mjs';
import { keptNames, namesOf } from './proof-pieces.mjs';
import { versionOf } from '../../src/lib/languages.mjs';
import { readOriginal } from './proof-files.mjs';
import { librariesFile, versionLibraries } from './libraries.mjs';
import { codeFiles, readShifts } from '../portmap.mjs';
import { twinsIn } from '../gba/match.mjs';

/** The names and addresses in a file shaped as proof/addresses.json, as a Map of name to address. */
export function readAddresses(file) {
  const inRepo = relative(REPO, file).split(sep).join('/');
  const where = inRepo.startsWith('..') ? file : inRepo;
  let found;
  try {
    found = JSON.parse(readFileSync(file, 'utf8'));
  } catch (error) {
    throw new Error(`${where} can't be read: ${error.message}`);
  }
  return new Map(namesOf(found, where).map(([name, address]) => [name, parseInt(address, 16)]));
}

// The console a version's code names addresses of (../portmap.mjs), as its proof/original.json or its game's says: the
// Game Boy Advance's when neither says, as every twin was before another console's.
function consoleOfVersion(folder) {
  for (const place of [folder, dirname(folder)]) {
    const file = join(place, 'proof', 'original.json');
    const console = existsSync(file) ? JSON.parse(readFileSync(file, 'utf8')).console : undefined;
    if (console) return console;
  }
  return 'gba';
}

/**
 * A version's twins and names (proof-pieces.mjs), for `game` such as sonic-advance/c, with `more`, another file of names
 * shaped as proof/addresses.json, read after them:
 *   folder    the version's folder, and shifts, how far the labels' release is from the copy (portmap.mjs)
 *   files     every .c file of the version
 *   twinsOf   a Map of each file to the functions it defines, as twinsIn gives them
 *   twinsFrom the same for any file, one from outside the version too, whose functions are in nothing else here
 *   twins     a Map of each function's name to the addresses the version says it's the twin of
 *   definedIn a Map of each function's name to the first file that defines it
 *   named     a Map of each name the game gives an address to that address
 *   libraries the shared libraries it takes, as versionLibraries gives them, whose files are among `files`
 *   givenOf   for a file of one of them, a Map of its twins' names to their addresses, as twinsIn takes it, or null
 */
export function versionTwins(game, more = null) {
  const folder = gameFolder(game), shifts = readShifts(game);
  // a version that takes no library doesn't read its original.json for it
  const libraries = existsSync(librariesFile(game)) ? versionLibraries(game, readOriginal(game).console) : [];
  const named = new Map();
  // the game's names, which every version shares, then the version's own, in its own proof/, then the values of the
  // libraries it takes, then `more`
  if (more && !existsSync(more)) throw new Error(`${more} isn't a file.`);
  for (const each of new Set([versionOf(game).game, game])) for (const [name, { address }] of keptNames(HERE, `games/${each}/proof`)) named.set(name, parseInt(address, 16));
  for (const library of libraries) for (const [name, address] of library.values) named.set(name, address);
  if (more) for (const [name, address] of readAddresses(more)) named.set(name, address);
  const given = new Map(libraries.flatMap(library => library.files.map(file => [file, library.functions])));
  const givenOf = file => given.get(file) ?? null;
  const files = [...codeFiles(folder, 'c').filter(file => file.endsWith('.c')), ...given.keys()];
  const console = consoleOfVersion(folder);
  const read = file => twinsIn(readFileSync(file, 'utf8'), givenOf(file) ? [] : shifts, givenOf(file), console);
  const twinsOf = new Map(files.map(file => [file, read(file)]));
  // a file from outside the version, as `match` takes to try one, says what its functions are the twins of the same way
  const twinsFrom = file => twinsOf.get(file) ?? read(file);
  const twins = new Map(), definedIn = new Map();
  for (const [file, defined] of twinsOf) {
    for (const { name, address } of defined) {
      if (address !== null) twins.set(name, (twins.get(name) ?? new Set()).add(address));
      if (!definedIn.has(name)) definedIn.set(name, file);
    }
  }
  return { folder, shifts, files, twinsOf, twinsFrom, twins, definedIn, named, libraries, givenOf };
}

/** Whether a virtual compiler tree path refers to a generated `twins.h` header. */
export function isTwinsHeaderPath(path) {
  return path === 'twins.h' || path.endsWith('/twins.h');
}

/**
 * Returns a cache-key slice of `twins.h` containing only macros a translation unit and its non-twins includes
 * can reference, so adding unrelated addresses or twins never invalidates unaffected object/stack caches.
 */
export function scopedTwinsHeader(twinsBytes, otherBytesList) {
  const text = Buffer.isBuffer(twinsBytes) ? twinsBytes.toString('utf8') : String(twinsBytes);
  if (!text.includes('#ifndef DREAMPORTS_TWINS_H')) return twinsBytes;
  const words = new Set();
  for (const buf of otherBytesList) {
    const src = (Buffer.isBuffer(buf) ? buf : Buffer.from(buf)).toString('latin1');
    if (/ADDRESS_##\w+\s*##/.test(src)) return twinsBytes;
    for (const m of src.matchAll(/\b([A-Za-z_]\w*)\b/g)) words.add(m[1]);
  }
  if (words.has('TWIN_TABLE') || words.has('TWINS') || words.has('TWIN_CODE')) return twinsBytes;
  const kept = [];
  for (const line of text.split('\n')) {
    if (line.startsWith('#define TWINS(') || line.startsWith('#define TWIN_CODE(')) continue;
    const m = /^#define\s+ADDRESS_([A-Za-z_]\w*)\b/.exec(line);
    if (m && !words.has(m[1]) && !words.has(`ADDRESS_${m[1]}`)) continue;
    kept.push(line);
  }
  return Buffer.from(kept.join('\n'));
}

/** Returns `flatMap` unchanged when `paths` has no `twins.h`, or a shallow copy with `twins.h` scoped to `paths`. */
export function scopeTwinsInTree(paths, flatMap) {
  const twinsPaths = paths.filter(isTwinsHeaderPath);
  if (!twinsPaths.length) return flatMap;
  const others = paths.filter(p => !isTwinsHeaderPath(p)).map(p => flatMap.get(p)).filter(Boolean);
  const scoped = new Map(flatMap);
  for (const p of twinsPaths) {
    const raw = flatMap.get(p);
    if (raw) scoped.set(p, scopedTwinsHeader(raw, others));
  }
  return scoped;
}

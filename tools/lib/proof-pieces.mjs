// The two files of a version that every step wrote in, its functions' proofs and the names it gives the original's
// values, each kept in pieces since #2776: a file for each file of C, so two steps on different files never write in
// the same one, and never clash.
//
//   proof/proofs.json             names the copy, and says the version is made a function at a time
//   proof/proofs/<file>.json      the proofs of the twins in src/<file>.c, as proofs.json held them all before
//   proof/addresses/<file>.json   the names src/<file>.c was the first to need, as addresses.json held them all before
//   proof/addresses.json          the names no file of C says, such as a call the compiler writes by itself, and the
//                                 names every version of a game shares, in the game's own proof/
//
// A shared library's file goes by its whole path, as proofs/kit/gba/c/lib/bios/bios.json. What's read is all of them
// together, and lines in the two files themselves still count, as a branch from before has them there: `npm run dp --
// proofs --place`, which `update` runs, puts each in its piece. A name can be in two pieces, as two steps can need the
// same one, but it means one address in the whole version. Everything here reads through lib/files.mjs, so a tool
// reads the files here or a commit's the same way.

import { mkdirSync, rmSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { joinProofs } from '../../src/lib/entries.mjs';
import { writeWhole } from './shared.mjs';

export const PROOFS = 'proofs.json', ADDRESSES = 'addresses.json';
const FOLDERS = { [PROOFS]: 'proofs', [ADDRESSES]: 'addresses' };
export const FROM = 'Each function\'s proof, as npm run dp -- match and npm run dp -- twin found it, is in proofs/, a file for each file of C: nothing else writes one';

/** The piece a file of C goes by, from its path in the version's folder, or a library's in the repository. */
export const pieceOf = source => `${source.replace(/^src\//, '').replace(/\.c$/, '')}.json`;

function parsed(files, path) {
  try {
    return JSON.parse(files.read(path));
  } catch (error) {
    throw new Error(`${path} can't be read: ${error.message}`);
  }
}

/** The pieces of PROOFS or ADDRESSES that a proof/ folder has, [{ piece, path, found }], `found` the JSON in it. */
export function piecesIn(files, folder, name) {
  const under = `${folder}/${FOLDERS[name]}`;
  return files.all(under).filter(path => path.endsWith('.json')).sort().map(path => ({ piece: path.slice(under.length + 1), path, found: parsed(files, path) }));
}

/** The paths of a proof/ folder's PROOFS or ADDRESSES: the file itself and its pieces, those there are. */
export const pathsOf = (files, folder, name) => [`${folder}/${name}`, ...files.all(`${folder}/${FOLDERS[name]}`).sort()].filter(path => files.read(path) !== null);

/** A version's proofs from its proof/ folder, all its pieces together as one proofs.json, or null without one. */
export function keptProofs(files, folder) {
  if (files.read(`${folder}/${PROOFS}`) === null) return null;
  return joinProofs(parsed(files, `${folder}/${PROOFS}`), piecesIn(files, folder, PROOFS).map(({ found }) => found));
}

/** Which piece has each function's line, or its place among the removed, as a Map: none for one in proofs.json itself. */
export function placesIn(files, folder) {
  const keyOf = line => (Array.isArray(line) ? line[0] : line);
  return new Map(piecesIn(files, folder, PROOFS).flatMap(({ piece, found }) => ['removed', 'starts', 'functions'].flatMap(list => (Array.isArray(found?.[list]) ? found[list] : []).map(line => [keyOf(line), piece]))));
}

const byKey = (a, b) => (a < b ? -1 : a > b ? 1 : 0);
/** The text of a proofs.json or a piece of one, a function to a line, in the code map's order: `original` and `from`
 *  for the file itself, and its lines as JSON has them. */
export function proofsText({ original, from, functions = [], starts = [], removed = [] }) {
  const list = (name, lines) => `  "${name}": [${lines.length ? `\n${lines.map(line => `    ${JSON.stringify(line)}`).join(',\n')}\n  ` : ''}]`;
  const sorted = lines => [...lines].sort(([a], [b]) => byKey(a, b));
  return `{\n${[
    ...(original === undefined ? [] : [`  "original": ${JSON.stringify(original)}`, `  "from": ${JSON.stringify(from)}`]),
    list('functions', sorted(functions)),
    ...(starts.length ? [list('starts', sorted(starts))] : []),
    ...(removed.length ? [list('removed', [...removed].sort())] : []),
  ].join(',\n')}\n}\n`;
}

/**
 * Every file a version's proofs make in its proof/ folder, a Map of each one's path to its text. The lines are as JSON
 * has them, and `placeOf(key)` is the piece a function's go in, or null for proofs.json itself.
 */
export function proofFiles(folder, { original, from = FROM, functions, starts = [], removed = [] }, placeOf) {
  const lines = new Map([[null, { functions: [], starts: [], removed: [] }]]);
  const add = (list, key, line) => {
    const piece = placeOf(key) ?? null;
    if (!lines.has(piece)) lines.set(piece, { functions: [], starts: [], removed: [] });
    lines.get(piece)[list].push(line);
  };
  for (const line of functions) add('functions', line[0], line);
  for (const line of starts) add('starts', line[0], line);
  for (const key of removed) add('removed', key, key);
  return new Map([...lines].map(([piece, its]) => (piece === null
    ? [`${folder}/${PROOFS}`, proofsText({ original, from, ...its })]
    : [`${folder}/${FOLDERS[PROOFS]}/${piece}`, proofsText(its)])));
}

/** The names and addresses of a file shaped as addresses.json, from its JSON, each address as it's written. Throws,
 *  saying what's wrong `where`, when it isn't one. */
export function namesOf(found, where) {
  const names = found?.addresses, entries = Object.entries(names ?? {});
  if (!names || typeof names !== 'object' || !entries.every(([name, address]) => /^[A-Za-z_]\w*$/.test(name) && typeof address === 'string' && /^[0-9A-F]{8}$/.test(address))) {
    throw new Error(`${where} needs "addresses": { "<name>": "<address>" }, with each address as eight capital hexadecimal digits.`);
  }
  return entries;
}

/**
 * The names a proof/ folder gives addresses, in its addresses.json and its pieces, as a Map of each name to
 * { address, piece }, `piece` null for one in addresses.json itself. Throws when two of them give a name different
 * addresses, as the game is built with one.
 */
export function keptNames(files, folder) {
  const names = new Map(), head = `${folder}/${ADDRESSES}`;
  const all = [...(files.read(head) === null ? [] : [{ piece: null, path: head, found: parsed(files, head) }]), ...piecesIn(files, folder, ADDRESSES)];
  for (const { piece, path, found } of all) {
    for (const [name, address] of namesOf(found, path)) {
      const other = names.get(name);
      if (!other) names.set(name, { address, piece, path });
      else if (other.address !== address) throw new Error(`${name} is ${other.address} in ${other.path} and ${address} in ${path}: a name means one address in the whole game, so put the wrong one right, or give one of them another name.`);
    }
  }
  return new Map([...names].map(([name, { address, piece }]) => [name, { address, piece }]));
}

/** Every file a proof/ folder's names make, a Map of each one's path to its text: `names` as keptNames gives them, and
 *  `about` what addresses.json says of itself, when it has any left. */
export function nameFiles(folder, names, about = undefined) {
  const pieces = new Map();
  for (const [name, { address, piece }] of names) pieces.set(piece, { ...pieces.get(piece), [name]: address });
  return new Map([...pieces].map(([piece, addresses]) => [
    piece === null ? `${folder}/${ADDRESSES}` : `${folder}/${FOLDERS[ADDRESSES]}/${piece}`,
    `${JSON.stringify({ ...(piece === null && about !== undefined ? { about } : {}), addresses }, null, 2)}\n`,
  ]));
}

/** What addresses.json says of itself, or undefined. */
export const aboutNames = (files, folder) => (files.read(`${folder}/${ADDRESSES}`) === null ? undefined : parsed(files, `${folder}/${ADDRESSES}`)?.about);

/** Writes what `wanted`, a Map of paths to texts, changes of a proof/ folder's PROOFS or ADDRESSES under `root`, whose
 *  files are `files`, and takes out the pieces it no longer has. Answers how many files it wrote or took out. */
export function writeKept(root, files, folder, name, wanted) {
  let changed = 0;
  for (const [path, text] of wanted) {
    if (files.read(path) === text) continue;
    mkdirSync(dirname(join(root, path)), { recursive: true });
    writeWhole(join(root, path), text);
    changed++;
  }
  for (const path of pathsOf(files, folder, name)) {
    if (wanted.has(path)) continue;
    rmSync(join(root, path));
    changed++;
  }
  return changed;
}

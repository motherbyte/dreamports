// Each recording's results in a file of its own (lib/results.mjs), and what they come to together, added up when it's
// read (lib/progress.mjs), on a made-up game of two functions. npm run check runs them.
import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { afterEach, beforeEach, test } from 'node:test';
import { filesIn } from '../lib/files.mjs';
import { LOCAL } from '../lib/paths.mjs';
import { layoutOf, playedOf, sameSet } from '../lib/played.mjs';
import { currentProgress, keepResults, progressText, readRows, unplaced } from '../lib/progress.mjs';
import { parseCodeMap, proofVersions } from '../lib/proof-files.mjs';
import { foldersOf, resultFiles } from '../lib/results.mjs';

const V = 'one/c', SHA1 = 'a'.repeat(40), AT = 0x08000000;
// a function that jumps through a register, with two cases nothing but play leads to, each of two instructions and a
// return, and the second with a branch that has a condition; then one of two instructions
const ROM = new Uint8Array(256);
[0x4700, 0x2001, 0x4770, 0x2800, 0xD000, 0x2002, 0x4770, 0x0000, 0x2003, 0x4770].forEach((op, i) => { ROM[i * 2] = op & 255; ROM[i * 2 + 1] = op >> 8; });
for (let at = 64; at < 160; at++) ROM[at] = at;
const MAP = { original: SHA1, from: 'made up', functions: [['08000000', 16], ['08000010', 4]] };
const codeMap = { ...parseCodeMap(MAP), console: 'gba' }, layout = layoutOf(codeMap);
const cartridge = (address, bytes) => ROM.slice(address - AT, address - AT + bytes);

// what ran, from the places that did and the ways branches went
const setOf = (...numbers) => { const set = new Uint8Array(layout.bytes); for (const n of numbers) set[n >> 3] |= 1 << (n & 7); return set; };
const ran = (...places) => places.map(place => place * 3);
const cell = n => { const set = new Uint8Array(1); set[0] = 1 << n; return set; };
const FIRST = setOf(...ran(0, 1, 2)), SECOND = setOf(...ran(0, 3, 4, 5, 6, 8, 9), 4 * 3 + 2);
const row = (functions, over = {}) => ({ frames: 10, matched: 10, differs: [], functions, ...over });
const ROWS = { first: row(['08000000']), second: row(['08000000', '08000010']) };
const played = { first: [FIRST, cell(2)], second: [SECOND, cell(3)] };

let cwd;
const files = () => filesIn(cwd);
const put = (path, value) => { mkdirSync(dirname(join(cwd, path)), { recursive: true }); writeFileSync(join(cwd, path), typeof value === 'string' ? value : JSON.stringify(value)); };
const all = () => Object.fromEntries(files().all('games').map(path => [path, readFileSync(join(cwd, path), 'utf8')]));
const prove = (names, rows, map = codeMap) => keepResults(V, { original: SHA1, rows, ran: {
  codeMap: map, cartridge, made: new Map(), sets: new Map(names.map(name => [name, played[name][0]])), used: new Map(names.map(name => [name, played[name][1]])),
} }, { files: files(), cwd });
beforeEach(() => {
  mkdirSync(join(LOCAL, 'tmp'), { recursive: true });
  cwd = mkdtempSync(join(LOCAL, 'tmp', 'results-'));
  put('games/one/proof/original.json', { console: 'gba', name: 'Made up', sha1: SHA1 });
  put('games/one/proof/code-map.json', MAP);
});
afterEach(() => rmSync(cwd, { recursive: true, force: true }));

test('a recording proven writes its own file and leaves every other as it was', () => {
  prove(['first'], { first: ROWS.first });
  const before = all();
  assert.equal(prove(['second'], ROWS), 1);
  const after = all();
  assert.deepEqual(Object.keys(after).filter(path => after[path] !== before[path]), ['games/one/c/proof/results/second.json']);
  // proving either again, with the same found, changes nothing
  assert.equal(prove(['first', 'second'], ROWS), 0);
});

test('which frames that differ also differ in sound moves nothing, unless it says how the first one does', () => {
  const differing = (soundDiffers, over = {}) => row(['08000000'], { frames: 90, matched: 10, differs: [[10, 89]], ...(soundDiffers ? { soundDiffers } : {}), ...over });
  prove(['first'], { first: differing([[20, 30]]) });
  assert.equal(prove(['first'], { first: differing([[21, 30], [40, 41]]) }), 0);
  assert.equal(prove(['first'], { first: differing(null) }), 0);
  assert.deepEqual(readRows(V, files()).first.soundDiffers, [[20, 30]]);
  // the first frame that differs is heard now, or something else changed with it
  assert.equal(prove(['first'], { first: differing([[10, 30]]) }), 1);
  assert.equal(prove(['first'], { first: differing([[12, 30]], { differs: [[12, 89]], matched: 12 }) }), 1);
  assert.deepEqual(readRows(V, files()).first.soundDiffers, [[12, 30]]);
});

test('two proven apart come to the same as both proven at once, whichever was first', () => {
  prove(['first', 'second'], ROWS);
  const once = all(), progress = currentProgress(V, files());
  for (const order of [['first', 'second'], ['second', 'first']]) {
    rmSync(join(cwd, 'games/one/c'), { recursive: true });
    prove([order[0]], { [order[0]]: ROWS[order[0]] });
    prove([order[1]], ROWS);
    assert.deepEqual(all(), once);
  }
  // every instruction either case holds, and both ways of the one branch, of which one was gone, and the four stretches
  // of 32 bytes with data in them
  assert.deepEqual(progress.played, { total: 11, played: 10, percent: 90.9 });
  assert.deepEqual(progress.content, { total: 4, read: 2, percent: 50 });
  assert.deepEqual([progress.percent, progress.proven], [100, { functions: 2, bytes: 20 }]);
  assert.deepEqual(progress.recordings, ROWS);
});

test('a recording the game no longer has takes its file with it, and what only it found of the code', () => {
  prove(['first', 'second'], ROWS);
  prove([], { first: ROWS.first });
  assert.deepEqual(resultFiles(files(), foldersOf(V).own), ['games/one/c/proof/results/first.json']);
  assert.deepEqual(currentProgress(V, files()).played, { total: 5, played: 3, percent: 60 });
});

test('what was played with another code map doesn\'t count, and a code map nothing was proven with says so', () => {
  prove(['first', 'second'], ROWS);
  const longer = { ...MAP, functions: [...MAP.functions, ['08000014', 4]] };
  put('games/one/proof/code-map.json', longer);
  assert.throws(() => currentProgress(V, files()), /followed\.json is of another code map than the game has now/);
  const map = { ...parseCodeMap(longer), console: 'gba' };
  played.first[0] = new Uint8Array(layoutOf(map).bytes).map((_, i) => FIRST[i] ?? 0);
  prove(['first'], ROWS, map);
  played.first[0] = FIRST;
  assert.deepEqual(Object.keys(playedOf(files(), foldersOf(V)).recordings), ['first']);
  // its row stays, as it was found, until it's played again
  assert.deepEqual(readRows(V, files()), ROWS);
});

test('a version from before each recording had its file reads the same, and gets them with the same numbers', () => {
  prove(['first', 'second'], ROWS);
  const progress = currentProgress(V, files()), { own } = foldersOf(V), { cells, ...kept } = playedOf(files(), foldersOf(V)), now = all();
  rmSync(join(cwd, own), { recursive: true });
  rmSync(join(cwd, 'games/one/proof/followed.json'));
  put(`${own}/progress.json`, progressText(progress));
  put(`${own}/played.json`, { ...kept, percent: 1, units: progress.played, cells: progress.content });
  assert.ok(unplaced(V, files()));
  assert.deepEqual(currentProgress(V, files()), progress);
  assert.deepEqual(playedOf(files(), foldersOf(V)).recordings, kept.recordings);
  prove([], ROWS);
  assert.ok(!unplaced(V, files()));
  const { [`${own}/progress.json`]: old, ...placed } = all();
  assert.deepEqual(placed, now);
  assert.equal(old, progressText(currentProgress(V, files())));
});

test('results proven on another copy are said, and a file that isn\'t JSON is named', () => {
  prove(['first'], { first: ROWS.first });
  const path = 'games/one/c/proof/results/first.json';
  put(path, all()[path].replace(SHA1, 'b'.repeat(40)));
  assert.equal(currentProgress(V, files()).original, 'b'.repeat(40));
  assert.deepEqual(readRows(V, files(), SHA1), {});
  put(path, '{');
  assert.throws(() => currentProgress(V, files()), /results\/first\.json can't be read/);
});

test('every version here has its recordings\' results in their own files, and they add up', () => {
  const versions = proofVersions().filter(version => Object.keys(readRows(version)).length);
  assert.ok(versions.length > 5);
  for (const version of versions) {
    assert.ok(!unplaced(version), version);
    assert.equal(currentProgress(version).original, JSON.parse(filesIn(join(LOCAL, '..')).read(`${foldersOf(version).shared}/original.json`)).sha1);
  }
  assert.ok(sameSet('', '') && !sameSet('', 'YwAA'));
});

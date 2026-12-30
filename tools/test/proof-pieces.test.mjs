// A version's proofs and names in a file for each file of C (tools/lib/proof-pieces.mjs, #2776): read together, written
// each in its own, and a name with one address in the whole version.

import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { after, test } from 'node:test';
import { filesIn } from '../lib/files.mjs';
import { ADDRESSES, FROM, keptNames, keptProofs, nameFiles, pieceOf, placesIn, proofFiles, PROOFS, writeKept } from '../lib/proof-pieces.mjs';
import { parseProofs, readProofs, twinMarks } from '../lib/proofs.mjs';
import { keptVersions } from '../lib/proof-files.mjs';
import { proofOf } from '../../src/lib/entries.mjs';

const root = mkdtempSync(join(tmpdir(), 'dp-pieces-'));
after(() => rmSync(root, { recursive: true, force: true }));
const files = filesIn(root), folder = 'games/one/c/proof';
const put = (path, what) => {
  mkdirSync(dirname(join(root, path)), { recursive: true });
  writeFileSync(join(root, path), typeof what === 'string' ? what : JSON.stringify(what));
};
const clean = () => rmSync(join(root, 'games'), { recursive: true, force: true });
const line = (key, letter = 'a') => [key, 'bytes', letter.repeat(16), 'b'.repeat(16)];

test('a file of C goes by its path in src/, and a library\'s by its whole path', () => {
  assert.equal(pieceOf('src/player.c'), 'player.json');
  assert.equal(pieceOf('src/boss/act-1.c'), 'boss/act-1.json');
  assert.equal(pieceOf('kit/gba/c/lib/bios/bios.c'), 'kit/gba/c/lib/bios/bios.json');
});

test('proofs in one file and in pieces read the same, and are written each in the file of its twin', () => {
  clean();
  const lines = [line('08000100'), line('08000200'), line('08000300')], starts = [['08000400', 'c'.repeat(16), 'd'.repeat(16), 12]];
  put(`${folder}/${PROOFS}`, { original: 'x', from: 'the tools', functions: lines, starts, removed: ['08000500'] });
  const whole = keptProofs(files, folder);
  assert.equal(placesIn(files, folder).size, 0, 'nothing is in a piece yet');
  const place = { '08000100': 'one.json', '08000200': 'boss/two.json', '08000300': 'one.json', '08000400': 'boss/two.json' };
  const wanted = proofFiles(folder, whole, key => place[key]);
  assert.equal(writeKept(root, files, folder, PROOFS, wanted), 2 + 1);
  assert.deepEqual(files.all(folder).sort(), [`${folder}/proofs.json`, `${folder}/proofs/boss/two.json`, `${folder}/proofs/one.json`]);
  assert.deepEqual(JSON.parse(files.read(`${folder}/proofs/one.json`)), { functions: [lines[0], lines[2]] });
  assert.deepEqual(JSON.parse(files.read(`${folder}/proofs.json`)).functions, []);
  assert.deepEqual(parseProofs(keptProofs(files, folder)), parseProofs(whole));
  assert.equal(writeKept(root, files, folder, PROOFS, wanted), 0, 'and writing them again changes nothing');
  // a file whose last twin went has no piece left
  const fewer = { ...whole, functions: [lines[1]] };
  assert.equal(writeKept(root, files, folder, PROOFS, proofFiles(folder, fewer, key => place[key])), 1);
  assert.equal(files.read(`${folder}/proofs/one.json`), null);
  assert.ok(FROM.includes('proofs/'));
});

test('a piece no tool wrote, and a function in two, are refused, by the tools and by the site', () => {
  clean();
  put(`${folder}/${PROOFS}`, { original: 'x', from: 'the tools' });
  put(`${folder}/proofs/one.json`, { functions: [line('08000100')] });
  assert.equal(parseProofs(keptProofs(files, folder)).functions.size, 1, 'a proofs.json with no list of its own has none of its own');
  put(`${folder}/proofs/two.json`, { functions: [line('08000100')] });
  assert.throws(() => parseProofs(keptProofs(files, folder)), /lists a function twice/);
  for (const wrong of [{}, [], { functions: 'none' }, null]) {
    put(`${folder}/proofs/two.json`, JSON.stringify(wrong));
    const kept = keptProofs(files, folder);
    assert.throws(() => parseProofs(kept), /only they write a function's proof/, JSON.stringify(wrong));
    assert.throws(() => proofOf('one/c', { original: { sha1: 'x' }, map: { original: 'x', functions: [['08000100', 4]] }, portMap: { original: 'x', functions: [] }, proofs: kept }), /isn't as npm run dp -- match/);
  }
  put(`${folder}/proofs/two.json`, '{');
  assert.throws(() => keptProofs(files, folder), /proofs\/two\.json can't be read/);
});

test('a name can be in two files with one address, and never with two', () => {
  clean();
  put(`${folder}/${ADDRESSES}`, { about: 'a word', addresses: { __udivsi3: '08000010' } });
  put(`${folder}/addresses/one.json`, { addresses: { gTasks: '03000000', gFlags: '03000004' } });
  put(`${folder}/addresses/two.json`, { addresses: { gTasks: '03000000' } });
  const names = keptNames(files, folder);
  assert.deepEqual([...names], [['__udivsi3', { address: '08000010', piece: null }], ['gTasks', { address: '03000000', piece: 'one.json' }], ['gFlags', { address: '03000004', piece: 'one.json' }]]);
  assert.deepEqual(JSON.parse(nameFiles(folder, names, 'a word').get(`${folder}/${ADDRESSES}`)), { about: 'a word', addresses: { __udivsi3: '08000010' } });
  put(`${folder}/addresses/two.json`, { addresses: { gTasks: '03000008' } });
  assert.throws(() => keptNames(files, folder), /gTasks is 03000000 in .*one\.json and 03000008 in .*two\.json: a name means one address/);
});

test('every proof main keeps is in the file of its twin', () => {
  for (const version of keptVersions()) {
    if (!readProofs(version)) continue;
    const places = placesIn(filesIn(join(import.meta.dirname, '../..')), `games/${version}/proof`);
    const marks = twinMarks(version), wrong = [...readProofs(version).functions.keys()].filter(key => marks.has(key) && places.get(key) !== pieceOf(marks.get(key).file));
    assert.deepEqual(wrong, [], version);
  }
});

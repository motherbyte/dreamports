// Unit tests for what match remembers of the different forms of each twin (#2958): tools/lib/match-tries.mjs.
// Run with: node --test tools/test/match-tries.test.mjs

import test from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { basename, join } from 'node:path';
import { forgetTries, formMark, keyFile, matchTries, readTries, rememberTry, triesFile, twinCommand, useTwinLine } from '../lib/match-tries.mjs';

const VERSION = 'made-up/c', KEY = '002D6FC8', NAME = 'Weigh', AT = `0x${KEY}`;
const KEY2 = '00300000', AT2 = `0x${KEY2}`;
const mark = n => n.toString(16).padStart(16, '0');
const formText = items => items.map(([name, number]) => `/* ${name}: a form */\nint ${name}(int x) {\n  return x + ${number};\n}\n`).join('\n');
const outsideForm = (key, name, extra = {}) => ({
  key, name, at: `0x${key}`, same: false, found: false, mapped: true, missing: false, gpSame: false, ...extra,
});
const outside = (session, items) => session.outside({
  text: formText(items), functions: items.map(([name]) => outsideForm(KEY, name)),
});
const folderOf = t => {
  const folder = mkdtempSync(join(tmpdir(), 'dp-match-tries-'));
  t.after(() => rmSync(folder, { recursive: true, force: true }));
  return folder;
};
const run = (base, extra = {}) => matchTries({
  version: VERSION, game: VERSION, console: 'ps2', was: { text: 'code', marks: new Map() }, base,
  proofs: { functions: new Map() }, changed: () => false, ...extra,
});
const differs = (session, markValue, extra = {}) => session.differs({
  key: KEY, name: NAME, at: AT, mark: markValue, inside: true, mapped: true, missing: false, gpSame: false, ...extra,
});

test('the same mark seen again is not another form', t => {
  const base = folderOf(t), session = run(base);
  assert.equal(differs(session, mark(1)), null);
  assert.equal(differs(session, mark(1)), null);
  assert.deepEqual(readTries(VERSION, KEY, base), [mark(1)]);
});

test('three different forms say nothing, the third again says nothing, and the fourth says to use twin', t => {
  const base = folderOf(t), session = run(base);
  assert.equal(differs(session, mark(1)), null);
  assert.equal(differs(session, mark(2)), null);
  assert.equal(differs(session, mark(3)), null);
  assert.equal(differs(session, mark(3)), null);
  const line = differs(session, mark(4));
  assert.equal(line, useTwinLine({
    at: AT, name: NAME, count: 4,
    command: `npm run dp -- twin ${VERSION} ${AT}`,
  }));
  assert.equal(line, `  Use twin  ${AT} ${NAME}: 4 forms of it have differed. When its C does what the original does, stop changing it to get the same bytes, and prove it by the same memory: npm run dp -- twin ${VERSION} ${AT}`);
  assert.deepEqual(readTries(VERSION, KEY, base), [mark(1), mark(2), mark(3), mark(4)]);
});

test('finding the function the same clears the forms kept for it', t => {
  const base = folderOf(t);
  for (const n of [1, 2, 3, 4]) rememberTry(VERSION, KEY, mark(n), base);
  assert.ok(existsSync(triesFile(VERSION, KEY, base)));
  run(base).same(KEY);
  assert.equal(existsSync(triesFile(VERSION, KEY, base)), false);
  assert.deepEqual(readTries(VERSION, KEY, base), []);
});

test('a damaged or wrongly shaped file counts as none', t => {
  const base = folderOf(t), file = triesFile(VERSION, KEY, base);
  mkdirSync(join(base, 'match', VERSION, 'tries'), { recursive: true });
  for (const text of ['{not json', '{"marks":["a"]}', '["a",2]', '{"marks":"a"}']) {
    writeFileSync(file, text);
    assert.deepEqual(readTries(VERSION, KEY, base), [], text);
  }
  writeFileSync(file, '"a"');
  assert.equal(rememberTry(VERSION, KEY, mark(7), base), 1);
  assert.deepEqual(readTries(VERSION, KEY, base), [mark(7)]);
});

test('an unwritable place does not throw, and counts as none', t => {
  const folder = folderOf(t), base = join(folder, 'not-a-folder');
  writeFileSync(base, 'a file where the folder would be');
  assert.doesNotThrow(() => rememberTry(VERSION, KEY, mark(1), base));
  assert.equal(rememberTry(VERSION, KEY, mark(1), base), null);
  assert.deepEqual(readTries(VERSION, KEY, base), []);
  assert.doesNotThrow(() => forgetTries(VERSION, KEY, base));
  assert.equal(differs(run(base), mark(1)), null);
});

test('keys with @ and ~ make a safe file name', t => {
  const base = folderOf(t);
  for (const key of ['000007A4@SOUND.IRX', '00123456~vu']) {
    assert.equal(rememberTry(VERSION, key, mark(1), base), 1);
    const file = triesFile(VERSION, key, base);
    assert.ok(existsSync(file));
    const name = basename(file);
    assert.match(name, /^[A-Za-z0-9._@~-]+\.json$/);
    assert.ok(!/[<>:"/\\|?*]/.test(name));
    assert.equal(readTries(VERSION, key, base).length, 1);
  }
  assert.equal(keyFile('000007A4@SOUND.IRX'), '000007A4@SOUND.IRX.json');
  assert.equal(keyFile('00123456~vu'), '00123456~vu.json');
  assert.ok(!/[<>:"/\\|?*]/.test(keyFile('00000000@BAD:NAME|?*')));
});

test('at most about 100 marks are kept', t => {
  const base = folderOf(t);
  let count = 0;
  for (let n = 1; n <= 105; n++) count = rememberTry(VERSION, KEY, mark(n), base);
  const marks = readTries(VERSION, KEY, base);
  assert.equal(count, 100);
  assert.equal(marks.length, 100);
  assert.deepEqual(marks, Array.from({ length: 100 }, (_, i) => mark(i + 6)));
  assert.ok(readFileSync(triesFile(VERSION, KEY, base), 'utf8').length < 2000);
});

test('says nothing for a proof that holds, a missing address, the other -G setting, --addresses, else or changed code', t => {
  const base = folderOf(t);
  const proof = { functions: new Map([[KEY, { kind: 'bytes', twin: mark(1) }]]) };
  assert.equal(differs(run(base, { proofs: proof }), mark(1)), null);
  assert.deepEqual(readTries(VERSION, KEY, base), []);
  const session = run(base);
  assert.equal(differs(session, mark(2), { inside: false }), null);
  assert.equal(differs(session, mark(2), { mapped: false }), null);
  assert.equal(differs(session, mark(2), { missing: true }), null);
  assert.equal(differs(session, mark(2), { gpSame: true }), null);
  assert.deepEqual(readTries(VERSION, KEY, base), []);
  assert.equal(differs(run(base, { addresses: true }), mark(2)), null);
  assert.equal(differs(run(base, { was: null }), mark(2)), null);
  assert.equal(differs(run(base, { changed: () => true }), mark(2)), null);
  assert.deepEqual(readTries(VERSION, KEY, base), []);
});

test('the Game Boy Advance command takes --memories only with a recording or kept memories', () => {
  const command = gbaMemories => twinCommand({ version: VERSION, game: VERSION, console: 'gba', key: KEY, base: '/nowhere', gbaMemories });
  assert.equal(command(false), `npm run dp -- twin ${VERSION} ${AT}`);
  assert.equal(command(true), `npm run dp -- twin ${VERSION} ${AT} --memories`);
});

test('a form of a file from outside is marked by its code, its name replaced, and its file outside the functions', () => {
  const one = '// one\nint Weigh(int x) {\n  return x + 1;\n}\n';
  const same = '/* another */\nint Scale(int x)\n{\n\n    return x + 1;\n}\n';
  const changed = one.replace('x + 1', 'x + 2');
  const longer = 'int Weigh(int x) {\n  return WeighMore(x) + aWeigh + Weigh_x;\n}\n';
  const renamed = 'int Scale(int x) {\n  return WeighMore(x) + aWeigh + Weigh_x;\n}\n';
  const marked = formMark(one, 'Weigh');
  assert.match(marked, /^\S{1,64}$/);
  assert.equal(marked, formMark(same, 'Scale'));
  assert.notEqual(marked, formMark(changed, 'Weigh'));
  assert.equal(formMark(longer, 'Weigh'), formMark(renamed, 'Scale'));
  assert.notEqual(formMark(`#define K 1\n${one}`, 'Weigh'), formMark(`#define K 2\n${one}`, 'Weigh'));
  assert.equal(formMark(one, 'Missing'), null);
  assert.equal(formMark('int x;', 'Weigh'), null);
  assert.equal(formMark(null, 'Weigh'), null);
});

test('several forms of one function in an outside file each count', t => {
  const base = folderOf(t), session = run(base);
  const items = [['WeighA', 1], ['WeighB', 2], ['WeighC', 3]];
  assert.deepEqual(outside(session, items), []);
  assert.equal(readTries(VERSION, KEY, base).length, 3);
});

test('one line is given for a key however many forms the outside file has', t => {
  const base = folderOf(t), session = run(base);
  const items = [['WeighA', 1], ['WeighB', 2], ['WeighC', 3], ['WeighD', 4], ['WeighE', 5], ['WeighF', 6]];
  const lines = outside(session, items);
  assert.equal(lines.length, 1);
  assert.equal(lines[0], useTwinLine({
    at: AT, name: 'WeighF', count: 6, outside: true,
    command: `npm run dp -- twin ${VERSION} ${AT}`,
  }));
  assert.equal(lines[0], `  Use twin  ${AT} WeighF: 6 forms of it have differed. When its C does what the original does, stop changing it to get the same bytes, put it in the version's own files, and prove it by the same memory: npm run dp -- twin ${VERSION} ${AT}`);
  assert.equal(readTries(VERSION, KEY, base).length, 6);
});

test('a same or found form in an outside file silences its key and counts nothing, but not another key', t => {
  for (const flag of [{ same: true }, { found: true }]) {
    const base = folderOf(t), session = run(base);
    const items = [['WeighA', 1], ['WeighB', 2], ['WeighC', 3], ['WeighD', 4]];
    const other = [['CountA', 7], ['CountB', 8], ['CountC', 9], ['CountD', 10]];
    const text = formText([...items, ...other]);
    const functions = [
      ...items.map(([name]) => outsideForm(KEY, name, flag)),
      ...other.map(([name]) => outsideForm(KEY2, name)),
    ];
    const lines = session.outside({ text, functions });
    assert.deepEqual(readTries(VERSION, KEY, base), []);
    assert.equal(lines.length, 1);
    assert.ok(lines[0].includes(`${AT2} CountD`));
    assert.equal(readTries(VERSION, KEY2, base).length, 4);
  }
});

test('a proof that holds silences an outside file for that key', t => {
  const base = folderOf(t), own = { mark: mark(9) };
  const was = { text: 'code', marks: new Map([[KEY, own]]) };
  const proofs = { functions: new Map([[KEY, { kind: 'bytes', twin: own.mark }]]) };
  const items = [['WeighA', 1], ['WeighB', 2], ['WeighC', 3], ['WeighD', 4]];
  const lines = outside(run(base, { was, proofs }), items);
  assert.deepEqual(lines, []);
  assert.deepEqual(readTries(VERSION, KEY, base), []);
  const stale = run(base, { was, proofs: { functions: new Map([[KEY, { kind: 'bytes', twin: mark(8) }]]) } });
  assert.equal(outside(stale, items).length, 1);
});

test('forms of the version\'s own files and outside ones add up', t => {
  const base = folderOf(t), session = run(base);
  for (const n of [1, 2, 3]) assert.equal(differs(session, mark(n)), null);
  const lines = outside(session, [['WeighA', 1]]);
  assert.equal(lines.length, 1);
  assert.equal(lines[0], useTwinLine({
    at: AT, name: 'WeighA', count: 4, outside: true,
    command: `npm run dp -- twin ${VERSION} ${AT}`,
  }));
  assert.equal(readTries(VERSION, KEY, base).length, 4);
});

test('--addresses counts outside forms and still not the version\'s own, and a version with no proofs counts none', t => {
  const base = folderOf(t), session = run(base, { addresses: true });
  const items = [['WeighA', 1], ['WeighB', 2], ['WeighC', 3], ['WeighD', 4]];
  const lines = outside(session, items);
  assert.equal(lines.length, 1);
  assert.equal(lines[0], useTwinLine({
    at: AT, name: 'WeighD', count: 4, outside: true,
    command: `npm run dp -- twin ${VERSION} ${AT}`,
  }));
  assert.equal(differs(session, mark(1)), null);
  assert.equal(readTries(VERSION, KEY, base).length, 4);
  const none = run(folderOf(t), { was: null });
  assert.deepEqual(outside(none, items), []);
});

test('unmapped, missing and gpSame forms are not counted outside', t => {
  const base = folderOf(t), session = run(base);
  const items = [['WeighA', 1], ['WeighB', 2], ['WeighC', 3], ['WeighD', 4]];
  const text = formText(items);
  const functions = [
    outsideForm(KEY, 'WeighA', { mapped: false }),
    outsideForm(KEY, 'WeighB', { missing: true }),
    outsideForm(KEY, 'WeighC', { gpSame: true }),
    outsideForm(KEY, 'WeighD'),
  ];
  assert.deepEqual(session.outside({ text, functions }), []);
  assert.deepEqual(readTries(VERSION, KEY, base), [formMark(text, 'WeighD')]);
});

test('an unwritable folder does not throw for an outside file', t => {
  const folder = folderOf(t), base = join(folder, 'not-a-folder');
  writeFileSync(base, 'a file where the folder would be');
  const items = [['WeighA', 1], ['WeighB', 2], ['WeighC', 3], ['WeighD', 4]];
  let lines;
  assert.doesNotThrow(() => { lines = outside(run(base), items); });
  assert.deepEqual(lines, []);
  assert.equal(outside(run(folderOf(t)), items).length, 1);
});

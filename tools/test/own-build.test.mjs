// A build in a folder of its own (lib/own-build.mjs): two builds of one file at the same moment each read back what
// they built, and what a person reads stands whole at its usual place.

import assert from 'node:assert/strict';
import { mkdtempSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { test } from 'node:test';
import { setTimeout as wait } from 'node:timers/promises';
import { inOwnFolder } from '../lib/own-build.mjs';

const inFolder = async run => {
  const folder = mkdtempSync(join(tmpdir(), 'own-build-'));
  try { await run(folder); } finally { rmSync(folder, { recursive: true, force: true }); }
};

// a build as a compiler makes one: its input written, a while, and its output made from what the input then says
const build = (work, text, time) => inOwnFolder(work, async own => {
  writeFileSync(`${own}.i`, text);
  await wait(time);
  writeFileSync(`${own}.s`, `built from ${readFileSync(`${own}.i`, 'utf8')}`);
  await wait(time);
  return readFileSync(`${own}.s`, 'utf8');
});

test('builds of one file at once each give back their own', () => inFolder(async folder => {
  const work = join(folder, 'game', 'screen');
  const given = await Promise.all(Array.from({ length: 40 }, (_, i) => build(work, `version ${i}`, i % 7)));
  assert.deepEqual(given, Array.from({ length: 40 }, (_, i) => `built from version ${i}`));
  assert.deepEqual(readdirSync(join(folder, 'game')).sort(), ['screen.i', 'screen.s']);
  assert.match(readFileSync(`${work}.s`, 'utf8'), /^built from version \d+$/);
}));

test('a build that fails leaves its files to read and no folder behind', () => inFolder(async folder => {
  const work = join(folder, 'screen');
  await assert.rejects(inOwnFolder(work, own => { writeFileSync(`${own}.i`, 'wrong'); throw new Error('no'); }), /no/);
  assert.deepEqual(readdirSync(folder), ['screen.i']);
  assert.equal(readFileSync(`${work}.i`, 'utf8'), 'wrong');
}));

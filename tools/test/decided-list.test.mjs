// The branch ways a game's unreachable.json lists, beside what the tools work out again (tools/lib/decided-list.mjs).
// Made-up lists stand in for a game's.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { checkWays, namedWays } from '../lib/decided-list.mjs';
import { decidedWhy } from '../untouched.mjs';
import { decidedMipsWhy } from '../ps2/decided.mjs';

// ways as the tools write them, one for each kind of reading
const STRAIGHT = ['08000100', 'taken', decidedWhy({ address: 0x08000100, way: 'taken', from: 0x080000F0, by: 0x080000FE })];
const THROUGH = ['08000200', 'not taken', decidedWhy({ address: 0x08000200, way: 'not taken', from: 0x080001F0, by: 0x080001FE, through: 0x080001EE })];
const ACROSS = ['08000300', 'taken', decidedWhy({ address: 0x08000300, way: 'taken', from: 0x08000280, by: null, across: true })];
const MIPS = ['00100100', 'taken', decidedMipsWhy({ address: 0x00100100, way: 'taken', from: 0x001000F0, inputs: ['a2'], rereads: true })];
const FOUND = [STRAIGHT, THROUGH, ACROSS, MIPS];
const OWN_WORDS = ['08000400', 'taken', 'The function is only come into at its start, and r0 is a byte there, so it is never above 255.'];
const NEVER_WRITTEN = ['08000500', 'taken', 'The branch at 08000500 goes by the byte at 03000010, which no store, BIOS call or DMA can set to anything but 0x0, so it\'s never taken in this game: never written.'];

test('ways the tools find the same are checked, and ones in other words are a person\'s', () => {
  const { checked, wrong, others } = checkWays([...FOUND, OWN_WORDS, NEVER_WRITTEN], FOUND);
  assert.deepEqual(checked, FOUND);
  assert.deepEqual(wrong, []);
  assert.deepEqual(others, [OWN_WORDS, NEVER_WRITTEN]);
});

test('a way in the tools\' words that they don\'t find, find the other way, or say otherwise, is wrong', () => {
  for (const way of FOUND) {
    assert.deepEqual(checkWays([way], FOUND.filter(each => each !== way)).wrong, [way], `${way[0]} not found`);
    const turned = [way[0], way[1] === 'taken' ? 'not taken' : 'taken', way[2]];
    assert.deepEqual(checkWays([turned], FOUND).wrong, [turned], `${way[0]} the other way`);
    const changed = [way[0], way[1], way[2].replace('never', 'hardly ever')];
    assert.deepEqual(checkWays([changed], FOUND).wrong, [changed], `${way[0]} in changed words`);
  }
});

test('only the ways at the addresses named are written, and one the code doesn\'t decide is refused', () => {
  assert.deepEqual(namedWays(FOUND, []), FOUND);
  assert.deepEqual(namedWays(FOUND, ['08000200', '00100100']), [THROUGH, MIPS]);
  assert.throws(() => namedWays(FOUND, ['08000200', '08000400']), /08000400/);
});

// What of a PlayStation 2 function's code the function check counts (tools/ps2/reached.mjs, #2824), on words written
// here, with nothing from any game in them: jumps and nops nothing leads to are left out, and all else counts.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { leadsOf, leapOf, reachedIn } from '../ps2/reached.mjs';

const AT = 0x00100000, NOP = 0, RETURN = 0x03E00008, ADD = 0x24420001;
const b = (from, to) => (0x10000000 | ((to - from - 1) & 0xFFFF)) >>> 0;
const beqz = (from, to) => (0x10400000 | ((to - from - 1) & 0xFFFF)) >>> 0;
const j = to => (0x08000000 | ((AT + to * 4) >>> 2)) >>> 0;

// the words left out of a function of `own` words at AT, by their place, with `after` further on in the program
function out(own, after = []) {
  const words = Uint32Array.from([...own, ...after]);
  const wordAt = address => words[(address - AT) / 4] ?? null;
  const counted = reachedIn(wordAt, { address: AT, size: own.length * 4 }, leadsOf([{ address: AT, words }]));
  return counted && own.map((_, n) => n).filter(n => !counted.has(n * 4));
}

// a function whose return is a jump to its end, with the jump the compiler leaves after it at 4 and 5
const LEFT = [beqz(0, 6), NOP, b(2, 6), ADD, b(4, 6), NOP, RETURN, NOP];

test('a jump nothing leads to, and the nop after it, are left out', () => {
  assert.deepEqual(out(LEFT), [4, 5]);
  assert.deepEqual(out([b(0, 3), NOP, NOP, RETURN, NOP]), [2]);
  assert.deepEqual(out([b(0, 4), NOP, j(4), NOP, RETURN, NOP]), [2, 3]);
});

test('code every way leads to is all counted, its delay slots too', () => {
  assert.deepEqual(out([beqz(0, 4), ADD, b(2, 5), ADD, ADD, RETURN, ADD]), []);
  // a call comes back to what's after it
  assert.deepEqual(out([0x0C000000 | (AT + 0x4000) >>> 2, NOP, RETURN, NOP]), []);
  assert.deepEqual(out([0x0040F809, NOP, RETURN, NOP]), []);
});

test('what nothing leads to still counts when it does anything', () => {
  assert.deepEqual(out([b(0, 4), NOP, ADD, NOP, RETURN, NOP]), []);
  assert.deepEqual(out([b(0, 4), NOP, b(2, 4), ADD, RETURN, NOP]), []);
  // another function, after this one's return
  assert.deepEqual(out([RETURN, NOP, ADD, RETURN, NOP]), []);
  // a jump out of the function
  assert.deepEqual(out([b(0, 4), NOP, b(2, 9), NOP, RETURN, NOP], [NOP, NOP, NOP, RETURN, NOP]), []);
});

test('what anything else in the program leads to counts', () => {
  assert.deepEqual(out(LEFT, [NOP]), [4, 5]);
  assert.deepEqual(out(LEFT, [b(8, 4), NOP]), [], 'a branch from another function');
  assert.deepEqual(out(LEFT, [j(4), NOP]), [], 'a jump from another function');
  assert.deepEqual(out(LEFT, [AT + 4 * 4]), [], 'its address kept in a table');
  assert.deepEqual(out(LEFT, [0x3C020010, NOP, 0x24420010]), [], 'its address made by the code');
});

test('a jump through a register with no place kept for it leaves nothing out', () => {
  const through = [beqz(0, 4), NOP, 0x00400008, NOP, b(4, 8), NOP, b(6, 8), NOP, RETURN, NOP];
  assert.equal(out(through), null);
  // but with a table of its cases, only what no case is
  assert.deepEqual(out(through, [AT + 4 * 4]), [6, 7]);
});

test('a branch that compares a register with itself goes one way', () => {
  assert.deepEqual(leapOf(b(0, 4), AT), { to: AT + 16, on: false, through: false });
  assert.deepEqual(leapOf(0x14000003, AT), { to: null, on: true, through: false });
  assert.deepEqual(leapOf(0x04010003, AT), { to: AT + 16, on: false, through: false });
  assert.deepEqual(leapOf(0x04110003, AT), { to: AT + 16, on: true, through: false });
  assert.equal(leapOf(ADD, AT), null);
});

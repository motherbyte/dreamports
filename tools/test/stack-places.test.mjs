// How a PlayStation 2 function keeps its stack, read from its code (../ps2/stack-places.mjs).

import assert from 'node:assert/strict';
import { test } from 'node:test';
import { encode } from '../ps2/ee.mjs';
import { leastAt, stackOf } from '../ps2/stack-places.mjs';

const AT = 0x00100000;
const of = (...code) => {
  const words = code.map((text, i) => encode(text, AT + i * 4));
  return stackOf(address => words[(address - AT) / 4] ?? null, { address: AT, size: code.length * 4 });
};
const END = ['jr $ra', 'addiu $sp, $sp, 96'], START = ['addiu $sp, $sp, -96', 'sq $s0, 64($sp)', 'sq $ra, 80($sp)'];

test('how much it takes, what it keeps for its caller, and the places it takes', () => {
  assert.equal(of('jr $ra', 'nop'), null, 'none');
  const stack = of(...START, 'addiu $a1, $sp, 16', 'ori $a2, $sp, 0x20', 'sw $a0, 20($sp)', 'move $a0, $sp', 'lwc1 $f1, 4($sp)', 'lq $s0, 64($sp)', 'lq $ra, 80($sp)', ...END);
  assert.deepEqual([stack.size, stack.kept, stack.taken], [96, 64, [0, 16, 32]]);
  assert.deepEqual([[...stack.wrote], [...stack.read]], [[20, 21, 22, 23], [4, 5, 6, 7]], 'the registers it keeps aren\'t among them');
  assert.deepEqual([...of(...START, 'move $s0, $a0', 'sw $s0, 0($sp)', ...END).wrote], [0, 1, 2, 3], 'one of those put there with another value is');
  assert.deepEqual([...of(...START, 'sdl $v0, 7($sp)', 'sdr $v0, 0($sp)', ...END).wrote].length, 8, 'a doubleword stored in two halves');
  assert.deepEqual(of('addiu $sp, $sp, -96', 'move $fp, $sp', 'addiu $a0, $fp, 32', 'sw $a1, 8($fp)', ...END).taken, [32], 'through the frame\'s own register');
  assert.deepEqual(of(...START, 'sw $sp, 48($sp)', ...END).taken, [0], 'sp itself kept somewhere');
  assert.equal(of('addiu $sp, $sp, -96', 'subu $sp, $sp, $a0', ...END), null, 'as much as it works out');
});

test('the least a place on it holds', () => {
  const store = (...places) => places.map(place => `sw $a0, ${place}($sp)`), load = place => `lw $v0, ${place}($sp)`;
  const least = (code, at, more) => leastAt(of(...START, ...code, ...END), at, more);
  assert.equal(least(['move $a1, $sp'], 0), 0, 'nothing says');
  assert.equal(least(['move $a1, $sp', ...store(0, 4, 8)], 0), 12, 'what it writes and never reads');
  assert.equal(least(['move $a1, $sp', 'addiu $a2, $sp, 4', ...store(0, 4)], 0), 4, 'up to the next place it takes');
  assert.equal(least(['move $a1, $sp', ...store(0, 4, 8, 12, 16, 20)], 0), 24, 'past its first quadword too');
  assert.equal(least(['move $a1, $sp', ...store(0, 4, 8, 16, 20)], 0), 12, 'but not after a gap, where another thing may start');
  assert.equal(least(['move $a1, $sp', ...store(0, 4, 8, 12, 16, 20), load(16)], 0), 16, 'nor where it reads there itself, which may be another thing');
  // a text whose room is given to another function, inside a longer thing: the compiler starts nothing long at 8
  const inside = ['move $a0, $sp', 'addiu $a1, $sp, 8'];
  assert.equal(least(inside, 0, { written: n => n < 40 }), 40, 'one that runs on past its quadword from inside another');
  assert.equal(least(inside, 0, { written: n => n < 12 }), 8, 'and one that doesn\'t may be a thing of its own');
  // what's read and nothing wrote was left there by the function called
  assert.equal(least(['move $a1, $sp', load(20)], 0, { unwritten: n => n >= 20 && n < 24 }), 24);
});

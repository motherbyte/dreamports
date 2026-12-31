// How much each call through a pointer is surely given (../ps2/pointer-calls.mjs), and the functions made up to answer
// one (../lib/wasm-called.mjs).

import assert from 'node:assert/strict';
import { test } from 'node:test';
import { encode } from '../ps2/ee.mjs';
import { pointerCalls } from '../ps2/pointer-calls.mjs';
import { F32, F64, I32, I64, madeUpFunction } from '../lib/wasm-called.mjs';

const AT = 0x00100000, BACK = ['jr $ra', 'nop'];
// the calls of some code, each by which instruction it is
const given = (...code) => {
  const words = code.map((text, i) => encode(text, AT + i * 4));
  const found = pointerCalls(address => words[(address - AT) / 4] ?? null, { address: AT, size: code.length * 4 });
  return Object.fromEntries([...found].map(([address, call]) => [(address - AT) / 4, call]));
};
const call = (integers, floats = 0, stack = false) => ({ integers, floats, stack });

test('an argument is surely given where a call is all that can use it', () => {
  assert.deepEqual(given('addiu $v0, $zero, 1', ...BACK), {});
  assert.deepEqual(given('jalr $v0', 'nop', ...BACK), { 0: call(0) });
  assert.deepEqual(given('addiu $a0, $zero, 1', 'jalr $v0', 'addiu $a2, $zero, 3', ...BACK), { 1: call(3) }, 'up to the last, one in the delay slot too');
  assert.deepEqual(given('mov.s $f12, $f1', 'jalr $v0', 'mov.s $f13, $f2', ...BACK), { 1: call(0, 2) });
  // passed on as it came, or used by something else first, it may only be left there
  assert.deepEqual(given('lw $v0, 0($a0)', 'jalr $v0', 'nop', ...BACK), { 1: call(0) });
  assert.deepEqual(given('addiu $a1, $zero, 1', 'addu $v1, $a1, $a1', 'jalr $v0', 'nop', ...BACK), { 2: call(0) });
});

test('what another way may use, or another call, isn\'t said to be given', () => {
  // the branch goes to where a1 is added up, past the call
  assert.deepEqual(given('addiu $a1, $zero, 1', 'beqz $v1, 0x100018', 'nop', 'jalr $v0', 'nop', 'nop', 'addu $v0, $a1, $a1', ...BACK), { 3: call(0) });
  // and where the other way uses nothing, it's the call's
  assert.deepEqual(given('addiu $a1, $zero, 1', 'beqz $v1, 0x100018', 'nop', 'jalr $v0', 'nop', 'nop', 'nop', ...BACK), { 3: call(2) });
  // a call leaves nothing in them for the next
  assert.deepEqual(given('jalr $v0', 'addiu $a0, $zero, 1', 'jalr $v1', 'nop', ...BACK), { 0: call(1), 2: call(0) });
  assert.deepEqual(given('jal 0x200000', 'addiu $a0, $zero, 1', 'jalr $v1', 'nop', ...BACK), { 2: call(0) });
});

test('a place on the function\'s own stack is told on any way that brings one', () => {
  assert.deepEqual(given('jalr $v0', 'addiu $a1, $sp, 16', ...BACK), { 0: call(2, 0, true) });
  assert.deepEqual(given('addiu $s0, $sp, 16', 'jalr $v0', 'nop', 'jalr $v1', 'daddu $a0, $s0, $zero', ...BACK), { 1: call(0), 3: call(1, 0, true) }, 'kept across a call');
  assert.deepEqual(given('addiu $a0, $sp, 16', 'jal 0x200000', 'nop', 'jalr $v0', 'nop', ...BACK), { 3: call(0) }, 'and gone after one');
  assert.deepEqual(given('jalr $v0', 'lw $a0, 16($sp)', ...BACK), { 0: call(1) }, 'what the stack holds is no place on it');
});

test('a made-up function hands its arguments on bit for bit, and what it\'s given back', () => {
  const asked = [];
  const made = (params, results, answer) => madeUpFunction({ params, results }, (...args) => { asked.push(args); return answer; });
  assert.equal(made([I32, I64], [I32], 0x1FFFFFFFFn)(-1, 0x123456789ABCDEFn), -1, 'the low 32 bits');
  assert.deepEqual(asked.pop(), [-1, 0x123456789ABCDEFn]);
  assert.equal(made([], [I64], -5n)(), -5n);
  assert.equal(made([F32, F64], [F32], 0x3FC00000n)(1.5, 2), 1.5);
  assert.deepEqual(asked.pop(), [0x3FC00000, 0x4000000000000000n], 'a float as its bits');
  assert.equal(made([], [F64], 0x4000000000000000n)(), 2);
  assert.equal(made([I32], [], 7n)(1), undefined);
  assert.throws(() => made([0x70], [], 0n), /can't answer/);
});

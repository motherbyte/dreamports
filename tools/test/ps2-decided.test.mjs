// The branch ways a PlayStation 2 function's code rules out (tools/ps2/decided-across.mjs, tools/ps2/decided.mjs), on
// functions written here: what a way through one knows of its registers, what it has to forget, and what only something
// taken as given decides. Functions made by chance are ps2-decided-chance.test.mjs's.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { encode } from '../ps2/ee.mjs';
import { decidedAcross } from '../ps2/decided-across.mjs';
import { decidedMipsBranches, decidedMipsWhy } from '../ps2/decided.mjs';

const AT = 0x00100000;
// a function's words from its lines, each an instruction, or a name and a colon for a place a branch goes to by name
function build(text) {
  const lines = text.trim().split('\n').map(line => line.trim()), names = new Map(), code = [];
  for (const line of lines) if (line.endsWith(':')) names.set(line.slice(0, -1), AT + code.length * 4); else code.push(line);
  return { names, words: Uint32Array.from(code.map((line, n) => encode(line.replace(/@(\w+)/, (_, name) => `0x${names.get(name).toString(16)}`), AT + n * 4))) };
}
// the ways ruled out, each branch by its place in the function
const ways = (text, given = {}, entries = []) => {
  const { names, words } = build(text);
  return decidedAcross({ address: AT, words, entries: entries.map(name => names.get(name)) }, given).map(d => `${(d.address - AT) / 4} ${d.way}`);
};
const END = 'end:\njr $ra\nnop';

test('a number the code sets, and a test the way has already been through, decide a branch', () => {
  assert.deepEqual(ways(`li $t0, 5\nbeqz $t0, @end\nnop\n${END}`), ['1 taken']);
  assert.deepEqual(ways(`beqz $a0, @end\nnop\nbeqz $a0, @end\nnop\n${END}`), ['2 taken'], 'not nothing the first time, nor the second');
  assert.deepEqual(ways(`beqz $a0, @end\nnop\nlw $a0, 0($a1)\nbeqz $a0, @end\nnop\n${END}`), [], 'read again in between: either way');
  assert.deepEqual(ways(`bltz $a0, @end\nnop\nbeqz $a0, @end\nnop\nblez $a0, @end\nnop\n${END}`), ['4 taken'], 'not below 0 and not 0 is above it');
});

test('the same sum worked out twice is one value, and only while what it is made of holds', () => {
  const twice = between => `subu $v0, $a0, $a1\nsltu $v1, $v0, $a2\nbnez $v1, @end\nnop\n${between}\nsubu $t0, $a0, $a1\nsltu $t1, $t0, $a2\nbnez $t1, @end\nnop\n${END}`;
  assert.deepEqual(ways(twice('nop')), ['7 taken']);
  assert.deepEqual(ways(twice('addiu $a1, $a1, 1')), []);
});

test('a branch both ways of an if lead to is decided only when both decide it', () => {
  const after = other => `beqz $a0, @other\nli $v0, 1\nb @join\nnop\nother:\nli $v0, ${other}\njoin:\nbeqz $v0, @end\nnop\n${END}`;
  assert.deepEqual(ways(after(2)), ['5 taken']);
  assert.deepEqual(ways(after(0)), []);
});

test('registers are the 64 bits a branch compares', () => {
  // the most a 32-bit number can be and one more: below nothing as a 32-bit sum, above it as a 64-bit one
  assert.deepEqual(ways(`lui $t0, 0x7fff\nori $t0, $t0, 0xffff\naddiu $t1, $t0, 1\nbltz $t1, @end\nnop\n${END}`), ['3 not taken']);
  assert.deepEqual(ways(`lui $t0, 0x7fff\nori $t0, $t0, 0xffff\ndaddiu $t1, $t0, 1\nbltz $t1, @end\nnop\n${END}`), ['3 taken']);
  assert.deepEqual(ways(`li $t0, 1\nsltiu $t1, $t0, -1\nbeqz $t1, @end\nnop\n${END}`), ['2 taken'], 'a number below nothing is the most there is to an unsigned test');
  assert.deepEqual(ways(`bgez $a0, @end\nnop\nsltiu $v0, $a0, 5\nbnez $v0, @end\nnop\n${END}`), ['3 taken'], 'nor is one the way has found below nothing under 5 there');
});

test('a count one less than one above nothing is not below it, given that it came in as a 32-bit number', () => {
  const code = `blez $a2, @end\nnop\naddiu $t1, $a2, -1\nbltz $t1, @end\nnop\n${END}`;
  assert.deepEqual(ways(code), [], 'the lowest 32 bits of more than that can be anything');
  assert.deepEqual(ways(code, { inputs: true }), ['3 taken']);
  assert.deepEqual(ways(code, { inputs: new Set([6]) }), ['3 taken'], '$a2 is the one that has to');
  assert.deepEqual(ways(code, { inputs: new Set([4]) }), []);
  assert.deepEqual(ways(code.replaceAll('$a2', '$s2'), { inputs: true }), [], 'a register no argument comes in');
  assert.deepEqual(ways(`b @in\nnop\nin:\n${code}`, { inputs: true }, ['in']), [], 'nor where something else can arrive');
});

test('a place read twice is the same only when that is given, and nothing can have changed it', () => {
  const code = (between, from = '4($a0)') => `lw $v0, ${from}\nbeqz $v0, @end\nnop\n${between}\nlw $v1, ${from}\nbeqz $v1, @end\nnop\n${END}`;
  assert.deepEqual(ways(code('nop')), []);
  assert.deepEqual(ways(code('nop'), { rereads: true }), ['5 taken']);
  for (const between of ['sw $a1, 0($a2)', 'syscall', 'sync', 'addiu $a0, $a0, 4']) assert.deepEqual(ways(code(between), { rereads: true }), [], between);
  assert.deepEqual(ways(code('nop', '-32000($gp)'), { rereads: true }), [], 'a value of the game\'s own can be set by something else');
  assert.deepEqual(ways(`lui $a0, 0x1000\n${code('nop')}`, { rereads: true }), [], 'as a register of the console\'s can');
  assert.deepEqual(ways(`wait:\nlw $v0, 0($a0)\nbeqz $v0, @wait\nnop\n${END}`, { rereads: true }), [], 'a function that waits for a place to change');
});

test('a loop forgets what anything in it writes, and keeps the rest', () => {
  const loop = tested => `li $t0, 0\nli $t1, 8\nagain:\nbeqz ${tested}, @end\nnop\naddiu $t0, $t0, 1\nslt $v0, $t0, $a0\nbnez $v0, @again\nnop\n${END}`;
  assert.deepEqual(ways(loop('$t1')), ['2 taken']);
  assert.deepEqual(ways(loop('$t0')), []);
  // come into past its start, where nothing is known
  assert.deepEqual(ways(loop('$t1').replace('beqz $t1', 'middle:\nbeqz $t1'), {}, ['middle']), []);
});

test('a call keeps the registers it has to and loses the others', () => {
  const code = register => `beqz ${register}, @end\nnop\njal 0x200000\nnop\nbeqz ${register}, @end\nnop\n${END}`;
  assert.deepEqual(ways(code('$s0')), ['4 taken']);
  assert.deepEqual(ways(code('$a0')), []);
});

test('the delay slot of a likely branch runs only when it goes, and any other\'s both ways', () => {
  assert.deepEqual(ways(`li $v0, 1\nbeqz $a0, @on\nli $v0, 0\non:\nbeqz $v0, @end\nnop\n${END}`), ['3 not taken']);
  assert.deepEqual(ways(`li $v0, 1\nbeqzl $a0, @on\nli $v0, 0\non:\nbeqz $v0, @end\nnop\n${END}`), []);
});

test('a program\'s functions are read with every way into them, and each way says what it takes as given', () => {
  const { words } = build(`beqz $a0, @end\nnop\nbeqz $a0, @end\nnop\nblez $a2, @end\nnop\naddiu $t1, $a2, -1\nbltz $t1, @end\nnop\n${END}`);
  const bytes = new Uint8Array(words.buffer), read = (address, count) => bytes.subarray(address - AT, address - AT + count);
  const functions = [{ address: AT, size: bytes.length }], found = (more = [], options) => decidedMipsBranches(functions, read, [{ address: AT, words }, { address: 0x00200000, words: Uint32Array.from(more) }], options);
  const second = { address: AT + 8, way: 'taken', from: AT, inputs: [], rereads: false }, last = { address: AT + 28, way: 'taken', from: AT, inputs: ['a2'], rereads: false };
  assert.deepEqual(found(), [second, last]);
  assert.deepEqual(found([AT + 8]), [], 'a word that holds the address of the second test is a way in, with nothing known of any register');
  assert.deepEqual(found([], { addresses: [0x00300000] }), [], 'only the functions asked for');
  assert.match(decidedMipsWhy(second), /^The branch at 00100008 compares what, .* so it's never taken\.$/);
  assert.match(decidedMipsWhy(last), /never taken\. That takes as given that \$a2 comes in as a 32-bit number, as the function's own instructions read it\.$/);
  assert.match(decidedMipsWhy({ ...second, rereads: true }), /That takes as given that a place the function reads twice, .* holds the same both times\.$/);
});

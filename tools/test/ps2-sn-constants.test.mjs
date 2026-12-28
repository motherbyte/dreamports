// How a long constant is written for a game made with SN Systems' GCC (tools/ps2/sn.mjs, #2826): each shape its own
// assembler gave, worked out from The Sims, and that every one of them makes the constant it's for.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { asSn, longConstant } from '../ps2/sn.mjs';

const said = value => longConstant(value)?.map(({ op, by }) => (op === 'dsll' ? `<<${by}` : op)).join(' ') ?? null;
const made = steps => steps.reduce((register, { op, by }) => {
  const n = BigInt(by);
  return BigInt.asIntN(64, op === 'li' ? n : op === 'lui' ? BigInt.asIntN(32, n << 16n) : op === 'ori' ? register | n : register << n);
}, 0n);

test('a constant with its top 16 bits all ones starts with a LUI', () => {
  assert.deepEqual(longConstant(0xFFFFFFFC000FFFFFn), [{ op: 'lui', by: 0x8001 }, { op: 'ori', by: 0xFFFF }, { op: 'dsll', by: 3 }, { op: 'ori', by: 7 }]);
  assert.equal(said(0xFFFFFFFEFFFFFFFFn), 'lui ori <<2 ori');
  assert.equal(said(0xFFFFC000FFFFFFFFn), 'lui ori <<15 ori');
  assert.equal(said(0xFFFFBFFFFFFFFFFFn), 'lui ori <<16 ori');
  assert.equal(said(0xFFFF0000FFFFFFFFn), 'lui <<1 ori <<16 ori');
  assert.equal(said(0xFFFFFFFF0000FFFFn), 'lui <<1 ori');
});

test('any other starts with its highest 16 bits from the first one set', () => {
  assert.equal(said(0xFFC000FFFFFFFFFFn), 'li <<24 ori <<16 ori <<8 ori');
  assert.equal(said(0xE0FFFFFFFFFFFFFFn), 'li <<16 ori <<16 ori <<16 ori');
  assert.equal(said(0x1000000000008002n), 'li <<45 ori');
  assert.equal(said(0x3FB99999A0000000n), 'li <<17 ori <<29');
  assert.equal(said(0x3F80000080808080n), 'li <<30 ori <<16 ori');
});

test('what 32 bits say, and a run of ones by itself, are left to the GNU assembler', () => {
  for (const value of [0n, 0x3FFFn, 0xFFFFFFFFn, -1n, -16384n, -0x80000000n, 0x0FFFFFFFFFFFFFFFn, 0x0800000000000000n, 0xFFFFFFFF00000000n]) assert.equal(longConstant(value), null, String(value));
});

test('the steps make the constant, whatever it is', () => {
  let state = 0x9E3779B97F4A7C15n;
  const next = () => (state = BigInt.asUintN(64, state * 6364136223846793005n + 1442695040888963407n)) ^ state >> 29n;
  for (let n = 0; n < 20000; n++) {
    const value = [next(), ~(next() & (1n << next() % 64n) - 1n), next() << next() % 64n, 1n << next() % 64n | next() % 65536n][n % 4], steps = longConstant(value);
    if (steps) assert.equal(made(steps), BigInt.asIntN(64, value), value.toString(16));
    for (const { op, by } of steps ?? []) assert.ok(op === 'dsll' ? by > 0 && by < 64 : by > 0 && by <= 0xFFFF, `${value.toString(16)}: ${op} ${by}`);
  }
});

test('only the constants that change are written again in the assembly', () => {
  assert.equal(asSn('\tdli\t$8,0xfffffffc000fffff\t\t# 1048575\n\tand\t$7,$7,$8\n'), '\tlui\t$8,32769\n\tori\t$8,$8,65535\n\tdsll\t$8,$8,3\n\tori\t$8,$8,7\n\tand\t$7,$7,$8\n');
  for (const line of ['\tdli\t$7,0x3fff\t\t# 16383\n', '\tdli\t$8,0xffffffffffffc000\t\t# -16384\n', '\tli\t$2,0x1\n', '\tdli\t$8,sym\n']) assert.equal(asSn(line), line);
});

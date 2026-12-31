// Which proofs by the same bytes no longer come out of the build (../rebuilt-proofs.mjs), on made-up functions.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { markOf } from '../lib/proofs.mjs';
import { notTheSame } from '../rebuilt-proofs.mjs';

const bytes = (...all) => Buffer.from(all);
const SIZES = new Map([[0x08000200, 4], [0x08000204, 4], [0x08000208, 4]]);
const sizeOf = address => SIZES.get(address) ?? null;
const line = (original, kind = 'bytes') => ({ kind, twin: 'any', original: markOf(original) });
const twin = (address, made, more = {}) => ({ name: `f${address & 0xF}`, address, made, missing: [], ...more });

test('a function built again is the same by the mark kept of the original\'s, with the zeros after it', () => {
  const kept = new Map([['08000200', line(bytes(1, 2, 3, 4))], ['08000204', line(bytes(5, 6, 0, 0))]]);
  assert.deepEqual(notTheSame(kept, [twin(0x08000200, bytes(1, 2, 3, 4)), twin(0x08000204, bytes(5, 6))], sizeOf), []);
});

test('one that comes out as other bytes, has a name with no address or is built by no file is named', () => {
  const kept = new Map([['08000200', line(bytes(1, 2, 3, 4))], ['08000204', line(bytes(5, 6, 7, 8))], ['08000208', line(bytes(9, 9, 9, 9))]]);
  const built = [twin(0x08000200, bytes(1, 2, 3, 5)), twin(0x08000204, bytes(5, 6, 7, 8), { missing: ['gBall'] })];
  assert.deepEqual(notTheSame(kept, built, sizeOf), [
    { key: '08000200', name: 'f0', why: 'comes out as other bytes' },
    { key: '08000204', name: 'f4', why: 'has no address for gBall' },
    { key: '08000208', name: null, why: 'was built by no file' },
  ]);
});

test('a twin of a run is each function of it, and a proof by the same memory isn\'t looked at', () => {
  const kept = new Map([['08000200', line(bytes(1, 2, 3, 4))], ['08000204', line(bytes(5, 6, 7, 8))], ['08000208', line(bytes(0, 0, 0, 1), 'memory')]]);
  const run = [{ address: 0x08000200, size: 4 }, { address: 0x08000204, size: 4 }];
  assert.deepEqual(notTheSame(kept, [twin(0x08000200, bytes(1, 2, 3, 4, 5, 6, 7, 8), { run }), twin(0x08000208, bytes(7))], sizeOf), []);
  assert.deepEqual(notTheSame(kept, [twin(0x08000200, bytes(1, 2, 3, 4, 5, 6, 7, 9), { run })], sizeOf).map(({ key }) => key), ['08000204']);
});

test('a function the game unpacks into its work memory is found by the key its proof is kept by', () => {
  const key = '02000100/01020304', sizes = () => 4, keyOf = address => (address === 0x02000100 ? key : 'none');
  const kept = new Map([[key, line(bytes(1, 2, 3, 4))]]);
  assert.deepEqual(notTheSame(kept, [twin(0x02000100, bytes(1, 2, 3, 4))], sizes, keyOf), []);
  assert.deepEqual(notTheSame(kept, [twin(0x02000100, bytes(1, 2, 3, 5))], sizes, keyOf).map(({ key: at, why }) => [at, why]), [[key, 'comes out as other bytes']]);
});

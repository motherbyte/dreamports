// The hash of a game's work memory that prove's page works out (lib/memory-hash.mjs) has to be the one the program that
// plays the original does, byte for byte, whatever changed since the frame before.

import assert from 'node:assert/strict';
import { test } from 'node:test';
import { makeMemoryHash } from '../lib/memory-hash.mjs';

const plain = (parts, hash = 0x811C9DC5) => {
  for (const bytes of parts) for (const byte of bytes) hash = Math.imul(hash ^ byte, 0x01000193);
  return hash >>> 0;
};
// the same numbers on every run
const numbers = seed => () => { seed = Math.imul(seed ^ seed >>> 15, 0x2C1B3C6D) + 0x9E3779B9 | 0; return (seed ^ seed >>> 13) >>> 0; };
const hashOf = (hash, parts) => parts.reduce((held, bytes, which) => hash(which, bytes, held), 0x811C9DC5) >>> 0;

test('it is FNV-1a over every byte, frame after frame, whatever changes in between', () => {
  const next = numbers(2666), hash = makeMemoryHash();
  // two stretches as Sonic Advance has them, one of them with a last piece shorter than a block
  const memory = new Uint8Array(0x48000), parts = [memory.subarray(0, 0x40000), memory.subarray(0x40000, 0x40000 + 32256 + 7)];
  for (let i = 0; i < memory.length; i++) memory[i] = i % 5 ? 0 : next();
  for (let frame = 0; frame < 400; frame++) {
    // nothing, one byte, a few far apart, a whole stretch, or bytes put back as they were
    const kind = frame % 5;
    if (kind === 1) memory[next() % memory.length] ^= 1 + next() % 255;
    if (kind === 2) for (let i = 0; i < 9; i++) memory[next() % memory.length] = next();
    if (kind === 3 && frame % 15 === 3) for (let i = 0, at = next() % 0x30000; i < 9000; i++) memory[at + i] = next();
    if (kind === 4) { const at = next() % memory.length, was = memory[at]; memory[at] = was ^ 0x80; hashOf(hash, parts); memory[at] = was; }
    assert.equal(hashOf(hash, parts), plain(parts), `frame ${frame}`);
  }
});

test('the first byte and the last of a block count, with every lowest byte a hash can come in with', () => {
  const hash = makeMemoryHash(), bytes = new Uint8Array(4096);
  for (let round = 0; round < 3; round++) {
    for (let low = 0; low < 256; low++) assert.equal(hash(0, bytes, 0x12345600 | low) >>> 0, plain([bytes], 0x12345600 | low));
    bytes[[0, 1023, 1024][round]] ^= 0xFF;
  }
});

test('a stretch that is moved, grows, or starts between two words is hashed all the same', () => {
  const next = numbers(9), hash = makeMemoryHash(), memory = Uint8Array.from({ length: 9001 }, () => next());
  for (const [from, to] of [[0, 4096], [4, 4100], [0, 9001], [1, 5000], [2, 9001], [0, 100], [0, 0]]) {
    for (let again = 0; again < 2; again++) assert.equal(hash(0, memory.subarray(from, to), 0x811C9DC5) >>> 0, plain([memory.subarray(from, to)]), `${from} to ${to}`);
  }
});

test('the page can be given it as text', () => {
  const bytes = Uint8Array.from({ length: 3000 }, (_, i) => i * 7);
  assert.equal(new Function(`return (${makeMemoryHash})()`)()(0, bytes, 0x811C9DC5) >>> 0, plain([bytes]));
});

// The sound of a page with several consoles on one link, in the kit's proof mode (kit/gba/proof.js): each console's own,
// by its slot, which prove compares one by one (prove-linked.mjs).

import { test } from 'node:test';
import assert from 'node:assert/strict';

globalThis.location = { search: '?proof' };
const { proof } = await import('../../kit/gba/proof.js');

const canvas = { width: 1, height: 1, getContext: () => ({ getImageData: () => ({ data: [] }) }) };
const plays = loud => (left, right) => { left.fill(loud / 512); right.fill(-loud / 512); };
// the page's clock takes each frame it's asked for, as clock.js does
const frame = async () => {
  const done = dreamportsProof.step({});
  assert.equal(proof.take(), 1);
  await done;
};

test('a console alone is heard as before', async () => {
  proof.watch(canvas, {});
  await frame();
  assert.equal(dreamportsProof.heard, null);
  proof.listen(plays(5), 65536);
  await frame();
  assert.deepEqual([...dreamportsProof.heard.subarray(0, 2)], [5, -5]);
  assert.deepEqual(dreamportsProof.sounds, [dreamportsProof.heard]);
});

test('each console on one link is heard on its own, and one the page makes no sound for is null', async () => {
  proof.watch(canvas, {}, 1);
  proof.watch(canvas, {}, 2);
  proof.listen(plays(9), 65536, undefined, 2);
  await frame();
  const [first, second, third] = dreamportsProof.sounds;
  assert.equal(first, dreamportsProof.heard);
  assert.equal(first[0], 5);
  assert.equal(second, null);
  assert.equal(third[0], 9);
  // a frame of the console's, at its mix rate
  assert.ok([1097, 1098].includes(third.length / 2));
});

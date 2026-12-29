// What the PlayStation 2's function check gives a function (tools/ps2/twin.mjs, tools/lib/call-variations.mjs, #2841),
// on made-up functions written here, with nothing from any game in them: it takes the paths that need two things at
// once, tries the numbers a function's own code has, and makes the same calls again from the same seed.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { variations } from '../lib/call-variations.mjs';
import { checkFunction, chooser, numbersIn } from '../ps2/twin.mjs';
import { CAME_BACK } from '../ps2/original.mjs';

const AT = 0x00100000, INT = { bits: 32, signed: true }, POINTER = { bits: 32, signed: false, pointer: true };
const float = bits => new Float32Array(Uint32Array.of(bits).buffer)[0];

// a function of the original written here: `run(args, load, way)` reads memory by `load(address)`, which starts all 0,
// and calls `way(n)` for each of its `ways` as it takes it. Its twin always leaves the same.
async function waysOf({ params, ways, numbers = [], run }, seed, calls = 2000) {
  const made = [], f = { name: 'f', call: 'f', address: AT, size: ways * 4, params, returns: null, numbers, code: { from: AT, to: AT + ways * 4 } };
  const original = {
    image: async () => {},
    async call({ registers, changes }) {
      const memory = new Map(changes.map(([address, , value]) => [address, value])), reads = new Map(), ran = new Uint8Array(ways);
      const load = address => { reads.set(address, { address, bytes: 4, value: memory.get(address) ?? 0 }); return memory.get(address) ?? 0; };
      const args = params.map((_, k) => registers[(4 + k) * 4] >>> 0);
      made.push(JSON.stringify([args, changes]));
      run(args, load, n => { ran[n] = 1; });
      return { end: CAME_BACK, registers: [...registers], ran, reads: [...reads.values()], chunks: [], hardware: 0 };
    },
  };
  const runner = { set: async () => {}, call: async () => ({ gave: 0 }) };
  const checked = await checkFunction({ f, original, runner, gp: 0, options: { calls, limit: 1000 }, choose: chooser(seed), image: new Uint8Array(0) });
  assert.equal(checked.result, null);
  assert.equal(checked.compared, calls);
  return { taken: checked.ran.size, made };
}

const SEEDS = [1, 2, 3, 4, 5, 6, 7, 8];
const everySeed = async (f, calls) => { for (const seed of SEEDS) assert.equal((await waysOf(f, seed, calls)).taken, f.ways, `seed ${seed}`); };

test('one exact number and nothing in the other argument, together', () => everySeed({
  params: [INT, INT], ways: 4, numbers: [0xFFFF],
  run([step, which], load, way) { way(0); if (which === 0xFFFF) { way(1); way(step === 0 ? 2 : 3); } },
}));

test('a number of its own that is none of the usual ones', () => everySeed({
  params: [INT], ways: 2, numbers: [0x1234],
  run([kind], load, way) { way(0); if (kind === 0x1234) way(1); },
}));

test('two values read through a pointer no call had before, in order both ways', () => everySeed({
  params: [POINTER], ways: 6,
  run([object], load, way) {
    way(0);
    if (!object) return way(1);
    const [a, b, c, d] = [80, 88, 84, 92].map(at => float(load(object + at)));
    way(a < b ? 2 : 3);
    way(c < d ? 4 : 5);
  },
}));

test('one thing after another, each only once the one before it holds', () => everySeed({
  params: [POINTER, POINTER], ways: 6, numbers: [2, 4],
  run([a, b], load, way) {
    way(0);
    if (!a || !b) return way(1);
    if (load(a) !== 4) return way(2);
    if (load(b) !== 4) return way(3);
    way(load(a + 4) !== load(b + 4) ? 4 : 5);
  },
}, 5000));

test('a function that takes nothing and reads nothing, or only reads', async () => {
  await everySeed({ params: [], ways: 1, run(args, load, way) { way(0); } });
  await everySeed({ params: [], ways: 2, run(args, load, way) { way(load(0x01000000) === 1 ? 1 : 0); } });
});

test('the same seed makes the same calls, and another seed others', async () => {
  const f = { params: [POINTER, INT], ways: 2, numbers: [7], run([object, n], load, way) { way(load(object) === n ? 1 : 0); } };
  const [first, again, other] = [await waysOf(f, 3, 300), await waysOf(f, 3, 300), await waysOf(f, 4, 300)];
  assert.deepEqual(again.made, first.made);
  assert.notDeepEqual(other.made, first.made);
});

test('about half of the calls are still made up from nothing', () => {
  const choose = chooser(1), before = variations(choose.below);
  before.keep({ args: [1], changes: [], reads: [] }, 'way');
  const fresh = Array.from({ length: 2000 }, () => before.next()).filter(call => call === null).length;
  assert.ok(fresh > 900 && fresh < 1100, `${fresh} of 2,000`);
  before.clear();
  assert.equal(before.next(), null);
});

test('a call gone on from keeps what it was given but for what changes, and is itself left as it was', () => {
  const choose = chooser(2), before = variations(choose.below);
  const call = { args: [5, 6], changes: [[0x1000, 4, 9]], reads: [[0x1000, 4, 9], [0x1004, 4, 0]] }, was = JSON.stringify(call);
  for (let n = 0; n < 200; n++) {
    const { args, changes } = before.vary(call, { argument: () => 77, value: () => 88 });
    assert.ok(args.filter((value, k) => value !== call.args[k]).length <= 1);
    assert.ok(args.includes(77) || changes.some(([, , value]) => value === 88));
    assert.equal(new Set(changes.map(([address]) => address)).size, changes.length);
  }
  assert.equal(JSON.stringify(call), was);
});

test('the numbers of a function are those its code compares and works with, not its places', () => {
  const i = (op, rs, rt, low) => ((op << 26) | (rs << 21) | (rt << 16) | (low & 0xFFFF)) >>> 0;
  const words = [
    i(0x0D, 0, 2, 0xFFFF), // ori v0, zero, 0xFFFF
    i(0x09, 4, 3, -5), // addiu v1, a0, -5
    i(0x0B, 3, 3, 2), // sltiu v1, v1, 2
    i(0x0F, 0, 5, 0x3F80), // lui a1, 0x3F80, a float's 1
    i(0x0F, 0, 6, 0x0012), i(0x0D, 6, 6, 0x3456), // an address of the console's, in two halves
    i(0x23, 4, 7, 0x40), // lw a3, 0x40(a0)
    i(0x09, 29, 29, -32), // addiu sp, sp, -32
  ];
  const numbers = numbersIn(address => words[(address - AT) / 4] ?? null, { address: AT, size: words.length * 4 });
  assert.deepEqual([...numbers].sort((a, b) => a - b), [2, 5, 0xFFFF, 0x3F800000, 0xFFFFFFFB]);
});

// What the function checks of the PlayStation Portable, the Nintendo DS, the Nintendo 64 and the GameCube give a
// function (tools/lib/call-variations.mjs, #2994), on made-up functions written here, with nothing from any game in
// them: each takes the paths that need two things at once, a value read through a pointer no other call had, a number
// of the function's own code, a float and a double, and makes the same calls again from the same seed. The
// PlayStation's is in ps1-call-values.test.mjs and the PlayStation 2's in ps2-call-values.test.mjs.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { likelyArgument, withinWord } from '../lib/call-variations.mjs';
import * as psp from '../psp/twin.mjs';
import * as nds from '../nds/twin.mjs';
import * as n64 from '../n64/twin.mjs';
import * as gamecube from '../gamecube/twin.mjs';
import { CAME_BACK as PSP_BACK, RAM as PSP_RAM } from '../psp/original.mjs';
import { CAME_BACK as NDS_BACK } from '../nds/original.mjs';
import { CAME_BACK as N64_BACK } from '../n64/original.mjs';
import { CAME_BACK as GAMECUBE_BACK } from '../gamecube/original.mjs';

const INT = { bits: 32, signed: true }, POINTER = { bits: 32, signed: false, pointer: true }, FLOAT = { bits: 32, float: true }, DOUBLE = { bits: 64, float: true };
const RARE = 0x1234, OTHER = 0x5678;
const low = value => Number(BigInt.asUintN(32, BigInt(value)));

// each console's check as this test calls it: where its function is, how it makes up values, what else it's told, the
// arguments out of the registers it hands the original, and what the original answers but for what it read and ran
const PSP_MEMORY = 0x02000000;
const CONSOLES = {
  'the PlayStation Portable': {
    at: 0x08804000, step: 4, check: psp.checkFunction, choose: seed => psp.chooser(seed, PSP_RAM + PSP_MEMORY),
    more: () => ({ program: { imports: [], gp: 0 }, regions: [{ address: PSP_RAM, bytes: PSP_MEMORY, at: 0, span: PSP_MEMORY }], chooseVectors: psp.chooser(9, PSP_RAM + PSP_MEMORY) }),
    given: ({ registers, floats }, params) => { let whole = 4, float = 12; return params.map(type => (type.float ? floats[float++] : registers[whole++])); },
    answer: ({ registers, floats, vectors, vectorControl }) => ({ end: PSP_BACK, registers, floats, vectors, vectorControl }),
  },
  'the Nintendo DS': {
    at: 0x02004000, step: 2, check: nds.checkFunction, choose: seed => nds.chooser(seed), more: () => ({}),
    given: ({ registers }, params) => params.map((_, k) => registers[k]),
    answer: ({ registers }) => ({ end: NDS_BACK, registers }),
  },
  'the Nintendo 64': {
    at: 0x80100000, step: 4, check: n64.checkFunction, choose: seed => n64.chooser(seed), more: () => ({ gp: null }), doubles: true, physical: true,
    given: ({ registers, floats }, params) => n64.placesOf(params).map(({ word, fpr }, k) => (fpr === null ? low(registers[4 + word]) : params[k].bits === 64 ? floats[fpr] : low(floats[fpr]))),
    answer: ({ registers, floats }) => ({ end: N64_BACK, registers, floats }),
  },
  'the GameCube': {
    at: 0x80100000, step: 4, check: gamecube.checkFunction, choose: seed => gamecube.chooser(seed), more: () => ({ anchors: { r2: null, r13: null } }), doubles: true, wide: true,
    given: ({ state }, params) => gamecube.placesOf(params).map(({ gpr, fpr }) => (fpr === null ? state[gpr] >>> 0 : (BigInt(state[32 + fpr * 2] >>> 0) << 32n) | BigInt(state[33 + fpr * 2] >>> 0))),
    answer: ({ state }) => ({ end: GAMECUBE_BACK, state: state.map(word => word >>> 0) }),
  },
};

// a function of the original written here: `run(args, load, way)` reads a word of memory by `load(address)`, which
// starts as `starts` has it or 0, and calls `way(n)` for each of its `ways` as it takes it. Its twin leaves the same.
async function waysOf(on, { params, ways, numbers = [], starts = {}, run }, seed, calls = 2000) {
  const size = ways * on.step, made = [], f = { name: 'f', call: 'f', address: on.at, size, params, returns: null, numbers, code: { from: on.at, to: on.at + size } };
  const original = {
    async call(asked) {
      const memory = new Map(asked.changes.map(([address, , value]) => [address, value])), reads = new Map(), ran = new Uint8Array(ways);
      const word = address => memory.get(address >>> 0) ?? starts[address >>> 0] ?? 0;
      const load = address => { reads.set(address, { address, bytes: 4, value: word(address) }); return word(address); };
      // a double in memory, which the GameCube reads whole and the Nintendo 64 a word at a time
      load.double = address => {
        if (on.wide) reads.set(address, { address, bytes: 8, value: word(address + 4), high: word(address) });
        else [address, address + 4].forEach(load);
        return (BigInt(word(address)) << 32n) | BigInt(word(address + 4));
      };
      const args = on.given(asked, params);
      made.push(JSON.stringify([args.map(String), asked.changes]));
      run(args.map((value, k) => (params[k].float ? value : value >>> 0)), load, n => { ran[n] = 1; });
      // the Nintendo 64 says where it read by the memory's own address, with no view of it in the top bits
      return { ran, reads: [...reads.values()].map(read => (on.physical ? { ...read, address: read.address & 0x1FFFFFFF } : read)), chunks: [], ...on.answer(asked) };
    },
  };
  const runner = { call: async () => ({ gave: 0n, vfpu: null }) };
  const checked = await on.check({ f, original, runner, options: { calls, limit: 1000 }, choose: on.choose(seed), ...on.more() });
  assert.equal(checked.result, null);
  assert.equal(checked.compared, calls);
  return { taken: checked.ran.size, made };
}

const SEEDS = [1, 2, 3, 4, 5, 6, 7, 8];
const bitsOf = value => { const view = new DataView(new ArrayBuffer(8)); view.setFloat64(0, value); return view.getBigUint64(0); };
const singleBits = value => new Uint32Array(Float32Array.of(value).buffer)[0];

for (const [name, on] of Object.entries(CONSOLES)) {
  const everySeed = async (f, calls) => {
    for (const seed of SEEDS) {
      const { taken } = await waysOf(on, f, seed, calls);
      assert.equal(taken, f.ways, `seed ${seed}: took ${taken} of ${f.ways} ways`);
    }
  };

  test(`${name}: one exact number in memory reached through a pointer and another in an argument, together`, () => everySeed({
    params: [POINTER, INT], ways: 3, numbers: [RARE, OTHER],
    run([object, which], load, way) {
      way(0);
      if (which !== OTHER) return;
      way(1);
      if (load(object) === RARE) way(2);
    },
  }));

  test(`${name}: one thing after another, each only once the one before it holds`, () => everySeed({
    params: [POINTER, POINTER], ways: 5, numbers: [2, 4],
    run([a, b], load, way) {
      way(0);
      if (load(a) !== 4) return way(1);
      if (load(b) !== 4) return way(2);
      way(load(a + 4) !== load(b + 4) ? 3 : 4);
    },
  }, 5000));

  test(`${name}: an argument that has to be what the function finds in memory`, () => everySeed({
    params: [INT], ways: 2, starts: { [on.at + 0x10000]: 0x2C6B1F },
    run([key], load, way) { way(load(on.at + 0x10000) === key ? 1 : 0); },
  }));

  test(`${name}: a function that takes nothing and reads nothing, or only reads`, async () => {
    await everySeed({ params: [], ways: 1, run(args, load, way) { way(0); } });
    await everySeed({ params: [], ways: 2, run(args, load, way) { way(load(on.at + 0x10000) === 1 ? 1 : 0); } });
  });

  test(`${name}: the same seed makes the same calls, and another seed others`, async () => {
    const f = { params: [POINTER, INT], ways: 2, numbers: [7], run([object, n], load, way) { way(load(object) === n ? 1 : 0); } };
    const [first, again, other] = [await waysOf(on, f, 3, 300), await waysOf(on, f, 3, 300), await waysOf(on, f, 4, 300)];
    assert.deepEqual(again.made, first.made);
    assert.notDeepEqual(other.made, first.made);
  });

  // the Nintendo DS has no floating-point unit
  if (name === 'the Nintendo DS') continue;

  // the GameCube's register keeps a single as a double
  const same = value => (on.wide ? bitsOf(value) : singleBits(value));
  test(`${name}: a float that has to be one the function finds in memory, with a number beside it`, () => everySeed({
    params: [POINTER, FLOAT], ways: 3, numbers: [RARE], starts: { [on.at + 0x10000]: singleBits(13.75) },
    run([object, x], load, way) {
      way(0);
      load(on.at + 0x10000);
      if (x !== same(13.75)) return;
      way(1);
      if (load(object) === RARE) way(2);
    },
  }, 4000));

  if (!on.doubles) continue;
  test(`${name}: a double read through a pointer, above one number and not above another`, () => everySeed({
    params: [POINTER], ways: 3, numbers: [],
    run([object], load, way) {
      const view = new DataView(new ArrayBuffer(8));
      view.setBigUint64(0, load.double(object));
      const x = view.getFloat64(0);
      way(!(x > 0.5) ? 0 : x > 1.5 ? 1 : 2);
    },
  }));
}

test('the Nintendo 64: a byte of a word, as its processor only says it read the word', async () => {
  for (const seed of SEEDS) {
    const { taken } = await waysOf(CONSOLES['the Nintendo 64'], { params: [POINTER], ways: 3, numbers: [0x5A, 0x3C], run([object], load, way) {
      way(0);
      if (load(object) >>> 24 !== 0x5A) return;
      way(1);
      if (((load(object + 8) >>> 16) & 0xFF) === 0x3C) way(2);
    } }, seed, 10000);
    assert.equal(taken, 3, `seed ${seed}: took ${taken} of 3 ways`);
  }
});

test('the Nintendo DS: a place made up beside one a call read is on a word, as its processor turns a word read from anywhere else round', async () => {
  const on = CONSOLES['the Nintendo DS'], table = 0x02300100, places = [];
  for (const seed of SEEDS) {
    const { made } = await waysOf(on, { params: [POINTER, INT], ways: 1, numbers: [RARE], starts: { [on.at + 0x10000]: table }, run([object], load, way) { way(0); load(on.at + 0x10000); load(object); } }, seed);
    for (const [args, changes] of made.map(call => JSON.parse(call))) places.push(...args.map(Number), ...changes.map(([, , value]) => value));
  }
  const inMemory = places.filter(value => value >= 0x02000000 && value < 0x03000000);
  assert.ok(inMemory.includes(table) && inMemory.length > 1000);
  assert.deepEqual(inMemory.filter(value => value % 4), []);
});

test('a number put in a word goes in all of it, a half or a byte, and leaves the rest', () => {
  const choose = n64.chooser(1), seen = new Set(Array.from({ length: 400 }, () => withinWord(choose, 0x11223344, 0x5A)));
  assert.deepEqual([...seen].sort((a, b) => a - b), [0x5A, 0x005A3344, 0x1122005A, 0x1122335A, 0x11225A44, 0x115A3344, 0x5A223344].sort((a, b) => a - b));
});

test('what is true or false is only ever given as one of the two, and a double as a whole double', () => {
  for (const { chooser } of [n64, gamecube]) {
    const choose = chooser(1), call = { reads: [[0, 4, 77]] };
    const bools = new Set(Array.from({ length: 400 }, () => Number(likelyArgument(choose, { bits: 8, signed: false, boolean: true }, [], [5, 9], call))));
    assert.deepEqual([...bools].sort(), [0, 1]);
    const doubles = Array.from({ length: 400 }, () => likelyArgument(choose, DOUBLE, [], [0x40240000], call));
    assert.ok(doubles.includes(bitsOf(10)), 'the number its high word is of');
    assert.ok(doubles.every(bits => typeof bits === 'bigint' && bits >= 0n && bits < 1n << 64n));
  }
});

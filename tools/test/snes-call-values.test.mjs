// What the Super Nintendo's function check gives a function (tools/snes/twin.mjs, #3013), on made-up functions written
// here, with nothing from any game in them: each takes the paths that need two things at once, a 16-bit number read
// whole or a byte at a time, a register that's what memory holds, and a flag beside a number, asks the contract's `if`
// of every call, and makes the same calls again from the same seed. The other consoles' are in call-values.test.mjs.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { checkFunction, chooser, wordsOf } from '../snes/twin.mjs';
import { numbersIn } from '../snes/numbers.mjs';
import { follow } from '../snes/functions.mjs';
import { mapOf, readCartridge } from '../snes/cartridge.mjs';
import { CAME_BACK } from '../snes/original.mjs';
import { madeUpCartridge } from './made-up-snes.mjs';

const cart = readCartridge(madeUpCartridge().rom), map = mapOf(cart);
const RARE = 0x1234, OTHER = 0x5678, WORK = 0x7E0000;

// a function of the original written here: `run(registers, memory, way)` reads a byte by `memory.byte(address)` and a
// value of 16 bits by `memory.word(address)`, of memory that starts as zeros, and calls `way(n)` for each of its `ways`
// as it takes it. Its twin leaves the same. `call` is its contract's, and `if` what the contract asks of the registers.
async function waysOf({ call, given = null, asks = () => true, ways, numbers = [], mode = 'a16i16', run }, seed, calls = 2000) {
  const made = [], f = { label: 'sub_008000', address: 0x8000, offset: 0, size: ways, mode, leaves: null, way: 0, call: 'f', numbers, contract: { call, given, back: null, changed: [] } };
  const original = {
    async call({ registers, changes }) {
      const held = new Map(changes.map(([address, , value]) => [address, value])), reads = [], seen = new Set(), ran = new Uint8Array(ways);
      const byte = address => {
        const value = held.get(address) ?? 0;
        if (!seen.has(address)) reads.push({ address, value });
        seen.add(address);
        return value;
      };
      const { a: A, x: X, y: Y, d: D, db: DB, p } = registers;
      made.push(JSON.stringify([registers, changes]));
      run({ A, X, Y, D, DB, C: p & 1 }, { byte, word: address => byte(address) | byte(address + 1) << 8 }, n => { ran[n] = 1; });
      return { end: CAME_BACK, registers, ran, reads, hardware: [], chunks: [] };
    },
  };
  let refused = 0;
  const runner = {
    async call({ given: asked, registers }) {
      if (!asked) return (assert.ok(asks(registers)), {});
      if (!asks(registers)) refused++;
      return { given: asks(registers) };
    },
  };
  const checked = await checkFunction({ f, map, original, runner, options: { calls, limit: 1000 }, choose: chooser(seed) });
  assert.equal(checked.result, null);
  assert.equal(checked.compared, calls);
  return { taken: checked.ran.size, made, refused };
}

const everySeed = async (f, calls) => {
  for (const seed of [1, 2, 3, 4, 5, 6, 7, 8]) {
    const { taken } = await waysOf(f, seed, calls);
    assert.equal(taken, f.ways, `seed ${seed}: took ${taken} of ${f.ways} ways`);
  }
};

test('one exact number in memory and another in a register, together', () => everySeed({
  call: 'f(A, X)', ways: 3, numbers: [RARE, OTHER],
  run({ A }, { word }, way) {
    way(0);
    if (A !== OTHER) return;
    way(1);
    if (word(WORK + 0x10) === RARE) way(2);
  },
}));

test('a number of 16 bits read a byte at a time, each half its own number', () => everySeed({
  call: 'f()', ways: 3, numbers: [0x34, 0x92], mode: 'a8i8',
  run(_, { byte }, way) {
    way(0);
    if (byte(WORK + 0x10) !== 0x34) return;
    way(1);
    if (byte(WORK + 0x11) === 0x92) way(2);
  },
}));

test('one thing after another in memory, each only once the one before it holds', () => everySeed({
  call: 'f(X)', given: 'X < 0x100', asks: ({ X }) => X < 0x100, ways: 4, numbers: [0x2A7, 0x391, 0x8C],
  run({ X }, { word }, way) {
    way(0);
    if (word(WORK + X) !== 0x2A7) return;
    way(1);
    if (word(WORK + X + 2) !== 0x391) return;
    way(2);
    if ((word(WORK + X + 4) & 0xFF) === 0x8C) way(3);
  },
}, 8000));

test('a register that is what the call finds in memory', () => everySeed({
  call: 'f(Y)', ways: 2,
  run({ Y }, { word }, way) {
    way(0);
    const held = word(WORK + 0x40);
    if (held > 0x1000 && held === Y) way(1);
  },
}));

test('a flag beside a number the function has', () => everySeed({
  call: 'f(A, C)', ways: 3, numbers: [RARE],
  run({ A, C }, _, way) {
    way(0);
    if (A === RARE) way(C ? 1 : 2);
  },
}));

test('an index of 8 bits stays one', async () => {
  const { made } = await waysOf({ call: 'f(X, Y)', ways: 1, numbers: [0xFFFB, 0x1FF], mode: 'a16i8', run: (_, __, way) => way(0) }, 3);
  for (const call of made) {
    const [{ x, y }] = JSON.parse(call);
    assert.ok(x < 0x100 && y < 0x100, call);
  }
});

test('the contract is asked of every call, and one it refuses is made again', async () => {
  const { refused } = await waysOf({
    call: 'f(X)', given: 'X == 2 || X == 4', asks: ({ X }) => X === 2 || X === 4, ways: 1, run: (_, { word }, way) => { word(WORK + 8); way(0); },
  }, 1, 500);
  assert.ok(refused > 0);
});

test('the same seed makes the same calls, and another makes others', async () => {
  const f = { call: 'f(A, X, D, C)', ways: 2, numbers: [RARE], run: ({ A, X, D }, { word }, way) => way(word(WORK + ((D + X) & 0xFFFF)) === A ? 0 : 1) };
  const [first, again, other] = await Promise.all([waysOf(f, 5, 500), waysOf(f, 5, 500), waysOf(f, 6, 500)]);
  assert.deepEqual(first.made, again.made);
  assert.notDeepEqual(first.made, other.made);
});

test('a byte is changed once in a call', async () => {
  const { made } = await waysOf({ call: 'f()', ways: 1, run: (_, { byte }, way) => { for (let i = 0; i < 9; i++) byte(WORK + i); way(0); } }, 2);
  for (const call of made) {
    const addresses = JSON.parse(call)[1].map(([address]) => address);
    assert.equal(new Set(addresses).size, addresses.length);
  }
});

test('bytes read in a row are values of 16 bits, and one alone or left over a byte', () => {
  const read = (address, value) => ({ address, value });
  assert.deepEqual(wordsOf([read(0x7E0010, 0x34), read(0x7E0011, 0x12), read(0x7E0040, 5)]), [[0x7E0010, 2, 0x1234], [0x7E0040, 1, 5]]);
  // a long pointer, whose bank is a byte of its own, or a byte and then a value
  const three = [read(0x10, 1), read(0x11, 2), read(0x12, 3)];
  assert.deepEqual(wordsOf(three), [[0x10, 2, 0x201], [0x12, 1, 3]]);
  assert.deepEqual(wordsOf(three, true), [[0x10, 1, 1], [0x11, 2, 0x302]]);
  assert.deepEqual(wordsOf([]), []);
});

// the numbers of a stretch of code at $00:8000, in a mode, followed as the check follows a function
function numbersOf(bytes, mode) {
  const rom = Uint8Array.from(cart.rom);
  rom.set(bytes, 0);
  const { code } = follow({ rom, map }, [{ address: 0x8000, mode, call: true }]);
  return numbersIn({ code, rom, offset: 0, size: bytes.length }).sort((a, b) => a - b);
}

test('a number is of 8 bits or 16, as the mode where it runs says', () => {
  // CMP #$1234; RTS, and CMP #$34 and what were its next bytes: ORA ($60)
  assert.deepEqual(numbersOf([0xC9, 0x34, 0x12, 0x60], 'a16i16'), [0x1234]);
  assert.deepEqual(numbersOf([0xC9, 0x34, 0x60], 'a8i16'), [0x34]);
  // SEP #$20; CMP #$34; REP #$20; CMP #$1234; CPX #$0102; RTS
  assert.deepEqual(numbersOf([0xE2, 0x20, 0xC9, 0x34, 0xC2, 0x20, 0xC9, 0x34, 0x12, 0xE0, 0x02, 0x01, 0x60], 'a16i16'), [0x34, 0x102, 0x1234]);
});

test('a number added or taken away counts below 0 too, and tells a compare after it what was there before', () => {
  // LDA $10; SEC; SBC #$0010; CMP #$0005; RTS
  assert.deepEqual(numbersOf([0xA5, 0x10, 0x38, 0xE9, 0x10, 0x00, 0xC9, 0x05, 0x00, 0x60], 'a16i16'), [0x05, 0x10, 0x15, 0xFFF0]);
  // INX; INX; CPX #$20; RTS, and LDX $10 between, which forgets them
  assert.deepEqual(numbersOf([0xE8, 0xE8, 0xE0, 0x20, 0x60], 'a8i8'), [0x1E, 0x20]);
  assert.deepEqual(numbersOf([0xE8, 0xE8, 0xA6, 0x10, 0xE0, 0x20, 0x60], 'a8i8'), [0x20]);
  // CLC; ADC $10; CMP #$05; RTS: what was added isn't known
  assert.deepEqual(numbersOf([0x18, 0x65, 0x10, 0xC9, 0x05, 0x60], 'a8i8'), [0x05]);
});

test('an address, a place reached and what sets the flags are no numbers', () => {
  // REP #$30; LDA $1234; STA $7E5678; LDA $12,X; BNE +0; RTS
  assert.deepEqual(numbersOf([0xC2, 0x30, 0xAD, 0x34, 0x12, 0x8F, 0x78, 0x56, 0x7E, 0xB5, 0x12, 0xD0, 0x00, 0x60], 'a16i16'), []);
});

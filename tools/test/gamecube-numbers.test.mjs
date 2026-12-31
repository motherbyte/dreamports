// What the GameCube's function check finds as a function's own numbers (tools/gamecube/numbers.mjs, #2994),
// on made-up PowerPC functions written here, with nothing from any game's bytes in them: each kind of
// immediate, the masks of rlwinm, numbers made of two instructions, values a compare tells after an add,
// what a write forgets, and that any words at all are read without an error.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { decode } from '../gamecube/ppc.mjs';
import { numbersIn } from '../gamecube/numbers.mjs';

const AT = 0x80010000;
const isPoint = value => value >= 0x80000000 && value < 0x80200000;
const sorted = values => [...values].sort((x, y) => x - y);
const same = (numbers, expected) => assert.deepEqual(sorted(numbers), sorted(expected));

const wordsOf = list => list.map(entry => {
  if (entry === null) return null;
  const [word, text] = entry;
  assert.equal(decode(word, AT)?.text, text);
  return word;
});

const numbersOf = (words, points = isPoint) => numbersIn(
  address => words[(address - AT) / 4] ?? null,
  { address: AT, size: words.length * 4 },
  points,
);

test('each immediate with its sign, and the opposite for adds and compares', () => {
  same(numbersOf(wordsOf([[0x2C030005, 'cmpwi cr0, r3, 0x5']])), [5, 0xFFFFFFFB]); // cmpwi r3, 5
  same(numbersOf(wordsOf([[0x28030005, 'cmplwi cr0, r3, 0x5']])), [5, 0xFFFFFFFB]); // cmplwi r3, 5
  same(numbersOf(wordsOf([[0x38601234, 'li r3, 0x1234']])), [0x1234, 0xFFFFEDCC]); // li r3, 0x1234
  same(numbersOf(wordsOf([[0x3C601234, 'lis r3, 0x1234']])), [0x12340000, 0xEDCC0000]); // lis r3, 0x1234
  same(numbersOf(wordsOf([[0x38641234, 'addi r3, r4, 0x1234']])), [0x1234, 0xFFFFEDCC]); // addi r3, r4, 0x1234
  same(numbersOf(wordsOf([[0x3C641234, 'addis r3, r4, 0x1234']])), [0x12340000, 0xEDCC0000]); // addis r3, r4, 0x1234
  same(numbersOf(wordsOf([[0x30641234, 'addic r3, r4, 0x1234']])), [0x1234, 0xFFFFEDCC]); // addic r3, r4, 0x1234
  same(numbersOf(wordsOf([[0x34641234, 'addic. r3, r4, 0x1234']])), [0x1234, 0xFFFFEDCC]); // addic. r3, r4, 0x1234
  same(numbersOf(wordsOf([[0x20641234, 'subfic r3, r4, 0x1234']])), [0x1234, 0xFFFFEDCC]); // subfic r3, r4, 0x1234
  same(numbersOf(wordsOf([[0x1C64FFFB, 'mulli r3, r4, -0x5']])), [0xFFFFFFFB]); // mulli r3, r4, -5
  same(numbersOf(wordsOf([[0x60831234, 'ori r3, r4, 0x1234']])), [0x1234]); // ori r3, r4, 0x1234
  same(numbersOf(wordsOf([[0x64831234, 'oris r3, r4, 0x1234']])), [0x12340000]); // oris r3, r4, 0x1234
  same(numbersOf(wordsOf([[0x68831234, 'xori r3, r4, 0x1234']])), [0x1234]); // xori r3, r4, 0x1234
  same(numbersOf(wordsOf([[0x6C831234, 'xoris r3, r4, 0x1234']])), [0x12340000]); // xoris r3, r4, 0x1234
  same(numbersOf(wordsOf([[0x70831234, 'andi. r3, r4, 0x1234']])), [0x1234]); // andi. r3, r4, 0x1234
  same(numbersOf(wordsOf([[0x74831234, 'andis. r3, r4, 0x1234']])), [0x12340000]); // andis. r3, r4, 0x1234
  same(numbersOf(wordsOf([[0x60000000, 'nop']])), []); // ori r0, r0, 0
});

test('addi, addis and addic give nothing from r1, r2 or r13, and loads and stores give no offset', () => {
  same(numbersOf(wordsOf([
    [0x38611234, 'addi r3, r1, 0x1234'], // addi r3, r1, 0x1234
    [0x3C621234, 'addis r3, r2, 0x1234'], // addis r3, r2, 0x1234
    [0x306D1234, 'addic r3, r13, 0x1234'], // addic r3, r13, 0x1234
    [0x346D1234, 'addic. r3, r13, 0x1234'], // addic. r3, r13, 0x1234
  ])), []);
  same(numbersOf(wordsOf([
    [0x80641234, 'lwz r3, 0x1234(r4)'], // lwz r3, 0x1234(r4)
    [0x90645678, 'stw r3, 0x5678(r4)'], // stw r3, 0x5678(r4)
  ])), []);
});

test('rlwinm gives the bits of the source it keeps, rotated right by SH, wrapped or not', () => {
  same(numbersOf(wordsOf([[0x5483400E, 'rlwinm r3, r4, 8, 0, 7']])), [0x00FF0000]); // rlwinm r3, r4, 8, 0, 7
  same(numbersOf(wordsOf([[0x5483400F, 'rlwinm. r3, r4, 8, 0, 7']])), [0x00FF0000]); // rlwinm. r3, r4, 8, 0, 7
  same(numbersOf(wordsOf([[0x54834706, 'rlwinm r3, r4, 8, 28, 3']])), [0x0FF00000]); // rlwinm r3, r4, 8, 28, 3, a wrapped mask
  same(numbersOf(wordsOf([[0x5483403E, 'rlwinm r3, r4, 8, 0, 31']])), []); // rlwinm r3, r4, 8, 0, 31, a whole mask
  same(numbersOf(wordsOf([[0x54830040, 'rlwinm r3, r4, 0, 1, 0']])), []); // rlwinm r3, r4, 0, 1, 0, a whole mask wrapped
});

test('numbers made of two instructions follow each register in a straight line', () => {
  const has = (words, value) => assert.ok(numbersOf(wordsOf(words)).includes(value), `missing 0x${value.toString(16)}`);
  has([
    [0x3C601234, 'lis r3, 0x1234'], [0x38635678, 'addi r3, r3, 0x5678'],
  ], 0x12345678); // lis r3, 0x1234; addi r3, r3, 0x5678
  has([
    [0x3C601234, 'lis r3, 0x1234'], [0x3063FFFC, 'addic r3, r3, -0x4'],
  ], 0x1233FFFC); // lis r3, 0x1234; addic r3, r3, -4
  has([
    [0x3C601234, 'lis r3, 0x1234'], [0x60635678, 'ori r3, r3, 0x5678'],
  ], 0x12345678); // lis r3, 0x1234; ori r3, r3, 0x5678
  has([
    [0x3C601234, 'lis r3, 0x1234'], [0x6863FFFF, 'xori r3, r3, 0xFFFF'],
  ], 0x1234FFFF); // lis r3, 0x1234; xori r3, r3, 0xFFFF
  has([
    [0x38601234, 'li r3, 0x1234'], [0x3C635678, 'addis r3, r3, 0x5678'],
  ], 0x56781234); // li r3, 0x1234; addis r3, r3, 0x5678
  has([
    [0x38601234, 'li r3, 0x1234'], [0x64635678, 'oris r3, r3, 0x5678'],
  ], 0x56781234); // li r3, 0x1234; oris r3, r3, 0x5678
  has([
    [0x38601234, 'li r3, 0x1234'], [0x6C63FFFF, 'xoris r3, r3, 0xFFFF'],
  ], 0xFFFF1234); // li r3, 0x1234; xoris r3, r3, 0xFFFF
  has([
    [0x38600005, 'li r3, 0x5'], [0x5463103A, 'slwi r3, r3, 2'],
  ], 0x14); // li r3, 5; slwi r3, r3, 2
  has([
    [0x3C601234, 'lis r3, 0x1234'], [0x54632036, 'slwi r3, r3, 4'],
  ], 0x23400000); // lis r3, 0x1234; slwi r3, r3, 4
  has([
    [0x3860FFFF, 'li r3, -0x1'], [0x5463E13E, 'srwi r3, r3, 4'],
  ], 0x0FFFFFFF); // li r3, -1; srwi r3, r3, 4
  has([
    [0x3C601234, 'lis r3, 0x1234'], [0x7C641B78, 'mr r4, r3'], [0x38845678, 'addi r4, r4, 0x5678'],
  ], 0x12345678); // lis r3, 0x1234; mr r4, r3; addi r4, r4, 0x5678
});

test('a compare after an add gives the value the unknown register must have', () => {
  assert.ok(numbersOf(wordsOf([
    [0x3C03B2B1, 'addis r0, r3, -0x4D4F'], // addis r0, r3, -0x4D4F
    [0x28005645, 'cmplwi cr0, r0, 0x5645'], // cmplwi r0, 0x5645
  ])).includes(0x4D4F5645));
  assert.ok(numbersOf(wordsOf([
    [0x3803FFFB, 'addi r0, r3, -0x5'], // addi r0, r3, -5
    [0x2C000005, 'cmpwi cr0, r0, 0x5'], // cmpwi r0, 5
  ])).includes(10));
  assert.ok(numbersOf(wordsOf([
    [0x30030003, 'addic r0, r3, 0x3'], // addic r0, r3, 3
    [0x2800000A, 'cmplwi cr0, r0, 0xA'], // cmplwi r0, 10
  ])).includes(7));
  const subfic = numbersOf(wordsOf([
    [0x2003000A, 'subfic r0, r3, 0xA'], // subfic r0, r3, 10
    [0x28000003, 'cmplwi cr0, r0, 0x3'], // cmplwi r0, 3
  ]));
  assert.ok(subfic.includes(7));
  assert.ok(!subfic.includes(0xFFFFFFF9));
  assert.ok(numbersOf(wordsOf([
    [0x3C03FFFF, 'addis r0, r3, -0x1'], // addis r0, r3, -1
    [0x34000005, 'addic. r0, r0, 0x5'], // addic. r0, r0, 5, which compares with 0
  ])).includes(0x0000FFFB));
});

test('a load forgets what was known, and an update load forgets the address register too', () => {
  const load = wordsOf([
    [0x3C801234, 'lis r4, 0x1234'], // lis r4, 0x1234
    [0x80830010, 'lwz r4, 0x10(r3)'], // lwz r4, 0x10(r3)
    [0x38845678, 'addi r4, r4, 0x5678'], // addi r4, r4, 0x5678
  ]);
  assert.ok(!numbersOf(load).includes(0x12345678));
  const update = wordsOf([
    [0x3C801234, 'lis r4, 0x1234'], // lis r4, 0x1234
    [0x84640000, 'lwzu r3, 0x0(r4)'], // lwzu r3, 0(r4), writing back r4
    [0x38845678, 'addi r4, r4, 0x5678'], // addi r4, r4, 0x5678
  ]);
  assert.ok(!numbersOf(update).includes(0x12345678));
});

test('an opcode 31 instruction forgets the register it writes, whether rA from rS or rD', () => {
  const fromSource = wordsOf([
    [0x3C801234, 'lis r4, 0x1234'], // lis r4, 0x1234
    [0x7C642838, 'and r4, r3, r5'], // and r4, r3, r5
    [0x38845678, 'addi r4, r4, 0x5678'], // addi r4, r4, 0x5678
  ]);
  assert.ok(!numbersOf(fromSource).includes(0x12345678));
  const toDest = wordsOf([
    [0x3C801234, 'lis r4, 0x1234'], // lis r4, 0x1234
    [0x7C832A14, 'add r4, r3, r5'], // add r4, r3, r5
    [0x38845678, 'addi r4, r4, 0x5678'], // addi r4, r4, 0x5678
  ]);
  assert.ok(!numbersOf(toDest).includes(0x12345678));
});

test('a branch with link forgets r0 and r3 to r12, but keeps r14', () => {
  for (const [word, text] of [[0x48000001, 'bl 0x80010000'], [0x4E800421, 'bctrl'], [0x4E800021, 'blrl']]) {
    const called = wordsOf([
      [0x3C801234, 'lis r4, 0x1234'], // lis r4, 0x1234
      [word, text], // bl, bctrl or blrl
      [0x38845678, 'addi r4, r4, 0x5678'], // addi r4, r4, 0x5678
    ]);
    assert.ok(!numbersOf(called).includes(0x12345678), text);
  }
  const kept = wordsOf([
    [0x3DC01234, 'lis r14, 0x1234'], // lis r14, 0x1234
    [0x48000001, 'bl 0x80010000'], // bl
    [0x39CE5678, 'addi r14, r14, 0x5678'], // addi r14, r14, 0x5678
  ]);
  assert.ok(numbersOf(kept).includes(0x12345678));
});

test('a console address is left out', () => {
  const pointer = wordsOf([
    [0x3C608001, 'lis r3, 0x8001'], // lis r3, 0x8001
    [0x38632345, 'addi r3, r3, 0x2345'], // addi r3, r3, 0x2345
    [0x38801234, 'li r4, 0x1234'], // li r4, 0x1234
  ]);
  const numbers = numbersOf(pointer);
  assert.ok(!numbers.includes(0x80012345));
  assert.ok(numbers.includes(0x1234));
});

test('a null word in the middle is skipped', () => {
  const gap = wordsOf([
    [0x3C601234, 'lis r3, 0x1234'], // lis r3, 0x1234
    null, // no word there
    [0x38635678, 'addi r3, r3, 0x5678'], // addi r3, r3, 0x5678
  ]);
  assert.ok(numbersOf(gap).includes(0x12345678));
});

test('20,000 random functions never throw and answer different unsigned 32-bit whole numbers', () => {
  let state = 0x2994C0DE;
  const next = () => {
    state = (Math.imul(state, 1664525) + 1013904223) >>> 0;
    return state;
  };
  for (let n = 0; n < 20000; n++) {
    const address = (next() & 0xFFFFFFFC) >>> 0;
    const size = next() % 200;
    const words = Array.from({ length: Math.ceil(size / 4) }, () => (next() & 7) === 0 ? null : next());
    const wordAt = at => {
      const index = (at - address) / 4;
      return Number.isInteger(index) && index >= 0 && index < words.length ? words[index] : null;
    };
    const result = numbersIn(wordAt, { address, size }, isPoint);
    assert.ok(Array.isArray(result));
    assert.ok(result.every(value => Number.isInteger(value) && value >= 0 && value <= 0xFFFFFFFF), `function ${n}: not an unsigned 32-bit number`);
    assert.ok(result.every(value => !isPoint(value)), `function ${n}: a console address was given`);
    assert.equal(new Set(result).size, result.length, `function ${n}: a number was repeated`);
  }
});

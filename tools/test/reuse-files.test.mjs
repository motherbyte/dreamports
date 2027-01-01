// Whole files of C taken from one game to another with the same engine (../lib/reuse-files.mjs, #3077), on two made-up
// games: the second has the first's code somewhere else, with one function of its own between.
import assert from 'node:assert/strict';
import test from 'node:test';
import { isShared, moveFile, moveLabels, pairGames } from '../lib/reuse-files.mjs';
import { extractFunctionSpan } from '../lib/permute-c.mjs';

const BASE = 0x08000000;
// a game of halfwords: each function an array of halfwords, { call: name } for a Thumb call and { word } for a constant
function game(start, functions) {
  const at = new Map();
  let address = start;
  for (const [name, code] of functions) {
    at.set(name, address);
    address += code.reduce((sum, part) => sum + (typeof part === 'number' ? 2 : 4), 0);
  }
  const bytes = Buffer.alloc(address - BASE);
  const list = functions.map(([name, code]) => {
    let to = at.get(name) - BASE;
    const first = to;
    for (const part of code) {
      if (typeof part === 'number') to = bytes.writeUInt16LE(part, to);
      else if (part.word !== undefined) to = bytes.writeUInt32LE(part.word, to);
      else {
        const far = (at.get(part.call) - (BASE + to + 4)) >> 1;
        to = bytes.writeUInt16LE(0xF000 | (far >> 11 & 0x7FF), to);
        to = bytes.writeUInt16LE(0xF800 | (far & 0x7FF), to);
      }
    }
    return { address: at.get(name), size: to - first };
  });
  return { at, functions: list, read: (address, size) => bytes.subarray(address - BASE, address - BASE + size) };
}
// the code with the calls and the constants that are addresses masked, as the console's own hash does
const shortHash = bytes => {
  const copy = Buffer.from(bytes);
  for (let i = 0; i + 3 < copy.length; i += 2) {
    if ((copy.readUInt16LE(i) & 0xF800) === 0xF000 && (copy.readUInt16LE(i + 2) & 0xF800) === 0xF800) copy.writeUInt32LE(0xF800F000, i);
    else if (i % 4 === 0 && [2, 3, 8].includes(copy.readUInt32LE(i) >>> 24)) copy.writeUInt32LE(0, i);
  }
  return copy.toString('hex');
};
const long = first => [first, ...Array.from({ length: 11 }, (_, i) => 0x3001 + i)];
const RETURN = 0x4770;
const first = game(0x08000100, [
  ['Alone', [...long(0x2001), { word: 0x03000010 }]],
  ['Draw', [...long(0x2002), { call: 'Nothing' }, { call: 'Own' }, { word: 0x03000020 }, RETURN, 0]],
  ['Nothing', [RETURN, 0]],
  ['Other', [RETURN, 0]],
  ['Own', [...long(0x2003), RETURN, RETURN]],
]);
const second = game(0x08000200, [
  ['Alone', [...long(0x2001), { word: 0x03000110 }]],
  ['New', [0x2105, RETURN]],
  ['Draw', [...long(0x2002), { call: 'Nothing' }, { call: 'Own' }, { word: 0x03000120 }, RETURN, 0]],
  ['Nothing', [RETURN, 0]],
  ['Other', [RETURN, 0]],
  ['Own', [...long(0x2003), 0x3005, RETURN]],
]);
const pairs = pairGames({ from: first, to: second, shortHash });

test('two games with one engine: each function is found at its other address, short ones by what leads to them', () => {
  for (const name of ['Alone', 'Draw', 'Nothing', 'Other']) assert.equal(pairs.functions.get(first.at.get(name)), second.at.get(name), name);
  // one with other code is no pair, and where it is comes from who calls it
  assert.equal(pairs.functions.has(first.at.get('Own')), false);
  assert.equal(pairs.calls.get(first.at.get('Own')), second.at.get('Own'));
  assert.equal(pairs.values.get(0x03000010), 0x03000110);
  assert.equal(pairs.values.get(0x03000020), 0x03000120);
});

test('a function in pieces is shared only when every piece is, as far from its start', () => {
  const [nothing, other] = ['Nothing', 'Other'].map(name => first.at.get(name));
  assert.equal(isShared({ address: nothing, pieces: [nothing, other] }, pairs), true);
  assert.equal(isShared({ address: first.at.get('Draw'), pieces: [first.at.get('Draw'), first.at.get('Own')] }, pairs), false);
});

test('a file comes over with the addresses of the other game, and without what the other game has another way', () => {
  const hex = n => `0x${n.toString(16).toUpperCase().padStart(8, '0')}`;
  const at = name => first.at.get(name), there = name => second.at.get(name);
  const source = `// What is drawn.
#include "draw.h"

/** Draw, ${hex(at('Draw'))}: draws. */
void Draw(void) {
  TIME(${hex(at('Draw'))}, ${hex(at('Draw') + 24)}, ${hex(at('Nothing') + 1)});
  gUnknown_03000020 = 1;
}

/** how far, for Own alone */
static int far(int n) { return n; }

/** Own, ${hex(at('Own'))}: the game's own. */
struct Thing *Own(void) { return things + far(2); }
`;
  const twins = ['Draw', 'Own'].map(name => ({ name, address: at(name), size: first.functions.find(f => f.address === at(name)).size }));
  const made = moveFile({ source, twins, helpers: ['far'], pairs });
  assert.match(made.text, new RegExp(`Draw, ${hex(there('Draw'))}: draws`));
  assert.ok(made.text.includes(`TIME(${hex(there('Draw'))}, ${hex(there('Draw') + 24)}, ${hex(there('Nothing') + 1)});`), made.text);
  assert.ok(made.text.includes('gUnknown_03000120 = 1;'));
  assert.ok(!/Own|far/.test(made.text), 'its own way stays behind, with the helper only it calls');
  assert.deepEqual(made.left.map(each => each.name), ['far', 'Own']);
  assert.deepEqual(made.unknown, []);
});

test('a label the other game has no place for is said, and one that names another address stays', () => {
  const left = new Set(), where = address => pairs.values.get(address);
  assert.equal(moveLabels('gUnknown_03000010 + gUnknown_03000999', where, left), 'gUnknown_03000110 + gUnknown_03000999');
  assert.deepEqual([...left], ['gUnknown_03000999']);
  assert.equal(moveLabels('gUnknown_03000010', where, null, new Map([['gUnknown_03000010', 0x03000777]])), 'gUnknown_03000010');
});

test('a function that gives back a pointer is found in its file, and a product with a call is no function', () => {
  const source = 'int a(int b) { return b * Find(2); }\nstruct Thing *Find(int n) {\n  return things + n;\n}\n';
  assert.equal(extractFunctionSpan(source, 'Find').text.trim(), 'struct Thing *Find(int n) {\n  return things + n;\n}');
});

// What a game made the stricter way calls through a pointer (lib/c.mjs, twinsHeader's TWIN_TABLE, and
// lib/wasm-addresses.mjs): an address of the original, which kit_twin turns into the twin's number in the module's
// table, whatever the addresses of its twins are (#1952). Twins sitting evenly apart once came out of clang's
// optimizer as a table in the module's data, which the build gave the original's addresses, and the game stopped with
// "table index is out of bounds" as it started.

import { after, test } from 'node:test';
import { strict as assert } from 'node:assert';
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { buildWasm, twinsHeader } from '../lib/c.mjs';
import { asTheGameReads, TABLE, twinTable, WRITES_TABLE } from '../lib/twin-table.mjs';
import { wasm2c } from '../lib/wasm2c.mjs';
import { LOCAL } from '../lib/paths.mjs';

const work = join(LOCAL, 'tmp', 'twin-table-test');
const hex8 = address => address.toString(16).toUpperCase().padStart(8, '0');

// twelve made-up twins (or `count`), each giving back its own number, at `address(i)`, and a function that calls through an
// address kept as a value, as a game calls a task's function; `sizeOf` gives how long each one's code is in the code
// map, for a copy of it the game runs elsewhere, and `named` the addresses the game's names give some of them
async function built(name, address, sizeOf = () => null, named = new Map(), count = 12) {
  const folder = join(work, name);
  rmSync(folder, { recursive: true, force: true });
  mkdirSync(folder, { recursive: true });
  const twins = Array.from({ length: count }, (_, i) => ({ name: `Twin${i}`, address: address(i), own: false }));
  writeFileSync(join(folder, 'twins.h'), twinsHeader(twins, named, sizeOf));
  writeFileSync(join(folder, 'game.c'), [
    '#include "twins.h"',
    ...twins.map((twin, i) => `/** ${twin.name}, 0x${hex8(twin.address)} */\nint ${twin.name}(void) { return ${i + 100}; }`),
    '__attribute__((export_name("call"))) int call(uint32_t address) { int (*f)(void) = (int (*)(void))(uintptr_t)address; return f(); }',
    'TWIN_TABLE',
    '',
  ].join('\n'));
  const codes = new Map(twins.map(twin => [twin.name, twin.address | 1]));
  const out = join(folder, 'game.wasm');
  // as a game's build of twins asks for it (lib/c.mjs): kit_twin exported, for the calls through a pointer to go by
  await buildWasm([join(folder, 'game.c')], out, { folders: [folder], flags: ['-O2', '-Wl,--export-if-defined=kit_twin'], addressOf: () => null, codeOf: each => codes.get(each) ?? null });
  // and an address with no twin stops it naming the address, as the page does (kit/c/game.js, #2244)
  const page = { env: { kit_no_twin: at => { throw new Error(`The game called 0x${hex8(at >>> 0)}, which has no code in it yet.`); } } };
  const { instance } = await WebAssembly.instantiate(readFileSync(out), page);
  return { call: instance.exports.call, memory: instance.exports.memory, twins, folder, out };
}

test('a call through an address of the original reaches its twin, with the twins evenly apart', async () => {
  const { call, twins } = await built('even', i => 0x08000100 + i * 0x40);
  assert.deepEqual(twins.map(twin => call(twin.address | 1)), twins.map((_, i) => i + 100));
});

test('a function of the cartridge with no twin stops the game, though its first bytes are a twin\'s, and a copy in the work memory runs the twin', async () => {
  // Twin0's code is 8 bytes long in the code map, the push and the high registers' saves that start many functions
  const other = 0x08000800, copy = 0x03000100;
  const { call, memory, twins } = await built('copies', i => 0x08000100 + i * 0x40, at => (at === 0x08000100 ? 8 : null));
  const start = [0xF0, 0xB5, 0x57, 0x46, 0x4E, 0x46, 0x45, 0x46];
  memory.grow(Math.ceil((other + 0x100) / 65536) - memory.buffer.byteLength / 65536);
  const bytes = new Uint8Array(memory.buffer);
  for (const at of [twins[0].address, other, copy]) bytes.set(start, at);
  assert.throws(() => call(other | 1), /^Error: The game called 0x08000801, which has no code in it yet\.$/);
  assert.equal(call(copy | 1), 100);
});

test('a twin the game\'s names give without its Thumb bit is reached by its address as memory keeps it', async () => {
  // as Sonic Advance's names give StageBgUpdate_Zone1Acts12, which the game calls through a pointer, at 0803E758
  const { call } = await built('thumb', i => 0x08000100 + i * 0x40, () => null, new Map([['Twin3', 0x080001C0]]));
  assert.equal(call(0x080001C1), 103);
  assert.equal(call(0x080001C0), 103);
});

test('a call through an address with no twin stops the game naming the address', async () => {
  const { call } = await built('none', i => 0x08000100 + i * 0x40);
  assert.throws(() => call(0x08000F01), /^Error: The game called 0x08000F01, which has no code in it yet\.$/);
});

after(() => rmSync(work, { recursive: true, force: true }));

test('C as the game reads it has none of the lines only the original\'s compiler does', () => {
  const read = asTheGameReads(['#ifdef MATCHING', 'a', '#if X', 'b', '#endif', '#else', 'c', '#endif', '#ifndef MATCHING', 'd', '#else // MATCHING', 'e', '#endif', '#if !defined(MATCHING)', 'f', '#endif', '#if defined(X)', 'g', '#else', 'h', '#endif'].join('\n'));
  assert.deepEqual(read.split('\n').filter(line => line && !line.startsWith('#')), ['c', 'd', 'f', 'g', 'h']);
});

// a made-up game's files, with a twin declared each way one can be: by a header, two of them on one line, by none, with a
// struct or a type its file names for itself, written twice, for each compiler, and for the original's compiler alone
const FILES = {
  'console.h': '#ifndef CONSOLE_H\n#define CONSOLE_H\n#include "twins.h"\ntypedef int s32;\n#endif\n',
  // a header that names a struct another defines, and comes before it
  'a.h': '#ifndef A_H\n#define A_H\ns32 First(struct Thing *thing), Second(void);\n#ifdef MATCHING\nint Third(char nothing);\n#endif\n#endif\n',
  'thing.h': '#ifndef THING_H\n#define THING_H\nstruct Thing { s32 number; };\ns32 Sixth(const struct Thing *thing);\n#endif\n',
  'unasked.h': '#error a header that declares no twin is not included\n',
  'a.c': '#include "console.h"\n#include "thing.h"\n#include "a.h"\n/** First, 0x08000100 */\ns32 First(struct Thing *thing) { return thing->number; }\n/** 0x08000140 */\ns32 Second(void) { return 2; }\n',
  'b.c': `#include "console.h"
#include "thing.h"
struct Own { s32 number; };
typedef s32 (*Reader)(struct Own *own, long long far);
/** 0x08000180 */
#ifdef MATCHING
asm("Third:");
s32 Third(void) { return 0; }
#else
s32 Third(Reader reader, struct Own *own,
          long long far) {
  return reader(own, far);
}
#endif
/** 0x080001C0 */
extern inline void Fourth(void) {}
/** 0x08000200 */
static s32 Fifth(void) { return 5; }
/** 0x08000240 */
s32 Sixth(const struct Thing *thing) { return thing->number + Fifth(); }
#ifdef MATCHING
/** 0x08000280 */
void *Seventh(void *to, unsigned long size) { return to; }
#endif
`,
};
const LISTED = ['First', 'Second', 'Third', 'Fourth', 'Sixth', 'Seventh'];
const some = end => new Map(Object.entries(FILES).filter(([name]) => name.endsWith(end)).map(([name, text]) => [`/game/src/${name}`, text]));

test('the table\'s file takes in the headers that declare a twin, and copies the rest from where they are defined', () => {
  const text = twinTable(LISTED, some('.c'), some('.h'));
  assert.deepEqual([...text.matchAll(/^#include "(.*)"$/gm)].map(([, name]) => name), ['twins.h', 'console.h', 'a.h', 'thing.h']);
  assert.match(text, /^typedef s32 \(\*Reader\)\(struct Own \*own, long long far\);$/m);
  assert.match(text, /^s32 Third\(Reader reader, struct Own \*own, long long far\);\nvoid Fourth\(void\);\nvoid \*Seventh\(void \*to, unsigned long size\);$/m);
  assert.ok(text.indexOf('struct Thing;') < text.indexOf('#include "a.h"') && text.includes('struct Own;'), 'a struct is named before any header that needs it');
  assert.doesNotMatch(text, /Fifth|char nothing|s32 First/, 'a file\'s own function is in no table, and nothing is declared twice');
  assert.match(text, WRITES_TABLE);
  assert.equal(twinTable(LISTED, new Map([...some('.c')].reverse()), new Map([...some('.h')].reverse())), text, 'whatever order the files are read in');
});

test('a shared library\'s function taken a second time is declared as the library defines it (#3020)', () => {
  const sources = new Map([
    ['/kit/library.c', '#include "library.h"\nint Mix(struct Player *player, int many) { return many; }\n'],
    ['/game/src/second.c', '/** Second_Mix, 0x02000100 */\n#define Mix Second_Mix\n#include "library.c"\n'],
  ]);
  const text = twinTable(['Mix', 'Second_Mix'], sources, new Map([['/kit/library.h', '#ifndef LIBRARY_H\n#define LIBRARY_H\nstruct Player { int volume; };\n#endif\n']]));
  assert.match(text, /^int Second_Mix\(struct Player \*player, int many\);$/m);
  assert.match(text, /^int Mix\(struct Player \*player, int many\);$/m);
  assert.match(text, /^#include "library\.h"$/m);
});

test('a function of a program unpacked into the slow work memory is Thumb code too, and a value there is where it is (#3020)', () => {
  const twins = [{ name: 'Unpacked', address: 0x02000100, own: false }];
  assert.match(twinsHeader(twins, new Map(), () => null, true), /ADDRESS_Unpacked\b.*0x0*2000101/i);
  assert.match(twinsHeader(twins, new Map(), () => null), /ADDRESS_Unpacked\b.*0x0*2000100/i);
});

test('and it builds, with every twin called through its address', async () => {
  const folder = join(work, 'written');
  rmSync(folder, { recursive: true, force: true });
  mkdirSync(folder, { recursive: true });
  for (const [name, text] of Object.entries(FILES)) writeFileSync(join(folder, name), text);
  const twins = LISTED.map((name, i) => ({ name, address: 0x08000100 + i * 0x40, own: false }));
  writeFileSync(join(folder, 'twins.h'), twinsHeader(twins, new Map(), () => null));
  writeFileSync(join(folder, TABLE), twinTable(LISTED, some('.c'), some('.h')));
  writeFileSync(join(folder, 'main.c'), `#include "console.h"
// what the kit has in place of a function only the original's compiler builds
void *Seventh(void *to, unsigned long size) { return (char *)to + size; }
static s32 far_too(void *own, long long far) { return *(s32 *)own + (s32)(far >> 32); }
__attribute__((export_name("third"))) s32 third(uint32_t address) {
  s32 number = 40;
  s32 (*f)(s32 (*)(void *, long long), void *, long long) = (s32 (*)(s32 (*)(void *, long long), void *, long long))(uintptr_t)address;
  return f(far_too, &number, 2ll << 32);
}
__attribute__((export_name("second"))) s32 second(uint32_t address) { return ((s32 (*)(void))(uintptr_t)address)(); }
`);
  const codes = new Map(twins.map(twin => [twin.name, twin.address | 1])), out = join(folder, 'game.wasm');
  await buildWasm(['main.c', TABLE, 'a.c', 'b.c'].map(name => join(folder, name)), out, { folders: [folder], flags: ['-O2', '-Wl,--fatal-warnings', '-Wl,--export-if-defined=kit_twin'], addressOf: () => null, codeOf: each => codes.get(each) ?? null });
  const { instance } = await WebAssembly.instantiate(readFileSync(out), { env: { kit_no_twin: at => { throw new Error(`none at ${hex8(at >>> 0)}`); } } });
  assert.equal(instance.exports.second(0x08000141), 2);
  assert.equal(instance.exports.third(0x08000181), 42);
  assert.throws(() => instance.exports.second(0x08000F01), /none at 08000F01/, 'and one with no twin stops as ever');
});

test('and with the twins wherever they are', async () => {
  const { call, twins } = await built('uneven', i => 0x08000100 + i * i * 0x34 + (i % 3) * 0x10);
  assert.deepEqual(twins.map(twin => call(twin.address | 1)), twins.map((_, i) => i + 100));
});

test('a large twin table translates through wasm2c without overflowing the stack', async () => {
  const { call, twins, folder, out } = await built('large', i => 0x08000100 + i * 0x40, () => null, new Map(), 1000);
  assert.equal(call(twins[0].address | 1), 100);
  assert.equal(call(twins[500].address | 1), 600);
  assert.equal(call(twins[999].address | 1), 1099);
  const cOut = join(folder, 'game.c');
  await wasm2c(out, cOut);
  assert.ok(existsSync(cOut));
});

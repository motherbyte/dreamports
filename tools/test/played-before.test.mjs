// What tells a recording that has to play again from one whose kept result stands (#2666): the functions of a built game
// and what each is made of (../lib/wasm-functions.mjs), the build that says which of them ran, what a play stopped for want
// of, the tools that decide a result, and the file behind each request of a page (../lib/played-before.mjs and
// ../lib/server.mjs). `npm run test:same-memory` tries all of it together, with a program of the project's own in a browser.
// Run with: node --test tools/test/played-before.test.mjs

import test from 'node:test';
import assert from 'node:assert/strict';
import { existsSync } from 'node:fs';
import { join } from 'node:path';
import { loadClang } from '../lib/clang.mjs';
import { REPO } from '../lib/paths.mjs';
import { sameCopies, toolsIn, wantedBy } from '../lib/played-before.mjs';
import { fileServed } from '../lib/server.mjs';
import { functionsOf, markedModule } from '../lib/wasm-functions.mjs';

const PLACES = { addressOf: name => ({ gOutside: 0x03000100 })[name] ?? null, codeOf: name => ({ Task: 0x08001001, Other: 0x08001021 })[name] ?? null };

// `files` built and linked as a game's C is, with each place an address was filled in kept
async function linked(files, exported = ['First', 'Second', 'Third']) {
  const { runClang } = await loadClang();
  const built = await runClang(
    ['clang', '--target=wasm32-unknown-unknown', '-O1', '-fno-inline', '-nostdlib', '-Wl,--no-entry', '-Wl,--allow-undefined', '-Wl,--emit-relocs', ...exported.map(name => `-Wl,--export=${name}`), '-o', 'out.wasm', ...Object.keys(files)],
    Object.fromEntries(Object.entries(files).map(([name, text]) => [name, Buffer.from(text, 'utf8')])),
    { stdout: () => {}, stderr: () => {} },
  );
  return built['out.wasm'];
}

const GAME = `
extern int gOutside;
static const int steps[2] = { 1, 2 };
static const char *const words[2] = { "one", "two" };
int gCount = 0;
int Task(void) { return 7; }
int Other(void) { return 9; }
static int (*const tasks[2])(void) = { Task, Other };
int Helper(int x) { return x * 3 + gCount; }
int First(int i) { return Helper(i) + steps[i & 1] + gOutside; }
int Second(int i) { return tasks[i & 1](); }
int Third(int i) { return words[i & 1][0]; }
`;

// the names of the functions of `after` that aren't made as they were in `before`
async function changed(before, after, places = PLACES) {
  const made = module => new Map(functionsOf(module, places).functions.map(each => [each.name, each.made]));
  const was = made(await linked({ 'game.c': before })), now = made(await linked({ 'game.c': after }));
  return [...now].filter(([name, text]) => was.get(name) !== text).map(([name]) => name).sort();
}
const instead = (from, to) => {
  assert.ok(GAME.includes(from), from);
  return GAME.replace(from, to);
};

test('a function is the same in two builds wherever the linker puts it and what it names', async () => {
  // a function and a value more, before all the rest, so every number the linker fills in is another one
  assert.deepEqual(await changed(GAME, instead('extern int gOutside;', 'extern int gOutside;\nint gMore[5] = { 1, 2, 3, 4, 5 };\n__attribute__((used)) int More(int i) { return gMore[i] ^ 3; }\n')), ['More']);
});

test('a function changes with its own code, not with that of one it calls, which is another function that runs', async () => {
  assert.deepEqual(await changed(GAME, instead('x * 3', 'x * 5')), ['Helper']);
  assert.deepEqual(await changed(GAME, instead('return 7;', 'return 8;')), ['Task']);
});

test('a function changes with what the values it reads hold as the game starts, and with all those point to', async () => {
  assert.deepEqual(await changed(GAME, instead('{ 1, 2 }', '{ 1, 3 }')), ['First']);
  assert.deepEqual(await changed(GAME, instead('int gCount = 0;', 'int gCount = 4;')), ['Helper']);
  assert.deepEqual(await changed(GAME, instead('"two"', '"too"')), ['Third']);
  assert.deepEqual(await changed(GAME, instead('{ Task, Other }', '{ Other, Task }')), ['Second']);
});

test('a function changes with where the original has a value it names or a function it points to', async () => {
  const module = await linked({ 'game.c': GAME }), made = places => new Map(functionsOf(module, places).functions.map(each => [each.name, each.made]));
  const was = made(PLACES), moved = (places, now = made(places)) => [...now].filter(([name, text]) => was.get(name) !== text).map(([name]) => name);
  assert.deepEqual(moved({ ...PLACES, addressOf: () => 0x03000200 }), ['First']);
  assert.deepEqual(moved({ ...PLACES, codeOf: name => (name === 'Task' ? 0x08001041 : PLACES.codeOf(name)) }), ['Second']);
});

test('functions of one name in two files are told apart, and one of them changes alone', async () => {
  const file = (first, step) => `static int same(int x) { return x + ${step}; }\nint ${first}(int x) { return same(x); }\n`;
  const build = async step => functionsOf(await linked({ 'one.c': file('First', 1), 'two.c': file('Second', step), 'three.c': 'int Third(int x) { return x; }\n' })).functions;
  const was = await build(2), now = await build(5), names = list => list.map(each => each.name);
  assert.equal(new Set(names(was)).size, was.length);
  assert.equal(names(was).filter(name => name.startsWith('same ')).length, 2);
  // the one that changed has another name, so the function that calls it changed too, and the other file's didn't
  assert.equal(names(now).filter(name => names(was).includes(name) && name.startsWith('same ')).length, 1);
  const made = (list, name) => list.find(each => each.name === name).made;
  assert.equal(made(now, 'First'), made(was, 'First'));
  assert.notEqual(made(now, 'Second'), made(was, 'Second'));
});

test('what a module gives out is told, and which functions the page can call', async () => {
  const files = { 'game.c': GAME }, all = functionsOf(await linked(files), PLACES), fewer = functionsOf(await linked(files, ['First', 'Second']), PLACES);
  assert.deepEqual(all.functions.filter(each => each.given).map(each => each.name).sort(), ['First', 'Second', 'Third']);
  assert.notEqual(all.outside, fewer.outside);
  assert.equal(all.functions.find(each => each.name === 'Task').address, 0x08001001);
  assert.equal(all.functions.find(each => each.name === 'Helper').address, null);
});

test('a marked build plays the same and says which of its functions ran', async () => {
  const module = await linked({ 'game.c': GAME }), names = functionsOf(module, PLACES).functions.map(each => each.name);
  const start = async bytes => (await WebAssembly.instantiate(bytes, {})).instance.exports, plain = await start(module), marked = await start(markedModule(module));
  const ran = () => names.filter((_, at) => marked[`ran${at}`].value).sort();
  assert.equal(marked[`ran${names.length}`], undefined);
  assert.deepEqual(ran(), []);
  assert.equal(marked.First(3), plain.First(3));
  assert.deepEqual(ran(), ['First', 'Helper']);
  assert.equal(marked.Second(1), 9);
  assert.deepEqual(ran(), ['First', 'Helper', 'Other', 'Second']);
});

test('what a play stopped for want of is read from what the game threw', () => {
  assert.deepEqual(wantedBy('Error: The game called 0x0801234D, which has no code in it yet.'), { address: 0x0801234D });
  assert.deepEqual(wantedBy('Error: The game called sub_8012344, which has no code in it yet.'), { name: 'sub_8012344' });
  // the code that ran decides these alone, and another module may put other things where these looked
  assert.equal(wantedBy('Error: The game asked for a voice the kit doesn\'t have.'), null);
  assert.equal(wantedBy('RuntimeError: table index is out of bounds'), undefined);
  assert.equal(wantedBy('RangeError: Invalid typed array length: -4'), undefined);
});

test('a copy of a function in memory is the same function while no other\'s code starts as its does', () => {
  const cartridge = Buffer.from([1, 2, 3, 4, 5, 6, 7, 8, 1, 2, 3, 4, 9, 9, 9, 9]), bytesAt = (address, size) => cartridge.subarray(address - 0x08000000, address - 0x08000000 + size);
  const one = [0x08000000, 8], two = [0x08000004, 4], alike = [0x08000008, 4];
  assert.ok(sameCopies([one], [one], bytesAt));
  assert.ok(sameCopies([one], [one, two], bytesAt), 'one more, of other code');
  assert.ok(!sameCopies([one], [one, alike], bytesAt), 'one more, whose code is how the first one starts');
  assert.ok(!sameCopies([one, two], [one], bytesAt), 'one gone');
  assert.ok(!sameCopies([one], [[one[0], 4]], bytesAt), 'one of another length');
});

test('every tool a proof takes counts for a kept result, but for those that decide nothing of it', () => {
  const tools = toolsIn().map(file => file.slice(REPO.length).replaceAll('\\', '/').replace(/^\/?/, ''));
  for (const file of ['tools/prove.mjs', 'tools/prove-linked.mjs', 'tools/lib/in-page.js', 'tools/lib/in-page-linked.js', 'tools/lib/follow.mjs', 'tools/lib/played-before.mjs', 'tools/lib/wasm-functions.mjs', 'tools/lib/recording.mjs', 'tools/lib/sound.mjs', 'tools/gba/original.mjs']) assert.ok(tools.includes(file), file);
  assert.ok(!tools.includes('tools/lib/c.mjs'), 'the build is known by what it made');
  // those left out are named by hand, so each has to be there, or a file that moved would count again unseen
  const all = toolsIn(undefined, []);
  assert.ok(all.length > tools.length);
  for (const file of ['tools/lib/c.mjs', 'tools/lib/at-once.mjs', 'tools/lib/proofs.mjs', 'tools/readme.mjs', 'tools/notes.mjs']) assert.ok(all.includes(join(REPO, file)) && existsSync(join(REPO, file)), file);
});

test('the file behind a page\'s request is the one it\'s sent, and nothing hidden or outside', async () => {
  assert.equal(await fileServed('/kit/c/game.js'), join(REPO, 'kit', 'c', 'game.js'));
  assert.equal(await fileServed('/dreamports.js'), join(REPO, 'public', 'dreamports.js'));
  assert.equal(await fileServed('/kit/c/none.js'), null);
  assert.equal(await fileServed('/.git/config'), null);
  assert.equal(await fileServed('/../../etc/passwd'), null);
});

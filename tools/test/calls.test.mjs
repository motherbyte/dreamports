// Which functions call which (../lib/calls.mjs), what the PlayStation 2's code says of it (../ps2/calls.mjs), and a big
// game's tasks cut by it (../lib/part-functions.mjs, #2807).
import assert from 'node:assert/strict';
import { existsSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import test from 'node:test';
import { CALLS, circlesOf, formatCalls, MOST_IN_CIRCLE, parseCalls, readCalls, reachedFrom, turnsOf } from '../lib/calls.mjs';
import { atHand, leftOf, partGroups, waitsFor } from '../lib/part-functions.mjs';
import { REPO } from '../lib/paths.mjs';
import { hex, inBootProgram, readCodeMap, readOriginal } from '../lib/proof-files.mjs';
import { groupNamed, LEAST_IN_TASK, MOST_IN_TASK, smallGroups } from '../lib/proofs.mjs';
import { taskCloses } from '../lib/pull-request.mjs';
import { callsOf } from '../ps2/calls.mjs';
import { encode } from '../ps2/ee.mjs';
import { functionTaskText, functionTasks, standsText } from '../tasks.mjs';

const GAMES = join(REPO, 'games');
const line = (calls = [], why = null) => ({ calls, why });

test('a calls.json is read back as it was written, and one somebody changed is refused', () => {
  const functions = new Map([['00100000', line(['00100010', '00100020'], 'kernel')], ['00100010', line()], ['00100020', line(['00100020'])]]);
  const text = formatCalls({ original: 'a'.repeat(40), functions });
  assert.deepEqual(parseCalls(text), { original: 'a'.repeat(40), functions });
  for (const wrong of ['', '[]', text.replace('"kernel"', '"later"'), text.replace('["00100010",[]]', '["00100000",[]]'), text.replace('["00100010",[]]', '["10",[]]')]) {
    assert.throws(() => parseCalls(wrong), /isn't as npm run dp -- codemap --calls writes it/);
  }
});

test('a function\'s turn comes after those it calls, and one that stands on something missing has none', () => {
  const functions = new Map([
    ['a', line(['b', 'c'])], ['b', line(['c'])], ['c', line()], ['itself', line(['itself', 'c'])],
    ['locks', line([], 'kernel')], ['on the locks', line(['c', 'locks'])], ['further', line(['on the locks'])],
    ['stuck', line(['too'])], ['too', line(['stuck', 'locks'])], ['on nobody\'s', line(['unread'])],
  ]);
  assert.deepEqual([...turnsOf(functions)].sort(), [['a', 3], ['b', 2], ['c', 1], ['itself', 2]]);
  assert.deepEqual([...reachedFrom(['a'], functions)].sort(), ['b', 'c']);
});

test('a small circle of functions that call each other has one turn, and one too big for a task has none', () => {
  const around = (name, count, ...more) => Array.from({ length: count }, (_, i) => [`${name}${i}`, line([`${name}${(i + 1) % count}`, ...(i ? [] : more)])]);
  const functions = new Map([['above', line(['x1', 'c'])], ...around('x', 3, 'b'), ['b', line(['c'])], ['c', line()], ...around('y', 2, 'x2'), ...around('big', MOST_IN_CIRCLE + 1), ['on the big', line(['big3'])], ...around('whole', MOST_IN_CIRCLE)]);
  assert.deepEqual(circlesOf(functions).map(circle => circle.length), [3, 2, MOST_IN_CIRCLE + 1, MOST_IN_CIRCLE]);
  assert.deepEqual(circlesOf(functions)[0], ['x0', 'x1', 'x2']);
  const turns = turnsOf(functions);
  assert.deepEqual(['c', 'b', 'x0', 'x1', 'x2', 'y0', 'y1', 'above', 'whole0', 'big0', 'on the big'].map(each => turns.get(each)), [1, 2, 3, 3, 3, 4, 4, 4, 1, undefined, undefined]);
  // two circles that share a function are one, and a long line of calls is no trouble
  assert.deepEqual(circlesOf(new Map([['p', line(['q'])], ['q', line(['p', 'r'])], ['r', line(['q'])]])), [['p', 'q', 'r']]);
  const long = new Map(Array.from({ length: 50000 }, (_, i) => [`f${i}`, line(i ? [`f${i - 1}`] : ['f49999'])]));
  assert.equal(circlesOf(long)[0].length, 50000);
  assert.ok(MOST_IN_CIRCLE <= LEAST_IN_TASK);
});

test('a PlayStation 2 function\'s calls are read from its code, with what keeps it from a proof', () => {
  const at = 0x00100000, starts = new Map([[at, '00100000'], [0x00200000, '00200000'], [0x00300000, '00300000']]);
  const calls = (...code) => {
    const bytes = Buffer.alloc(code.length * 4);
    code.forEach((text, i) => bytes.writeUInt32LE(typeof text === 'number' ? text : encode(text, at + i * 4), i * 4));
    return callsOf({ address: at, size: bytes.length }, bytes, starts);
  };
  const back = ['jr $ra', 'nop'];
  assert.deepEqual(calls('addiu $v0, $zero, 1', ...back), line());
  // each once, in the code map's order, a jump that goes on to one with the calls, and none for its own branches
  assert.deepEqual(calls('jal 0x300000', 'nop', 'jal 0x300000', 'nop', 'beqz $v0, 0x100000', 'nop', 'j 0x200000', 'nop'), line(['00200000', '00300000']));
  assert.deepEqual(calls('jal 0x100000', 'nop', ...back), line(), 'one inside it is its own');
  // what the console's system is asked for, when the function check answers it: a system call by its number, 66 a
  // semaphore's and 60 one that sets the program's stack, interrupts, and a system register
  assert.equal(calls('syscall', ...back).why, 'kernel', 'with no number to go by');
  assert.equal(calls('addiu $v1, $zero, 66', 'syscall', ...back).why, null);
  assert.equal(calls('addiu $v1, $zero, -67', 'syscall', ...back).why, null, 'as an interrupt\'s own code makes it');
  assert.equal(calls('addiu $v1, $zero, 60', 'syscall', ...back).why, 'kernel');
  assert.equal(calls('addiu $v1, $zero, 66', 'addu $v1, $a0, $a1', 'syscall', ...back).why, 'kernel', 'a number worked out');
  assert.equal(calls('di', 'mfc0 $v0, $12', 'ei', ...back).why, null);
  assert.equal(calls('eret').why, 'kernel');
  assert.equal(calls('beqz $a0, 0x100000', 'mfc0 $v0, $12', ...back).why, 'kernel', 'one just after a branch, which the check doesn\'t see');
  // a call through a pointer, which the check answers, given a place on the function's own stack too, but not one given
  // as many arguments as the registers hold
  assert.equal(calls('jalr $v0', 'nop', ...back).why, null);
  assert.equal(calls('jalr $v0', 'addiu $a1, $sp, 16', ...back).why, null);
  assert.equal(calls('jalr $v0', 'addiu $t3, $zero, 1', ...back).why, 'pointer');
  assert.equal(calls('jr $v0', 'nop').why, 'pointer', 'a call that comes back to its caller');
  assert.equal(calls('sltiu $v1, $a0, 6', 'jr $v0', 'nop').why, null, 'a switch, which looks how far its table goes');
  assert.deepEqual(calls('jal 0x200010', 'nop', ...back), line([], 'outside'));
});

// a made-up big game: 600 functions, of which a part runs 300, each a word of the code map
const functions = Array.from({ length: 600 }, (_, i) => ({ key: hex(0x1000 + i * 0x100), address: 0x1000 + i * 0x100, size: 32 }));
const map = { console: 'ps2', functions }, key = i => functions[i].key;
const parts = [{ name: 'The logos' }, { name: 'The main menu' }, { name: 'A level' }];
const ran = new Map([['The logos', functions.slice(0, 300).map(f => f.key)], ['The main menu', functions.slice(300, 350).map(f => f.key)]]);
// of each ten, the first calls the second, which calls the third; the fourth asks the console's system, the fifth
// stands on it, and the sixth of the logos' calls one the logos don't run
const calls = new Map(functions.map((f, i) => [f.key, line([
  ...([0, 1].includes(i % 10) ? [key(i + 1)] : []), ...(i % 10 === 4 ? [key(i - 1)] : []), ...(i % 10 === 5 && i < 300 ? [key(599 - Math.floor(i / 10))] : []), ...(i === 7 ? [key(301)] : []),
], i % 10 === 3 ? 'kernel' : null)]));
const statesOf = (...proven) => new Map(functions.map(f => [f.key, { key: f.key, kind: proven.includes(f.key) ? 'memory' : null }]));
const small = groups => groups.filter(group => !group.part);

test('a big game\'s small tasks go by what calls what, so each stands only on those before it', () => {
  const groups = partGroups(parts, ran, map, calls), states = statesOf(), turns = turnsOf(calls);
  assert.deepEqual(small(groups).flatMap(group => group.functions.map(f => f.key)).sort(), functions.map(f => f.key), 'every function in one task');
  assert.ok(small(groups).every(group => group.functions.length >= LEAST_IN_TASK && group.functions.length <= MOST_IN_TASK));
  assert.deepEqual(partGroups([...parts], ran, { ...map }, calls).map(group => group.name), groups.map(group => group.name), 'the same every time');
  // finished one after another, every function that waits on nothing missing is proven, and no other
  let done = 0;
  for (let next; (next = small(groups).find(group => leftOf(group, states) && !waitsFor(group, states))); done++) for (const f of next.functions) states.get(f.key).kind = 'memory';
  assert.ok(done > 20);
  assert.deepEqual([...states.values()].filter(state => state.kind).map(state => state.key), functions.map(f => f.key).filter(each => turns.has(each)));
});

test('what a part\'s functions call and the part doesn\'t run is in its tasks, whichever part runs it later', () => {
  const groups = partGroups(parts, ran, map, calls), of = name => small(groups).filter(group => group.of === name).flatMap(group => group.functions.map(f => f.key));
  assert.equal(of('The logos').length, 300 + 24 + 2, 'of the thirty no part runs, those that can be proven, and two of the main menu\'s');
  assert.ok(of('The logos').includes(key(301)) && of('The logos').includes(key(302)) && !of('The main menu').includes(key(301)));
  assert.equal(small(groups).reduce((sum, group) => sum + (group.added ?? 0), 0), 26);
  assert.equal(groups.find(group => group.part && group.name === 'The logos').functions.length, 300, 'the part\'s own task is what it runs');
});

test('a circle comes whole in one task, which says so, wherever its functions sit in the code', () => {
  // every fortieth function calls the one twenty after it, which calls one of the other half, which calls the first
  const around = new Map(functions.map((f, i) => [f.key, line(i % 40 === 0 && i < 300 ? [key(i + 20)] : i % 40 === 20 && i < 300 ? [key(i + 301)] : i % 40 === 1 && i > 320 ? [key(i - 321)] : [])]));
  const circles = circlesOf(around), groups = partGroups(parts, ran, map, around);
  assert.equal(circles.length, 7);
  assert.deepEqual(circles[1], [key(40), key(60), key(361)]);
  for (const circle of circles) {
    const [task, ...others] = small(groups).filter(group => group.functions.some(f => circle.includes(f.key)));
    assert.deepEqual(others, []);
    assert.ok(task.circles.some(each => each[0] === circle[0]) && !waitsFor(task, statesOf()));
    assert.match(functionTaskText('made-up/c', task, statesOf()), new RegExp(`\`${circle[0]}\`, \`${circle[1]}\` and \`${circle[2]}\` call each other in a circle, so write all of them before you check any\\.`));
  }
  assert.deepEqual(small(groups).flatMap(group => group.functions.map(f => f.key)).sort(), functions.map(f => f.key), 'every function in one task');
  // whatever the circles' sizes and where they fall, none is cut in two, and no task is too big
  for (let size = 2; size <= MOST_IN_CIRCLE; size++) {
    for (let count = size; count <= 70; count++) {
      const list = functions.slice(0, count), together = f => { const at = list.indexOf(f); return at % (size + 1) ? 1 : Math.min(size, count - at); };
      const cut = smallGroups(map, list, { asGiven: true, together });
      assert.deepEqual(cut.flatMap(group => group.functions), list);
      const starts = new Set(cut.map(group => list.indexOf(group.functions[0])));
      for (let at = 0; at < count; at += size + 1) for (let i = at + 1; i < Math.min(at + size, count); i++) assert.ok(!starts.has(i), `${size} of ${count}`);
      assert.ok(cut.every(group => group.functions.length <= MOST_IN_TASK));
    }
  }
});

test('only a task that can be finished now is opened, and one that can\'t takes no place', () => {
  const groups = partGroups(parts, ran, map, calls), states = statesOf();
  const { wanted } = functionTasks(groups, states, [], 'c', 1000, new Set());
  assert.ok(small(wanted).length && small(wanted).every(group => !waitsFor(group, states)));
  assert.ok(small(wanted).length < small(groups).length);
  const stuck = small(groups).find(group => waitsFor(group, states)?.whys.size), open = [{ number: 1, title: `Task: ${stuck.name} in C`, state: 'open', assignees: [] }];
  assert.equal(small(functionTasks(groups, states, open, 'c', 5, new Set()).wanted).length, 5);
  assert.equal(atHand(groups, states)(stuck), false);
  // with every one that can be finished done, the rest are opened all the same, as what's missing comes first then
  const done = statesOf(...turnsOf(calls).keys());
  assert.equal(atHand(groups, done)(stuck), true);
  assert.equal(small(functionTasks(groups, done, [], 'c', 5, new Set()).wanted).length, 5);
  // and a game with no such file has its tasks as before
  const before = partGroups(parts, ran, map);
  assert.ok(before.every(group => !group.calls && !waitsFor(group, states)) && before.every(atHand(before, states)));
});

test('a task says whether it can be finished now, and what it waits for', () => {
  const groups = partGroups(parts, ran, map, calls), states = statesOf(), [first] = groups;
  const text = functionTaskText('made-up/c', first, states);
  assert.match(text, /: 20 functions the original runs in \*The logos\*, a part of the game, and in no part before it, those that call no other before those that call them\./);
  assert.match(text, /It can be finished now: every other function these call has its proof already\./);
  const stuck = small(groups).find(group => waitsFor(group, states)?.whys.size);
  assert.match(standsText('made-up/c', stuck, states), /^It can't be finished yet\. Of its own functions, `[0-9A-F]{8}` asks the console's own system .* `npm run dp -- proofs made-up\/c [0-9A-F]{8}` says how that stands now\.$/);
  assert.doesNotMatch(standsText('made-up/c', stuck, states, { all: true }), /`/);
});

test('a pull request closes the task as it\'s cut now', () => {
  const groups = partGroups(parts, ran, map, calls), [first] = groups;
  const known = { codeMap: map, parts, partFunctions: { parts: ran }, calls: { functions: calls }, proofs: { functions: new Map(first.functions.map(f => [f.key, {}])) } };
  assert.equal(taskCloses(`Task: ${first.name} in C`, known), true);
  assert.equal(taskCloses(`Task: ${groups[1].name} in C`, known), false);
  assert.equal(groupNamed(groups, `Task: ${first.name} in C`), first);
});

test('each game\'s calls.json is of its code map as it is now', () => {
  for (const game of readdirSync(GAMES)) {
    if (!existsSync(join(GAMES, game, 'proof', CALLS))) continue;
    const { original, functions: known } = readCalls(game), codeMap = readCodeMap(game), keys = new Set(codeMap.functions.map(f => f.key));
    const again = `games/${game}/proof/${CALLS} isn't of its code map as it is now: npm run dp -- codemap ${game} --calls writes it again.`;
    assert.equal(original, readOriginal(game).sha1, again);
    assert.deepEqual([...known.keys()], codeMap.functions.filter(inBootProgram).map(f => f.key), again);
    assert.ok([...known.values()].every(each => each.calls.every(call => keys.has(call))), again);
  }
});

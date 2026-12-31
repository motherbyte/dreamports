// An open task keeps the functions its issue lists, whatever the game's proof files say now (#3070).
// Run with: node --test tools/test/held.test.mjs

import test from 'node:test';
import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { heldIn, heldNoted, listedIn, noteHeld } from '../lib/held.mjs';
import { leftOf, partGroups, tasksOf } from '../lib/part-functions.mjs';
import { groupNamed } from '../lib/proofs.mjs';
import { functionTasks, functionTaskText } from '../tasks.mjs';
import { LOCAL } from '../lib/paths.mjs';

const key = i => (0x100000 + i * 16).toString(16).toUpperCase().padStart(8, '0');
const functions = Array.from({ length: 600 }, (_, i) => ({ key: key(i), address: 0x100000 + i * 16, size: 16 })), map = { console: 'ps2', functions };
const parts = [{ name: 'The logos' }, { name: 'The main menu' }, { name: 'A level' }];
const keys = (from, to, step = 1) => functions.slice(from, to).filter((_, i) => i % step === 0).map(f => f.key);
const ran = new Map([['The logos', keys(0, 300)], ['The main menu', keys(200, 500)]]);
const callsWith = missing => new Map(functions.map((f, i) => [f.key, { calls: i % 10 < 2 ? [key(i + 1)] : [], why: missing(i) ? 'kernel' : null }]));
const states = new Map(functions.map(f => [f.key, { key: f.key, kind: null, why: 'no twin' }]));
const issue = (number, group, more = {}) => ({ number, title: `Task: ${group.name} in C`, body: functionTaskText('made-up/c', group, states), state: 'open', assignees: [], ...more });
const all = groups => groups.filter(group => !group.divided).flatMap(group => group.functions.map(f => f.key));
const keysOf = group => group.functions.map(f => f.key);

test('an open task keeps its functions when the tools learn to check more, and no function is in two tasks', () => {
  const before = partGroups(parts, ran, map, callsWith(i => i % 3 === 0)), open = functionTasks(before, states, [], 'c', 12).wanted.filter(group => !group.part);
  assert.ok(open.length > 8);
  const held = heldIn(open.map((group, i) => issue(i + 1, group)));
  const calls = callsWith(i => i % 7 === 0), without = partGroups(parts, ran, map, calls), after = partGroups(parts, ran, map, calls, held);
  assert.ok(open.some(group => !without.some(each => keysOf(each).join() === keysOf(group).join())), 'cut again, some would have others');
  for (const group of open) {
    const now = groupNamed(after, `Task: ${group.name} in C`);
    assert.deepEqual([keysOf(now), now.of, Boolean(now.calls)], [keysOf(group), group.of, true]);
    assert.equal(groupNamed(after, group.first), now, 'by its first function too, as ready names it');
  }
  assert.deepEqual(all(after).sort(), functions.map(f => f.key), 'each function is in one task');
  const { wanted } = functionTasks(after, states, open.map((group, i) => issue(i + 1, group, { assignees: [{ login: 'ana' }] })), 'c', 30);
  assert.ok(wanted.length > 5 && !wanted.some(group => keysOf(group).some(each => open.some(mine => keysOf(mine).includes(each)))), 'and the next ones have none of them');
});

test('a task keeps its functions when a part gets its recording', () => {
  const [open] = partGroups(parts, ran, map).filter(group => !group.part && !group.of), held = heldIn([issue(1, open)]);
  const after = partGroups(parts, new Map([...ran, ['A level', keys(450, 600)]]), map, null, held);
  const now = groupNamed(after, open.name);
  assert.deepEqual([keysOf(now), now.of], [keysOf(open), 'A level'], 'and is the part\'s from then on');
  assert.deepEqual(all(after).sort(), functions.map(f => f.key));
});

test('a version whose tasks go by address keeps the open ones when its code map finds more functions', () => {
  const cut = held => tasksOf('made-up/c', map, { parts: [], kept: null, calls: null, held });
  const before = cut([]), open = before[3], held = heldIn([issue(1, open)]);
  const found = { ...map, functions: [...functions.slice(0, 5), { key: '00100058', address: 0x100058, size: 8 }, ...functions.slice(5)] };
  const after = tasksOf('made-up/c', found, { parts: [], kept: null, calls: null, held });
  assert.notDeepEqual(keysOf(tasksOf('made-up/c', found, { parts: [], kept: null, calls: null })[3]), keysOf(open));
  assert.deepEqual(keysOf(groupNamed(after, open.name)), keysOf(open));
  assert.deepEqual(all(after).sort(), found.functions.map(f => f.key).sort());
  assert.deepEqual(cut([]), before);
});

test('what two parts both run is one person\'s, whoever recorded theirs first', () => {
  // ana has the logos and ben the main menu, neither recorded yet, and each records in a folder of their own
  const few = { console: 'gba', functions: functions.slice(0, 60) }, theirs = new Map([['The main menu', keys(10, 40)]]), hers = new Map([['The logos', keys(0, 30)]]);
  const [, menu] = partGroups(parts, theirs, few), said = [issue(1, { name: 'The logos', part: true, functions: [] }, { assignees: [{ login: 'ana' }] }), issue(2, menu, { assignees: [{ login: 'ben' }] })];
  const held = heldIn(said);
  assert.deepEqual(held.map(task => [task.name, task.keys.length]), [['The main menu', 30]]);
  assert.deepEqual(keysOf(partGroups(parts, hers, few, null, held)[0]), keys(0, 10), 'hers has what his doesn\'t');
  // with both recordings in, each keeps their own
  const [logos, his] = partGroups(parts, new Map([...hers, ...theirs]), few, null, held);
  assert.deepEqual([keysOf(logos), keysOf(his)], [keys(0, 10), keys(10, 40)]);
  // and a function of an open task that a part turns out to run stays in the task, and in no other
  const small = partGroups([parts[0]], hers, few), last = small.at(-1), after = partGroups([parts[0]], new Map([['The logos', keys(0, 58)]]), few, null, heldIn([issue(3, last)]));
  assert.deepEqual([keysOf(groupNamed(after, last.name)), all(after).sort()], [keysOf(last), few.functions.map(f => f.key)]);
  // a part nobody has holds nothing, so the parts go in their order
  assert.deepEqual(heldIn([{ ...said[1], assignees: [] }]), []);
});

test('a task\'s list is read as tasks writes it, and nothing else in an issue is taken for one', () => {
  const group = { name: 'Functions 00100000 to 00100010', first: key(0), functions: [functions[0], { ...functions[1], key: '00000120@SOUND.IRX', name: 'Play' }] };
  const body = functionTaskText('made-up/c', group, new Map([[key(0), { kind: 'bytes', twin: { name: 'a_00100000', file: 'src/a.c' } }]]));
  assert.deepEqual(listedIn(body), [key(0), '00000120@SOUND.IRX']);
  assert.deepEqual(listedIn(`- \`${key(3)}\`: never played, 20 instructions and branch ways\nThese call \`${key(4)}\`.`), []);
  assert.deepEqual(listedIn(null), []);
  const [first, second] = heldIn([issue(9, group), { ...issue(4, { ...group, name: 'Functions 00000120 to 00100000', functions: [functions[0]] }) }, { ...issue(5, group), state: 'closed' }]);
  assert.deepEqual([first.number, first.keys, second.number, second.keys], [4, [key(0)], 9, ['00000120@SOUND.IRX']], 'where two list one, it\'s the first opened\'s');
  // one left with none is nobody's to be handed
  const [gone] = partGroups(parts, new Map(), map, null, [{ number: 9, name: 'Functions 00100000 to 00100010', part: false, keys: [] }]).filter(group => !group.part);
  assert.equal(leftOf(gone, states), null);
});

test('the tools that don\'t ask the forge go by the note', () => {
  mkdirSync(join(LOCAL, 'tmp'), { recursive: true });
  const dir = mkdtempSync(join(LOCAL, 'tmp', 'held-')), held = [{ number: 1, name: 'Functions 00100000 to 00100010', part: false, keys: [key(0)] }];
  try {
    assert.deepEqual(heldNoted('made-up/c', dir), []);
    noteHeld('made-up/c', held, dir);
    assert.deepEqual([heldNoted('made-up/c', dir), heldNoted('made-up', dir)], [held, []]);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

// A game's parts as the tasks of a version made a function at a time (lib/part-functions.mjs, #1871).

import { test } from 'node:test';
import { strict as assert } from 'node:assert';
import { BIGGEST_PART, formatPartFunctions, leftOf, parsePartFunctions, partGroups, partsRanIn, waitsOnTasks } from '../lib/part-functions.mjs';
import { finderOf } from '../lib/played.mjs';
import { aloneLines } from '../proofs.mjs';
import { PROVEN_TOO } from '../lib/held.mjs';
import { groupNamed, LEAST_IN_TASK, MOST_IN_TASK, smallGroups } from '../lib/proofs.mjs';
import { functionTasks, functionTaskText, homesOf, PART_LISTS, partTaskText } from '../tasks.mjs';
import { field } from '../lib/claims.mjs';

const SHA1 = 'a'.repeat(40);
const hex = n => n.toString(16).toUpperCase().padStart(8, '0');
// a made-up cartridge: forty functions of 16 bytes, one after another, the first two its start, which no proof reaches
const functions = [{ key: '08000000', address: 0x08000000, size: 4 }, { key: '080000C0', address: 0x080000C0, size: 60 },
  ...Array.from({ length: 40 }, (_, i) => ({ key: hex(0x08000100 + i * 16), address: 0x08000100 + i * 16, size: 16 }))];
const codeMap = { console: 'gba', functions };
const key = i => functions[i + 2].key;
const parts = [{ name: 'The logos' }, { name: 'The main menu' }, { name: 'A level in C' }];
const proven = keys => new Map(functions.map(f => [f.key, { key: f.key, kind: keys.includes(f.key) ? 'bytes' : null }]));

test('a part has the functions it runs that no part before it has, and never the cartridge\'s start', () => {
  const ran = new Map([['The logos', ['08000000', '080000C0', key(0), key(1), key(2)]], ['The main menu', [key(1), key(2), key(3), key(4)]]]);
  const groups = partGroups(parts, ran, codeMap);
  assert.deepEqual(groups.map(group => [group.name, group.recorded, group.first, group.functions.map(f => f.key)]), [
    ['The logos', true, key(0), [key(0), key(1), key(2)]],
    ['The main menu', true, key(3), [key(3), key(4)]],
    ['A level in C', false, null, []],
  ]);
  assert.ok(groups.every(group => group.part));
});

test('once every part has its functions, what no part runs comes after, in groups by address', () => {
  const ran = new Map([['The logos', [key(0)]], ['The main menu', [key(1)]], ['A level in C', [key(39)]]]);
  const groups = partGroups(parts, ran, codeMap);
  const after = groups.slice(3);
  assert.equal(groups.length > 3 && after.every(group => !group.part && /^Functions? /.test(group.name)), true);
  assert.deepEqual(after.flatMap(group => group.functions.map(f => f.key)), Array.from({ length: 37 }, (_, i) => key(i + 2)));
  // a function the code map no longer has, or a part parts.json no longer lists, is left out
  assert.deepEqual(partGroups(parts.slice(0, 1), new Map([['The logos', ['0BADF00D', key(0)]], ['Gone', [key(5)]]]), codeMap)[0].functions.map(f => f.key), [key(0)]);
});

test('a part is done with its recording, each function\'s proof, and its frames the same', () => {
  const ran = new Map([['The logos', [key(0), key(1)]]]);
  const [logos, menu] = partGroups(parts, ran, codeMap);
  assert.equal(leftOf(menu, proven([])), 'recording');
  assert.equal(leftOf(logos, proven([key(0)])), 'functions');
  assert.equal(leftOf(logos, proven([key(0), key(1)])), null, 'where nobody asked of its frames');
  assert.equal(leftOf(logos, proven([key(0), key(1)]), new Set()), 'frames');
  assert.equal(leftOf(logos, proven([key(0), key(1)]), new Set(['The logos'])), null);
  // a group of functions has only its proofs
  assert.equal(leftOf({ name: 'Functions', functions: [functions[2]] }, proven([]), new Set()), 'functions');
  assert.equal(leftOf({ name: 'Functions', functions: [functions[2]] }, proven([key(0)]), new Set()), null);
});

test('each part with something left gets a task, by its own name, and an open one is found again', () => {
  const ran = new Map([['The logos', [key(0), key(1)]], ['The main menu', [key(2)]]]);
  const groups = partGroups(parts, ran, codeMap), states = proven([key(0), key(1)]);
  // the logos' functions are proven and its frames aren't the same yet; the level has no recording
  assert.deepEqual(functionTasks(groups, states, [], 'c', 20, new Set()).wanted.map(group => group.name), ['The logos', 'The main menu', 'A level in C']);
  assert.deepEqual(functionTasks(groups, states, [], 'c', 20, new Set(['The logos'])).wanted.map(group => group.name), ['The main menu', 'A level in C']);
  const open = [{ title: 'Task: The main menu in C', state: 'open' }, { title: 'Task: A level in C in C', state: 'open' }];
  const found = functionTasks(groups, states, open, 'c', 20, new Set());
  assert.deepEqual([found.open.map(group => group.name), found.wanted.map(group => group.name)], [['The main menu', 'A level in C'], ['The logos']]);
  // by its name, with its language or without, and by the address of one of its functions
  assert.equal(groupNamed(groups, 'Task: A level in C in C').name, 'A level in C');
  assert.equal(groupNamed(groups, 'a level in c').name, 'A level in C');
  assert.equal(groupNamed(groups, 'The main menu').name, 'The main menu');
  assert.equal(groupNamed(groups, `0x${key(2)}`).name, 'The main menu');
});

test('a part\'s task lists what\'s left of it, and one with no recording says where it starts', () => {
  const many = Array.from({ length: 40 }, (_, i) => key(i));
  const [logos, menu] = partGroups(parts, new Map([['The logos', many]]), codeMap);
  const text = partTaskText('made-up/c', logos, proven([key(0)]));
  assert.equal(field(text, 'Game folder'), 'made-up');
  assert.match(field(text, 'What it is'), /runs 40 functions in it that no part before it runs, from its recording, and 39 have no proof yet/);
  assert.equal(text.includes(`- \`${key(0)}\``), false, 'a proven one has no line of its own');
  assert.ok(text.includes(`${PROVEN_TOO}\`${key(0)}\`.`), 'and is named as the task\'s all the same');
  assert.equal(text.includes(`\`${key(39)}\``), true);
  assert.match(field(text, 'Done when'), /ready made-up\/c --task "The logos"` says each .* and the part is proven/);
  assert.match(text, /- \[ \] I'm taking this task myself\./);
  const none = partTaskText('made-up/c', menu, proven([]));
  assert.match(field(none, 'What it is'), /no recording of the original yet, which is where its task starts/);
  assert.ok(PART_LISTS >= BIGGEST_PART, 'every one is listed');
});

test('the file is a part to a line, each part\'s functions in order, and only as prove writes it', () => {
  const text = formatPartFunctions({ original: SHA1, parts: new Map([['The main menu', [key(3), key(1), key(1)]], ['The logos', [key(0)]]]) }, ['The logos', 'The main menu', 'A level in C']);
  assert.deepEqual(Object.entries(JSON.parse(text).parts), [['The logos', [key(0)]], ['The main menu', [key(1), key(3)]]]);
  assert.deepEqual([...parsePartFunctions(text).parts.keys()], ['The logos', 'The main menu']);
  assert.equal(text.split('\n').length, 9);
  for (const wrong of ['[]', '{}', `{"original":"${SHA1}","parts":[]}`, `{"original":"${SHA1}","parts":{"The logos":["${key(1)}","${key(0)}"]}}`, `{"original":"${SHA1}","parts":{"The logos":["words here"]}}`]) {
    assert.throws(() => parsePartFunctions(wrong), /isn't as npm run dp -- prove writes it/, wrong);
  }
  // a PlayStation 2's functions of another program, and a vector unit's
  assert.ok(parsePartFunctions(`{"original":"${SHA1}","parts":{"The logos":["00000000@IOPRP254.IMG:CDVDFSV","00100008","003599B8~vu"]}}`));
});

test('on a PlayStation 2 disc a part\'s functions go a program at a time, the one it boots first, each in its own order', () => {
  // the program the disc boots, a module for its second processor, another program for the EE and two vector unit
  // programs, one in the boot program and one in a file of data, as ps2/functions.mjs keys them
  const keys = ['00100000', '00100040', '00100080', '00000000@SOUND.IRX', '00000120@SOUND.IRX', '00000090@IOPRP254.IMG:CDVDFSV', '00300000@OTHER.ELF', '00100400~vu', '00000048@DATA/MODELS.BIN~vu'];
  const disc = { console: 'ps2', functions: keys.map(key => ({ key, address: parseInt(key, 16), size: 16, ...(/@(.+?)(~vu)?$/.exec(key) ? { program: /@(.+?)(~vu)?$/.exec(key)[1] } : {}), ...(key.endsWith('~vu') ? { vu: true } : {}) })) };
  // as prove writes a part's line: every key in the order text sorts them, which is no program's order
  const first = ['00000120@SOUND.IRX', '00100000', '00100080', '00100400~vu'].sort();
  const second = [...keys].sort();
  const text = formatPartFunctions({ original: SHA1, parts: new Map([['A menu', first], ['A level', second]]) });
  const read = parsePartFunctions(text);
  assert.deepEqual([...read.parts.get('A menu')], first, 'each kind of key is read back as it was written');
  const groups = partGroups([{ name: 'A menu' }, { name: 'A level' }], read.parts, disc);
  assert.deepEqual(groups[0].functions.map(f => f.key), ['00100000', '00100080', '00000120@SOUND.IRX', '00100400~vu']);
  assert.equal(groups[0].first, '00100000');
  // the second part has what the first hasn't, in the order a group of functions has them (groupsOf): the boot
  // program's, then each other program's by its name, a vector unit's program in a file among them
  assert.deepEqual(groups[1].functions.map(f => f.key), ['00100040', '00000048@DATA/MODELS.BIN~vu', '00000090@IOPRP254.IMG:CDVDFSV', '00300000@OTHER.ELF', '00000000@SOUND.IRX']);
  // what no part runs comes after, a program at a time too: none here, as the two parts run them all
  assert.equal(groups.length, 2);
  // a part is named by any of its functions' keys' addresses
  assert.equal(groupNamed(groups, '0x00100040').name, 'A level');
});

test('a recording that links several consoles gives each of its parts the functions that started in its frames and the frame after', () => {
  // what ran, as the linked program writes it: an instruction's address, +1 for Thumb, its bytes, 0 for "it ran", and
  // the first and last frame of a stretch of frames that each had it
  const ran = (address, from, to) => [address + 1, 0x4770, 0, from, to];
  const at = i => functions[i + 2].address;
  const records = Uint32Array.from([
    ...ran(at(0), 0, 0),          // once, as the game starts
    ...ran(at(1), 0, 59),         // every frame
    ...ran(at(2), 10, 12),        // in the first part alone
    ...ran(at(3), 20, 20),        // the frame after the first part's last
    ...ran(at(4), 21, 21),        // and the one after that, which is the second part's alone
    ...ran(at(5) + 4, 5, 30),     // an instruction inside a function that started before the recording: it never starts
    ...ran(at(6), 41, 41),        // the frame after the second part's last
    ...ran(at(7), 42, 59),        // after every part
  ]);
  const find = finderOf(codeMap, () => Buffer.alloc(4), new Map());
  const found = partsRanIn([{ name: 'The logos', frames: [0, 19] }, { name: 'The main menu', frames: [20, 40] }], 60, codeMap, records, find);
  assert.deepEqual(found, [['The logos', [key(0), key(1), key(2), key(3)]], ['The main menu', [key(1), key(3), key(4), key(6)]]]);
  // and prove keeps them as it keeps a one-console recording's
  assert.deepEqual(Object.keys(JSON.parse(formatPartFunctions({ original: SHA1, parts: new Map(found) })).parts), ['The logos', 'The main menu']);
});

test('a part\'s task says what its list leaves out, and a function no task has yet says where it stands', () => {
  const ran = new Map([['The logos', [key(0), key(1)]]]);
  const groups = partGroups(parts, ran, codeMap), states = proven([key(0)]);
  assert.match(field(partTaskText('made-up/c', groups[0], states), 'What it is'), /A function its code only names, as an address it keeps or hands on, or calls on a path the recording never takes, isn't in it: .* `npm run dp -- proofs made-up\/c <address>` says where any function stands\./);
  // by its address, a function of a part is its task's, and one no recording runs so far is said to be in none yet
  assert.equal(aloneLines('made-up/c', `0x${key(1)}`, codeMap, states, groups), null);
  const alone = aloneLines('made-up/c', `0x${key(7)}`, codeMap, states, groups);
  assert.match(alone[0], new RegExp(`^0x${key(7)} of made-up/c is in no task yet, as no part's recording runs it so far, and 2 parts of the game have no recording of the original yet\.`));
  assert.match(alone[1], new RegExp(`0x${key(7)} +16 bytes  `));
  assert.match(alone.at(-1), /Its twin can be written and proven now all the same/);
  // the cartridge's start is in no task either, and for another reason
  const withStart = new Map([...states, ['080000C0', { key: '080000C0', kind: null, beyond: 'start', why: 'no twin' }]]);
  assert.match(aloneLines('made-up/c', '080000C0', codeMap, withStart, groups)[0], /is in no task yet, which neither proof reaches yet:/);
  // once every part has its list, it's in a group by address, and that group answers for it
  const all = partGroups(parts, new Map([['The logos', [key(0)]], ['The main menu', [key(1)]], ['A level in C', [key(2)]]]), codeMap);
  assert.equal(aloneLines('made-up/c', `0x${key(7)}`, codeMap, states, all), null);
  assert.match(groupNamed(all, `0x${key(7)}`).name, /^Functions /);
});

test('tasks says where each kind of task goes: a part\'s under the version\'s issue, a group of functions under its stretch\'s', () => {
  const part = { part: true }, group = {};
  assert.equal(homesOf([part], '#900', 'the stretches'), '#900');
  assert.equal(homesOf([group], '#900', 'the stretches'), 'the stretches');
  assert.equal(homesOf([part, group], '#900', 'the stretches'), '#900 for the game\'s parts, and the stretches for the groups of functions');
});

// a made-up PlayStation 2 disc of a big game (#2784): 600 functions of the program it boots, then two of its modules
const big = (() => {
  const of = (count, size, program) => Array.from({ length: count }, (_, i) => ({ key: `${hex(0x1000 + i * 0x100)}${program ? `@${program}` : ''}`, address: 0x1000 + i * 0x100, size, ...(program ? { program } : {}) }));
  return { console: 'ps2', functions: [...of(600, 32), ...of(34, 32, 'PAD.IRX'), ...of(4, 32, 'SOUND.IRX')] };
})();
const inBig = keys => new Map(big.functions.map(f => [f.key, { key: f.key, kind: keys.includes(f.key) ? 'memory' : null }]));
const keysOf = groups => groups.flatMap(group => group.functions.map(f => f.key));

test('a long list of functions is cut into tasks of 10 to 20, in the code map\'s order and always the same', () => {
  for (const count of [1, 9, 10, 20, 21, 29, 30, 41, 599, 600, 612, 638]) {
    const list = big.functions.slice(0, count), groups = smallGroups(big, list);
    assert.deepEqual(keysOf(groups), list.map(f => f.key), 'every function once, in order');
    assert.ok(groups.every(group => group.functions.length <= MOST_IN_TASK && (count < LEAST_IN_TASK || group.functions.length >= LEAST_IN_TASK)), `${count}: ${groups.map(group => group.functions.length)}`);
    // whatever order the list is in
    assert.deepEqual(smallGroups(big, [...list].reverse()), groups);
  }
  // one with enough functions ends at two kilobytes, and where its program does
  const heavy = { console: 'gba', functions: Array.from({ length: 40 }, (_, i) => ({ key: hex(0x08000000 + i * 256), address: 0x08000000 + i * 256, size: 256 })) };
  assert.deepEqual(smallGroups(heavy, heavy.functions).map(group => group.functions.length), [10, 10, 10, 10]);
  assert.deepEqual(smallGroups(big, big.functions.slice(585, 634)).map(group => group.functions.length), [15, 20, 14]);
  assert.deepEqual(smallGroups(big, []), []);
});

test('a big game\'s parts come in small tasks that name them, each before its part\'s own, and nothing waits for a recording', () => {
  const all = big.functions.map(f => f.key), ran = new Map([['The logos', all.slice(0, 300)], ['The main menu', [...all.slice(200, 315), ...all.slice(600, 610)]]]);
  const groups = partGroups(parts, ran, big);
  const of = name => groups.filter(group => group.of === name);
  const at = name => groups.findIndex(group => group.part && group.name === name);
  assert.deepEqual(keysOf(of('The logos')), all.slice(0, 300));
  assert.deepEqual(keysOf(of('The main menu')), [...all.slice(300, 315), ...all.slice(600, 610)], 'what the part before has isn\'t in it');
  assert.ok(of('The logos').every(group => groups.indexOf(group) < at('The logos')) && at('The logos') < groups.indexOf(of('The main menu')[0]) && at('The main menu') < at('A level in C'));
  // what no recorded part runs is there already, though the level has no recording, and every function is in one task
  const rest = groups.slice(at('A level in C') + 1);
  assert.ok(rest.length && rest.every(group => !group.part && !group.of));
  assert.deepEqual(keysOf(groups.filter(group => !group.part)).sort(), [...all].sort());
  // a part with a task's worth or less keeps its functions in its own
  const few = partGroups(parts, new Map([['The logos', all.slice(0, 300)], ['The main menu', all.slice(300, 320)]]), big).find(group => group.name === 'The main menu');
  assert.deepEqual([few.divided, few.functions.length], [undefined, 20]);
  // and a game with no part so big has them as before
  const small = partGroups(parts, new Map([['The logos', all.slice(0, BIGGEST_PART)], ['The main menu', all.slice(300, 400)]]), big);
  assert.deepEqual(small.map(group => [group.name, group.functions.length]), [['The logos', BIGGEST_PART], ['The main menu', 100], ['A level in C', 0]]);
});

test('a big part\'s own task waits for its functions\' and takes none of their places', () => {
  const all = big.functions.map(f => f.key), groups = partGroups(parts, new Map([['The logos', all.slice(0, 300)]]), big);
  const logos = groups.find(group => group.name === 'The logos'), wanted = (states, open, most = 3) => functionTasks(groups, states, open, 'c', most, new Set()).wanted;
  const task = (group, number, assignees = []) => ({ number, title: `Task: ${group.name} in C`, state: 'open', assignees });
  assert.equal(waitsOnTasks(logos, inBig([])), true);
  assert.deepEqual(wanted(inBig([]), []).map(group => group.of), ['The logos', 'The logos', 'The logos']);
  // the open tasks of parts, free or not, leave room for as many of functions
  const own = groups.filter(group => group.part).map((group, i) => task(group, i + 1));
  assert.equal(wanted(inBig([]), own).length, 3);
  assert.equal(wanted(inBig([]), [...own, task(groups[0], 9)]).length, 2);
  assert.equal(wanted(inBig([]), [...own, task(groups[0], 9, [{ login: 'sam' }])]).length, 3);
  // with each function proven, what's left is the part's frames
  const done = inBig(all.slice(0, 300));
  assert.equal(waitsOnTasks(logos, done), false);
  assert.equal(wanted(done, [])[0], logos);
});

test('a small task is found by its name, by any of its functions, and by a module\'s', () => {
  const all = big.functions.map(f => f.key), groups = partGroups(parts, new Map([['The logos', all.slice(0, 634)]]), big);
  const pad = groups.find(group => group.first.endsWith('@PAD.IRX'));
  assert.equal(groupNamed(groups, `Task: ${pad.name} in C`), pad);
  assert.equal(groupNamed(groups, pad.first), pad, 'as ready --task and proofs are given it');
  assert.equal(groupNamed(groups, pad.functions[3].key.toLowerCase()), pad);
  // its end moved since its task was opened, and the boot program's function at the same address isn't it
  assert.equal(groupNamed(groups, `Task: Functions ${pad.first} to 00009900@PAD.IRX in C`), pad);
  assert.equal(groupNamed(groups, `0x${all[3]}`), groups[0], 'the task and not the whole part');
  assert.equal(groupNamed(groups, '00001000@GONE.IRX'), null);
  assert.equal(groupNamed(groups, 'The logos').part, true);
});

test('a small task names its part, and the part\'s own says its functions are in tasks of their own', () => {
  const all = big.functions.map(f => f.key), groups = partGroups(parts, new Map([['The logos', all.slice(0, 300)]]), big), states = inBig([all[0]]);
  const what = field(functionTaskText('made-up/c', groups[0], states), 'What it is');
  assert.match(what, /: 20 functions the original runs in \*The logos\*, a part of the game, and in no part before it, in the order of the game's code map\./);
  assert.match(field(functionTaskText('made-up/c', groups.at(-1), states), 'What it is'), /functions of the original that sit together in its code, from the game's code map\./);
  const own = partTaskText('made-up/c', groups.find(group => group.divided), states);
  assert.match(field(own, 'What it is'), /runs 300 functions in it .* 299 have no proof yet\. They come in tasks of their own, of 10 to 20 functions each/);
  assert.doesNotMatch(own, /^- `0/m, 'it lists none of them');
  assert.match(field(own, 'Done when'), /--task "The logos"/);
});

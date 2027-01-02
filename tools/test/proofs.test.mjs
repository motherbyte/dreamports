// A version's proofs, function by function (../lib/proofs.mjs): what a proof is a proof of, when it goes stale, what
// can't be kept as proven, and the tasks a version made a function at a time has (../tasks.mjs), all on a made-up
// program in a folder of its own.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { codeOf, twinsIn } from '../gba/match.mjs';
import { parseCodeMap } from '../lib/proof-files.mjs';
import { beyondProof, countsOf, formatProofs, groupNamed, groupsOf, markOf, marksIn, parseProofs, stateOf, stateText, withProofs } from '../lib/proofs.mjs';
import { twinBuiltMarks } from '../lib/wasm-functions.mjs';
import { loadClang } from '../lib/clang.mjs';
import { functionTaskText, functionTasks } from '../tasks.mjs';
import { whatToTake } from '../lib/take.mjs';
import { whatCanStart } from '../../src/lib/pieces.mjs';
import { field } from '../lib/claims.mjs';
import { afterRun, runsBefore } from '../lib/twin-runs.mjs';

const HEADER = '#define FLOOR 100\nextern int gY;\n';
const PROGRAM = [
  '#include "game.h"',
  '',
  '/** Fall, 0x08000200: the ball a frame further down. */',
  'void Fall(void) {',
  '  if (gY > FLOOR) gY = FLOOR; // stopped at the floor',
  '}',
  '',
  '/** Step, 0x08000240: a step on. */',
  'void Step(void) { gY += 3; }',
  '',
  '/** Skip, 0x08000260: far on. */',
  'void Skip(void) { gY += 100; }',
  '',
].join('\n');
const codeMap = { ...parseCodeMap({ original: 'abc', functions: [['08000200', 40], ['08000240', 12, 'StepOn'], ['08000260', 12], ['08000300', 20], ['03000100/0011223344556677', 16]] }), console: 'gba' };
const ORIGINAL = new Map(codeMap.functions.map(f => [f.key, `bytes of ${f.key}`]));

// a version's folder with the program in it, and what reads it as the tools do
function version(program = PROGRAM, header = HEADER) {
  const folder = mkdtempSync(join(tmpdir(), 'dp-proofs-'));
  mkdirSync(join(folder, 'src'));
  writeFileSync(join(folder, 'src', 'game.h'), header);
  writeFileSync(join(folder, 'src', 'game.c'), program);
  const files = [join(folder, 'src', 'game.c')];
  return { folder, files, twinsOf: new Map(files.map(file => [file, twinsIn(readFileSync(file, 'utf8'))])) };
}
const marksOf = (program, header, map = codeMap) => {
  const made = version(program, header);
  try {
    return marksIn(map, made);
  } finally {
    rmSync(made.folder, { recursive: true, force: true });
  }
};
const mark = (bytes = ORIGINAL) => f => markOf(bytes.get(f.key));
// the lines `match` would keep of the program as it is: Fall and Step by the same bytes
const proven = (marks = marksOf()) => withProofs(new Map(), { kind: 'bytes', proven: [{ key: '08000200' }, { key: '08000240' }], functions: codeMap.functions, marks, stopped: new Set(), mark: mark() }).functions;
const states = options => new Map(stateOf('made-up/c', { codeMap, stopped: new Set(), mark: mark(), marks: marksOf(), ...options }).map(state => [state.key, state]));

// the same functions, each starting where the one before ends, as those of one routine do
const together = { ...codeMap, functions: codeMap.functions.map(f => ({ ...f, size: { '08000200': 64, '08000240': 32 }[f.key] ?? f.size })) };

test('a twin of a run is the twin of each function of it, with one mark', () => {
  const marks = marksOf(PROGRAM.replace('/** Fall, 0x08000200: the ball a frame further down. */', '/** Fall, 0x08000200 to 0x08000260: the ball a frame further down, as one routine. */').replace(/\/\*\* Step[^\n]*\n[^\n]*\n\n\/\*\* Skip[^\n]*\n[^\n]*\n/, ''), undefined, together);
  assert.deepEqual([...marks.keys()], ['08000200', '08000240', '08000260']);
  assert.ok([...marks.values()].every(each => each.name === 'Fall' && each.mark === marks.get('08000200').mark));
});

test('two addresses in a comment that are no run of the twin\'s own take no other function\'s proof', () => {
  const said = words => marksOf(PROGRAM.replace('/** Fall, 0x08000200: the ball a frame further down. */', `/** Fall, 0x08000200${words}. */`), undefined, together);
  const names = marks => [...marks].map(([key, { name }]) => [key, name]);
  const each = [['08000200', 'Fall'], ['08000240', 'Step'], ['08000260', 'Skip']];
  assert.deepEqual(names(said(': the ball a frame further down')), each);
  // two values past them all, as the comment that moved 25 files of proofs had (#2910)
  assert.deepEqual(said(': what 0x08000400 to 0x08000410 hold, copied'), said(': the ball a frame further down'));
  // a run from its own function to where none starts, or over a gap, is one neither check compares
  assert.deepEqual(names(said(' to 0x08000270: all of it')), each);
  assert.deepEqual(names(said(' to 0x08000300: all of it')), each);
  // and a run that is one still is
  assert.deepEqual(names(said(' to 0x08000240: both')), [['08000200', 'Fall'], ['08000240', 'Fall'], ['08000260', 'Skip']]);
});

test('how a hand-written routine takes and gives in registers is part of its twin\'s mark, as the rest of its comment isn\'t', () => {
  const plain = marksOf(), said = marksOf(PROGRAM.replace('/** Step, 0x08000240: a step on. */', '/** Step, 0x08000240: a step on, dp:registers r3 = (Step(), r3) */'));
  const other = marksOf(PROGRAM.replace('/** Step, 0x08000240: a step on. */', '/** Step, 0x08000240: a step on, dp:registers r2 = (Step(), r2) */'));
  assert.notEqual(said.get('08000240').mark, plain.get('08000240').mark);
  assert.notEqual(other.get('08000240').mark, said.get('08000240').mark);
  assert.equal(said.get('08000200').mark, plain.get('08000200').mark);
});

test('a twin that gives its routine\'s length is the twin of each function of the run it covers, and of its first alone when the length ends in a function', () => {
  const run = length => marksOf(PROGRAM.replace('/** Fall, 0x08000200: the ball a frame further down. */', `/** Fall, 0x08000200, dp:run ${length}: the ball a frame further down, as one routine. */`).replace(/\/\*\* Step[^\n]*\n[^\n]*\n\n\/\*\* Skip[^\n]*\n[^\n]*\n/, ''), undefined, together);
  assert.deepEqual([...run(0x6C).keys()], ['08000200', '08000240', '08000260']);
  assert.deepEqual([...run(0x60).keys()], ['08000200', '08000240']);
  assert.deepEqual([...run(0x50).keys()], ['08000200']);
});

test('a twin is marked by its code and its file\'s own headers, and not by its comments or its spaces', () => {
  const marks = marksOf();
  assert.deepEqual([...marks.keys()], ['08000200', '08000240', '08000260']);
  assert.deepEqual(marks.get('08000240'), { name: 'Step', file: 'src/game.c', line: 9, mark: marks.get('08000240').mark });
  assert.match(marks.get('08000200').mark, /^[0-9a-f]{16}$/);
  const reworded = marksOf(PROGRAM.replace('// stopped at the floor', '/* it stops at the floor */').replace('void Step(void) { gY += 3; }', 'void Step(void)\n{\n  gY += 3;\n}'));
  assert.equal(reworded.get('08000200').mark, marks.get('08000200').mark);
  assert.equal(reworded.get('08000240').mark, marks.get('08000240').mark);
  // one function's code changes its mark and no other's
  const changed = marksOf(PROGRAM.replace('gY > FLOOR', 'gY >= FLOOR'));
  assert.notEqual(changed.get('08000200').mark, marks.get('08000200').mark);
  assert.equal(changed.get('08000240').mark, marks.get('08000240').mark);
  // a header the file includes changes what every function of the file is built from
  const header = marksOf(PROGRAM, HEADER.replace('100', '120'));
  assert.notEqual(header.get('08000200').mark, marks.get('08000200').mark);
  assert.notEqual(header.get('08000240').mark, marks.get('08000240').mark);
  assert.equal(marksOf(PROGRAM, `${HEADER}// a note\n`).get('08000200').mark, marks.get('08000200').mark);
});

test('a twin is marked by the helpers it relies on too, wherever they are, and by no other function (#2760)', () => {
  const FILES = {
    'src/game.h': `${HEADER}#define LAND(y) settle(y)\nint settle(int y);\nvoid draw(int y);\nstruct ball { int bounce; };\n`,
    'src/game.c': [
      '#include "game.h"',
      'static int clip(int y) { return y > FLOOR ? FLOOR : y; }',
      'static int soft(int y) { return clip(y) + 1; }',
      'static int bounce(int y) { return -y; }',
      'enum { LOW = 1, deep = 2 };',
      'static int (*const ways[])(int) = { bounce };',
      'static int first = LOW, (*second)(int) = low;',
      'static int low(int y) { return y - LOW; }',
      '/** Fall, 0x08000200 */',
      'void Fall(void) { gY = soft(gY); }',
      '/** Step, 0x08000240 */',
      'void Step(void) { LAND(gY); }',
      '/** Skip, 0x08000260 */',
      'void Skip(void) { struct ball b; Fall(); b.bounce = 1; }',
      '/** Turn, 0x08000300 */',
      'void Turn(void) { gY = ways[0](second(gY)); }',
      '',
    ].join('\n'),
    'src/more.c': '#include "game.h"\n#define DEEP 3\nstatic int clip(int y) { return y - DEEP; }\nint settle(int y) { return clip(y); }\nvoid draw(int y) { gY = y; }\n',
  };
  const marks = (changes = {}) => {
    const files = Object.fromEntries(Object.entries(FILES).map(([path, text]) => [join('/v', path), text]));
    for (const [path, [from, to]] of Object.entries(changes)) {
      assert.ok(FILES[path].includes(from), from);
      files[join('/v', path)] = FILES[path].replace(from, to);
    }
    const read = path => files[path] ?? null, sources = Object.keys(files).filter(path => path.endsWith('.c'));
    const found = marksIn(codeMap, { folder: '/v', files: sources, twinsOf: new Map(sources.map(file => [file, twinsIn(files[file])])), read });
    return Object.fromEntries([...found.values()].map(twin => [twin.name, twin.mark]));
  };
  const before = marks();
  const changed = changes => Object.entries(marks(changes)).filter(([name, mark]) => mark !== before[name]).map(([name]) => name);
  assert.deepEqual(changed(), []);
  assert.deepEqual(changed({ 'src/game.c': ['clip(y) + 1', 'clip(y) + 2'] }), ['Fall'], 'a helper it calls');
  assert.deepEqual(changed({ 'src/game.c': ['y > FLOOR ?', 'y >= FLOOR ?'] }), ['Fall'], 'and one that helper calls, not the other file\'s own of the same name');
  assert.deepEqual(changed({ 'src/game.c': ['return -y', 'return ~y'] }), ['Turn'], 'one a table points to, and not a struct\'s member of its name');
  assert.deepEqual(changed({ 'src/game.c': ['y - LOW', 'y + LOW'] }), ['Turn'], 'one the second name of a line points to');
  assert.deepEqual(changed({ 'src/more.c': ['y - DEEP', 'y + DEEP'] }), ['Step'], 'one in another file, through a macro of a header');
  assert.deepEqual(changed({ 'src/more.c': ['DEEP 3', 'DEEP 4'] }), ['Step'], 'with what that file builds it with');
  assert.deepEqual(changed({ 'src/more.c': ['gY = y;', 'gY = y + 1;'] }), [], 'a helper no twin reaches is no proof\'s');
  // a twin another calls has a proof of its own, and its helpers are its own to answer for
  assert.deepEqual(changed({ 'src/game.c': ['gY = soft(gY)', 'gY = soft(gY + 1)'] }), ['Fall']);
  assert.deepEqual(changed({ 'src/game.c': ['return clip(y) + 1; }', 'return clip(y) + 1; } // a note'] }), [], 'a helper\'s comments can change');
  // one that names a function the code map has none of is that one's twin, not a helper
  const missing = (body, code) => [FILES['src/game.c'], FILES['src/game.c'].replace('static int clip', `/** Missed, 0x08000900 */\nint Missed(void) { return ${body}; }\nstatic int clip`).replace('gY = soft(gY)', code)];
  assert.equal(marks({ 'src/game.c': missing('1', 'gY = Missed()') }).Fall, marks({ 'src/game.c': missing('2', 'gY = Missed()') }).Fall);
  // a function an #if closes in two places is cut at the first, and what's left of it still counts as the file's code
  const cutText = FILES['src/game.c'].replace('{ gY = soft(gY); }', '{ if (gY) {\n#ifdef A\n gY = 1; }\n#else\n gY = 2; }\n#endif\n gY = soft(gY); }'), softer = cutText.replace('clip(y) + 1', 'clip(y) + 2');
  assert.notEqual(marks({ 'src/game.c': [FILES['src/game.c'], cutText] }).Fall, marks({ 'src/game.c': [FILES['src/game.c'], softer] }).Fall);
  // one that reaches no helper keeps the mark it had before helpers counted
  const rest = ['#include "game.h"', 'enum { LOW = 1, deep = 2 };', 'static int (*const ways[])(int) = { bounce };', 'static int first = LOW, (*second)(int) = low;'].join('\n');
  assert.equal(before.Skip, markOf(`void Skip(void) { struct ball b; Fall(); b.bounce = 1; }\n${rest}\n${codeOf(FILES['src/game.h'])}`));
});

test('each function says whether it has a twin and a proof, and which', () => {
  const found = states({ proofs: { functions: proven() } });
  assert.deepEqual([...found.values()].map(state => [state.key, state.kind, state.why]), [
    ['03000100/0011223344556677', null, 'no twin'], ['08000200', 'bytes', null], ['08000240', 'bytes', null], ['08000260', null, 'unproven'], ['08000300', null, 'no twin'],
  ]);
  assert.deepEqual(countsOf([...found.values()]), { functions: 5, bytes: 2, memory: 0, unproven: 3 });
  assert.equal(stateText(found.get('08000200')), 'proven by the same bytes');
  assert.equal(stateText(found.get('08000260')), 'not proven yet');
  assert.match(stateText(found.get('03000100/0011223344556677')), /makes it in its work memory/);
  // a version that keeps no proofs has none
  assert.ok([...states({ proofs: null }).values()].every(state => !state.kind));
});

test('a proof goes stale when the twin\'s C changes, and when the original\'s bytes do', () => {
  const kept = { functions: proven() };
  const twinChanged = states({ proofs: kept, marks: marksOf(PROGRAM.replace('gY > FLOOR', 'gY >= FLOOR')) });
  assert.deepEqual([twinChanged.get('08000200').kind, twinChanged.get('08000200').why], [null, 'twin changed']);
  assert.equal(twinChanged.get('08000240').kind, 'bytes', 'the function beside it keeps its proof');
  assert.match(stateText(twinChanged.get('08000200')), /its twin changed since its proof/);
  const originalChanged = states({ proofs: kept, mark: mark(new Map([...ORIGINAL, ['08000240', 'other bytes']])) });
  assert.deepEqual([originalChanged.get('08000240').kind, originalChanged.get('08000240').why], [null, 'original changed']);
  assert.equal(originalChanged.get('08000200').kind, 'bytes');
  // with no copy on the computer only the twin's side is looked at
  assert.equal(states({ proofs: kept, mark: null }).get('08000240').kind, 'bytes');
  // a twin that's gone leaves no proof behind
  assert.equal(states({ proofs: kept, marks: marksOf(PROGRAM.replace('/** Step, 0x08000240: a step on. */', '')) }).get('08000240').why, 'no twin');
});

test('a twin with a stop, a path marked as left out, can\'t be kept as proven, and isn\'t proven with a line', () => {
  const marks = marksOf(), given = { functions: codeMap.functions, marks, mark: mark() };
  const stopped = new Set(['08000200']);
  for (const kind of ['bytes', 'memory']) {
    const { functions, result } = withProofs(new Map(), { ...given, kind, proven: [{ key: '08000200', calls: 2000 }, { key: '08000240', calls: 2000 }], stopped });
    assert.deepEqual([...functions.keys()], ['08000240'], kind);
    assert.deepEqual([result.kept, result.stopped], [['08000240'], ['08000200']]);
  }
  // a line from before the stop was written goes when the tool runs, and doesn't count meanwhile
  const before = proven(marks);
  assert.deepEqual([...withProofs(before, { ...given, kind: 'bytes', proven: [{ key: '08000200' }], stopped }).functions.keys()], ['08000240']);
  const found = states({ proofs: { functions: before }, stopped });
  assert.deepEqual([found.get('08000200').kind, found.get('08000200').why], [null, 'stop']);
  assert.match(stateText(found.get('08000200')), /stop, a path marked as left out/);
});

test('the same bytes stay over the same memory, a failed proof loses its line, and only functions with a twin have one', () => {
  const marks = marksOf(), given = { functions: codeMap.functions, marks, stopped: new Set(), mark: mark() };
  const bytes = proven(marks);
  const after = withProofs(bytes, { ...given, kind: 'memory', proven: [{ key: '08000200', calls: 2000 }, { key: '08000260', calls: 1500 }] });
  assert.deepEqual(after.result, { kept: ['08000260'], stopped: [], already: ['08000200'] });
  assert.deepEqual([after.functions.get('08000200').kind, after.functions.get('08000260')], ['bytes', { kind: 'memory', twin: marks.get('08000260').mark, original: markOf('bytes of 08000260'), calls: 1500 }]);
  // the same memory is kept over the same bytes once those are of other code
  const stale = new Map([...bytes, ['08000200', { ...bytes.get('08000200'), twin: '0'.repeat(16) }]]);
  assert.equal(withProofs(stale, { ...given, kind: 'memory', proven: [{ key: '08000200', calls: 2000 }] }).functions.get('08000200').kind, 'memory');
  // match found Step differs: its line of the same bytes goes; the function check failing leaves the same bytes be
  assert.deepEqual([...withProofs(bytes, { ...given, kind: 'bytes', failed: ['08000240'] }).functions.keys()], ['08000200']);
  assert.deepEqual([...withProofs(bytes, { ...given, kind: 'memory', failed: ['08000240'] }).functions.keys()], ['08000200', '08000240']);
  // no twin, or no such function: nothing to keep
  assert.deepEqual(withProofs(new Map(), { ...given, kind: 'bytes', proven: [{ key: '08000300' }, { key: '08009999' }] }).result.kept, []);
});

test('the file is a function to a line, read back as it was written, and nothing else is taken for one', () => {
  const functions = withProofs(proven(), { functions: codeMap.functions, marks: marksOf(), stopped: new Set(), mark: mark(), kind: 'memory', proven: [{ key: '08000260', calls: 2000 }] }).functions;
  const text = formatProofs({ original: 'abc', functions });
  assert.equal(text.split('\n').filter(line => line.startsWith('    [')).length, 3);
  assert.deepEqual(parseProofs(JSON.parse(text)), { original: 'abc', functions });
  assert.equal(formatProofs({ original: 'abc', functions: new Map() }).includes('"functions": []'), true);
  for (const wrong of [
    { original: 'abc' }, { original: 'abc', functions: [['08000200', 'played', 'a'.repeat(16), 'b'.repeat(16)]] },
    { original: 'abc', functions: [['08000200', 'memory', 'a'.repeat(16), 'b'.repeat(16)]] }, { original: 'abc', functions: [['08000200', 'bytes', 'yes', 'b'.repeat(16)]] },
    { original: 'abc', functions: [['08000200', 'bytes', 'a'.repeat(16), 'b'.repeat(16)], ['08000200', 'bytes', 'a'.repeat(16), 'b'.repeat(16)]] },
  ]) assert.throws(() => parseProofs(wrong), /npm run dp -- match and npm run dp -- twin write it/);
});

test('a proof by the same memory over several runs says each run\'s seed and calls, and nothing else is taken for one', () => {
  const marks = marksOf(), given = { functions: codeMap.functions, marks, stopped: new Set(), mark: mark() };
  const { functions } = withProofs(new Map(), { ...given, kind: 'memory', proven: [{ key: '08000260', calls: 30000, runs: [[1, 20000], [2, 10000]] }, { key: '08000200', calls: 2000 }] });
  assert.deepEqual(functions.get('08000260'), { kind: 'memory', twin: marks.get('08000260').mark, original: markOf('bytes of 08000260'), calls: 30000, runs: [[1, 20000], [2, 10000]] });
  assert.equal(functions.get('08000200').runs, undefined);
  const text = formatProofs({ original: 'abc', functions });
  assert.match(text, /"08000260","memory","[0-9a-f]{16}","[0-9a-f]{16}",30000,\[\[1,20000\],\[2,10000\]\]\]/);
  assert.deepEqual(parseProofs(JSON.parse(text)), { original: 'abc', functions });
  const found = states({ proofs: { functions }, marks });
  assert.equal(stateText(found.get('08000260')), 'proven by the same memory, over 30,000 calls in 2 runs, seeds 1 and 2');
  assert.equal(stateText(found.get('08000200')), 'proven by the same memory, over 2,000 calls');
  const line = runs => ({ original: 'abc', functions: [['08000260', 'memory', 'a'.repeat(16), 'b'.repeat(16), 30000, runs]] });
  // one run alone, a seed twice, runs that don't add up to the calls, and a run with no calls aren't a line's runs
  for (const runs of [[[1, 30000]], [[1, 20000], [1, 10000]], [[1, 20000], [2, 9000]], [[1, 30000], [2, 0]], 'seeds 1 and 2']) {
    assert.throws(() => parseProofs(line(runs)), /npm run dp -- match and npm run dp -- twin write it/, JSON.stringify(runs));
  }
});

test('the runs kept of a function count with a run of another seed of the same twin and original, and a run that differs drops them', () => {
  const marks = { twin: 'a'.repeat(16), original: 'b'.repeat(16) };
  const same = (seed, ran, more = {}) => ({ key: '08000260', marks, kind: 'same', whole: false, calls: 2000, ran, ...more });
  let kept = afterRun({}, 1, [same(1, [[0x08000260, 3]])]);
  assert.deepEqual(kept, { '08000260': { ...marks, runs: [{ seed: 1, calls: 2000, ran: [[0x08000260, 3]] }] } });
  assert.deepEqual(runsBefore(kept, '08000260', marks, 2), kept['08000260'].runs);
  // the same seed makes the same calls: its run doesn't count with itself, and a new run of it with as many calls or
  // more takes its place, while one of fewer doesn't
  assert.deepEqual(runsBefore(kept, '08000260', marks, 1), []);
  kept = afterRun(kept, 2, [same(2, [[0x08000262, 1]])]);
  kept = afterRun(kept, 1, [same(1, [[0x08000264, 1]], { calls: 4000 })]);
  assert.deepEqual(kept['08000260'].runs.map(run => [run.seed, run.calls]), [[1, 4000], [2, 2000]]);
  assert.deepEqual(afterRun(kept, 1, [same(1, [[0x08000266, 1]], { calls: 1000 })]), kept);
  // once the twin or the original isn't as it was, the runs kept count for nothing, and the next run starts again
  assert.deepEqual(runsBefore(kept, '08000260', { ...marks, twin: 'c'.repeat(16) }, 3), []);
  assert.deepEqual(afterRun(kept, 3, [same(3, [[0x08000260, 3]], { marks: { ...marks, twin: 'c'.repeat(16) } })])['08000260'].runs.map(run => run.seed), [3]);
  // a run that took every path alone needs none kept, and one that couldn't compare enough leaves them as they were
  assert.deepEqual(afterRun(kept, 3, [same(3, [[0x08000260, 3]], { whole: true })]), kept);
  assert.deepEqual(afterRun(kept, 3, [{ key: '08000260', marks, kind: 'few' }]), kept);
  // a run that found the twin different, or never back, or stopped, drops every run kept of it, and keeps none of its own
  for (const kind of ['differs', 'never', 'stopped']) assert.deepEqual(afterRun(kept, 3, [{ key: '08000260', marks, kind, ran: [[0x08000260, 3]] }]), {}, kind);
});

test('a function that starts as the original\'s does is listed apart, and is no proof', () => {
  const starts = new Map([['08000300', { twin: 'a'.repeat(16), original: 'b'.repeat(16), bytes: 6 }]]);
  const text = formatProofs({ original: 'abc', functions: new Map(), starts });
  assert.deepEqual(parseProofs(JSON.parse(text)), { original: 'abc', functions: new Map(), starts });
  assert.equal(formatProofs({ original: 'abc', functions: new Map(), starts: new Map() }).includes('starts'), false);
  for (const wrong of [[['08000300', 'a'.repeat(16), 'b'.repeat(16), 0]], [['08000300', 'a'.repeat(16), 'b'.repeat(16)]], 'yes']) {
    assert.throws(() => parseProofs({ original: 'abc', functions: [], starts: wrong }), /only it writes which functions start/);
  }
});

// a longer made-up map: 30 functions of 100 bytes in a row, a gap of data, then 3 more, and one in the work memory
const long = { ...parseCodeMap({ original: 'abc', functions: [
  ...Array.from({ length: 30 }, (_, i) => [(0x08000200 + i * 100).toString(16).toUpperCase().padStart(8, '0'), 100]),
  ['08010000', 3000], ['08010BB8', 40], ['08010BE0', 40], ['03000100/0011223344556677', 16],
] }), console: 'gba' };

test('a version\'s tasks are the code map\'s functions in groups that sit together', () => {
  const groups = groupsOf(long);
  assert.deepEqual(groups.map(group => group.functions.length), [12, 12, 6, 1, 2]);
  assert.equal(groups[0].name, 'Functions 08000200 to 0800064C');
  assert.equal(groups[3].name, 'Function 08010000', 'a function bigger than a group is one by itself');
  assert.equal(groups.flatMap(group => group.functions).length, 33, 'every function of the cartridge is in one, and none made in the work memory');
  // a cartridge's start, its header's jump and the code right after its header, is the kit's to do: in no task
  const started = { ...parseCodeMap({ original: 'abc', functions: [['08000000', 4], ['080000C0', 28], ['08000100', 12], ['08000120', 40]] }), console: 'gba' };
  assert.deepEqual(groupsOf(started).map(group => group.name), ['Functions 08000100 to 08000120']);
  assert.deepEqual(started.functions.map(f => beyondProof(started, f)), ['start', 'start', null, null]);
  assert.match(stateText(stateOf('made-up/c', { codeMap: started, proofs: null, marks: new Map(), stopped: new Set(), mark: null })[1]), /the cartridge's start, which is the kit's to do/);
  // only where the cartridge does start with its header's jump, and only on that console
  assert.equal(beyondProof({ ...started, functions: started.functions.slice(1) }, started.functions[1]), null);
  assert.equal(beyondProof({ ...started, console: 'nes' }, started.functions[0]), null);
  assert.equal(groupNamed(groups, 'Task: functions 08000200 to 0800064c in C'), groups[0]);
  assert.equal(groupNamed(groups, '0x08000266'), groups[0], 'any address inside one of its functions');
  assert.equal(groupNamed(groups, '08010BE0'), groups[4]);
  assert.equal(groupNamed(groups, 'the title screen'), null);
  // a task named before the code map found more functions is the group its first function is in now (#1473)
  assert.equal(groupNamed(groups, 'Task: Functions 08000200 to 08000640 in C'), groups[0]);
  assert.equal(groupNamed(groups, 'Functions 08000210 to 08000640'), groups[0]);
  assert.equal(groupNamed(groups, 'Function 08010BE0'), groups[4]);
  assert.equal(groupNamed(groups, 'Functions 07000000 to 07000100'), null);
  // on the NES a group stays in one bank
  const nes = groupsOf({ ...parseCodeMap({ original: 'abc', functions: [['00003FC0', 30], ['00003FF0', 16], ['00004000', 30]] }), console: 'nes' });
  assert.deepEqual(nes.map(group => group.functions.length), [2, 1]);
});

test('tasks opens a task for each group with something to prove and none open, so many free at once', () => {
  const groups = groupsOf(long), none = new Map();
  const title = group => `Task: ${group.name} in C`;
  assert.deepEqual(functionTasks(groups, none, []).wanted.map(group => group.first), ['08000200', '080006B0', '08000B60', '08010000', '08010BB8']);
  // an open task is left, a closed one whose functions aren't proven gets another, and a proven group needs none
  const allProven = new Map(groups[1].functions.map(f => [f.key, { kind: 'bytes' }]));
  const pieces = [{ title: title(groups[0]), state: 'open' }, { title: title(groups[2]).toUpperCase(), state: 'closed' }];
  const found = functionTasks(groups, allProven, pieces);
  assert.deepEqual([found.open.map(group => group.first), found.wanted.map(group => group.first), found.waiting], [['08000200'], ['08000B60', '08010000', '08010BB8'], 0]);
  // an open task named for where its group ended before the code map found more functions is still its group's, and
  // one in another language isn't
  const moved = [{ title: 'Task: Functions 08000200 to 08000640 in C', state: 'open' }, { title: `Task: ${groups[1].name}`, state: 'open' }];
  assert.deepEqual(functionTasks(groups, none, moved).open.map(group => group.first), ['08000200']);
  // no more open at once than asked, the first in the map's order, and the rest wait
  const few = functionTasks(groups, none, pieces, 'c', 3);
  assert.deepEqual([few.wanted.map(group => group.first), few.waiting], [['080006B0', '08000B60'], 2]);
  // one somebody has, one in review and one with nothing left to prove leave their place to another (#2758)
  const task = (index, assignees = []) => ({ number: 10 + index, title: title(groups[index]), state: 'open', assignees });
  const wanted = (states, open, reviewing) => functionTasks(groups, states, open, 'c', 2, null, reviewing).wanted.map(group => group.first);
  assert.deepEqual(wanted(none, [task(0), task(1)]), []);
  assert.deepEqual(wanted(none, [task(0, [{ login: 'sam' }]), task(1)]), ['08000B60']);
  assert.deepEqual(wanted(none, [task(0, [{ login: 'sam' }]), task(1)], new Map([[11, 40]])), ['08000B60', '08010000']);
  assert.deepEqual(wanted(allProven, [task(0), task(1)]), ['08000B60']);
});

test('a task says of every function whether it\'s named, has a twin, and is proven and how', () => {
  const [group] = groupsOf(codeMap);
  const text = functionTaskText('made-up/c', group, states({ proofs: { functions: withProofs(proven(), { functions: codeMap.functions, marks: marksOf(), stopped: new Set(), mark: mark(), kind: 'memory', proven: [{ key: '08000260', calls: 2000 }] }).functions } }));
  assert.equal(field(text, 'Game folder'), 'made-up');
  assert.equal(field(text, 'Kind'), 'Something else');
  const what = field(text, 'What it is');
  assert.match(what, /Functions 08000200 to 08000300: 4 functions of the original that sit together/);
  assert.match(what, /- `08000200`, 40 bytes: `Fall` in `src\/game\.c`, proven by the same bytes/);
  assert.match(what, /- `08000240` `StepOn`, 12 bytes: `Step` in `src\/game\.c`, proven by the same bytes/);
  assert.match(what, /- `08000260`, 12 bytes: `Skip` in `src\/game\.c`, proven by the same memory, over 2,000 calls/);
  assert.match(what, /- `08000300`, 20 bytes: no twin yet/);
  assert.match(what, /npm run dp -- match made-up\/c <address>.*npm run dp -- twin made-up\/c <address>/);
  assert.match(field(text, 'Done when'), /npm run dp -- ready made-up\/c --task 08000200` says each of these functions has its proof/);
  assert.equal(field(text, 'Taking it'), '- [ ] I\'m taking this task myself.');
});

test('a task of functions is free as soon as it\'s open and nobody\'s, with no part\'s recording asked of it', () => {
  const groups = groupsOf(long);
  const pieces = groups.slice(0, 3).map((group, i) => ({ number: 10 + i, title: `Task: ${group.name} in C`, state: 'open', assignees: i === 1 ? [{ login: 'pat' }] : [] }));
  // the game's parts are names for people: none is a task, and none is waited on
  const parts = { parts: [{ name: 'The title screen' }, { name: 'The first level', needs: ['The title screen'] }] };
  const { free, waiting } = whatCanStart(pieces, parts, new Set(), { main: 'c' });
  assert.deepEqual([free.map(piece => piece.number), waiting], [[10, 12], []]);
  const took = whatToTake({ pieces, free, waiting, reviewing: new Map(), login: 'sam', language: 'c', has: () => true, missing: () => 2 });
  assert.deepEqual([took.do, took.piece.number], ['take', 10]);
  assert.equal(whatToTake({ pieces, free: [], waiting, reviewing: new Map(), login: 'sam', language: 'c', has: () => true, missing: () => 2 }).do, 'open-tasks');
});

test('a memory proof keeps an optional built mark and holds across harmless text edits', () => {
  const marks = marksOf(), builtHex = '1122334455667788', otherHex = '8877665544332211';
  const given = { functions: codeMap.functions, marks, stopped: new Set(), mark: mark(), console: 'gba' };
  const built = { built: new Map([['08000260', builtHex], ['08000200', otherHex]]), bytesOriginal: new Map([['08000240', markOf('bytes of 08000240')]]) };
  const { functions } = withProofs(new Map(), {
    ...given,
    kind: 'memory',
    built,
    proven: [
      { key: '08000260', calls: 30000, runs: [[1, 20000], [2, 10000]] },
      { key: '08000200', calls: 2000 },
    ],
  });
  assert.equal(functions.get('08000260').built, builtHex);
  assert.equal(functions.get('08000200').built, otherHex);
  const text = formatProofs({ original: 'abc', functions });
  assert.match(text, /"08000260","memory","[0-9a-f]{16}","[0-9a-f]{16}",30000,\[\[1,20000\],\[2,10000\]\],"1122334455667788"\]/);
  assert.match(text, /"08000200","memory","[0-9a-f]{16}","[0-9a-f]{16}",2000,"8877665544332211"\]/);
  assert.deepEqual(parseProofs(JSON.parse(text)), { original: 'abc', functions });

  // Malformed built marks are rejected.
  for (const bad of [
    ['08000200', 'memory', 'a'.repeat(16), 'b'.repeat(16), 2000, 'not-hex'],
    ['08000200', 'memory', 'a'.repeat(16), 'b'.repeat(16), 2000, [[1, 1000], [2, 1000]], 'short'],
    ['08000200', 'memory', 'a'.repeat(16), 'b'.repeat(16), 2000, [[1, 1000], [2, 1000]], builtHex, 'extra'],
  ]) assert.throws(() => parseProofs({ original: 'abc', functions: [bad] }), /npm run dp -- match and npm run dp -- twin write it/);

  // Simulate an unused header edit changing every text mark.
  const drifted = marksOf(PROGRAM, `${HEADER}extern int gUnused;\n`);
  const withByte = withProofs(functions, { ...given, kind: 'bytes', proven: [{ key: '08000240' }] }).functions;
  const checked = new Map(stateOf('made-up/c', { codeMap, proofs: { functions: withByte }, marks: drifted, built, stopped: new Set(), mark: mark() }).map(st => [st.key, st]));
  assert.equal(checked.get('08000200').why, null);
  assert.equal(checked.get('08000260').why, null);
  assert.equal(checked.get('08000240').why, null);

  // If the compiled output differs, both memory and byte proofs go stale.
  const changedBuilt = { built: new Map([['08000260', 'aaaaaaaaaaaaaaaa'], ['08000200', otherHex]]), bytesOriginal: new Map([['08000240', markOf('other bytes')]]) };
  const stale = new Map(stateOf('made-up/c', { codeMap, proofs: { functions: withByte }, marks: drifted, built: changedBuilt, stopped: new Set(), mark: mark() }).map(st => [st.key, st]));
  assert.equal(stale.get('08000200').why, null);
  assert.equal(stale.get('08000260').why, 'twin changed');
  assert.equal(stale.get('08000240').why, 'twin changed');
});

test('twinBuiltMarks ignores unrelated edits and callee twins while tracking helpers, data, and addresses', async () => {
  const { runClang } = await loadClang();
  const buildMod = async (src, calleeSrc, header) => {
    const res = await runClang([
      'clang', '--target=wasm32', '-O2', '-nostdlib', '-Wl,--no-entry', '-Wl,--export-all', '-Wl,--emit-relocs', '-Wl,--allow-undefined', '-o', 'out.wasm', 'test.c', 'callee.c',
    ], { 'test.h': header, 'test.c': src, 'callee.c': calleeSrc });
    return res['out.wasm'];
  };
  const baseHeader = 'extern int extVal;\nint CalleeTwin(int x);\n#define STEP_A 1\n';
  const baseCallee = 'int CalleeTwin(int x) { return x + 10; }\n';
  const baseSrc = [
    '#include "test.h"',
    'static const int kTable[2] = { 3, 7 };',
    'static int helper(int x) { return x + kTable[0]; }',
    'int RootTwin(int x) { return helper(x + STEP_A) + CalleeTwin(x) + extVal; }',
    'int UnrelatedTwin(int x) { return x * 5; }',
    '',
  ].join('\n');
  const codes = new Map([['RootTwin', 0x08000101], ['CalleeTwin', 0x08000201], ['UnrelatedTwin', 0x08000301]]);
  const addrs = new Map([['extVal', 0x03000100]]);
  const opts = (a = addrs, c = codes) => ({ addressOf: name => a.get(name) ?? null, codeOf: name => c.get(name) ?? null, table: 'kit_twin' });
  const baseMod = await buildMod(baseSrc, baseCallee, baseHeader);
  const baseMarks = twinBuiltMarks(baseMod, opts());
  assert.match(baseMarks.get('RootTwin'), /^[0-9a-f]{16}$/);

  // Adding an unused header line, macro, or unrelated function leaves RootTwin unchanged.
  const harmless = await buildMod(`${baseSrc}\nint ExtraTwin(int x) { return x - 1; }\n`, baseCallee, `${baseHeader}extern int gNeverUsed;\n#define UNUSED_X 42\n`);
  assert.equal(twinBuiltMarks(harmless, opts()).get('RootTwin'), baseMarks.get('RootTwin'));

  // Changing a called twin's body in another file does not change RootTwin (the callee answers for itself).
  const calleeBody = await buildMod(baseSrc, baseCallee.replace('x + 10', 'x + 20'), baseHeader);
  assert.equal(twinBuiltMarks(calleeBody, opts()).get('RootTwin'), baseMarks.get('RootTwin'));
  assert.notEqual(twinBuiltMarks(calleeBody, opts()).get('CalleeTwin'), baseMarks.get('CalleeTwin'));

  // Changing a private non-twin helper, referenced table, external address, or callee twin address changes RootTwin.
  const helperEdit = await buildMod(baseSrc.replace('x + kTable[0]', 'x + kTable[1]'), baseCallee, baseHeader);
  assert.notEqual(twinBuiltMarks(helperEdit, opts()).get('RootTwin'), baseMarks.get('RootTwin'));
  const tableEdit = await buildMod(baseSrc.replace('{ 3, 7 }', '{ 4, 7 }'), baseCallee, baseHeader);
  assert.notEqual(twinBuiltMarks(tableEdit, opts()).get('RootTwin'), baseMarks.get('RootTwin'));
  assert.notEqual(twinBuiltMarks(baseMod, opts(new Map([['extVal', 0x03000200]]), codes)).get('RootTwin'), baseMarks.get('RootTwin'));
  assert.notEqual(twinBuiltMarks(baseMod, opts(addrs, new Map([...codes, ['CalleeTwin', 0x08000221]]))).get('RootTwin'), baseMarks.get('RootTwin'));
});

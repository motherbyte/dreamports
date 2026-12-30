// The proofs main has that a branch no longer does (../lib/lost-proofs.mjs, #2714): which are lost, which aren't, and
// the command each console's is proven again with, on a made-up program and a made-up repository.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { lostProofs, lostText, proofsOnMain, provesAgain } from '../lib/lost-proofs.mjs';
import { formatProofs, KEEPS_PROOFS, markOf, parseProofs, withProofs, withRemoved } from '../lib/proofs.mjs';

const FALL = '08000200', STEP = '08000240', SKIP = '08000260';
const functions = [FALL, STEP, SKIP].map(key => ({ key, address: parseInt(key, 16), size: 12 }));
const mark = f => markOf(`bytes of ${f.key}`);
// each function's twin, marked by the text it's built from: a change to their file changes every mark
const marksOf = (file = 'as main has it', keys = [FALL, STEP, SKIP]) => new Map(keys.map(key => [key, { name: `Twin_${key}`, file: 'src/game.c', line: 1, mark: markOf(`${key} ${file}`) }]));
const given = marks => ({ functions, marks, stopped: new Set(), mark });
const statesOf = (marks, lines, stopped = new Set()) => new Map(functions.map(f => [f.key, { key: f.key, twin: marks.get(f.key) ?? null, why: !marks.has(f.key) ? 'no twin' : stopped.has(f.key) ? 'stop' : lines.has(f.key) ? null : 'unproven' }]));
// main: Fall by the same bytes, Step by the same memory, and Skip with no proof
const main = {
  original: 'abc',
  functions: withProofs(withProofs(new Map(), { ...given(marksOf()), kind: 'bytes', proven: [{ key: FALL }] }).functions, { ...given(marksOf()), kind: 'memory', proven: [{ key: STEP, calls: 2000 }] }).functions,
};
const lostOf = (lines, marks = marksOf(), more = {}) => lostProofs({ main, kept: { original: 'abc', functions: lines, ...more }, states: statesOf(marks, lines) });

test('match on a twin whose file changed drops its proof by the same memory, which is lost until twin proves it again, and the one it proves again is kept', () => {
  assert.deepEqual(lostOf(main.functions), [], 'a branch as main is has lost none');
  const differs = { kind: 'bytes', proven: [{ key: FALL }], failed: [STEP] };
  // with the file as it was, the line by the same memory stays when match finds other bytes
  const same = withProofs(main.functions, { ...given(marksOf()), ...differs }).functions;
  assert.deepEqual([...same.keys()], [FALL, STEP]);
  assert.deepEqual(lostOf(same), []);
  // once the file changed, match takes it out
  const marks = marksOf('with a line more'), after = withProofs(main.functions, { ...given(marks), ...differs }).functions;
  assert.deepEqual([...after.keys()], [FALL]);
  const lost = lostOf(after, marks);
  assert.deepEqual(lost.map(each => [each.key, each.line.kind]), [[STEP, 'memory']]);
  assert.equal(lostText('made-up/c', 'gba', lost[0], { recorded: true }), `made-up/c: ${STEP}, Twin_${STEP} in src/game.c, is proven on main by the same memory and has no proof here any more. npm run dp -- twin made-up/c 0x${STEP} --memories proves it again.`);
  // and twin puts it back
  const again = withProofs(after, { ...given(marks), kind: 'memory', proven: [{ key: STEP, calls: 2000 }] }).functions;
  assert.deepEqual(lostOf(again, marks), []);
});

test('a line that is there isn\'t lost, whatever it says, and neither is one of another copy or of a function the code map no longer has', () => {
  assert.deepEqual(lostOf(new Map([[FALL, { kind: 'memory', calls: 2000 }], [STEP, { kind: 'bytes' }]])), [], 'the other proof is a proof');
  assert.deepEqual(lostOf(new Map(), marksOf(), { original: 'def' }), []);
  assert.deepEqual(lostProofs({ main: null, kept: { original: 'abc', functions: new Map() }, states: new Map() }), [], 'main keeps none');
  assert.deepEqual(lostProofs({ main, kept: { original: 'abc', functions: new Map() }, states: new Map([...statesOf(marksOf(), new Map())].filter(([key]) => key !== FALL)) }).map(each => each.key), [STEP]);
});

test('a twin taken out on purpose is listed as removed, which counts only while the function has no twin', () => {
  const without = marksOf(undefined, [FALL, SKIP]), kept = { original: 'abc', functions: new Map([...main.functions].filter(([key]) => key !== STEP)) };
  const [lost] = lostOf(kept.functions, without);
  assert.match(lostText('made-up/c', 'gba', lost), new RegExp(`has no twin here any more\\. If its twin was taken out on purpose, npm run dp -- proofs made-up/c --removed 0x${STEP} says so\\.`));
  const said = withRemoved({ original: 'abc', functions: main.functions, starts: new Map([[STEP, { twin: 'a'.repeat(16), original: 'b'.repeat(16), bytes: 4 }]]) }, [STEP]);
  assert.deepEqual([[...said.functions.keys()], said.starts.size, [...said.removed]], [[FALL], 0, [STEP]]);
  assert.deepEqual(lostOf(said.functions, without, { removed: said.removed }), []);
  // the twin is back, with no proof: the list doesn't hide it
  assert.deepEqual(lostOf(said.functions, marksOf(), { removed: said.removed }).map(each => each.key), [STEP]);
  // the file says it, and is read back as it was written
  const text = formatProofs(said);
  assert.match(text, /"removed": \[\n {4}"08000240"\n {2}\]\n}\n$/);
  assert.deepEqual(parseProofs(JSON.parse(text)), { original: 'abc', functions: said.functions, removed: new Set([STEP]) });
  assert.ok(!formatProofs(main).includes('removed'));
  for (const removed of ['08000240', ['8000240'], [STEP, STEP], [FALL], [7]]) assert.throws(() => parseProofs({ ...JSON.parse(text), removed }), /proofs --removed writes it/);
});

test('a twin with a stop in it now is lost until its path is written', () => {
  const lines = new Map([...main.functions].filter(([key]) => key !== STEP)), marks = marksOf();
  const [lost] = lostProofs({ main, kept: { original: 'abc', functions: lines }, states: statesOf(marks, lines, new Set([STEP])) });
  assert.match(lostText('made-up/c', 'gba', lost), /has a stop in its twin here\. Once that path is written, /);
});

test('each console\'s command names the function as its tool takes it, and asks for memories of play only where there are any', () => {
  const memory = { kind: 'memory', calls: 2000 }, state = { twin: { name: 'Step' } };
  const command = (console, more = {}) => provesAgain('made-up/c', console, { key: STEP, line: memory, state, ...more }, { recorded: true });
  const twin = 'npm run dp -- twin made-up/c ';
  assert.deepEqual(Object.fromEntries(KEEPS_PROOFS.map(console => [console, command(console).slice(twin.length)])), {
    gba: `0x${STEP} --memories`, ps1: `0x${STEP} --memories`, ps2: `0x${STEP} --memories`, nes: 'Step --memories', snes: 'Step', gb: 'Step', gbc: 'Step',
    n64: `0x${STEP}`, psp: `0x${STEP}`, nds: `0x${STEP}`, gamecube: `0x${STEP}`,
  });
  assert.equal(command('ps2', { key: '00001648@LIBSD.IRX' }), `${twin}0x00001648@LIBSD.IRX --memories`);
  assert.equal(provesAgain('made-up/c', 'gba', { key: STEP, line: memory, state }), `${twin}0x${STEP}`, 'a game with no recording has no play to take them from');
  assert.equal(command('gba', { line: { kind: 'bytes' } }), `npm run dp -- match made-up/c 0x${STEP}`);
  // as many calls as main's proof took, and each of its runs
  assert.equal(command('gba', { line: { kind: 'memory', calls: 20000 } }), `${twin}0x${STEP} --calls 20000 --memories`);
  assert.equal(command('gba', { line: { kind: 'memory', calls: 30000, runs: [[1, 20000], [4, 10000]] } }), `${twin}0x${STEP} --calls 20000 --seed 1 --memories, and again with --seed 4 --calls 10000,`);
});

test('main\'s proofs are read from the commit it had them in, and are none where it has no file', () => {
  const cwd = mkdtempSync(join(tmpdir(), 'dp-lost-'));
  const git = (...args) => execFileSync('git', args, { cwd, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] }).trim();
  try {
    git('init', '-q', '-b', 'main');
    for (const [name, value] of [['user.name', 'Test'], ['user.email', '1+test@users.noreply.github.com'], ['core.autocrlf', 'false'], ['core.hooksPath', '.git/hooks'], ['commit.gpgsign', 'false']]) git('config', name, value);
    const file = join(cwd, 'games/made-up/c/proof/proofs.json');
    mkdirSync(dirname(file), { recursive: true });
    writeFileSync(file, formatProofs(main));
    git('add', '.');
    git('commit', '-qm', 'main');
    const base = git('rev-parse', 'HEAD');
    // the branch's file is another by now
    writeFileSync(file, formatProofs({ original: 'abc', functions: new Map() }));
    assert.deepEqual(proofsOnMain('made-up/c', base, cwd), main);
    assert.equal(proofsOnMain('other/c', base, cwd), null);
    assert.equal(proofsOnMain('made-up/c', null, cwd), null);
  } finally {
    rmSync(cwd, { recursive: true, force: true });
  }
});

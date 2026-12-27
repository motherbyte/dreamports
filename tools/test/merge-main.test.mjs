// What `npm run dp -- update` does in git, on a made-up repository, with real merges.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { afterEach, beforeEach, test } from 'node:test';
import { optionsOf } from '../update.mjs';
import { shownOf, table, withRowOf } from '../readme.mjs';
import { formatProofs, parseProofs } from '../lib/proofs.mjs';
import { resultText } from '../lib/results.mjs';
import { builtOn, finishMerge, holding, isHolding, keepMainsTable, merging, newGames, provedOnBothSides, startMerge } from '../lib/merge-main.mjs';

const START = '<!-- The proof tools write this table from each Dreamport\'s entry: npm run dp -- readme. -->';
const END = '<!-- End of the table of Dreamports. -->';
const readme = (table, words = 'Words.') => `${words}\n\n${START}\n\n${table}\n\n${END}\n\nMore words.\n`;
const progress = recordings => `${JSON.stringify({ original: 'x', proven: Object.keys(recordings).length, recordings }, null, 2)}\n`;
const MAP = 'docs/progress/one.svg';
const PORT = 'games/one/proof/port-map.json';
const PROGRESS = 'games/one/proof/progress.json';
const result = name => `games/one/proof/results/${name}.json`;
// a recording's results in its own file, and what its row says
const found = (matched, played = null) => resultText({ original: 'x', row: { matched }, played });
const matched = name => (existsSync(join(cwd, result(name))) ? JSON.parse(read(result(name))).matched : null);

let cwd;
const git = (...args) => execFileSync('git', args, { cwd, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] }).trim();
const put = files => {
  for (const [file, text] of Object.entries(files)) {
    mkdirSync(dirname(join(cwd, file)), { recursive: true });
    writeFileSync(join(cwd, file), text);
  }
  git('add', '.');
  git('commit', '-qm', 'step');
};
const read = file => readFileSync(join(cwd, file), 'utf8');

beforeEach(() => {
  cwd = mkdtempSync(join(tmpdir(), 'dp-merge-'));
  git('init', '-q', '-b', 'main');
  git('config', 'user.name', 'Test');
  git('config', 'user.email', '1+test@users.noreply.github.com');
  // the same files on every computer, whatever its own git turns line endings into (#2004)
  git('config', 'core.autocrlf', 'false');
  git('config', 'core.hooksPath', '.git/hooks');
  git('config', 'commit.gpgsign', 'false');
  put({ 'docs/STATUS.md': readme('table 0'), [MAP]: 'map 0', [PORT]: 'port 0', [PROGRESS]: progress({ a: { matched: 5 } }), 'games/one/code.js': 'a\nb\nc\n' });
  git('switch', '-qc', 'work');
});
afterEach(() => rmSync(cwd, { recursive: true, force: true }));

/** A change on the branch and one on main, with the branch checked out. */
function both(mine, theirs) {
  put(mine);
  git('switch', '-q', 'main');
  put(theirs);
  git('switch', '-q', 'work');
}

test('proofs both sides added are both kept, a function to a line, and the branch\'s own where both have one', () => {
  const PROOFS = 'games/one/c/proof/proofs.json';
  const proofs = lines => `{\n  "original": "x",\n  "from": "the tools",\n  "functions": [\n${lines.map(line => `    ${JSON.stringify(line)}`).join(',\n')}\n  ]\n}\n`;
  put({ [PROOFS]: proofs([['08000100', 'bytes', 'a', 'b']]) });
  git('switch', '-q', 'main');
  git('merge', '-q', 'work');
  git('switch', '-q', 'work');
  both({ [PROOFS]: proofs([['08000100', 'bytes', 'a', 'b'], ['08000180', 'memory', 'mine', 'b', 2000], ['08000200', 'bytes', 'c', 'd']]) },
    { [PROOFS]: proofs([['08000100', 'bytes', 'a', 'b'], ['08000180', 'bytes', 'main', 'b'], ['08000300', 'bytes', 'e', 'f']]) });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  assert.deepEqual(JSON.parse(read(PROOFS)).functions, [['08000100', 'bytes', 'a', 'b'], ['08000180', 'memory', 'mine', 'b', 2000], ['08000200', 'bytes', 'c', 'd'], ['08000300', 'bytes', 'e', 'f']]);
});

test('the functions that start as the original\'s do are kept from both sides too, as match writes them', () => {
  const PROOFS = 'games/one/c/proof/proofs.json', mark = letter => letter.repeat(16);
  const file = (functions, starts) => formatProofs({ original: 'x', functions: new Map(functions), starts: new Map(starts) });
  const proof = letter => ({ kind: 'bytes', twin: mark(letter), original: mark('0') }), start = (letter, bytes) => ({ twin: mark(letter), original: mark('0'), bytes });
  put({ [PROOFS]: file([['08000100', proof('a')]], [['08000400', start('b', 10)], ['08000500', start('c', 14)]]) });
  git('switch', '-q', 'main');
  git('merge', '-q', 'work');
  git('switch', '-q', 'work');
  // the branch proves a function and changes a twin that only starts as the original's does, and main finds another
  // that starts so, and proves by the same bytes one that only started so before
  both({ [PROOFS]: file([['08000100', proof('a')], ['08000200', proof('d')]], [['08000400', start('e', 76)], ['08000500', start('c', 14)]]) },
    { [PROOFS]: file([['08000100', proof('a')], ['08000500', proof('f')]], [['08000300', start('1', 62)], ['08000400', start('b', 10)]]) });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  const merged = parseProofs(JSON.parse(read(PROOFS)));
  assert.deepEqual([...merged.functions.keys()], ['08000100', '08000200', '08000500']);
  assert.deepEqual([...merged.starts], [['08000300', start('1', 62)], ['08000400', start('e', 76)]]);
  assert.equal(read(PROOFS), formatProofs(merged), 'and the file is as the tools write it');
});

test('a proof the branch left as it was is main\'s when main made it again, and the branch\'s own when the branch changed it', () => {
  const PROOFS = 'games/one/c/proof/proofs.json', mark = letter => letter.repeat(16);
  const file = (functions, starts) => formatProofs({ original: 'x', functions: new Map(functions), starts: new Map(starts) });
  const bytes = letter => ({ kind: 'bytes', twin: mark(letter), original: mark('0') });
  const memory = (letter, calls, runs) => ({ kind: 'memory', twin: mark(letter), original: mark('0'), calls, ...(runs ? { runs } : {}) });
  const start = (letter, count) => ({ twin: mark(letter), original: mark('0'), bytes: count });
  put({ [PROOFS]: file([['08000100', bytes('a')], ['08000200', memory('b', 2000)], ['08000300', memory('c', 30000, [[2, 10000], [3, 10000], [4, 10000]])], ['08000400', memory('d', 2000)]],
    [['08000600', start('e', 10)], ['08000700', start('f', 14)]]) });
  git('switch', '-q', 'main');
  git('merge', '-q', 'work');
  git('switch', '-q', 'work');
  // the branch changes one twin and one that only starts as the original's does, and proves a new function; main's
  // code changed under the other three, which it proved again, and under both that only start so, and under the twin
  // the branch changed too
  both({ [PROOFS]: file([['08000100', bytes('a')], ['08000200', memory('b', 2000)], ['08000300', memory('c', 30000, [[2, 10000], [3, 10000], [4, 10000]])], ['08000400', memory('1', 4000)], ['08000500', bytes('2')]],
    [['08000600', start('e', 10)], ['08000700', start('3', 20)]]) },
  { [PROOFS]: file([['08000100', bytes('4')], ['08000200', memory('5', 2000)], ['08000300', memory('6', 30000, [[2, 10000], [3, 10000], [4, 10000]])], ['08000400', memory('7', 2000)]],
    [['08000600', start('8', 12)], ['08000700', start('9', 16)]]) });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  const merged = parseProofs(JSON.parse(read(PROOFS)));
  assert.deepEqual([...merged.functions], [['08000100', bytes('4')], ['08000200', memory('5', 2000)], ['08000300', memory('6', 30000, [[2, 10000], [3, 10000], [4, 10000]])],
    ['08000400', memory('1', 4000)], ['08000500', bytes('2')]]);
  assert.deepEqual([...merged.starts], [['08000600', start('8', 12)], ['08000700', start('3', 20)]]);
  assert.equal(read(PROOFS), formatProofs(merged), 'and the file is as the tools write it');
});

test('a function either side says it removed loses the line the other left as it was, and keeps one proven since', () => {
  const PROOFS = 'games/one/c/proof/proofs.json', mark = letter => letter.repeat(16);
  const bytes = letter => ({ kind: 'bytes', twin: mark(letter), original: mark('0') });
  const file = (functions, removed = []) => formatProofs({ original: 'x', functions: new Map(functions), removed: new Set(removed) });
  const [one, two, three, four] = ['08000100', '08000200', '08000300', '08000400'];
  put({ [PROOFS]: file([[one, bytes('a')], [two, bytes('b')], [three, bytes('c')], [four, bytes('d')]]) });
  git('switch', '-q', 'main');
  git('merge', '-q', 'work');
  git('switch', '-q', 'work');
  // the branch takes out the first two, and main the third, and proves the second again
  both({ [PROOFS]: file([[three, bytes('c')], [four, bytes('1')]], [one, two]) }, { [PROOFS]: file([[one, bytes('a')], [two, bytes('2')], [four, bytes('3')]], [three]) });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  const merged = parseProofs(JSON.parse(read(PROOFS)));
  assert.deepEqual([[...merged.functions], [...merged.removed]], [[[two, bytes('2')], [four, bytes('1')]], [one, three]]);
  assert.equal(read(PROOFS), formatProofs(merged), 'and the file is as the tools write it');
});

test('with no proofs where the two parted, the branch\'s own line stays where both have one', () => {
  const PROOFS = 'games/one/c/proof/proofs.json';
  const proofs = lines => `{\n  "original": "x",\n  "from": "the tools",\n  "functions": [\n${lines.map(line => `    ${JSON.stringify(line)}`).join(',\n')}\n  ]\n}\n`;
  both({ [PROOFS]: proofs([['08000100', 'bytes', 'mine', 'b'], ['08000200', 'bytes', 'c', 'd']]) }, { [PROOFS]: proofs([['08000100', 'bytes', 'main', 'b'], ['08000300', 'bytes', 'e', 'f']]) });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  assert.deepEqual(JSON.parse(read(PROOFS)).functions, [['08000100', 'bytes', 'mine', 'b'], ['08000200', 'bytes', 'c', 'd'], ['08000300', 'bytes', 'e', 'f']]);
});

// a version's proofs or names in a file for each file of C (tools/lib/proof-pieces.mjs)
const HOME = 'games/one/c/proof', line = (key, letter) => [key, 'bytes', letter.repeat(16), '0'.repeat(16)];
const head = (functions = []) => formatProofs(parseProofs({ original: 'x', functions }));
const piece = (...functions) => `${JSON.stringify({ functions }, null, 2)}\n`, names = addresses => `${JSON.stringify({ addresses }, null, 2)}\n`;
const start = files => {
  put(files);
  git('switch', '-q', 'main');
  git('merge', '-q', 'work');
  git('switch', '-q', 'work');
};
const kept = name => JSON.parse(read(`${HOME}/${name}`));

test('two steps that prove twins of different files, and name values, merge with nothing to settle', () => {
  start({ [`${HOME}/proofs.json`]: head(), [`${HOME}/proofs/one.json`]: piece(line('08000100', 'a')) });
  both({ [`${HOME}/proofs/two.json`]: piece(line('08000200', 'b')), [`${HOME}/addresses/two.json`]: names({ gOne: '03000000' }) },
    { [`${HOME}/proofs/three.json`]: piece(line('08000210', 'c')), [`${HOME}/addresses/three.json`]: names({ gTwo: '03000004' }) });
  git('merge', '-q', '--no-edit', 'main');
  assert.deepEqual(['one', 'two', 'three'].map(each => kept(`proofs/${each}.json`).functions.length), [1, 1, 1]);
});

test('two steps on the same file keep both sides\' proofs and names in it', () => {
  start({ [`${HOME}/proofs.json`]: head(), [`${HOME}/proofs/one.json`]: piece(line('08000100', 'a')), [`${HOME}/addresses/one.json`]: names({ gOne: '03000000', gOld: '03000010' }) });
  both({ [`${HOME}/proofs/one.json`]: piece(line('08000100', 'a'), line('08000200', 'b')), [`${HOME}/addresses/one.json`]: names({ gOne: '03000000', gTwo: '03000004' }) },
    { [`${HOME}/proofs/one.json`]: piece(line('08000100', 'd'), line('08000210', 'c')), [`${HOME}/addresses/one.json`]: names({ gOne: '03000008', gOld: '03000010', gThree: '0300000C' }) });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  assert.deepEqual(kept('proofs/one.json').functions, [line('08000100', 'd'), line('08000210', 'c'), line('08000200', 'b')], 'main\'s first, then what only the branch has');
  assert.deepEqual(kept('addresses/one.json').addresses, { gOne: '03000008', gThree: '0300000C', gTwo: '03000004' }, 'main\'s where main changed it, and none the branch took out');
  assert.equal(git('ls-files', '--unmerged'), '');
});

test('a name both sides gave another address is for someone who reads both', () => {
  start({ [`${HOME}/addresses/one.json`]: names({ gOne: '03000000' }) });
  both({ [`${HOME}/addresses/one.json`]: names({ gOne: '03000004' }) }, { [`${HOME}/addresses/one.json`]: names({ gOne: '03000008' }) });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, [`${HOME}/addresses/one.json`]);
});

test('a branch from before each file of C had its own brings its proofs and names in, and loses none of main\'s', () => {
  const [one, two, three] = [line('08000100', 'a'), line('08000200', 'b'), line('08000300', 'c')];
  start({ [`${HOME}/proofs.json`]: head([one, two, three]), [`${HOME}/addresses.json`]: names({ gOne: '03000000', gTwo: '03000004' }) });
  // the branch proves a function again and a new one, and names a value; main has everything in pieces by now, and a
  // new proof and name of its own
  both({ [`${HOME}/proofs.json`]: head([one, line('08000200', '1'), three, line('08000400', '2')]), [`${HOME}/addresses.json`]: names({ gOne: '03000000', gTwo: '03000004', gMine: '03000008' }) },
    { [`${HOME}/proofs.json`]: head(), [`${HOME}/proofs/a.json`]: piece(one, two), [`${HOME}/proofs/b.json`]: piece(line('08000300', '3'), line('08000310', '4')),
      [`${HOME}/addresses.json`]: names({ gTwo: '03000004' }), [`${HOME}/addresses/a.json`]: names({ gOne: '03000000', gMain: '0300000C' }) });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  assert.deepEqual(kept('proofs/a.json').functions, [one, line('08000200', '1')]);
  assert.deepEqual(kept('proofs/b.json').functions, [line('08000300', '3'), line('08000310', '4')]);
  assert.deepEqual(kept('proofs.json').functions, [line('08000400', '2')], 'what only the branch has waits for proofs --place');
  assert.deepEqual([kept('addresses/a.json').addresses, kept('addresses.json').addresses], [{ gOne: '03000000', gMain: '0300000C' }, { gTwo: '03000004', gMine: '03000008' }]);
  // which update runs, and what it makes goes in the merge
  mkdirSync(join(cwd, HOME, 'proofs'), { recursive: true });
  writeFileSync(join(cwd, HOME, 'proofs/c.json'), piece(line('08000400', '2')));
  writeFileSync(join(cwd, HOME, 'proofs.json'), head());
  finishMerge(cwd, [], 'Merge main');
  assert.equal(git('status', '--porcelain'), '');
  assert.ok(git('ls-files').includes(`${HOME}/proofs/c.json`));
});

test('a branch with main in it has nothing to do', () => {
  assert.deepEqual(startMerge(cwd, 'main'), { upToDate: true, conflicts: [] });
  assert.equal(merging(cwd), false);
});

test('refuses with changes not committed, and touches nothing', () => {
  git('switch', '-q', 'main');
  put({ 'other.txt': 'x' });
  git('switch', '-q', 'work');
  writeFileSync(join(cwd, 'games/one/code.js'), 'changed\n');
  assert.throws(() => startMerge(cwd, 'main'), /Commit what you've changed/);
  assert.equal(merging(cwd), false);
  assert.equal(read('games/one/code.js'), 'changed\n');
});

test('conflicts in every file the tools write settle by themselves, and results get a file for each recording', () => {
  both({ 'docs/STATUS.md': readme('table mine'), [MAP]: 'map mine', [PORT]: 'port mine', [PROGRESS]: progress({ a: { matched: 5 }, b: { matched: 7 } }) },
    { 'docs/STATUS.md': readme('table main'), [MAP]: 'map main', [PORT]: 'port main', [PROGRESS]: progress({ a: { matched: 9 }, c: { matched: 3 } }) });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  assert.equal(git('diff', '--name-only', '--diff-filter=U'), '');
  assert.equal(read('docs/STATUS.md'), readme('table main'));
  assert.equal(read(MAP), 'map main');
  assert.equal(read(PORT), 'port main');
  assert.deepEqual(['a', 'b', 'c'].map(matched), [9, 7, 3]);
  assert.deepEqual(provedOnBothSides(cwd), ['one']);
});

test('the status doc\'s words on the branch stay when only main changed the table', () => {
  both({ 'docs/STATUS.md': readme('table mine', 'My words.') }, { 'docs/STATUS.md': readme('table main') });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  assert.equal(read('docs/STATUS.md'), readme('table main', 'My words.'));
});

test('words both sides changed are for a person', () => {
  both({ 'docs/STATUS.md': readme('table 0', 'My words.') }, { 'docs/STATUS.md': readme('table 0', 'Their words.') });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, ['docs/STATUS.md']);
  assert.equal(merging(cwd), true);
});

test('code is for a person, and the rest still settles, and a second run goes on', () => {
  both({ 'games/one/code.js': 'a\nmine\nc\n', [PORT]: 'port mine' }, { 'games/one/code.js': 'a\nmain\nc\n', [PORT]: 'port main' });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, ['games/one/code.js']);
  assert.equal(read(PORT), 'port main');
  assert.match(read('games/one/code.js'), /<<<<<<</);
  // still open, so a second run says the same
  assert.deepEqual(startMerge(cwd, 'main').conflicts, ['games/one/code.js']);
  writeFileSync(join(cwd, 'games/one/code.js'), 'a\nboth\nc\n');
  git('add', 'games/one/code.js');
  assert.deepEqual(startMerge(cwd, 'main'), { upToDate: false, conflicts: [] });
  keepMainsTable(cwd);
  finishMerge(cwd, ['one'], 'Merge main');
  assert.equal(merging(cwd), false);
  assert.equal(git('log', '-1', '--format=%s'), 'Merge main');
  assert.equal(git('rev-list', '--parents', '-1', 'HEAD').split(' ').length, 3);
  assert.equal(git('status', '--porcelain'), '');
});

// main and the branch with each recording's results in its own file, from the same start
function inFiles(files) {
  git('rm', '-q', PROGRESS);
  put({ [PROGRESS]: 'main\'s own 0', ...files });
  git('switch', '-q', 'main');
  git('merge', '-q', 'work');
  git('switch', '-q', 'work');
}

test('two that each proved another recording have nothing to settle, and one both proved is the better (#2781)', () => {
  inFiles({ [result('a')]: found(5), [result('b')]: found(5), [result('d')]: found(5) });
  both({ [result('a')]: found(6), [result('c')]: found(2), [result('d')]: found(9) }, { [result('b')]: found(7), [result('d')]: found(8), [PROGRESS]: 'main\'s own 1' });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  assert.deepEqual(['a', 'b', 'c', 'd'].map(matched), [6, 7, 2, 9]);
  assert.equal(read(PROGRESS), 'main\'s own 1');
  assert.deepEqual(provedOnBothSides(cwd), ['one']);
  keepMainsTable(cwd);
  finishMerge(cwd, ['one'], 'Merge main');
  assert.equal(git('status', '--porcelain'), '');
});

test('what main adds up by itself is no proof of the game, and the branch takes main\'s', () => {
  inFiles({ [result('a')]: found(5) });
  both({ [result('a')]: found(6), [PROGRESS]: 'the branch\'s' }, { [PROGRESS]: 'main\'s own 1' });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  assert.equal(read(PROGRESS), 'main\'s own 1');
  assert.deepEqual(provedOnBothSides(cwd), []);
});

test('a branch from before each recording had its file brings what it proved, and main\'s stay', () => {
  const PLAYED = 'games/one/proof/played.json';
  const played = sets => JSON.stringify({ original: 'x', places: 4, code: 'code', recordings: sets, content: {} });
  const was = { a: { matched: 5 }, b: { matched: 5 }, d: { matched: 5 }, e: { matched: 5 } };
  put({ [PROGRESS]: progress(was), [PLAYED]: played({ a: 'a0', b: 'b0' }) });
  git('switch', '-q', 'main');
  git('merge', '-q', 'work');
  git('switch', '-q', 'work');
  // the branch proves a further, plays b otherwise with as much matched, adds c and takes e out
  put({ [PROGRESS]: progress({ a: { matched: 8 }, b: { matched: 5 }, c: { matched: 2 }, d: { matched: 5 } }), [PLAYED]: played({ a: 'a1', b: 'b1', c: 'c1' }) });
  git('switch', '-q', 'main');
  git('rm', '-q', PLAYED);
  put({ [PROGRESS]: 'main\'s own', [result('a')]: found(6, { places: 4, ran: 'a2', code: '' }), [result('b')]: found(5, { places: 4, ran: 'b0', code: '' }), [result('d')]: found(9), [result('e')]: found(5) });
  git('switch', '-q', 'work');
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  assert.deepEqual(['a', 'b', 'c', 'd', 'e'].map(matched), [8, 5, 2, 9, null]);
  // what it played comes too, for `results --place` to follow
  assert.deepEqual(['a', 'b', 'c'].map(name => JSON.parse(read(result(name))).played), ['a1', 'b1', 'c1'].map(ran => ({ places: 4, ran })));
  assert.equal(read(PROGRESS), 'main\'s own');
  assert.equal(existsSync(join(cwd, PLAYED)), false);
  assert.deepEqual(provedOnBothSides(cwd), ['one']);
  // one that proved nothing of the game takes main's as they are
  git('merge', '--abort');
  git('switch', '-qc', 'other', 'HEAD~1');
  put({ 'other.txt': 'x' });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  assert.deepEqual(['a', 'b', 'c', 'd', 'e'].map(matched), [6, 5, null, 9, 5]);
  assert.deepEqual(provedOnBothSides(cwd), []);
});

test('a progress.json that isn\'t JSON is for a person', () => {
  both({ [PROGRESS]: 'not json mine' }, { [PROGRESS]: 'not json main' });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, [PROGRESS]);
});

test('with no conflict, the table and maps still end up as main\'s, so the branch stops changing them', () => {
  both({ 'docs/STATUS.md': readme('table mine'), [MAP]: 'map mine', 'docs/progress/stray.svg': 'stray' }, { 'other.txt': 'x' });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  keepMainsTable(cwd);
  finishMerge(cwd, [], 'Merge main');
  assert.equal(git('diff', '--name-only', 'main', 'HEAD'), '');
});

test('main\'s port map comes in too, and a version main doesn\'t have keeps its own (#2774)', () => {
  const NEW = 'games/one/c/proof/port-map.json', GONE = 'games/gone/proof/port-map.json';
  put({ [GONE]: 'port gone' });
  git('switch', '-q', 'main');
  git('merge', '-q', 'work');
  git('switch', '-q', 'work');
  git('rm', '-q', GONE);
  git('commit', '-qm', 'a game taken off');
  both({ [PORT]: 'port mine', [NEW]: 'port new' }, { 'other.txt': 'x' });
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  keepMainsTable(cwd);
  finishMerge(cwd, [], 'Merge main');
  assert.equal(git('diff', '--name-only', 'main', 'HEAD', '--', PORT), '');
  assert.equal(read(NEW), 'port new');
  assert.equal(existsSync(join(cwd, GONE)), false);
});

test('main having removed a map takes it off the branch, as a conflict', () => {
  put({ [MAP]: 'map mine' });
  git('switch', '-q', 'main');
  git('rm', '-q', MAP);
  git('commit', '-qm', 'gone');
  git('switch', '-q', 'work');
  assert.deepEqual(startMerge(cwd, 'main').conflicts, []);
  assert.equal(existsSync(join(cwd, MAP)), false);
});

test('a new game keeps its own map and the table written for it', () => {
  both({ 'games/two/entry.md': 'new', 'docs/progress/two.svg': 'two', [MAP]: 'map mine', 'docs/STATUS.md': readme('table with two') }, { 'other.txt': 'x' });
  startMerge(cwd, 'main');
  assert.deepEqual(newGames(cwd), ['two']);
  keepMainsTable(cwd, ['two']);
  finishMerge(cwd, [], 'Merge main');
  assert.equal(read('docs/progress/two.svg'), 'two');
  assert.equal(read(MAP), 'map 0');
  assert.equal(read('docs/STATUS.md'), readme('table with two'));
});

test('a branch with no progress.json of main\'s leaves nothing to prove twice', () => {
  both({ 'games/one/code.js': 'a\nb\nc\nd\n' }, { [PROGRESS]: progress({ a: { matched: 6 } }) });
  startMerge(cwd, 'main');
  assert.deepEqual(provedOnBothSides(cwd), []);
});

/** A pull request's branch from main, with a commit of its own, and the work branch checked out again. */
function pull(branch, files) {
  git('switch', '-q', 'main');
  git('switch', '-qc', branch);
  put(files);
  git('switch', '-q', 'work');
}
const more = (branch, files) => { git('switch', '-q', branch); put(files); git('switch', '-q', 'work'); };
const sha = ref => git('rev-parse', ref);
// GitHub, as far as builtOn asks it: the pull requests it lists for a commit, each one's facts and its newest commit.
// `listed` is false for one GitHub no longer lists by its commits, as one that merged and lost its branch
const github = pulls => ({
  pullsWith: commit => pulls.filter(each => each.listed !== false).filter(each => { try { git('merge-base', '--is-ancestor', commit, each.branch); return true; } catch { return false; } }).map(each => each.number),
  pullOf: number => pulls.find(each => each.number === number) ?? null,
  fetchHead: number => sha(pulls.find(each => each.number === number).branch),
});

test('a branch built on nothing has nothing under it', () => {
  put({ 'games/one/own.js': 'mine\n' });
  assert.deepEqual(builtOn(cwd, 'main', 'work', github([{ number: 12, branch: 'work', open: true }])), []);
});

test('a branch that merged a pull request in is built on it, and knows when that one has gone on', () => {
  pull('lower', { 'games/one/lower.js': 'one\n' });
  git('merge', '-q', '--no-ff', '--no-edit', 'lower');
  put({ 'games/one/own.js': 'mine\n' });
  const pulls = [{ number: 10, branch: 'lower', open: true }, { number: 12, branch: 'work', open: true }];
  assert.deepEqual(builtOn(cwd, 'main', 'work', github(pulls)), [{ number: 10, head: sha('lower'), has: true, inMain: false }]);
  more('lower', { 'games/one/lower.js': 'two\n' });
  assert.deepEqual(builtOn(cwd, 'main', 'work', github(pulls)), [{ number: 10, head: sha('lower'), has: false, inMain: false }]);
  // its newest commits come in like main does, and then the branch has them
  assert.deepEqual(startMerge(cwd, sha('lower')), { upToDate: false, conflicts: [] });
  finishMerge(cwd, [], 'Merge #10');
  assert.equal(read('games/one/lower.js'), 'two\n');
  assert.equal(builtOn(cwd, 'main', 'work', github(pulls))[0].has, true);
});

test('another piece built on the same pull request isn\'t under this one', () => {
  pull('lower', { 'games/one/lower.js': 'one\n' });
  git('merge', '-q', '--no-ff', '--no-edit', 'lower');
  git('switch', '-q', 'main');
  git('switch', '-qc', 'beside');
  git('merge', '-q', '--no-ff', '--no-edit', 'lower');
  put({ 'games/one/beside.js': 'theirs\n' });
  git('switch', '-q', 'work');
  const found = builtOn(cwd, 'main', 'work', github([{ number: 10, branch: 'lower', open: true }, { number: 11, branch: 'beside', open: true }, { number: 12, branch: 'work', open: true }]));
  assert.deepEqual(found.map(each => each.number), [10]);
});

test('one that merged is still brought in whole, and one closed without merging is left out', () => {
  pull('lower', { 'games/one/lower.js': 'one\n' });
  pull('dropped', { 'games/one/dropped.js': 'one\n' });
  git('merge', '-q', '--no-ff', '--no-edit', 'lower');
  git('merge', '-q', '--no-ff', '--no-edit', 'dropped');
  more('lower', { 'games/one/lower.js': 'two\n' });
  const found = builtOn(cwd, 'main', 'work', github([{ number: 10, branch: 'lower', open: false, merged: true }, { number: 9, branch: 'dropped', open: false, merged: false }]));
  assert.deepEqual(found, [{ number: 10, head: sha('lower'), has: false, inMain: false }]);
});

test('one GitHub no longer lists is found by what its merge is called', () => {
  pull('lower', { 'games/one/lower.js': 'one\n' });
  git('merge', '-q', '--no-ff', '-m', "Merge commit 'refs/pull/10/head' into work", 'lower');
  more('lower', { 'games/one/lower.js': 'two\n' });
  const gone = [{ number: 10, branch: 'lower', open: false, merged: true, listed: false }];
  assert.deepEqual(builtOn(cwd, 'main', 'work', github(gone)), [{ number: 10, head: sha('lower'), has: false, inMain: false }]);
  // and by the name update gives its own merges of it
  startMerge(cwd, sha('lower'));
  finishMerge(cwd, [], 'Merge #10, which this branch is built on');
  more('lower', { 'games/one/lower.js': 'three\n' });
  assert.deepEqual(builtOn(cwd, 'main', 'work', github(gone)), [{ number: 10, head: sha('lower'), has: false, inMain: false }]);
});

test('a number in a merge\'s name that isn\'t a pull request, or isn\'t that side\'s, is nothing', () => {
  pull('lower', { 'games/one/lower.js': 'one\n' });
  pull('other', { 'games/one/other.js': 'one\n' });
  git('merge', '-q', '--no-ff', '-m', "Merge branch 'pr77' into work", 'lower');
  assert.deepEqual(builtOn(cwd, 'main', 'work', github([{ number: 10, branch: 'lower', open: true, listed: false }])), []);
  // pull request 77 is another branch, which this side was never on
  assert.deepEqual(builtOn(cwd, 'main', 'work', github([{ number: 77, branch: 'other', open: true, listed: false }])), []);
});

// main takes a pull request as GitHub's squash does: one new commit with its changes, and none of its own commits
function squash(branch) {
  git('switch', '-q', 'main');
  git('merge', '-q', '--squash', branch);
  git('commit', '-qm', `${branch}, squashed`);
  git('switch', '-q', 'work');
  return sha('main');
}

test('a branch that took the other\'s commits with no merge of its own is found by what its pull request says', () => {
  pull('lower', { 'games/one/lower.js': 'one\n' });
  git('merge', '-q', '--ff-only', 'lower');
  put({ 'games/one/own.js': 'mine\n' });
  const pulls = [{ number: 10, branch: 'lower', open: true }, { number: 11, branch: 'other', open: true }];
  pull('other', { 'games/one/other.js': 'one\n' });
  assert.deepEqual(builtOn(cwd, 'main', 'work', github(pulls)), []);
  assert.deepEqual(builtOn(cwd, 'main', 'work', { ...github(pulls), stated: [10] }), [{ number: 10, head: sha('lower'), has: true, inMain: false }]);
  // one it names and carries nothing of isn't under it
  assert.deepEqual(builtOn(cwd, 'main', 'work', { ...github(pulls), stated: [11, 99] }), []);
});

test('once what it\'s built on is squashed into main, main comes in saying it holds it, and only the branch\'s own work is left', () => {
  pull('lower', { 'games/one/code.js': 'a\nlower\nc\n' });
  git('merge', '-q', '--no-ff', '-m', "Merge commit 'refs/pull/10/head' into work", 'lower');
  put({ 'games/one/code.js': 'a\nlower, and more\nc\n' });
  const pulls = [{ number: 10, branch: 'lower', open: false, merged: true, listed: false, mergedAs: squash('lower') }];
  assert.deepEqual(builtOn(cwd, 'main', 'work', github(pulls)), [{ number: 10, head: sha('lower'), has: true, inMain: true }]);
  // main alone conflicts in the line the branch changed on top of the pull request
  assert.deepEqual(startMerge(cwd, 'main').conflicts, ['games/one/code.js']);
  git('merge', '--abort');
  const told = holding(cwd, 'main', [sha('lower')], 'main, which holds #10');
  assert.equal(isHolding(cwd, told, 'main'), true);
  assert.equal(holding(cwd, 'main', [sha('lower')], 'main, which holds #10'), told);
  assert.deepEqual(startMerge(cwd, told), { upToDate: false, conflicts: [] });
  finishMerge(cwd, [], 'Merge main');
  assert.equal(read('games/one/code.js'), 'a\nlower, and more\nc\n');
  // the branch has main now, and the commit that told it so isn't taken for a pull request under it
  assert.deepEqual(startMerge(cwd, 'main'), { upToDate: true, conflicts: [] });
  let asked = 0;
  const found = builtOn(cwd, 'main', 'work', { ...github(pulls), pullsWith: () => { asked++; return []; } });
  assert.deepEqual([found.map(each => each.number), asked], [[10], 1]);
});

test('main holds nothing more when it has every commit already, and a plain commit isn\'t one that says so', () => {
  pull('lower', { 'games/one/lower.js': 'one\n' });
  git('switch', '-q', 'main');
  git('merge', '-q', '--no-ff', '--no-edit', 'lower');
  git('switch', '-q', 'work');
  assert.equal(holding(cwd, 'main', [sha('lower')], 'main, which holds #10'), 'main');
  assert.equal(isHolding(cwd, sha('lower'), 'main'), false);
});

test('a merge of main isn\'t a pull request the branch is built on', () => {
  both({ 'games/one/own.js': 'mine\n' }, { 'other.txt': 'x' });
  git('merge', '-q', '--no-ff', '--no-edit', 'main');
  let asked = 0;
  assert.deepEqual(builtOn(cwd, 'main', 'work', { pullsWith: () => { asked++; return []; }, pullOf: () => { asked++; return null; }, fetchHead: () => null }), []);
  assert.equal(asked, 0);
});

test('the command\'s words, in any order', () => {
  assert.deepEqual(optionsOf(['one']), { game: 'one', base: 'main' });
  assert.deepEqual(optionsOf(['one', '--base', 'other']), { game: 'one', base: 'other' });
  assert.deepEqual(optionsOf(['--base', 'other', 'one']), { game: 'one', base: 'other' });
  assert.equal(optionsOf(['--base', 'other']).game, undefined);
  assert.equal(optionsOf(['one', '--base']).base, undefined);
});

test('a new game adds only its own row to the table main has, however far behind the games\' folders it is (#1098)', () => {
  const row = (name, percent) => `| **[${name}](../games/${name}/)** | [${percent}](../docs/progress/${name}.svg) |`;
  const head = '| Dreamport | Code ported |\n| :--- | :--- |';
  const before = readme(`${head}\n${row('one/c', '21.94%')}\n${row('two', '5%')}`);
  // written whole, the table has one's new number too, which main's own workflow hasn't written yet
  const leading = readme(`${head}\n${row('new/c', '0%')}\n${row('one/c', '24.68%')}\n${row('two', '5%')}`);
  assert.equal(withRowOf(before, leading, 'new/c'), readme(`${head}\n${row('new/c', '0%')}\n${row('one/c', '21.94%')}\n${row('two', '5%')}`));
  // a game has one row, so its new version in C takes the place of the row it had, wherever the new one would go (#2040)
  const inC = readme(`${head}\n${row('one/c', '24.68%')}\n${row('two/c', '0%')}`);
  assert.equal(withRowOf(before, inC, 'two/c'), readme(`${head}\n${row('one/c', '21.94%')}\n${row('two/c', '0%')}`));
  assert.equal(withRowOf(before, leading, 'one/c'), null, 'a row the table has already');
  assert.equal(withRowOf(before, leading, 'other'), null, 'no row to add');
  assert.equal(withRowOf(readme(head), leading, 'new/c'), null, 'a table with no row to put it by');
});

test('the table has one row per game, with its numbers in C, from the most code ported to the least (#2040)', () => {
  const proof = (percent, parts) => ({ ported: { percent }, gameplay: { percent: parts * 10, proven: parts, total: 10, units: { played: 1, total: 2 } } });
  const entry = (title, issue) => ({ title, platform: 'Game Boy Advance', issue, lead: 'someone', ownCopy: { links: [{ label: 'Play', href: `https://example.test/${issue}/`, icon: 'play' }] } });
  const list = [
    // a game that started in JavaScript shows its version in C, however far its JavaScript one is
    { entry: entry('One Dreamport', 1), name: 'one', language: 'js', proof: proof(60, 6), versions: [{ name: 'one/c', language: 'c', proof: proof(5, 1) }] },
    { entry: entry('Two Dreamport', 2), name: 'two/c', language: 'c', proof: proof(40, 4), versions: [] },
    // a game with no version in C shows the one it has
    { entry: { ...entry('Three | Dreamport', 3), team: ['other'] }, name: 'three', language: 'js', proof: { ported: { percent: 20 } }, versions: [] },
  ];
  assert.deepEqual(shownOf(list[0]).name, 'one/c');
  assert.equal(table(list, 'o/r'), [
    '| Game | Console | Code ported | Gameplay proven | Lead | Try it |',
    '| :--- | :--- | :--- | :--- | :--- | :--- |',
    '| [Two](../games/two/c/) | Game Boy Advance | [40%](../games/two/README.md) | [40%, 4 of 10 parts](../docs/progress/two-c.svg) | someone | [▶&nbsp;Play](https://example.test/2/) |',
    '| [Three \\|](../games/three/) | Game Boy Advance | [20%](../games/three/README.md) | No parts listed yet | someone, with other | [▶&nbsp;Play](https://example.test/3/) |',
    '| [One](../games/one/c/) | Game Boy Advance | [5%](../games/one/README.md) | [10%, 1 of 10 parts](../docs/progress/one-c.svg) | someone | [▶&nbsp;Play](https://example.test/1/) |',
  ].join('\n'));
});

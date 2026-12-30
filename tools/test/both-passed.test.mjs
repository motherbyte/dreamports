// When `update` leaves out the checks both sides of a merge passed (../lib/both-passed.mjs, #2894), and `ready` those of
// files only the notes of which changed (#2912), on a made-up repository, with real merges.

import { afterEach, beforeEach, test } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { forget, lastPassed, notePassed, onlyNotesSince, passed, treeOf, whyAllAgain } from '../lib/both-passed.mjs';
import { buildLine } from '../lib/pull-request.mjs';
import { startMerge } from '../lib/merge-main.mjs';

const SRC = 'games/one/c/src', PROOFS = 'games/one/c/proof/proofs';
const ball = lines => `int ball(void)\n{\n${lines.map(line => `  ${line}\n`).join('')}}\n`;
let cwd, note;
const git = (...args) => execFileSync('git', args, { cwd, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] }).trim();
const write = files => {
  for (const [file, text] of Object.entries(files)) {
    mkdirSync(dirname(join(cwd, file)), { recursive: true });
    writeFileSync(join(cwd, file), text);
  }
};
const put = files => { write(files); git('add', '.'); git('commit', '-qm', 'step'); };

beforeEach(() => {
  cwd = mkdtempSync(join(tmpdir(), 'dp-both-'));
  note = join(cwd, '..', `${cwd.split(/[\\/]/).at(-1)}.json`);
  git('init', '-q', '-b', 'main');
  for (const [name, value] of [['user.name', 'Test'], ['user.email', '1+test@users.noreply.github.com'], ['core.autocrlf', 'false'], ['core.hooksPath', '.git/hooks'], ['commit.gpgsign', 'false']]) git('config', name, value);
  put({ [`${SRC}/ball.c`]: ball(['a();', 'b();', 'c();', 'd();', 'e();']), 'tools/check.mjs': '1\n', 'docs/STATUS.md': 'table 0\n', 'games/one/c/proof/port-map.json': '0\n' });
  git('switch', '-qc', 'work');
});
afterEach(() => { rmSync(cwd, { recursive: true, force: true }); rmSync(note, { force: true }); });

/** A change on the branch, which `ready` then passes, and one on main, merged and left open: why every check runs. */
function why(mine, theirs, { after = null } = {}) {
  put(mine);
  notePassed({ game: 'one/c', tree: treeOf(cwd) }, note);
  if (after) put(after);
  git('switch', '-q', 'main');
  put(theirs);
  git('switch', '-q', 'work');
  startMerge(cwd, 'main');
  return whyAllAgain('main', { cwd, last: lastPassed(note) });
}

test('two tasks that each add files of their own need nothing more, and main\'s own files don\'t count', () => {
  assert.equal(why({ [`${SRC}/walk.c`]: 'walk\n', 'docs/history/1.md': 'Since #1\n' },
    { [`${SRC}/run.c`]: 'run\n', 'games/two/entry.md': 'two\n', 'docs/STATUS.md': 'table 1\n', 'docs/progress/one.svg': 'map\n', 'games/one/c/proof/port-map.json': '1\n' }), null);
});

test('proofs both sides added to one file are update\'s to settle, and are checked every time', () => {
  const proofs = keys => `${JSON.stringify({ functions: keys.map(key => [key, 'bytes', 'a'.repeat(16), 'b'.repeat(16)]) }, null, 1)}\n`;
  put({ [`${PROOFS}/ball.json`]: proofs(['08000100']) });
  git('switch', '-q', 'main');
  git('merge', '-q', 'work');
  git('switch', '-q', 'work');
  put({ [`${PROOFS}/ball.json`]: proofs(['08000100', '08000200']) });
  notePassed({ game: 'one/c', tree: treeOf(cwd) }, note);
  git('switch', '-q', 'main');
  put({ [`${SRC}/run.c`]: 'run\n' });
  git('switch', '-q', 'work');
  startMerge(cwd, 'main');
  write({ [`${PROOFS}/ball.json`]: proofs(['08000100', '08000200', '08000300']) });
  assert.equal(whyAllAgain('main', { cwd, last: lastPassed(note) }), null);
});

test('every check runs when main has more than games\' files', () => {
  assert.match(why({ [`${SRC}/walk.c`]: 'walk\n' }, { 'tools/check.mjs': '2\n' }), /more than games' files, such as tools\/check\.mjs/);
});

test('and when the branch has', () => {
  assert.match(why({ 'src/page.astro': 'page\n' }, { [`${SRC}/run.c`]: 'run\n' }), /more than games' files, such as src\/page\.astro/);
});

test('every check runs when the two make a file neither had, by git\'s hand or a person\'s', () => {
  assert.match(why({ [`${SRC}/ball.c`]: ball(['z();', 'b();', 'c();', 'd();', 'e();']) }, { [`${SRC}/ball.c`]: ball(['a();', 'b();', 'c();', 'd();', 'y();']) }), /ball\.c isn't as either side had it/);
  git('checkout', '-q', 'MERGE_HEAD', '--', `${SRC}/ball.c`);
  assert.equal(whyAllAgain('main', { cwd, last: lastPassed(note) }), null, 'main\'s own file is one that passed');
  write({ [`${SRC}/late.c`]: 'written while the merge was open\n' });
  assert.match(whyAllAgain('main', { cwd, last: lastPassed(note) }), /late\.c isn't as either side had it/);
});

test('every check runs when the branch isn\'t what ready last passed', () => {
  assert.match(why({ [`${SRC}/walk.c`]: 'walk\n' }, { [`${SRC}/run.c`]: 'run\n' }, { after: { [`${SRC}/walk.c`]: 'changed since\n' } }), /isn't what ready last passed/);
  assert.match(whyAllAgain('main', { cwd, last: null }), /isn't what ready last passed/);
  assert.match(whyAllAgain('main', { cwd, last: { commit: git('rev-parse', 'HEAD'), check: true, build: true } }), /isn't what ready last passed/, 'one from before #2894 says no files');
});

test('files that aren\'t committed yet are the same once they are, and a merge that passed counts for the next', () => {
  write({ [`${SRC}/walk.c`]: 'walk\n' });
  const before = treeOf(cwd);
  assert.equal(git('status', '--porcelain'), `?? ${SRC}/walk.c`, 'and git\'s own index is as it was');
  write({ node_modules: 'as a link to another folder\'s packages is' });
  assert.equal(treeOf(cwd), before, 'the packages aren\'t the repository\'s');
  rmSync(join(cwd, 'node_modules'));
  git('add', '.');
  git('commit', '-qm', 'step');
  assert.equal(treeOf(cwd, 'HEAD'), before);
  notePassed({ game: 'one/c', tree: before, joined: true }, note);
  assert.ok(passed(before, lastPassed(note)));
  assert.equal(JSON.parse(readFileSync(note, 'utf8')).build, undefined, 'with no word of a build that didn\'t run');
});

test('only notes changed since every check passed, or something else did too', () => {
  const NOTE = 'games/one/notes/a-ball-rolls.md';
  put({ [NOTE]: 'a note\n', [`${SRC}/walk.c`]: '/* on */\n' });
  const since = (game = 'one/c') => onlyNotesSince(treeOf(cwd), game, { cwd, last: lastPassed(note) });
  assert.equal(since(), false, 'nothing passed here yet');
  notePassed({ game: 'one/c', tree: treeOf(cwd) }, note);
  assert.equal(since(), false, 'run again with nothing changed, everything runs');
  write({ [NOTE]: 'a note, said better\n' });
  assert.equal(since(), true);
  assert.equal(since('two/c'), false, 'another game\'s');
  // committed, with a new one and a kit's, it's the same
  put({ 'games/one/notes/another.md': 'new\n', 'kit/gba/notes/theirs.md': 'new\n' });
  assert.equal(since(), true);
  rmSync(join(cwd, NOTE));
  assert.equal(since(), true, 'and with one taken out');
  // anything else has everything run, words alone or not
  for (const file of [`${SRC}/walk.c`, 'games/one/entry.md', 'docs/history/1.md', 'docs/NOTES.md', 'tools/notes.mjs', 'games/one/notes/deep/a.md', 'games/one/notes/a.txt', 'games/one/c/notes/a.md']) {
    write({ [file]: '/* on we go */\n' });
    assert.equal(since(), false, file);
    rmSync(join(cwd, file));
    git('checkout', '-q', '--', '.');
    assert.equal(since(), true, `${file} as it was`);
  }
  // what passed as a merge of two sides counts, and what git has thrown away doesn't
  notePassed({ game: 'one/c', tree: lastPassed(note).tree, joined: true }, note);
  assert.equal(since(), true);
  notePassed({ game: 'one/c', tree: '1'.repeat(40) }, note);
  assert.equal(since(), false);
});

test('files about to be checked again haven\'t passed until they do', () => {
  const tree = treeOf(cwd);
  notePassed({ game: 'one/c', tree }, note);
  forget('1'.repeat(40), note);
  assert.equal(lastPassed(note).tree, tree, 'other files that passed still did');
  forget(tree, note);
  assert.equal(lastPassed(note), null);
});

test('the pull request\'s text says no more than what ran', () => {
  assert.match(buildLine({ check: true, build: true, reworded: true, game: 'one/c' }, 'one/c'), /passed\)\. Only notes changed since, and their own check passed$/);
  assert.equal(buildLine({ check: true, build: true, game: 'one/c' }, 'one/c'), '`npm run dp -- ready one/c` (`npm run check` and `npm run build` passed)');
  assert.match(buildLine({ joined: true, game: 'one/c' }, 'one/c'), /passed\) before `npm run dp -- update` brought main in, with what the two share checked after$/);
});

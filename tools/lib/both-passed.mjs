// When `update` can leave out the checks both sides of a merge have already passed (#2894). Tasks of functions made
// side by side each add files of their own, so main has nearly always moved for another by the time one goes out, and
// the type checks, the unit tests and the site's build read little a game's files change. A branch that passed `ready`
// and a main that passed its own checks can still break each other, so `ready` then checks what the two can break
// together (tools/check.mjs --joined, the game's own build, its proofs and its recordings), and the pull request's
// Check runs all of it on the two again before anything is merged. It's also how `ready` knows that nothing but a note
// changed since it passed (#2912).

import { execFileSync } from 'node:child_process';
import { copyFileSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { LOCAL, REPO } from './paths.mjs';
import { writtenOnMain } from './same-proof.mjs';
import { settlesItself } from './merge-main.mjs';

const STAMP = join(LOCAL, 'ready', 'last.json');
const git = (cwd, args, env = {}) => execFileSync('git', args, { cwd, encoding: 'utf8', maxBuffer: 2 ** 28, stdio: ['ignore', 'pipe', 'pipe'], env: { ...process.env, ...env } });
const paths = text => text.split('\0').filter(Boolean);
// the files two trees don't have the same
const between = (cwd, a, b) => paths(git(cwd, ['diff-tree', '-r', '-z', '--name-only', '--no-renames', a, b]));

// what main writes by itself from the other files, which comes in with every update and which nobody's work is
const mainsOwn = path => writtenOnMain(path) || path === 'docs/STATUS.md' || path.startsWith('docs/progress/');
// what a game's work changes: its own files, and the paragraph that says why
const isContent = path => path.startsWith('games/') || path.startsWith('docs/history/') || mainsOwn(path);

/**
 * All the repository's files, without what main writes by itself, as the name git gives a folder of them: a commit's,
 * or with none, the files as they are here now, committed or not. What git ignores is left out.
 */
export function treeOf(cwd = REPO, commit = null) {
  const index = join(LOCAL, 'tmp', `index-${process.pid}-whole`), own = { GIT_INDEX_FILE: index };
  mkdirSync(dirname(index), { recursive: true });
  try {
    if (commit) git(cwd, ['read-tree', commit], own);
    else {
      // git's own index, which knows the files it has read already, so only the changed ones are read
      copyFileSync(resolve(cwd, git(cwd, ['rev-parse', '--git-path', 'index']).trim()), index);
      git(cwd, ['add', '--all'], own);
    }
    // the packages can be a link here, which .gitignore's folder doesn't match
    const written = paths(git(cwd, ['ls-files', '-z'], own)).filter(path => mainsOwn(path) || path === 'node_modules');
    if (written.length) git(cwd, ['rm', '--cached', '-q', '--ignore-unmatch', '--', ...written], own);
    return git(cwd, ['write-tree'], own).trim();
  } finally {
    rmSync(index, { force: true });
  }
}

/** What passed last in this folder, as notePassed wrote it, or null. */
export function lastPassed(file = STAMP) {
  try {
    return JSON.parse(readFileSync(file, 'utf8'));
  } catch {
    return null;
  }
}

/** Notes that these files, a `tree` as treeOf gives one, passed: with `joined`, as two sides that each had, and with
 *  `reworded`, as files that had but for their notes. */
export function notePassed({ game, tree, joined = false, reworded = false }, file = STAMP) {
  mkdirSync(dirname(file), { recursive: true });
  writeFileSync(file, `${JSON.stringify({ game, tree, ...(joined ? { joined } : { check: true, build: true }), ...(reworded ? { reworded } : {}), at: new Date().toISOString() }, null, 2)}\n`);
}

/** Forgets what passed last when it's these files, which are about to be checked again: they may not pass now. */
export function forget(tree, file = STAMP) {
  if (lastPassed(file)?.tree === tree) rmSync(file, { force: true });
}

/** Whether what passed last is these files. */
export const passed = (tree, last = lastPassed()) => Boolean(last?.tree) && last.tree === tree && Boolean(last.joined || (last.check && last.build));

// a game's or a kit's note (docs/NOTES.md), which its own check reads, and of the rest only the test of `notes`
const NOTE = /^(?:games|kit)\/[^/]+\/notes\/[^/]+\.md$/;

/** Whether these files, a `tree` as treeOf gives one, are what passed last for this game but for notes, one at least. */
export function onlyNotesSince(tree, game, { cwd = REPO, last = lastPassed() } = {}) {
  if (!tree || !last || last.game !== game || last.tree === tree || !passed(last.tree, last)) return false;
  try {
    const changed = between(cwd, last.tree, tree);
    return changed.length > 0 && changed.every(path => NOTE.test(path));
  } catch {
    // git throws away a tree no commit has, in time
    return false;
  }
}

/**
 * Why a merge of main, `target`, left open in the folder, needs every check again, or null when both sides passed them
 * and nothing they share could change what those say: the branch as it was is what passed here `last`, the two differ
 * in nothing but games' files and what's written of them, and no file is one neither side had, but those `update`
 * settles by itself, whose own checks run every time.
 */
export function whyAllAgain(target, { cwd = REPO, last = lastPassed() } = {}) {
  const mine = treeOf(cwd, 'HEAD');
  if (!passed(mine, last)) return 'the branch as it was isn\'t what ready last passed in this folder';
  const theirs = treeOf(cwd, target), now = treeOf(cwd);
  const code = between(cwd, mine, theirs).find(path => !isContent(path));
  if (code) return `the two sides differ in more than games' files, such as ${code}`;
  const fromMain = new Set(between(cwd, theirs, now));
  const neither = between(cwd, mine, now).find(path => fromMain.has(path) && !settlesItself(path));
  return neither ? `${neither} isn't as either side had it` : null;
}

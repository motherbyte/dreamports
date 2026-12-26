// What `npm run dp -- update` does in git (tools/update.mjs): merges main into a branch and settles, with no one asked,
// the conflicts in files the tools write. Everything takes the repository's folder, so tools/test/merge-main.test.mjs
// can run it on a made-up repository.

import { execFileSync, spawnSync } from 'node:child_process';
import { existsSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { STATUS, sharedPart, splitTable, withShared } from '../readme.mjs';

const MAPS = 'docs/progress';
const MAP = /^docs\/progress\/[^/]+\.svg$/;
// a game's, or its version's in another language, such as games/sonic-battle/c/proof/ (src/lib/languages.mjs)
const PORT_MAP = /^games\/[^/]+(?:\/[^/]+)?\/proof\/port-map\.json$/;
const PROGRESS = /^games\/([^/]+(?:\/[^/]+)?)\/proof\/progress\.json$/;
// what was played of the original's code (lib/played.mjs), which prove writes again with progress.json
const PLAYED = /^games\/[^/]+(?:\/[^/]+)?\/proof\/played\.json$/;
const ENTRY = /^games\/([^/]+)\/entry\.md$/;
// each function's proof, in a version that keeps them (lib/proofs.mjs)
const PROOFS = /^games\/[^/]+(?:\/[^/]+)?\/proof\/proofs\.json$/;

const git = (cwd, args) => execFileSync('git', args, { cwd, encoding: 'utf8', maxBuffer: 2 ** 28, stdio: ['ignore', 'pipe', 'pipe'] }).trim();
const lines = text => text.split('\n').filter(Boolean);
const passes = (cwd, args) => spawnSync('git', args, { cwd, stdio: 'ignore' }).status === 0;

/** One side of a conflict: 1 where they parted, 2 the branch, 3 main. Null when that side has no such file. */
function side(cwd, number, file) {
  const shown = spawnSync('git', ['show', `:${number}:${file}`], { cwd, encoding: 'utf8', maxBuffer: 2 ** 28 });
  return shown.status === 0 ? shown.stdout : null;
}

const unmerged = cwd => lines(git(cwd, ['diff', '--name-only', '--diff-filter=U']));
export const merging = cwd => passes(cwd, ['rev-parse', '-q', '--verify', 'MERGE_HEAD']);

function write(cwd, file, text) {
  if (text === null) {
    git(cwd, ['rm', '--quiet', '--force', '--', file]);
    return;
  }
  writeFileSync(join(cwd, file), text);
  git(cwd, ['add', '--', file]);
}

/** Both sides' recordings, the one that matched more where both have it. `prove` writes all of it again; until then, what it finds is compared with the best anyone had. */
function bothProgress(ours, theirs) {
  const mine = JSON.parse(ours), main = JSON.parse(theirs);
  const recordings = { ...mine.recordings };
  for (const [name, row] of Object.entries(main.recordings ?? {})) {
    if (!recordings[name] || row.matched >= recordings[name].matched) recordings[name] = row;
  }
  return `${JSON.stringify({ ...main, recordings }, null, 2)}\n`;
}

/**
 * Both sides' proofs, a function to a line: each side proved its own functions, so a line only one side has stays.
 * Where both have one, the line is the side's that changed it since the two parted, which `base` holds: main's when
 * the branch left its line as it was, as main proved that function again, which it does when the function's file
 * changes there, and the branch's older line would be stale beside main's code (#2072). The branch's when the branch
 * changed it, or when there's no telling how it was, as it's of the branch's own code. A line that no longer holds
 * once the two are together is found by `npm run dp -- proofs --check`, which `ready` runs after the merge. The
 * functions that start as the original's do, its "starts", are kept the same way (#1916), with none for a function
 * the two together prove by the same bytes, as `match` keeps none there. A function either side lists as "removed",
 * its twin taken out on purpose (#2714), loses the line the other side left as it was, and stays proven, and off that
 * list, where the other side proved it since. The text is as lib/proofs.mjs writes it.
 */
function bothProofs(base, ours, theirs) {
  const mine = JSON.parse(ours), main = JSON.parse(theirs);
  let was = null;
  try {
    if (base !== null) was = JSON.parse(base);
  } catch {
    // a base nothing can read says nothing of how a line was
  }
  const keyed = lines => new Map((lines ?? []).map(line => [line[0], line]));
  const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
  const both = name => {
    const kept = keyed(main[name]), before = keyed(was?.[name]);
    for (const [key, line] of keyed(mine[name])) if (!kept.has(key) || !same(line, before.get(key))) kept.set(key, line);
    return kept;
  };
  const written = lines => [...lines.values()].sort(([a], [b]) => (a < b ? -1 : a > b ? 1 : 0)).map(line => `    ${JSON.stringify(line)}`);
  const lines = both('functions'), starts = both('starts');
  for (const key of [...starts.keys()]) if (lines.get(key)?.[1] === 'bytes') starts.delete(key);
  const removed = new Set([...mine.removed ?? [], ...main.removed ?? []]), before = keyed(was?.functions);
  for (const key of [...removed]) {
    if (lines.has(key) && !same(lines.get(key), before.get(key))) removed.delete(key);
    else for (const each of [lines, starts]) each.delete(key);
  }
  const text = written(lines), started = written(starts);
  const after = (started.length ? `,\n  "starts": [\n${started.join(',\n')}\n  ]` : '')
    + (removed.size ? `,\n  "removed": [\n${[...removed].sort().map(key => `    ${JSON.stringify(key)}`).join(',\n')}\n  ]` : '');
  return `{\n  "original": ${JSON.stringify(main.original)},\n  "from": ${JSON.stringify(main.from)},\n  "functions": [${text.length ? `\n${text.join(',\n')}\n  ` : ''}]${after}\n}\n`;
}

/** docs/STATUS.md with main's table and whichever side changed the words around it, or null when both did. */
function bothStatus(base, ours, theirs) {
  const [was, mine, main] = [base, ours, theirs].map(text => (text === null ? null : splitTable(text)));
  if (!was || !mine || !main) return null;
  const same = (a, b) => a.before === b.before && a.after === b.after;
  if (same(mine, was) || same(mine, main)) return theirs;
  return same(main, was) ? `${mine.before}${main.table}${mine.after}` : null;
}

/** The text a conflict in a file the tools write settles to, or undefined when it isn't one. */
function settled(cwd, file) {
  const [base, ours, theirs] = [1, 2, 3].map(number => side(cwd, number, file));
  if (MAP.test(file) || PORT_MAP.test(file) || PLAYED.test(file)) return theirs;
  if (PROGRESS.test(file) && ours !== null && theirs !== null) {
    try {
      return bothProgress(ours, theirs);
    } catch {
      return undefined;
    }
  }
  if (PROOFS.test(file) && ours !== null && theirs !== null) {
    try {
      return bothProofs(base, ours, theirs);
    } catch {
      return undefined;
    }
  }
  if (file === STATUS) return bothStatus(base, ours, theirs) ?? undefined;
  return undefined;
}

/**
 * Merges `main`, a commit, into the branch, leaving the merge uncommitted, or goes on with one already started.
 * { upToDate } when it has nothing to add, otherwise { conflicts }, the files only a person or an agent can settle.
 */
export function startMerge(cwd, main) {
  if (!merging(cwd)) {
    if (passes(cwd, ['merge-base', '--is-ancestor', main, 'HEAD'])) return { upToDate: true, conflicts: [] };
    const changed = git(cwd, ['status', '--porcelain', '--untracked-files=no']);
    if (changed) throw new Error(`Commit what you've changed first, so a merge can't touch it:\n${changed}`);
    const merge = spawnSync('git', ['merge', '--no-ff', '--no-commit', '--no-edit', main], { cwd, encoding: 'utf8' });
    if (merge.status !== 0 && !unmerged(cwd).length) throw new Error(`git couldn't merge main:\n${merge.stderr || merge.stdout}`);
  }
  const conflicts = [];
  for (const file of unmerged(cwd)) {
    const text = settled(cwd, file);
    if (text === undefined) conflicts.push(file);
    else write(cwd, file, text);
  }
  return { upToDate: false, conflicts };
}

/** The games the branch and main both proved, as their progress.json has to be measured again for each of them, with a
 *  version by its name, such as sonic-battle/c (git's * takes in the /). */
export function provedOnBothSides(cwd) {
  const parted = git(cwd, ['merge-base', 'HEAD', 'MERGE_HEAD']);
  const games = range => lines(git(cwd, ['diff', '--name-only', parted, range, '--', 'games/*/proof/progress.json'])).map(file => PROGRESS.exec(file)?.[1]).filter(Boolean);
  const main = new Set(games('MERGE_HEAD'));
  return games('HEAD').filter(game => main.has(game));
}

/** The games the branch brings that main doesn't have yet, whose first files carry its row and map. */
export function newGames(cwd) {
  return lines(git(cwd, ['diff', '--name-only', '--diff-filter=A', 'MERGE_HEAD', '--', 'games/*/entry.md'])).map(file => ENTRY.exec(file)[1]);
}

/**
 * The table in docs/STATUS.md and the progress maps are main's own, written after each merge by .github/workflows/readme.yml,
 * so a branch carries main's and the next merge has nothing to conflict over. A new game keeps its row, its map and
 * nothing else, as a game's first files have to have them, with the table just written with its row. The port maps are
 * main's own too (#2774), but a version's main doesn't have yet.
 */
export function keepMainsTable(cwd, games = []) {
  const onMain = new Set(lines(git(cwd, ['ls-tree', '-r', '--name-only', 'MERGE_HEAD', '--', MAPS])));
  for (const file of lines(git(cwd, ['ls-files', '--', MAPS]))) {
    if (onMain.has(file)) git(cwd, ['checkout', 'MERGE_HEAD', '--', file]);
    else if (!games.some(game => file === `${MAPS}/${game}.svg`)) git(cwd, ['rm', '--quiet', '--force', '--', file]);
  }
  for (const file of onMain) if (!existsSync(join(cwd, file))) git(cwd, ['checkout', 'MERGE_HEAD', '--', file]);
  const portMaps = lines(git(cwd, ['ls-tree', '-r', '--name-only', 'MERGE_HEAD', '--', 'games'])).filter(file => PORT_MAP.test(file) && existsSync(join(cwd, file)));
  if (portMaps.length) git(cwd, ['checkout', 'MERGE_HEAD', '--', ...portMaps]);
  if (games.length) return;
  const mine = splitTable(readFileSync(join(cwd, STATUS), 'utf8'));
  const main = splitTable(git(cwd, ['show', `MERGE_HEAD:${STATUS}`]));
  // and main's maps of shared code below it, which the same workflow draws
  const shared = main && sharedPart(main.after);
  if (mine && main) writeFileSync(join(cwd, STATUS), `${mine.before}${main.table}${shared === null ? mine.after : withShared(mine.after, shared)}`);
}

/**
 * Main as a commit that also says which merged pull requests it holds: `main`'s own files, with main and each of
 * `heads`, those pull requests' newest commits, as its parents, under `message`. A squashed merge shares no commits
 * with a branch built on what it squashed, so git compares the two from before either began, and every line the branch
 * changed on top of that pull request conflicts with main's copy of it. Merging this in main's place compares from the
 * pull request's own last commit, which leaves only what the branch and the rest of main both changed. Its date is
 * main's, so the same main and heads always give the same commit. Main itself when it has every one of them already.
 */
export function holding(cwd, main, heads, message) {
  const apart = heads.filter(head => !passes(cwd, ['merge-base', '--is-ancestor', head, main]));
  if (!apart.length) return main;
  const when = git(cwd, ['log', '-1', '--format=%cI', main]);
  const args = ['commit-tree', `${main}^{tree}`, '-p', main, ...apart.flatMap(head => ['-p', head]), '-m', message];
  return execFileSync('git', args, { cwd, encoding: 'utf8', env: { ...process.env, GIT_AUTHOR_DATE: when, GIT_COMMITTER_DATE: when } }).trim();
}

/** Whether `commit` is one `holding` made, of a commit `main` has: its files are its first parent's, which is main's. */
export const isHolding = (cwd, commit, main) => passes(cwd, ['merge-base', '--is-ancestor', `${commit}^1`, main])
  && git(cwd, ['rev-parse', `${commit}^{tree}`]) === git(cwd, ['rev-parse', `${commit}^1^{tree}`]);

/**
 * The pull requests a branch is built on. A piece that starts on top of another merges that one in, so its commits
 * hold a merge whose other side isn't main's, and that side was the other pull request's newest commit at the time.
 * `main` is the commit of main the branch is compared with, and `branch` its own name.
 *
 * Which pull request a side belongs to is asked two ways, as neither is enough alone. `pullsWith(commit)` gives the
 * numbers of the pull requests GitHub lists for a commit, which leaves out one that has merged and lost its branch.
 * The merge's own subject often names it, as in "Merge commit 'refs/pull/1029/head'", "Merge branch 'pr1014'" or
 * `update`'s own "Merge #1029, which this branch is built on". `pullOf(number)` gives one's { branch, open, merged,
 * mergedAs }, the last being the commit it became on main, or null when there's no such pull request, and
 * `fetchHead(number)` fetches its newest commit and gives it, or null. The side has to be one of that pull request's
 * own commits, on its first line of commits: one that only took the same commit in, as another piece built on the same
 * pull request did, isn't under this branch.
 *
 * `stated` holds the numbers the branch's own pull request names in its "Builds on #N" lines, for a branch that took
 * the other's commits with no merge of its own, as git does when that one already had all of main. Each counts when
 * the branch carries commits of it that main doesn't have.
 *
 * One closed without merging is left out, as nothing stands on it any more. Gives each { number, head, has, inMain }:
 * its newest commit, whether the branch has it already, and whether main holds the pull request, merged.
 */
export function builtOn(cwd, main, branch, { pullsWith, pullOf, fetchHead, stated = [] }) {
  const start = git(cwd, ['merge-base', 'HEAD', main]);
  const sides = new Map();
  for (const merge of lines(git(cwd, ['rev-list', '--merges', '--first-parent', `${start}..HEAD`]))) {
    const subject = git(cwd, ['log', '-1', '--format=%s', merge]);
    const named = [.../\b(?:pull\/|pr[/-]?)(\d+)\b|^Merge #(\d+), which this branch is built on/gi[Symbol.matchAll](subject)].map(found => Number(found[1] ?? found[2]));
    for (const side of git(cwd, ['rev-list', '--parents', '-n', '1', merge]).split(' ').slice(2)) {
      if (passes(cwd, ['merge-base', '--is-ancestor', side, main]) || isHolding(cwd, side, main)) continue;
      sides.set(side, [...(sides.get(side) ?? []), ...named]);
    }
  }
  const found = new Map();
  // one pull request, when something can still stand on it and `under(head)` finds the branch does
  const take = (number, under) => {
    if (found.has(number)) return;
    const pull = pullOf(number);
    if (!pull || pull.branch === branch || (!pull.open && !pull.merged)) return;
    const head = fetchHead(number);
    if (!head || !under(head)) return;
    const inMain = Boolean(pull.mergedAs) && passes(cwd, ['merge-base', '--is-ancestor', pull.mergedAs, main]);
    found.set(number, { number, head, has: passes(cwd, ['merge-base', '--is-ancestor', head, 'HEAD']), inMain });
  };
  for (const [side, named] of sides) {
    for (const number of new Set([...named, ...pullsWith(side)])) take(number, head => lines(git(cwd, ['rev-list', '--first-parent', head, `^${start}`])).includes(side));
  }
  for (const number of stated) take(number, head => !passes(cwd, ['merge-base', '--is-ancestor', git(cwd, ['merge-base', 'HEAD', head]), main]));
  return [...found.values()].sort((a, b) => a.number - b.number);
}

/** Commits the merge, with what the tools wrote for `games`. */
export function finishMerge(cwd, games, message) {
  git(cwd, ['add', '--update']);
  for (const game of games) git(cwd, ['add', '--', `games/${game}/proof`]);
  git(cwd, ['commit', '--quiet', '-m', message]);
}

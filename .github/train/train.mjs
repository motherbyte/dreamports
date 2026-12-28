// A train: one pull request that takes several finished ones to main in one merge (docs/TEAMS.md, A train). Its branch,
// train/<name> in this repository, starts at a commit of main and joins each of them with a merge commit of its own, at
// the very commit that passed its checks. Its text names each in a line "Builds on #<number>", as a stack's top does, so
// when it merges GitHub marks every one merged and closes its issue, as with a stack (#2034).
//
// node .github/train/train.mjs is what Builds on and Clips run on a train in place of their own reading, which goes by
// one step at a time. It passes only a train that is exactly what git gives by joining open pull requests, each of which
// passed Check and Clips by itself at that commit, so nothing rides that wasn't a pull request, and nothing in it was
// edited by hand. The train's own Check then tests all of it together. It fetches the history without the files, which
// takes seconds, reads GitHub, and runs nothing from any pull request.
//
// makeTrain here is also what makes one, so what makes a train and what checks it can't disagree.
import { spawnSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { github, namedBelow } from '../stack/stack.mjs';

export const BRANCH = 'train/';
/** The most it joins. */
export const MOST = 8;
/** What each pull request aboard passed by itself, at the commit it rides with. */
const PASSED = ['Check', 'Clips'];
// the checks main requires come from GitHub Actions, so one that anything else reports counts for nothing
const ACTIONS = 15368;
// git's own empty tree: with its attributes, joining goes by no .gitattributes, as on GitHub
const EMPTY = '4b825dc642cb6eb9a060e54bf8d69288fbee4904';

/** Whether a pull request, as GitHub's REST API has it, is a train: from a branch train/... of this repository, never a fork's. */
export const isTrain = pull => Boolean(pull.head?.ref?.startsWith(BRANCH) && pull.head.repo?.full_name && pull.head.repo.full_name === pull.base?.repo?.full_name);

/** git in a folder, with nobody's own settings, as those can change how it joins. Gives { status, out, err }. */
export function gitIn(folder, env = {}) {
  return (...args) => {
    const { status, stdout, stderr, error } = spawnSync('git', args, {
      cwd: folder, encoding: 'utf8', maxBuffer: 2 ** 28, env: { ...process.env, GIT_CONFIG_GLOBAL: '/dev/null', GIT_CONFIG_NOSYSTEM: '1', GIT_TERMINAL_PROMPT: '0', ...env },
    });
    if (error) throw error;
    return { status, out: stdout.trim(), err: stderr.trim() };
  };
}
function must(git, ...args) {
  const { status, out, err } = git(...args);
  if (status !== 0) throw new Error(`git ${args[0]}: ${err || `ended with ${status}`}`);
  return out;
}
const isAncestor = (git, older, newer) => {
  const { status, err } = git('merge-base', '--is-ancestor', older, newer);
  if (status > 1) throw new Error(`git merge-base: ${err}`);
  return status === 0;
};

/** What joining `theirs` to `ours` gives, with nothing checked out: { tree }, or { clash } with the files they can't agree on. */
export function couple(git, ours, theirs) {
  const { status, out, err } = git(`--attr-source=${EMPTY}`, 'merge-tree', '--write-tree', '--no-messages', '--name-only', ours, theirs);
  if (status !== 0 && status !== 1) throw new Error(`git merge-tree: ${err}`);
  const [tree, ...files] = out.split('\n');
  return status === 0 ? { tree } : { clash: [...new Set(files.filter(Boolean))] };
}

// ---- making one

/** Whether a pull request that changes `paths` rides with others. One that changes a kit, the tools, the workflows or the
 * site starts every test they reach, so it goes by itself and costs nobody else the wait. */
export const ridesWithOthers = paths => paths.length > 0 && paths.every(path => /^(games\/|docs\/|public\/media\/|README\.md$)/.test(path));

/** Joins `ready`, each { number, title, sha }, to `base` one after another, as `who` ({ name, email }). One that clashes
 * with those before it, or that they have already, stays behind. Gives { head, aboard, left: [{ number, clash }] }. */
export function makeTrain(git, { base, ready, who, most = MOST }) {
  const aboard = [], left = [];
  let head = must(git, 'rev-parse', '--verify', `${base}^{commit}`);
  for (const pull of ready) {
    if (aboard.length >= most) break;
    const joined = isAncestor(git, pull.sha, head) ? { clash: [] } : couple(git, head, pull.sha);
    if (!joined.tree) {
      left.push({ number: pull.number, clash: joined.clash });
      continue;
    }
    head = must(git, '-c', `user.name=${who.name}`, '-c', `user.email=${who.email}`, 'commit-tree', joined.tree, '-p', head, '-p', pull.sha, '-m', subjectOf(pull));
    aboard.push(pull);
  }
  return { head, aboard, left };
}
/** A join's one line, as squashing the pull request would write it. */
export const subjectOf = ({ number, title }) => `${title.replace(/\s+/g, ' ').trim()} (#${number})`;

/** A train's title and text, for `numbers`, every pull request that merges with it. */
export function textOf(numbers) {
  return {
    title: `ops: train of ${numbers.length} pull requests`,
    body: `Train of ${numbers.length} pull requests, each joined at the commit that passed its checks ([A train](https://github.com/motherbyte/dreamports/blob/main/docs/TEAMS.md#a-train)). It carries nothing of its own, and merging it merges each of them.\n\n${numbers.map(number => `Builds on #${number}`).join('\n')}\n`,
  };
}

// ---- checking one

/** The joins of a train from the first to the last, each { commit, before, brought, tree, subject }, and `problem` when
 * its branch has anything else on it. */
export function joinsOf(git, head, main) {
  const joins = [];
  for (let at = head; !isAncestor(git, at, main);) {
    const [tree, parents, subject] = must(git, 'show', '-s', '--format=%T%n%P%n%s', at).split('\n');
    const [before, brought, ...more] = parents.split(' ').filter(Boolean);
    if (!brought || more.length) return { joins, problem: `Commit ${at.slice(0, 8)} ("${subject}") doesn't join a pull request, and a train carries nothing of its own.` };
    joins.unshift({ commit: at, before, brought, tree, subject });
    if (joins.length > MOST) return { joins, problem: `It joins more than ${MOST} pull requests.` };
    at = before;
  }
  return { joins, problem: null };
}

// how a check ended at a commit, by its newest run, or null when it never ran
async function ended(gh, sha, name) {
  const { check_runs: runs = [] } = await gh.get(`/commits/${sha}/check-runs?check_name=${encodeURIComponent(name)}&per_page=100`) ?? {};
  const newest = runs.filter(run => run.name === name && run.app?.id === ACTIONS).sort((a, b) => b.id - a.id)[0];
  return newest ? newest.conclusion ?? newest.status : null;
}

/** Everything wrong with a train, a sentence for each, or nothing. `gh` is GitHub's API (stack.mjs), and `git` a
 * repository that has the train's commits and main's, whose commit `main` is. */
export async function trainProblems({ git, gh, pull, main }) {
  const problems = [];
  if (pull.base.ref !== 'main') return [`It goes to ${pull.base.ref}, and a train goes to main.`];
  const { joins, problem } = joinsOf(git, pull.head.sha, main);
  if (problem) return [problem];
  if (joins.length < 2) return [`It joins ${joins.length || 'no'} pull request${joins.length === 1 ? '' : 's'}, and a train joins two or more.`];

  const named = new Map();
  for (const number of namedBelow(pull.body)) named.set(number, number === pull.number ? null : await gh.get(`/pulls/${number}`));
  const aboard = new Set();
  for (const { commit, before, brought, tree, subject } of joins) {
    const short = commit.slice(0, 8);
    const rider = [...named.values()].find(each => each?.head?.sha === brought);
    if (!rider) {
      problems.push(`Commit ${short} ("${subject}") joins ${brought.slice(0, 8)}, which isn't the newest commit of any pull request its text names.`);
      continue;
    }
    aboard.add(rider.number);
    if (!subject.endsWith(` (#${rider.number})`)) problems.push(`Commit ${short} joins #${rider.number}, and its message doesn't end with (#${rider.number}).`);
    const joined = couple(git, before, brought);
    if (joined.tree !== tree) problems.push(joined.clash ? `#${rider.number} clashes with what the train had before it, in ${joined.clash.join(', ')}.` : `Commit ${short} isn't what joining #${rider.number} gives, so something in it was changed by hand.`);
    for (const name of PASSED) {
      const how = await ended(gh, brought, name);
      if (how !== 'success') problems.push(`#${rider.number} hasn't passed ${name} by itself at ${brought.slice(0, 8)}: ${how ?? 'it never ran'}.`);
    }
    // what it stands on rides too, or has merged; with neither, Builds on says whose commits it carries
    let waits = false;
    for (const number of namedBelow(rider.body)) {
      const under = named.get(number) ?? await gh.get(`/pulls/${number}`);
      if (under?.state !== 'open') continue;
      waits = true;
      if (!named.has(number)) problems.push(`#${rider.number} builds on #${number}, which isn't on the train.`);
    }
    if (!waits) {
      const how = await ended(gh, brought, 'Builds on');
      if (how !== 'success') problems.push(`#${rider.number} hasn't passed Builds on by itself at ${brought.slice(0, 8)}: ${how ?? 'it never ran'}.`);
    }
  }
  for (const [number, each] of named) {
    if (!each) problems.push(`Its text names #${number}, which isn't another pull request.`);
    else if (each.state !== 'open') problems.push(`#${number} isn't open.`);
    else if (each.draft) problems.push(`#${number} is a draft.`);
    else if (each.base.ref !== 'main') problems.push(`#${number} goes to ${each.base.ref}, and not to main.`);
    // the lower one of a stack rides inside the one that carries it
    else if (!aboard.has(number) && !joins.some(({ brought }) => git('cat-file', '-e', `${each.head.sha}^{commit}`).status === 0 && isAncestor(git, each.head.sha, brought))) problems.push(`Its text names #${number}, whose newest commit isn't on the train.`);
  }
  return problems;
}

/** The history of this repository in `folder`, without its files, with the train's commits too. git asks for the few files
 * two pull requests both changed when it joins them. */
function fetchHistory(folder, url, sha) {
  must(gitIn(folder), 'clone', '-q', '--bare', '--filter=blob:none', '--single-branch', '--branch', 'main', url, 'history.git');
  const git = gitIn(join(folder, 'history.git'));
  must(git, 'fetch', '-q', '--filter=blob:none', 'origin', sha);
  return git;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const { pull_request: pull } = JSON.parse(readFileSync(process.env.GITHUB_EVENT_PATH, 'utf8'));
  const repository = process.env.GITHUB_REPOSITORY;
  if (!isTrain(pull)) throw new Error(`#${pull.number} isn't a train, so nothing here checks it.`);
  const folder = mkdtempSync(join(tmpdir(), 'train-'));
  try {
    const git = fetchHistory(folder, `https://github.com/${repository}.git`, pull.head.sha);
    const problems = await trainProblems({ git, gh: github({ repository, token: process.env.GH_TOKEN }), pull, main: 'refs/heads/main' });
    for (const problem of problems) console.log(`::error title=Train::${problem}`);
    if (problems.length) process.exitCode = 1;
    else console.log(`Every pull request aboard passed by itself, and the train is what git gives by joining them: ${[...namedBelow(pull.body)].map(number => `#${number}`).join(', ')}.`);
  } finally {
    rmSync(folder, { recursive: true, force: true });
  }
}

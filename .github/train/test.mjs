// Tests of trains (train.mjs): that one made of pull requests that passed by themselves is let through, and that nothing
// else is, on real git repositories made here, against a stand-in for GitHub. npm run check runs them.
import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { after, test } from 'node:test';
import { parse } from 'yaml';
import { MOST, couple, gitIn, isTrain, joinsOf, makeTrain, ridesWithOthers, textOf, trainProblems } from './train.mjs';

const REPOSITORY = 'someone/dreamports';
const WHO = { name: 'Someone', email: 'someone@example.com' };
const folders = [];
after(() => folders.forEach(folder => rmSync(folder, { recursive: true, force: true })));

// a repository with main, and a pull request for each of `changes`: { number: { files, on, body, ... } }
function made(changes) {
  const folder = mkdtempSync(join(tmpdir(), 'dp-train-'));
  folders.push(folder);
  const git = gitIn(folder, { GIT_AUTHOR_NAME: WHO.name, GIT_AUTHOR_EMAIL: WHO.email, GIT_COMMITTER_NAME: WHO.name, GIT_COMMITTER_EMAIL: WHO.email });
  const run = (...args) => {
    const { status, out, err } = git(...args);
    assert.equal(status, 0, `git ${args.join(' ')}: ${err}`);
    return out;
  };
  const commit = (files, message) => {
    for (const [path, text] of Object.entries(files)) {
      mkdirSync(dirname(join(folder, path)), { recursive: true });
      writeFileSync(join(folder, path), text);
    }
    run('add', ...Object.keys(files));
    run('commit', '-q', '--no-verify', '-m', message);
    return run('rev-parse', 'HEAD');
  };
  run('init', '-q', '-b', 'main');
  const lines = Array.from({ length: 30 }, (_, i) => `line ${i}`);
  const main = commit({ 'games/one/a.c': `${lines.join('\n')}\n`, 'games/two/b.c': 'b\n' }, 'main');
  const pulls = new Map(), checks = new Map();
  for (const [number, { files, on, body = '', ...more }] of Object.entries(changes)) {
    run('checkout', '-q', '--detach', on ? pulls.get(on).head.sha : main);
    const sha = commit(files, `work on ${number}`);
    pulls.set(Number(number), { number: Number(number), title: `feat: change ${number} (#${number}0)`, state: 'open', draft: false, body, base: { ref: 'main' }, head: { sha }, ...more });
    checks.set(sha, { Check: 'success', Clips: 'success', 'Builds on': on ? 'failure' : 'success' });
  }
  const gh = {
    async get(path) {
      let found;
      if ((found = /^\/pulls\/(\d+)$/.exec(path))) return pulls.get(Number(found[1])) ?? null;
      if ((found = /^\/commits\/(\w+)\/check-runs\?check_name=([^&]+)&per_page=100$/.exec(path))) {
        const name = decodeURIComponent(found[2]), how = checks.get(found[1])?.[name];
        return { check_runs: (Array.isArray(how) ? how : how ? [{ id: 1, conclusion: how, app: { id: 15368 } }] : []).map(run => ({ name, ...run })) };
      }
      throw new Error(`The stand-in for GitHub has no answer for ${path}.`);
    },
  };
  const ready = (...numbers) => numbers.map(number => ({ number, title: pulls.get(number).title, sha: pulls.get(number).head.sha }));
  const train = (head, numbers) => ({ number: 99, body: textOf(numbers).body, base: { ref: 'main' }, head: { sha: head } });
  const problems = (head, numbers) => trainProblems({ git, gh, pull: train(head, numbers), main: 'refs/heads/main' });
  return { git, run, commit, main, pulls, checks, ready, problems, lines };
}
const line = (lines, at, text) => `${lines.map((each, i) => (i === at ? text : each)).join('\n')}\n`;
// three that have nothing to do with each other, two of them in one file, far apart
function three() {
  const lines = Array.from({ length: 30 }, (_, i) => `line ${i}`);
  return made({ 1: { files: { 'games/one/a.c': line(lines, 2, 'first') } }, 2: { files: { 'games/one/a.c': line(lines, 27, 'last') } }, 3: { files: { 'games/two/b.c': 'c\n' } } });
}

test('a train of pull requests that passed by themselves is let through, and has the work of each', async () => {
  const { git, run, main, ready, problems } = three();
  const { head, aboard, left } = makeTrain(git, { base: main, ready: ready(1, 2, 3), who: WHO });
  assert.deepEqual([aboard.map(({ number }) => number), left], [[1, 2, 3], []]);
  assert.deepEqual(await problems(head, [1, 2, 3]), []);
  const file = run('show', `${head}:games/one/a.c`);
  assert.ok(file.includes('first') && file.includes('last'));
  assert.equal(run('show', `${head}:games/two/b.c`), 'c');
  assert.equal(run('log', '--first-parent', '--format=%s|%an <%ae>', `${main}..${head}`).split('\n').at(-1), 'feat: change 1 (#10) (#1)|Someone <someone@example.com>');
  // main moving on since changes nothing of what it is
  run('checkout', '-q', 'main');
  run('commit', '-q', '--no-verify', '--allow-empty', '-m', 'later');
  assert.deepEqual(await problems(head, [1, 2, 3]), []);
});

test('one that clashes stays behind, and the rest go', async () => {
  const { git, main, ready, problems } = made({ 1: { files: { 'games/two/b.c': 'one\n' } }, 2: { files: { 'games/two/b.c': 'two\n' } }, 3: { files: { 'games/one/new.c': 'x\n' } } });
  const { head, aboard, left } = makeTrain(git, { base: main, ready: ready(1, 2, 3), who: WHO });
  assert.deepEqual([aboard.map(({ number }) => number), left], [[1, 3], [{ number: 2, clash: ['games/two/b.c'] }]]);
  assert.deepEqual(await problems(head, [1, 3]), []);
  assert.deepEqual(await problems(head, [1, 2, 3]), ['Its text names #2, whose newest commit isn\'t on the train.']);
});

test('it takes no more than it holds', () => {
  const { git, main, ready } = made(Object.fromEntries(Array.from({ length: MOST + 2 }, (_, i) => [i + 1, { files: { [`games/one/${i}.c`]: 'x\n' } }])));
  assert.equal(makeTrain(git, { base: main, ready: ready(...Array.from({ length: MOST + 2 }, (_, i) => i + 1)), who: WHO }).aboard.length, MOST);
  const long = makeTrain(git, { base: main, ready: ready(...Array.from({ length: MOST + 2 }, (_, i) => i + 1)), who: WHO, most: MOST + 1 });
  assert.match(joinsOf(git, long.head, main).problem, /more than 8/);
});

test('nothing changed by hand rides', async () => {
  const { git, run, commit, main, ready, problems } = three();
  const { head } = makeTrain(git, { base: main, ready: ready(1, 2), who: WHO });
  // a commit of its own on top
  run('checkout', '-q', '--detach', head);
  assert.deepEqual(await problems(commit({ 'games/two/b.c': 'mine\n' }, 'a small fix'), [1, 2]), [`Commit ${run('rev-parse', '--short=8', 'HEAD')} ("a small fix") doesn't join a pull request, and a train carries nothing of its own.`]);
  // a join with something more in it
  const other = commit({ 'games/one/more.c': 'more\n' }, 'x');
  const sly = run('commit-tree', `${other}^{tree}`, '-p', `${head}^1`, '-p', `${head}^2`, '-m', 'feat: change 2 (#20) (#2)');
  assert.match((await problems(sly, [1, 2])).join(' '), /isn't what joining #2 gives, so something in it was changed by hand/);
  // a join of what no pull request has
  const stray = makeTrain(git, { base: main, ready: [...ready(1), { number: 2, title: 'feat: change 2 (#20)', sha: other }], who: WHO });
  assert.match((await problems(stray.head, [1, 2])).join(' '), /isn't the newest commit of any pull request its text names/);
  // a clash settled by hand
  const clash = made({ 1: { files: { 'games/two/b.c': 'one\n' } }, 2: { files: { 'games/two/b.c': 'two\n' } } });
  const first = makeTrain(clash.git, { base: clash.main, ready: clash.ready(1), who: WHO }).head;
  const settled = clash.run('commit-tree', `${first}^{tree}`, '-p', first, '-p', clash.pulls.get(2).head.sha, '-m', 'feat: change 2 (#20) (#2)');
  assert.deepEqual(await clash.problems(settled, [1, 2]), ['#2 clashes with what the train had before it, in games/two/b.c.']);
});

test('each one aboard is open, no draft, at its newest commit, and passed by itself there', async () => {
  const { git, main, pulls, checks, ready, problems } = three();
  const { head } = makeTrain(git, { base: main, ready: ready(1, 2), who: WHO });
  const [one] = [pulls.get(1)], sha = one.head.sha;
  const saying = async () => (await problems(head, [1, 2])).join(' ');
  one.state = 'closed';
  assert.equal(await saying(), '#1 isn\'t open.');
  Object.assign(one, { state: 'open', draft: true });
  assert.equal(await saying(), '#1 is a draft.');
  Object.assign(one, { draft: false, base: { ref: 'other' } });
  assert.equal(await saying(), '#1 goes to other, and not to main.');
  Object.assign(one, { base: { ref: 'main' }, head: { sha: main } });
  assert.match(await saying(), /isn't the newest commit of any pull request/);
  one.head = { sha };
  for (const name of ['Check', 'Clips', 'Builds on']) {
    const passed = checks.get(sha);
    checks.set(sha, { ...passed, [name]: 'failure' });
    assert.equal(await saying(), `#1 hasn't passed ${name} by itself at ${sha.slice(0, 8)}: failure.`);
    checks.set(sha, { ...passed, [name]: undefined });
    assert.match(await saying(), /it never ran\.$/);
    // the newest run decides, and only one of GitHub Actions
    checks.set(sha, { ...passed, [name]: [{ id: 5, conclusion: null, status: 'in_progress', app: { id: 15368 } }, { id: 4, conclusion: 'success', app: { id: 15368 } }] });
    assert.match(await saying(), /in_progress\.$/);
    checks.set(sha, { ...passed, [name]: [{ id: 9, conclusion: 'success', app: { id: 1 } }] });
    assert.match(await saying(), /it never ran\.$/);
    checks.set(sha, passed);
  }
  assert.equal(await saying(), '');
});

test('a stack rides whole, through its top', async () => {
  const { git, main, pulls, ready, problems } = made({ 1: { files: { 'games/one/x.c': 'x\n' } }, 2: { files: { 'games/one/y.c': 'y\n' }, on: 1, body: 'Builds on #1' }, 3: { files: { 'games/two/b.c': 'c\n' } } });
  const { head } = makeTrain(git, { base: main, ready: ready(2, 3), who: WHO });
  assert.deepEqual(await problems(head, [1, 2, 3]), []);
  assert.deepEqual(await problems(head, [2, 3]), ['#2 builds on #1, which isn\'t on the train.']);
  // one that has the other's commits and doesn't say so fails Builds on by itself
  pulls.get(2).body = '';
  assert.match((await problems(head, [2, 3])).join(' '), /^#2 hasn't passed Builds on by itself/);
  // with the lower one joined first, the top brings only the rest
  pulls.get(2).body = 'Builds on #1';
  assert.deepEqual(await problems(makeTrain(git, { base: main, ready: ready(1, 2, 3), who: WHO }).head, [1, 2, 3]), []);
});

test('a train joins two or more, into main, and names nothing else', async () => {
  const { git, main, ready, problems } = three();
  assert.deepEqual(await problems(makeTrain(git, { base: main, ready: ready(1), who: WHO }).head, [1]), ['It joins 1 pull request, and a train joins two or more.']);
  assert.deepEqual(await problems(main, [1]), ['It joins no pull requests, and a train joins two or more.']);
  const { head } = makeTrain(git, { base: main, ready: ready(1, 2), who: WHO });
  assert.deepEqual(await problems(head, [1, 2, 77, 99]), ['Its text names #77, which isn\'t another pull request.', 'Its text names #99, which isn\'t another pull request.']);
  assert.deepEqual(await trainProblems({ pull: { base: { ref: 'other' } } }), ['It goes to other, and a train goes to main.']);
});

test('joining goes by no .gitattributes, as on GitHub', () => {
  const { git, run, commit, main } = made({});
  run('checkout', '-q', '--detach', main);
  const base = commit({ '.gitattributes': '*.c merge=union\n' }, 'attributes');
  const one = commit({ 'games/two/b.c': 'one\n' }, 'one');
  run('checkout', '-q', '--detach', base);
  assert.deepEqual(couple(git, one, commit({ 'games/two/b.c': 'two\n' }, 'two')), { clash: ['games/two/b.c'] });
});

test('only a branch of this repository is a train', () => {
  const pull = (ref, from = REPOSITORY) => ({ head: { ref, repo: from && { full_name: from } }, base: { ref: 'main', repo: { full_name: REPOSITORY } } });
  assert.deepEqual([isTrain(pull('train/1')), isTrain(pull('feat/1-train/x')), isTrain(pull('train/1', 'else/dreamports')), isTrain(pull('train/1', null))], [true, false, false, false]);
});

test('what starts every test goes by itself', () => {
  assert.equal(ridesWithOthers(['games/sonic-advance/c/src/a.c', 'docs/history/1.md', 'public/media/a.mp4', 'README.md']), true);
  for (const path of ['kit/gba/c/a.c', 'tools/match.mjs', '.github/workflows/check.yml', 'src/pages/index.astro', 'worker/index.ts', 'package.json']) assert.equal(ridesWithOthers(['games/one/a.c', path]), false, path);
  assert.equal(ridesWithOthers([]), false);
});

test('Builds on and Clips check a train, in place of their own reading, and can only read', () => {
  for (const [name, job, own] of [['builds-on', 'builds-on', 'node .github/builds-on/builds-on.mjs'], ['clips', 'clips', 'node tools/clips-check.mjs']]) {
    const { permissions, jobs } = parse(readFileSync(new URL(`../workflows/${name}.yml`, import.meta.url), 'utf8'));
    assert.deepEqual(permissions, { checks: 'read', contents: 'read', 'pull-requests': 'read' });
    const { env, steps } = jobs[job];
    assert.equal(env.TRAIN, '${{ startsWith(github.event.pull_request.head.ref, \'train/\') && github.event.pull_request.head.repo.full_name == github.repository }}');
    assert.equal(steps.find(({ run }) => run === 'node .github/train/train.mjs').if, 'env.TRAIN == \'true\'');
    assert.equal(steps.find(({ run }) => run === own).if, 'env.TRAIN != \'true\'');
  }
});

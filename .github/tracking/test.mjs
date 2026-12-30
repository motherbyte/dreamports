// Tests of portable milestone and label tracking (docs/TRACKING.md): the script in
// .github/workflows/project-tracking.yml itself, run as it is against a stand-in for GitHub. npm run check runs them.
import assert from 'node:assert/strict';
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { after, test } from 'node:test';
import { fileURLToPath, pathToFileURL } from 'node:url';

const REPO = join(dirname(fileURLToPath(import.meta.url)), '..', '..');
const REPOSITORY = 'someone/dreamports';
const ROOT = `https://api.github.com/repos/${REPOSITORY}`;

// the workflow's script: what its step gives node, between the two NODE lines, without the step's indent
const workflow = readFileSync(join(REPO, '.github', 'workflows', 'project-tracking.yml'), 'utf8').split('\n');
const first = workflow.findIndex(line => line.trim() === 'node --input-type=module <<\'NODE\'');
const last = workflow.findIndex((line, index) => index > first && line.trim() === 'NODE');
const indent = workflow[first].length - workflow[first].trimStart().length;
const SCRIPT = workflow.slice(first + 1, last).map(line => line.slice(indent)).join('\n');

const folder = mkdtempSync(join(tmpdir(), 'tracking-'));
after(() => rmSync(folder, { recursive: true, force: true }));

/** A stand-in for GitHub's API with these issues and pull requests, with zero /milestones endpoints. */
function github(records) {
  const all = records.map(record => ({ state: 'open', milestone: null, body: '', ...record, labels: (record.labels ?? []).map(name => ({ name })) }));
  const knownLabels = new Set(['documentation', 'research', 'implementation', 'bug', 'enhancement', 'operations', 'needs-tracking']);
  const answer = (body, status = 200) => new Response(body === null ? null : JSON.stringify(body), { status });
  return {
    records: all,
    knownLabels,
    async fetch(url, { method = 'GET', body } = {}) {
      const { pathname, searchParams } = new URL(url);
      const path = pathname.slice(new URL(ROOT).pathname.length), sent = body ? JSON.parse(body) : undefined;
      const found = /^\/issues\/(\d+)(\/labels(?:\/([\w:-]+))?)?$/.exec(path), record = found && all.find(each => each.number === Number(found[1]));
      const page = list => answer(searchParams.get('page') === '1' ? list : []);
      if (method === 'GET' && path === '/labels') return page([...knownLabels].map(name => ({ name })));
      if (method === 'POST' && path === '/labels') {
        knownLabels.add(sent.name);
        return answer(sent, 201);
      }
      if (method === 'GET' && path === '/issues') return page(all.filter(each => searchParams.get('state') === 'all' || each.state === 'open'));
      if (method === 'GET' && found && !found[2]) return record ? answer(record) : answer({}, 404);
      if (method === 'POST' && record && found[2] === '/labels') {
        record.labels.push(...sent.labels.map(name => ({ name })));
        return answer(record.labels);
      }
      if (method === 'DELETE' && record && found[3]) {
        record.labels = record.labels.filter(label => label.name !== found[3]);
        return answer(null, 204);
      }
      throw new Error(`The stand-in for GitHub has no answer for ${method} ${path}.`);
    },
  };
}

let runs = 0;
async function run(records) {
  const site = github(records), file = name => join(folder, `${runs}-${name}`);
  runs += 1;
  writeFileSync(file('event.json'), JSON.stringify({ issue: { number: records[0].number } }));
  writeFileSync(file('tracking.mjs'), SCRIPT);
  Object.assign(process.env, { GITHUB_REPOSITORY: REPOSITORY, GITHUB_EVENT_PATH: file('event.json'), GITHUB_EVENT_NAME: 'issues', GH_TOKEN: 'none', GITHUB_STEP_SUMMARY: file('summary.md') });
  const real = globalThis.fetch;
  globalThis.fetch = site.fetch;
  try {
    await import(pathToFileURL(file('tracking.mjs')).href);
  } finally {
    globalThis.fetch = real;
  }
  return number => {
    const record = site.records.find(each => each.number === number);
    const names = record.labels.map(label => label.name);
    return {
      milestone: names.find(name => name.startsWith('milestone:')) ?? null,
      waits: names.includes('needs-tracking'),
      labels: names,
    };
  };
}

test('a record gets its portable milestone:<slug> label without needing GitHub native milestones', async () => {
  const of = await run([
    { number: 1, title: 'fix: one', body: '### Milestone\n\nM8 — Lighter tools, on any console\n' },
    { number: 2, title: 'fix: two', body: 'Milestone: One Dreamport\n' },
    { number: 3, title: 'fix: three', body: 'Milestone: M10\n' },
    { number: 4, title: 'fix: four', body: 'Milestone: M1 — First version\n' },
    { number: 5, title: 'enh: five', body: 'Already labeled.', labels: ['milestone:m8'] },
  ]);
  assert.equal(of(1).milestone, 'milestone:m8');
  assert.equal(of(1).waits, false);
  assert.equal(of(2).milestone, 'milestone:one-dreamport');
  assert.equal(of(2).waits, false);
  assert.equal(of(3).milestone, 'milestone:m10');
  assert.equal(of(4).milestone, 'milestone:m1');
  assert.equal(of(5).milestone, 'milestone:m8');
  assert.equal(of(5).waits, false);
});

test('an issue with no milestone line or label gets needs-tracking, except game/kit tasks', async () => {
  const of = await run([
    { number: 1, title: 'fix: one', body: 'Nothing about it.' },
    { number: 2, title: 'fix: two', body: 'Milestone: <same milestone as the primary issue>\n' },
    { number: 3, title: 'Task: a part', body: '### Game folder\n\none\n' },
  ]);
  assert.deepEqual([of(1).milestone, of(1).waits], [null, true]);
  assert.deepEqual([of(2).milestone, of(2).waits], [null, true]);
  assert.deepEqual([of(3).milestone, of(3).waits], [null, false]);
});

test('a pull request inherits its issue\'s portable milestone label and clears needs-tracking', async () => {
  const of = await run([
    { number: 1, title: 'feat: the kit', body: 'Milestone: One Dreamport\n' },
    { number: 2, title: 'feat: the kit (#1)', body: 'Closes #1\n', pull_request: {}, labels: ['needs-tracking'] },
    { number: 3, title: 'fix: historical', body: 'Nothing about it.', milestone: { number: 9, title: 'M8 — Lighter tools, on any console' }, labels: ['needs-tracking'] },
  ]);
  assert.deepEqual([of(2).milestone, of(2).waits], ['milestone:one-dreamport', false]);
  assert.deepEqual([of(3).milestone, of(3).waits], ['milestone:m8', false]);
});

test('a train is left alone, as each pull request it carries is tracked by itself', async () => {
  const of = await run([
    { number: 1, title: 'feat: one', body: 'Milestone: M8\n' },
    { number: 2, title: 'feat: two', body: 'Milestone: M9\n' },
    { number: 3, title: 'ops: train of 2 pull requests', body: 'Train of 2 pull requests, each joined at the commit that passed its checks.\n\nBuilds on #4\nBuilds on #5\n', pull_request: {}, labels: ['needs-tracking'] },
    { number: 4, title: 'feat: one (#1)', body: 'Closes #1\n', pull_request: {} },
    { number: 5, title: 'feat: two (#2)', body: 'A train of 2 pull requests.\n', pull_request: {} },
  ]);
  assert.deepEqual([of(3).milestone, of(3).waits], [null, false]);
  assert.deepEqual([of(4).milestone, of(4).waits], ['milestone:m8', false]);
  assert.equal(of(5).waits, true);
});

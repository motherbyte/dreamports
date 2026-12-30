// Tests of what runs again when GitHub finds no Mac for a job on main (macs.mjs): which builds are, which are left as
// they are, when it gives up, and that it looks after every workflow with a Mac job. npm run check runs them, against a
// stand-in for GitHub.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { fileURLToPath } from 'node:url';
import { parse } from 'yaml';
import { COMPARES, TRIES, look, macWorkflows, stay } from './macs.mjs';

const WORKFLOWS = fileURLToPath(new URL('../workflows/', import.meta.url));
const workflow = file => parse(readFileSync(`${WORKFLOWS}${file}`, 'utf8'));
const NONE = 'The job was not acquired by Runner of type hosted even after multiple attempts';

const job = (id, name, conclusion, more = {}) => ({ id, name, conclusion, runner_name: 'GitHub Actions 1', steps: [{}], labels: ['ubuntu-24.04'], ...more });
const lost = (id, name = 'Mac (NES)', more = {}) => job(id, name, 'cancelled', { runner_name: '', steps: [], labels: ['macos-latest'], ...more });
const build = (id, more = {}) => ({ id, name: `Build ${id}`, html_url: `https://github.com/r/${id}`, event: 'push', status: 'completed', conclusion: 'failure', run_attempt: 1, ...more });

// a stand-in for GitHub: each workflow's builds, newest first, each build's jobs and what GitHub says on a job
function stand({ builds, jobs = {}, says = {}, after = () => {} }) {
  const gh = {
    again: [],
    async get(path) {
      const [, file] = /^\/actions\/workflows\/([^/]+)\/runs\?branch=main&/.exec(path) ?? [];
      if (file) return { workflow_runs: builds[file] ?? [] };
      const [, run] = /^\/actions\/runs\/(\d+)\/jobs\?filter=latest&/.exec(path) ?? [];
      if (run) return { jobs: jobs[run] ?? [] };
      const [, id] = /^\/check-runs\/(\d+)\/annotations$/.exec(path) ?? [];
      assert.ok(id, path);
      return [{ message: says[id] ?? NONE }];
    },
    async post(path) {
      const [, run] = /^\/actions\/runs\/(\d+)\/rerun-failed-jobs$/.exec(path) ?? [];
      assert.ok(run, path);
      gh.again.push(Number(run));
      const found = Object.values(builds).flat().find(each => each.id === Number(run));
      Object.assign(found, { status: 'queued', conclusion: null, run_attempt: found.run_attempt + 1 });
      after(found);
    },
  };
  return gh;
}
const looked = async given => {
  const gh = stand(given), said = [];
  const waiting = await look({ gh, files: Object.keys(given.builds), log: text => said.push(text) });
  return { again: gh.again, waiting, said: said.join('\n') };
};

test('a build that failed only for want of a Mac runs again, with what compares the computers', async () => {
  const jobs = { 1: [job(10, 'Linux (NES)', 'success'), lost(11), job(12, 'Same on Linux, a Mac and Windows (NES)', 'failure')] };
  const { again, waiting, said } = await looked({ builds: { 'nes.yml': [build(1)] }, jobs });
  assert.deepEqual([again, waiting], [[1], ['nes.yml']]);
  assert.match(said, /Build 1 .* runs again, try 2 of 12: Mac \(NES\) got no Mac\./);
});

test('a build with a failure of its own is left red, and so is one a person or a newer build stopped', async () => {
  const own = await looked({ builds: { 'nes.yml': [build(1)] }, jobs: { 1: [lost(11), job(12, 'Windows (NES)', 'failure')] } });
  assert.deepEqual([own.again, own.waiting], [[], []]);
  assert.match(own.said, /stays as it is: Mac \(NES\) got no Mac, but Windows \(NES\) failed/);
  // a Mac job that ran and failed
  assert.deepEqual((await looked({ builds: { 'nes.yml': [build(1)] }, jobs: { 1: [job(11, 'Mac (NES)', 'failure', { labels: ['macos-latest'] })] } })).again, []);
  // one that waited for a Mac when someone stopped it, with a failure elsewhere or not
  assert.deepEqual((await looked({ builds: { 'nes.yml': [build(1)] }, jobs: { 1: [lost(11)] }, says: { 11: 'The operation was canceled.' } })).again, []);
  assert.deepEqual((await looked({ builds: { 'nes.yml': [build(1, { conclusion: 'cancelled' })] }, jobs: { 1: [lost(11)] } })).again, []);
});

test('only the newest build of a workflow on main counts', async () => {
  const jobs = { 1: [lost(11)], 2: [lost(21)], 3: [lost(31)] };
  assert.deepEqual((await looked({ builds: { 'nes.yml': [build(2, { conclusion: 'success' }), build(1)] }, jobs })).again, []);
  // one that hasn't ended says so itself when it does, unless it was run again here
  const first = await looked({ builds: { 'nes.yml': [build(2, { status: 'in_progress', conclusion: null }), build(1)] }, jobs });
  assert.deepEqual([first.again, first.waiting], [[], []]);
  const second = await looked({ builds: { 'nes.yml': [build(2, { status: 'in_progress', conclusion: null, run_attempt: 2 }), build(1)] }, jobs });
  assert.deepEqual([second.again, second.waiting], [[], ['nes.yml']]);
  // a fork's pull request from a branch called main isn't main's
  assert.deepEqual((await looked({ builds: { 'nes.yml': [build(3, { event: 'pull_request' }), build(1)] }, jobs })).again, [1]);
});

test('it stays until a Mac turns up, or gives up after the last try and says so', async () => {
  for (const luck of [4, Infinity]) {
    const said = [], builds = { 'nes.yml': [build(1)], 'gb.yml': [build(2, { conclusion: 'success' })] };
    let clock = 0, looks = 0;
    const gh = stand({ builds, jobs: { 1: [lost(11)] } });
    await stay({
      gh, files: Object.keys(builds), log: text => said.push(text), now: () => clock,
      async sleep(ms) {
        clock += ms;
        // each try ends by the second look after it
        const run = builds['nes.yml'][0];
        if (++looks % 2 === 0) Object.assign(run, { status: 'completed', conclusion: run.run_attempt >= luck ? 'success' : 'failure' });
      },
    });
    assert.equal(gh.again.length, Math.min(luck, TRIES) - 1);
    assert.equal(/tried 12 times and Mac \(NES\) got no Mac, so it stays red/.test(said.at(-1)), luck === Infinity);
  }
});

test('GitHub not answering once is looked at again, and always is an error', async () => {
  const builds = { 'nes.yml': [build(1, { conclusion: 'success' })] }, gh = stand({ builds });
  const get = gh.get;
  let calls = 0;
  gh.get = path => (++calls === 1 ? Promise.reject(new Error('HTTP 502')) : get(path));
  await stay({ gh, files: ['nes.yml'], log() {}, sleep: async () => {} });
  assert.equal(calls, 2);
  gh.get = () => Promise.reject(new Error('HTTP 502'));
  await assert.rejects(stay({ gh, files: ['nes.yml'], log() {}, sleep: async () => {} }), /502/);
});

test('it looks after every workflow with a Mac job, and knows which jobs compare the computers', () => {
  const files = macWorkflows(WORKFLOWS);
  assert.ok(files.includes('mac.yml') && files.length >= 10);
  const { on, permissions, jobs } = workflow('macs.yml');
  assert.deepEqual([...on.workflow_run.workflows].sort(), files.map(file => workflow(file).name).sort());
  assert.deepEqual(on.workflow_run.branches, ['main']);
  assert.deepEqual(permissions, { contents: 'read' });
  assert.deepEqual(jobs.again.permissions, { actions: 'write', checks: 'read', contents: 'read' });
  for (const file of files) {
    const all = Object.entries(workflow(file).jobs);
    const macs = all.filter(([, each]) => JSON.stringify([each['runs-on'], each.strategy ?? null]).includes('macos-')).map(([id]) => id);
    assert.ok(macs.length, file);
    for (const [id, each] of all) assert.equal(COMPARES.test(each.name), [each.needs ?? []].flat().some(need => macs.includes(need)), `${file}'s ${id} job is named for what it waits on`);
  }
});

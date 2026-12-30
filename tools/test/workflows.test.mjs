// What GitHub does when a workflow is started again while it runs (.github/workflows/).
// Run with: node --test tools/test/workflows.test.mjs

import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { parse } from 'yaml';
import { REPO } from '../lib/paths.mjs';

const FOLDER = join(REPO, '.github', 'workflows');
const workflows = readdirSync(FOLDER).filter(name => name.endsWith('.yml')).map(name => ({ ...parse(readFileSync(join(FOLDER, name), 'utf8')), name }));

test('a build of main is never cancelled by the next merge, and one of a pull request is by its next push (#2764)', () => {
  // one that cancels nothing anywhere, as the mirror's, has nothing to keep apart
  const both = workflows.filter(({ on, concurrency }) => on.push?.branches?.includes('main') && 'pull_request' in on && concurrency?.['cancel-in-progress'] !== false);
  for (const console of ['gba.yml', 'mac.yml', 'launcher.yml']) assert.ok(both.some(({ name }) => name === console), `${console} builds both`);
  for (const { name, concurrency } of both) {
    // main's runs share one group and a pull request's another, or one could hold up or cancel the other
    assert.match(concurrency?.group ?? '', /^[\w-]+-\$\{\{ github\.ref \}\}$/, `${name}: a group for each branch`);
    assert.equal(concurrency['cancel-in-progress'], '${{ github.ref != \'refs/heads/main\' }}', `${name}: cancels anywhere but on main`);
  }
  const groups = both.map(({ concurrency }) => concurrency.group);
  assert.equal(new Set(groups).size, groups.length, 'each workflow has a group of its own');
});

test("main's long tests take turns in eleven places, and a pull request's never wait for them (#2925)", () => {
  // each by itself already: one build of the caches, one of the site and one copy to Codeberg at a time
  const alone = ['cache.yml', 'live-site.yml', 'mirror-codeberg.yml'];
  const places = new Set(), own = new Set(), without = [];
  for (const { name, on, jobs } of workflows.filter(each => each.on.push?.branches?.includes('main') && !alone.includes(each.name))) {
    for (const [id, job] of Object.entries(jobs)) {
      const long = !(job['timeout-minutes'] <= 5);
      if (!long) continue;
      if (!job.concurrency) {
        without.push(`${name}: ${id}`);
        continue;
      }
      const called = `${name}: ${id}`, { group, queue, 'cancel-in-progress': cancels } = job.concurrency;
      // or the third to come would cancel the second, and its test would never run
      assert.equal(queue, 'max', `${called}: every one waits its turn`);
      assert.ok(!cancels, `${called}: cancels nothing`);
      if (!('pull_request' in on)) {
        places.add(group);
        continue;
      }
      const [, place, matrix, mine, given] = /^\$\{\{ github\.ref == 'refs\/heads\/main' && (?:'(main-[\w-]+)'|format\('main-\{0\}', matrix\.(\w+)\)) \|\| format\('([\w-]+(?:-\{\d\})+)', (.+)\) \}\}$/.exec(group) ?? [];
      assert.ok(mine, `${called}: ${group}`);
      const several = job.strategy?.matrix.include;
      for (const each of several ?? [{}]) {
        assert.ok(place || each[matrix], `${called}: a place for each`);
        places.add(place ?? `main-${each[matrix]}`);
      }
      // a group of its own for each job of each run, or two of a pull request's would take turns
      const values = given.split(', ');
      assert.equal(values.at(-1), 'github.run_id', called);
      assert.equal(mine.match(/\{\d\}/g).length, values.length, called);
      assert.equal(values.length, several ? 2 : 1, called);
      for (const each of several ?? [{}]) {
        const group = mine.replace('{0}', several ? each[/^matrix\.(\w+)$/.exec(values[0])[1]] : '');
        assert.ok(!own.has(group), `${called}: ${group} is another's too`);
        own.add(group);
      }
    }
  }
  assert.deepEqual(without, [], 'a long job on main needs a place, as its workflow\'s others have');
  // GitHub gives this repository 20 jobs at once, so nine are left for pull requests
  assert.ok(places.size <= 11, [...places].join(', '));
  assert.ok([...places].filter(place => place.startsWith('main-mac-')).length <= 4, 'GitHub gives five Macs');
});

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

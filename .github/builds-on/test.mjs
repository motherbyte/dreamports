// Tests of what a pull request builds on (builds-on.mjs): which older ones it shares commits with, the ones its text
// names, what it says of each, and that what it asks GitHub doesn't grow with the pull requests open. npm run check
// runs them, against a stand-in for GitHub.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { parse } from 'yaml';
import { buildsOn, graphql, problemsWith } from './builds-on.mjs';

// a stand-in for GitHub: pull requests { number, state, merged_at, commits }, with GraphQL's pages of 50 and 100
function stand(pulls) {
  const asked = { graphql: 0, rest: [] };
  const page = (all, after, size, node) => {
    const from = Number(after ?? 0), end = from + size;
    return { pageInfo: { hasNextPage: end < all.length, endCursor: String(end) }, nodes: all.slice(from, end).map(node) };
  };
  const shown = commits => ({ number, commits: all }) => ({ number, commits: page(all, commits, 100, oid => ({ commit: { oid } })) });
  return {
    asked,
    async ask(query, { number, after, commits }) {
      asked.graphql++;
      if (number) return { pullRequest: shown(commits)(pulls.find(each => each.number === number)) };
      assert.match(query, /states: OPEN, first: 50/);
      return { pullRequests: page(pulls.filter(({ state }) => state === 'open'), after, 50, shown(commits)) };
    },
    gh: {
      async get(path) {
        asked.rest.push(path);
        return pulls.find(({ number }) => path === `/pulls/${number}`) ?? null;
      },
    },
  };
}
const pull = (number, commits, more = {}) => ({ number, state: 'open', merged_at: null, body: '', commits, ...more });
const many = (count, name) => Array.from({ length: count }, (_, i) => `${name}${i}`);
const found = async (pulls, mine) => {
  const { asked, ask, gh } = stand(pulls);
  return { asked, bases: (await buildsOn({ ask, gh, pull: mine })).map(({ number }) => number) };
};

test('it builds on each older open pull request it shares a commit with, and on no newer, closed or other one', async () => {
  const mine = pull(5, ['a', 'b', 'mine']);
  const pulls = [pull(1, ['x']), pull(2, ['a']), pull(3, ['b', 'y']), pull(4, ['a'], { state: 'closed' }), mine, pull(6, ['a', 'b', 'mine', 'z'])];
  assert.deepEqual((await found(pulls, mine)).bases, [2, 3]);
  assert.deepEqual((await found(pulls, pulls[0])).bases, []);
});

test('it builds on each one its text names, whatever became of it, and not on itself or one that isn\'t there', async () => {
  const mine = pull(9, ['mine', 'a'], { body: 'Closes #3\nBuilds on #2\n  builds on #4\nBuilds on #9\nBuilds on #77\nIt builds on #5.' });
  const pulls = [pull(2, ['a']), pull(4, ['old'], { state: 'closed', merged_at: '2026-12-01T00:00:00Z' }), pull(5, ['c']), mine];
  const { bases, asked } = await found(pulls, mine);
  assert.deepEqual(bases, [2, 4]);
  assert.deepEqual(asked.rest, ['/pulls/4', '/pulls/77'], 'one it carries is known already');
});

test('what it says goes by whether each has merged', () => {
  assert.deepEqual(problemsWith([]), []);
  assert.deepEqual(problemsWith([pull(1, [], { state: 'closed', merged_at: '2026-12-01T00:00:00Z' })]), []);
  const [open, closed, ...rest] = problemsWith([pull(2, []), pull(3, [], { state: 'closed' })]);
  assert.match(open, /^It builds on #2, which hasn't merged yet/);
  assert.match(closed, /^It builds on #3, which was closed without merging/);
  assert.deepEqual(rest, []);
});

test('a hundred open pull requests take two questions, and one with many commits is read to its end', async () => {
  const mine = pull(500, ['mine', 'shared']);
  const pulls = [...many(99, '').map((_, i) => pull(i + 1, [`c${i}`])), mine];
  const plain = await found(pulls, mine);
  assert.deepEqual([plain.bases, plain.asked.graphql, plain.asked.rest], [[], 2, []]);
  pulls[70] = pull(71, [...many(230, 'long'), 'shared']);
  const long = await found(pulls, mine);
  assert.deepEqual([long.bases, long.asked.graphql], [[71], 4]);
  // its own past the first hundred count as well
  const big = pull(600, [...many(150, 'big'), 'c3']);
  assert.deepEqual((await found([...pulls, big], big)).bases, [4]);
  // and one that closed before this ran again has its own read by itself
  assert.deepEqual((await found(pulls.slice(0, 99), mine).catch(error => error.name)), 'TypeError');
  assert.deepEqual((await found([...pulls.slice(0, 99), { ...mine, state: 'closed' }], mine)).bases, [71]);
});

test('GitHub too slow is asked again, and an answer with an error is one', async () => {
  const answers = [], waits = [];
  const ask = graphql({ repository: 'one/two', token: 'x', sleep: async ms => waits.push(ms), fetch: async (_, { body }) => {
    assert.deepEqual(JSON.parse(body).variables, { owner: 'one', name: 'two', after: null });
    const [status, said] = answers.shift();
    return new Response(JSON.stringify(said), { status });
  } });
  answers.push([502, {}], [200, { data: { repository: { fine: true } } }]);
  assert.deepEqual([await ask('query', { after: null }), waits], [{ fine: true }, [2000]]);
  answers.push([200, { data: { repository: null }, errors: [{ message: 'Resource not accessible' }] }]);
  await assert.rejects(ask('query', { after: null }), /Resource not accessible/);
  answers.push([502, {}], [502, {}], [502, {}]);
  await assert.rejects(ask('query', { after: null }), /HTTP 502/);
  answers.push([403, {}]);
  await assert.rejects(ask('query', { after: null }), /HTTP 403/);
});

test('the workflow runs it on every change of a pull request, and can only read', () => {
  const { on, permissions, jobs } = parse(readFileSync(new URL('../workflows/builds-on.yml', import.meta.url), 'utf8'));
  assert.deepEqual(on.pull_request.types, ['opened', 'synchronize', 'reopened', 'edited', 'ready_for_review']);
  assert.deepEqual(permissions, { checks: 'read', contents: 'read', 'pull-requests': 'read' });
  assert.equal(jobs['builds-on'].name, 'Builds on');
  assert.equal(jobs['builds-on'].steps.at(-1).run, 'node .github/builds-on/builds-on.mjs');
});

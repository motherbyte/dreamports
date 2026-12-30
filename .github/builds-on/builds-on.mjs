// Whether a pull request builds on one that hasn't merged (docs/TEAMS.md, Building on a piece in review): an older open
// pull request whose commits it carries, or one its text names in a line "Builds on #<number>". The workflow,
// .github/workflows/builds-on.yml, runs it on every push and every edit of a pull request's text.
//
// The commits of every open pull request come from one question to GitHub's GraphQL API for each 50 of them. One
// question for each of them, on every run, grew with the square of the pull requests open: with 30, an hour's runs asked
// 640 of the 1,000 questions the repository's workflows share (#2768).
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { github, namedBelow } from '../stack/stack.mjs';

// the most pull requests one text can name
const NAMED = 20;
const COMMITS = 'commits(first: 100, after: $commits) { pageInfo { hasNextPage endCursor } nodes { commit { oid } } }';
const OPEN = `query($owner: String!, $name: String!, $after: String, $commits: String) { repository(owner: $owner, name: $name) {
  pullRequests(states: OPEN, first: 50, after: $after) { pageInfo { hasNextPage endCursor } nodes { number ${COMMITS} } } } }`;
const ONE = `query($owner: String!, $name: String!, $number: Int!, $commits: String) { repository(owner: $owner, name: $name) {
  pullRequest(number: $number) { number ${COMMITS} } } }`;

/** Asks GitHub's GraphQL API about one repository: `ask(query, variables)` gives its `repository`. */
export function graphql({ repository, token, fetch = globalThis.fetch, sleep = ms => new Promise(done => setTimeout(done, ms)) }) {
  const [owner, name] = repository.split('/');
  return async (query, variables) => {
    for (let tries = 1; ; tries++) {
      const response = await fetch('https://api.github.com/graphql', {
        method: 'POST', headers: { Authorization: `Bearer ${token}`, 'Content-Type': 'application/json' },
        body: JSON.stringify({ query, variables: { owner, name, ...variables } }), signal: AbortSignal.timeout(30000),
      });
      // a big question is now and then too slow for it, and answered the next time
      if (response.status >= 500 && tries < 3) {
        await sleep(2000 * tries);
        continue;
      }
      if (!response.ok) throw new Error(`GitHub GraphQL API: HTTP ${response.status} ${await response.text()}`);
      const { data, errors } = await response.json();
      if (errors?.length || !data?.repository) throw new Error(`GitHub GraphQL API: ${errors?.map(({ message }) => message).join(', ') || 'no answer'}`);
      return data.repository;
    }
  };
}

// a pull request's commits, from what an answer has of them and, past the first hundred, the pages after it, until
// `enough` says one of them settles it
async function commitsOf(ask, { number, commits }, enough = () => false) {
  const all = [];
  for (let page = commits; ;) {
    all.push(...page.nodes.map(({ commit }) => commit.oid));
    if (!page.pageInfo.hasNextPage || all.some(enough)) return all;
    page = (await ask(ONE, { number, commits: page.pageInfo.endCursor })).pullRequest.commits;
  }
}

/** The pull requests `pull` builds on, by number: each { number, state, merged_at } as GitHub's REST API has them. */
export async function buildsOn({ ask, gh, pull }) {
  const open = [];
  for (let after = null; ;) {
    const { nodes, pageInfo } = (await ask(OPEN, { after })).pullRequests;
    open.push(...nodes);
    if (!pageInfo.hasNextPage) break;
    after = pageInfo.endCursor;
  }
  // its own are there too, unless it has closed since
  const own = new Set(await commitsOf(ask, open.find(({ number }) => number === pull.number) ?? (await ask(ONE, { number: pull.number })).pullRequest));
  const bases = new Map();
  // each older one it shares a commit with, as a piece on top of one starts after it, and each one its text names
  for (const other of open) {
    if (other.number >= pull.number) continue;
    const shared = commit => own.has(commit);
    if ((await commitsOf(ask, other, shared)).some(shared)) bases.set(other.number, { number: other.number, state: 'open', merged_at: null });
  }
  for (const named of [...namedBelow(pull.body)].slice(0, NAMED)) {
    if (named === pull.number || bases.has(named)) continue;
    const other = await gh.get(`/pulls/${named}`);
    if (other) bases.set(named, other);
  }
  return [...bases.values()].sort((a, b) => a.number - b.number);
}

/** What's wrong with merging a pull request that builds on `bases`, a sentence for each that hasn't merged. */
export const problemsWith = bases => bases.filter(({ merged_at }) => !merged_at).map(({ number, state }) => (state === 'open'
  ? `It builds on #${number}, which hasn't merged yet, so it merges after it. Once #${number} merges, update this branch, or run this check again.`
  : `It builds on #${number}, which was closed without merging, so it carries code that never reached main. Start it again from the latest main, or from what replaced #${number}.`));

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const asked = { repository: process.env.GITHUB_REPOSITORY, token: process.env.GH_TOKEN };
  const bases = await buildsOn({ ask: graphql(asked), gh: github(asked), pull: JSON.parse(readFileSync(process.env.GITHUB_EVENT_PATH, 'utf8')).pull_request });
  const problems = problemsWith(bases);
  for (const problem of problems) console.log(`::error title=Builds on::${problem}`);
  if (problems.length) process.exitCode = 1;
  else console.log(bases.length ? `What it builds on has merged: ${bases.map(({ number }) => `#${number}`).join(', ')}.` : 'It builds on no other pull request.');
}

// Keeps dreamports.net up to date with main (docs/LIVE-SITE.md). The workflow, .github/workflows/live-site.yml, builds main
// and puts it live after every merge. This reads the live site: which commit it was built from, what each Dreamport's
// cards show and when it last read the games' tasks. The first look says whether the site is behind, for the workflow to
// put main live. After that the workflow runs this again with --last, which gives what went live a few minutes to show,
// opens an issue if the site is still behind, and closes it once the site has caught up.
import { execFileSync } from 'node:child_process';
import { appendFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { problemsWith } from '../../src/lib/cards.mjs';
import { dreamports } from '../../tools/readme.mjs';

export const SITE = 'https://dreamports.net';
export const TITLE = 'fix: dreamports.net is behind main';
const MINUTE = 60_000;
// how long the last look waits for what the workflow put live to show, and how long between two looks
const LAST = 3;
const POLL = 1 / 6;
// how long before the site read the tasks a change must have come to be sure it's in what the site read, in milliseconds:
// GitHub's lists lag a change by several seconds
const LAG = 15_000;

/** Looks at the site until it's up to date or `wait` minutes have passed, and gives what it last found wrong, if anything. */
export async function watch({ problems, wait = 0, now = Date.now, sleep, minute = MINUTE }) {
  const end = now() + wait * minute;
  for (;;) {
    const found = await problems();
    if (!found.length || now() >= end) return found;
    await sleep(POLL * minute);
  }
}

const short = commit => (commit ? commit.slice(0, 7) : null);
const VALID_COMMIT = /^[A-Za-z0-9-]{1,64}$/;

// what the live site has at `path`, null when it has nothing there or doesn't answer
async function page(site, path) {
  try {
    const response = await fetch(new URL(path, site), { headers: { 'Cache-Control': 'no-cache' }, signal: AbortSignal.timeout(30_000) });
    return response.ok ? await response.text() : null;
  } catch {
    return null;
  }
}

/**
 * What's wrong with the live site, from its address: nothing to say when it's up to date with `head`, or when it was
 * built from a later commit of main's, as when a bot's commit, which starts no run of its own, lands after the one this
 * run looks at (#1530). `newer(commit)` says whether a commit comes after `head`, and this run then leaves the site to
 * the run that looks at main next, as its cards show that later commit's numbers.
 */
export async function liveProblems(site, head, list, newer = async () => false) {
  const built = await page(site, '/build.json');
  let from = null;
  try {
    const raw = JSON.parse(built ?? '{}').commit;
    from = typeof raw === 'string' && VALID_COMMIT.test(raw) ? raw : null;
  } catch { /* a page that isn't the build's says nothing about it */ }
  if (from !== head) {
    if (from && await newer(from)) return [];
    return [`The site was built from ${short(from) ?? 'a commit it doesn\'t name'}, and main is at ${short(head)}.`];
  }
  return problemsWith(list, path => page(site, path));
}

/**
 * Whether a game's tasks changed after the site last read them, which it says in /make/github.json (src/lib/making.ts).
 * Only one run waits at a time, so one on a clock can take the place of the one a claim started, and the site would
 * then not show the claim until the next merge. `changed()` gives when they last did.
 */
async function tasksChanged(site, changed, log) {
  try {
    const [game] = Object.values(JSON.parse(await page(site, '/make/github.json')));
    return Date.parse(await changed()) > Date.parse(game.read) - LAG;
  } catch (error) {
    log(`::warning::Whether a game's tasks changed since dreamports.net read them isn't known: ${error.message}.`);
    return false;
  }
}

// the issue that says so, in the repository the run is in, found by its title among the open bugs
function alerts({ repository = process.env.GITHUB_REPOSITORY, api = process.env.GITHUB_API_URL ?? 'https://api.github.com', token = process.env.GH_TOKEN, run } = {}) {
  const github = async (path, method = 'GET', body) => {
    const response = await fetch(`${api}/repos/${repository}${path}`, {
      method,
      headers: { Authorization: `Bearer ${token}`, Accept: 'application/vnd.github+json', 'Content-Type': 'application/json', 'X-GitHub-Api-Version': '2022-11-28' },
      signal: AbortSignal.timeout(30_000),
      ...(body === undefined ? {} : { body: JSON.stringify(body) }),
    });
    if (!response.ok) throw new Error(`GitHub API ${method} ${path}: HTTP ${response.status}`);
    return response.json();
  };
  const open = async () => (await github('/issues?state=open&labels=bug&per_page=100'))
    .find(issue => issue.title === TITLE && issue.user?.login === 'github-actions[bot]');
  return {
    // whether `later` is a commit that comes after `head` on main; a commit GitHub can't compare isn't
    newer: async (head, later) => {
      if (!VALID_COMMIT.test(String(head)) || !VALID_COMMIT.test(String(later))) return false;
      try {
        return (await github(`/compare/${encodeURIComponent(head)}...${encodeURIComponent(later)}`)).status === 'ahead';
      } catch {
        return false;
      }
    },
    // when a game's tasks last changed: when the Make pages workflow last ran with something to do
    changed: async () => (await github('/actions/workflows/make-pages.yml/runs?per_page=100')).workflow_runs
      .find(({ conclusion }) => conclusion !== 'skipped')?.created_at,
    // whether this is what first says so
    raise: async (found) => {
      if (await open()) return false;
      const issue = await github('/issues', 'POST', {
        title: TITLE,
        labels: ['bug'],
        body: [
          'Milestone: M4 — Sonic Advance Dreamport on dreamports.net',
          '',
          'dreamports.net doesn\'t show what\'s in `main`, and putting it live hasn\'t worked. The Live site workflow tries again after every merge and every few hours, and closes this issue by itself once the site is up to date.',
          '',
          '## What it found',
          '',
          ...found.map(problem => `- ${problem}`),
          '',
          '## What to do',
          '',
          'Read the step that failed in the run that opened this. [docs/LIVE-SITE.md](../blob/main/docs/LIVE-SITE.md#when-its-issue-opens) says what each one means.',
          ...(run ? ['', `[The run that opened this](${run})`] : []),
        ].join('\n'),
      });
      // so its owner hears of it, on its own, since nothing about this may stop the issue opening
      await github(`/issues/${issue.number}/assignees`, 'POST', { assignees: [repository.split('/')[0]] }).catch(() => {});
      return true;
    },
    clear: async () => {
      const issue = await open();
      if (!issue) return false;
      await github(`/issues/${issue.number}/comments`, 'POST', { body: 'dreamports.net is up to date with `main` again.' });
      await github(`/issues/${issue.number}`, 'PATCH', { state: 'closed', state_reason: 'completed' });
      return true;
    },
  };
}

/**
 * A whole run, with its parts given by the workflow's environment: false only when it's what first says the site is
 * behind, so that the runs after it send no more mail. Without `last`, it looks once and only tells the workflow, which
 * then puts main live.
 */
export async function run({
  last = false,
  site = SITE,
  head = execFileSync('git', ['rev-parse', 'HEAD'], { encoding: 'utf8' }).trim(),
  list = dreamports(),
  minute = MINUTE,
  github = {},
  log = console.log,
  behind = () => appendFileSync(process.env.GITHUB_OUTPUT, 'behind=true\n'),
} = {}) {
  const { raise, clear, newer, changed } = alerts(github);
  const found = await watch({
    problems: () => liveProblems(site, head, list, later => newer(head, later)),
    wait: last ? LAST : 0,
    minute,
    sleep: time => new Promise(resolve => setTimeout(resolve, time)),
  });
  if (!last && !found.length && await tasksChanged(site, changed, log)) {
    log('A game\'s tasks changed after dreamports.net last read them.');
    behind();
    return true;
  }
  if (!found.length) {
    if (await clear()) log('Closed the issue that said the site was behind.');
    log(`dreamports.net is up to date with ${short(head)}, and every Dreamport's cards show its proof's numbers.`);
    return true;
  }
  if (!last) {
    log(`dreamports.net is behind main. ${found.join(' ')}`);
    behind();
    return true;
  }
  const opened = await raise(found);
  log(`::${opened ? 'error' : 'warning'}::dreamports.net is behind main. ${found.join(' ')}`);
  return !opened;
}

if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  const server = process.env.GITHUB_SERVER_URL, repository = process.env.GITHUB_REPOSITORY, id = process.env.GITHUB_RUN_ID;
  const fine = await run({
    last: process.argv.includes('--last'),
    github: { run: server && repository && id ? `${server}/${repository}/actions/runs/${id}` : undefined },
  });
  process.exit(fine ? 0 : 1);
}

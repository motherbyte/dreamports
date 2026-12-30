// What each Dreamport's page in the Make row reads from GitHub as the site is built (#143, docs/MAKE.md): its
// steps, the pull requests merged with its label (or historical milestone when present), newest first, and how many
// of its pieces are free to take, discovered portably by game label + "### Game folder" with deterministic /claim
// comment resolution (src/lib/pieces.mjs, src/lib/claims-state.mjs) — no GitHub Sub-issues or bot required.
// A game's page reads its contributors from the same answers, for its credits (#2157): the accounts whose pull
// requests merged into it, whoever merged the most first. GitHub answers anyone 60 times an hour, and more with a token
// in GITHUB_TOKEN, as the Live site workflow has. When GitHub doesn't answer, or leaves out every merged pull request,
// the build takes what dreamports.net last read, from /make/github.json. With neither, the build that goes live stops, so
// dreamports.net keeps the pages it has, and a build on a contributor's computer goes on without steps or pieces.
// The build `ready` makes takes what dreamports.net last read first, with DP_LAST_READ, as nobody sees it: it only says
// whether the site builds, and one build's questions to GitHub are most of those a computer has in an hour (#2666).
import { SOURCE_URL, getGames } from './site';
import { mainLanguageOf, partsFile } from './dreamports';
import { effectiveAssignees } from './claims-state.mjs';
import { holdsTasks, inReview, whatCanStart } from './pieces.mjs';

export interface Step {
  number: number;
  title: string;
  // when it merged, as GitHub gives it
  merged: string;
  url: string;
}

export interface Making {
  // when GitHub was asked, by which the Live site workflow finds tasks that changed later (docs/LIVE-SITE.md)
  read?: string;
  steps: Step[];
  free: number;
  // the GitHub accounts whose pull requests merged into it, whoever merged the most first; what dreamports.net read
  // before #2157 has none
  contributors?: string[];
}

// what was read, by each game's folder
export type MakingData = Record<string, Making>;

// the build's settings, read as the site is built
const ENV = (globalThis as { process?: { env: Record<string, string | undefined> } }).process?.env ?? {};
// another repository's, such as a test fork's, to try a change to this file
const REPOSITORY = ENV.DREAMPORTS_REPOSITORY || new URL(SOURCE_URL).pathname.slice(1);
const API = `https://api.github.com/repos/${REPOSITORY}`;
export const LIVE_DATA = 'https://dreamports.net/make/github.json';
// A job on GitHub shares a thousand answers an hour with the repository's other jobs, the checks of its pull requests
// among them, and a build takes about 60. With fewer than this left, a build leaves them to the others (#2693).
const FOR_OTHERS = 250;

interface CommentItem {
  body?: string | null;
  user?: { login: string } | null;
  created_at?: string;
}

interface Item {
  number: number;
  title: string;
  html_url: string;
  state: string;
  assignees?: unknown[];
  body?: string | null;
  comments?: number;
  labels?: { name?: string }[];
  repository_url?: string;
  pull_request?: { merged_at: string | null };
  user?: { login: string; type: string } | null;
}

const isNewDreamportBody = (body?: string | null): boolean =>
  /^###\s*Game folder[ \t]*\r?\n/m.test(body ?? '') && /^###\s*Where it starts[ \t]*\r?\n/m.test(body ?? '');

const headers: Record<string, string> = {
  Accept: 'application/vnd.github+json',
  'X-GitHub-Api-Version': '2022-11-28',
  'User-Agent': 'dreamports.net',
  ...(ENV.GITHUB_TOKEN ? { Authorization: `Bearer ${ENV.GITHUB_TOKEN}` } : {}),
};

// stops a job on GitHub that would leave the others too little; asking for this takes none of them
async function leaveSome(): Promise<void> {
  if (!ENV.GITHUB_ACTIONS || !ENV.GITHUB_TOKEN) return;
  const response = await fetch('https://api.github.com/rate_limit', { headers, signal: AbortSignal.timeout(20000) });
  if (!response.ok) throw new Error(`GitHub answered ${response.status} to /rate_limit`);
  const left = ((await response.json()) as { resources: { core: { remaining: number } } }).resources.core.remaining;
  if (left < FOR_OTHERS) throw new Error(`it has ${left} answers left this hour, for the repository's other jobs`);
}

// the questions go to GitHub side by side, as each takes a third of a second or more and there are dozens, and no more
// than this many at a time, well under the hundred it lets anyone have on their way
const AT_ONCE = 8;
let asking = 0;
const waiting: (() => void)[] = [];
async function inTurn<T>(ask: () => Promise<T>): Promise<T> {
  if (asking >= AT_ONCE) await new Promise<void>((go) => waiting.push(go));
  else asking++;
  try {
    return await ask();
  } finally {
    // the turn goes to the next one waiting, if any
    const next = waiting.shift();
    if (next) next();
    else asking--;
  }
}

async function list<T>(path: string): Promise<T[]> {
  const all: T[] = [];
  let url: string | undefined = `${API}${path}${path.includes('?') ? '&' : '?'}per_page=100`;
  while (url) {
    const page: string = url;
    const response = await inTurn(() => fetch(page, { headers, signal: AbortSignal.timeout(20000) }));
    if (!response.ok) {
      const limit = response.headers.get('x-ratelimit-remaining') === '0' ? ', as its hourly limit was reached' : '';
      throw new Error(`GitHub answered ${response.status} to ${path}${limit}`);
    }
    all.push(...((await response.json()) as T[]));
    url = /<([^>]+)>;\s*rel="next"/.exec(response.headers.get('link') ?? '')?.[1];
  }
  return all;
}

// a pull request's title as a step: "feat: prove the title screen (#116)" is "Prove the title screen"
function stepTitle(title: string): string {
  const plain = title.replace(/^(feat|fix|enh|docs|research|ops)(\([^)]*\))?:\s*/i, '').replace(/(\s*\(#\d+\))+\s*$/, '');
  return plain.charAt(0).toUpperCase() + plain.slice(1);
}

async function fromGitHub(games: { game: string; title: string; issue: number | string }[]): Promise<MakingData> {
  await leaveSome();
  const read = new Date().toISOString();
  // Milestones are optional (retained only so historical merged PRs without game labels keep their contributor credits)
  const [milestones, open] = await Promise.all([
    list<{ number: number; title: string }>('/milestones?state=all').catch(() => []),
    list<{ number: number; draft?: boolean; body?: string | null }>('/pulls?state=open'),
  ]);
  // the tasks open pull requests have in review, which a piece can start on top of
  const reviewing = inReview(open, REPOSITORY);
  const made = await Promise.all(games.map(async ({ game, title }): Promise<[string, Making]> => {
    const milestone = milestones.find((m) => m.title === title);
    const [tagged, milestoneClosed] = await Promise.all([
      list<Item>(`/issues?state=all&labels=${encodeURIComponent(game)}`),
      milestone ? list<Item>(`/issues?state=closed&milestone=${milestone.number}`).catch(() => []) : [],
    ]);
    const closed = [...milestoneClosed, ...tagged.filter((item) => item.state === 'closed')];
    const steps = new Map<number, Step>();
    const authors = new Map<number, string>();
    for (const item of closed) {
      const merged = item.pull_request?.merged_at;
      if (!merged) continue;
      steps.set(item.number, { number: item.number, title: stepTitle(item.title), merged, url: item.html_url });
      if (item.user?.type === 'User') authors.set(item.number, item.user.login);
    }
    const merges = new Map<string, number>();
    for (const login of authors.values()) merges.set(login, (merges.get(login) ?? 0) + 1);

    // Portable flat task discovery (zero GitHub Sub-issues): every non-PR issue for this game that isn't a
    // New Dreamport lead issue or legacy holder issue, enriched with deterministic /claim comment resolution.
    const rawPieces = tagged.filter((item) => !item.pull_request && !isNewDreamportBody(item.body) && !holdsTasks(item));
    const pieces = await Promise.all(rawPieces.map(async (item): Promise<Item> => {
      if (item.state !== 'open' || (item.assignees ?? []).length || !(item.comments ?? 0)) return item;
      const comments = await list<CommentItem>(`/issues/${item.number}/comments`).catch(() => []);
      return { ...item, assignees: effectiveAssignees(item, comments) };
    }));
    return [game, {
      read,
      steps: [...steps.values()].sort((a, b) => b.merged.localeCompare(a.merged)),
      free: whatCanStart(pieces, partsFile(game), new Set(), { main: mainLanguageOf(game), reviewing }).free.length,
      contributors: [...merges].sort((a, b) => b[1] - a[1] || a[0].localeCompare(b[0])).map(([login]) => login),
    }];
  }));
  // A token that may not read pull requests gets lists without them, and no error, which would take every Dreamport's
  // contributors and steps off the site (#2689). A test fork may really have none.
  if (!ENV.DREAMPORTS_REPOSITORY && !made.some(([, game]) => game.steps.length)) {
    throw new Error('it listed no merged pull request for any Dreamport, as for a token that may not read them');
  }
  return Object.fromEntries(made);
}

async function lastRead(): Promise<MakingData> {
  const response = await fetch(LIVE_DATA, { signal: AbortSignal.timeout(20000) });
  const live = response.ok ? ((await response.json()) as MakingData | null) : null;
  if (live) return live;
  throw new Error(`dreamports.net answered ${response.status}${response.ok ? ' with nothing' : ''}`);
}

async function load(): Promise<MakingData | null> {
  if (ENV.DP_LAST_READ) {
    const live = await lastRead().catch(() => null);
    if (live) return live;
  }
  // every Dreamport, as a finished one's page still credits its contributors
  const games = (await getGames()).map((game) => ({ game: game.data.game, title: game.data.title, issue: game.data.issue }));
  try {
    return await fromGitHub(games);
  } catch (error) {
    console.warn(`The Make pages couldn't read GitHub (${(error as Error).message}), so they show what dreamports.net last read.`);
  }
  try {
    return await lastRead();
  } catch (error) {
    const why = `neither GitHub nor dreamports.net answered (${(error as Error).message})`;
    if (ENV.WORKERS_CI) throw new Error(`The Make pages have no steps or pieces to show: ${why}. dreamports.net keeps the pages it has.`);
    console.warn(`The Make pages are built without steps or pieces: ${why}.`);
    return null;
  }
}

let loaded: Promise<MakingData | null> | undefined;

/** What the Make pages show from GitHub, read once for the whole build, or null when it couldn't be read. */
export const making = (): Promise<MakingData | null> => (loaded ??= load());

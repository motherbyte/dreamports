// What find and team read of the claims (docs/TEAMS.md): the repository's issues, where a New Dreamport issue claims
// a game for its lead; each game's tasks, discovered portably by game label and "### Game folder" with deterministic
// /claim comment resolution (no GitHub Sub-issues or bot required); the tasks open pull requests have in review; and
// the lead's team build, a branch of their fork that gathers the team's finished pieces.

import { HOME_LEAD, UPSTREAM, api, apiAsync, graphqlAsync, setSignedInCache, useDirectHttp } from './github.mjs';
import { createForge, loadForgeConfig, resolveLiveForge } from './forge.mjs';
import { byNumber, effectiveAssignees, resolveClaim, resolveTogether } from '../../src/lib/claims-state.mjs';
import { holdsTasks, inReview, nameKey } from '../../src/lib/pieces.mjs';

const NAME = /^[a-z0-9]+(?:-[a-z0-9]+)*$/;

/** The branch of the lead's fork that holds a game's team build. */
export const teamBranch = game => `team/${game}`;

/** A field of an issue form: the text under its "### <label>" heading, or null when it's empty. */
export function field(body, label) {
  const found = new RegExp(`^###\\s*${label}[ \\t]*\\r?\\n([\\s\\S]*?)(?=^###\\s|(?![\\s\\S]))`, 'm').exec(body ?? '');
  const text = found?.[1].trim();
  return text && text !== '_No response_' ? text : null;
}

const folderIn = issue => field(issue.body, 'Game folder')?.replace(/`/g, '').trim() ?? null;
/** Whether an issue is a New Dreamport issue, which claims its game for its lead. */
export const isNewDreamport = issue => folderIn(issue) !== null && field(issue.body, 'Where it starts') !== null;

/**
 * Portable, sub-issue-free task discovery: selects a game's task issues from a flat list of forge issues
 * (by `### Game folder` or game label, excluding the lead New Dreamport issue and any legacy holder issues),
 * and enriches assignees deterministically from comments when no native assignee is set. Open issues of one title are
 * the same task, opened twice by two people at once, and come as one (#3069): the one that stands for it, with the
 * numbers of them all as its `twins`, held by whoever claimed any of them first.
 */
export function portablePiecesOf(issues, game, commentsByIssue = null, opts = {}) {
  const key = String(game).toLowerCase();
  const commentsFor = issue => (typeof commentsByIssue === 'function' ? commentsByIssue(issue) : commentsByIssue?.get(issue.id ?? issue.number)) ?? [];
  const found = [...issues]
    .filter(issue => {
      if (issue.pull_request || isNewDreamport(issue) || holdsTasks(issue)) return false;
      const folder = folderIn(issue)?.toLowerCase();
      if (folder) return folder === key;
      const hasLabel = (issue.labels ?? []).some(l => String(l.name ?? l).toLowerCase() === key);
      return hasLabel && /^Task:\s*/i.test(issue.title ?? '');
    })
    .sort(byNumber);
  const twins = Map.groupBy(found.filter(issue => issue.state === 'open'), issue => nameKey(issue.title));
  return found
    .map(issue => {
      const same = issue.state === 'open' ? twins.get(nameKey(issue.title)) : [issue];
      if (same.length > 1) {
        const { holder, issue: one } = resolveTogether(same, commentsFor, opts);
        return one === issue ? { ...issue, assignees: holder ? [{ login: holder }] : [], twins: same.map(each => each.number ?? each.id) } : null;
      }
      if (issue.state !== 'open' || !commentsByIssue) return issue;
      if ((issue.assignees ?? []).length && issue.comments === 0) return issue;
      const comments = commentsFor(issue);
      if (!comments.length && (issue.assignees ?? []).length) return issue;
      return { ...issue, assignees: effectiveAssignees(issue, comments, opts) };
    })
    .filter(Boolean);
}

/** The open issues that are the same task as `issue`, itself first, from its game's `issues`: those of its title and its
 *  game folder. One that names no game folder is only itself. */
export function twinsOf(issue, issues) {
  const game = folderIn(issue)?.toLowerCase(), id = each => String(each.id ?? each.number);
  const same = each => !each.pull_request && each.state !== 'closed' && id(each) !== id(issue) && folderIn(each)?.toLowerCase() === game && nameKey(each.title) === nameKey(issue.title);
  return [issue, ...(game ? issues.filter(same) : [])];
}

function mergeIssues(lists) {
  const seen = new Map();
  for (const list of lists) {
    for (const issue of list) {
      if (!issue || issue.pull_request) continue;
      const key = String(issue.id ?? issue.number);
      if (!seen.has(key)) seen.set(key, issue);
    }
  }
  return [...seen.values()];
}

/**
 * The repository's open issues as claims: for each game claimed with a New Dreamport issue, the first one, and each
 * game's issue and its pieces. Works identically across GitHub, Codeberg (Forgejo), and Radicle P2P without
 * GitHub Sub-issues or bots.
 */
export function readClaims(repository = UPSTREAM, { forge = null, live = true, resolveForge = resolveLiveForge } = {}) {
  let activeForge = forge ?? (process.env.DREAMPORTS_FORGE || loadForgeConfig().active !== 'github' ? createForge() : null);
  let loaded = null;
  const fallbackOnGithubError = error => {
    if (!live || activeForge || repository !== UPSTREAM || process.env.DREAMPORTS_GH) throw error;
    try {
      const liveResolved = resolveForge({ mode: 'read' });
      if (!liveResolved || liveResolved.tier === 'github') throw error;
      activeForge = liveResolved.forge;
      return activeForge;
    } catch {
      throw error;
    }
  };
  const paginateGithub = path => {
    const out = [];
    const sep = path.includes('?') ? '&' : '?';
    for (let page = 1; ; page++) {
      const batch = api(`${path}${sep}per_page=100&page=${page}`);
      if (!batch) return null;
      out.push(...batch);
      if (batch.length < 100) return out;
    }
  };
  const loadIssues = () => {
    if (loaded) return loaded;
    let issues;
    if (activeForge) {
      issues = activeForge.listIssues({ state: 'open' });
    } else {
      try {
        const raw = paginateGithub(`repos/${repository}/issues?state=open`);
        if (!raw) throw new Error(`${repository} isn't on GitHub, or its issues are switched off.`);
        issues = raw.filter(i => !i.pull_request);
      } catch (error) {
        fallbackOnGithubError(error);
        issues = activeForge.listIssues({ state: 'open' });
      }
    }
    issues.sort((a, b) => (typeof a.number === 'number' && typeof b.number === 'number' ? a.number - b.number : String(a.id ?? a.number).localeCompare(String(b.id ?? b.number))));
    const leads = new Map();
    for (const issue of issues.filter(isNewDreamport)) {
      const game = folderIn(issue);
      if (NAME.test(game) && !leads.has(game)) leads.set(game, issue);
    }
    loaded = { issues, leads };
    return loaded;
  };
  const homes = new Map(), pieces = new Map(), commentsCache = new Map();
  const teamRefCache = new Map();
  let cachedForks = null;
  let reviewing = null, drafts = null, pulls = null;
  // Converts a GraphQL Issue node into the REST shape expected by portablePiecesOf and resolveClaim.
  const normalizeGqlIssue = node => {
    if (!node || typeof node.number !== 'number') return null;
    const issue = {
      number: node.number,
      title: node.title ?? '',
      body: node.body ?? '',
      state: String(node.state ?? 'OPEN').toLowerCase(),
      html_url: node.url ?? `https://github.com/${repository}/issues/${node.number}`,
      user: node.author?.login ? { login: node.author.login } : null,
      labels: (node.labels?.nodes ?? []).filter(Boolean).map(l => ({ name: l.name })),
      assignees: (node.assignees?.nodes ?? []).filter(Boolean).map(a => ({ login: a.login })),
      comments: node.comments?.totalCount ?? 0,
    };
    if (node.comments?.nodes && (node.comments.totalCount ?? 0) <= node.comments.nodes.length) {
      commentsCache.set(String(issue.number), node.comments.nodes.filter(Boolean).map(c => ({
        body: c.body ?? '',
        created_at: c.createdAt ?? '',
        user: c.author?.login ? { login: c.author.login } : null,
      })));
    }
    return issue;
  };
  const normalizeGqlPull = pr => ({
    number: pr.number,
    title: pr.title ?? '',
    body: pr.body ?? '',
    draft: Boolean(pr.isDraft),
    html_url: pr.url ?? `https://github.com/${repository}/pull/${pr.number}`,
    user: pr.author?.login ? { login: pr.author.login } : null,
    head: { ref: pr.headRefName ?? '', sha: pr.headRefOid ?? '' },
    base: { ref: pr.baseRefName ?? '' },
  });
  /**
   * Batches a single game's GitHub lookups (viewer login, home issue, labeled open/closed issues,
   * unlabeled open search hits, open PRs, team branch, and upstream forks) into 1-2 GraphQL requests
   * instead of dozens of serial `gh api` subprocesses. No-op under `DREAMPORTS_GH` or non-GitHub forges.
   */
  const prefetchGame = async (game, entry = null) => {
    if (activeForge || !useDirectHttp() || !repository.includes('/')) return false;
    const [owner, name] = repository.split('/');
    const entryIssue = Number.isInteger(entry?.issue) ? entry.issue : null;
    const branchRef = `refs/heads/${teamBranch(game)}`;
    const homeFragment = entryIssue ? `
      home: issue(number: $home) {
        number title body state url author { login }
        labels(first: 20) { nodes { name } }
        assignees(first: 10) { nodes { login } }
        comments(first: 100) { totalCount nodes { body createdAt author { login } } }
      }` : '';
    const query = `query($owner: String!, $name: String!, $label: String!, $teamRef: String!${entryIssue ? ', $home: Int!' : ''}) {
      viewer { login }
      repository(owner: $owner, name: $name) {
        ${homeFragment}
        teamRef: ref(qualifiedName: $teamRef) { name }
        forks(first: 100) {
          pageInfo { hasNextPage }
          nodes { nameWithOwner owner { login } }
        }
        open: issues(labels: [$label], states: [OPEN], first: 100, orderBy: {field: CREATED_AT, direction: ASC}) {
          pageInfo { hasNextPage endCursor }
          nodes {
            number title body state url author { login }
            labels(first: 20) { nodes { name } }
            assignees(first: 10) { nodes { login } }
            comments(first: 30) { totalCount nodes { body createdAt author { login } } }
          }
        }
        pullRequests(states: [OPEN], first: 100) {
          pageInfo { hasNextPage endCursor }
          nodes {
            number title body isDraft url
            headRefName headRefOid baseRefName
            author { login }
          }
        }
      }
    }`;
    const searchQuery = `query($search: String!) {
      search(query: $search, type: ISSUE, first: 50) {
        nodes {
          ... on Issue {
            number title body state url author { login }
            labels(first: 20) { nodes { name } }
            assignees(first: 10) { nodes { login } }
            comments(first: 30) { totalCount nodes { body createdAt author { login } } }
          }
        }
      }
    }`;
    const fetchClosedRest = async () => {
      const first = await apiAsync(`repos/${repository}/issues?state=closed&labels=${encodeURIComponent(game)}&per_page=100&page=1`);
      if (!Array.isArray(first)) return [];
      const out = first.filter(i => !i.pull_request);
      if (first.length < 100) return out;
      // Fetch subsequent pages in parallel batches of 4 until an under-full page is reached.
      for (let start = 2; start <= 20; start += 4) {
        const pages = await Promise.all([0, 1, 2, 3].map(d => apiAsync(`repos/${repository}/issues?state=closed&labels=${encodeURIComponent(game)}&per_page=100&page=${start + d}`)));
        let done = false;
        for (const batch of pages) {
          if (!Array.isArray(batch)) { done = true; break; }
          out.push(...batch.filter(i => !i.pull_request));
          if (batch.length < 100) { done = true; break; }
        }
        if (done) break;
      }
      return out;
    };
    try {
      const vars = {
        owner,
        name,
        label: game,
        teamRef: branchRef,
        ...(entryIssue ? { home: entryIssue } : {}),
      };
      const [data, searchData, closedIssues] = await Promise.all([
        graphqlAsync(query, vars),
        graphqlAsync(searchQuery, { search: `repo:${repository} is:issue is:open "${game}"` }).catch(() => null),
        fetchClosedRest(),
      ]);
      if (data?.viewer?.login) setSignedInCache(data.viewer.login);
      const repoData = data?.repository;
      if (!repoData) return false;
      teamRefCache.set(game, Boolean(repoData.teamRef));
      if (repoData.forks && !repoData.forks.pageInfo?.hasNextPage) {
        cachedForks = (repoData.forks.nodes ?? []).filter(Boolean).map(f => ({ full_name: f.nameWithOwner, owner: { login: f.owner?.login ?? '' } }));
      }
      const openNodes = [...(repoData.open?.nodes ?? [])];
      const pullNodes = [...(repoData.pullRequests?.nodes ?? [])];
      // Paginate any overflow concurrently across open issues and open PRs.
      const paginateConn = async (kind, startCursor) => {
        const extra = [];
        let cursor = startCursor;
        while (cursor) {
          const q = kind === 'pulls'
            ? `query($owner: String!, $name: String!, $cursor: String!) {
                repository(owner: $owner, name: $name) {
                  pullRequests(states: [OPEN], first: 100, after: $cursor) {
                    pageInfo { hasNextPage endCursor }
                    nodes { number title body isDraft url headRefName headRefOid baseRefName author { login } }
                  }
                }
              }`
            : `query($owner: String!, $name: String!, $label: String!, $cursor: String!) {
                repository(owner: $owner, name: $name) {
                  issues(labels: [$label], states: [OPEN], first: 100, after: $cursor, orderBy: {field: CREATED_AT, direction: ASC}) {
                    pageInfo { hasNextPage endCursor }
                    nodes {
                      number title body state url author { login }
                      labels(first: 20) { nodes { name } }
                      assignees(first: 10) { nodes { login } }
                      comments(first: 30) { totalCount nodes { body createdAt author { login } } }
                    }
                  }
                }
              }`;
          const page = await graphqlAsync(q, kind === 'pulls' ? { owner, name, cursor } : { owner, name, label: game, cursor });
          const conn = kind === 'pulls' ? page?.repository?.pullRequests : page?.repository?.issues;
          if (!conn?.nodes?.length) break;
          extra.push(...conn.nodes);
          cursor = conn.pageInfo?.hasNextPage ? conn.pageInfo.endCursor : null;
        }
        return extra;
      };
      const [moreOpen, morePulls] = await Promise.all([
        repoData.open?.pageInfo?.hasNextPage ? paginateConn('open', repoData.open.pageInfo.endCursor) : [],
        repoData.pullRequests?.pageInfo?.hasNextPage ? paginateConn('pulls', repoData.pullRequests.pageInfo.endCursor) : [],
      ]);
      openNodes.push(...moreOpen);
      pullNodes.push(...morePulls);
      pulls = pullNodes.filter(Boolean).map(normalizeGqlPull);
      const searchNodes = (searchData?.search?.nodes ?? []).filter(Boolean);
      const allIssues = mergeIssues([
        openNodes.map(normalizeGqlIssue),
        closedIssues,
        searchNodes.map(normalizeGqlIssue),
      ]);
      const homeIssue = normalizeGqlIssue(repoData.home) ?? allIssues.find(i => i.state === 'open' && isNewDreamport(i) && folderIn(i) === game) ?? null;
      if (homeIssue && isNewDreamport(homeIssue) && folderIn(homeIssue) === game) {
        homes.set(game, homeIssue);
      }
      const commentsFor = issue => (issue.state === 'open' && (issue.comments > 0 || !(issue.assignees ?? []).length) ? commentsOf(issue) : []);
      pieces.set(game, portablePiecesOf(allIssues, game, commentsFor));
      return true;
    } catch {
      return false;
    }
  };
  // a task opened twice is in review whichever of its issues the pull request closes (#3069)
  const withTwins = found => {
    for (const { number, twins } of [...pieces.values()].flat()) {
      const by = found.has(number) ? undefined : twins?.find(twin => found.has(twin));
      if (by !== undefined) found.set(number, found.get(by));
    }
    return found;
  };
  // the repository's open pull requests, drafts too, read once
  const openPulls = () => {
    pulls ??= activeForge ? activeForge.listProposals({ state: 'open' }) : (paginateGithub(`repos/${repository}/pulls?state=open`) ?? []);
    return pulls;
  };
  const commentsOf = issue => {
    if (!issue || issue.comments === 0) return [];
    const key = String(issue.id ?? issue.number);
    if (!commentsCache.has(key)) {
      const list = activeForge
        ? activeForge.listComments(issue.id ?? issue.number)
        : (paginateGithub(`repos/${repository}/issues/${issue.number}/comments`) ?? []);
      commentsCache.set(key, list);
    }
    return commentsCache.get(key);
  };
  /**
   * A game's issue: the New Dreamport issue its entry names, or else the first open one that claims it,
   * which is also what a copy of the repository finds, where the entry's number is another issue. null while it has none.
   */
  const gameIssueOf = (game, entry) => {
    if (!homes.has(game)) {
      const number = entry?.issue;
      let named = null;
      if (Number.isInteger(number) && (!activeForge || activeForge.driver !== 'radicle')) {
        try {
          named = loaded?.issues.find(i => i.number === number) ?? (activeForge ? activeForge.getIssue(number) : api(`repos/${repository}/issues/${number}`));
        } catch (error) {
          fallbackOnGithubError(error);
          named = null;
        }
      }
      homes.set(game, named && !named.pull_request && isNewDreamport(named) && folderIn(named) === game ? named : loadIssues().leads.get(game) ?? null);
    }
    return homes.get(game);
  };
  return {
    get repository() { return activeForge ? activeForge.repo : repository; },
    get forge() { return activeForge; },
    prefetchGame,
    hasUpstreamTeamBranch: game => (teamRefCache.has(game) ? teamRefCache.get(game) : undefined),
    forksCache: () => cachedForks,
    /** The New Dreamport issue of each game claimed with one: Map(game → issue). */
    get leads() { return loadIssues().leads; },
    gameIssueOf,
    commentsOf,
    /**
     * A game's pieces, open and closed: discovered portably on GitHub, Codeberg, and Radicle by game label +
     * `### Game folder`, with deterministic `/claim` comment resolution and zero GitHub Sub-issues calls.
     */
    piecesOf: (game) => {
      if (!pieces.has(game)) {
        let tagged = [];
        let open = [];
        if (activeForge) {
          tagged = activeForge.listIssues({ state: 'all', labels: [game] });
          open = loadIssues().issues;
        } else {
          try {
            tagged = (paginateGithub(`repos/${repository}/issues?state=all&labels=${encodeURIComponent(game)}`) ?? []).filter(i => !i.pull_request);
            open = loadIssues().issues;
          } catch (error) {
            fallbackOnGithubError(error);
            tagged = activeForge.listIssues({ state: 'all', labels: [game] });
            open = loadIssues().issues;
          }
        }
        const combined = mergeIssues([tagged, open]);
        const commentsFor = issue => (issue.state === 'open' && (issue.comments > 0 || !(issue.assignees ?? []).length) ? commentsOf(issue) : []);
        pieces.set(game, portablePiecesOf(combined, game, commentsFor));
      }
      return pieces.get(game);
    },
    /** Legacy helper retained for API compatibility; sub-issue language holders are retired. */
    languageIssueOf: () => null,
    /**
     * The tasks in review, Map(task → pull request), from the repository's open pull requests that aren't drafts
     * (src/lib/pieces.mjs): a piece that needs one can start on top of its pull request. Read once.
     */
    reviewing: () => {
      reviewing ??= inReview(openPulls(), activeForge ? activeForge.repo : repository);
      return withTwins(reviewing);
    },
    /**
     * The tasks with a draft pull request, Map(task → pull request): not in review, as a draft is still being made,
     * but it says where a task's work is (#2440). From the same open pull requests, read once.
     */
    drafts: () => {
      drafts ??= inReview(openPulls().filter(pull => pull.draft).map(pull => ({ ...pull, draft: false })), activeForge ? activeForge.repo : repository);
      return withTwins(drafts);
    },
    /** The game's name in its New Dreamport issue, such as Sonic Battle, or null. */
    nameOf: game => field(loadIssues().leads.get(game)?.body, 'Game')?.replace(/\s+Dreamport$/i, '') ?? null,
  };
}

/** A game's lead: resolved deterministically from its New Dreamport issue (assignee, author, or /claim comments), or its entry's lead. null while nobody leads it. */
export function leadOf(game, claims, entry) {
  const issue = claims?.gameIssueOf(game, entry);
  if (issue) {
    const comments = claims?.commentsOf ? claims.commentsOf(issue) : [];
    return resolveClaim(issue, comments, { authorClaims: true }).holder;
  }
  return entry?.lead ?? null;
}

/**
 * Where the lead's team build of a game is: { repository, branch, url }, or null while there's none. It's looked
 * for in the lead's forks of the repository, or in the one named.
 */
export function teamBuildOf(lead, game, named, { claims = null } = {}) {
  // Team builds live on GitHub forks/branches; degrade cleanly when claims failed over to Codeberg or Radicle.
  if (claims?.forge) return null;
  const branch = teamBranch(game);
  const owner = HOME_LEAD.toLowerCase();
  if (!named && lead.toLowerCase() === owner) {
    const cached = claims?.hasUpstreamTeamBranch?.(game);
    if (cached === true) return { repository: UPSTREAM, branch, url: `https://github.com/${UPSTREAM}/tree/${branch}` };
    if (cached === undefined && api(`repos/${UPSTREAM}/branches/${encodeURIComponent(branch)}`)) return { repository: UPSTREAM, branch, url: `https://github.com/${UPSTREAM}/tree/${branch}` };
  }
  for (const repository of named ? [named] : forksOf(lead, !named && lead.toLowerCase() === owner, claims?.forksCache?.() ?? null)) {
    if (api(`repos/${repository}/branches/${encodeURIComponent(branch)}`)) return { repository, branch, url: `https://github.com/${repository}/tree/${branch}` };
  }
  return null;
}

/**
 * The numbers of the tasks a team build has gathered: those its merged pull requests name, as `team send` writes them
 * (tools/team.mjs). Pieces waiting on one of them can start from the team build.
 */
export function gatheredIn(build) {
  const found = new Set();
  for (let page = 1; ; page++) {
    const batch = api(`repos/${build.repository}/pulls?state=closed&base=${encodeURIComponent(build.branch)}&per_page=100&page=${page}`) ?? [];
    for (const pull of batch) {
      const task = pull.merged_at && /^\*\*Task:\*\* \S+#(\d+)\s*$/m.exec(pull.body ?? '');
      if (task) found.add(Number(task[1]));
    }
    if (batch.length < 100) return found;
  }
}

// the repositories of the network an account can hold a team build in: its forks, and the repository itself if it's theirs
function forksOf(owner, skipUpstream = false, prefetched = null) {
  const found = !skipUpstream && HOME_LEAD.toLowerCase() === owner.toLowerCase() ? [UPSTREAM] : [];
  if (prefetched) {
    found.push(...prefetched.filter(f => f.owner.login.toLowerCase() === owner.toLowerCase()).map(f => f.full_name));
    return found;
  }
  for (let page = 1; ; page++) {
    const batch = api(`repos/${UPSTREAM}/forks?per_page=100&page=${page}`) ?? [];
    found.push(...batch.filter(f => f.owner.login.toLowerCase() === owner.toLowerCase()).map(f => f.full_name));
    if (batch.length < 100) return found;
  }
}

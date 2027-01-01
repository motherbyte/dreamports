// Deterministic, bot-optional /claim resolution shared across GitHub, Codeberg (Forgejo), and Radicle P2P.
// When a forge's bot is unavailable (or on a host/P2P network with no bots at all), every client computes the
// exact same task holder from the issue's comments and timestamps with zero servers or paid hosting.

const DAY_MS = 24 * 60 * 60 * 1000;

/** Days a normal task claim stays active without an open PR/patch (docs/TEAMS.md). */
export const CLAIM_DAYS = 14;
/** Days a foundation task claim stays active without an open PR/patch (#289). */
export const FOUNDATION_CLAIM_DAYS = 7;

/**
 * Extracts a standalone claim command from a comment body: 'claim', 'release', or null.
 * Recognizes `/claim`, `/unclaim`, and `/release` on their own line (case-insensitive).
 */
export function parseClaimCommand(body) {
  for (const raw of String(body ?? '').split(/\r?\n/)) {
    const line = raw.trim().toLowerCase();
    if (line === '/claim') return 'claim';
    if (line === '/unclaim' || line === '/release') return 'release';
  }
  return null;
}

const loginOf = person => {
  if (!person) return null;
  if (typeof person === 'string') return person.trim() || null;
  return String(person.login ?? person.username ?? person.id ?? '').trim() || null;
};

const timeOf = value => {
  if (typeof value === 'number' && Number.isFinite(value)) return value;
  const parsed = Date.parse(String(value ?? ''));
  return Number.isFinite(parsed) ? parsed : 0;
};

/**
 * Computes who currently holds an open task issue from its native assignees and comment stream.
 *
 * Options:
 *   now            current epoch ms (default Date.now())
 *   isFoundation   true for foundation tasks (7-day expiry instead of 14-day)
 *   maintainers    array/Set of logins allowed to release anyone's claim
 *   hasOpenWork    true when the current holder already has an open PR/patch for this issue (pauses expiry)
 *   authorClaims   true for New Dreamport lead issues where opening the issue claims it unless released
 *
 * Returns { holder, source, since, expiresAt, expired }:
 *   holder:    login string or null when free
 *   source:    'comment' | 'assignee' | 'author' | null
 *   since:     epoch ms when claimed (or null)
 *   expiresAt: epoch ms when claim expires (or null)
 *   expired:   true if a previous claim expired
 */
export function resolveClaim(issue, comments = [], { now = Date.now(), isFoundation = false, maintainers = [], hasOpenWork = false, authorClaims = false } = {}) {
  if (!issue || issue.state === 'closed') return { holder: null, source: null, since: null, expiresAt: null, expired: false };
  const ttl = (isFoundation ? FOUNDATION_CLAIM_DAYS : CLAIM_DAYS) * DAY_MS;
  const admins = new Set([...maintainers].map(name => String(name).toLowerCase()));

  const ordered = [...(comments ?? [])]
    .map(c => ({
      author: loginOf(c.user ?? c.author),
      command: parseClaimCommand(c.body),
      at: timeOf(c.created_at ?? c.createdAt ?? c.timestamp),
    }))
    .filter(c => c.author && c.command)
    .sort((a, b) => a.at - b.at);

  const native = (issue.assignees ?? []).map(loginOf).filter(Boolean);
  if (authorClaims) {
    let holder = native[0] ?? loginOf(issue.user ?? issue.author);
    let source = native.length ? 'assignee' : (holder ? 'author' : null);
    let since = holder ? (timeOf(issue.created_at ?? issue.createdAt ?? 0) || null) : null;
    for (const event of ordered) {
      if (event.command === 'release' && holder) {
        const same = holder.toLowerCase() === event.author.toLowerCase();
        if (same || admins.has(event.author.toLowerCase())) {
          holder = null;
          source = null;
          since = null;
        }
      } else if (event.command === 'claim' && !holder) {
        holder = event.author;
        source = 'comment';
        since = event.at;
      }
    }
    return { holder, source, since, expiresAt: null, expired: false };
  }

  let holder = null, since = null, expired = false, released = false;
  for (const event of ordered) {
    // Expire a stale holder before evaluating a later command
    if (holder && since !== null && event.at >= since + ttl) {
      holder = null;
      since = null;
      expired = true;
    }
    if (event.command === 'claim') {
      if (!holder) {
        holder = event.author;
        since = event.at;
        expired = false;
        released = false;
      } else if (holder.toLowerCase() === event.author.toLowerCase()) {
        // Re-claiming refreshes the holder's timestamp
        since = event.at;
      }
    } else if (event.command === 'release') {
      if (holder) {
        const same = holder.toLowerCase() === event.author.toLowerCase();
        if (same || admins.has(event.author.toLowerCase())) {
          holder = null;
          since = null;
          expired = false;
          released = true;
        }
      } else if (!released && native.length) {
        const same = native[0].toLowerCase() === event.author.toLowerCase();
        if (same || admins.has(event.author.toLowerCase())) {
          released = true;
        }
      }
    }
  }

  if (holder) {
    const expiresAt = since !== null ? since + ttl : null;
    if (!hasOpenWork && expiresAt !== null && now >= expiresAt) {
      return { holder: null, source: null, since: null, expiresAt: null, expired: true };
    }
    return { holder, source: 'comment', since, expiresAt, expired: false };
  }

  // Fall back to native assignees when no comment overrode or released them
  if (native.length && !expired && !released) {
    const at = timeOf(issue.updated_at ?? issue.created_at ?? 0) || null;
    return { holder: native[0], source: 'assignee', since: at, expiresAt: at ? at + ttl : null, expired: false };
  }
  return { holder: null, source: null, since: null, expiresAt: null, expired };
}

/**
 * Returns an issue's effective assignees list (`[{ login }]`) combining native assignees and deterministic /claim comments.
 */
export function effectiveAssignees(issue, comments = [], opts = {}) {
  const state = resolveClaim(issue, comments, opts);
  return state.holder ? [{ login: state.holder }] : [];
}

/**
 * Who holds a task that has more than one open issue, `twins`, as two people who open a game's tasks at the same moment
 * each open them (#3069). Their claims count together, so the first on any of them has the task, whichever issue it's
 * on. `commentsOf(issue)` gives an issue's comments. Returns what resolveClaim does, with `issue`, the one that stands
 * for the task: the one the holder claimed, or the first opened while nobody has.
 */
export function resolveTogether(twins, commentsOf, opts = {}) {
  const inOrder = [...twins].sort(byNumber);
  // a stable sort by time comes after, so claims of the same second go by which issue was opened first, for everyone
  const comments = inOrder.map(issue => ({ issue, comments: commentsOf(issue) ?? [] }));
  const state = resolveClaim({ ...inOrder[0], assignees: inOrder.flatMap(issue => issue.assignees ?? []) }, comments.flatMap(each => each.comments), opts);
  const theirs = person => state.holder !== null && loginOf(person)?.toLowerCase() === state.holder.toLowerCase();
  const claims = comments.flatMap(each => each.comments
    .filter(c => parseClaimCommand(c.body) === 'claim' && theirs(c.user ?? c.author))
    .map(c => ({ issue: each.issue, at: timeOf(c.created_at ?? c.createdAt ?? c.timestamp) }))).sort((a, b) => a.at - b.at);
  return { ...state, issue: claims[0]?.issue ?? inOrder.find(issue => (issue.assignees ?? []).some(theirs)) ?? inOrder[0] };
}

/** Issues in the order they were opened: by number, or by id on a forge that has none. */
export const byNumber = (a, b) => (typeof a.number === 'number' && typeof b.number === 'number' ? a.number - b.number : String(a.id ?? a.number).localeCompare(String(b.id ?? b.number)));

/** How long a copy of the project counts as at work on a task after its claim last said so, in milliseconds: its time is
 *  written again once an hour while the tools run (tools/lib/copy.mjs), so this leaves an hour for the next to run. */
export const AT_WORK = 2 * 60 * 60 * 1000;

const COPY = /^<!-- copy ([0-9a-f]{8})(?: from ([0-9a-f]{8}))? at (\d{4}-\d\d-\d\dT\d\d:\d\dZ) -->$/m;

/** A claim's text from one copy of the project, eight digits, at a time in milliseconds, `from` the copy it takes the
 *  task over from, if any. Nobody sees the second part on the issue's page. */
export const copyText = ({ copy, from = null, at }) => `/claim\n\n<!-- copy ${copy}${from ? ` from ${from}` : ''} at ${new Date(at).toISOString().slice(0, 16)}Z -->`;

/**
 * Which copy of the project makes a task `login` has, from the comments of its issue (#3074), so one person at work on
 * two computers isn't handed it twice: { copy, at }, `at` when it was last at work, or null when none said. The first
 * claim to name one has it until the task is given back, or a claim says it takes it over from that very copy, so of two
 * that take it over at once the first does.
 */
export function copyMaking(comments, login, now = Date.now()) {
  let making = null;
  const theirs = [...(comments ?? [])].filter(c => loginOf(c.user ?? c.author)?.toLowerCase() === String(login).toLowerCase())
    .map(c => ({ body: String(c.body ?? ''), time: timeOf(c.created_at ?? c.createdAt ?? c.timestamp) })).sort((a, b) => a.time - b.time);
  for (const { body, time } of theirs) {
    const command = parseClaimCommand(body);
    if (command === 'release') making = null;
    const found = command === 'claim' ? COPY.exec(body.replace(/\r/g, '')) : null;
    if (!found) continue;
    const [, copy, from, said] = found, at = Math.min(now, Math.max(time, timeOf(said)));
    if (!making || from === making.copy) making = { copy, at };
    else if (copy === making.copy) making.at = Math.max(making.at, at);
  }
  return making;
}

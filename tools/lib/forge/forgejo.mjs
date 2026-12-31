// Tier 2 (Codeberg / Forgejo) driver for the unified Forge Adapter (../forge.mjs).
// Talks directly to Forgejo's REST API v1 over HTTPS with zero paid services or third-party dependencies.
// Public reads require no token; writes use CODEBERG_TOKEN or FORGEJO_TOKEN when set.

import { execFileSync } from 'node:child_process';

function defaultRequest(url, { method = 'GET', body = null, token = null } = {}) {
  const args = ['-sS', '-X', method, '-H', 'Accept: application/json', '-H', 'User-Agent: dreamports-cli', '-w', '\n%{http_code}'];
  if (token) args.push('-H', `Authorization: token ${token}`);
  if (body !== null) args.push('-H', 'Content-Type: application/json', '--data-binary', '@-');
  args.push(url);
  const out = execFileSync('curl', args, {
    encoding: 'utf8',
    input: body !== null ? JSON.stringify(body) : undefined,
    stdio: ['pipe', 'pipe', 'pipe'],
    maxBuffer: 64 << 20,
  });
  const split = out.lastIndexOf('\n');
  const status = Number(out.slice(split + 1).trim());
  const text = out.slice(0, split).trim();
  if (status === 404) return null;
  if (status < 200 || status >= 300) {
    const error = new Error(`Forgejo answered HTTP ${status} for ${method} ${url}${text ? `: ${text.slice(0, 200)}` : ''}`);
    error.status = status;
    throw error;
  }
  return text ? JSON.parse(text) : {};
}

const normalizeIssue = issue => ({
  id: String(issue.number),
  number: issue.number,
  title: issue.title ?? '',
  body: issue.body ?? '',
  state: issue.state ?? 'open',
  labels: (issue.labels ?? []).map(l => ({ name: l.name, description: l.description ?? null, id: l.id })),
  assignees: (issue.assignees ?? (issue.assignee ? [issue.assignee] : [])).map(a => ({ login: a.login ?? a.username })),
  user: issue.user ? { login: issue.user.login ?? issue.user.username, type: 'User' } : null,
  author_association: null,
  milestone: issue.milestone ? { number: issue.milestone.id, title: issue.milestone.title } : null,
  pull_request: issue.pull_request ?? undefined,
  repository_url: null,
  created_at: issue.created_at ?? null,
  updated_at: issue.updated_at ?? null,
  html_url: issue.html_url ?? null,
  comments: typeof issue.comments === 'number' ? issue.comments : null,
});

const normalizeComment = comment => ({
  id: String(comment.id),
  body: comment.body ?? '',
  user: comment.user ? { login: comment.user.login ?? comment.user.username } : null,
  created_at: comment.created_at ?? null,
});

const normalizeProposal = pull => ({
  id: String(pull.number),
  number: pull.number,
  title: pull.title ?? '',
  body: pull.body ?? '',
  state: pull.state ?? 'open',
  draft: Boolean(pull.draft || /^wip:/i.test(pull.title ?? '')),
  head: pull.head?.ref ?? null,
  headSha: pull.head?.sha ?? null,
  base: pull.base?.ref ?? null,
  user: pull.user ? { login: pull.user.login ?? pull.user.username, type: 'User' } : null,
  merged_at: pull.merged_at ?? null,
  html_url: pull.html_url ?? null,
});

export function createForgejoDriver(tier, { request = defaultRequest, env = process.env } = {}) {
  const host = (tier.host || 'https://codeberg.org').replace(/\/$/, '');
  const repo = tier.repo;
  const web = (tier.web || `${host}/${repo}`).replace(/\/$/, '');
  const apiBase = `${host}/api/v1`;
  const token = () => env.CODEBERG_TOKEN || env.FORGEJO_TOKEN || null;

  const call = (path, opts = {}) => request(`${apiBase}${path}`, { ...opts, token: opts.token ?? token() });

  const paginate = path => {
    const out = [];
    const sep = path.includes('?') ? '&' : '?';
    for (let page = 1; ; page++) {
      const batch = call(`${path}${sep}limit=50&page=${page}`);
      if (!batch) return null;
      out.push(...batch);
      if (batch.length < 50) return out;
    }
  };

  let labelCache = null;
  const labelIdsFor = names => {
    if (!names?.length) return [];
    if (!labelCache) labelCache = paginate(`/repos/${repo}/labels`) ?? [];
    const ids = [];
    for (const name of names) {
      let found = labelCache.find(l => l.name.toLowerCase() === String(name).toLowerCase());
      if (!found) {
        found = call(`/repos/${repo}/labels`, { method: 'POST', body: { name, color: '#2f55c8' } });
        if (found) labelCache.push(found);
      }
      if (found?.id != null) ids.push(found.id);
    }
    return ids;
  };

  return {
    id: tier.id || 'codeberg',
    driver: 'forgejo',
    host,
    repo,
    webUrl: web,
    gitUrl: tier.git || `${web}.git`,
    remote: tier.remote || 'codeberg',
    supportsSubIssues: false,
    hasBot: false,

    signedInAs() {
      if (!token()) throw new Error(`Set CODEBERG_TOKEN (or FORGEJO_TOKEN) to write to ${web}.`);
      const me = call('/user');
      if (!me?.login && !me?.username) throw new Error(`Could not verify your account at ${host}.`);
      return me.login ?? me.username;
    },

    listIssues({ state = 'open', labels = [] } = {}) {
      const q = new URLSearchParams({ state, type: 'issues' });
      if (labels.length) q.set('labels', labels.join(','));
      const raw = paginate(`/repos/${repo}/issues?${q.toString()}`);
      if (!raw) throw new Error(`${repo} isn't reachable on ${host}, or its issues are switched off.`);
      return raw.filter(i => !i.pull_request).map(normalizeIssue);
    },

    getIssue(id) {
      const raw = call(`/repos/${repo}/issues/${id}`);
      return raw && !raw.pull_request ? normalizeIssue(raw) : null;
    },

    listSubIssues() {
      return [];
    },

    createIssue({ title, body, labels = [], milestone = null }) {
      const payload = { title, body };
      const labelIds = labelIdsFor(labels);
      if (labelIds.length) payload.labels = labelIds;
      if (milestone != null) payload.milestone = milestone;
      const raw = call(`/repos/${repo}/issues`, { method: 'POST', body: payload });
      return normalizeIssue(raw);
    },

    updateIssue(id, patch) {
      const body = { ...patch };
      if (Array.isArray(patch.labels)) {
        call(`/repos/${repo}/issues/${id}/labels`, { method: 'PUT', body: { labels: labelIdsFor(patch.labels) } });
        delete body.labels;
      }
      const raw = call(`/repos/${repo}/issues/${id}`, { method: 'PATCH', body });
      return normalizeIssue(raw);
    },

    listComments(id) {
      const raw = paginate(`/repos/${repo}/issues/${id}/comments`) ?? [];
      return raw.map(normalizeComment);
    },

    addComment(id, body) {
      const raw = call(`/repos/${repo}/issues/${id}/comments`, { method: 'POST', body: { body } });
      if (!raw) throw new Error(`${repo} on ${host} has no issue #${id}.`);
      return normalizeComment(raw);
    },

    editComment(commentId, body) {
      return call(`/repos/${repo}/issues/comments/${commentId}`, { method: 'PATCH', body: { body } });
    },

    listLabels() {
      labelCache = paginate(`/repos/${repo}/labels`) ?? [];
      return labelCache;
    },

    ensureLabel({ name, description = '', color = '#2f55c8' }) {
      const all = labelCache ?? (labelCache = paginate(`/repos/${repo}/labels`) ?? []);
      const found = all.find(l => l.name.toLowerCase() === String(name).toLowerCase());
      if (found) return found;
      const hex = color.startsWith('#') ? color : `#${color}`;
      const created = call(`/repos/${repo}/labels`, { method: 'POST', body: { name, description, color: hex } });
      if (created) all.push(created);
      return created;
    },

    listMilestones({ state = 'all' } = {}) {
      return paginate(`/repos/${repo}/milestones?state=${state}`) ?? [];
    },

    ensureMilestone(title) {
      const all = paginate(`/repos/${repo}/milestones?state=all`) ?? [];
      const found = all.find(m => m.title.toLowerCase() === String(title).toLowerCase());
      if (found) return found;
      return call(`/repos/${repo}/milestones`, { method: 'POST', body: { title } });
    },

    repoInfo() {
      return call(`/repos/${repo}`);
    },

    listProposals({ state = 'open' } = {}) {
      const raw = paginate(`/repos/${repo}/pulls?state=${state}`) ?? [];
      return raw.map(normalizeProposal);
    },

    getProposal(id) {
      const raw = call(`/repos/${repo}/pulls/${id}`);
      return raw ? normalizeProposal(raw) : null;
    },

    createProposal({ title, body, base = 'main', head }) {
      const raw = call(`/repos/${repo}/pulls`, { method: 'POST', body: { title, body, base, head } });
      return normalizeProposal(raw);
    },

    updateProposal(id, patch) {
      const raw = call(`/repos/${repo}/pulls/${id}`, { method: 'PATCH', body: patch });
      return normalizeProposal(raw);
    },

    deleteBranch(name) {
      return call(`/repos/${repo}/branches/${encodeURIComponent(name)}`, { method: 'DELETE' });
    },

    // Codeberg Pages serves static files from a `pages` branch at https://<owner>.codeberg.page/<repo>/
    pagesUrlFor: repository => {
      const [owner, name] = String(repository).split('/');
      return `https://${owner.toLowerCase()}.codeberg.page/${name}/`;
    },

    rawUrl: (sha, path) => `${web}/raw/commit/${sha}/${path.replace(/^\/+/, '')}`,
    issuesSearchUrl: label => `${web}/issues?state=open&labels=${encodeURIComponent(label)}`,
    issueUrl: id => `${web}/issues/${id}`,
  };
}

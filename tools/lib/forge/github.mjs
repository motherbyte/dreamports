// Tier 1 (GitHub) driver for the unified Forge Adapter (../forge.mjs).
// Wraps tools/lib/github.mjs so all existing GitHub CLI workflows and mock tests work identically.

import { UPSTREAM, api as githubApi, findFork, hasCommit, pagesOf, signedInAs, turnOnPages } from '../github.mjs';

const normalizeIssue = issue => ({
  id: String(issue.number),
  number: issue.number,
  title: issue.title ?? '',
  body: issue.body ?? '',
  state: issue.state ?? 'open',
  labels: (issue.labels ?? []).map(l => (typeof l === 'string' ? { name: l } : { name: l.name, description: l.description ?? null })),
  assignees: (issue.assignees ?? []).map(a => ({ login: a.login })),
  user: issue.user ? { login: issue.user.login, type: issue.user.type ?? 'User' } : null,
  author_association: issue.author_association ?? null,
  milestone: issue.milestone ? { number: issue.milestone.number, title: issue.milestone.title } : null,
  pull_request: issue.pull_request ?? undefined,
  repository_url: issue.repository_url ?? null,
  created_at: issue.created_at ?? null,
  updated_at: issue.updated_at ?? null,
  html_url: issue.html_url ?? null,
  comments: typeof issue.comments === 'number' ? issue.comments : null,
});

const normalizeComment = comment => ({
  id: String(comment.id),
  body: comment.body ?? '',
  user: comment.user ? { login: comment.user.login } : null,
  created_at: comment.created_at ?? null,
});

const normalizeProposal = pull => ({
  id: String(pull.number),
  number: pull.number,
  title: pull.title ?? '',
  body: pull.body ?? '',
  state: pull.state ?? 'open',
  draft: Boolean(pull.draft),
  head: pull.head?.ref ?? null,
  headSha: pull.head?.sha ?? null,
  base: pull.base?.ref ?? null,
  user: pull.user ? { login: pull.user.login, type: pull.user.type ?? 'User' } : null,
  merged_at: pull.merged_at ?? null,
  html_url: pull.html_url ?? null,
});

export function createGitHubDriver(tier, { api = githubApi, whoami = signedInAs } = {}) {
  const repo = tier.repo || UPSTREAM;
  const web = (tier.web || `https://github.com/${repo}`).replace(/\/$/, '');

  const paginate = path => {
    const out = [];
    const sep = path.includes('?') ? '&' : '?';
    for (let page = 1; ; page++) {
      const batch = api(`${path}${sep}per_page=100&page=${page}`);
      if (!batch) return null;
      out.push(...batch);
      if (batch.length < 100) return out;
    }
  };

  return {
    id: tier.id || 'github',
    driver: 'github',
    repo,
    webUrl: web,
    gitUrl: tier.git || `${web}.git`,
    remote: tier.remote || 'origin',
    supportsSubIssues: false,
    hasBot: false,

    signedInAs: () => whoami(),

    listIssues({ state = 'open', labels = [] } = {}) {
      const q = new URLSearchParams({ state });
      if (labels.length) q.set('labels', labels.join(','));
      const raw = paginate(`repos/${repo}/issues?${q.toString()}`);
      if (!raw) throw new Error(`${repo} isn't on GitHub, or its issues are switched off.`);
      return raw.filter(i => !i.pull_request).map(normalizeIssue);
    },

    getIssue(id) {
      const raw = api(`repos/${repo}/issues/${id}`);
      return raw && !raw.pull_request ? normalizeIssue(raw) : null;
    },

    listSubIssues(id) {
      const raw = paginate(`repos/${repo}/issues/${id}/sub_issues`);
      return raw ? raw.map(normalizeIssue) : [];
    },

    createIssue({ title, body, labels = [], milestone = null }) {
      const payload = { title, body };
      if (labels.length) payload.labels = labels;
      if (milestone != null) payload.milestone = milestone;
      const raw = api(`repos/${repo}/issues`, { method: 'POST', body: payload });
      return normalizeIssue(raw);
    },

    updateIssue(id, patch) {
      const raw = api(`repos/${repo}/issues/${id}`, { method: 'PATCH', body: patch });
      return normalizeIssue(raw);
    },

    listComments(id) {
      const raw = paginate(`repos/${repo}/issues/${id}/comments`) ?? [];
      return raw.map(normalizeComment);
    },

    addComment(id, body) {
      const raw = api(`repos/${repo}/issues/${id}/comments`, { method: 'POST', body: { body } });
      if (!raw) throw new Error(`${repo} has no issue #${id}.`);
      return normalizeComment(raw);
    },

    editComment(commentId, body) {
      return api(`repos/${repo}/issues/comments/${commentId}`, { method: 'PATCH', body: { body } });
    },

    listLabels() {
      return paginate(`repos/${repo}/labels`) ?? [];
    },

    ensureLabel({ name, description = '', color = '2f55c8' }) {
      const existing = api(`repos/${repo}/labels/${encodeURIComponent(name)}`);
      if (existing) return existing;
      return api(`repos/${repo}/labels`, { method: 'POST', body: { name, description, color: color.replace(/^#/, '') } });
    },

    listMilestones({ state = 'all' } = {}) {
      return paginate(`repos/${repo}/milestones?state=${state}`) ?? [];
    },

    ensureMilestone(title) {
      const all = paginate(`repos/${repo}/milestones?state=all`) ?? [];
      const found = all.find(m => m.title.toLowerCase() === String(title).toLowerCase());
      if (found) return found;
      return api(`repos/${repo}/milestones`, { method: 'POST', body: { title } });
    },

    listProposals({ state = 'open' } = {}) {
      const raw = paginate(`repos/${repo}/pulls?state=${state}`) ?? [];
      return raw.map(normalizeProposal);
    },

    createProposal({ title, body, base = 'main', head, draft = false }) {
      const raw = api(`repos/${repo}/pulls`, { method: 'POST', body: { title, body, base, head, draft } });
      return normalizeProposal(raw);
    },

    findFork: (remotes, wanted) => findFork(remotes, wanted),
    hasCommit: (repository, sha) => hasCommit(repository, sha),
    pagesOf: repository => pagesOf(repository),
    turnOnPages: (repository, branch) => turnOnPages(repository, branch),

    rawUrl: (sha, path) => `https://raw.githubusercontent.com/${repo}/${sha}/${path.replace(/^\/+/, '')}`,
    issuesSearchUrl: label => `${web}/issues?q=${encodeURIComponent(`is:issue state:open label:${label}`)}`,
    issueUrl: id => `${web}/issues/${id}`,
  };
}

// npm run dp -- claim <issue's id or number> [--here] [--for <comment's id>|issue] [--repo <owner/name>] [--forge <github|codeberg|radicle>]:
// claims a task with a `/claim` comment on its issue and resolves ownership deterministically from the issue's
// comments (src/lib/claims-state.mjs). Works identically across GitHub, Codeberg, and Radicle with zero bots or
// waiting. `--for issue` checks ownership of a New Dreamport issue without posting a comment. A task that two people
// opened at once has two issues, and whoever claims either first has it (#3069). It looks twice before it says a task is
// yours, as another person's claim of the same moment can take the forge a moment to show. A claim says which copy of the
// project it's from, so one person at work on two computers doesn't make a task twice (lib/copy.mjs, #3074): while another
// copy of theirs is at work on it, it isn't this one's, unless `--here` takes it over.

import { UPSTREAM } from './lib/github.mjs';
import { createForge, loadForgeConfig, resolveLiveForge } from './lib/forge.mjs';
import { createGitHubDriver } from './lib/forge/github.mjs';
import { field, isNewDreamport, twinsOf } from './lib/claims.mjs';
import { AT_WORK, copyMaking, copyText, resolveClaim, resolveTogether } from '../src/lib/claims-state.mjs';
import { agoText, copyName, noteClaim } from './lib/copy.mjs';
import { holdsTasks } from '../src/lib/pieces.mjs';
import { holdsKitTasks } from '../src/lib/kits.mjs';

const USAGE = 'Usage: npm run dp -- claim <issue\'s id or number> [--here] [--for <comment\'s id>|issue] [--repo <owner/name>] [--forge <github|codeberg|radicle>]';

// how long `run` waits before it looks again at a claim it won, in milliseconds
const SETTLES = 1500;
const pause = ms => { if (ms > 0) Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, ms); };

/**
 * Claims an issue (or checks an existing claim / New Dreamport issue with `about`) deterministically using the
 * given forge adapter. Works identically across GitHub, Codeberg, and Radicle without any bot. `settles` is how long it
 * waits before it looks again at a claim that seems to have won, in milliseconds. `copy` is the copy of the project it's
 * claimed from (lib/copy.mjs), and `here` takes the task over from another of the same person's that's at work on it.
 */
export function claimOnForge(forge, issueId, { about = null, settles = 0, copy = null, here = false, noted = noteClaim } = {}) {
  const issue = forge.getIssue(issueId);
  if (!issue) throw new Error(`${forge.repo} has no issue #${issueId} to claim.`);
  if (holdsTasks(issue) || holdsKitTasks(issue)) {
    return {
      state: 'not-a-task',
      holder: null,
      who: forge.signedInAs(),
      message: `#${issueId} holds tasks and isn't a task itself, so it can't be claimed.`,
    };
  }
  const who = forge.signedInAs();

  if (about === 'issue' || isNewDreamport(issue)) {
    const folder = field(issue.body, 'Game folder')?.replace(/`/g, '').trim()?.toLowerCase() ?? null;
    if (folder) {
      const openLeads = forge.listIssues({ state: 'open' })
        .filter(item => isNewDreamport(item) && field(item.body, 'Game folder')?.replace(/`/g, '').trim()?.toLowerCase() === folder)
        .sort((a, b) => (typeof a.number === 'number' && typeof b.number === 'number' ? a.number - b.number : String(a.id ?? a.number).localeCompare(String(b.id ?? b.number))));
      const first = openLeads[0];
      if (first && String(first.id ?? first.number) !== String(issue.id ?? issue.number)) {
        const firstLead = resolveClaim(first, forge.listComments(first.id ?? first.number), { authorClaims: true }).holder ?? first.user?.login ?? 'someone';
        return {
          state: 'taken',
          holder: firstLead,
          who,
          message: `#${issueId} isn't yours on ${forge.id}: #${first.number} (@${firstLead}) already claimed ${folder}.`,
        };
      }
    }
    const comments = forge.listComments(issueId);
    const state = resolveClaim(issue, comments, { authorClaims: true });
    if (state.holder && state.holder.toLowerCase() === who.toLowerCase()) {
      return { state: 'theirs', holder: state.holder, who, message: `#${issueId} is yours to lead on ${forge.id}.` };
    }
    return {
      state: 'taken',
      holder: state.holder,
      who,
      message: `#${issueId} isn't yours on ${forge.id}${state.holder ? `: it's @${state.holder}'s` : ''}.`,
    };
  }

  const idOf = each => String(each.id ?? each.number), folder = field(issue.body, 'Game folder')?.replace(/`/g, '').trim();
  const look = () => {
    const now = forge.getIssue(issueId) ?? issue;
    const twins = twinsOf(now, folder ? forge.listIssues({ state: 'open', labels: [folder] }) : []);
    const said = new Map((now.state === 'closed' ? [now] : twins).map(each => [each, forge.listComments(each.id ?? each.number)]));
    const found = resolveTogether([...said.keys()], each => said.get(each));
    return { ...found, making: copyMaking([...said.values()].flat(), who) };
  };
  const theirs = found => found.holder?.toLowerCase() === who.toLowerCase();
  // whether another copy of the project of theirs makes it, and was at work on it lately
  const other = found => (copy && theirs(found) && found.making && found.making.copy !== copy ? found.making : null);
  const elsewhere = found => ({
    state: 'taken', holder: found.holder, who,
    message: `#${issueId} isn't this copy of the project's to make: you're making it in another one, such as on another computer, which was at work on it ${agoText(found.making.at)}. Re-run \`npm run dp -- find <game> --take\` to take the next free task. Only if that one has stopped for good, \`npm run dp -- claim ${issueId} --here\` takes it over.`,
  });
  let posted = null, from = null;
  if (about === null) {
    if (copy) {
      const before = look(), making = other(before);
      if (making && !here && Date.now() - making.at < AT_WORK) return elsewhere(before);
      // it takes over from the last copy to have made it, whether or not that one's claim still holds
      if (before.making && before.making.copy !== copy) from = before.making.copy;
    }
    posted = forge.addComment(issueId, copy ? copyText({ copy, from, at: Date.now() }) : '/claim');
  }
  let state = look();
  if (settles && (theirs(state) || !state.holder)) {
    pause(settles);
    state = look();
  }
  // the issue that stands for the task, when it isn't the one asked for
  const twin = idOf(state.issue) === idOf(issue) ? null : `#${state.issue.number ?? state.issue.id}`;
  if (other(state)) return elsewhere(state);
  if (theirs(state)) {
    if (copy && posted) noted(forge, issueId, { comment: posted.id ?? null, copy, from });
    return { state: 'theirs', holder: state.holder, who, message: twin ? `#${issueId} is the same task as ${twin}, which is yours on ${forge.id}: go by ${twin}.` : `#${issueId} is yours on ${forge.id}.` };
  }
  return {
    state: 'taken',
    holder: state.holder,
    who,
    message: `#${issueId} isn't yours on ${forge.id}${state.holder ? `: it's ${twin ? `the same task as ${twin}, which is ` : ''}@${state.holder}'s` : ''}. Re-run \`npm run dp -- find <game> --take\` to take the next free task.`,
  };
}

export async function run(args) {
  let issueId = null, about = null, here = false, repository = UPSTREAM, tier = null;
  for (let index = 0; index < args.length; index++) {
    const arg = args[index];
    if (arg === '--for' || arg === '--repo' || arg === '--forge') {
      const value = args[++index];
      if (!value || value.startsWith('--')) throw new Error(`${arg} needs a value.\n${USAGE}`);
      if (arg === '--repo') repository = value;
      else if (arg === '--forge') tier = value;
      else about = value;
    } else if (arg === '--here') {
      here = true;
    } else if (arg === '--no-bot') {
      // Accepted for backward compatibility; deterministic claiming is now always the default.
    } else if (/^(?:#?\d+|[0-9a-f]{7,40})$/i.test(arg) && issueId === null) {
      issueId = arg.replace(/^#/, '');
    } else throw new Error(USAGE);
  }
  if (issueId === null || !/^[\w.-]+\/[\w.-]+$/.test(repository) || (about !== null && (here || !/^(issue|\d+)$/.test(about)))) throw new Error(USAGE);

  const chosenTier = tier || process.env.DREAMPORTS_FORGE || loadForgeConfig().active;
  let forge;
  if (chosenTier !== 'github') {
    forge = createForge({ tier: chosenTier });
  } else if (!/^\d+$/.test(issueId)) {
    forge = resolveLiveForge({ mode: 'write' }).forge;
  } else if (repository !== UPSTREAM || process.env.DREAMPORTS_GH) {
    forge = createGitHubDriver({ id: 'github', repo: repository });
  } else {
    forge = createForge({ tier: 'github' });
  }

  let result;
  const how = { about, settles: SETTLES, copy: copyName(), here };
  try {
    result = claimOnForge(forge, issueId, how);
  } catch (error) {
    if (tier || chosenTier !== 'github' || repository !== UPSTREAM || process.env.DREAMPORTS_GH || /has no issue/.test(error.message)) throw error;
    const resolved = resolveLiveForge({ mode: 'write' });
    if (resolved.tier === 'github') throw error;
    console.log(`GitHub couldn't be reached (${error.message}); using live tier ${resolved.tier}.`);
    result = claimOnForge(resolved.forge, issueId, how);
  }
  console.log(result.message);
  return 0;
}

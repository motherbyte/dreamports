// npm run dp -- claim <issue's id or number> [--for <comment's id>|issue] [--repo <owner/name>] [--forge <github|codeberg|radicle>]:
// claims a task with a `/claim` comment on its issue and resolves ownership deterministically from the issue's
// comments (src/lib/claims-state.mjs). Works identically across GitHub, Codeberg, and Radicle with zero bots or
// waiting. `--for issue` checks ownership of a New Dreamport issue without posting a comment. A task that two people
// opened at once has two issues, and whoever claims either first has it (#3069). It looks twice before it says a task is
// yours, as another person's claim of the same moment can take the forge a moment to show.

import { UPSTREAM } from './lib/github.mjs';
import { createForge, loadForgeConfig, resolveLiveForge } from './lib/forge.mjs';
import { createGitHubDriver } from './lib/forge/github.mjs';
import { field, isNewDreamport, twinsOf } from './lib/claims.mjs';
import { resolveClaim, resolveTogether } from '../src/lib/claims-state.mjs';
import { holdsTasks } from '../src/lib/pieces.mjs';
import { holdsKitTasks } from '../src/lib/kits.mjs';

const USAGE = 'Usage: npm run dp -- claim <issue\'s id or number> [--for <comment\'s id>|issue] [--repo <owner/name>] [--forge <github|codeberg|radicle>]';

// how long `run` waits before it looks again at a claim it won, in milliseconds
const SETTLES = 1500;
const pause = ms => { if (ms > 0) Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, ms); };

/**
 * Claims an issue (or checks an existing claim / New Dreamport issue with `about`) deterministically using the
 * given forge adapter. Works identically across GitHub, Codeberg, and Radicle without any bot. `settles` is how long it
 * waits before it looks again at a claim that seems to have won, in milliseconds.
 */
export function claimOnForge(forge, issueId, { about = null, settles = 0 } = {}) {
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

  if (about === null) forge.addComment(issueId, '/claim');
  const idOf = each => String(each.id ?? each.number), folder = field(issue.body, 'Game folder')?.replace(/`/g, '').trim();
  const look = () => {
    const now = forge.getIssue(issueId) ?? issue;
    const twins = twinsOf(now, folder ? forge.listIssues({ state: 'open', labels: [folder] }) : []);
    return resolveTogether(now.state === 'closed' ? [now] : twins, each => forge.listComments(each.id ?? each.number));
  };
  const theirs = found => found.holder?.toLowerCase() === who.toLowerCase();
  let state = look();
  if (settles && (theirs(state) || !state.holder)) {
    pause(settles);
    state = look();
  }
  // the issue that stands for the task, when it isn't the one asked for
  const twin = idOf(state.issue) === idOf(issue) ? null : `#${state.issue.number ?? state.issue.id}`;
  if (theirs(state)) {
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
  let issueId = null, about = null, repository = UPSTREAM, tier = null;
  for (let index = 0; index < args.length; index++) {
    const arg = args[index];
    if (arg === '--for' || arg === '--repo' || arg === '--forge') {
      const value = args[++index];
      if (!value || value.startsWith('--')) throw new Error(`${arg} needs a value.\n${USAGE}`);
      if (arg === '--repo') repository = value;
      else if (arg === '--forge') tier = value;
      else about = value;
    } else if (arg === '--no-bot') {
      // Accepted for backward compatibility; deterministic claiming is now always the default.
    } else if (/^(?:#?\d+|[0-9a-f]{7,40})$/i.test(arg) && issueId === null) {
      issueId = arg.replace(/^#/, '');
    } else throw new Error(USAGE);
  }
  if (issueId === null || !/^[\w.-]+\/[\w.-]+$/.test(repository) || (about !== null && !/^(issue|\d+)$/.test(about))) throw new Error(USAGE);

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
  try {
    result = claimOnForge(forge, issueId, { about, settles: SETTLES });
  } catch (error) {
    if (tier || chosenTier !== 'github' || repository !== UPSTREAM || process.env.DREAMPORTS_GH || /has no issue/.test(error.message)) throw error;
    const resolved = resolveLiveForge({ mode: 'write' });
    if (resolved.tier === 'github') throw error;
    console.log(`GitHub couldn't be reached (${error.message}); using live tier ${resolved.tier}.`);
    result = claimOnForge(resolved.forge, issueId, { about, settles: SETTLES });
  }
  console.log(result.message);
  return 0;
}

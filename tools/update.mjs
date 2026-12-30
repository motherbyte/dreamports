// npm run dp -- update <game> [--base <branch>]: brings a branch up to date with main, for a pull request about to go
// out or one that conflicts. It merges main, settles conflicts in the files the tools write by itself, runs `ready`
// on what comes out, without the checks both sides passed already when only games' files differ (lib/both-passed.mjs), and commits it, so nothing that isn't proven goes on the branch. A merge is held to what both
// sides had: the check and the build pass, and no frame that matched in either side's last commit differs now, so a
// version that doesn't match every recording yet, such as one in C behind its JavaScript, can be brought up to date too. Conflicts in anything else stop
// it, with the merge left open: settle those, `git add` them and run it again. Pushing stays with whoever runs it.
// A branch built on a pull request in review (docs/TEAMS.md, Building on a piece in review) first gets that pull
// request's newest commits the same way, while it's open and once more after it has merged: a branch left behind what
// it stands on conflicts with main in every file the two share. Once that pull request is in main, main comes in as a
// commit that says it holds it (holding, in tools/lib/merge-main.mjs), as a squashed merge shares no commits with the
// branch, and git would otherwise find a conflict in every line the branch changed on top of it.
//   Exit 0: up to date, or merged and ready. Exit 2: conflicts it can't settle. Exit 1: anything else.

import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { head, remotes } from './lib/preview.mjs';
import { REPO } from './lib/paths.mjs';
import { UPSTREAM, api } from './lib/github.mjs';
import { loadForgeConfig, tierGitTarget } from './lib/forge.mjs';
import { builtOn, finishMerge, holding, isHolding, keepMainsTable, merging, newGames, provedOnBothSides, startMerge } from './lib/merge-main.mjs';
import { readRecord, treesNow, writtenOnMain } from './lib/same-proof.mjs';
import { lastPassed, notePassed, treeOf, whyAllAgain } from './lib/both-passed.mjs';

// a new process each, as the merge may have just changed the tools themselves
const tool = (...args) => spawnSync(process.execPath, [join(REPO, 'tools', 'dp.mjs'), ...args], { cwd: REPO, stdio: 'inherit' }).status === 0;

const PRIVILEGED = /^(?:tools\/|kit\/|\.github\/|src\/|worker\/|package(?:-lock)?\.json$|astro\.config\.|wrangler\.)/;

/** The game and the branch to merge, from the command's words. */
export function optionsOf(args) {
  const at = args.indexOf('--base');
  const words = at < 0 ? args : args.filter((_, index) => index !== at && index !== at + 1);
  return { game: words.find(word => !word.startsWith('--')), base: at < 0 ? 'main' : args[at + 1] };
}

export async function run(args) {
  const { game, base } = optionsOf(args);
  const allowTools = args.includes('--allow-tools');
  if (!game || !base) throw new Error('Usage: npm run dp -- update <game> [--base <branch>] [--allow-tools]');

  const names = remotes().map(remote => remote.name);
  const candidates = [];
  const seen = new Set();
  const push = (target, refName) => { if (target && !seen.has(refName)) { seen.add(refName); candidates.push({ target, refName }); } };
  if (names.includes('upstream')) push('upstream', 'upstream');
  for (const tier of loadForgeConfig(REPO).tiers ?? []) {
    const resolved = tierGitTarget(tier, names);
    if (resolved) push(resolved.target, resolved.refName);
  }
  for (const fallback of ['origin', 'codeberg', 'rad']) if (names.includes(fallback)) push(fallback, fallback);

  let remote = null, lastErr = '';
  for (const candidate of candidates) {
    const fetched = spawnSync('git', ['fetch', '--quiet', '--no-tags', candidate.target, `+refs/heads/${base}:refs/remotes/${candidate.refName}/${base}`], { cwd: REPO, encoding: 'utf8' });
    if (fetched.status === 0) {
      remote = candidate.refName;
      break;
    }
    lastErr = fetched.stderr || `fetch from ${candidate.target} failed`;
  }
  if (!remote) throw new Error(`Couldn't fetch ${base} from any tier (${candidates.map(c => c.refName).join(', ')}):\n${lastErr}`);
  const main = `${remote}/${base}`;
  const git = args => spawnSync('git', args, { cwd: REPO, encoding: 'utf8' });

  // Brings one commit in, as the start of this file says: nothing when the branch has it, or how it stopped.
  const bring = (target, name, message = `Merge ${name}`, { unreviewed = false, checked = false } = {}) => {
    if (unreviewed) {
      const raw = git(['diff', '--raw', '-z', '--no-renames', `HEAD...${target}`]).stdout ?? '';
      const entries = raw.split('\0').filter(Boolean);
      const links = [], privileged = [];
      for (let i = 0; i + 1 < entries.length; i += 2) {
        const mode = entries[i].split(' ')[1], file = entries[i + 1];
        if (mode === '120000' || mode === '160000') links.push(file);
        if (PRIVILEGED.test(file)) privileged.push(file);
      }
      if (links.length) {
        console.log(`Stopped before merging ${name}: it contains symlinks or submodules (${links.slice(0, 8).join(', ')}).`);
        return 1;
      }
      if (privileged.length && !allowTools) {
        console.log(`Stopped before merging unreviewed PR ${name}: it changes files that run on your computer (${privileged.slice(0, 8).join(', ')}). Review it first, then run update again with --allow-tools if you trust it.`);
        return 1;
      }
    }
    // Incoming paths from target relative to the merge base: if target touched none of a game's folder but what main
    // writes there by itself, kit/, or tools/ and we already hold a valid whole-proof record for that exact game + kit
    // tree, skip re-running prove.
    const incomingFiles = (git(['diff', '--name-only', `HEAD...${target}`]).stdout ?? '').split('\n').filter(Boolean);
    const touches = each => {
      const baseFolder = `games/${each.split('/')[0]}/`;
      return incomingFiles.some(file => (file.startsWith(baseFolder) && !writtenOnMain(file)) || file.startsWith('kit/') || file.startsWith('tools/') || file === 'package.json' || file === 'package-lock.json');
    };
    const { upToDate, conflicts } = startMerge(REPO, target);
    if (upToDate) return null;
    if (conflicts.length) {
      console.log(`The merge of ${name} is open, as these need a person or an agent, who reads both sides. Settle them, git add them, and run update again:\n${conflicts.map(file => `  ${file}`).join('\n')}`);
      return 2;
    }
    // a branch from before each file of C had its own (#2776) brings its proofs and names in the one file
    if (!tool('proofs', '--place')) return 1;
    // and one from before each recording had its own (#2781), its results
    if (!tool('results', '--place')) return 1;
    const games = [...new Set([game, ...provedOnBothSides(REPO)])];
    const added = newGames(REPO);
    // main passed its own checks, so when the branch passed ready too, only what the two could break together is checked
    let again = `${name} isn't main, whose files passed its own checks`;
    try {
      if (checked) again = whyAllAgain(target);
    } catch (error) {
      again = `git couldn't compare the two sides: ${error.message.split('\n')[0]}`;
    }
    if (again) console.log(`Every check runs again: ${again}.`);
    for (const each of games) {
      let skipProve = false;
      if (!touches(each)) {
        const rec = readRecord(each);
        const now = rec?.trees ? treesNow(each) : null;
        if (rec?.trees && now && (rec.trees.game === now.game || (rec.trees.played && rec.trees.played === now.played)) && rec.trees.kit === now.kit) {
          skipProve = true;
        }
      }
      if (!tool('ready', each, '--no-worse', ...(skipProve ? ['--skip-prove'] : []), ...(again ? [] : ['--joined']))) {
        console.log(`Not committed, and the merge of ${name} is still open: fix what ${each} found, and run update again.`);
        return 1;
      }
    }
    if (added.length && !tool('readme')) return 1;
    keepMainsTable(REPO, added);
    finishMerge(REPO, games, message);
    if (!again) notePassed({ game, tree: treeOf(REPO, 'HEAD'), joined: true, reworded: Boolean(lastPassed()?.reworded) });
    console.log(`Merged ${name}, and ready.`);
    return 0;
  };

  // what the branch is built on, which comes in before main. Without GitHub to ask, main comes in as it always did
  const has = (commit, other) => git(['merge-base', '--is-ancestor', commit, other]).status === 0;
  let below = [];
  try {
    const { branch } = head();
    // the branch's own pull request, for the lines that say what it builds on (paginated past 100 open PRs)
    const openPulls = [];
    for (let page = 1; ; page++) {
      const batch = api(`repos/${UPSTREAM}/pulls?state=open&per_page=100&page=${page}`) ?? [];
      openPulls.push(...batch);
      if (batch.length < 100) break;
    }
    const own = openPulls.find(pull => pull.head.ref === branch && has(pull.head.sha, 'HEAD'));
    below = builtOn(REPO, main, branch, {
      // GitHub has no answer for a commit that was never pushed, which belongs to no pull request
      pullsWith: commit => {
        try {
          return (api(`repos/${UPSTREAM}/commits/${commit}/pulls`) ?? []).map(pull => pull.number);
        } catch (error) {
          if (error.status === 422) return [];
          throw error;
        }
      },
      pullOf: number => {
        const pull = api(`repos/${UPSTREAM}/pulls/${number}`);
        return pull && { branch: pull.head.ref, open: pull.state === 'open', merged: Boolean(pull.merged_at), mergedAs: pull.merged_at ? pull.merge_commit_sha : null };
      },
      fetchHead: number => (git(['fetch', '--quiet', '--no-tags', remote, `pull/${number}/head`]).status === 0 ? git(['rev-parse', 'FETCH_HEAD']).stdout.trim() : null),
      stated: [...String(own?.body ?? '').matchAll(/^\s*builds on #(\d+)\b/gim)].map(found => Number(found[1])),
    });
  } catch (error) {
    console.log(`GitHub couldn't say which pull requests this branch is built on, so only ${main} comes in: ${error.message.split('\n')[0]}`);
  }
  const numbers = pulls => pulls.map(pull => `#${pull.number}`).join(' and ');
  // a pull request under the branch, as bring takes it: its merge is named so that builtOn knows it again
  const under = pull => [pull.head, `#${pull.number}`, `Merge #${pull.number}, which this branch is built on`, { unreviewed: !pull.inMain }];
  let merged = false;
  // each in turn, stopping at the first that can't be finished: null when all of them are in
  const all = targets => {
    for (const each of targets) {
      const stopped = bring(...each);
      if (stopped) return stopped;
      merged ||= stopped === 0;
    }
    return null;
  };
  // a merge left open by the run before goes on first, whichever it was
  const open = merging(REPO) ? git(['rev-parse', 'MERGE_HEAD']).stdout.trim() : null;
  const openPull = below.find(pull => pull.head === open);
  const opened = !open ? [] : openPull ? [under(openPull)] : [[open, ...(has(open, main) || isHolding(REPO, open, main) ? [main, undefined, { checked: base === 'main' }] : ['what was being merged'])]];
  // main last, saying which of those it holds, as by then the branch has all of each
  const held = below.filter(pull => pull.inMain);
  const mainNow = () => (has(main, 'HEAD') ? main : holding(REPO, main, held.map(pull => pull.head), `${base}, which holds ${numbers(held)}`));
  const behind = below.filter(pull => !pull.has);
  if (behind.length) console.log(`This branch is built on ${numbers(below)}, so the newest commits of ${numbers(behind)} come in first, and then ${main}.`);
  const stopped = all([...opened, ...behind.map(under)]) ?? all([[mainNow(), main, undefined, { checked: base === 'main' }]]);
  if (stopped) return stopped;
  console.log(merged ? 'Push the branch.' : `Already up to date with ${main}${below.length ? `, and with ${numbers(below)}, which it's built on` : ''}.`);
  return 0;
}

// Runs again, on main, the jobs GitHub found no Mac for (#2766). It has few to give: when none turns up for about 15
// minutes it drops the job, which ends cancelled without a computer or a step, and the build is red though nothing in it
// failed. The workflow, .github/workflows/macs.yml, starts this whenever a build with a Mac job fails on main.
//
// It looks at the newest build of each workflow on main, as that one covers every merge before it, and stays until none
// of them waits for a Mac: what GitHub's own token runs again starts no workflow when it ends, so nothing else would
// see that a second try got no Mac either.
import { readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { github } from '../stack/stack.mjs';

/** How many times a build is tried in all, which is about three hours when each try waits out GitHub's 15 minutes. */
export const TRIES = 12;
/** How long between two looks, in milliseconds. A token has 1,000 questions an hour, which every workflow shares. */
export const EVERY = 3 * 60_000;
/** The longest it stays, in milliseconds, under the six hours GitHub gives a job. */
export const LONGEST = 5.5 * 60 * 60_000;
// how many looks in a row GitHub may fail to answer
const FAILURES = 5;

/** A job that only compares what the others made, so it fails or is skipped when a Mac's result isn't there. */
export const COMPARES = /^(?:The same|Same) /;

/** The workflows in a folder with a job on a Mac. */
export const macWorkflows = (folder = '.github/workflows') => readdirSync(folder).filter(name => /\.ya?ml$/.test(name) && /\bmacos-/.test(readFileSync(join(folder, name), 'utf8')));

// whether GitHub dropped a job for having no computer: one stopped by a person or by a newer build looks the same, but
// for what GitHub says on it
async function gotNone(gh, job) {
  if (job.conclusion !== 'cancelled' || job.runner_name || job.steps?.length || !job.labels?.some(label => label.startsWith('macos'))) return false;
  const said = await gh.get(`/check-runs/${job.id}/annotations`) ?? [];
  return said.some(({ message }) => /not acquired by Runner/i.test(message ?? ''));
}

/**
 * Looks once at the newest build on main of each of `files`, and runs again those that failed for want of a Mac alone.
 * Returns the files whose build was run again and hasn't ended, for the next look.
 */
export async function look({ gh, files, log = console.log }) {
  const waiting = [];
  for (const file of files) {
    const { workflow_runs: runs = [] } = await gh.get(`/actions/workflows/${file}/runs?branch=main&per_page=20`) ?? {};
    // a fork's pull request may come from a branch it calls main too
    const run = runs.find(each => each.event !== 'pull_request');
    if (!run) continue;
    if (run.status !== 'completed') {
      // a first try starts the workflow again if it fails
      if (run.run_attempt > 1) waiting.push(file);
      continue;
    }
    if (run.conclusion !== 'failure') continue;
    const { jobs = [] } = await gh.get(`/actions/runs/${run.id}/jobs?filter=latest&per_page=100`) ?? {};
    const lost = [], own = [];
    for (const job of jobs) {
      if (['success', 'skipped', 'neutral'].includes(job.conclusion) || COMPARES.test(job.name)) continue;
      (await gotNone(gh, job) ? lost : own).push(job.name);
    }
    if (!lost.length) continue;
    const called = `${run.name} (${run.html_url})`;
    if (own.length) {
      log(`${called} stays as it is: ${lost.join(', ')} got no Mac, but ${own.join(', ')} failed for a reason of its own.`);
    } else if (run.run_attempt >= TRIES) {
      log(`::warning title=No Mac::${called} was tried ${run.run_attempt} times and ${lost.join(', ')} got no Mac, so it stays red.`);
    } else {
      const next = run.run_attempt + 1;
      await gh.post(`/actions/runs/${run.id}/rerun-failed-jobs`);
      log(`${called} runs again, try ${next} of ${TRIES}: ${lost.join(', ')} got no Mac.`);
      waiting.push(file);
    }
  }
  return waiting;
}

/** Looks until no build it ran again is left waiting, or `longest` has passed. */
export async function stay({ gh, files, log = console.log, sleep = ms => new Promise(done => setTimeout(done, ms)), now = Date.now, longest = LONGEST }) {
  const end = now() + longest;
  let failures = 0;
  for (let waiting = files; ;) {
    try {
      // every one each time, as another may have failed while this looked after the first
      waiting = await look({ gh, files, log });
      failures = 0;
    } catch (error) {
      if (++failures >= FAILURES) throw error;
      log(`GitHub didn't answer, so this looks again: ${error.message}`);
    }
    if (!waiting.length) return;
    if (now() + EVERY >= end) return log(`::warning title=No Mac::Still waiting for ${waiting.join(', ')}, and this can't stay longer.`);
    await sleep(EVERY);
  }
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  await stay({ gh: github({ repository: process.env.GITHUB_REPOSITORY, token: process.env.GH_TOKEN }), files: macWorkflows() });
}

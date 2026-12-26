// The decisions that shaped the project: each in a file of its own in docs/history/, named after the issue that made it,
// and those up to #2770 as lines of docs/HISTORY.md (#2772). help --history searches both, and the unit tests keep a new
// one out of the shared file, where any two pull requests that each add a line clash.

import { existsSync, readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { REPO } from './paths.mjs';

export const SHARED = 'docs/HISTORY.md', FOLDER = 'docs/history';

/** The last issue whose decision is a line of the shared file. */
export const LAST_SHARED = 2770;

// an issue's number, or its ID on Radicle, and words after it when one issue has more than one file
const NAME = /^(?:\d+|[0-9a-f]{7,40})(?:-[a-z0-9]+)*\.md$/;

/** Every decision, as { file, issue, text }, the newest first: `issue` is the number of the one that made it, or null. */
export function readDecisions(repo = REPO) {
  const shared = readFileSync(join(repo, SHARED), 'utf8').split('\n').filter(line => line.startsWith('- '))
    .map(line => ({ file: SHARED, issue: Number(/^- Since #(\d+)/.exec(line)?.[1]) || null, text: line.slice(2) }));
  const folder = join(repo, FOLDER);
  const own = (existsSync(folder) ? readdirSync(folder) : []).filter(name => name.endsWith('.md'))
    .map(name => ({ file: `${FOLDER}/${name}`, issue: Number(/^(\d+)[-.]/.exec(name)?.[1]) || null, text: readFileSync(join(folder, name), 'utf8').trim() }));
  return [...own, ...shared].sort((a, b) => (b.issue ?? 0) - (a.issue ?? 0));
}

/** The decisions that have every one of `words`, in any case. */
export const decisionsWith = (words, decisions = readDecisions()) =>
  decisions.filter(({ text }) => words.every(word => text.toLowerCase().includes(word.toLowerCase())));

/** What's wrong with where the decisions are, one line each. */
export function historyProblems(repo = REPO) {
  const folder = join(repo, FOLDER), said = [];
  for (const { file, issue, text } of readDecisions(repo)) {
    if (file === SHARED) {
      if (issue > LAST_SHARED) said.push(`${SHARED} has a new line, for #${issue}. Put it in a file of its own, ${FOLDER}/${issue}.md, so it clashes with nobody's.`);
    } else if (!text) said.push(`${file} is empty.`);
  }
  for (const name of existsSync(folder) ? readdirSync(folder) : []) {
    if (!NAME.test(name)) said.push(`${FOLDER}/${name} isn't named after the issue that made the decision, such as ${FOLDER}/2772.md.`);
  }
  return said;
}

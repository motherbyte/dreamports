// Which copy of the project makes a task (#3074). A claim says who has it, and the notes of lib/taking.mjs tell apart
// the sessions of one copy, whose worktrees share git's own folder. Somebody at work on two computers is one person in
// two copies, and neither sees the other's notes. So a claim also names the copy it's from, by eight digits drawn at
// random that say nothing of the computer, and when that copy was last at work, in a comment of its text nobody sees
// (src/lib/claims-state.mjs, copyText). While tools run in the folder of a task's session, that time is written again
// once an hour, in a process of its own, so no tool waits for it.

import { spawn } from 'node:child_process';
import { randomBytes } from 'node:crypto';
import { mkdirSync, readFileSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { copyText } from '../../src/lib/claims-state.mjs';
import { writeWhole, oneAtATime } from './shared.mjs';
import { noteHere, notesFolder, sessionId } from './taking.mjs';

/** How long after a claim's time was written it's written again, in milliseconds. */
export const SAID_AGAIN = 60 * 60 * 1000;

const read = file => {
  try {
    return readFileSync(file, 'utf8');
  } catch {
    return null;
  }
};

/** This copy's eight digits, drawn the first time they're asked for, or null where they can't be kept: claims then say
 *  only whose they are, as they did before. */
export function copyName(dir = notesFolder()) {
  const file = join(dir, 'copy'), known = () => /^[0-9a-f]{8}$/.exec(read(file) ?? '')?.[0] ?? null;
  if (known()) return known();
  try {
    mkdirSync(dir, { recursive: true });
    return oneAtATime(dir, () => {
      if (!known()) writeWhole(file, randomBytes(4).toString('hex'));
      return known();
    });
  } catch {
    return null;
  }
}

/** How long ago a time was, in words: 12 minutes ago. */
export function agoText(at, now = Date.now()) {
  const minutes = Math.max(0, Math.round((now - at) / 60000)), hours = Math.round(minutes / 60), days = Math.round(hours / 24);
  const some = (n, word) => `${n} ${word}${n === 1 ? '' : 's'} ago`;
  return minutes < 2 ? 'just now' : minutes < 120 ? some(minutes, 'minute') : hours < 48 ? some(hours, 'hour') : some(days, 'day');
}

const fileOf = (repository, number, dir) => join(dir, `claim-${String(repository).replace(/[^\w.-]/g, '-')}-${number}.json`);
// the tools' own tests claim on a stand-in for the forge, whose tasks are nobody's
const standIn = () => Boolean(process.env.DREAMPORTS_GH);

/** Keeps which comment has this copy's claim on a task, so its time can be written again: `claim` is { comment, copy,
 *  from }, on `forge`. One whose comments can't be changed keeps the time of the claim. */
export function noteClaim(forge, number, claim, { dir = notesFolder(), now = Date.now() } = {}) {
  if (standIn() || !forge.editComment || !claim.comment) return;
  try {
    mkdirSync(dir, { recursive: true });
    writeWhole(fileOf(forge.repo, number, dir), JSON.stringify({ tier: forge.id, repository: forge.repo, number, ...claim, at: now }));
  } catch {
    // the claim is made, and its time stays the one it was made at
  }
}

/** Starts writing the time of this folder's task again, when its session runs a tool and it's an hour old. */
export function sayAtWork({ dir, now = Date.now(), start = begin } = {}) {
  if (standIn()) return false;
  try {
    const folder = dir ?? notesFolder(), note = noteHere(folder);
    if (!note || (note.session && note.session !== sessionId())) return false;
    const file = fileOf(note.repository, note.number, folder), claim = JSON.parse(read(file) ?? 'null');
    if (!claim || now - claim.at < SAID_AGAIN) return false;
    // first, so the tools that start meanwhile don't each write it
    writeWhole(file, JSON.stringify({ ...claim, at: now }));
    start(file);
    return true;
  } catch {
    // only what other computers are told: the tool runs all the same
    return false;
  }
}

function begin(file) {
  spawn(process.execPath, [fileURLToPath(import.meta.url), file], { detached: true, stdio: 'ignore', windowsHide: true }).unref();
}

/** Writes the time of the claim in `file` again on its forge, unless the task is closed, which ends its note. */
export async function sayAgain(file, forge = null) {
  const claim = JSON.parse(readFileSync(file, 'utf8'));
  // read only here, as every tool reads this file as it starts
  forge ??= claim.tier === 'github' ? (await import('./forge/github.mjs')).createGitHubDriver({ id: 'github', repo: claim.repository })
    : (await import('./forge.mjs')).createForge({ tier: claim.tier });
  if (forge.getIssue(claim.number)?.state !== 'open') return rmSync(file, { force: true });
  forge.editComment(claim.comment, copyText(claim));
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  try {
    await sayAgain(process.argv[2]);
  } catch {
    // the forge can't be reached now, and the next hour tries again
  }
}

// What several folders of work on one computer share, which lib/workspace.mjs links into each: one session at a time
// where two at once would clash, and a tool installed so that it's there whole or not at all, for every folder (#2770).

import { mkdirSync, renameSync, rmSync, writeFileSync } from 'node:fs';
import { basename, dirname, join } from 'node:path';
import { threadId } from 'node:worker_threads';

// Node's own SQLite, without its note that it's experimental, or undefined in a Node built without it
function sqlite() {
  const emit = process.emitWarning;
  process.emitWarning = (warning, ...rest) => { if (!/SQLite/.test(String(warning))) emit.call(process, warning, ...rest); };
  try {
    return process.getBuiltinModule('node:sqlite');
  } finally {
    process.emitWarning = emit;
  }
}

/**
 * Runs `work` while no other session on this computer runs its own on what's in `dir`, and returns what it returns,
 * so of any number of sessions that ask at once one goes first (#2762). The turn is SQLite's lock on an empty file,
 * which the computer gives back when a process ends, however it ends. A lock file of our own would have to be taken
 * from a session that ended halfway, and two sessions doing that at once is the same clash again. Where `work` gives a
 * promise, the turn is held until it's settled. Throws after waiting `wait` milliseconds for its turn, saying what the
 * others have been `doing`.
 */
export function oneAtATime(dir, work, { wait = 60000, doing = 'taking tasks' } = {}) {
  const { DatabaseSync } = sqlite() ?? {};
  if (!DatabaseSync) return work();
  const turn = new DatabaseSync(join(dir, 'turn.db'));
  let settling = null;
  try {
    turn.exec(`PRAGMA busy_timeout = ${wait}`);
    try {
      turn.exec('BEGIN EXCLUSIVE');
    } catch (error) {
      if (error.errcode === 5) throw new Error(`Other sessions on this computer have been ${doing} for ${Math.round(wait / 1000)} seconds. Run this again.`);
      throw error;
    }
    const done = work();
    if (!(done instanceof Promise)) return done;
    settling = done.finally(() => turn.close());
    return settling;
  } finally {
    if (!settling) turn.close();
  }
}

/**
 * Writes a file beside its place and moves it there, so a tool that reads it meanwhile finds it whole, as it was or as
 * it is now (#2814). Where it can't be moved, as over a file another program has open on Windows, it's written in place.
 */
export function writeWhole(file, text) {
  const beside = `${file}.writing-${process.pid}`;
  writeFileSync(beside, text);
  try {
    renameSync(beside, file);
  } catch {
    rmSync(beside, { force: true });
    writeFileSync(file, text);
  }
}

// how long a folder waits for another that's making what it needs, which takes a slow computer many minutes, and what
// this process is making, by the folder it goes in
export const MAKING = 30 * 60 * 1000;
const turns = new Map();

/**
 * Something several folders of work share in `dir` that takes minutes to make, such as a compiler: what `found()`
 * gives once it's there, which it says with anything but null. Where it isn't, `make()` makes it, one at a time on this
 * computer, so of several folders that need it at once one makes it and the others wait and find it (#2870). In this
 * process too, as waiting for the turn stops everything else the process does. So `make` never asks for another thing
 * of the same `dir`.
 */
export async function makeOnce(dir, found, make, { doing }) {
  const there = found();
  if (there !== null) return there;
  const turn = (turns.get(dir) ?? Promise.resolve()).then(() => {
    mkdirSync(dir, { recursive: true });
    return oneAtATime(dir, async () => {
      if (found() === null) await make();
      return found();
    }, { wait: MAKING, doing });
  });
  const settled = turn.then(() => {}, () => {});
  turns.set(dir, settled);
  settled.then(() => { if (turns.get(dir) === settled) turns.delete(dir); });
  return turn;
}

/**
 * Installs a tool in `folder`, which other folders of work may share: `fill(making)` writes it in a folder of its own
 * beside, and it's moved into place in one go, so a session stopped halfway leaves nothing that looks whole. `whole()`
 * says whether what's in `folder` is all there. A whole one is never deleted or replaced, as another session may be
 * reading it: of two that install at once, the first to end is kept.
 */
export function install(folder, whole, fill) {
  const beside = dirname(folder), making = join(beside, `${basename(folder)}.making-${process.pid}-${threadId}`);
  rmSync(making, { recursive: true, force: true });
  mkdirSync(making, { recursive: true });
  try {
    fill(making);
    oneAtATime(beside, () => {
      if (whole()) return;
      rmSync(folder, { recursive: true, force: true });
      renameSync(making, folder);
    }, { doing: `installing ${basename(beside)}` });
  } finally {
    rmSync(making, { recursive: true, force: true });
  }
}

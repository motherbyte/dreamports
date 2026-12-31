// One of prove, ready and update at a time on a version in a folder (#2440). Each writes the version's proof files
// and its results, and update merges and commits: two sessions at once in one folder leave files neither made, and a
// commit of what the other had staged. The first to start writes its process in .dreamports/locks/, which no commit
// takes; another is refused while that process runs, and takes its place once it has ended, however it ended. A
// tool one of them starts is let through, as ready starts prove and update starts ready. Where the processes can't
// be listed, nothing is locked and the tools start as they did before.

import { mkdirSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { uptime } from 'node:os';
import { join } from 'node:path';
import { LOCAL } from './paths.mjs';
import { chainOf, processes, stillHere } from './taking.mjs';
import { sayAtWork } from './copy.mjs';

/** The tools that take a folder's version one at a time. */
export const LOCKED = ['prove', 'ready', 'update'];

// the options of those tools that take a word after them
const WITH_A_WORD = ['--stills', '--state', '--at-once', '--task', '--base'];

/** The version a command's words name, its first that isn't an option or an option's own word, or null. */
export const versionIn = args => args.find((word, at) => !word.startsWith('--') && !WITH_A_WORD.includes(args[at - 1])) ?? null;

// whether a process with this number runs, which costs nothing to ask
const runs = pid => {
  try {
    process.kill(pid, 0);
    return true;
  } catch (error) {
    return error.code === 'EPERM';
  }
};

/**
 * Takes `version` in this folder for `tool`. Returns { held, release }: `held` is null when it's this process's now,
 * or a tool above this one has it, and otherwise the { pid, tool } that has it; `release()` gives it back.
 *
 * A holder is its process's number and when it took the version. It still has it while a process with that number
 * runs that started before then, as a number given to a younger process is another's. The processes are listed,
 * through `list`, only when a holder's number is in use: with nobody holding the version, as nearly always, taking it
 * is one file written.
 */
export function lock(tool, version, { dir = join(LOCAL, 'locks'), pid = process.pid, now = Date.now(), booted = now - uptime() * 1000, list = processes, alive = runs } = {}) {
  const none = { held: null, release() {} };
  const file = join(dir, `${version.replace(/[^\w.-]+/g, '-')}.json`);
  const read = () => {
    try {
      return JSON.parse(readFileSync(file, 'utf8'));
    } catch {
      return null;
    }
  };
  mkdirSync(dir, { recursive: true });
  for (let tries = 0; tries < 3; tries++) {
    try {
      writeFileSync(file, JSON.stringify({ pid, at: now, tool, version }), { flag: 'wx' });
      return {
        held: null,
        release() {
          if (read()?.pid === pid) rmSync(file, { force: true });
        },
      };
    } catch (error) {
      if (error.code !== 'EEXIST') throw error;
    }
    const holder = read();
    if (holder && holder.at > booted && alive(holder.pid)) {
      const all = list();
      // where the processes can't be listed, nothing is locked
      if (!all.size) return none;
      const same = all.get(holder.pid)?.started <= holder.at + 2000;
      if (same) return holder.pid === pid || chainOf(all, pid).some(process => process.pid === holder.pid) ? none : { ...none, held: holder };
    }
    // one being written this instant reads as nothing yet
    let age = Infinity;
    try {
      age = Date.now() - statSync(file).mtimeMs;
    } catch {
      // gone already
    }
    if (!holder && age < 2000) return { ...none, held: { pid: null, tool: 'a tool' } };
    // its process has ended, however it ended
    rmSync(file, { force: true });
  }
  return { ...none, held: read() ?? { pid: null, tool: 'a tool' } };
}

/**
 * What every tool does as it starts in this folder (tools/dp.mjs): marks the folder's note (lib/taking.mjs), tells the
 * person's other computers its task is being made (lib/copy.mjs), and for
 * prove, ready and update takes the version. Returns what gives the version back, and throws when another session
 * has it.
 */
export function enter(tool, args) {
  stillHere();
  sayAtWork();
  const version = LOCKED.includes(tool) ? versionIn(args) : null;
  if (!version) return () => {};
  const { held, release } = lock(tool, version);
  if (held) throw new Error(`Another session is running ${held.tool} on ${version} in this folder${held.pid ? `, as process ${held.pid}` : ''}, and two at once would write the same files. Wait until it has ended and run this again. If that session isn't this one, this folder is its to work in: leave it as it is.`);
  return release;
}

// Which session on this computer makes which task, and in which folder (#1863). Claims tell people apart, not
// sessions: someone who starts /dreamport twice at once is one GitHub user both times, so `find --take` handed both
// the same task, the bot told each it was theirs, and in one folder they wrote the same files on the same branch.
//
// So `find --take` leaves a note for the folder it runs in, in git's own folder, which every worktree of a clone
// shares and no commit takes: the task it handed out, and the processes above it, of which the first still running
// is the session's. A note counts until its task is in review or closed: while a process of its own runs, however
// long, and for an hour after a tool last ran in its folder (tools/dp.mjs marks each run). In that hour, a note with
// nothing of its own running is one of two things nobody can tell apart, a session that ended or one that carried on
// under new processes, as after the computer restarts (#2440): its task stays with its folder, where the next tool
// run writes the session's processes into it again, and no other folder is handed it. Where the processes can't be
// listed, no note counts and the tools answer as they did before.
//
// Who has a task is read and written by one session at a time (#2762), so of any number that ask at once one gets it.
//
// A note is one of three things that keep two sessions apart. `find --take` also looks at git itself, where a task's
// branch is checked out (lib/branches.mjs), and prove, ready and update take a folder's version one at a time
// (lib/lock.mjs).

import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, readdirSync, renameSync, rmSync, statSync, utimesSync, writeFileSync } from 'node:fs';
import { uptime } from 'node:os';
import { isAbsolute, join, resolve } from 'node:path';
import { LOCAL, REPO } from './paths.mjs';

/** How long a note counts with no tool run in its folder, in milliseconds. */
export const QUIET = 60 * 60 * 1000;

/** How long a note's processes are taken as they were written, before a tool run lists them again, in milliseconds. */
export const LISTED = 10 * 60 * 1000;

/** Every process on this computer: a Map from its number to { parent, started }, empty when they can't be listed. */
export function processes() {
  const all = new Map(), windows = process.platform === 'win32';
  try {
    const out = windows
      ? execFileSync('powershell.exe', ['-NoProfile', '-NonInteractive', '-Command',
        'Get-CimInstance Win32_Process | ForEach-Object { "$($_.ProcessId) $($_.ParentProcessId) $($_.CreationDate.ToUniversalTime().Ticks)" }'],
      { encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'], timeout: 30000 })
      : execFileSync('ps', ['-A', '-o', 'pid=,ppid=,lstart='], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'], timeout: 30000, env: { ...process.env, LC_ALL: 'C' } });
    for (const line of out.split('\n')) {
      const found = /^\s*(\d+)\s+(\d+)\s+(\S.*?)\s*$/.exec(line);
      if (!found) continue;
      // .NET counts in ticks of 100 nanoseconds from the year 1, past what a number holds exactly
      const started = windows ? (/^\d+$/.test(found[3]) ? Number((BigInt(found[3]) - 621355968000000000n) / 10000n) : NaN) : Date.parse(found[3]);
      if (Number.isFinite(started)) all.set(Number(found[1]), { parent: Number(found[2]), started });
    }
  } catch {
    // none listed: no note counts
  }
  return all;
}

/** The processes above `pid`, nearest first, each { pid, started }. */
export function chainOf(all, pid) {
  const chain = [], seen = new Set([pid]);
  for (let at = all.get(pid); at && all.has(at.parent) && !seen.has(at.parent);) {
    const parent = all.get(at.parent);
    // a parent's number that a younger process has since been given isn't its parent
    if (parent.started > at.started + 1000) break;
    chain.push({ pid: at.parent, started: parent.started });
    seen.add(at.parent);
    at = parent;
  }
  return chain;
}

/**
 * The processes above this one, with the session's own when the agent `named` it and the chain doesn't reach it:
 * Claude Code gives its number in CLAUDE_PID, and in Git Bash on Windows a wrapper such as `timeout` runs a command
 * under a process that has ended by the time it's looked for, which cuts the chain short.
 */
export function above(all, pid = process.pid, named = Number(process.env.CLAUDE_PID)) {
  const chain = chainOf(all, pid);
  if (!all.has(named) || chain.some(process => process.pid === named)) return chain;
  return [...chain, { pid: named, started: all.get(named).started }, ...chainOf(all, named)];
}

/** Per-conversation/session environment variables exposed by AI coding tools (never OS/desktop-wide ones). */
const SESSION_ENV_VARS = [
  'DREAMPORTS_SESSION',
  'ANTIGRAVITY_CONVERSATION_ID',
  'CLAUDE_SESSION_ID',
  'CLAUDE_CODE_SESSION_ID',
  'CODEX_THREAD_ID',
  'CODEX_SESSION_ID',
  'OPENCODE_SESSION_ID',
  'CURSOR_SESSION_ID',
  'GEMINI_SESSION_ID',
  'DEEPSEEK_SESSION_ID',
  'WINDSURF_SESSION_ID',
  'AIDER_SESSION_ID',
  'CLINE_TASK_ID',
  'ROO_TASK_ID',
];

/**
 * The current agent conversation/session identity from `env`, or null when the host does not expose one.
 * Combines the variable name and trimmed value so two agents cannot collide on the same bare token.
 */
export function sessionId(env = process.env) {
  for (const name of SESSION_ENV_VARS) {
    const value = typeof env?.[name] === 'string' ? env[name].trim() : '';
    if (value) return `${name}:${value}`;
  }
  return null;
}

/**
 * Whose a note is, as the session in `folder` sees it: 'mine' when it's this session's or free for it to make its
 * own, 'other' when another session has its task, and 'gone' when the note no longer counts.
 */
export function whose(note, { all, mine, folder, session, now = Date.now(), over = () => false }) {
  if (over(note.repository, note.number)) return 'gone';
  if (!all.size && !note.session && !session) return 'gone';
  const above = process => mine.some(own => own.pid === process.pid && own.started === process.started);
  const running = (note.chain ?? []).filter(process => all.get(process.pid)?.started === process.started);
  const quiet = now - note.at > QUIET;
  // a process of its own still runs: its session's, or a command's of it
  if (running.length && !above(running[0])) {
    // past the hour too, as during a long build, where the two sessions' processes meet higher up: there, what runs
    // is known not to be something above them both, such as the app, which a chain cut short can't say
    return !quiet || running.some(above) ? 'other' : 'gone';
  }
  if (quiet) return 'gone';
  if (note.session || session) {
    if (note.session !== session) return 'other';
  }
  // nothing of its own runs (or both share the same session id): it ended, or carried on under new processes, and only its own folder gets its task
  return folder !== undefined && note.folder !== undefined && sameFolder(note.folder) === sameFolder(folder) ? 'mine' : 'other';
}

// where the notes are kept: git's own folder, which a clone's worktrees share
let cachedNotesFolder = null;
function notesFolder() {
  if (cachedNotesFolder) return cachedNotesFolder;
  // Fast path: when REPO/.git is a plain directory (the normal clone case), its git common dir is REPO/.git itself,
  // avoiding a `git rev-parse` subprocess on every single tool invocation.
  const dotGit = join(REPO, '.git');
  try {
    if (existsSync(dotGit) && statSync(dotGit).isDirectory()) {
      cachedNotesFolder = join(dotGit, 'dreamports-taking');
      return cachedNotesFolder;
    }
  } catch {}
  try {
    const dir = execFileSync('git', ['rev-parse', '--git-common-dir'], { cwd: REPO, encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] }).trim();
    cachedNotesFolder = join(isAbsolute(dir) ? dir : resolve(REPO, dir), 'dreamports-taking');
    return cachedNotesFolder;
  } catch {
    return join(LOCAL, 'taking');
  }
}

const sameFolder = folder => (process.platform === 'win32' ? resolve(folder).toLowerCase() : resolve(folder));
const folderFile = (dir, folder) => join(dir, `folder-${createHash('sha1').update(sameFolder(folder)).digest('hex').slice(0, 16)}.json`);
const read = file => {
  try {
    return { ...JSON.parse(readFileSync(file, 'utf8')), at: statSync(file).mtimeMs };
  } catch {
    return null;
  }
};
// whole or not at all, as another session may be reading it
const write = (file, note) => {
  writeFileSync(`${file}.${process.pid}`, JSON.stringify(note));
  renameSync(`${file}.${process.pid}`, file);
};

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
 * Runs `work` while no other session on this computer runs its own on the notes in `dir`, and returns what it
 * returns: who has a task is read and written in one go, so of any number of sessions that ask at once one gets it
 * (#2762). The turn is SQLite's lock on an empty file, which the computer gives back when a process ends, however it
 * ends. A lock file of our own would have to be taken from a session that ended halfway, and two sessions doing that
 * at once is the same clash again. Throws after waiting `wait` milliseconds for its turn.
 */
export function oneAtATime(dir, work, { wait = 60000 } = {}) {
  const { DatabaseSync } = sqlite() ?? {};
  if (!DatabaseSync) return work();
  const turn = new DatabaseSync(join(dir, 'turn.db'));
  try {
    turn.exec(`PRAGMA busy_timeout = ${wait}`);
    try {
      turn.exec('BEGIN EXCLUSIVE');
    } catch (error) {
      if (error.errcode === 5) throw new Error(`Other sessions on this computer have been taking tasks for ${Math.round(wait / 1000)} seconds. Run this again.`);
      throw error;
    }
    return work();
  } finally {
    turn.close();
  }
}

/**
 * The sessions making tasks on this computer, as the one in `folder` sees them. `over(repository, number)` says a
 * task is in review or closed, so its note no longer counts.
 *
 * Returns { here, busy, take }: `here()` is the task number another live session makes in this very folder, or null;
 * `busy(repository)` the numbers other live sessions make; and `take(repository, number)` leaves this session's note
 * for a task, or answers false when another session got there first.
 */
export function sessions({ dir = notesFolder(), folder = REPO, all, mine, session, now, over } = {}) {
  // Resolve the process list lazily so `here()` and `busy()` never spawn `ps` / PowerShell when there are no notes.
  let resolvedAll = all, resolvedMine = mine, listed = 0;
  const resolvedSession = session === undefined ? sessionId() : session;
  const how = () => {
    if (!resolvedAll) {
      listed = Date.now();
      resolvedAll = processes();
    }
    resolvedMine ??= above(resolvedAll);
    return { all: resolvedAll, mine: resolvedMine, folder, session: resolvedSession, now, over };
  };
  const notes = () => (existsSync(dir) ? readdirSync(dir) : []).filter(name => /^folder-[0-9a-f]+\.json$/.test(name)).map(name => read(join(dir, name))).filter(Boolean);
  const others = () => {
    const list = notes();
    if (!list.length) return [];
    const ctx = how();
    return list.filter(note => whose(note, ctx) === 'other');
  };
  const own = folderFile(dir, folder);
  const inFolder = () => {
    const note = read(own);
    return note && whose(note, how()) === 'other' ? note : null;
  };
  return {
    here: () => inFolder()?.number ?? null,
    busy: repository => new Set(others().filter(note => note.repository === repository).map(note => note.number)),
    take(repository, number) {
      const ctx = how();
      // without the session's process or session id a note would count for nobody, so none is left
      if (!ctx.mine.length && !ctx.session) return true;
      mkdirSync(dir, { recursive: true });
      return oneAtATime(dir, () => {
        // a note left since the processes were listed may be of a session that wasn't running yet
        if (!all && notes().some(note => note.at > listed - 1000)) resolvedAll = null;
        if (others().some(note => note.repository === repository && note.number === number)) return false;
        // a folder holds one session at a time
        if (inFolder()) return false;
        write(own, { folder, repository, number, chain: ctx.mine, ...(ctx.session ? { session: ctx.session } : {}), listed: Date.now() });
        return true;
      });
    },
  };
}

/**
 * Marks that the tools ran in this folder now, which keeps its session's note counting, and writes the processes
 * above this one into it, so a session that carried on under new ones counts as running again (#2440). A note whose
 * own session still runs keeps its processes, whoever runs a tool in its folder. Listing every process takes a second
 * or more on Windows, and this runs with every tool, so they're listed only when the note's were written before the
 * computer last started, or more than ten minutes ago: until then only the note's time is marked.
 */
export function stillHere({ dir, folder = REPO, all, mine, session, now = Date.now(), booted = now - uptime() * 1000 } = {}) {
  try {
    const file = folderFile(dir ?? notesFolder(), folder), note = read(file);
    if (!note) return;
    const resolvedSession = session === undefined ? sessionId() : session;
    if (!all && now - note.at <= QUIET && (note.session ?? null) === (resolvedSession ?? null) && note.listed > booted && now - note.listed < LISTED) {
      return utimesSync(file, new Date(), new Date());
    }
    // read again in its turn, as another session may have left its own here since
    oneAtATime(dir ?? notesFolder(), () => {
      const note = read(file);
      if (!note) return;
      all ??= processes();
      mine ??= above(all);
      const owner = whose(note, { all, mine, folder, session: resolvedSession, now });
      if (owner === 'gone') return rmSync(file, { force: true });
      if (owner === 'other' || (!mine.length && !resolvedSession)) return;
      const nextSession = resolvedSession || note.session;
      write(file, { folder: note.folder, repository: note.repository, number: note.number, chain: mine, ...(nextSession ? { session: nextSession } : {}), listed: now });
    });
  } catch {
    // nothing to mark
  }
}

/**
 * Asks for a task until one can be handed to this folder's session, as `find --take` does. `ask()` is
 * lib/take.mjs's answer with `busy` left out, `nearby` this folder's sessions(), and `branchOf(number)` where a
 * task's branch is (lib/branches.mjs). A task whose branch is checked out in another folder is never handed out,
 * with or without a note: whoever has that folder has it.
 *
 * Returns { found, at, elsewhere, inUse }: the answer and where its task's branch is, Map(task → where) of the
 * tasks passed over for being made in another folder, and the task another session makes in this very folder, when
 * nothing can be taken here.
 */
export function handOut({ ask, nearby, repository, busy, branchOf, elsewhere = new Map() }) {
  for (;;) {
    const found = ask();
    if (!found.piece) return { found, at: null, elsewhere, inUse: null };
    const at = branchOf(found.piece.number);
    if (at.elsewhere.length) elsewhere.set(found.piece.number, at);
    // of two sessions handed a task at once, one leaves its note first, and the other goes on to the next
    else if (nearby.take(repository, found.piece.number)) return { found, at, elsewhere, inUse: null };
    else if (nearby.here() !== null) return { found: null, at: null, elsewhere, inUse: nearby.here() };
    busy.add(found.piece.number);
  }
}

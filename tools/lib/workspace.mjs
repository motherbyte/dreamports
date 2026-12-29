// Automatic per-session git worktree isolation for /dreamport (#2579).
// Any coding agent starting from a shared workspace or a busy folder gets an isolated linked worktree under
// <mainRepo>/.dreamports/worktrees/ so concurrent sessions on one computer never collide on files or branches.

import { execFileSync } from 'node:child_process';
import { createHash, randomBytes } from 'node:crypto';
import { copyFileSync, cpSync, existsSync, mkdirSync, readdirSync, realpathSync, statSync, symlinkSync } from 'node:fs';
import { basename, dirname, isAbsolute, join, resolve } from 'node:path';
import { REPO } from './paths.mjs';
import { sessionId, sessions } from './taking.mjs';

const git = (cwd, ...args) => {
  try {
    return execFileSync('git', args, { cwd, encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] }).trim();
  } catch {
    return null;
  }
};

const real = folder => {
  try {
    return realpathSync(folder);
  } catch {
    return resolve(folder);
  }
};

/** Whether `folder` is a linked git worktree (its `.git` is a file pointing to the common git dir). */
export function isLinkedWorktree(folder) {
  const dotGit = join(folder, '.git');
  try {
    return existsSync(dotGit) && statSync(dotGit).isFile();
  } catch {
    return false;
  }
}

/** The common git directory for `folder` (`.git` of the main checkout). */
function gitCommonDirOf(folder) {
  const dotGit = join(folder, '.git');
  try {
    if (existsSync(dotGit) && statSync(dotGit).isDirectory()) return real(dotGit);
  } catch {}
  const common = git(folder, 'rev-parse', '--git-common-dir');
  if (!common) return join(real(folder), '.git');
  return real(isAbsolute(common) ? common : resolve(folder, common));
}

/** The main repository checkout root for `folder` (resolves linked worktrees back to the parent checkout). */
export function mainRepoOf(folder) {
  const common = gitCommonDirOf(folder);
  return basename(common) === '.git' ? dirname(common) : real(folder);
}

/** The current branch name of `folder`, `'HEAD'` when detached, or null if not a git checkout. */
export function currentBranch(folder) {
  return git(folder, 'rev-parse', '--abbrev-ref', 'HEAD');
}

function linkOrCopy(src, dst) {
  if (!existsSync(src) || existsSync(dst)) return;
  try {
    if (statSync(src).isDirectory()) {
      symlinkSync(src, dst, process.platform === 'win32' ? 'junction' : 'dir');
    } else if (process.platform === 'win32') {
      copyFileSync(src, dst);
    } else {
      symlinkSync(src, dst);
    }
  } catch {
    // best-effort hydration; never fail isolation if a concurrent process or platform restriction blocks linking
    try {
      if (!existsSync(dst) && statSync(src).isFile()) copyFileSync(src, dst);
    } catch {}
  }
}

function copyIfMissing(src, dst) {
  if (!existsSync(src) || existsSync(dst)) return;
  try {
    copyFileSync(src, dst);
  } catch {}
}

/**
 * Hydrates a linked worktree with shared dependencies (`node_modules`), remembered ROM locations (`copies.json`),
 * prebuilt tools, and shared content-addressed caches from `mainRepo/.dreamports/`.
 * Mutable per-game caches (`c/stack` and `twin` memories/types) are seeded once without symlinking.
 */
export function hydrateWorktree(mainRepo, wtPath) {
  linkOrCopy(join(mainRepo, 'node_modules'), join(wtPath, 'node_modules'));
  const mainLocal = join(mainRepo, '.dreamports');
  const wtLocal = join(wtPath, '.dreamports');
  mkdirSync(wtLocal, { recursive: true });
  copyIfMissing(join(mainLocal, 'copies.json'), join(wtLocal, 'copies.json'));
  for (const dirName of ['sdl3', 'sources']) {
    linkOrCopy(join(mainLocal, dirName), join(wtLocal, dirName));
  }
  // Tools whichever folder first needs one installs for them all (lib/shared.mjs), so they're linked before they're there.
  // Content-addressed proof, compiler, and reference caches are safe to share across worktrees.
  for (const relCache of [
    'agbcc',
    'binaryen',
    'wasm2c',
    join('c', 'modules'),
    join('c', 'objects'),
    join('match', 'cache'),
    'reference',
    join('proofs', 'recording-cache'),
    join('twin', 'proven-cache'),
    join('twin', 'ps2-caller'),
    // the originals' compilers: the PlayStation's, the PlayStation 2's and the Nintendo 64's
    join('ps1', 'gcc'),
    join('ps2', 'ee-gcc'),
    join('ps2', 'sn-gcc'),
    'ido',
    'memories',
  ]) {
    const src = join(mainLocal, relCache);
    const dst = join(wtLocal, relCache);
    try {
      mkdirSync(src, { recursive: true });
      mkdirSync(dirname(dst), { recursive: true });
    } catch {}
    linkOrCopy(src, dst);
  }
  // Seed mutable per-game caches once so linked worktrees start warm without colliding on writes.
  const seedDirOnce = (src, dst, filter) => {
    if (!existsSync(src) || existsSync(dst)) return;
    try {
      mkdirSync(dirname(dst), { recursive: true });
      cpSync(src, dst, { recursive: true, force: false, errorOnExist: false, ...(filter ? { filter } : {}) });
    } catch {}
  };
  seedDirOnce(join(mainLocal, 'c', 'stack'), join(wtLocal, 'c', 'stack'));
  const mainTwin = join(mainLocal, 'twin');
  const wtTwin = join(wtLocal, 'twin');
  if (existsSync(mainTwin)) {
    mkdirSync(wtTwin, { recursive: true });
    try {
      for (const entry of readdirSync(mainTwin, { withFileTypes: true })) {
        if (['proven-cache', 'ps2-caller'].includes(entry.name)) continue;
        // but not a Game Boy Advance version's memories of play as the tools before #2666 kept them, 200 MB and more of
        // them: they're read from the shared folder now
        seedDirOnce(join(mainTwin, entry.name), join(wtTwin, entry.name), path => !(basename(path) === 'memories.bin' && basename(dirname(path)) === 'c' && existsSync(join(dirname(path), 'memories.json'))));
      }
    } catch {}
  }
  const mainGba = join(mainLocal, 'gba');
  const wtGba = join(wtLocal, 'gba');
  if (existsSync(mainGba) && !existsSync(wtGba)) {
    mkdirSync(wtGba, { recursive: true });
    for (const item of ['mgba', 'mgba-build']) {
      linkOrCopy(join(mainGba, item), join(wtGba, item));
    }
    for (const file of [
      'original', 'call', 'read', 'linked', 'clock-check',
      'original.exe', 'call.exe', 'read.exe', 'linked.exe', 'clock-check.exe',
      'decoder.o', 'built.json', 'built-call.json', 'built-clock.json',
    ]) {
      copyIfMissing(join(mainGba, file), join(wtGba, file));
    }
  }
}

function upstreamRemoteOf(folder) {
  const list = (git(folder, 'remote') ?? '').split(/\r?\n/).map(s => s.trim()).filter(Boolean);
  if (list.includes('upstream')) return 'upstream';
  if (list.includes('origin')) return 'origin';
  return null;
}

function isRegisteredWorktree(mainRepo, candidate) {
  if (!isLinkedWorktree(candidate)) return false;
  const target = real(candidate);
  const raw = git(mainRepo, 'worktree', 'list', '--porcelain') ?? '';
  for (const block of raw.split(/\n\s*\n/)) {
    if (/^prunable\b/m.test(block)) continue;
    const line = /^worktree (.*)$/m.exec(block)?.[1];
    if (line && real(line) === target) return true;
  }
  return false;
}

/**
 * Ensures this session has an isolated workspace when started from the main checkout (unless resuming an unowned
 * `feat/<issue>-...` branch) or from a worktree already used by another session.
 *
 * Returns `{ isolated: false, folder }` when staying in `repo`, or
 * `{ isolated: true, folder, reused, commandChanged, baseRef }` when an isolated linked worktree is ready.
 */
export function prepareWorktree({ repo = REPO, env = process.env, here = false, noFetch = false, session = sessionId(env), busyHere = null, dir = null } = {}) {
  const repoPath = real(repo);
  if (here) return { isolated: false, folder: repoPath };

  const mainRepo = mainRepoOf(repoPath);
  const notesDir = dir ?? join(gitCommonDirOf(repoPath), 'dreamports-taking');
  const linked = isLinkedWorktree(repoPath);
  const branch = currentBranch(repoPath);
  const activeHere = busyHere ?? sessions({ dir: notesDir, folder: repoPath, session }).here();

  if (linked && activeHere === null) {
    if (mainRepo !== repoPath) hydrateWorktree(mainRepo, repoPath);
    return { isolated: false, folder: repoPath };
  }
  if (!linked && activeHere === null && branch && /^feat\/\d+-/.test(branch)) {
    return { isolated: false, folder: repoPath };
  }

  const wtRoot = join(mainRepo, '.dreamports', 'worktrees');
  mkdirSync(wtRoot, { recursive: true });
  git(mainRepo, 'worktree', 'prune');
  const remote = upstreamRemoteOf(mainRepo);
  if (remote && !noFetch) {
    git(mainRepo, 'fetch', remote, 'main');
  }
  const baseRef = remote && git(mainRepo, 'rev-parse', '--verify', '--quiet', `${remote}/main`)
    ? `${remote}/main`
    : 'HEAD';
  const callerHead = git(repoPath, 'rev-parse', 'HEAD');

  let wtPath = null;
  let reused = false;

  if (session) {
    const slot = `s-${createHash('sha1').update(session).digest('hex').slice(0, 12)}`;
    const candidate = join(wtRoot, slot);
    if (existsSync(candidate) && isRegisteredWorktree(mainRepo, candidate)) {
      const candidateBusy = sessions({ dir: notesDir, folder: candidate, session }).here();
      if (candidateBusy === null) {
        wtPath = real(candidate);
        reused = true;
        const candidateBranch = currentBranch(wtPath);
        const dirty = git(wtPath, 'status', '--porcelain');
        if (candidateBranch === 'HEAD' && dirty === '') {
          git(wtPath, 'checkout', '--detach', baseRef);
        }
        hydrateWorktree(mainRepo, wtPath);
      }
    } else if (!existsSync(candidate)) {
      git(mainRepo, 'worktree', 'add', '--detach', candidate, baseRef);
      if (isRegisteredWorktree(mainRepo, candidate)) {
        wtPath = real(candidate);
        hydrateWorktree(mainRepo, wtPath);
      }
    }
  }

  if (!wtPath) {
    for (let attempt = 0; attempt < 5; attempt++) {
      const slot = `s-${Date.now().toString(36)}-${randomBytes(4).toString('hex')}`;
      const candidate = join(wtRoot, slot);
      if (existsSync(candidate)) continue;
      git(mainRepo, 'worktree', 'add', '--detach', candidate, baseRef);
      if (isRegisteredWorktree(mainRepo, candidate)) {
        wtPath = real(candidate);
        hydrateWorktree(mainRepo, wtPath);
        break;
      }
    }
  }

  if (!wtPath) {
    throw new Error(`Could not create an isolated git worktree under ${wtRoot}.`);
  }

  const wtHead = git(wtPath, 'rev-parse', 'HEAD');
  const commandChanged = Boolean(
    callerHead && wtHead && callerHead !== wtHead
    && git(wtPath, 'diff', '--name-only', `${callerHead}..${wtHead}`, '--', 'tools/commands/'),
  );

  return { isolated: true, folder: wtPath, reused, commandChanged, baseRef };
}

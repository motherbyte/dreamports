// Universal multi-session and cross-user concurrency tests (#2579).
// Run with: node --test tools/test/workspace.test.mjs

import test from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { existsSync, lstatSync, mkdirSync, mkdtempSync, readFileSync, realpathSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { LOCAL } from '../lib/paths.mjs';
import { chainOf, sessionId, sessions } from '../lib/taking.mjs';
import { currentBranch, isLinkedWorktree, mainRepoOf, prepareWorktree } from '../lib/workspace.mjs';
import { install } from '../lib/shared.mjs';
import { keptPlaysOf } from '../lib/run-reference.mjs';
import { portablePiecesOf } from '../lib/claims.mjs';
import { claimOnForge } from '../claim.mjs';

const git = (cwd, ...args) => execFileSync('git', args, { cwd, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] }).trim();

function makeTempRepo() {
  mkdirSync(join(LOCAL, 'tmp'), { recursive: true });
  const root = mkdtempSync(join(LOCAL, 'tmp', 'workspace-'));
  const repo = join(root, 'repo');
  mkdirSync(repo, { recursive: true });
  git(repo, 'init', '-b', 'main');
  git(repo, 'config', 'user.name', 'Test User');
  git(repo, 'config', 'user.email', 'test@users.noreply.github.com');
  mkdirSync(join(repo, 'tools', 'commands'), { recursive: true });
  writeFileSync(join(repo, 'README.md'), 'dreamports\n');
  writeFileSync(join(repo, 'tools', 'commands', 'dreamport.md'), 'step 1\n');
  git(repo, 'add', '.');
  git(repo, 'commit', '--no-verify', '-m', 'init');
  mkdirSync(join(repo, 'node_modules', 'pkg'), { recursive: true });
  writeFileSync(join(repo, 'node_modules', 'pkg', 'index.js'), 'export const ok = true;\n');
  mkdirSync(join(repo, '.dreamports', 'gba'), { recursive: true });
  mkdirSync(join(repo, '.dreamports', 'binaryen'), { recursive: true });
  writeFileSync(join(repo, '.dreamports', 'copies.json'), '{"abc":{"path":"/roms/test.gba"}}\n');
  writeFileSync(join(repo, '.dreamports', 'gba', 'original'), 'orig');
  writeFileSync(join(repo, '.dreamports', 'binaryen', 'wasm-opt'), 'opt');
  return { root, repo: realpathSync(repo) };
}

test('sessionId recognizes per-conversation variables across agents and ignores OS-wide variables', () => {
  assert.equal(sessionId({
    XDG_SESSION_ID: 'os-1',
    GNOME_DESKTOP_SESSION_ID: 'this-is-deprecated',
    DBUS_SESSION_BUS_ADDRESS: 'unix:path=/run/user/1000/bus',
    DESKTOP_SESSION: 'ubuntu',
  }), null);

  for (const name of [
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
  ]) {
    assert.equal(sessionId({ [name]: '  abc-123  ', XDG_SESSION_ID: 'os-1' }), `${name}:abc-123`);
  }

  assert.equal(sessionId({ ANTIGRAVITY_CONVERSATION_ID: '   ' }), null);
});

test('chats sharing a language-server process in the same folder are told apart by sessionId', () => {
  mkdirSync(join(LOCAL, 'tmp'), { recursive: true });
  const root = mkdtempSync(join(LOCAL, 'tmp', 'taking-session-'));
  const dir = join(root, 'notes');
  const folder = join(root, 'workspace');
  try {
    const sharedAll = new Map([
      [1, { parent: 0, started: 1000 }],
      [10, { parent: 1, started: 2000 }],
      [20, { parent: 10, started: 3000 }], // shared host / language server
      [21, { parent: 20, started: 4000 }],
    ]);
    const mine = chainOf(sharedAll, 21);
    const chatA = sessions({ dir, folder, all: sharedAll, mine, session: 'ANTIGRAVITY_CONVERSATION_ID:chat-a' });
    assert.equal(chatA.here(), null);
    assert.equal(chatA.take('motherbyte/dreamports', 1891), true);

    const chatB = sessions({ dir, folder, all: sharedAll, mine, session: 'ANTIGRAVITY_CONVERSATION_ID:chat-b' });
    assert.equal(chatB.here(), 1891);
    assert.equal(chatB.take('motherbyte/dreamports', 1892), false);

    const unknownAgent = sessions({ dir, folder, all: sharedAll, mine, session: null });
    assert.equal(unknownAgent.here(), 1891);

    const chatAAgain = sessions({ dir, folder, all: sharedAll, mine, session: 'ANTIGRAVITY_CONVERSATION_ID:chat-a' });
    assert.equal(chatAAgain.here(), null);
    assert.equal(chatAAgain.take('motherbyte/dreamports', 1891), true);

    // Even when OS processes cannot be listed, a session id keeps the folder note active.
    const dir2 = join(root, 'notes-noproc');
    const noProc = sessions({ dir: dir2, folder: join(root, 'other'), all: new Map(), mine: [], session: 'CODEX_THREAD_ID:t1' });
    assert.equal(noProc.take('motherbyte/dreamports', 500), true);
    const secondNoProc = sessions({ dir: dir2, folder: join(root, 'other'), all: new Map(), mine: [], session: 'CODEX_THREAD_ID:t2' });
    assert.equal(secondNoProc.here(), 500);
    assert.deepEqual([...secondNoProc.busy('motherbyte/dreamports')], [500]);
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

test('prepareWorktree isolates main checkout, reuses per-session worktrees, handles multiple sessions without IDs, and avoids nesting', () => {
  const { root, repo } = makeTempRepo();
  try {
    const notesDir = join(repo, '.git', 'dreamports-taking');
    const sharedAll = new Map([
      [1, { parent: 0, started: 1000 }],
      [20, { parent: 1, started: 2000 }],
      [21, { parent: 20, started: 3000 }],
    ]);
    const mine = chainOf(sharedAll, 21);

    // Main checkout on `main` isolates automatically and hydrates shared deps/tools.
    const res1 = prepareWorktree({ repo, noFetch: true, session: 'ANTIGRAVITY_CONVERSATION_ID:chat-1', dir: notesDir });
    assert.equal(res1.isolated, true);
    assert.equal(res1.reused, false);
    assert.equal(isLinkedWorktree(res1.folder), true);
    assert.equal(mainRepoOf(res1.folder), repo);
    assert.equal(currentBranch(repo), 'main');
    assert.ok(existsSync(join(res1.folder, 'node_modules', 'pkg', 'index.js')));
    assert.equal(readFileSync(join(res1.folder, '.dreamports', 'copies.json'), 'utf8'), '{"abc":{"path":"/roms/test.gba"}}\n');
    assert.ok(existsSync(join(res1.folder, '.dreamports', 'gba', 'original')));
    assert.ok(existsSync(join(res1.folder, '.dreamports', 'binaryen', 'wasm-opt')));

    // Re-running with the same session reuses the same clean detached worktree.
    const res1Reuse = prepareWorktree({ repo, noFetch: true, session: 'ANTIGRAVITY_CONVERSATION_ID:chat-1', dir: notesDir });
    assert.equal(res1Reuse.isolated, true);
    assert.equal(res1Reuse.reused, true);
    assert.equal(res1Reuse.folder, res1.folder);

    // Second session (and one with no session env var at all) each get their own sibling worktree and distinct tasks.
    const s1 = sessions({ dir: notesDir, folder: res1.folder, all: sharedAll, mine, session: 'ANTIGRAVITY_CONVERSATION_ID:chat-1' });
    assert.equal(s1.take('motherbyte/dreamports', 1891), true);

    const res2 = prepareWorktree({ repo, noFetch: true, session: null, dir: notesDir });
    assert.equal(res2.isolated, true);
    assert.notEqual(res2.folder, res1.folder);
    assert.equal(dirname(res2.folder), join(repo, '.dreamports', 'worktrees'));
    const s2 = sessions({ dir: notesDir, folder: res2.folder, all: sharedAll, mine, session: null });
    assert.deepEqual([...s2.busy('motherbyte/dreamports')], [1891]);
    assert.equal(s2.take('motherbyte/dreamports', 1891), false);
    assert.equal(s2.take('motherbyte/dreamports', 1892), true);

    // Running from inside a busy linked worktree opens a sibling worktree under mainRepo/.dreamports/worktrees/, never nested.
    const resSibling = prepareWorktree({ repo: res1.folder, noFetch: true, session: 'CLAUDE_SESSION_ID:claude-2', dir: notesDir });
    assert.equal(resSibling.isolated, true);
    assert.equal(dirname(resSibling.folder), join(repo, '.dreamports', 'worktrees'));
    assert.notEqual(resSibling.folder, res1.folder);

    // An uncontested linked worktree or explicit `--here` stays in place.
    assert.deepEqual(prepareWorktree({ repo, here: true, noFetch: true, session: null, dir: notesDir }), { isolated: false, folder: repo });
    assert.deepEqual(prepareWorktree({ repo: resSibling.folder, noFetch: true, session: 'CLAUDE_SESSION_ID:claude-2', dir: notesDir }), { isolated: false, folder: resSibling.folder });

    // Resuming an unowned feat/<issue>-... branch in the main checkout stays in place.
    git(repo, 'switch', '-c', 'feat/99-demo');
    assert.deepEqual(prepareWorktree({ repo, noFetch: true, session: 'CODEX_THREAD_ID:c1', dir: notesDir }), { isolated: false, folder: repo });
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

test('prepareWorktree prunes stale worktree registrations after manual deletion (#2584)', () => {
  const { root, repo } = makeTempRepo();
  try {
    const notesDir = join(repo, '.git', 'dreamports-taking');
    const first = prepareWorktree({ repo, noFetch: true, session: 'DREAMPORTS_SESSION:stale-test', dir: notesDir });
    assert.equal(first.isolated, true);
    assert.equal(first.reused, false);
    assert.ok(existsSync(join(first.folder, 'README.md')));

    // Simulate a contributor deleting .dreamports/worktrees/ without running `git worktree prune`.
    rmSync(first.folder, { recursive: true, force: true });
    assert.match(git(repo, 'worktree', 'list', '--porcelain'), /^prunable\b/m);

    const recreated = prepareWorktree({ repo, noFetch: true, session: 'DREAMPORTS_SESSION:stale-test', dir: notesDir });
    assert.equal(recreated.isolated, true);
    assert.equal(recreated.reused, false);
    assert.equal(recreated.folder, first.folder);
    assert.equal(isLinkedWorktree(recreated.folder), true);
    assert.ok(existsSync(join(recreated.folder, 'README.md')));
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

test('cross-user /unclaim frees a natively-assigned open issue and claim race directs re-running find --take', () => {
  const t0 = Date.now() - 60_000;
  const issues = [
    {
      id: '10',
      number: 10,
      state: 'open',
      title: 'Task: Angel Island act 2 in C',
      body: '### Game folder\n\nsonic-advance\n\n### Done when\n\nMatches.',
      user: { login: 'lead' },
      assignees: [{ login: 'alice' }],
      labels: [{ name: 'sonic-advance' }],
      comments: 2,
      created_at: new Date(t0).toISOString(),
    },
    {
      id: '11',
      number: 11,
      state: 'open',
      title: 'Task: Egg Rocket Zone in C',
      body: '### Game folder\n\nsonic-advance\n\n### Done when\n\nMatches.',
      user: { login: 'lead' },
      assignees: [{ login: 'bob' }],
      labels: [{ name: 'sonic-advance' }],
      comments: 0,
      created_at: new Date(t0).toISOString(),
    },
  ];
  const commentsMap = new Map([
    ['10', [
      { user: { login: 'alice' }, body: '/claim', created_at: new Date(t0 + 1000).toISOString() },
      { user: { login: 'alice' }, body: '/unclaim', created_at: new Date(t0 + 2000).toISOString() },
    ]],
    ['11', []],
  ]);

  const parsed = portablePiecesOf(issues, 'sonic-advance', issue => commentsMap.get(issue.id) ?? []);
  assert.deepEqual(parsed[0].assignees, [], '/unclaim frees the task even when a native assignee remained');
  assert.deepEqual(parsed[1].assignees, [{ login: 'bob' }], 'native assignee with 0 comments stays intact');

  const forgeFor = who => ({
    id: 'github',
    repo: 'stand-in/dreamports',
    signedInAs: () => who,
    getIssue: id => issues.find(i => i.id === String(id)) ?? null,
    listIssues: () => issues,
    listComments: id => commentsMap.get(String(id)) ?? [],
    addComment: (id, body) => {
      const list = commentsMap.get(String(id)) ?? [];
      list.push({ id: String(list.length + 1), body, user: { login: who }, created_at: new Date(t0 + 3000 + list.length).toISOString() });
      commentsMap.set(String(id), list);
    },
  });

  const aliceClaim = claimOnForge(forgeFor('alice'), '10');
  assert.equal(aliceClaim.state, 'theirs');
  const bobRace = claimOnForge(forgeFor('bob'), '10');
  assert.equal(bobRace.state, 'taken');
  assert.match(bobRace.message, /find <game> --take/);
});

test("every folder of a repository keeps the original's plays in the main one, however it was made", () => {
  const { root, repo } = makeTempRepo();
  try {
    const kept = join(realpathSync(repo), '.dreamports', 'reference');
    assert.equal(keptPlaysOf(repo), kept, 'the main folder keeps its own');
    const byHand = join(root, 'by-hand');
    git(repo, 'worktree', 'add', '-b', 'enh/9-by-hand', byHand);
    assert.equal(keptPlaysOf(byHand), kept, 'a worktree nothing prepared shares them');
    mkdirSync(join(byHand, '.dreamports', 'reference'), { recursive: true });
    assert.equal(keptPlaysOf(byHand), kept, 'and so does one that has a folder of its own from before');
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

test('prepareWorktree links content-addressed caches and seeds mutable per-game caches without symlinking', () => {
  const { root, repo } = makeTempRepo();
  try {
    const mainLocal = join(repo, '.dreamports');
    mkdirSync(join(mainLocal, 'c', 'objects'), { recursive: true });
    mkdirSync(join(mainLocal, 'reference'), { recursive: true });
    mkdirSync(join(mainLocal, 'c', 'stack', 'demo'), { recursive: true });
    mkdirSync(join(mainLocal, 'twin', 'demo'), { recursive: true });
    writeFileSync(join(mainLocal, 'c', 'objects', 'sample.o'), 'obj');
    writeFileSync(join(mainLocal, 'reference', 'ref.bin'), 'ref');
    writeFileSync(join(mainLocal, 'c', 'stack', 'demo', 'file.c'), 'stacked-main');
    writeFileSync(join(mainLocal, 'twin', 'demo', 'memories.json'), '{"key":"k1"}');
    // a Game Boy Advance version's memories of play as they were kept before #2666, and a PlayStation version's
    for (const kept of [join('demo', 'c'), join('demo', 'c', 'ps1')]) {
      mkdirSync(join(mainLocal, 'twin', kept), { recursive: true });
      for (const name of ['memories.json', 'memories.bin']) writeFileSync(join(mainLocal, 'twin', kept, name), '{}');
    }

    const notesDir = join(repo, '.git', 'dreamports-taking');
    const res = prepareWorktree({ repo, noFetch: true, session: 'DREAMPORTS_SESSION:cache-hydrate', dir: notesDir });
    assert.equal(res.isolated, true);
    const wtLocal = join(res.folder, '.dreamports');

    // Content-addressed caches must be linked/shared with main repo.
    for (const rel of [join('c', 'modules'), join('c', 'objects'), join('match', 'cache'), 'reference', join('proofs', 'recording-cache'), join('twin', 'proven-cache'), join('twin', 'ps2-caller'), join('ps1', 'gcc'), join('ps2', 'ee-gcc'), join('ps2', 'sn-gcc'), 'ido', 'memories']) {
      const dst = join(wtLocal, rel);
      assert.ok(existsSync(dst), `${rel} should exist in worktree`);
      assert.equal(realpathSync(dst), realpathSync(join(mainLocal, rel)), `${rel} should point to main repo cache`);
    }
    assert.equal(readFileSync(join(wtLocal, 'c', 'objects', 'sample.o'), 'utf8'), 'obj');
    assert.equal(readFileSync(join(wtLocal, 'reference', 'ref.bin'), 'utf8'), 'ref');

    // Mutable per-game caches must be seeded as independent copies (never symlinked to main).
    const wtStack = join(wtLocal, 'c', 'stack');
    const wtTwinDemo = join(wtLocal, 'twin', 'demo');
    assert.equal(lstatSync(wtStack).isSymbolicLink(), false);
    assert.equal(lstatSync(wtTwinDemo).isSymbolicLink(), false);
    assert.equal(readFileSync(join(wtStack, 'demo', 'file.c'), 'utf8'), 'stacked-main');
    assert.equal(readFileSync(join(wtTwinDemo, 'memories.json'), 'utf8'), '{"key":"k1"}');
    // the first are read from the shared folder now, so hundreds of megabytes of them aren't copied
    assert.equal(existsSync(join(wtTwinDemo, 'c', 'memories.bin')), false);
    assert.equal(existsSync(join(wtTwinDemo, 'c', 'ps1', 'memories.bin')), true);
    writeFileSync(join(wtStack, 'demo', 'file.c'), 'stacked-wt');
    assert.equal(readFileSync(join(mainLocal, 'c', 'stack', 'demo', 'file.c'), 'utf8'), 'stacked-main');
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

test('a tool installed in one worktree is there for the main checkout and every other worktree (#2770)', () => {
  const { root, repo } = makeTempRepo();
  try {
    rmSync(join(repo, '.dreamports', 'binaryen'), { recursive: true });
    const notesDir = join(repo, '.git', 'dreamports-taking');
    const local = session => join(prepareWorktree({ repo, noFetch: true, session: `DREAMPORTS_SESSION:${session}`, dir: notesDir }).folder, '.dreamports');
    const one = local('tools-1'), two = local('tools-2');
    assert.notEqual(one, two);
    for (const tool of ['agbcc', 'binaryen', 'wasm2c', join('twin', 'ps2-caller'), join('ps1', 'gcc'), join('ps2', 'ee-gcc'), join('ps2', 'sn-gcc'), 'ido']) {
      const version = join(one, tool, '1.0'), file = folder => join(folder, tool, '1.0', 'program');
      install(version, () => existsSync(file(one)), making => writeFileSync(join(making, 'program'), tool));
      for (const folder of [two, join(repo, '.dreamports'), local(`tools-after-${tool.replace(/\W/g, '-')}`)]) assert.equal(readFileSync(file(folder), 'utf8'), tool);
      assert.equal(lstatSync(join(one, tool)).isSymbolicLink(), true, 'and the link stays one');
    }
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

test('prepareWorktree hydrates externally created linked worktrees without moving them (#2631)', () => {
  const { root, repo } = makeTempRepo();
  try {
    const mainLocal = join(repo, '.dreamports');
    mkdirSync(join(mainLocal, 'c', 'objects'), { recursive: true });
    mkdirSync(join(mainLocal, 'reference'), { recursive: true });
    writeFileSync(join(mainLocal, 'c', 'objects', 'ext.o'), 'ext-obj');
    writeFileSync(join(mainLocal, 'reference', 'ext.bin'), 'ext-ref');

    const extWt = join(root, 'external-wt');
    git(repo, 'worktree', 'add', '-b', 'feat/1-ext', extWt, 'main');
    const notesDir = join(repo, '.git', 'dreamports-taking');

    const res = prepareWorktree({ repo: extWt, noFetch: true, session: 'CLAUDE_SESSION_ID:ext-1', dir: notesDir });
    assert.deepEqual(res, { isolated: false, folder: realpathSync(extWt) });
    assert.equal(readFileSync(join(extWt, '.dreamports', 'c', 'objects', 'ext.o'), 'utf8'), 'ext-obj');
    assert.equal(readFileSync(join(extWt, '.dreamports', 'reference', 'ext.bin'), 'utf8'), 'ext-ref');
    assert.equal(realpathSync(join(extWt, '.dreamports', 'c', 'objects')), realpathSync(join(mainLocal, 'c', 'objects')));
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

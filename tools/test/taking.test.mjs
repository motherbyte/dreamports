// Which session on this computer makes which task (lib/taking.mjs), with made-up processes and folders.
// Run with: node --test tools/test/taking.test.mjs

import test from 'node:test';
import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, statSync, utimesSync } from 'node:fs';
import { join } from 'node:path';
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import { LOCAL } from '../lib/paths.mjs';
import { LISTED, QUIET, above, chainOf, processes, sessions, stillHere, whose } from '../lib/taking.mjs';
import { oneAtATime } from '../lib/shared.mjs';
import { whatToTake } from '../lib/take.mjs';

const REPOSITORY = 'someone/dreamports';
// an app with two sessions, each with a shell that runs one tool, as a coding agent's app has them
const computer = () => new Map([
  [1, { parent: 0, started: 1000 }], [10, { parent: 1, started: 2000 }],
  [20, { parent: 10, started: 3000 }], [21, { parent: 20, started: 4000 }], [22, { parent: 21, started: 5000 }],
  [30, { parent: 10, started: 3500 }], [31, { parent: 30, started: 4500 }], [32, { parent: 31, started: 5500 }],
]);
// the same computer once a tool and its shell have ended, and a session has started another
const later = (all, ended, started) => {
  const next = new Map(all);
  for (const pid of ended) next.delete(pid);
  for (const [pid, parent] of started) next.set(pid, { parent, started: 9000 + pid });
  return next;
};
const folders = () => {
  mkdirSync(join(LOCAL, 'tmp'), { recursive: true });
  const root = mkdtempSync(join(LOCAL, 'tmp', 'taking-'));
  return { root, dir: join(root, 'notes'), one: join(root, 'one'), two: join(root, 'two') };
};
const seen = (all, pid, dir, folder, more = {}) => sessions({ dir, folder, all, mine: chainOf(all, pid), session: null, ...more });

test('the processes above one, nearest first, and never a younger one with its parent\'s number', () => {
  const all = computer();
  assert.deepEqual(chainOf(all, 22).map(above => above.pid), [21, 20, 10, 1]);
  all.set(21, { parent: 20, started: 99999 });
  assert.deepEqual(chainOf(all, 22), []);
});

test('a chain cut short still reaches the session the agent named', () => {
  const all = computer();
  assert.deepEqual(above(all, 22, 20).map(process => process.pid), [21, 20, 10, 1]);
  // the tool's parent has ended, as under Git Bash's timeout
  all.delete(21);
  assert.deepEqual(above(all, 22, NaN), []);
  assert.deepEqual(above(all, 22, 20).map(process => process.pid), [20, 10, 1]);
  assert.deepEqual(above(all, 22, 777), []);
});

test('this computer\'s processes can be listed, with this one\'s parent', () => {
  const all = processes();
  assert.ok(all.has(process.pid) && chainOf(all, process.pid).some(above => above.pid === process.ppid));
});

test('a second session in another folder is handed the next task, and the first gets its own back', () => {
  const { root, dir, one, two } = folders();
  try {
    const all = computer();
    const first = seen(all, 22, dir, one);
    assert.equal(first.here(), null);
    assert.deepEqual([...first.busy(REPOSITORY)], []);
    assert.equal(first.take(REPOSITORY, 7), true);

    const second = seen(all, 32, dir, two);
    assert.equal(second.here(), null);
    assert.deepEqual([...second.busy(REPOSITORY)], [7]);
    assert.equal(second.take(REPOSITORY, 7), false, 'handed the same one at once, it is told');
    assert.equal(second.take(REPOSITORY, 8), true);
    assert.deepEqual([...second.busy('another/copy')], []);

    // the first session's tool and shell have ended, and it asks again from a new one
    const now = later(all, [22, 21, 32, 31], [[41, 20], [42, 41]]);
    const again = seen(now, 42, dir, one);
    assert.equal(again.here(), null);
    assert.deepEqual([...again.busy(REPOSITORY)], [8]);
    assert.equal(again.take(REPOSITORY, 7), true);
    assert.equal(readdirSync(dir).filter(name => name.startsWith('folder-')).length, 2);
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

test('a second session in the same folder is told the folder is in use, and takes nothing', () => {
  const { root, dir, one } = folders();
  try {
    const all = computer();
    assert.equal(seen(all, 22, dir, one).take(REPOSITORY, 7), true);
    const second = seen(all, 32, dir, one);
    assert.equal(second.here(), 7);
    assert.equal(second.take(REPOSITORY, 8), false);
    assert.equal(second.here(), 7);
    assert.equal(seen(all, 22, dir, one).here(), null);
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

test('a note stops counting when its task is in review, or an hour after the last of its session ran', () => {
  const { root, dir, one, two } = folders();
  try {
    const all = computer();
    assert.equal(seen(all, 22, dir, one).take(REPOSITORY, 7), true);
    // ended: what's left of its chain is the app, which is above every session. It may as well have carried on
    // under new processes, which looks the same (#2440), so for the hour only its own folder gets the task
    const ended = later(all, [22, 21, 20], []);
    assert.deepEqual([...seen(ended, 32, dir, two).busy(REPOSITORY)], [7]);
    assert.equal(seen(ended, 32, dir, two).take(REPOSITORY, 7), false);
    assert.equal(seen(ended, 32, dir, one).here(), null);
    assert.deepEqual([...seen(ended, 32, dir, two, { now: Date.now() + QUIET + 1000 }).busy(REPOSITORY)], []);

    // in review or closed
    assert.deepEqual([...seen(all, 32, dir, two).busy(REPOSITORY)], [7]);
    assert.deepEqual([...seen(all, 32, dir, two, { over: (repository, number) => repository === REPOSITORY && number === 7 }).busy(REPOSITORY)], []);

    // quiet for an hour, as during a long build: it counts while a process of its own runs, where the two sessions'
    // processes meet, so that what runs is known not to be something above them both
    const quiet = { now: Date.now() + QUIET + 1000 };
    assert.deepEqual([...seen(all, 32, dir, two, quiet).busy(REPOSITORY)], [7]);
    assert.equal(seen(all, 32, dir, one, quiet).here(), 7);
    assert.deepEqual([...sessions({ dir, folder: two, all, mine: [{ pid: 31, started: 4500 }], ...quiet }).busy(REPOSITORY)], []);
    const old = new Date(Date.now() - QUIET - 1000);
    for (const name of readdirSync(dir)) utimesSync(join(dir, name), old, old);
    assert.deepEqual([...seen(all, 32, dir, two).busy(REPOSITORY)], [7]);
    assert.deepEqual([...seen(ended, 32, dir, two).busy(REPOSITORY)], []);
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

test('a session whose processes all restarted keeps its task, and counts as running again once a tool runs in its folder (#2440)', () => {
  const { root, dir, one, two } = folders();
  try {
    assert.equal(seen(computer(), 22, dir, one).take(REPOSITORY, 7), true);
    // the computer restarted and both sessions carried on: every process is new, some with an old one's number
    const restarted = new Map([
      [1, { parent: 0, started: 50000 }], [10, { parent: 1, started: 51000 }],
      [60, { parent: 10, started: 52000 }], [61, { parent: 60, started: 53000 }], [62, { parent: 61, started: 54000 }],
      [70, { parent: 10, started: 52500 }], [71, { parent: 70, started: 53500 }], [72, { parent: 71, started: 54500 }],
    ]);
    // a session in another folder asks, as find --take does: the task is its person's by its claim, and isn't handed out
    const task = (number, name, by = []) => ({ number, title: `Task: ${name} in C`, state: 'open', assignees: by.map(login => ({ login })) });
    const theirs = task(7, 'The logos', ['sam']), free = task(8, 'Title screen');
    const second = seen(restarted, 72, dir, two);
    const found = whatToTake({ pieces: [theirs, free], free: [free], waiting: [], reviewing: new Map(), login: 'sam', language: 'c', has: () => true, missing: () => 0, busy: second.busy(REPOSITORY) });
    assert.deepEqual([found.do, found.piece], ['take', free]);
    assert.equal(second.take(REPOSITORY, 7), false);
    assert.equal(second.take(REPOSITORY, 8), true);

    // the first session, in its own folder, gets its task back, and any tool it runs there says which processes it has now
    assert.equal(seen(restarted, 62, dir, one).here(), null);
    assert.equal(seen(restarted, 72, dir, one).here(), null, 'until then nobody can tell whose the folder is');
    stillHere({ dir, folder: one, all: restarted, mine: chainOf(restarted, 62), session: null });
    assert.equal(seen(restarted, 72, dir, one).here(), 7);
    assert.equal(seen(restarted, 62, dir, one).here(), null);
    // a tool of another session run in its folder doesn't make the note that session's
    stillHere({ dir, folder: one, all: restarted, mine: chainOf(restarted, 72), session: null });
    assert.equal(seen(restarted, 72, dir, one).here(), 7);
    // with every tool run its time is marked, and its processes are listed again only once they were written before
    // the computer last started, or ten minutes ago, as listing them is slow on Windows
    const listedAt = () => JSON.parse(readFileSync(join(dir, readdirSync(dir).find(name => name.startsWith('folder-') && readFileSync(join(dir, name), 'utf8').includes('"number":7'))), 'utf8')).listed;
    const written = listedAt();
    stillHere({ dir, folder: one, now: written + 1000, booted: 0, session: null });
    assert.equal(listedAt(), written);
    stillHere({ dir, folder: one, now: written + LISTED + 1000, booted: 0, session: null });
    assert.notEqual(listedAt(), written, 'listed again, by this test\'s own processes');
    stillHere({ dir, folder: one, all: restarted, mine: chainOf(restarted, 62), session: null });
    const again = listedAt();
    stillHere({ dir, folder: one, now: again + 1000, booted: again + 500, session: null });
    assert.notEqual(listedAt(), again);
    stillHere({ dir, folder: one, all: restarted, mine: chainOf(restarted, 62), session: null });
    // and it's busy for the other folder for as long as it runs, however quiet
    assert.deepEqual([...seen(restarted, 72, dir, two, { now: Date.now() + QUIET + 1000 }).busy(REPOSITORY)], [7]);
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

// a stand-in for a session: a process that stays until told to end, and runs each line it's given as a tool of its
// own, which asks for a task and prints what it was told
const SESSION = `
import { spawnSync } from 'node:child_process';
import { createInterface } from 'node:readline';
for await (const line of createInterface({ input: process.stdin })) {
  if (line === 'end') break;
  console.log(spawnSync(process.execPath, ['--input-type=module', '-e', TOOL, line], { encoding: 'utf8' }).stdout.trim());
}
process.exit();
`;
const TOOL = `
import { sessions } from ${JSON.stringify(new URL('../lib/taking.mjs', import.meta.url).href)};
const [dir, folder, number] = JSON.parse(process.argv[1]);
const seen = sessions({ dir, folder });
console.log(JSON.stringify({ here: seen.here(), busy: [...seen.busy('${REPOSITORY}')].sort(), took: seen.take('${REPOSITORY}', number) }));
`;
const session = () => {
  const child = spawn(process.execPath, ['--input-type=module', '-e', SESSION.replace('TOOL', JSON.stringify(TOOL))], { stdio: ['pipe', 'pipe', 'inherit'] });
  const lines = createInterface({ input: child.stdout })[Symbol.asyncIterator]();
  return {
    ask: async (...given) => {
      child.stdin.write(`${JSON.stringify(given)}\n`);
      return JSON.parse((await lines.next()).value);
    },
    end: () => new Promise(resolve => {
      if (child.exitCode !== null) return resolve();
      child.once('exit', resolve);
      child.stdin.end('end\n');
    }),
  };
};

test('two real sessions on this computer, each a process of its own', async () => {
  const { root, dir, one, two } = folders();
  const first = session(), second = session(), third = session();
  try {
    assert.deepEqual(await first.ask(dir, one, 7), { here: null, busy: [], took: true });
    assert.deepEqual(await second.ask(dir, two, 7), { here: null, busy: [7], took: false });
    assert.deepEqual(await second.ask(dir, two, 8), { here: null, busy: [7], took: true });
    assert.deepEqual(await third.ask(dir, one, 9), { here: 7, busy: [7, 8], took: false });
    assert.deepEqual(await first.ask(dir, one, 7), { here: null, busy: [8], took: true });
    await first.end();
    assert.deepEqual(await third.ask(dir, one, 7), { here: null, busy: [8], took: true });
  } finally {
    await Promise.all([first.end(), second.end(), third.end()]);
    rmSync(root, { recursive: true, force: true });
  }
});

// sessions that each wait for the same moment and ask for task 7: how many of them get it
const AT_ONCE = `
import { sessions } from ${JSON.stringify(new URL('../lib/taking.mjs', import.meta.url).href)};
const [dir, folder, session, at] = JSON.parse(process.argv[1]);
const seen = sessions({ dir, folder, session });
// asleep until just before, so the wait itself keeps no processor busy
Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, Math.max(0, at - Date.now() - 20));
while (Date.now() < at);
console.log(seen.take('${REPOSITORY}', 7));
`;
const askAtOnce = async (dir, folderOf, count = 6) => {
  const at = Date.now() + 700;
  const said = await Promise.all(Array.from({ length: count }, (_, i) => new Promise(done => {
    const child = spawn(process.execPath, ['--input-type=module', '-e', AT_ONCE, JSON.stringify([dir, folderOf(i), `TEST:${i}`, at])], { stdio: ['ignore', 'pipe', 'pipe'] });
    let text = '';
    for (const out of [child.stdout, child.stderr]) out.on('data', data => { text += data; });
    child.once('close', () => done(text.trim()));
  })));
  assert.deepEqual(said.filter(text => !['true', 'false'].includes(text)), [], 'each is told yes or no, and nothing else is printed');
  return said.filter(text => text === 'true').length;
};

test('of sessions that ask for a task at the same moment, one gets it (#2762)', async () => {
  const { root, dir } = folders();
  try {
    for (let round = 0; round < 4; round++) {
      assert.equal(await askAtOnce(join(dir, `folders-${round}`), i => join(root, `${i}`)), 1, 'each in a folder of its own');
      assert.equal(await askAtOnce(join(dir, `folder-${round}`), () => join(root, 'one')), 1, 'all in one folder');
    }
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

test('a session that ends halfway through taking a task holds nobody up (#2762)', async () => {
  const { root, dir, one } = folders();
  mkdirSync(dir, { recursive: true });
  const child = spawn(process.execPath, ['--input-type=module', '-e', `
    import { oneAtATime } from ${JSON.stringify(new URL('../lib/shared.mjs', import.meta.url).href)};
    oneAtATime(process.argv[1], () => { console.log('in'); Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 60000); });
  `, dir], { stdio: ['ignore', 'pipe', 'inherit'] });
  const ended = new Promise(resolve => child.once('exit', resolve));
  try {
    await new Promise(resolve => child.stdout.once('data', resolve));
    assert.throws(() => oneAtATime(dir, () => 'both', { wait: 100 }), /Run this again/);
    child.kill('SIGKILL');
    await ended;
    assert.equal(seen(computer(), 22, dir, one).take(REPOSITORY, 7), true);
    assert.equal(oneAtATime(dir, () => 'its turn', { wait: 100 }), 'its turn');
    assert.throws(() => oneAtATime(dir, () => { throw new Error('its own'); }), /its own/);
    assert.equal(oneAtATime(dir, () => 'and the next', { wait: 100 }), 'and the next');
  } finally {
    child.kill('SIGKILL');
    await ended;
    rmSync(root, { recursive: true, force: true });
  }
});

test('where no process above a session can be told, nothing is kept and nothing counts', () => {
  const { root, dir, one, two } = folders();
  try {
    const none = sessions({ dir, folder: one, all: new Map(), mine: [], session: null });
    assert.equal(none.take(REPOSITORY, 7), true);
    assert.deepEqual([...sessions({ dir, folder: two, all: new Map(), mine: [], session: null }).busy(REPOSITORY)], []);
    assert.equal(whose({ at: Date.now(), chain: [{ pid: 20, started: 3000 }] }, { all: new Map(), mine: [], session: null }), 'gone');
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

test('a task another session makes is neither theirs nor free, whatever its claim says', () => {
  const task = (number, name, by = []) => ({ number, title: `Task: ${name} in C`, state: 'open', assignees: by.map(login => ({ login })) });
  const mine = task(7, 'The logos', ['sam']), free = task(8, 'Title screen'), next = task(9, 'The Options menu');
  const ask = (busy, more = {}) => whatToTake({ pieces: [mine, free, next], free: [free, next], waiting: [], reviewing: new Map(), login: 'sam', language: 'c', has: () => true, missing: () => 0, busy, ...more });
  assert.deepEqual([ask(new Set()).do, ask(new Set()).piece], ['carry-on', mine]);
  const found = ask(new Set([7, 8]));
  assert.deepEqual([found.do, found.piece], ['take', next]);
  assert.match(found.notes[0], /#7 .*, #8 .* are being made by another session on this computer/);
  const named = ask(new Set([7]), { named: '#7' });
  assert.deepEqual([named.do, named.piece], ['take', free]);
  assert.equal(ask(new Set([7, 8, 9])).do, 'stop');
});

test('stillHere removes expired dead-session notes instead of reviving them and leaves active other notes untouched (#2652)', () => {
  const { root, dir, one } = folders();
  try {
    const all = computer();
    assert.equal(seen(all, 22, dir, one).take(REPOSITORY, 7), true);
    const notePath = join(dir, readdirSync(dir).find(name => name.startsWith('folder-')));
    const now = Date.now();
    const expired = new Date(now - QUIET - 60_000);
    utimesSync(notePath, expired, expired);

    // Dead processes + expired mtime: a new session with a session id deletes the stale note instead of reviving it.
    const dead = later(all, [22, 21, 20], []);
    stillHere({ dir, folder: one, all: dead, mine: chainOf(all, 32), session: 'CLAUDE_CODE_SESSION_ID:new-1', now });
    assert.equal(readdirSync(dir).some(name => name.startsWith('folder-')), false);

    // Active other session: stillHere must neither steal the note nor bump its mtime.
    assert.equal(seen(all, 22, dir, one, { session: 'CLAUDE_CODE_SESSION_ID:owner-1' }).take(REPOSITORY, 8), true);
    const ownerPath = join(dir, readdirSync(dir).find(name => name.startsWith('folder-')));
    const older = new Date(now - 5_000);
    utimesSync(ownerPath, older, older);
    const before = readFileSync(ownerPath, 'utf8');
    const beforeMtime = statSync(ownerPath).mtimeMs;
    stillHere({ dir, folder: one, all, mine: chainOf(all, 32), session: 'CLAUDE_CODE_SESSION_ID:other-1', now });
    assert.equal(readFileSync(ownerPath, 'utf8'), before);
    assert.equal(statSync(ownerPath).mtimeMs, beforeMtime);
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

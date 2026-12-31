// Which copy of the project makes a task (../lib/copy.mjs, #3074): what a claim says of it, who has the task of two copies
// of one person's, and the time that's written again while tools run.
// Run with: node --test tools/test/copy.test.mjs

import test from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { copyMaking, copyText, parseClaimCommand } from '../../src/lib/claims-state.mjs';
import { claimOnForge } from '../claim.mjs';
import { SAID_AGAIN, agoText, copyName, noteClaim, sayAgain, sayAtWork } from '../lib/copy.mjs';
import { LOCAL } from '../lib/paths.mjs';
import { sessions } from '../lib/taking.mjs';

const A = 'aaaaaaaa', B = 'bbbbbbbb', C = 'cccccccc', HOUR = 3600_000, now = Date.UTC(2026, 0, 2, 12);
const said = (login, body, hours) => ({ body, user: { login }, created_at: new Date(now - hours * HOUR).toISOString() });
const claim = (copy, hours, { from, at = hours, login = 'ana' } = {}) => said(login, copyText({ copy, from, at: now - at * HOUR }), hours);
const making = comments => copyMaking(comments, 'Ana', now);
const folder = t => {
  mkdirSync(join(LOCAL, 'tmp'), { recursive: true });
  const dir = mkdtempSync(join(LOCAL, 'tmp', 'copy-'));
  t.after(() => rmSync(dir, { recursive: true, force: true }));
  return dir;
};

test('a claim that names its copy is a claim to every tool', () => {
  assert.equal(copyText({ copy: A, at: now }), '/claim\n\n<!-- copy aaaaaaaa at 2026-01-02T12:00Z -->');
  assert.equal(copyText({ copy: A, from: B, at: now }), '/claim\n\n<!-- copy aaaaaaaa from bbbbbbbb at 2026-01-02T12:00Z -->');
  assert.equal(parseClaimCommand(copyText({ copy: A, at: now })), 'claim');
});

test('the first copy to claim a task makes it, until it is given back or taken over from that copy', () => {
  assert.equal(making([]), null);
  assert.equal(making([said('ana', '/claim', 5)]), null, 'an older tool\'s claim names none');
  assert.deepEqual(making([claim(A, 5), claim(B, 4)]), { copy: A, at: now - 5 * HOUR });
  assert.equal(making([claim(B, 4), claim(A, 5)]).copy, A, 'in whatever order they come');
  assert.equal(making([claim(A, 5), claim(B, 4, { from: A })]).copy, B);
  assert.equal(making([claim(A, 5), claim(B, 4, { from: A }), claim(C, 3, { from: A })]).copy, B, 'of two that take it over at once, the first');
  assert.equal(making([claim(A, 5), claim(B, 4, { from: A }), claim(A, 3, { from: B })]).copy, A, 'and back');
  assert.equal(making([claim(A, 5), said('ana', '/release', 4)]), null);
  assert.equal(making([claim(A, 5), said('ana', '/release', 4), claim(B, 3)]).copy, B);
  assert.equal(making([claim(A, 5, { login: 'ben' }), claim(B, 4)]).copy, B, 'another person\'s say nothing of theirs');
  assert.equal(making([claim(A, 5, { at: 1 })]).at, now - HOUR, 'the time written again counts');
  assert.equal(making([claim(A, 5, { at: -9 })]).at, now, 'and never one still to come');
});

// a forge with one task, where every comment is `login`'s, and the clock is the real one
const forge = (comments, login = 'ana') => ({
  id: 'github', repo: 'stand-in/one', signedInAs: () => login, listIssues: () => [], listComments: () => comments,
  getIssue: () => ({ number: 5, title: 'Task: Title screen in C', body: '', state: 'open', labels: [], assignees: [], user: { login: 'lee' } }),
  addComment(id, body) {
    const comment = { id: String(comments.length + 1), body, user: { login }, created_at: new Date().toISOString() };
    comments.push(comment);
    return comment;
  },
});
const claims = (comments, copy, more = {}) => claimOnForge(forge(comments), 5, { copy, noted: () => {}, ...more });
const past = (copy, hours) => ({ body: copyText({ copy, at: Date.now() - hours * HOUR }), user: { login: 'ana' }, created_at: new Date(Date.now() - hours * HOUR).toISOString() });

test('claim leaves a task to the copy at work on it, and takes over one gone quiet or when told to', () => {
  const busy = [past(A, 1)], refused = claims(busy, B);
  assert.deepEqual([refused.state, busy.length], ['taken', 1], 'nothing is posted');
  assert.match(refused.message, /in another one, such as on another computer, which was at work on it 60 minutes ago\..*--here/);
  assert.equal(claims(busy, A).state, 'theirs', 'its own copy claims it again');
  assert.equal(claims(busy, B, { here: true }).state, 'theirs');
  assert.match(busy.at(-1).body, /copy bbbbbbbb from aaaaaaaa at/);
  assert.equal(claims(busy, A).state, 'taken');
  assert.equal(claims([past(A, 3)], B).state, 'theirs', 'quiet for two hours');
  const older = [{ body: '/claim', user: { login: 'ana' }, created_at: new Date(Date.now() - HOUR).toISOString() }];
  assert.equal(claims(older, B).state, 'theirs', 'a claim that names no copy is any copy\'s');
  assert.equal(claims(older, A).state, 'taken');
  // one that ran out after two weeks still names the last copy, which a new claim takes over from
  assert.equal(claims([past(A, 24 * 20)], B).state, 'theirs');
});

test('of two copies that claim at once, the later is told, and keeps no note of a claim it lost', () => {
  const comments = [], notes = [], first = past(A, 0);
  const slow = { ...forge(comments), addComment(id, body) { comments.push(first); return forge(comments).addComment(id, body); } };
  assert.equal(claimOnForge(slow, 5, { copy: B, noted: (...note) => notes.push(note) }).state, 'taken');
  assert.deepEqual([comments.length, notes.length], [2, 0]);
});

test('a copy keeps one name, eight digits', t => {
  const dir = join(folder(t), 'taking'), name = copyName(dir);
  assert.match(name, /^[0-9a-f]{8}$/);
  assert.equal(copyName(dir), name);
  assert.notEqual(copyName(folder(t)), name);
});

test('while tools run, the time of a folder\'s claim is written again once an hour, until its task is closed', async t => {
  const dir = folder(t), started = [], start = file => started.push(file), at = Date.now();
  // as in a session of its own, and not in one of the tools' own tests, which run these with a stand-in for GitHub
  const kept = { DREAMPORTS_SESSION: process.env.DREAMPORTS_SESSION, DREAMPORTS_GH: process.env.DREAMPORTS_GH };
  t.after(() => Object.entries(kept).forEach(([name, value]) => (value === undefined ? delete process.env[name] : (process.env[name] = value))));
  process.env.DREAMPORTS_SESSION = 'one';
  delete process.env.DREAMPORTS_GH;
  assert.equal(sayAtWork({ dir, start }), false, 'no task here');
  sessions({ dir }).take('stand-in/one', 5);
  assert.equal(sayAtWork({ dir, start }), false, 'nor a claim');
  noteClaim({ id: 'github', repo: 'stand-in/one' }, 5, { comment: '7', copy: A, from: B }, { dir, now: at });
  assert.equal(readdirSync(dir).some(name => name.startsWith('claim-')), false, 'none is kept where comments can\'t be changed');
  const edits = [], site = { id: 'github', repo: 'stand-in/one', state: 'open', getIssue() { return { state: this.state }; }, editComment: (...edit) => edits.push(edit) };
  noteClaim(site, 5, { comment: '7', copy: A, from: B }, { dir, now: at });
  assert.equal(sayAtWork({ dir, start, now: at + SAID_AGAIN - 1 }), false);
  assert.equal(sayAtWork({ dir, start, now: at + SAID_AGAIN }), true);
  assert.equal(sayAtWork({ dir, start, now: at + SAID_AGAIN + 1000 }), false, 'once, however many tools start');
  process.env.DREAMPORTS_SESSION = 'two';
  assert.equal(sayAtWork({ dir, start, now: at + 3 * SAID_AGAIN }), false, 'nor for another session');
  assert.equal(started.length, 1);
  await sayAgain(started[0], site);
  assert.deepEqual(edits, [['7', copyText({ copy: A, from: B, at: at + SAID_AGAIN })]]);
  assert.equal(JSON.parse(readFileSync(started[0], 'utf8')).number, 5);
  site.state = 'closed';
  await sayAgain(started[0], site);
  assert.deepEqual([edits.length, existsSync(started[0])], [1, false]);
  process.env.DREAMPORTS_GH = 'a stand-in';
  noteClaim(site, 5, { comment: '7', copy: A }, { dir, now: at });
  assert.equal(existsSync(started[0]), false, 'and a claim on a stand-in for the forge is never kept');
});

test('how long ago is said in words', () => {
  assert.deepEqual([0, 1.6, 12, 119, 150, 3000, 5000].map(minutes => agoText(now - minutes * 60_000, now)), ['just now', '2 minutes ago', '12 minutes ago', '119 minutes ago', '3 hours ago', '2 days ago', '3 days ago']);
});

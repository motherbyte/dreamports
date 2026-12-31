// Two people who start on the same game at the same moment (#3069), each with a folder of the project's tools and a
// login of their own, so neither sees the other's files, as on two computers. GitHub is a small server here, which
// answers a little late as the real one does, so what one does falls between two steps of the other's. Each does what
// step 7 of /dreamport says until a task is theirs. The game is The Sims, from what the repository has of it: nothing of
// the original is needed to share out its tasks.
// Run with: node --test tools/test/two-people.test.mjs

import test from 'node:test';
import assert from 'node:assert/strict';
import { createServer } from 'node:http';
import { execFile, execFileSync } from 'node:child_process';
import { cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { basename, join } from 'node:path';
import { listedIn } from '../lib/held.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { closeTwins, overtaken } from '../tasks.mjs';
import { portablePiecesOf, twinsOf } from '../lib/claims.mjs';
import { claimOnForge } from '../claim.mjs';
import { resolveTogether } from '../../src/lib/claims-state.mjs';

const GAME = 'the-sims', HOME = 1817;
const home = () => ({ number: HOME, title: 'Dreamport: The Sims', body: `### Game folder\n\n${GAME}\n\n### Where it starts\n\nSwitching on.`, state: 'open', labels: [{ name: GAME }], assignees: [], user: { login: 'lee' }, created_at: '2026-01-01T00:00:00Z', said: [] });

// issues and comments, each answer `late` milliseconds after it's worked out
function github(late) {
  const issues = [home()], done = [];
  let next = 5000, said = 1;
  const shown = ({ said: comments, ...issue }) => ({ ...issue, comments: comments.length });
  const answers = (who, method, url, body) => {
    const [first, , , kind, number, under] = url.pathname.slice(1).split('/');
    if (first === 'user') return { login: who };
    if (kind !== 'issues') return [];
    if (!number && method === 'POST') {
      const issue = { number: next++, title: body.title, body: body.body, state: 'open', labels: body.labels.map(name => ({ name })), assignees: [], user: { login: who }, created_at: new Date().toISOString(), said: [] };
      issues.push(issue);
      done.push(['opens', who, issue.number]);
      return shown(issue);
    }
    if (!number) {
      const state = url.searchParams.get('state') ?? 'open', label = url.searchParams.get('labels'), size = Number(url.searchParams.get('per_page') ?? 30), page = Number(url.searchParams.get('page') ?? 1);
      return issues.filter(issue => (state === 'all' || issue.state === state) && (!label || issue.labels.some(l => l.name === label))).reverse().slice((page - 1) * size, page * size).map(shown);
    }
    // an edited comment, at issues/comments/<id>
    if (number === 'comments') return Object.assign(issues.flatMap(each => each.said).find(comment => comment.id === Number(under)), body);
    const issue = issues.find(each => each.number === Number(number));
    if (under === 'comments' && method === 'POST') {
      const comment = { id: said++, body: body.body, user: { login: who }, created_at: new Date().toISOString().replace(/\.\d+Z$/, 'Z') };
      issue.said.push(comment);
      return comment;
    }
    if (under === 'comments') return issue.said;
    if (method === 'PATCH') Object.assign(issue, body);
    return shown(issue);
  };
  const server = createServer((request, response) => {
    let text = '';
    request.on('data', part => { text += part; });
    request.on('end', () => {
      const answer = JSON.stringify(answers(request.headers['x-who'], request.method, new URL(request.url, 'http://github.test'), text ? JSON.parse(text) : null));
      setTimeout(() => response.end(answer), late);
    });
  });
  return { issues, done, server };
}

const GH = `import { readFileSync } from 'node:fs';
const args = process.argv.slice(2), path = args.find(arg => /^(repos\\/|user$)/.test(arg));
if (!path) { process.stderr.write('gh: Not Found (HTTP 404)'); process.exit(1); }
const body = args.includes('--input') ? readFileSync(0, 'utf8') : undefined, method = args.includes('-X') ? args[args.indexOf('-X') + 1] : 'GET';
const answer = await (await fetch(process.env.STAND_IN_GITHUB + path, { method, body, headers: { 'x-who': process.env.STAND_IN_LOGIN } })).json();
process.stdout.write(args.includes('--jq') ? answer.login + '\\n' : JSON.stringify(answer));
`;

// a copy of the project's tools for each of `copies`, a stand-in for GitHub they share, and what runs a tool in one,
// signed in as `loginOf` says
async function apart(t, copies, loginOf = copy => copy) {
  mkdirSync(join(LOCAL, 'tmp'), { recursive: true });
  const root = mkdtempSync(join(LOCAL, 'tmp', 'two-people-'));
  t.after(() => rmSync(root, { recursive: true, force: true }));
  writeFileSync(join(root, 'gh.mjs'), GH);
  for (const who of copies) {
    for (const path of ['.github', 'kit', 'src', 'tools', join('games', GAME), 'package.json']) {
      cpSync(join(REPO, path), join(root, who, path), { recursive: true, filter: from => !['node_modules', '.dreamports'].includes(basename(from)) });
    }
    // git's own folder is each one's, as the notes the tools keep are in it (lib/taking.mjs)
    execFileSync('git', ['init', '-q'], { cwd: join(root, who) });
  }
  const site = github(40), { server } = site;
  await new Promise(ready => { server.listen(0, '127.0.0.1', ready); });
  t.after(() => server.close());
  const dp = (who, ...args) => new Promise(resolve => {
    const env = { ...process.env, DREAMPORTS_GH: join(root, 'gh.mjs'), STAND_IN_GITHUB: `http://127.0.0.1:${server.address().port}/`, STAND_IN_LOGIN: loginOf(who), DREAMPORTS_SESSION: who };
    execFile(process.execPath, [join(root, who, 'tools', 'dp.mjs'), ...args], { cwd: join(root, who), env, maxBuffer: 1 << 24 }, (error, out, err) => resolve(out + err));
  });
  const takes = async who => {
    let found = '';
    for (let turn = 0; turn < 10; turn++) {
      found = await dp(who, 'find', GAME, '--take');
      const task = /^Take #(\d+) /m.exec(found)?.[1];
      if (task && (await dp(who, 'claim', task)).includes(`#${task} is yours`)) return Number(task);
      if (!task && found.includes(`tasks ${GAME}/c --yes`)) await dp(who, 'tasks', `${GAME}/c`, '--yes');
      else if (!task) break;
    }
    assert.fail(`${who} got no task: ${found}`);
  };
  return { ...site, root, dp, takes };
}

test('two people who start a game at once never get the same functions, with none of its tasks open yet', { timeout: 240_000 }, async t => {
  const people = ['ana', 'ben'], everyone = [...people, 'cy'];
  const { issues, done, root, dp, takes } = await apart(t, everyone);
  const [ana, ben] = await Promise.all(people.map(takes));
  const functions = number => listedIn(issues.find(issue => issue.number === number).body);
  assert.ok(functions(ana).length >= 1 && functions(ben).length >= 1);
  assert.deepEqual(functions(ana).filter(key => functions(ben).includes(key)), [], 'no function is both people\'s');
  const open = issues.filter(issue => issue.state === 'open').map(issue => issue.title);
  assert.equal(new Set(open).size, open.length, 'and no task is open twice');
  assert.ok(done.length <= open.length - 1 + 3, `few were opened for nothing: ${done.length} for ${open.length - 1}`);

  // while both work, main changes what the tools can check, so the tasks nobody has are cut in another way (#3070)
  const file = join('games', GAME, 'proof', 'calls.json'), theirs = [ana, ben].map(functions), first = functions(ana)[0];
  const listed = async () => [...(await dp('ana', 'proofs', `${GAME}/c`, first)).matchAll(/^ {2}0x([0-9A-F]{8}) /gm)].map(([, key]) => key);
  assert.deepEqual((await listed()).sort(), [...theirs[0]].sort());
  const calls = JSON.parse(readFileSync(join(REPO, file), 'utf8'));
  calls.functions = calls.functions.map(([key, called, why], i) => [key, called, ...(i % 9 === 0 && !theirs.flat().includes(key) ? ['kernel'] : why && i % 2 ? [why] : [])]);
  for (const who of everyone) writeFileSync(join(root, who, file), `${JSON.stringify(calls, null, 2)}\n`);
  assert.deepEqual((await listed()).sort(), [...theirs[0]].sort(), 'a task keeps its functions');
  // the tasks are written again by one of them, a part the other has recorded in their own folder among them
  const part = issues.find(issue => /^Task: Two players in C$/.test(issue.title)) ?? { number: 9000, title: 'Task: Two players in C', state: 'open', labels: [{ name: GAME }], user: { login: 'ana' }, created_at: '2026-01-02T00:00:00Z', said: [] };
  if (!issues.includes(part)) issues.push(part);
  const recorded = `### Game folder\n\n${GAME}\n\n### What it is\n\nTwo players:\n\n- \`${calls.functions.at(-1)[0]}\`, 8 bytes: no twin yet\n\n### Taking it\n\n- [ ] I'm taking this task myself.`;
  Object.assign(part, { body: recorded, assignees: [{ login: 'ana' }] });
  assert.match(await dp('ben', 'tasks', `${GAME}/c`, '--update', '--yes'), /written again|stand now already/);
  assert.deepEqual([functions(ana), functions(ben)], theirs);
  assert.equal(part.body, recorded, 'and one\'s folder never empties the list of another\'s part');
  // and a third task, opened from the new cut, has nothing of theirs
  const cy = Number(/^Take #(\d+) /m.exec(await dp('cy', 'find', GAME, '--take'))?.[1]);
  assert.ok(cy && ![ana, ben].includes(cy));
  assert.deepEqual(functions(cy).filter(key => theirs.flat().includes(key)), []);
});

test('one person on two computers never makes a task twice, and can carry one on from the other', { timeout: 240_000 }, async t => {
  const { issues, dp, takes } = await apart(t, ['desk', 'laptop'], () => 'ana');
  const [desk, laptop] = await Promise.all(['desk', 'laptop'].map(takes));
  assert.notEqual(desk, laptop, 'both at once');
  const claims = number => issues.find(issue => issue.number === number).said;
  assert.match(claims(desk)[0].body, /^\/claim\n\n<!-- copy [0-9a-f]{8} at \S+Z -->$/, 'a claim names its copy by digits that say nothing');
  // each goes on with its own, and says of the other's that it's made elsewhere
  const again = await dp('laptop', 'find', GAME, '--take');
  assert.match(again, new RegExp(`Carry on with #${laptop} `));
  assert.doesNotMatch(again, /To carry on with it in this copy/);
  assert.match(again, new RegExp(`#${desk} .* is being made in another copy of the project`));
  assert.match(await dp('laptop', 'claim', String(desk)), new RegExp(`#${desk} isn't this copy of the project's to make`));
  // the desk's goes quiet and the laptop gives its own back, so the desk's is what the laptop carries on with
  const old = new Date(Date.now() - 5 * 3600_000).toISOString();
  for (const comment of claims(desk)) Object.assign(comment, { created_at: old, body: comment.body.replace(/at \S+Z/, `at ${old.slice(0, 16)}Z`) });
  claims(laptop).push({ id: 900, body: '/release', user: { login: 'ana' }, created_at: new Date(Date.now() + 1000).toISOString() });
  const quiet = await dp('laptop', 'find', GAME, '--take');
  assert.match(quiet, new RegExp(`Carry on with #${desk} [\\s\\S]*was last at work on it 5 hours ago[\\s\\S]*To carry on with it in this copy: npm run dp -- claim ${desk}`));
  assert.match(await dp('laptop', 'claim', String(desk)), new RegExp(`#${desk} is yours`));
  assert.match(await dp('desk', 'claim', String(desk)), /isn't this copy of the project's to make/, 'now the desk is the other one');
  assert.match(await dp('desk', 'claim', String(desk), '--here'), new RegExp(`#${desk} is yours`), 'and takes it back when told to');
  assert.match(await dp('laptop', 'claim', String(desk)), /isn't this copy of the project's to make/);
});

// two issues for one task, and what's said on each
const task = (number, more = {}) => ({ number, title: 'Task: Functions 00100000 to 00100100 in C', body: '### Game folder\n\none\n\n### Done when\n\nProven.', state: 'open', labels: [{ name: 'one' }], assignees: [], user: { login: 'ana' }, ...more });
const says = (login, body, second) => ({ body, user: { login }, created_at: new Date(Date.UTC(2026, 0, 1, 0, 0, second)).toISOString() });

test('a task with two issues is one task, held by whoever claimed either first', () => {
  const issues = [task(5), task(6), task(7, { title: 'Task: Another in C' })], now = Date.UTC(2026, 0, 2);
  const pieces = said => portablePiecesOf(issues, 'one', issue => said[issue.number] ?? [], { now }).map(piece => [piece.number, piece.assignees.map(a => a.login).join(), piece.twins]);
  assert.deepEqual(pieces({}), [[5, '', [5, 6]], [7, '', undefined]], 'the first opened stands for it while nobody has it');
  assert.deepEqual(pieces({ 6: [says('ben', '/claim', 1)] })[0], [6, 'ben', [5, 6]], 'and the one claimed once somebody does');
  assert.deepEqual(pieces({ 5: [says('ana', '/claim', 2)], 6: [says('ben', '/claim', 1)] })[0], [6, 'ben', [5, 6]], 'the first claim on any of them');
  assert.deepEqual(pieces({ 5: [says('ana', '/claim', 1)], 6: [says('ben', '/claim', 1)] })[0], [5, 'ana', [5, 6]], 'in the same second, the one on the issue opened first');
  assert.deepEqual(pieces({ 5: [says('ana', '/claim', 1), says('ana', '/release', 3)], 6: [says('ben', '/claim', 4)] })[0], [6, 'ben', [5, 6]], 'given back, it goes to the next');
  assert.equal(resolveTogether([task(6), task(5, { assignees: [{ login: 'ana' }] })], () => [], { now }).issue.number, 5, 'or whoever it\'s assigned to');
  assert.deepEqual(twinsOf(task(5), [...issues, task(8, { state: 'closed' }), task(9, { body: '### Game folder\n\ntwo' })]).map(each => each.number), [5, 6], 'never one that\'s closed, or another game\'s');
});

test('claiming one of a task\'s two issues says whose the task is', () => {
  const issues = [task(5), task(6)], said = { 5: [], 6: [] };
  let clock = Date.now() - 60_000;
  const as = who => ({
    id: 'github', repo: 'stand-in/dreamports', signedInAs: () => who, getIssue: id => issues.find(i => i.number === Number(id)) ?? null, listIssues: () => issues, listComments: id => said[id],
    addComment: (id, body) => said[id].push({ body, user: { login: who }, created_at: new Date(clock += 1000).toISOString() }),
  });
  assert.equal(claimOnForge(as('ana'), '6').message, '#6 is yours on github.');
  const late = claimOnForge(as('ben'), '5');
  assert.deepEqual([late.state, late.holder], ['taken', 'ana']);
  assert.match(late.message, /it's the same task as #6, which is @ana's/);
  assert.match(claimOnForge(as('ana'), '5').message, /#5 is the same task as #6, which is yours on github: go by #6\./);
});

test('a claim that seems to have won is looked at again, as another\'s of the same moment can show late', () => {
  let looks = 0;
  const mine = says('ben', '/claim', 2), first = says('ana', '/claim', 1), recent = comment => ({ ...comment, created_at: comment.created_at.replace(/^[^T]+/, new Date().toISOString().slice(0, 10)) });
  const forge = { id: 'github', repo: 'stand-in/dreamports', signedInAs: () => 'ben', getIssue: () => task(5), listIssues: () => [task(5)], addComment() {}, listComments: () => (++looks > 1 ? [recent(first), recent(mine)] : [recent(mine)]) };
  assert.equal(claimOnForge(forge, '5', { settles: 1 }).state, 'taken');
});

test('of two runs that open a task at once, the second stops and closes its own, unless somebody claimed it', () => {
  const ours = task(6), closed = [], said = { 5: [], 6: [] };
  const tracker = { listOpen: () => [task(6), task(5)], comments: number => said[number], comment() {}, close: number => closed.push(number) };
  assert.equal(overtaken([ours], tracker.listOpen()), true);
  assert.equal(overtaken([task(5)], tracker.listOpen()), false, 'the first goes on');
  assert.equal(overtaken([], tracker.listOpen()), false);
  assert.equal(closeTwins(tracker, [task(5)], () => {}), 0, 'the one opened first stays');
  said[6].push({ ...says('cy', '/claim', 1), created_at: new Date().toISOString() });
  assert.equal(closeTwins(tracker, [ours], () => {}), 0, 'and so does one somebody has');
  said[6].length = 0;
  assert.equal(closeTwins(tracker, [ours], () => {}), 1);
  assert.deepEqual(closed, [6]);
});

// npm run test:function-homes: a big game made a function at a time, with 401 groups of functions (over four times
// GitHub's legacy 100-sub-issue limit), from its first tasks to its last, through the tools as they're typed. The game
// is made up: a cartridge with a header and nothing else, a code map of 1,720 functions that makes 400 groups, and a
// twin for each with nothing in it, in games/ for as long as this takes. GitHub is a plain REST stand-in
// (stand-in/github.mjs) with NO sub-issues and NO claims bot: tasks use plain game labels + "### Game folder" and
// deterministic /claim comments, identical to Codeberg and Radicle.
//
// What it shows: `tasks` opens twenty tasks at once with the game's label and the next as those close, with zero
// holder issues and zero sub-issue limits, and twenty more once somebody has every one; `find`, `find --take`, `claim`, and the Make pages' portable discovery see
// every task; deterministic `/claim` grants a claim instantly with zero bot; `proofs --check --task` goes by the
// functions; and when the code map finds a function more, `tasks --update` renames affected open tasks in place.

import { spawnSync } from 'node:child_process';
import { chmodSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { LOCAL, REPO, gameFolder, proofFolder } from '../lib/paths.mjs';
import { firstFiles } from '../lib/new-game.mjs';
import { formatCodeMap, readCodeMap } from '../lib/proof-files.mjs';
import { groupNamed, groupsOf, keepProofs } from '../lib/proofs.mjs';
import { portablePiecesOf } from '../lib/claims.mjs';
import { functionsOfTask, holdsTasks, whatCanStart } from '../../src/lib/pieces.mjs';
import { madeUpGame } from './made-up-game.mjs';
import { GH, github, newSite } from './stand-in/github.mjs';

const NAME = 'test-function-homes', VERSION = `${NAME}/c`, REPOSITORY = 'stand-in/dreamports', HOME = 900;
const work = join(LOCAL, 'tmp', 'function-homes-test'), COPIES = join(LOCAL, 'copies.json');
const bin = join(work, 'bin'), kept = join(work, 'github.json');
const CARTRIDGE = 0x08000000;

const failures = [];
const check = (ok, what) => {
  console.log(`  ${ok ? 'ok' : 'FAILED'}: ${what}`);
  if (!ok) failures.push(what);
};
const env = login => ({ ...process.env, DREAMPORTS_GH: join(bin, 'gh'), STAND_IN_GITHUB: kept, STAND_IN_LOGIN: login });
const dp = (...args) => {
  const { status, stdout, stderr } = spawnSync(process.execPath, [join(REPO, 'tools', 'dp.mjs'), ...args], { cwd: REPO, encoding: 'utf8', maxBuffer: 2 ** 26, env: env('sam') });
  return { status, out: stdout + stderr };
};
const dpAs = (login, ...args) => {
  const { status, stdout, stderr } = spawnSync(process.execPath, [join(REPO, 'tools', 'dp.mjs'), ...args], { cwd: REPO, encoding: 'utf8', maxBuffer: 2 ** 26, env: env(login) });
  return { status, out: stdout + stderr };
};
const site = () => JSON.parse(readFileSync(kept, 'utf8'));
const change = edit => { const now = site(); edit(now); writeFileSync(kept, JSON.stringify(now)); };
const first = run => run.out.trim().split('\n')[0], last = run => run.out.trim().split('\n').at(-1);
const tidy = () => { for (const path of [gameFolder(NAME), join(LOCAL, 'tasks', `${NAME}.lock`)]) rmSync(path, { recursive: true, force: true }); };

// the game's code: 1,440 small functions close together from 0x08000100, which make 120 groups of twelve,
// and 280 apart from 0x08010000, each a group of its own (400 groups total)
const SMALL = Array.from({ length: 1440 }, (_, index) => ({ address: CARTRIDGE + 0x100 + index * 8, size: 4 }));
const APART = Array.from({ length: 280 }, (_, index) => ({ address: CARTRIDGE + 0x10000 + index * 0x800, size: 0x100 }));
// the function the code map finds later, in the room after the fourth function of the sixth group
const FOUND = { address: SMALL[63].address + 4, size: 4 };
const hex8 = address => address.toString(16).toUpperCase().padStart(8, '0');
const writeCodeMap = (sha1, functions) => writeFileSync(join(proofFolder(NAME), 'code-map.json'), formatCodeMap({ original: sha1, from: 'The test\'s own made-up functions', functions: [...functions].sort((a, b) => a.address - b.address) }));
const writeTwins = functions => writeFileSync(join(gameFolder(VERSION), 'src', 'twins.c'), `// Made-up twins, each of the function its name says, with nothing in them.\n${functions.map(f => `void sub_${hex8(f.address)}(void) {\n}\n`).join('')}`);

const groups = () => groupsOf(readCodeMap(VERSION));
const openTasks = () => site().issues.filter(issue => issue.state === 'open' && functionsOfTask(issue));
function finish(tasks) {
  const all = groups(), keys = tasks.flatMap(task => groupNamed(all, task.title).functions.map(f => ({ key: f.key })));
  keepProofs(VERSION, { kind: 'bytes', proven: keys });
  change(now => { for (const task of tasks) now.issues.find(issue => issue.number === task.number).state = 'closed'; });
}

rmSync(work, { recursive: true, force: true });
mkdirSync(bin, { recursive: true });
const copies = existsSync(COPIES) ? readFileSync(COPIES) : null;
tidy();
try {
  console.log('A made-up game of 1,720 functions, in games/ for as long as this takes:');
  const { rom, sha1 } = madeUpGame({ title: 'MADE UP BIG', code: 'MBIG', size: 0xA0000 });
  const copy = join(work, 'cartridge.gba');
  writeFileSync(copy, rom);
  const original = { console: 'gba', name: 'Test Function Homes (World)', title: 'MADE UP BIG', code: 'MBIG', sha1 };
  for (const [file, text] of Object.entries(firstFiles(NAME, original, { language: 'c', issue: HOME, lead: 'pat-lead', added: '2026-11-17' }))) {
    mkdirSync(join(gameFolder(NAME), file, '..'), { recursive: true });
    writeFileSync(join(gameFolder(NAME), file), text);
  }
  mkdirSync(proofFolder(NAME), { recursive: true });
  writeFileSync(join(proofFolder(NAME), 'original.json'), `${JSON.stringify(original, null, 2)}\n`);
  writeCodeMap(sha1, [...SMALL, ...APART]);
  writeTwins([...SMALL, ...APART]);
  writeFileSync(join(bin, 'gh'), GH);
  chmodSync(join(bin, 'gh'), 0o755);
  writeFileSync(kept, JSON.stringify(newSite([{
    number: HOME, title: 'Dreamport: Test Function Homes', assignees: [{ login: 'pat-lead' }], labels: [{ name: 'new-dreamport' }, { name: NAME }],
    body: ['### Game', '', 'Test Function Homes', '', '### Game folder', '', NAME, '', '### Console', '', 'Game Boy Advance', '', '### Where it starts', '', 'Nowhere: it\'s made up.'].join('\n'),
  }], REPOSITORY)));
  let run = dp('rom', copy);
  check(run.status === 0 && run.out.includes(NAME), 'rom knows its copy');
  run = dp('proofs', VERSION, '--start');
  check(run.status === 0, 'its proofs start, so it\'s made a function at a time');
  check(groups().length === 400, `its code map makes ${groups().length} groups of functions, four times what GitHub sub-issues used to cap at`);

  console.log('Its first tasks:');
  run = dp('tasks', VERSION, '--repo', REPOSITORY);
  check(run.status === 0 && /A task for each of these 20 would open with label test-function-homes \(#900\)/.test(run.out) && /Functions 08000100 to 08000158: 12 of 12 to prove/.test(run.out) && /380 more groups of its functions come after, 20 free to take at once/.test(run.out) && site().issues.length === 1,
    'tasks lists the first twenty and opens nothing without a yes');
  run = dp('tasks', VERSION, '--repo', REPOSITORY, '--yes');
  let now = site();
  check(run.status === 0 && /Opened 20 tasks/.test(run.out) && openTasks().length === 20, `with a yes it opens them instantly with no bot wait: ${last(run)}`);
  check(openTasks().every(task => task.labels.some(l => l.name === NAME)) && now.issues.filter(holdsTasks).length === 0,
    'every task carries the plain game label, with zero sub-issue holder issues created');
  run = dp('tasks', VERSION, '--repo', REPOSITORY, '--yes');
  check(run.status === 0 && /20 tasks of functions open already/.test(run.out) && site().issues.length === 21, 'a second run opens nothing while twenty are open');

  console.log('Finding, taking and claiming one deterministically:');
  run = dp('find', NAME, '--repo', REPOSITORY);
  check(run.status === 0 && /Free in C \(20\):/.test(run.out) && /#\d+ Functions 08000100 to 08000158 in C/.test(run.out) && /Functions proven in C: +0 of 1720/.test(run.out), 'find lists the twenty as free via portable flat discovery');
  run = dp('find', '--repo', REPOSITORY);
  check(run.status === 0 && new RegExp(`${NAME} .*20 free pieces`).test(run.out), 'and counts them in its list of every game');
  run = dp('find', NAME, '--take', '--repo', REPOSITORY);
  const taken = Number(/Take #(\d+) Functions 08000100 to 08000158 in C/.exec(run.out)?.[1]);
  check(run.status === 0 && taken && /It's 12 functions of the original, 12 still to prove/.test(run.out), `find --take hands out the first: ${first(run)}`);
  run = dpAs('sam', 'claim', String(taken), '--repo', REPOSITORY);
  check(run.status === 0 && new RegExp(`#${taken} is yours`).test(run.out), `claim resolves deterministically with zero bot: ${first(run)}`);
  run = dpAs('pat', 'claim', String(taken), '--repo', REPOSITORY);
  check(run.status === 0 && new RegExp(`#${taken} isn't yours.*@sam`).test(run.out), `a second person's claim sees @sam already holds it: ${first(run)}`);
  run = dp('find', NAME, '--repo', REPOSITORY);
  check(/Claimed \(1\): +#\d+ Functions 08000100 to 08000158 in C: @sam/.test(run.out) && /Free in C \(19\):/.test(run.out), 'find shows it claimed by @sam via comment, and nineteen free');
  run = dp('find', NAME, '--take', '--repo', REPOSITORY);
  check(new RegExp(`Carry on with #${taken} `).test(run.out), `and find --take says to carry on with it: ${first(run)}`);

  // what the Make pages count, as src/lib/making.ts reads it: flat label discovery + comment claims
  const freeNow = () => {
    const cur = site();
    const { request } = github(cur);
    const tagged = [];
    for (let page = 1; ; page++) {
      const batch = request('GET', `/issues?state=all&labels=${NAME}&per_page=100&page=${page}`).body;
      tagged.push(...batch);
      if (batch.length < 100) break;
    }
    const pieces = portablePiecesOf(tagged, NAME, issue => (issue.comments > 0 ? request('GET', `/issues/${issue.number}/comments?per_page=100`).body : []));
    return { pieces, free: whatCanStart(pieces, {}, new Set(), { main: 'c' }).free.length };
  };
  check(freeNow().free === 19, 'the Make pages\' portable count of free tasks is nineteen too');
  run = dp('proofs', VERSION, '--check', '--task', '0x08000100');
  check(run.status === 1 && /12 of its 12 functions have no proof yet/.test(run.out), 'its task isn\'t done, as ready --task finds it');
  finish([site().issues.find(issue => issue.number === taken)]);
  run = dp('proofs', VERSION, '--check', '--task', '0x08000100');
  check(run.status === 0 && /each of its 12 functions has its proof/.test(run.out), 'and is, once each of its functions has its proof');

  console.log('The code map finds a function more:');
  const before = Object.fromEntries(openTasks().map(task => [task.number, { title: task.title }]));
  writeCodeMap(sha1, [...SMALL, ...APART, FOUND]);
  writeTwins([...SMALL, ...APART, FOUND]);
  check(groups().length === 401 && groups()[5].name === 'Functions 080002E0 to 08000330' && groups()[6].name === 'Functions 08000338 to 08000390', 'its group and each after it end one function sooner, so their names change');
  run = dp('tasks', VERSION, '--repo', REPOSITORY, '--yes');
  check(run.status === 0 && openTasks().length === 20 && /Opened 1 task/.test(run.out), `an open task is still its group's, by its first function, so only the one that closed is replaced: ${last(run)}`);
  run = dp('tasks', VERSION, '--repo', REPOSITORY, '--update', '--yes');
  const renamed = openTasks().filter(task => before[task.number] && before[task.number].title !== task.title);
  check(run.status === 0 && renamed.length === 15 && openTasks().every(task => groupNamed(groups(), task.title).name === task.title.replace(/^Task: | in C$/g, '')),
    `tasks --update gives the ${renamed.length} whose groups moved their new names`);
  run = dp('find', NAME, '--take', '--repo', REPOSITORY);
  check(/Take #\d+ Functions 08000160 to 080001B8 in C/.test(run.out), `and find goes on handing them out: ${first(run)}`);

  console.log('Every open task taken:');
  change(now => { for (const task of now.issues.filter(issue => issue.state === 'open' && functionsOfTask(issue))) task.comments.push({ id: 7000 + task.number, body: '/claim', user: { login: 'pat', type: 'User' }, created_at: new Date().toISOString() }); });
  run = dp('find', NAME, '--take', '--repo', REPOSITORY);
  check(run.status === 0 && /Nothing is free in C, and 380 groups of its functions .* have no task yet/.test(run.out), `with all twenty somebody's, find --take says to open more: ${first(run)}`);
  run = dp('tasks', VERSION, '--repo', REPOSITORY, '--yes');
  check(run.status === 0 && /Opened 20 tasks/.test(run.out) && openTasks().length === 40, `and tasks opens twenty more: ${last(run)}`);
  run = dp('find', NAME, '--take', '--repo', REPOSITORY);
  check(run.status === 0 && /^Take #\d+ Functions /.test(run.out), `so find --take hands one out: ${first(run)}`);
  run = dp('tasks', VERSION, '--repo', REPOSITORY, '--yes');
  check(run.status === 0 && openTasks().length === 40, 'and a second run opens nothing while twenty are free');

  console.log('To its last task, twenty at a time:');
  let rounds = 0, refusedByTool = 0;
  for (; openTasks().length && rounds < 40; rounds++) {
    finish(openTasks());
    run = dp('tasks', VERSION, '--repo', REPOSITORY, '--yes');
    if (run.status !== 0) refusedByTool++;
  }
  now = site();
  const tasks = now.issues.filter(issue => functionsOfTask(issue));
  check(!refusedByTool && !openTasks().length, `every run of tasks went through, ${rounds} of them`);
  check(tasks.length === 401 && tasks.every(task => task.state === 'closed'), `${tasks.length} tasks were opened and closed in all, one for each of its 401 groups`);
  run = dp('tasks', VERSION, '--repo', REPOSITORY, '--yes');
  check(run.status === 0 && /Every function of test-function-homes\/c in the cartridge has its proof, so it needs no task/.test(run.out) && site().issues.length === now.issues.length, `and nothing is left to open: ${last(run)}`);
  check(now.issues.filter(holdsTasks).length === 0 && !now.refused.length && !now.log.some(line => line.includes('/sub_issues')), 'zero holder issues, zero sub_issues calls, and zero refusals across 401 tasks');
  const { pieces, free } = freeNow();
  check(pieces.length === 401 && free === 0, 'the tools and Make pages read all 401 tasks flat by label, with none free');
  run = dp('find', NAME, '--repo', REPOSITORY);
  check(run.status === 0 && /Done \(401\)/.test(run.out) && /Functions proven in C: +1721 of 1721/.test(run.out), 'find counts them all as done, and every function as proven');
  const elsewhere = now.log.filter(line => / elsewhere: /.test(line) && !/^GET elsewhere: repos\/[\w.-]+\/[\w.-]+\/forks\?/.test(line));
  check(!elsewhere.length, `nothing was asked of any repository but the stand-in${elsewhere.length ? `: ${elsewhere[0]}` : ''}`);
} finally {
  tidy();
  if (copies) writeFileSync(COPIES, copies);
  else rmSync(COPIES, { force: true });
}
check(!existsSync(gameFolder(NAME)), 'nothing is left behind');

rmSync(work, { recursive: true, force: true });
if (failures.length) {
  console.log(`\n${failures.length} failed.`);
  process.exit(1);
}
console.log('\nA big game\'s 401 tasks of functions work end-to-end with plain labels and deterministic claims, zero sub-issues and zero bots.');

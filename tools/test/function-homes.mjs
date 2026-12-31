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
// functions; and when the code map finds a function more, each open task keeps the functions it lists (lib/held.mjs, #3070),
// and the one found gets a task of its own.
//
// Then the same game with its parts for tasks, one of them of 600 functions (lib/part-functions.mjs, #2784): `tasks`
// opens that part's functions in tasks of 10 to 20 that name it, `find --take` hands those out and never the part's
// own, though somebody has it, until each of its functions has its proof.

import { spawn, spawnSync } from 'node:child_process';
import { chmodSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { LOCAL, REPO, gameFolder, proofFolder } from '../lib/paths.mjs';
import { firstFiles } from '../lib/new-game.mjs';
import { formatCodeMap, readCodeMap } from '../lib/proof-files.mjs';
import { CALLS, writeCalls } from '../lib/calls.mjs';
import { heldFile, listedIn } from '../lib/held.mjs';
import { formatPartFunctions, PART_FUNCTIONS, tasksOf } from '../lib/part-functions.mjs';
import { codeAsItIs, groupNamed, groupsOf, keepProofs, keptText, readProofs } from '../lib/proofs.mjs';
import { portablePiecesOf } from '../lib/claims.mjs';
import { functionsOfTask, holdsTasks, whatCanStart } from '../../src/lib/pieces.mjs';
import { madeUpGame } from './made-up-game.mjs';
import { keepRuns, readRuns, runsFile } from '../lib/twin-runs.mjs';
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
const tidy = () => { for (const path of [gameFolder(NAME), join(runsFile(NAME), '..'), join(LOCAL, 'locks', `proofs-${NAME}-c`), join(LOCAL, 'tasks', `${NAME}.lock`), heldFile(VERSION)]) rmSync(path, { recursive: true, force: true }); };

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
  const keys = tasks.flatMap(task => listedIn(task.body)).map(key => ({ key }));
  keepProofs(VERSION, codeAsItIs(VERSION), { kind: 'bytes', proven: keys });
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

  console.log('Twelve function checks that end at the same moment in one folder (#2814):');
  // each its own process, as match and twin are, that waits for the same instant and then keeps the proof of a function
  const at = Date.now() + 3000, twelve = SMALL.slice(0, 12).map(f => hex8(f.address));
  const checks = twelve.map(key => new Promise(resolve => {
    const child = spawn(process.execPath, ['--input-type=module', '-e', `
      import { codeAsItIs, keepProofs } from ${JSON.stringify(new URL('../lib/proofs.mjs', import.meta.url).href)};
      import { keepRuns } from ${JSON.stringify(new URL('../lib/twin-runs.mjs', import.meta.url).href)};
      const was = codeAsItIs(${JSON.stringify(VERSION)});
      await new Promise(go => setTimeout(go, ${at} - Date.now()));
      keepRuns(${JSON.stringify(VERSION)}, was, 1, [{ key: ${JSON.stringify(key)}, marks: { twin: 'a', original: 'b' }, kind: 'same', whole: false, calls: 2000, ran: [] }]);
      const { kept } = keepProofs(${JSON.stringify(VERSION)}, was, { kind: 'bytes', proven: [{ key: ${JSON.stringify(key)} }] });
      process.exitCode = kept.length === 1 ? 0 : 1;
    `], { stdio: ['ignore', 'ignore', 'inherit'] });
    child.once('exit', resolve);
  }));
  // and a tool that reads them all the while never finds a file half written
  let ended = false, reads = 0, half = null;
  const codes = Promise.all(checks).then(all => { ended = true; return all; });
  while (!ended) {
    try {
      readProofs(VERSION);
      reads++;
    } catch (error) {
      half ??= error.message;
    }
    await new Promise(resolve => setTimeout(resolve, 1));
  }
  check((await codes).every(code => code === 0), 'each says it kept its proof');
  const there = readProofs(VERSION).functions;
  check(twelve.every(key => there.has(key)) && there.size === 12, `and all twelve are there: ${there.size}`);
  check(twelve.every(key => readRuns(VERSION)[key]?.runs.length === 1), 'as are the ways each one\'s calls took, kept for a later run');
  check(half === null, `the files were whole each of the ${reads.toLocaleString('en')} times they were read${half ? `: ${half}` : ''}`);
  const left = readdirSync(join(gameFolder(VERSION), 'proof'), { recursive: true }).filter(file => /writing/.test(file));
  check(!left.length, 'and nothing else is left beside them');
  rmSync(join(gameFolder(VERSION), 'proof', 'proofs'), { recursive: true });

  console.log('A twin changed while a check of it runs (#2816):');
  const source = join(gameFolder(VERSION), 'src', 'twins.c'), asWritten = readFileSync(source, 'utf8'), [one, two] = twelve;
  const rewrite = body => writeFileSync(source, asWritten.replace(`void sub_${one}(void) {\n}`, `void sub_${one}(void) {\n${body}}`));
  const both = { kind: 'memory', proven: [one, two].map(key => ({ key, calls: 2000 })) };
  const partly = key => ({ key, marks: { twin: 'a', original: 'b' }, kind: 'same', whole: false, calls: 2000, ran: [] });
  const old = codeAsItIs(VERSION);
  rewrite('  int changed = 1;\n');
  let result = keepProofs(VERSION, old, both);
  check(result.kept.join() === two && result.since.join() === one && !readProofs(VERSION).functions.has(one), 'nothing is kept of it, and the other function of the same file is');
  check(keptText(VERSION, result, 'memory').some(line => line.startsWith(`1 function not kept as proven: the code of ${one} changed while the check ran`) && /Run it again\.$/.test(line)), 'which it says, with what to do');
  const runs = keepRuns(VERSION, old, 7, [partly(one), partly(two)]);
  check(!runs[one].runs.some(each => each.seed === 7) && runs[two].runs.some(each => each.seed === 7), 'nor of the ways its calls took');
  // another session checks the new code while the first check still runs, which then finds the old code different
  result = keepProofs(VERSION, codeAsItIs(VERSION), both);
  check(result.kept.length === 2 && !result.since.length, 'checked again as it is now, it\'s kept');
  keepProofs(VERSION, old, { kind: 'memory', failed: [one] });
  check(readProofs(VERSION).functions.has(one), 'and a check of the code before that found it different doesn\'t take that out');
  const latest = codeAsItIs(VERSION);
  rewrite('  // only said otherwise\n  int changed = 1;\n');
  check(keepProofs(VERSION, latest, both).kept.length === 2, 'a comment changed meanwhile changes nothing');
  writeFileSync(source, `#define LATER 1\n${asWritten}`);
  check(keepProofs(VERSION, latest, both).since.length === 2, 'and a line of the file outside its functions changes every twin in it');
  let refused = null;
  try { keepProofs(VERSION, null, both); } catch (error) { refused = error.message; }
  check(/codeAsItIs/.test(refused ?? ''), 'a tool that doesn\'t say what code it checked keeps nothing');
  writeFileSync(source, asWritten);
  rmSync(join(gameFolder(VERSION), 'proof', 'proofs'), { recursive: true });

  console.log('The branch ways it rules out, with nothing played yet:');
  const ruled = join(proofFolder(NAME), 'unreachable.json'), hex = hex8(SMALL[0].address);
  const rule = why => writeFileSync(ruled, JSON.stringify({ code: [], content: [], ways: [[hex, 'taken', why]] }));
  rule('A made-up reason, in a person\'s words.');
  run = dp('untouched', VERSION, '--decided', '--check');
  check(run.status === 0 && new RegExp(`1 is in other words, which a person reads before it goes in: ${hex}`).test(run.out), `one in a person's words is named, with no recording: ${last(run)}`);
  rule(`The branch at ${hex} goes by flags set from numbers in the code alone, so it's never taken.`);
  run = dp('untouched', VERSION, '--decided', '--check');
  check(run.status === 1 && new RegExp(`${hex} is listed as never taken in the tools' words, and they don't find it so`).test(run.out), 'and one in the tools\' words that they don\'t find fails');
  rmSync(ruled);
  run = dp('untouched', VERSION);
  check(run.status !== 0 && /says nothing of what was played yet/.test(run.out), 'while what play leaves untouched still asks for a recording\'s results');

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
  const before = Object.fromEntries(openTasks().map(task => [task.number, { title: task.title, keys: listedIn(task.body).join() }]));
  writeCodeMap(sha1, [...SMALL, ...APART, FOUND]);
  writeTwins([...SMALL, ...APART, FOUND]);
  check(groups().length === 401 && groups()[5].name === 'Functions 080002E0 to 08000330' && groups()[6].name === 'Functions 08000338 to 08000390', 'cut again, its group and each after it end one function sooner');
  run = dp('tasks', VERSION, '--repo', REPOSITORY, '--yes');
  check(run.status === 0 && openTasks().length === 20 && /Opened 1 task/.test(run.out), `the open tasks stay, so only the one that closed is replaced: ${last(run)}`);
  run = dp('tasks', VERSION, '--repo', REPOSITORY, '--update', '--yes');
  const same = openTasks().filter(task => before[task.number]?.title === task.title && before[task.number].keys === listedIn(task.body).join());
  check(run.status === 0 && same.length === 19 && same.every(task => before[task.number].keys.split(',').length === 12), `and each of the ${same.length} open before keeps its name and its functions, with tasks --update too`);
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
  const listed = tasks.flatMap(task => listedIn(task.body));
  check(tasks.length === 402 && tasks.every(task => task.state === 'closed') && new Set(listed).size === 1721, `${tasks.length} tasks were opened and closed in all, with every one of its functions, the one found late too`);
  // one of a closed task can be cut into a later one, which then says it's proven: nobody writes it twice
  const again = tasks.flatMap((task, i) => listedIn(task.body).filter(key => tasks.slice(0, i).some(other => listedIn(other.body).includes(key))).map(key => task.body.split('\n').find(line => line.startsWith(`- \`${key}\``))));
  check(again.every(line => / proven by the same /.test(line)), `and none was to be written twice: ${again.length} listed again${again.length ? `, as ${again[0]}` : ''}`);
  run = dp('tasks', VERSION, '--repo', REPOSITORY, '--yes');
  check(run.status === 0 && /Every function of test-function-homes\/c in the cartridge has its proof, so it needs no task/.test(run.out) && site().issues.length === now.issues.length, `and nothing is left to open: ${last(run)}`);
  check(now.issues.filter(holdsTasks).length === 0 && !now.refused.length && !now.log.some(line => line.includes('/sub_issues')), 'zero holder issues, zero sub_issues calls, and zero refusals across 402 tasks');
  const { pieces, free } = freeNow();
  check(pieces.length === 402 && free === 0, 'the tools and Make pages read all 402 tasks flat by label, with none free');
  run = dp('find', NAME, '--repo', REPOSITORY);
  check(run.status === 0 && /Done \(402\)/.test(run.out) && /Functions proven in C: +1721 of 1721/.test(run.out), 'find counts them all as done, and every function as proven');

  console.log('The same game with its parts for tasks, one of 600 functions:');
  for (const file of ['proofs', 'proofs.json']) rmSync(join(proofFolder(VERSION), file), { recursive: true, force: true });
  const PARTS = ['The logos', 'The main menu', 'A level'], keysOf = list => list.map(f => hex8(f.address));
  writeFileSync(join(proofFolder(NAME), 'parts.json'), `${JSON.stringify({ parts: PARTS.map(name => ({ name })) }, null, 2)}\n`);
  writeFileSync(join(proofFolder(NAME), PART_FUNCTIONS), formatPartFunctions({ original: sha1, parts: new Map([['The logos', keysOf(SMALL.slice(0, 600))], ['The main menu', keysOf(SMALL.slice(500, 700))]]) }, PARTS));
  // the parts' own tasks, as they were before the game was big: sam has the logos'
  const partTask = (number, name) => ({ number, title: `Task: ${name} in C`, state: 'open', labels: [{ name: 'task' }, { name: NAME }], assignees: [], body: ['### Game folder', '', NAME, '', '### What it is', '', name, '', '### Done when', '', 'Done.', '', '### Taking it', '', '- [ ] I\'m taking this task myself.'].join('\n') });
  const [homeIssue] = site().issues.filter(issue => issue.number === HOME);
  writeFileSync(kept, JSON.stringify(newSite([homeIssue, ...PARTS.map((name, i) => partTask(901 + i, name))], REPOSITORY)));
  run = dpAs('sam', 'claim', '901', '--repo', REPOSITORY);
  check(run.status === 0 && /#901 is yours/.test(run.out), 'sam has the logos, the whole part');
  check(dp('proofs', VERSION, '--start').status === 0, 'its proofs start again, with none');
  run = dp('tasks', VERSION, '--repo', REPOSITORY, '--yes');
  const divided = () => tasksOf(VERSION, readCodeMap(VERSION)), small = openTasks();
  check(run.status === 0 && small.length === 20 && small.every(task => /functions the original runs in \*The logos\*, a part of the game/.test(task.body)) && small.every(task => { const { length } = groupNamed(divided(), task.title).functions; return length >= 10 && length <= 20; }),
    `tasks opens twenty of 10 to 20 functions beside the parts' own, each naming its part: ${last(run)}`);
  const every = divided().filter(group => !group.part).flatMap(group => group.functions.map(f => f.key));
  check(every.length === 1721 && new Set(every).size === 1721, 'and every function is in one task, with a part still to record');
  run = dp('tasks', VERSION, '--repo', REPOSITORY, '--update', '--yes');
  check(run.status === 0 && /They come in tasks of their own, of 10 to 20 functions each/.test(site().issues.find(issue => issue.number === 901).body), 'tasks --update says so in the part\'s own task');
  run = dp('find', NAME, '--take', '--repo', REPOSITORY);
  check(run.status === 0 && new RegExp(`Take #${small[0].number} Functions `).test(run.out) && /of the part The logos, \d+ still to prove/.test(run.out), `find --take hands sam the first of them, and not the part: ${first(run)}`);
  run = dp('find', NAME, '--take', '--piece', 'the main menu', '--repo', REPOSITORY);
  check(run.status === 0 && /#902 The main menu in C comes in smaller tasks, and none of those open is free\.[^]*Take #\d+ Functions /.test(run.out), `asked for the main menu, it says so: ${first(run)}`);
  run = dp('find', NAME, '--repo', REPOSITORY);
  check(run.status === 0 && /Free in C \(21\): +#\d+ Functions /.test(run.out), 'find lists the twenty and the part with no recording, functions first');
  // the same tasks once the game keeps what calls what (#2807): the first twenty functions can't be proven yet
  const calls = new Map(readCodeMap(VERSION).functions.map((f, i) => [f.key, { calls: [], why: i < 20 ? 'kernel' : null }])), inTheWay = small[0];
  writeCalls(NAME, { original: sha1, functions: calls });
  const openThen = openTasks().length;
  run = dp('find', NAME, '--take', '--repo', REPOSITORY);
  check(run.status === 0 && /Take #\d+ Functions /.test(run.out) && !run.out.includes(`Take #${inTheWay.number} `), `with what calls what kept, find --take hands out one that can be finished: ${first(run)}`);
  run = dp('find', NAME, '--take', '--piece', String(inTheWay.number), '--repo', REPOSITORY);
  check(run.status === 0 && new RegExp(`#${inTheWay.number} Functions .* waits on 20 functions no proof reaches yet`).test(run.out), `asked for the one that can't be, it says why: ${first(run)}`);
  run = dp('find', NAME, '--all', '--repo', REPOSITORY);
  check(run.status === 0 && new RegExp(`Waiting \\(1\\): +#${inTheWay.number} Functions `).test(run.out), 'find lists it as waiting');
  run = dp('tasks', VERSION, '--repo', REPOSITORY, '--yes');
  check(run.status === 0 && openTasks().length === openThen + 1 && /It can be finished now: /.test(openTasks().at(-1).body), `and tasks opens one more in its place: ${last(run)}`);
  rmSync(join(proofFolder(NAME), CALLS));
  const keys = divided().find(group => group.name === 'The logos').functions.map(f => ({ key: f.key }));
  keepProofs(VERSION, codeAsItIs(VERSION), { kind: 'bytes', proven: keys });
  run = dp('find', NAME, '--take', '--repo', REPOSITORY);
  check(run.status === 0 && /Carry on with #901 The logos in C/.test(run.out), `with each function proven, what's left is the part's frames, and it's sam's: ${first(run)}`);
  now = { ...now, log: [...now.log, ...site().log] };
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

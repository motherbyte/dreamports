// npm run dp -- ready <game> [--no-worse] [--task <function or task>]: everything a step has to pass before it goes out, in one go: the port map,
// the notes' check, before anything is played, every recording, `npm run check` and `npm run build`. For a version made a function at a time (lib/proofs.mjs) it
// goes by each function's proof too: every proof kept has to hold still, none that main has can be lost, and with --task, a function's address or a
// task's name, each function of that task has to have its proof (`npm run dp -- proofs <version> --check`). Such a
// version with no recording yet, as a new game has while its first functions are proven, has nothing to play, which is said. With --no-worse, which `update` gives it for a merge, and for a version made a function at a time, which plays its game's recordings only as far as its proven functions go, recordings
// may differ as long as no frame that matched before does (lib/as-before.mjs). It prints what prove found and, of the rest, only what's wrong, with
// the whole of it kept in .dreamports/ready/, as their full output costs an agent thousands of tokens on every request after it.
// Once everything passes it prints the two lines of numbers a pull request asks for, before and after (#2888).
// With --joined, which `update` gives it for a merge of two sides that each passed all of it, the type checks, the unit tests and
// the site's build are left out, and the version in C is built alone (lib/both-passed.mjs, #2894). They're left out too when
// nothing but notes changed since they last passed here, which the notes' check and the test that reads real notes cover (#2912).

import { spawn, spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { REPO, LOCAL } from './lib/paths.mjs';
import { gameAt, mainBase, stepClips } from './lib/clips.mjs';
import { loadForgeConfig } from './lib/forge.mjs';
import { merging } from './lib/merge-main.mjs';
import { versionOf, writtenIn } from '../src/lib/languages.mjs';
import { DIFFERS_AS_BEFORE } from './lib/as-before.mjs';
import { HERE } from './lib/files.mjs';
import { commitReader, numberLines, proofAt } from './lib/pull-request.mjs';
import { asksForProofs, groupNamed } from './lib/proofs.mjs';
import { tasksOf } from './lib/part-functions.mjs';
import { heldNoted } from './lib/held.mjs';
import { readCodeMap, readRecordings } from './lib/proof-files.mjs';
import { readProof } from './readme.mjs';
import { forget, lastPassed, notePassed, onlyNotesSince, treeOf } from './lib/both-passed.mjs';
import { buildGame } from './lib/c.mjs';

const KEPT_LINES = 30;
// what the files are now, or null when git can't say, and then nothing is noted as passed
const treeHere = () => {
  try {
    return treeOf();
  } catch {
    return null;
  }
};
const buildsC = game => writtenIn(versionOf(game).language) === 'c' && existsSync(join(REPO, 'games', game, 'index.html'));

const npm = script => (process.env.npm_execpath ? [process.execPath, [process.env.npm_execpath, 'run', script]] : ['npm', ['run', script], { shell: process.platform === 'win32' }]);
const tool = (...args) => [process.execPath, [join(REPO, 'tools', 'dp.mjs'), ...args]];

function runAsync(program, list, options = {}) {
  return new Promise(resolve => {
    const child = spawn(program, list, { cwd: REPO, stdio: ['ignore', 'pipe', 'pipe'], ...options });
    const out = [], err = [];
    child.stdout.on('data', chunk => out.push(chunk));
    child.stderr.on('data', chunk => err.push(chunk));
    child.on('error', error => resolve({ status: 1, stdout: '', stderr: error.message }));
    child.on('close', code => resolve({ status: code ?? 1, stdout: Buffer.concat(out).toString('utf8'), stderr: Buffer.concat(err).toString('utf8') }));
  });
}

// the report prove wrote beside each recording's clip, in .dreamports/results/<game>/<recording>/
function reportsOf(game) {
  const results = join(LOCAL, 'results', game);
  if (!existsSync(results)) return [];
  return readdirSync(results).map(recording => {
    try {
      return JSON.parse(readFileSync(join(results, recording, 'report.json'), 'utf8'));
    } catch {
      return null;
    }
  }).filter(Boolean);
}

// the branch ways a game's unreachable.json lists now, and as a commit has them, as text to compare: empty for none
const listedWays = text => {
  try {
    return JSON.stringify(JSON.parse(text).ways ?? []);
  } catch {
    return '[]';
  }
};
const listOf = game => join('games', game.split('/')[0], 'proof', 'unreachable.json');
const waysOf = game => {
  const text = existsSync(join(REPO, listOf(game))) ? listedWays(readFileSync(join(REPO, listOf(game)), 'utf8')) : '[]';
  return text === '[]' ? null : text;
};
const waysAt = (commit, game) => listedWays(spawnSync('git', ['show', `${commit}:${listOf(game).replaceAll('\\', '/')}`], { cwd: REPO, encoding: 'utf8' }).stdout ?? '');

/**
 * Whether every changed or untracked file relative to `main` sits inside `games/<game>/`.
 * Reads tracked changes from `git diff --name-only <main>` and only untracked (`?? `) lines from
 * `git status --porcelain -uall` so staged merge entries from `main` during `update` do not widen scope.
 */
export function isOnlyThisGame(repo, game, main) {
  if (!main) return false;
  const baseGame = game.split('/')[0];
  const diffOut = spawnSync('git', ['diff', '--name-only', main], { cwd: repo, encoding: 'utf8' });
  const statusOut = spawnSync('git', ['status', '--porcelain', '-uall'], { cwd: repo, encoding: 'utf8' });
  if (diffOut.status !== 0 || statusOut.status !== 0) return false;
  const paths = [
    ...diffOut.stdout.split(/\r?\n/),
    ...statusOut.stdout
      .split(/\r?\n/)
      .filter(line => line.startsWith('?? '))
      .map(line => line.slice(3).trim().replace(/^"(.*)"$/, '$1')),
  ]
    .map(p => p.replaceAll('\\', '/').trim())
    .filter(p => p && !p.startsWith('.local/') && !p.startsWith('.dreamports/'));
  const prefix = `games/${baseGame}/`;
  return paths.length > 0 && paths.every(p => p.startsWith(prefix));
}

// what two sides that each passed every check can still break together: what the tools check across games, and the
// version's C, whose files are built into one
async function joinedChecks(game, recordStep, failed) {
  console.log('check and build: both sides passed them, so only what the two share is checked here. The pull request\'s own Check runs all of it on the two.');
  // side by side, the numbers' table by itself, as it takes as long as all the others
  const [shared, numbers] = await Promise.all(['--skip=readme,notes', '--only=readme'].map(which => runAsync(process.execPath, [join(REPO, 'tools', 'check.mjs'), '--joined', which])));
  recordStep('what they share', shared);
  recordStep('the table of numbers', numbers);
  const version = join(REPO, 'games', game);
  if (failed.length || !buildsC(game)) return;
  const out = join(LOCAL, 'tmp', `joined-${process.pid}.wasm`);
  try {
    mkdirSync(join(LOCAL, 'tmp'), { recursive: true });
    await buildGame(version, out);
    console.log('the game\'s build: passed.');
  } catch (error) {
    failed.push('the game\'s build');
    console.log(`the game's build: failed.\n${error.message.split('\n').slice(-KEPT_LINES).join('\n')}`);
  } finally {
    rmSync(out, { force: true });
  }
}

export async function run(args) {
  const at = args.indexOf('--task'), task = at < 0 ? null : args[at + 1];
  const [game] = args.filter((arg, i) => !arg.startsWith('--') && (at < 0 || i !== at + 1));
  if (!game || (at >= 0 && !task)) throw new Error('Usage: npm run dp -- ready <game> [--no-worse] [--skip-prove] [--joined] [--task <function or task>]');
  if (task && !asksForProofs(game)) throw new Error(`${game} keeps no proofs, so it has no task of functions: its tasks are its parts.`);
  const noWorse = args.includes('--no-worse');
  const skipProve = args.includes('--skip-prove');
  // only update asks for it, for a merge it has open and has looked at, and it notes what passed itself
  const joined = args.includes('--joined') && merging(REPO);
  const folder = join(LOCAL, 'ready');
  mkdirSync(folder, { recursive: true });
  const failed = [];
  const recordStep = (name, { status, stdout, stderr }) => {
    const log = join(folder, `${name.replaceAll(' ', '-')}.log`);
    writeFileSync(log, `${stdout}\n${stderr}`);
    if (status === 0) {
      console.log(`${name}: passed.`);
      return stdout;
    }
    failed.push(name);
    const lines = `${stdout}\n${stderr}`.trimEnd().split('\n');
    console.log(`${name}: failed. Its last ${Math.min(lines.length, KEPT_LINES)} lines, of ${lines.length} kept in .dreamports/ready/:\n${lines.slice(-KEPT_LINES).join('\n')}`);
    return null;
  };
  const step = (name, [program, list, options = {}]) => recordStep(name, spawnSync(program, list, { cwd: REPO, encoding: 'utf8', maxBuffer: 2 ** 28, ...options }));

  // Run fast pre-prove checks (port map, proofs, notes, credit) concurrently before playing any recordings.
  const main = mainBase();
  const preTasks = [
    ['port map', tool('portmap', game)],
    ...(asksForProofs(game) ? [['proofs', tool('proofs', game, '--check', ...(task ? ['--task', task] : []))]] : []),
    ['notes', tool('notes', '--check')],
    ...(main ? [['credit', [process.execPath, [join(REPO, '.github', 'credit', 'credit.mjs'), main]]]] : []),
  ];
  const preResults = await Promise.all(preTasks.map(([, spec]) => runAsync(spec[0], spec[1], spec[2])));
  const preOut = new Map();
  preTasks.forEach(([name], i) => {
    recordStep(name, preResults[i]);
    preOut.set(name, `${preResults[i].stdout}\n${preResults[i].stderr}`);
  });
  const part = task && readCodeMap(game) ? groupNamed(tasksOf(game, readCodeMap(game), { held: heldNoted(game) }), task) : null;
  const proofsStale = failed.includes('proofs') && /changed since|proven on main/.test(preOut.get('proofs') ?? '');
  const stopOnProofs = failed.includes('proofs') && (!task || !part?.part || proofsStale);
  if (failed.includes('notes') || failed.includes('port map') || failed.includes('credit') || stopOnProofs) {
    console.log('Nothing was played: fix what failed above and run it again.');
    console.log(`Not ready: ${failed.join(', ')}.`);
    return 1;
  }
  // a step that changes the branch ways the game's unreachable.json rules out has them worked out again from the copy
  // (untouched.mjs --check, #2189), as nobody can check one in the tools' words by reading it: those in other words are
  // named, for a person to read in the pull request
  const ways = waysOf(game);
  if (ways && main && ways !== waysAt(main, game)) {
    const said = step('ways ruled out', tool('untouched', game, '--decided', '--check'));
    for (const line of (said ?? '').split('\n').filter(line => /in other words/.test(line))) console.log(`  ${line}`);
  }
  // what the recordings found is the point, so it shows as prove says it: in full where there's news, and summed up
  // where a recording came out as when last proven. Frames that differ fail the step
  // a game made a function at a time can have functions proven before any of it plays, and then nothing to play yet
  const nothingToPlay = asksForProofs(game) && !readRecordings(game).length;
  if (nothingToPlay) console.log('recordings: the game has none yet, so nothing was played. Its functions\' proofs are what this step has.');
  else if (skipProve) console.log('recordings: skipped (merged main commits did not touch this game, its kit, or tools, and the proof record already matches).');
  const proved = nothingToPlay || skipProve ? { status: 0 } : spawnSync(...tool('prove', game), { cwd: REPO, stdio: 'inherit' });
  const asBefore = (noWorse || asksForProofs(game)) && proved.status === DIFFERS_AS_BEFORE;
  if (proved.status !== 0 && !asBefore) failed.push('prove');
  // a step whose every clip of what it changed breaks a rule has nothing share would publish, which share says only
  // after the work is committed and main brought in, a whole proof later: said here, from prove's own measures (#2082)
  // only for a game main has already, as share asks no clip of a game's first entry, which nobody can play yet (#1032)
  const base = nothingToPlay ? null : main;
  if (base && gameAt(base, game.split('/')[0])) {
    const clips = stepClips(reportsOf(game), file => (existsSync(join(REPO, file)) ? readFileSync(join(REPO, file), 'utf8') : null));
    if (clips.none) {
      failed.push('clips');
      console.log(`clips: ${clips.changed === 1 ? 'the one clip of what this step changed breaks' : `none of the ${clips.changed} clips of what this step changed keeps`} the rules of a clip, so share would publish nothing. `
        + `The nearest, of ${clips.broken.length}:\n${clips.broken.slice(0, 3).map(clip => `  ${clip.recording}: ${clip.problems.join(' ')}`).join('\n')}\n`
        + 'Change a recording, or add one, until its clip keeps them: npm run dp -- prove <version> <recording>, without --quick, makes its clip and says the same.');
    } else if (clips.changed) console.log(`clips: ${clips.good} of the ${clips.changed} that show what this step changed ${clips.good === 1 ? 'keeps' : 'keep'} the rules.`);
  }
  // a task that is a part of the game is done once the part is proven by its recording too (lib/part-functions.mjs)
  if (part?.part && !readProof(game)?.gameplay?.parts?.some(each => each.name === part.name && each.proven)) {
    failed.push('the part');
    console.log(`the part: ${part.name} isn't proven by its recording yet, so its task isn't done: its functions' proofs can go out as they are, in a pull request that names the task with Refs.`);
  }
  // Fast-fail before running site checks and build if prove, clips, ways, or task requirements already failed.
  if (failed.length) {
    console.log('Skipping check and build until what failed above is fixed.');
    console.log(`Not ready: ${failed.join(', ')}.`);
    return 1;
  }
  // When every changed and untracked file relative to main sits inside this single game folder,
  // skip the native desktop launcher test suites and let untouched sibling games reuse warm builds.
  const baseGame = game.split('/')[0];
  const onlyThisGame = process.env.DP_READY_GAME === baseGame || isOnlyThisGame(REPO, game, main);
  // Run `check` (skipping notes which just passed) before `build` so unit tests' timing assertions
  // never compete with Astro's build workers on small CI runners.
  const checkCmd = [
    process.execPath,
    [
      join(REPO, 'tools', 'check.mjs'),
      '--skip=notes',
      ...(onlyThisGame ? ['--exclude-test=launcher'] : []),
    ],
  ];
  // the files as the checks start on them, which is what passes when they're still the same after
  const tree = treeHere();
  const last = lastPassed(), reworded = !merging(REPO) && onlyNotesSince(tree, game, { last });
  if (joined) await joinedChecks(game, recordStep, failed);
  else if (reworded) {
    console.log('check and build: these files passed them here but for their notes, which are all that changed since, so only what reads a note is checked again.');
    step('what reads a note', [process.execPath, ['--test', join(REPO, 'tools', 'test', 'notes.test.mjs')]]);
  } else {
    forget(tree);
    step('check', checkCmd);
  }
  if (!joined && !reworded && !failed.length) {
    const [buildProg, buildArgs, buildOpts = {}] = npm('build');
    // nobody sees this build, so its Make pages show what dreamports.net last read from GitHub (src/lib/making.ts)
    const finalOpts = { ...buildOpts, env: { ...process.env, DP_LAST_READ: '1', ...(onlyThisGame ? { DP_READY_GAME: baseGame } : {}) } };
    step('build', [buildProg, buildArgs, finalOpts]);
  }
  if (!joined && !failed.length) {
    if (tree && treeHere() === tree) notePassed({ game, tree, reworded, joined: reworded && Boolean(last.joined) });
  }
  // a pull request says both numbers as main has them where the branch started, and as the code is now, committed or
  // not. `share` writes them too, with the preview it publishes
  if (!failed.length) {
    try {
      const { ported, gameplay } = numberLines(game, main ? proofAt(game, commitReader(main, game)) : null, proofAt(game, HERE));
      console.log(`For the pull request:\n${ported}\n${gameplay}`);
    } catch (error) {
      // every check passed, so the numbers alone don't say it isn't ready
      console.log(`The numbers for the pull request couldn't be worked out: ${error.message}`);
    }
  }
  console.log(failed.length ? `Not ready: ${failed.join(', ')}.` : asBefore ? 'Ready: no frame that matched before differs.' : 'Ready.');
  // only a note, as a piece of a team build is built on that and not on main, and this may be run with no network
  const tierRemotes = (loadForgeConfig(REPO).tiers ?? []).map(t => t.remote || t.id);
  const checkRemotes = [...new Set(['upstream', ...tierRemotes, 'origin', 'codeberg', 'rad'])];
  const onMain = checkRemotes.map(remote => spawnSync('git', ['rev-list', '--count', `HEAD..${remote}/main`], { cwd: REPO, encoding: 'utf8' })).find(({ status }) => status === 0);
  if (!failed.length && !merging(REPO) && Number(onMain?.stdout) > 0) console.log(`main has ${Number(onMain.stdout)} newer commits as far as this computer knows: npm run dp -- update ${game} brings them in before it goes out.`);
  return failed.length ? 1 : 0;
}

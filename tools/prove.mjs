// npm run dp -- prove <game> [recording…]: plays each recording, from power-on, in the original (in the reference
// emulator) and in the Dreamport (in a headless browser), compares every frame, its picture and its sound
// (lib/sound.mjs), notes which of the original's functions ran in the frames that matched, updates the game's progress.json, which its gameplay
// proven is measured with (docs/STANDARD.md#how-progress-is-measured), as its code ported is with its port map alone,
// and makes a clip and stills of both side by side, with a clip and a still of the
// Dreamport on its own. To help find where each of the game's parts starts and ends, it lists the frames where the
// original's screen is one colour, as between one screen and the next, and with --stills <frames> keeps pictures of
// those frames, as it does of each part's first and last, and it names any notes people left on what differs
// (docs/NOTES.md). At the first picture that differs, and with --state <frames> at others, it says what the console
// holds that differs (lib/state.mjs). For a game that keeps its memory at the console's own addresses, it compares the
// work memory too, every byte original.json lists, after every frame (lib/memory.mjs). A recording fails if the game says no player could ever see a frame of it
// (tools/README.md, Start points), and it reminds a game whose code never can say so when a start point plays. A
// recording also fails when its name names a character, or anything else original.json lists under `shows`, that the
// original's own memory says it doesn't show as it ends (src/lib/shows.mjs), and when a part of it names what it reaches
// and the original doesn't get there within the part's frames (src/lib/reaches.mjs). With --quick it stops at the first frame that differs, and says what differs
// there, with no clip and nothing written to progress.json: a round of work, with the plain prove to finish it. The
// pictures and the clips stay in .dreamports/results/ on this computer: they show the game, so they never go in a commit.
// Several recordings play at the same time, each in a page of the browser and a thread of this tool of its own, as many
// as the computer has room for as it starts (lib/at-once.mjs), or as --at-once says. Each still prints everything it
// found in one piece, in the usual order. A whole game's proof sums up, in a line or two, the recordings that came out
// as when last proven and that this step changed nothing in, as nothing about them is news, and --all prints each of
// those in full too, as naming a recording does. A game in C's whole proof plays only the recordings that run something
// that changed since they last played on this computer (lib/played-before.mjs), and --force plays them all.

import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, rmSync, writeFileSync, readFileSync } from 'node:fs';
import { basename, join, relative } from 'node:path';
import { Worker, isMainThread, parentPort, workerData } from 'node:worker_threads';
import { REPO, LOCAL, gameFolder, resultFolder, proofFolder } from './lib/paths.mjs';
import { readOriginal, readRecordings, readCodeMap, readProgress, writeProgress, readParts, watchesOf, cartridgeOf, prepareCopy, otherVersions } from './lib/proof-files.mjs';
import { copyWith } from './lib/copies.mjs';
import { buttonNames, originalPlay, namesNeverInPlay, readRecording, startSavesOf } from './lib/recording.mjs';
import { serveRepository } from './lib/server.mjs';
import { buildMarked, openFollower, seenIn } from './lib/follow.mjs';
import { openPlays } from './lib/played-before.mjs';
import { joinChrome, openChrome } from './lib/chrome.mjs';
import { buildForComputer, buildIfC, buildQuickly, canPlayQuickly, givesNextKeys, hasC, openDreamport, openQuickly, playsQuickly, serveQuickly } from './lib/dreamport.mjs';
import { openNativeRunner } from './lib/native-prove.mjs';
import { atOnce, busyCores } from './lib/at-once.mjs';
import { mp4 } from './lib/mp4.mjs';
import { makeFilter, soundOf, soundListsOf, NEAR } from './lib/sound.mjs';
import { compareState, describeState } from './lib/state.mjs';
import { compareMemory, describeMemory, memoryBytes, memorySpec, workMemoryOf } from './lib/memory.mjs';
import { makeMemoryHash } from './lib/memory-hash.mjs';
import { fromStartPoint, gameplayText, leftToDo, measure, percentText } from '../src/lib/entries.mjs';
import { readProof } from './readme.mjs';
import { keepPartFunctions, PART_FUNCTIONS, readPartFunctions } from './lib/part-functions.mjs';
import { referenceOf } from './lib/reference.mjs';
import { compareTimes, describeTimes, instructionsOf } from './lib/time-check.mjs';
import { CONSOLES } from '../kit/consoles.js';
import { compareCardSaves, compareSaves, fromFrame, readLeftover } from './lib/saves.mjs';
import { cellsOf, contentIn, finderOf, followsContent, layoutOf, outsideIn, playedIn, readPlayed, startedIn, writePlayed } from './lib/played.mjs';
import { clearReusableRecording, computeBaselineProveContext, computeProveContext, saveReusableRecording, tryReuseRecording } from './lib/recording-cache.mjs';
import { checkSizes, firstOtherSize } from './lib/screens.mjs';
import { notesAbout } from './notes.mjs';
import { proveLinked } from './prove-linked.mjs';
import { versionOf } from '../src/lib/languages.mjs';
import { kindsOf, shownOf, showsProblems } from '../src/lib/shows.mjs';
import { reachedAt, whyUnreached } from '../src/lib/reaches.mjs';
import { goalsNamed, heldOver, readRoute } from './lib/route.mjs';
import { CLIP_FRAMES, recordingHash, mainProof, firstChanged, clipWindow, newFramesIn, clipProblems, changedText } from './lib/clips.mjs';
import { keepRecord, recordOf } from './lib/same-proof.mjs';
import { DIFFERS_AS_BEFORE, provenBefore, worseThan } from './lib/as-before.mjs';
import { asksForProofs } from './lib/proofs.mjs';
import { firstApart, listsIn } from './lib/draw-lists.mjs';

const BATCH = 120;
const STILLS = 600, STATES = 20;
// a goal that comes and goes more often than this in one recording is no goal
const GOAL_STRETCHES = 64;
// a clip stays under 2 MB: encoded again at a lower rate while it's over, as the encoder can overshoot its target.
// A calm clip stops well short of its rate, which only decides what fast play gets
const CLIP_LIMIT = 2_000_000, CLIP_TARGET = 1_700_000, CLIP_RATE = 2_000_000;
const IN_PAGE = readFileSync(new URL('./lib/in-page.js', import.meta.url), 'utf8');

/**
 * Plays players' reports of one game next to the original (reports.mjs): each a recording in a file of its own, on
 * this computer, started from the saves it carries, and played as far as the first frame that differs, as --quick
 * does. Resolves to one of { file, result } or { file, error } for each, in order: `result` is what prove found, with
 * `matched`, the frames that came out the same before the first that didn't, and `frames`. Nothing of it is kept in
 * the game's progress. `say` takes what it's doing now.
 */
export async function proveReports(game, files, { log = () => {}, say = () => {} } = {}) {
  const original = readOriginal(game);
  if (!copyWith(original.sha1)) throw new Error(`The proof uses ${original.name}, SHA-1 ${original.sha1}. Show the tools your copy first: npm run dp -- rom <file>.`);
  (await referenceOf(original)).ensureOriginal(log);
  await buildIfC(game);
  const found = [];
  let browser = null, lane = null;
  try {
    browser = await openChrome({ profile: join(LOCAL, 'chrome', 'reports'), headless: true });
    lane = await laneFor({ game, quick: true, paced: false, asked: [], askedState: [], before: {} });
    let page = browser;
    for (const [at, file] of files.entries()) {
      if (at) page = await page.another();
      try {
        found.push({ file, result: await lane.play(basename(file, '.json'), page, { log, say, file }) });
      } catch (error) {
        found.push({ file, error: error.message });
      }
    }
  } finally {
    await lane?.close();
    await browser?.close();
  }
  return found;
}

// whether the program that plays the original says which of the code map's functions ran in each frame: mGBA does, and
// a libretro core that tells the tools of its instructions, or of where its processor is (libretro/reference.mjs). One
// that doesn't answers no function for any frame, which must never be read as a part that runs none
const saysFunctions = reference => reference.seesFunctions ?? reference.seesInstructions === true;

// --time's frame, compared: the original's instructions there and those the Dreamport's clock was told, each named by
// the function of the code map it's in and the twin the port map gives it
function timesOf(game, name, frame) {
  const out = resultFolder(game, name), files = ['time-original.bin', 'time-clock.bin'].map(file => join(out, file));
  const missing = files.find(file => !existsSync(file));
  if (missing) return [`\n${basename(missing)} wasn't written: ${missing.endsWith('clock.bin') ? "the game's C doesn't keep the console's time, or the recording didn't reach the frame" : "the program that plays the original didn't reach the frame: npm run dp -- setup builds it again"}.`];
  const [original, told] = files.map(file => { const bytes = readFileSync(file); return instructionsOf(new Uint32Array(bytes.buffer, bytes.byteOffset, bytes.length >> 2)); });
  const codeMap = readCodeMap(game), portMapFile = join(proofFolder(game), 'port-map.json');
  const twins = new Map(existsSync(portMapFile) ? JSON.parse(readFileSync(portMapFile, 'utf8')).functions : []);
  const starts = (codeMap?.functions ?? []).filter(f => !f.program && !f.vu).sort((a, b) => a.address - b.address);
  const functionOf = at => {
    let low = 0, high = starts.length - 1, found = null;
    while (low <= high) {
      const middle = (low + high) >> 1;
      if (starts[middle].address <= at) { found = starts[middle]; low = middle + 1; } else high = middle - 1;
    }
    return found && at < found.address + found.size ? { ...found, twin: twins.get(found.key) ?? null } : null;
  };
  return ['', ...describeTimes(compareTimes(original, told, functionOf), frame, functionOf)];
}

export async function run(args) {
  // asked before anything is built, so what this builds isn't taken for other programs' work
  const busy = busyCores();
  const stillsAt = args.indexOf('--stills'), stateAt = args.indexOf('--state');
  const askedState = stateAt >= 0 ? framesIn(args[stateAt + 1], '--state', STATES) : [];
  // a frame whose state is asked for gets its picture too
  const asked = [...new Set([...(stillsAt >= 0 ? framesIn(args[stillsAt + 1], '--stills', STILLS) : []), ...askedState])].sort((x, y) => x - y);
  const atOnceAt = args.indexOf('--at-once'), timeAt = args.indexOf('--time');
  const [game, ...names] = args.filter((a, i) => !a.startsWith('--') && [stillsAt, stateAt, atOnceAt, timeAt].every(at => at < 0 || i !== at + 1));
  if (!game) throw new Error('Usage: npm run dp -- prove <game> [recording…] [--computer] [--quick] [--stills <frames>] [--state <frames>] [--time <frame>] [--all] [--all-clips] [--force] [--at-once <how many>]');
  const quick = args.includes('--quick'), computer = args.includes('--computer'), paced = args.includes('--paced'), allClips = args.includes('--all-clips'), force = args.includes('--force');
  // a frame's instructions, the original's and those the Dreamport's clock was told (lib/time-check.mjs)
  const time = timeAt >= 0 ? Number(args[timeAt + 1]) : null;
  if (time !== null && !(Number.isInteger(time) && time >= 0)) throw new Error('--time takes a frame of the recording, such as --time 4870.');
  if (time !== null && (!computer || names.length !== 1)) throw new Error('--time plays one recording on this computer: npm run dp -- prove <version> <recording> --computer --time <frame>.');
  const original = readOriginal(game);
  const reference = await referenceOf(original);
  const recordings = readRecordings(game, names);
  if (!recordings.length) throw new Error(`games/${game}/proof/recordings/ has no recordings yet: make one with npm run dp -- play ${game} --record <name>.`);
  if (computer) {
    if (paced) throw new Error('--paced is only for a game in a browser.');
    if (!hasC(game)) {
      const others = otherVersions(game);
      throw new Error(others.length
        ? `${game} is in JavaScript, and --computer needs a version in C: try ${others.map(v => `${v} --computer`).join(' or ')}.`
        : `games/${game}/src/ has no C for --computer to build.`);
    }
    const linked = recordings.find(r => r.players);
    if (linked) throw new Error(`${linked.name} links several consoles, which --computer doesn't support yet.`);
  }
  const copy = copyWith(original.sha1);
  if (!copy) throw new Error(`The proof uses ${original.name}, SHA-1 ${original.sha1}. Show the tools your copy first: npm run dp -- rom <file>.`);
  await prepareCopy(copy.path, original.console);
  const codeMap = readCodeMap(game);
  if (codeMap && codeMap.original !== original.sha1) throw new Error(`games/${game}/proof/code-map.json is for another copy than original.json names.`);
  reference.ensureOriginal(console.log);

  const progress = readProgress(game);
  // a whole game's plain proof says in full only what's news: the recordings that came out as when last proven, and
  // that this step changed nothing in, are summed up at the end
  const summing = !names.length && !quick && !asked.length && !args.includes('--all');
  const asBefore = (result, name) => !result.changed && !result.wrong && !result.neverInPlay.length && !result.unreached?.length && JSON.stringify(keptOf(result)) === JSON.stringify(progress.recordings[name]);
  // a game in C's plain play in a browser is kept with what it ran, and a whole proof takes it in place of playing the
  // recording again while none of that has changed (lib/played-before.mjs)
  const reusing = summing && !allClips && !force, main = quick ? null : mainProof(game);
  const plays = !computer && !quick && !paced && !asked.length && hasC(game) ? await openPlays(game, { original, reference, copy: copy.path }) : null;
  // with --computer, and for main's results where no folder here kept a play, the text of the twins it runs says it instead
  // (lib/recording-cache.mjs), which takes a while to go through, so only when it's asked
  const reuseMainBase = main?.base ?? null;
  const reuseCtx = once(() => computeProveContext(game, original, codeMap, reference));
  const baseline = once(() => reuseMainBase && computeBaselineProveContext(game, original, codeMap, reference, reuseMainBase));
  const playedJson = reusing ? readPlayed(game) : null, followsData = reusing && codeMap ? followsContent(codeMap) : false;
  // what every lane plays with: what was asked, and what each recording found when last proven
  const setup = { game, quick, paced, computer, asked, askedState, time, before: progress.recordings, prepared: true, skipUnchangedClips: summing && !allClips };
  // each recording's result, kept with what it said until every one before it has ended, so they print and are
  // written in the usual order whichever ends first
  const results = new Array(recordings.length), said = recordings.map(() => []), quiet = new Set();
  // the recordings to play, by their places, and those a kept play stands for, each with what it found
  const waiting = [], kept = new Map(), changedSince = new Set();
  let reusedCount = 0;
  for (let at = 0; at < recordings.length; at++) {
    const rec = recordings[at];
    if (plays && reusing) {
      const { play, changed } = await plays.find(rec), again = play && foundAgain(game, rec, play, progress.recordings[rec.name], main);
      if (again) {
        results[at] = again;
        kept.set(at, again);
        // what this step changed in it is news, which the play said
        if (again.changed) said[at] = play.lines.filter(line => !SINCE_LAST_PROVEN.test(line));
        else quiet.add(at);
        reusedCount++;
        continue;
      }
      for (const name of changed ?? []) changedSince.add(name);
    }
    // main's result is taken only for a recording whose every frame was the same there
    const row = main?.recordings?.[rec.name];
    if (reusing && !rec.players && (computer || (row && row.matched === row.frames)) && reuseCtx()) {
      const recSha1 = recordingHash(readFileSync(rec.file, 'utf8'));
      const asked = { game, mode: computer ? 'computer' : null, name: rec.name, recordingSha1: recSha1, mainBase: reuseMainBase, ctx: reuseCtx(), progress, playedJson, followsData };
      const hit = (computer && tryReuseRecording(asked)) || (baseline() && tryReuseRecording({ ...asked, baseline: baseline() }));
      if (hit) {
        const outDir = resultFolder(game, rec.name);
        const reportFile = join(outDir, 'report.json');
        if (hit.reportText && !existsSync(reportFile)) {
          mkdirSync(outDir, { recursive: true });
          writeFileSync(reportFile, hit.reportText);
        }
        results[at] = hit.result;
        quiet.add(at);
        reusedCount++;
        continue;
      }
    }
    waiting.push(at);
  }
  let lanes = 0, browser = null, printed = 0;
  const status = text => lanes > 1 && process.stdout.isTTY && process.stdout.write(`\r${text.padEnd(70)}${text ? '' : '\r'}`);
  const keeping = [], unkept = [];
  // a recording has ended, and `shown` when what it said was printed as it was found
  const ended = (at, { told, ...result }, lines = [], shown = false) => {
    const rec = recordings[at];
    if (told) keeping.push(plays.keep(rec, result, told, lines).catch(() => unkept.push(rec.name)));
    else if (told === null) unkept.push(rec.name);
    if (computer && reusing && result.allRanKeys && reuseCtx()) {
      const recSha1 = recordingHash(readFileSync(rec.file, 'utf8'));
      const reportFile = join(resultFolder(game, rec.name), 'report.json');
      const reportText = existsSync(reportFile) ? readFileSync(reportFile, 'utf8') : null;
      const saved = saveReusableRecording({ game, mode: 'computer', name: rec.name, recordingSha1: recSha1, mainBase: reuseMainBase, ctx: reuseCtx(), allRanKeys: result.allRanKeys, result, reportText });
      if (!saved) clearReusableRecording(game, 'computer', rec.name);
    }
    results[at] = result;
    said[at] = shown ? [] : lines;
    quiet.delete(at);
    if (summing && asBefore(result, rec.name)) {
      quiet.add(at);
      said[at] = [];
    }
    status('');
    for (; printed < recordings.length && results[printed]; printed++) for (const line of said[printed]) console.log(line);
    const count = results.filter(Boolean).length;
    if (count < recordings.length) status(`${count} of ${recordings.length} recordings played…`);
  };
  for (; printed < recordings.length && results[printed]; printed++) for (const line of said[printed]) console.log(line);
  // what those that play run that a kept play of them didn't, as when nothing of the kit or the page had changed
  const more = changedSince.size - 6, named = changedSince.size ? `${[...changedSince].sort().slice(0, 6).join(', ')}${more > 0 ? `, and ${more} more` : ''}.` : '';
  if (reusedCount) console.log(`Reused ${reusedCount} unaffected recording${reusedCount === 1 ? '' : 's'} (use --force to replay all).${named && ` ${waiting.length === 1 ? 'The other runs' : `The other ${waiting.length} run`} what changed since: ${named}`}`);
  else if (named) console.log(`All ${recordings.length} recordings run what changed since they last played: ${named}`);
  const threads = [];
  // a recording a kept play stands for that plays all the same, as a check, by its place
  let checked = null, rounds = 0;
  // plays all that waits, at the same time as far as the computer has room for
  const playWaiting = async () => {
    // one held to the console's speed plays alone, as its page does the timing
    lanes = atOnce({ wanted: waiting.length, asked: paced ? 1 : atOnceAt >= 0 ? args[atOnceAt + 1] : undefined, twice: !!setup.marked, load: busy });
    if (lanes === 1) {
      // alone, each line shows as it's found, with what it's doing on a line that changes in a terminal
      const lane = await laneFor(setup);
      try {
        for (let page = browser && rounds++ ? await joinChrome(browser.port) : browser; waiting.length; page = waiting.length && !computer ? await page.another() : page) {
          const at = waiting.shift(), { name } = recordings[at];
          const say = text => process.stdout.isTTY && process.stdout.write(text ? `\r${`${name}: ${text}`.padEnd(70)}` : `\r${''.padEnd(70)}\r`);
          // a recording that may be summed up says nothing until it ends
          const lines = [], log = line => { lines.push(line); if (!summing) console.log(line); };
          ended(at, await lane.play(name, page, { log, say, follow: at !== checked }), lines, !summing);
        }
      } finally {
        await lane.close();
      }
      return;
    }
    // the longest first, so the last to end isn't a long one that started late
    const length = recording => recording.frames + recording.onlyInOriginal.reduce((sum, stretch) => sum + stretch.frames, 0);
    waiting.sort((a, b) => length(recordings[b]) - length(recordings[a]) || a - b);
    // a thread each, which asks for its next recording as it ends one (the end of this file)
    await Promise.all(Array.from({ length: lanes }, () => new Promise((resolve, reject) => {
      const thread = new Worker(new URL(import.meta.url), { workerData: { lane: setup, port: browser?.port ?? null } });
      threads.push(thread);
      thread.on('message', ({ at, result, lines, error }) => {
        if (error) return reject(new Error(error));
        if (result) ended(at, result, lines);
        if (!waiting.length) return resolve();
        const next = waiting.shift();
        thread.postMessage({ at: next, name: recordings[next].name, follow: next !== checked });
      });
      thread.on('error', reject);
      thread.on('exit', () => reject(new Error('A thread playing a recording ended before its time.')));
    })));
  };
  try {
    if (computer) {
      if (waiting.length) {
        setup.program = await buildForComputer(game);
        await playWaiting();
      }
    } else if (waiting.length || kept.size) {
      // the game's C is built before anything plays, so every page finds it built (lib/c.mjs). A quick round plays a
      // game that waits inside its own functions from a build with no pass over it, on a page of the tools' own, in a
      // browser that can put such a game away by itself (lib/quick-page.js)
      const module = quick && !paced && recordings.every(recording => playsQuickly(game, recording)) ? await buildQuickly(game) : null;
      // one browser for all of them, with each recording's page starting from nothing
      const opened = () => openChrome({ profile: join(LOCAL, 'chrome', 'prove'), headless: true });
      if (module) {
        browser = await opened();
        if (await canPlayQuickly(browser)) setup.quickly = module;
      }
      // with it, for the plays to be kept with what they ran, the build that says so (lib/follow.mjs)
      const marks = async () => { setup.marked = plays && await buildMarked(game, plays); };
      await Promise.all([setup.quickly ? null : buildIfC(game), waiting.length ? marks() : null]);
      // on a build of the game nothing has played on yet, one of the recordings a kept play stands for plays too, to
      // see that it does come out as it was kept
      const own = join(gameFolder(game), 'src', 'game.wasm');
      if (kept.size && !plays.playedOn(own)) {
        checked = oneToCheck([...kept.keys()], recordings, own);
        waiting.push(checked);
      }
      if (waiting.length) {
        browser ??= await opened();
        await playWaiting();
      }
      if (checked !== null && JSON.stringify(keptOf(results[checked])) !== JSON.stringify(keptOf(kept.get(checked)))) {
        console.log(`\n${recordings[checked].name} doesn't play as its kept result says, though nothing it runs has changed. So no kept result is taken, and every recording plays.`);
        await Promise.all(keeping);
        plays.forget();
        if (!setup.marked) await marks();
        for (const at of kept.keys()) {
          if (at === checked) continue;
          results[at] = undefined;
          quiet.delete(at);
          waiting.push(at);
        }
        // what they said is said again as they end
        printed = Math.min(...kept.keys());
        for (let at = 0; at < recordings.length; at++) if (results[at] && at !== checked) said[at] = [];
        await playWaiting();
      }
      await Promise.all(keeping);
      // a recording asked for by its name says nothing of the others' kept plays, which a whole proof still has to check
      if (!names.length) plays?.playedNow(own);
    }
  } finally {
    status('');
    await Promise.all(threads.map(thread => thread.terminate()));
    await browser?.close();
  }
  if (unkept.length) console.log(`\nNot kept for next time, as playing ${unkept.length === 1 ? 'it' : 'them'} again to see what ${unkept.length === 1 ? 'it runs' : 'they run'} didn't come out the same: ${unkept.join(', ')}.`);
  const failed = results.some(result => result.matched < result.frames || result.neverInPlay.length > 0 || result.wrong > 0 || result.unreached?.length > 0);
  if (quiet.size) for (const line of summed([...quiet].sort((a, b) => a - b).map(at => ({ name: recordings[at].name, ...results[at] })), recordings.length)) console.log(line);
  if (!quick) recordings.forEach((recording, at) => { progress.recordings[recording.name] = keptOf(results[at]); });

  // only a game's own code knows what its opening does, so the tools can only remind it
  if (recordings.some(recording => fromStartPoint(recording, Infinity)) && !namesNeverInPlay(join(REPO, 'games', game, 'src'))) {
    console.log("\nA start point played here, and this game's code never names dreamportsProof.neverInPlay. If the game's opening holds its character, such as a countdown, add the line that makes prove stop a recording no player could ever see (npm run dp -- help start points). If it has no such opening, a comment naming neverInPlay that says why ends this reminder.");
  }

  if (time !== null) {
    for (const line of timesOf(game, recordings[0].name, time)) console.log(line);
    return failed ? 1 : 0;
  }
  if (quick) return failed ? 1 : 0;

  // the code that ran in matching play, from every recording there is, the ones not played now as they were last proven
  const all = new Set(readRecordings(game).map(r => r.name));
  for (const name of Object.keys(progress.recordings)) if (!all.has(name)) delete progress.recordings[name];
  const totals = { original: original.sha1 };
  if (codeMap) {
    const proven = new Set(Object.values(progress.recordings).flatMap(r => r.functions));
    Object.assign(totals, measure(codeMap.functions.map(f => ({ address: f.key, size: f.size })), proven));
  } else {
    console.log(`\nNo code map yet, so no code ported: npm run dp -- codemap ${game} makes one.`);
  }
  // what of the original's code was played in matching frames, the recordings not played now as they were (lib/played.mjs)
  if (codeMap && reference.seesInstructions === true) {
    const sets = new Map(), used = new Map(), made = new Map();
    recordings.forEach((recording, at) => {
      if (!results[at].played) return;
      sets.set(recording.name, results[at].played.set);
      used.set(recording.name, results[at].played.used);
      for (const [index, bytes] of results[at].played.made) made.set(index, bytes);
    });
    const { total, played, percent, content } = writePlayed(game, { original: original.sha1, codeMap, cartridge: cartridgeOf(copyWith(original.sha1).path, original.console), sets, used, made, all });
    // Gameplay proven is the lower of the code played and the content used (docs/STANDARD.md), so the code's share
    // alone must not become the number: on a console whose data the tools don't follow yet, as the NES, progress.json
    // gets neither, and the game's gameplay proven stays its parts. played.json still says what ran, for untouched
    // A copy with no data of its own, as a PlayStation 2 program given alone, with no disc, has no content to count
    if (content) Object.assign(totals, { played: { total, played, percent }, ...(content.total ? { content } : {}) });
  }
  writeProgress(game, { ...totals, recordings: progress.recordings });
  // what each part runs of the original, for a game whose parts are a version's tasks: only where the game keeps it
  if (codeMap && readPartFunctions(game) && !saysFunctions(reference)) {
    console.log(`\ngames/${versionOf(game).game}/proof/${PART_FUNCTIONS} was left as it is: ${CONSOLES[original.console]?.name ?? original.console}'s emulator doesn't say which functions it runs yet, so nothing says what each part runs there (docs/CONSOLES.md).`);
  } else if (codeMap && readPartFunctions(game)) {
    const ranInParts = new Map(results.flatMap(result => result.partsRan ?? []));
    if (keepPartFunctions(versionOf(game).game, original.sha1, ranInParts)) console.log(`\nWritten: games/${versionOf(game).game}/proof/${PART_FUNCTIONS}, the functions the original runs in each part. npm run dp -- tasks ${game} --update --yes writes the parts' tasks again from it.`);
  }
  // what a whole proof found, which share can show in place of a clip when the step changed no frame (lib/same-proof.mjs)
  if (!names.length) {
    const file = `games/${game}/proof/progress.json`;
    keepRecord(recordOf(game, { recordings: recordings.length, progress: readFileSync(join(REPO, file), 'utf8'), mains: mainProof(game)?.files(file) ?? null }));
  }
  // the two numbers the game shows now
  try {
    const summary = readProof(game) ?? {};
    const { ported, gameplay, saves } = summary;
    console.log([ported && `Code ported: ${percentText(ported.percent)}${totals.codeMap ? `, ${ported.functions} of ${totals.codeMap.functions} functions` : ''}.`,
      gameplay && `Gameplay proven: ${gameplayText(gameplay)}.`].filter(Boolean).join(' '));
    // what keeps it from done, whatever the numbers say (docs/STANDARD.md#stops)
    if (saves?.differ.length) {
      console.log(`Saves: ${saves.same} of the original's ${saves.original} writes of its save come out the same in the Dreamport. They differ in ${saves.differ.length} recording${saves.differ.length === 1 ? '' : 's'}: ${saves.differ.slice(0, 8).join(', ')}${saves.differ.length > 8 ? ` and ${saves.differ.length - 8} more` : ''}.`);
    }
    const left = leftToDo(summary);
    console.log(left.length ? `Not done yet (docs/STANDARD.md#done): ${left.join('; ')}. npm run dp -- untouched ${game} lists what hasn't been played.` : 'Done: all of the original is ported and proven.');
    if (ported && (ported.stops || ported.unnamed)) {
      console.log([ported.stops && `Stops, paths the code says it hasn't ported: ${ported.stops}, in ${ported.stopped} function${ported.stopped === 1 ? '' : 's'}, which don't count as ported.`,
        ported.unnamed && `Functions of the original no code names yet: ${ported.unnamed}${ported.played ? `, ${ported.played} of which ran in matching play, and don't count as ported without a twin` : ''}.`,
        `games/${game}/proof/port-map.json lists the stops.`].filter(Boolean).join(' '));
    }
  } catch (error) {
    console.log(error.message);
  }
  if (!failed) return 0;
  // frames differ: a step back, when one that matched in the last commit differs now, or as things were (lib/as-before.mjs)
  const worse = worseThan(provenBefore(game), recordings.map((recording, at) => ({ name: recording.name, row: keptOf(results[at]), wrong: results[at].wrong, unreached: results[at].unreached })), { byFunction: asksForProofs(game) });
  if (!worse.length) {
    console.log('No frame that matched in the last commit differs.');
    return DIFFERS_AS_BEFORE;
  }
  console.log(`Worse than the last commit has ${worse.length === 1 ? 'it' : 'them'}: ${worse.slice(0, 6).map(each => `${each.name}, as ${each.why}`).join('; ')}${worse.length > 6 ? `; and ${worse.length - 6} more` : ''}.`);
  return 1;
}

/** What progress.json keeps of what a recording found. */
const keptOf = result => ({
  frames: result.frames,
  matched: result.matched,
  differs: result.differs,
  ...(result.soundDiffers.length ? { soundDiffers: result.soundDiffers } : {}),
  ...(result.onlyInOriginal ? { onlyInOriginal: result.onlyInOriginal } : {}),
  ...(result.neverInPlay.length ? { neverInPlay: result.neverInPlay } : {}),
  ...(result.shows ? { shows: result.shows } : {}),
  ...(result.reached ? { reached: result.reached } : {}),
  ...(result.saves ? { saves: result.saves } : {}),
  functions: result.functions,
});

// what `make` gives, made only once it's asked for, and once
const once = make => {
  let made = null;
  return () => (made ??= { it: make() }).it;
};

// the lines that compare a play with what progress.json had before it, which say nothing once it has the play's
const SINCE_LAST_PROVEN = /^ {2}(?:Differs where it matched|Matches where it differed) when last proven: /;

/**
 * What a kept play (lib/played-before.mjs) says for this folder's proof, or null when the recording has to play here
 * after all: progress.json has another result of it, or this step changed something in it and this folder doesn't have
 * the clip that shows it. What this step changed is worked out again, as main can have moved since. A recording it
 * changed nothing in leaves here what a play of it does, its report with no clip.
 */
function foundAgain(game, recording, { found, change, clip, files }, row, main) {
  if (JSON.stringify(keptOf(found)) !== JSON.stringify(row)) return null;
  const { name, frames } = recording, out = resultFolder(game, name), file = join(out, 'report.json'), base = main?.base ?? null;
  const parts = readParts(game).filter(p => p.recording === name && Array.isArray(p.frames) && p.frames.length === 2 && p.frames.every(Number.isInteger));
  const ran = change?.ran ? new Map(change.ran) : null;
  const changed = change && firstChanged({ main, name, file: relative(REPO, recording.file).replaceAll('\\', '/'), text: readFileSync(recording.file, 'utf8'), frames, ran: ran && (frame => ran.get(frame)), differs: change.differs, sound: change.sound, picture: change.picture, parts });
  const here = existsSync(file) ? readFileSync(file, 'utf8') : null, kept = files['report.json'] ?? null;
  // what's in the folder is that play's own, made against the main there is now
  const own = here === kept && (kept === null || JSON.parse(kept).clip.base === base);
  if (changed) return own && kept !== null && existsSync(join(out, 'clip.mp4')) ? { ...found, changed: true } : null;
  if (own && (kept === null || !JSON.parse(kept).clip.changed)) return { ...found, changed: false };
  let report = null;
  if (kept !== null) {
    const was = JSON.parse(kept), none = { bytes: 0, bitrate: 0 };
    report = `${JSON.stringify({
      ...was,
      ...(was.sinceLastProven ? { sinceLastProven: { differs: [], firstDifference: null, matches: [] } } : {}),
      clip: { ...was.clip, from: clip[0], to: clip[1], frames: 0, seconds: 0, apart: 0, differing: 0, oneColour: 0, same: 0, changed: null, newFrames: 0, base, bytes: 0, ...(was.clip.dreamport ? { bitrate: 0, dreamport: none } : {}) },
    }, null, 2)}\n`;
  }
  if (here !== report) {
    rmSync(out, { recursive: true, force: true });
    mkdirSync(out, { recursive: true });
    if (report !== null) writeFileSync(file, report);
    if (files['registers.json']) writeFileSync(join(out, 'registers.json'), files['registers.json']);
  }
  return { ...found, changed: false };
}

// of the recordings kept plays stand for, by their places, the one that plays all the same on a build of the game nothing
// has played on: one of the shorter half, and another from one build to the next
function oneToCheck(places, recordings, module) {
  const length = ({ frames, players = 1 }) => frames * players;
  const short = places.sort((a, b) => length(recordings[a]) - length(recordings[b]) || a - b).slice(0, Math.ceil(places.length / 2));
  return short[createHash('sha1').update(readFileSync(module)).digest().readUInt32LE(0) % short.length];
}

// what a recording's second play says of it, for its result to be kept with (lib/follow.mjs), or null when that play
// didn't come out as the proof's did, or hasn't a mark for each of the game's functions, and so says nothing of it
function toldBy(followed, functions, { change, clip, ...play }) {
  const same = followed && followed.marks === functions && Object.entries(seenIn(play)).every(([what, seen]) => JSON.stringify(followed[what]) === JSON.stringify(seen));
  return same ? { ran: followed.ran, paths: followed.paths, stopped: play.stopped ?? null, change, clip } : null;
}

/**
 * The lines that sum up the recordings a whole game's proof found as when last proven, with nothing this step changed
 * in them: `found` holds each one's { name, frames, matched, differs }, in order, of `all` recordings played.
 */
export function summed(found, all) {
  const same = found.filter(r => r.matched === r.frames), differing = found.filter(r => r.matched < r.frames);
  return [
    `\n${found.length} of ${all} recordings came out as when last proven, and this step changed nothing in them. --all prints each one in full.`,
    ...(same.length ? [`  Every frame the same, ${same.length}: ${same.map(r => r.name).join(', ')}.`] : []),
    ...(differing.length ? [`  Differing from the same frame as before, ${differing.length}: ${differing.map(r => `${r.name} from ${r.differs[0]?.[0] ?? r.matched}`).join(', ')}.`] : []),
  ];
}

/**
 * What prove says of a recording that matches on every frame while no part names it, in a game whose parts don't all
 * have a recording yet: one made for a foundation may play a whole part by now, which counts only once parts.json
 * names it. `parts` is the game's, as parts.json lists them. Null when a part names the recording or every part has one.
 */
export function partsItCouldProve(name, parts) {
  if (parts.some(part => part.recording === name)) return null;
  const waiting = parts.filter(part => !part.recording).map(part => part.name);
  if (!waiting.length) return null;
  const shown = `${waiting.slice(0, 4).join(', ')}${waiting.length > 4 ? `, and ${waiting.length - 4} more` : ''}`;
  return `No part names this recording, and ${waiting.length === 1 ? 'one of the game\'s parts has' : `${waiting.length} of the game's parts have`} no recording yet: ${shown}. `
    + 'If it plays one of them whole, from its first frame to its last, the part counts as proven once parts.json names this recording and those frames: npm run dp -- help proving a part.';
}

/**
 * What plays recordings one after another, one at a time: it reads what they all need once, serves the repository to their pages, and
 * `play(name, page, { log, say })` resolves to what the recording called `name` found, as `run` keeps it, with
 * `wrong`, how many things its name says that the original doesn't show. `log` takes each line it has to say, and
 * `say` what it's doing now. With `marked`, the game's build that marks its functions, each recording plays a second
 * time beside its proof, unless `follow` is false, and its `told` is what that says of it, or null (toldBy). `close()`
 * ends it.
 */
async function laneFor({ game, quick, paced, computer = false, program = null, quickly = null, marked = null, asked, askedState, time = null, before, prepared = false, skipUnchangedClips = false }) {
  const original = readOriginal(game);
  // what main's proof had, which tells the frames this step changed, where each clip starts (lib/clips.mjs)
  const main = quick ? null : mainProof(game);
  const kinds = kindsOf(original, `games/${versionOf(game).game}/proof/original.json`);
  const reference = await referenceOf(original), copy = copyWith(original.sha1).path, codeMap = readCodeMap(game), parts = readParts(game);
  // what a disc's console needs read before its bytes are given at once (lib/proof-files.mjs)
  if (!prepared) await prepareCopy(copy, original.console);
  // the work memory a game that keeps it at the console's addresses asks to have compared (lib/memory.mjs)
  const memory = workMemoryOf(original, `games/${versionOf(game).game}/proof/original.json`);
  if (memory && reference.seesMemory !== true) throw new Error(`${reference.machine.name}'s emulator can't have its work memory compared yet, which this game asks for (original.json).`);
  // what the game says of its original, for the parts that name what they reach (src/lib/reaches.mjs)
  const route = parts.some(part => part.reaches !== undefined) ? readRoute(game, reference.KEY) : null;
  const server = computer ? null : await serveRepository();
  if (quickly) serveQuickly(server, quickly, copy);
  // how the frames, the sound and the buttons of the game's console are taken
  const ways = { keysLate: original.keysAfterVBlank === true, drawLists: (original.provenBy ?? reference.machine.provenBy) === 'draw lists', soundLists: (original.soundBy ?? reference.machine.soundBy) === 'sound lists' };
  const follower = marked ? await openFollower({ game, copy, module: marked.module, reference, memory, ...ways }) : null;
  return {
    close: () => Promise.all([server?.close(), follower?.close()]),
    async play(name, page, { log, say, file = null, follow = true }) {
      // a player's report is played from its own file, on this computer (reports.mjs)
      const [recording] = file ? [{ name, file, ...readRecording(file) }] : readRecordings(game, [name]);
      const own = parts.filter(p => p.recording === name && Array.isArray(p.frames) && p.frames.length === 2 && p.frames.every(Number.isInteger));
      try {
        if (recording.players && own.some(part => part.reaches !== undefined)) throw new Error('A recording that links several consoles can\'t prove a part that names what it reaches yet, as only one console\'s memory is read.');
        if (recording.players && memory) log(`\n${name} links several consoles, whose work memory isn't compared yet: only its pictures and sound are.`);
        // one that couldn't play says nothing of the proof, which goes on
        const follows = follow && follower?.play(recording, page.port).catch(() => null);
        const { seen, ...result } = recording.players ? await proveLinked({ page, game, recording, copy, server, main, quick, asked, codeMap: reference.seesInstructions === true ? codeMap : null, keysLate: ways.keysLate, log, say })
          : await prove({ page, computer, program, quickly, reference, game, recording, copy, server, codeMap, main, before: before[name], asked, askedState, parts: own, couldProve: partsItCouldProve(name, parts), kinds, route, memory, ...ways, paced, quick, time, skipUnchangedClips, log, say });
        // what the original shows is checked however the frames compare, and a linked recording, played by more than one
        // console, isn't read
        const wrong = showsProblems(name, result.shows, recording.players ? [] : kinds);
        for (const problem of wrong) log(`  ${problem}`);
        return { ...result, wrong: wrong.length, ...(follows ? { told: toldBy(await follows, marked.functions, seen) } : {}) };
      } catch (error) {
        // which recording it was, as several may be playing
        throw error.message.startsWith(`${name}:`) ? error : new Error(`${name}: ${error.message}`, { cause: error });
      }
    },
  };
}

// the frames --stills or --state names: numbers and stretches, such as 249,250 or 900-905
function framesIn(text, flag, limit) {
  const frames = new Set();
  for (const part of (text ?? '').split(',')) {
    const [, a, b = a] = /^(\d+)(?:-(\d+))?$/.exec(part.trim()) ?? [];
    if (a === undefined || +b < +a) throw new Error(`${flag} takes frames, such as 249,250 or 900-905.`);
    for (let f = +a; f <= +b && frames.size <= limit; f++) frames.add(f);
  }
  if (frames.size > limit) throw new Error(`${flag} takes up to ${limit} frames at a time.`);
  return [...frames].sort((x, y) => x - y);
}

// a colour of the console's, as people write one
const colourName = c => {
  if (c === 0) return 'black';
  if (c === 0x7FFF) return 'white';
  return '#' + [c & 31, c >> 5 & 31, c >> 10 & 31].map(v => (v << 3 | v >> 2).toString(16).padStart(2, '0')).join('');
};

// the frames in a list of stretches, [[first, last], …]
const inStretches = stretches => {
  const frames = new Set();
  for (const [a, b] of stretches ?? []) for (let f = a; f <= b; f++) frames.add(f);
  return frames;
};
const stretchesOf = frames => {
  const stretches = [];
  for (const f of frames) {
    const last = stretches.at(-1);
    if (last && last[1] === f - 1) last[1] = f;
    else stretches.push([f, f]);
  }
  return stretches;
};
const listed = stretches => stretches.slice(0, 8).map(([a, b]) => (a === b ? `${a}` : `${a} to ${b}`)).join(', ')
  + (stretches.length > 8 ? `, and ${stretches.length - 8} more stretches` : '');

async function pageRunner(page, server, machine, { CLIP_RATE, CLIP_TARGET, CLIP_LIMIT }) {
  const buttons = await page.evaluate('dreamportsProof.buttons');
  return {
    buttons,
    get errors() { return page.errors; },
    wantStates: frames => page.evaluate(`__proof.wantStates(${JSON.stringify(frames)})`),
    heard: () => page.evaluate('__proof.heard'),
    async run(from, held, expected, stopsFrom, after, expectedMemory) {
      const played = await page.evaluate(`__proof.run(${from}, ${JSON.stringify(held)}, ${JSON.stringify(expected)}, ${stopsFrom}, ${JSON.stringify(after)}, ${JSON.stringify(expectedMemory)})`);
      return { ...played, saves: (played.saves ?? []).map(({ frame, bytes }) => ({ frame, bytes: Buffer.from(bytes, 'base64') })) };
    },
    keep: frames => page.evaluate(`__proof.keep(${JSON.stringify(frames)})`),
    soundDiffers: frames => page.evaluate(`__proof.soundDiffers(${JSON.stringify(frames)})`),
    async originals(kept, pictures) {
      if (!kept.length) return;
      server.serve('/proof/originals', Buffer.concat(kept.map(f => {
        const picture = pictures.get(f);
        return Buffer.from(picture.buffer, picture.byteOffset, picture.byteLength);
      })));
      await page.evaluate(`__proof.originals(${JSON.stringify(kept)}, '/proof/originals')`);
      server.serve('/proof/originals', null);
    },
    async still(frame, difference, alone = false) {
      const s = await page.evaluate(`__proof.still(${frame}, ${difference}, ${alone})`);
      return { png: Buffer.from(s.png, 'base64'), pixels: s.pixels, box: s.box };
    },
    drawList: () => page.evaluate('__proof.drawList()'),
    async state(frame) {
      const ours = await page.evaluate(`__proof.state(${frame})`);
      return ours === null ? null : Buffer.from(ours, 'base64');
    },
    async memory() {
      const ours = await page.evaluate('__proof.memory()');
      return ours ? { frame: ours.frame, bytes: Buffer.from(ours.bytes, 'base64') } : null;
    },
    apart: frames => page.evaluate(`__proof.apart(${JSON.stringify(frames)})`),
    plainness: frames => page.evaluate(`__proof.plainness(${JSON.stringify(frames)})`),
    async encodeClip(clipFrames, { alone, maxRate, target, limit }) {
      const length = clipFrames.length * machine.frame[0] / machine.frame[1];
      let bitrate = Math.round(Math.min(maxRate, target * 8 / length) / (alone ? 2 : 1)), file;
      for (let tries = 0; tries < 5; tries++) {
        // the encoder's mode for screens has a size it won't go under, whatever the rate, so the last tries leave it
        const video = await page.evaluate(`__proof.video(${JSON.stringify(clipFrames)}, { bitrate: ${bitrate}, alone: ${alone}, screen: ${tries < 2} })`);
        file = mp4({
          width: video.width, height: video.height, description: Buffer.from(video.description, 'base64'),
          frames: video.frames.map(f => ({ key: f.key, data: Buffer.from(f.data, 'base64') })),
          timescale: machine.frame[1], duration: machine.frame[0],
        });
        if (file.length <= limit) break;
        bitrate = Math.round(bitrate * target / file.length);
      }
      return { file, bitrate };
    },
  };
}

async function prove({ page, computer = false, program = null, quickly = null, reference, game, recording, copy, server, codeMap, main, before, asked, askedState, parts, couldProve, kinds, route, memory, keysLate, drawLists, soundLists, paced, quick, time = null, skipUnchangedClips = false, log, say }) {
  const { name, frames } = recording;
  const { machine, KEY, runOriginal } = reference;
  const out = resultFolder(game, name);
  if (!quick) rmSync(out, { recursive: true, force: true });
  mkdirSync(out, { recursive: true });
  // which of the original's frames is each of the Dreamport's: the same, but for the frames only the original has
  const { held, originalOf, originalHeld, sets } = originalPlay(recording, { keysLate });
  // the asked frame's instructions, as the original ran them and as the Dreamport's clock was told them: the original's
  // frame that's the Dreamport's, and the clock's, one on from the Dreamport's, whose picture shows the frame's work
  if (time !== null) {
    if (time >= frames) throw new Error(`${name} has ${frames} frames, and --time asks for frame ${time}.`);
    process.env.DP_TIME = `${originalOf[time] + 1} ${join(out, 'time-original.bin')}`;
    process.env.DP_TIME_CLOCK = `${time + 1} ${join(out, 'time-clock.bin')}`;
    for (const file of ['time-original.bin', 'time-clock.bin']) rmSync(join(out, file), { force: true });
  }
  // a player's report starts from the saves it carries (docs/REPORTS.md): the Dreamport from each, by its key, and
  // the original from the one that is a cartridge's save memory, where the program that plays it can take one
  const startSaves = startSavesOf(recording);
  const cartridgeSaves = Object.values(startSaves ?? {}).filter(save => reference.startsFromSave === true && reference.isSaveMemory(save.bytes.length));
  const startSave = cartridgeSaves.length === 1 ? cartridgeSaves[0].file : undefined;
  if (startSaves && !startSave) log(`\n${name} starts from a save that isn't its cartridge's save memory, or on a console whose original can't be given one yet: only the Dreamport starts from it, so the two may differ from where the game first reads it.`);
  // a player's session saved from the settings holds no save (kit/gba/session.js): one that began from a save plays
  // differently from the frame the game first read it
  if (recording.keptSave && !startSaves) log(`\n${name} is a player's session that began from a game with a save it doesn't carry: the original starts with nothing saved, so it may differ from where the game first reads its save.`);
  const onlyInOriginal = originalHeld.length - frames;

  say('starting the Dreamport and playing the original…');
  let runner = null, first = null, soundOpen = false;
  try {
    const query = `?proof${recording.start ? `&${recording.start}` : ''}`;
    const startRunner = async () => {
      if (computer) {
        return openNativeRunner({ program, copy, start: query, startSave, machine, keyMap: machine.id === 'gba' ? KEY : null, usesVblankKeys: machine.id === 'gba' && givesNextKeys(game), quick: quick && !asked.length, asked, drawLists, soundLists, memory });
      }
      if (quickly) await openQuickly(page, server, game, { query });
      else await openDreamport(page, server, game, copy, { built: true, query, saves: startSaves && Object.fromEntries(Object.entries(startSaves).map(([key, save]) => [key, save.bytes])) });
      await page.evaluate(`window.__makeFilter = ${makeFilter}; window.__makeMemoryHash = ${makeMemoryHash}`);
      await page.evaluate(`window.__quick = ${quick && !asked.length}; window.__paced = ${paced}; window.__drawLists = ${!!drawLists}; window.__soundLists = ${!!soundLists}; window.__memory = ${JSON.stringify(memory)}; window.__console = ${JSON.stringify({ id: machine.id, screen: machine.screen, frame: machine.frame, sound: machine.sound })};`);
      await page.evaluate(IN_PAGE);
      return pageRunner(page, server, machine, { CLIP_RATE, CLIP_TARGET, CLIP_LIMIT });
    };
    const masks = originalHeld.map(list => list.reduce((mask, b) => mask | (KEY[b] ?? 0), 0));
    // a game that reads its buttons just after the V-blank, rather than before it, reads each frame's in the
    // frame the tools count as the next one, so the original gets them a frame later (original.json)
    if (keysLate) masks.unshift(0);

    // the original: every frame's picture shows what the frame before worked out, so one more frame than the
    // buttons, and the Dreamport's frame f is the original's frame originalOf[f] + 1. Its sound lines up the same way
    const cartridge = cartridgeOf(copy, machine.id);
    const functions = !quick && codeMap ? watchesOf(codeMap, cartridge) : [];
    // what its parts say they reach, read as each of the recording's frames ends (src/lib/reaches.mjs), and what it
    // holds of each kind original.json lists under `shows`, such as who is playing, as its last frame ends
    const aims = goalsNamed(parts, route, `games/${versionOf(game).game}/proof/`);
    const reads = [
      ...Array.from(originalOf, at => aims.values.map(({ address, bytes }) => ({ frame: at + (keysLate ? 1 : 0), address, bytes }))).flat(),
      ...kinds.map(({ address, bytes }) => ({ frame: originalHeld.length, address, bytes })),
    ];
    // its pictures that are sure to be wanted come from this run too, so the original isn't played again for them:
    // the stills, and the clip a recording shows when the step changed nothing in it, its own or its last five seconds
    const clipAt = recording.clip && !quick ? [recording.clip.at, recording.clip.at + recording.clip.frames - 1] : null;
    // the stills asked for, and each part's first and last frames with the one before and the one after
    const boundaries = parts.flatMap(({ frames: [a, b] }) => [a - 1, a, b, b + 1]);
    const stills = [...new Set([...asked, ...(quick ? [] : boundaries)])].filter(f => f >= 0 && f < frames).sort((a, b) => a - b);
    const sure = new Set(stills);
    if (!quick && !skipUnchangedClips) for (let [f, last] = clipAt ?? clipWindow({ frames, changed: null, firstDifference: -1 }); f <= last && f < frames; f++) if (f >= 0) sure.add(f);
    // with a code map, every instruction that ran and each way every branch went, where the program says them
    const seesPlayed = !quick && !!codeMap && reference.seesInstructions === true;
    // Overlap booting the Dreamport (browser/native) with running the original emulator.
    const [startedRunner, startedOriginal] = await Promise.all([
      startRunner(),
      runOriginal({ copy, startSave, frames: originalHeld.length + 1, buttons: masks, functions, played: seesPlayed, registers: seesPlayed && reference.seesEntries === true, saves: !quick && reference.seesSaves === true, sound: true, sets, reads, draws: !!drawLists, soundLists: !!soundLists, memory: memory ? { spec: memorySpec(memory) } : null, pictures: [...sure].sort((a, b) => a - b).map(f => originalOf[f] + 1) }),
    ]);
    runner = startedRunner;
    first = startedOriginal;
    soundOpen = true;
    const named = buttonNames(runner.buttons, held, { machine, KEY });
    const ownButtons = [...new Set(held.flat())].filter(b => !(b in KEY));
    if (ownButtons.length) log(`\n${name}: holds ${ownButtons.join(', ')}, which only the Dreamport has, so the frames after can't match the original.`);
    if (reads.length && first.outside.reads?.length !== reads.length) throw new Error("The program that runs the original read nothing of its memory: npm run dp -- setup builds it again.");
    const showing = kinds.length ? shownOf(kinds, first.outside.reads.slice(reads.length - kinds.length)) : null;
    // the frames over which each goal held, and the parts whose goal doesn't come true within their own
    const goalsHeld = aims.goals.length ? heldOver(aims, first.outside.reads, frames, route) : null;
    for (const [goal, stretches] of Object.entries(goalsHeld ?? {})) {
      if (stretches.length > GOAL_STRETCHES) throw new Error(`The goal "${goal}" comes and goes ${stretches.length} times in this recording, which is no goal: one holds from when the game gets there.`);
    }
    const unreached = parts.filter(part => part.reaches !== undefined && reachedAt(goalsHeld[part.reaches], part.frames) === null)
      .map(part => ({ name: part.name, goal: part.reaches, frames: part.frames, why: whyUnreached(part.reaches, goalsHeld[part.reaches], part.frames) }));
    checkSizes(first.outside.sizes, machine, Array.from(originalOf, g => g + 1), (_, frame) => frame);
    // what a frame is compared by: its picture, or for a game proven by draw lists, as a 3D game is, what it gave the
    // console's graphics chip that frame (docs/STANDARD.md), which stands where the picture's hash does from here on
    if (drawLists && !first.draws) throw new Error(`${machine.name}'s emulator keeps no draw lists, which this game is proven by (original.json).`);
    const compared = drawLists ? first.draws.hashes : first.hashes;
    const expected = Array.from(originalOf, g => compared[g + 1]);
    // the work memory as each of those frames left it, by its hash, which the Dreamport's has to be after the same frame
    const expectedMemory = memory ? Array.from(originalOf, g => first.memory.hashes[g + 1]) : null;
    // where this step's change starts, as main's proof tells it, for the clip to start a second before (lib/clips.mjs):
    // a guess now, from main alone, and known once the Dreamport has played
    const recordingText = readFileSync(recording.file, 'utf8'), recordingFile = relative(REPO, recording.file).replaceAll('\\', '/');
    // (a frame's list comes as a Uint32Array, whose own map would turn the addresses back into numbers)
    const ranAt = codeMap && first.ran ? f => Array.from(first.ran[originalOf[f]] ?? [], i => codeMap.functions[i].key) : null;
    const changeOf = (differs, sound = null, picture = null) => firstChanged({ main, name, file: recordingFile, text: recordingText, frames, ran: ranAt, differs, sound, picture, parts });
    const guessed = quick ? null : changeOf(null);
    // a frame's sound, by the loudness of its pitches, or for a game proven by sound lists, as a PlayStation 2's is,
    // what it gave its sound chip and every sample the chip mixed (lib/sound.mjs)
    if (soundLists && !first.soundLists) throw new Error(`${machine.name}'s emulator keeps no sound lists, which this game's sound is proven by.`);
    const compareSound = soundLists ? soundListsOf(first.soundLists) : soundOf(first.sound, machine, { ahead: BATCH }), heardOf = Array.from(originalOf, g => g + 1);
    // the frames next to a stretch only the original has, whose sound isn't compared: the original's runs into or out
    // of the screen the Dreamport skips
    const unheard = new Set(recording.onlyInOriginal.flatMap(({ at }) => Array.from({ length: 2 * NEAR }, (_, i) => at - NEAR + i)).filter(f => f >= 0 && f < frames));

    // the Dreamport, a batch of frames at a time, keeping the pictures the results show: the clip's, and the
    // first frame that differs, with the first that differs where it matched when last proven
    const wasDifferent = !quick && before?.frames === frames ? inStretches(before.differs) : null;
    const wanted = new Set();
    const planned = clipAt ?? (guessed ? clipWindow({ frames, changed: guessed, firstDifference: -1 }) : null);
    if (planned) for (let f = planned[0]; f <= planned[1]; f++) wanted.add(f);
    if (clipAt && !quick && guessed) {
      const fallback = clipWindow({ frames, changed: guessed, firstDifference: -1 });
      for (let f = fallback[0]; f <= fallback[1]; f++) wanted.add(f);
    }
    for (const f of stills) wanted.add(f);
    // --quick goes on no further than the first difference and what's asked for
    const lastAsked = Math.max(-1, ...asked, ...askedState);
    // each frame's picture hash, and how its sound differs, or null when it's the same
    const hashes = [], heard = [], sounds = [], keptFrames = new Set(), neverInPlay = [], ownSizes = [], ownSaves = [], ownMemory = [];
    const memoryDiffers = f => memory !== null && ownMemory[f] !== expectedMemory[f];
    const differs = f => hashes[f] !== expected[f] || sounds[f] !== null || memoryDiffers(f);
    let firstDifference = -1, firstNew = -1, firstPicture = -1, stopped = null;
    // the frames whose state to compare: those asked for, and the first picture that differs
    const stateFrames = new Set(askedState);
    await runner.wantStates(askedState);
    const started = Date.now();
    for (let from = 0; from < frames && !(quick && firstDifference >= 0 && from > lastAsked); from += BATCH) {
      const count = Math.min(BATCH, frames - from);
      say(`frame ${from + count} of ${frames}`);
      const batch = held.slice(from, from + count).map(list => list.map(b => named.get(b)));
      const after = from + count < frames ? held[from + count].map(b => named.get(b)) : null;
      const playing = runner.run(from, batch, expected.slice(from, from + count), quick ? lastAsked : Infinity, after, expectedMemory?.slice(from, from + count) ?? null);
      if (compareSound.ahead) {
        // while they play, the original's sound is gone through for them, which takes as long as a sixth of the play.
        // What stops the play is thrown where it's waited for, once the frames have been asked for
        playing.catch(() => {});
        await new Promise(resolve => setImmediate(resolve));
        compareSound.ahead(heardOf, sounds.length, from + count - 1);
      }
      const played = await playing;
      hashes.push(...played.hashes);
      ownMemory.push(...played.memory);
      heard.push(...played.sound);
      neverInPlay.push(...played.neverInPlay);
      for (const save of played.saves ?? []) ownSaves.push(save);
      ownSizes.push(...played.sizes);
      if (played.stopped) stopped = { frame: hashes.length, error: played.stopped };
      // a frame's sound is measured with the frame after it, so the batch's last waits for the next batch, unless it's the last
      const known = from + count === frames || played.hashes.length < count ? hashes.length : from + count - 1;
      for (let f = sounds.length; f < known; f++) sounds.push(unheard.has(f) ? null : compareSound(heard, heardOf, f));
      for (let f = Math.max(0, from - 1); f < known; f++) {
        // a sound that differs first doesn't hide the first picture that does
        if (firstPicture < 0 && hashes[f] !== expected[f]) {
          firstPicture = f;
          wanted.add(f);
          stateFrames.add(f);
        }
        if (!differs(f)) continue;
        if (firstDifference < 0) {
          firstDifference = f;
          wanted.add(f);
          // without a clip in the recording, or when a difference comes before a named clip, keep the fallback clip's frames
          if ((!clipAt || f < clipAt[0]) && !quick) for (let g = Math.max(0, f - 240); g < Math.min(frames, f + 60); g++) wanted.add(g);
        }
        if (firstNew < 0 && wasDifferent && !wasDifferent.has(f)) {
          firstNew = f;
          wanted.add(f);
        }
      }
      const keep = [...wanted].filter(f => f < known && !keptFrames.has(f));
      for (const f of await runner.keep(keep)) keptFrames.add(f);
      if (stopped) break;
    }
    // a game that stopped drew nothing more: the frame it stopped at and every one after differ
    const reached = hashes.length;
    // the clip the recording names, unless the game stopped before it and drew none of it
    const clipNamed = clipAt && clipAt[0] < reached ? clipAt : null;
    if (stopped) {
      for (let f = reached; f < frames; f++) {
        hashes.push(null);
        sounds.push(null);
        if (memory) ownMemory.push(null);
      }
      if (firstPicture < 0) firstPicture = stopped.frame;
      if (firstDifference < 0) {
        firstDifference = stopped.frame;
        // the clip shows the five seconds before it, as the game drew nothing more
        if (!clipNamed && !quick) {
          const before = [];
          for (let f = Math.max(0, reached - CLIP_FRAMES); f < reached; f++) before.push(f);
          for (const f of await runner.keep(before)) keptFrames.add(f);
        }
      }
      if (firstNew < 0 && wasDifferent && !wasDifferent.has(stopped.frame)) firstNew = stopped.frame;
    }
    const seconds = (Date.now() - started) / 1000;

    // what matched, picture and sound, and the functions that ran in those frames
    let matched = 0;
    const proven = new Set(), different = [], soundDifferent = [], pictureDifferent = [], memoryDifferent = [];
    const matchedInOriginal = new Uint8Array(originalHeld.length + 1);
    for (let frame = 0; frame < hashes.length; frame++) {
      if (sounds[frame]) soundDifferent.push(frame);
      if (hashes[frame] !== expected[frame]) pictureDifferent.push(frame);
      if (memoryDiffers(frame)) memoryDifferent.push(frame);
      if (differs(frame)) {
        different.push(frame);
        continue;
      }
      matched++;
      matchedInOriginal[originalOf[frame]] = 1;
      for (const f of first.ran[originalOf[frame]]) proven.add(f);
    }
    // what the game saved, next to what the original's cartridge holds after each of its writes (lib/saves.mjs)
    // a write the original made before the Dreamport's first frame, on its way to a start point, isn't the Dreamport's to
    // make, and then neither is one the Dreamport made as it started, before that frame
    const theirSaves = first.saves ? fromFrame(first.saves, originalOf[0]) : null;
    // a PlayStation 2's memory cards are compared file by file (kit/ps2/card.js)
    const ownChanges = theirSaves?.before ? ownSaves.filter(change => change.frame >= 0) : ownSaves;
    const saved = !first.saves ? null : machine.id === 'ps2' ? compareCardSaves(theirSaves.changes, ownChanges) : compareSaves(theirSaves.changes, ownChanges, readLeftover(game));
    // what of the original's code ran in those frames, for gameplay proven, with the code the game made in memory
    let played = null, outsideMap = null, startedInPart = null;
    if (seesPlayed) {
      const made = new Map(first.played.made.filter(m => codeMap.functions[m.index]?.bytes).map(m => [m.index, m.bytes]));
      const find = finderOf(codeMap, cartridge, made, first.played.modules);
      played = { set: playedIn(first.played.records, matchedInOriginal, layoutOf(codeMap), find), made: [...made], used: contentIn(first.played.content, matchedInOriginal, cellsOf(codeMap, cartridge)) };
      // on the PlayStation 2 the program that plays the original is given the boot program's functions alone, so what
      // ran outside the whole code map is counted here, from what ran
      if (machine.id === 'ps2') outsideMap = outsideIn(first.played.records, find);
      // on the PlayStation 2 a function of another program, or a vector unit's program, is found running from what
      // ran where its bytes are, as it's at an address of its own that the program playing the original isn't given
      if (machine.id === 'ps2') {
        const places = new Map(codeMap.functions.map((f, index) => [f.key, index]));
        for (const key of startedIn(played.set, codeMap)) proven.add(places.get(key));
        startedInPart = inPart => startedIn(playedIn(first.played.records, inPart, layoutOf(codeMap), find), codeMap);
      }
    }
    // what the original ran in each part's frames, whether or not they matched: the part's functions, for a version
    // whose tasks are its parts (lib/part-functions.mjs)
    const partsRan = quick || !codeMap || !first.ran || !saysFunctions(reference) ? [] : parts.map(({ name: part, frames: [a, b] }) => {
      const inPart = new Uint8Array(originalHeld.length + 1), ran = new Set();
      // a frame is compared with the picture of what the original's frame worked out and with its work memory a frame
      // further on (expectedMemory), so it matches only once what the original ran in the frame after has run too
      for (let frame = Math.max(0, a); frame <= b && frame < frames; frame++) {
        for (const at of [originalOf[frame], originalOf[frame] + 1]) {
          if (at >= inPart.length) continue;
          inPart[at] = 1;
          for (const f of first.ran[at] ?? []) ran.add(codeMap.functions[f].key);
        }
      }
      if (startedInPart) for (const key of startedInPart(inPart)) ran.add(key);
      return [part, [...ran].sort()];
    });
    const differing = stretchesOf(different), soundDiffers = stretchesOf(soundDifferent);
    // the frames the game says no player could ever see, which fail however they compare: { from, to, why }
    const neverSeen = [];
    for (const { frame, why } of neverInPlay) {
      const last = neverSeen.at(-1);
      if (last?.why === why && last.to === frame - 1) last.to = frame;
      else neverSeen.push({ from: frame, to: frame, why });
    }
    const madeSound = await runner.heard();
    // where the original's screen is one colour, as it is between one screen and the next: { from, to, colour }
    const plain = [];
    for (let frame = 0; frame < frames; frame++) {
      const colour = first.plain[originalOf[frame] + 1], last = plain.at(-1);
      if (colour < 0) continue;
      if (last?.to === frame - 1 && last.value === colour) last.to = frame;
      else plain.push({ from: frame, to: frame, value: colour });
    }
    const oneColour = plain.map(({ from, to, value }) => ({ from, to, colour: colourName(value) }));
    // each part this recording proves, as the site will count it (src/lib/entries.mjs)
    const partsFound = parts.map(({ name: part, frames: [a, b] }) => {
      const first = different.find(f => f >= a && f <= b);
      const gap = recording.onlyInOriginal.find(g => g.at > a && g.at <= b);
      const never = neverSeen.find(({ from, to }) => from <= b && to >= a);
      const short = unreached.find(each => each.name === part);
      return {
        name: part, frames: [a, b], proven: b < frames && first === undefined && !gap && !never && !short, fromStart: fromStartPoint(recording, a),
        ...(short ? { unreached: short.goal } : {}),
        ...(b >= frames ? { past: frames - 1 } : {}),
        ...(first !== undefined ? { differs: first, ...(hashes[first] !== expected[first] ? {} : sounds[first] ? { soundOnly: true } : { memoryOnly: true }) } : {}),
        ...(gap ? { gap: gap.at } : {}),
        ...(never ? { neverInPlay: never.from } : {}),
      };
    });
    const newly = wasDifferent ? stretchesOf(different.filter(f => !wasDifferent.has(f))) : [];
    const fixed = wasDifferent ? stretchesOf([...wasDifferent].filter(f => f < frames && !differs(f)).sort((a, b) => a - b)) : [];

    // the clip: the recording's, or five seconds from a second before what this step changed, ending before the first
    // frame that differs, or else the last five seconds (lib/clips.mjs)
    const changed = quick ? null : changeOf(differing, soundDiffers, stretchesOf(pictureDifferent));
    const encodeClips = !quick && (Boolean(changed) || !skipUnchangedClips);
    let clip = clipNamed ?? clipWindow({ frames, changed, firstDifference });
    const keepClip = async () => {
      if (!encodeClips || clipNamed) return;
      const wantedNow = [];
      for (let f = clip[0]; f <= clip[1]; f++) if (!keptFrames.has(f)) wantedNow.push(f);
      for (const f of await runner.keep(wantedNow)) keptFrames.add(f);
    };
    await keepClip();
    // all of the clip that's kept: a console with a large screen keeps fewer pictures
    const clipFrames = [];
    const clipKept = () => { clipFrames.length = 0; if (encodeClips) for (let f = clip[0]; f <= clip[1]; f++) if (keptFrames.has(f)) clipFrames.push(f); };
    clipKept();
    // a change found only once the recording has played, such as a frame that matches now, can be long gone from the
    // pictures the page keeps: the clip then goes where it would with no change
    if (encodeClips && !clipNamed && !clipFrames.length && changed) {
      clip = clipWindow({ frames, changed: null, firstDifference });
      await keepClip();
      clipKept();
    }

    // the original's pictures of those frames, then the stills and the clip, which mark the frames whose sound differs
    say('making the pictures and the clip…');
    await runner.soundDiffers(soundDifferent);
    const kept = [...keptFrames].sort((a, b) => a - b);
    const statesOf = [...stateFrames].filter(f => f < frames).sort((a, b) => a - b);
    // the original again only for what its first run didn't bring, all in one play: the pictures around the first frame
    // that differs, what the console held there, and the bytes of the work memory at the first frame where that differs.
    // It goes only as far as the last frame wanted, as nothing else comes of the rest
    const missing = kept.filter(f => !first.pictures.has(originalOf[f] + 1));
    const statesWanted = statesOf.filter(f => f < reached), memoryWanted = memoryDifferent.filter(f => f < reached).slice(0, 1);
    const wantedOriginal = [...missing, ...statesWanted, ...memoryWanted].map(f => originalOf[f] + 1);
    if (wantedOriginal.length) say('playing the original again to the frames that differ…');
    const shown = !wantedOriginal.length ? null : await runOriginal({
      copy, startSave, frames: Math.max(...wantedOriginal) + 1, buttons: masks, pictures: missing.map(f => originalOf[f] + 1), sets, states: statesWanted.map(f => originalOf[f] + 1),
      ...(memoryWanted.length ? { memory: { spec: memorySpec(memory, originalOf[memoryWanted[0]] + 1) } } : {}),
    });
    // they reach the page as they are, from this computer's own server, with no copies along the way
    if (kept.length) {
      const pictures = new Map(kept.map(f => [f, first.pictures.get(originalOf[f] + 1) ?? shown.pictures.get(originalOf[f] + 1)]));
      await runner.originals(kept, pictures);
      first.pictures.clear();
      shown?.pictures.clear();
    }
    const still = async (frame, file, difference) => {
      // --quick keeps no picture of a frame that differs only by its sound
      if (!keptFrames.has(frame)) return { frame, pixels: 0, box: null };
      const s = await runner.still(frame, difference);
      if (!s) return { frame, pixels: 0, box: null };
      writeFileSync(join(out, file), s.png);
      return { frame, pixels: s.pixels, box: s.box };
    };
    // for a game proven by draw lists, which write of the first frame whose list differs isn't the original's: the
    // original plays to that frame again with its lists written out, and the two are compared thing by thing
    let listApart = null;
    if (drawLists && firstPicture >= 0) {
      const ours = await runner.drawList();
      if (!ours || ours.frame !== firstPicture) listApart = { frame: firstPicture, unknown: 'the Dreamport\'s kit didn\'t keep that frame\'s whole list, as a PlayStation Portable\'s doesn\'t yet and a PlayStation 2\'s doesn\'t when it\'s too long' };
      else {
        say('playing the original to the frame whose draw list differs, with its list written out…');
        const at = originalOf[firstPicture] + 1, dump = join(LOCAL, 'tmp', `draw-lists-${process.pid}-${name}.bin`);
        mkdirSync(join(LOCAL, 'tmp'), { recursive: true });
        try {
          await runOriginal({ copy, startSave, frames: at + 1, buttons: masks, sets, env: { DP_DRAW_DUMP: dump } });
          const theirs = listsIn(readFileSync(dump))[at] ?? [];
          const apart = firstApart(theirs, listsIn(Buffer.from(ours.bytes, 'base64'))[0] ?? []);
          listApart = apart ? { frame: firstPicture, ...apart } : { frame: firstPicture, unknown: 'the two lists written out are the same, though their hashes aren\'t' };
        } finally {
          rmSync(dump, { force: true });
        }
      }
    }
    const difference = firstDifference >= 0 ? await still(firstDifference, 'first-difference.png', true) : null;
    const newDifference = firstNew >= 0 ? await still(firstNew, 'first-new-difference.png', true) : null;
    const pictureDifference = firstPicture >= 0 && firstPicture !== firstDifference ? await still(firstPicture, 'first-picture-difference.png', true) : null;
    if (stills.length) mkdirSync(join(out, 'stills'), { recursive: true });
    const stillsFound = [];
    for (const f of stills.filter(f => f < reached)) stillsFound.push(await still(f, join('stills', `frame-${f}.png`), hashes[f] !== expected[f]));
    // what the console held, in the original and the Dreamport
    const states = [], notDrawn = [];
    for (const frame of statesWanted) {
      const ours = await runner.state(frame);
      if (ours === null) {
        if (machine.id === 'gba' || askedState.includes(frame)) notDrawn.push(frame);
      }
      else states.push({ frame, ...compareState(shown.states.get(originalOf[frame] + 1), ours) });
    }
    // where the work memory first differs: the bytes the original held there, next to those the page kept of the Dreamport's
    let memoryApart = null;
    if (memoryWanted.length) {
      const [frame] = memoryWanted, ours = await runner.memory();
      memoryApart = { frame, ...(ours?.frame === frame && shown.memory.bytes ? compareMemory(memory, shown.memory.bytes, ours.bytes, machine.id) ?? { unknown: true } : { unknown: true }) };
    }
    // where the first frame whose sound differs is furthest from the original's
    const firstSound = soundDifferent.length ? { frame: soundDifferent[0], ...sounds[soundDifferent[0]] } : null;
    if (quick) return finish({});
    // In a whole-game proof, recordings this step didn't change are never shared as clips by `share`; skipping
    // their expensive H.264 video and clip-still encoding avoids minutes of wasted CPU across large games.
    const length = clipFrames.length * machine.frame[0] / machine.frame[1];
    const clipDiffering = clipFrames.filter(f => differs(f)).length;
    let apart = 0, plainFrames = 0, same = 0, file = null, bitrate = 0, own = null;
    if (encodeClips) {
      await still(clipFrames[0], 'clip-start.png', false);
      await still(clipFrames[clipFrames.length >> 1], 'clip-middle.png', false);
      await still(clipFrames.at(-1), 'clip-end.png', false);
      // the clip's frames whose halves are in two different places, those that differ from the original's at all, in
      // picture or sound, and those whose Dreamport is one colour or the same picture as the frame before, which share
      // won't let a pull request show (lib/clips.mjs)
      apart = (await runner.apart(clipFrames)).length;
      ({ oneColour: plainFrames, same } = await runner.plainness(clipFrames));
      const encode = alone => runner.encodeClip(clipFrames, { alone, maxRate: CLIP_RATE, target: CLIP_TARGET, limit: CLIP_LIMIT });
      const encoded = await encode(false);
      file = encoded?.file ?? null;
      bitrate = encoded?.bitrate ?? 0;
      if (file) writeFileSync(join(out, 'clip.mp4'), file);
      // the Dreamport on its own, with nothing of the original, which may go anywhere: share --clip takes it
      own = await encode(true);
      if (own) writeFileSync(join(out, 'dreamport.mp4'), own.file);
      const aloneStill = await runner.still(clipFrames[clipFrames.length >> 1], false, true);
      if (aloneStill) writeFileSync(join(out, 'dreamport.png'), aloneStill.png);
    }

    const outside = first.outside;
    const report = {
      recording: name, recordingFile, recordingSha1: recordingHash(recordingText), frames, matched, ...(stopped ? { stopped } : {}), differs: differing, neverInPlay: neverSeen, firstDifference: difference, ...(pictureDifference ? { firstPictureDifference: pictureDifference } : {}), ...(listApart ? { drawListApart: listApart } : {}), onlyInOriginal, oneColour, parts: partsFound, stills, pixels: stillsFound, states,
      ...(memory ? { memory: { bytes: memoryBytes(memory), differs: stretchesOf(memoryDifferent), firstDifference: memoryApart } } : {}),
      sound: { heard: madeSound, differs: soundDiffers, firstDifference: firstSound, ...(unheard.size ? { notCompared: stretchesOf([...unheard].sort((a, b) => a - b)) } : {}), ...(compareSound.dips.length ? { dips: stretchesOf(compareSound.dips) } : {}) },
      ...(wasDifferent ? { sinceLastProven: { differs: newly, firstDifference: newDifference, matches: fixed } } : {}),
      clip: {
        from: clip[0], to: clip[1], frames: clipFrames.length, seconds: Math.round(length * 100) / 100, apart, differing: clipDiffering, oneColour: plainFrames, same,
        changed, newFrames: newFramesIn(clipFrames, changed), base: main?.base ?? null, bytes: file?.length ?? 0, bitrate, dreamport: { bytes: own?.file.length ?? 0, bitrate: own?.bitrate ?? 0 },
      },
      ...(showing ? { shows: showing } : {}),
      ...(goalsHeld ? { reached: goalsHeld } : {}),
      seconds, errors: runner.errors,
      ...(codeMap ? { functions: proven.size, outsideCodeMap: outside } : {}),
    };
    writeFileSync(join(out, 'report.json'), JSON.stringify(report, null, 2) + '\n');
    // what the processor held as each function started, a few for each, where the program says so (libretro/ran.h):
    // on this computer only, for the function check to try a twin with what play really gave it
    if (first.registers) {
      const held = {};
      for (const { index, a, x, y, s, p, frame } of first.registers) (held[codeMap.functions[index].key] ??= []).push({ a, x, y, s, p, frame });
      writeFileSync(join(out, 'registers.json'), `{\n${Object.entries(held).map(([key, list]) => `  ${JSON.stringify(key)}: ${JSON.stringify(list)}`).join(',\n')}\n}\n`);
    }
    return finish({ file, own, problems: file ? clipProblems(report, recordingText, { base: main?.base ?? null }) : [] });

    function finish({ file, own, problems = [] }) {
    if (soundOpen) {
      first.sound.close();
      soundOpen = false;
    }
    say('');
    const where = relative(REPO, out);
    const at = d => (stopped && d.frame >= stopped.frame ? `frame ${d.frame}, where the Dreamport stopped`
      : d.pixels || hashes[d.frame] !== expected[d.frame]
      ? `frame ${d.frame}: ${d.pixels} pixels${d.box ? `, from ${d.box[0]},${d.box[1]} to ${d.box[2]},${d.box[3]}` : ''}`
      : sounds[d.frame] ? `frame ${d.frame}, by its sound` : `frame ${d.frame}, by its work memory`);
    const andMemory = memory ? `, and the ${memoryBytes(memory).toLocaleString('en-US')} bytes of work memory after each` : '';
    if (firstDifference < 0) log(`${name}: all ${frames} frames the same in both, pictures and sound${andMemory}${onlyInOriginal ? ` (and ${onlyInOriginal} only the original has)` : ''}.`);
    else if (quick) {
      const picture = pictureDifference ? `, and the first picture that differs is ${at(pictureDifference)}` : '';
      log(`${name}: the first of ${frames} frames that differs is ${at(difference)}${picture}.`);
    } else {
      const picture = pictureDifference ? `, and the first picture that differs is ${at(pictureDifference)}` : firstPicture < 0 ? ', and every picture is the same' : '';
      log(`${name}: ${matched} of ${frames} frames the same, pictures and sound${andMemory}. The first that differs is ${at(difference)}${picture}.`);
      log(`  Frames that differ: ${listed(differing)}.`);
    }
    if (listApart?.unknown) log(`  Frame ${listApart.frame}'s draw list differs, and which write can't be said: ${listApart.unknown}.`);
    else if (listApart) {
      const { frame, write, original, dreamport, before, counts } = listApart;
      const lengths = counts.original ? `of the original's ${counts.original.toLocaleString('en-US')} (the Dreamport's has ${counts.dreamport.toLocaleString('en-US')})` : `(the original gave the GS nothing that frame, and the Dreamport ${counts.dreamport.toLocaleString('en-US')} things)`;
      log(`  Frame ${frame}'s draw list first differs at write ${write.toLocaleString('en-US')} ${lengths}:`);
      log(`    the original:  ${original}`);
      log(`    the Dreamport: ${dreamport}`);
      if (before.length) log(`    after the same ${before.length === 1 ? 'write' : `${before.length} writes`}: ${before.join('; ')}`);
    }
    if (memoryApart) {
      log(`  ${memoryApart.unknown ? describeMemory(memoryApart.frame, null) : describeMemory(memoryApart.frame, memoryApart, memoryBytes(memory), machine.id)}`);
      if (memoryDifferent.length > 1) log(`  Frames whose work memory differs: ${listed(stretchesOf(memoryDifferent))}.`);
    }
    if (stopped) log(`  The Dreamport stopped at frame ${stopped.frame}, throwing ${stopped.error}, so it and every frame after differ. A path the game hasn't ported yet says so this way.`);
    for (const { from, to, why } of neverSeen) {
      log(`  No player could ever see frames ${listed([[from, to]])}: ${why}. So this recording fails, however its frames compare: a start point only skips the way there, as tools/README.md says under Start points.`);
    }
    for (const { name: part, goal, frames: [a, b], why } of unreached) {
      log(`  ${part}, frames ${a} to ${b}, says it reaches ${goal}, and ${why}. So it isn't proven, however its frames compare: the recording has to get there within the part's frames, as tools/README.md says under What a part reaches.`);
    }
    for (const line of states.flatMap(({ frame, ...found }) => describeState(frame, found, hashes[frame] !== expected[frame]))) log(`  ${line}`);
    if (notDrawn.length) log(`  What the console holds can't be compared at frame${notDrawn.length > 1 ? 's' : ''} ${notDrawn.join(', ')}, as the Dreamport doesn't draw ${notDrawn.length > 1 ? 'them' : 'it'} with the kit's video (kit/gba/video.js).`);
    const askedPixels = stillsFound.filter(s => asked.includes(s.frame));
    if (askedPixels.length) {
      log(`  Pixels that differ in the frames asked for: ${askedPixels.slice(0, 12).map(s => `${s.frame}, ${s.pixels ? `${s.pixels.toLocaleString('en')}, from ${s.box[0]},${s.box[1]} to ${s.box[2]},${s.box[3]}` : 'none'}`).join('; ')}${askedPixels.length > 12 ? `; and ${askedPixels.length - 12} more in report.json` : ''}.`);
    }
    if (pictureDifferent.length && soundDifferent.length) log(`  Frames whose picture differs: ${listed(stretchesOf(pictureDifferent))}.`);
    // a picture of another size can't match, whatever its pixels are
    const otherSize = first.outside.sizes && firstOtherSize(first.outside.sizes, ownSizes, hashes.length, f => originalOf[f] + 1);
    if (otherSize) log(`  At frame ${otherSize.frame} the original's picture is ${otherSize.original.join(' by ')} and the Dreamport's ${otherSize.dreamport.join(' by ')}, so they can't match.`);
    if (soundDifferent.length && firstSound.exact) {
      const { frame, by, original: theirs, dreamport: ours } = firstSound;
      log(`  Frames whose sound differs: ${listed(soundDiffers)}.${madeSound ? '' : ' The Dreamport makes no sound yet.'}`);
      log(`  The first is frame ${frame}: ${!ours ? "the Dreamport's kit keeps no sound list"
        : by === 'list' ? `what it gave the sound chip differs, ${ours.things} things in the Dreamport's sound list and ${theirs.things} in the original's`
          : `it gave the sound chip the same, and the chip mixed ${ours.samples === theirs.samples ? `other samples, ${ours.samples} of them` : `${ours.samples} samples, where the original's mixed ${theirs.samples}`}`}.`);
    } else if (soundDifferent.length) {
      const { frame, side, band, original: theirs, dreamport: ours, dB, silent } = firstSound;
      const where = `around ${band.toLocaleString('en')} Hz, on the ${side}`;
      log(`  Frames whose sound differs: ${listed(soundDiffers)}.${madeSound ? '' : ' The Dreamport makes no sound yet.'}`);
      log(`  The first is frame ${frame}: ${silent === 'dreamport' ? `the Dreamport is silent, and the original ${theirs} steps loud ${where}`
        : silent === 'original' ? `the original is silent, and the Dreamport ${ours} steps loud ${where}`
          : `${where}, the original is ${theirs} steps loud and the Dreamport ${ours}, ${dB} dB apart`}.`);
    }
    if (unheard.size) log(`  The sound of frames ${listed(stretchesOf([...unheard].sort((a, b) => a - b)))} isn't compared, next to the frames only the original has.`);
    if (compareSound.dips.length) log(`  Frames where one band of the sound dips for a moment, as two voices on one note cancel, which counts as the same: ${listed(stretchesOf(compareSound.dips))}.`);
    if (newly.length) log(`  Differs where it matched when last proven: ${listed(newly)}. The first is ${at(newDifference)}.`);
    if (oneColour.length && !quick && (asked.length || !parts.length)) {
      const shown = oneColour.slice(0, 12).map(({ from, to, colour }) => `${from === to ? from : `${from} to ${to}`} (${colour})`).join(', ');
      log(`  The original's screen is one colour, as between screens, at frames ${shown}${oneColour.length > 12 ? `, and ${oneColour.length - 12} more in report.json` : ''}.`);
    }
    // a recording this step changed that matches all through, as one made for a foundation does, may play a whole part
    if (couldProve && changed && firstDifference < 0 && !neverSeen.length) log(`  ${couldProve}`);
    const provenParts = partsFound.filter(part => part.proven && !part.fromStart);
    if (provenParts.length && !quick) log(`  Proven, every frame the same: ${provenParts.map(part => `${part.name}, frames ${part.frames[0]} to ${part.frames[1]}`).join('; ')}.`);
    for (const part of quick ? [] : partsFound.filter(part => !provenParts.includes(part))) {
      const state = part.past !== undefined ? `ends past the recording's last frame, ${part.past}`
        : part.differs !== undefined ? `not proven, as ${part.soundOnly ? 'the sound of ' : part.memoryOnly ? 'the work memory after ' : ''}frame ${part.differs} differs`
          : part.neverInPlay !== undefined ? `not proven, as no player could ever see frame ${part.neverInPlay}`
          : part.gap !== undefined ? `not proven, as the original has frames of its own before frame ${part.gap}`
            : part.unreached !== undefined ? `not proven, though every frame is the same, as it doesn't get to ${part.unreached}`
            : 'proven from a start point, every frame the same. Prove it again from power-on once the game reaches it';
      log(`  ${part.name}, frames ${part.frames[0]} to ${part.frames[1]}: ${state}.`);
    }
    // what people already found about what differs here (docs/NOTES.md)
    const unproven = partsFound.filter(part => !part.proven).map(part => part.name);
    for (const note of notesAbout(versionOf(game).game, about => unproven.includes(about) || (firstDifference >= 0 && about === name))) {
      log(`  A note on this: ${note.title} npm run dp -- notes ${versionOf(game).game} ${note.name} prints it.`);
    }
    const outOfReach = asked.filter(f => f >= frames);
    if (outOfReach.length) log(`  --stills names frames past the recording's last, ${frames - 1}: ${outOfReach.slice(0, 8).join(', ')}${outOfReach.length > 8 ? '…' : ''}.`);
    if (stills.length && (asked.length || firstDifference >= 0)) log(`  Stills of ${asked.length ? 'the frames asked for' : ''}${asked.length && parts.length && !quick ? ', and of ' : ''}${parts.length && !quick ? 'each part\'s first and last frames, with the one before and the one after' : ''}: ${where}/stills/`);
    if (fixed.length) log(`  Matches where it differed when last proven: ${listed(fixed)}.`);
    if (runner.errors.length) log(`  The ${computer ? 'computer build' : 'page'} reported ${runner.errors.length} errors; ${where}/report.json lists them.`);
    if (codeMap && (first.outside.cartridge || first.outside.memory)) {
      const where = [first.outside.cartridge && `${first.outside.cartridge} in the cartridge`, first.outside.memory && `${first.outside.memory} ${machine.core ? "outside the cartridge's program" : 'in the work RAM'}`].filter(Boolean).join(' and ');
      // a PlayStation 2's are counted from what ran, each once, in whichever processor's memory: the system's own code is
      // among them, which is no part of the game
      if (outsideMap !== null) log(`  Instructions that ran outside every function of the code map: ${outsideMap.toLocaleString('en')}, the system's own among them. npm run dp -- codemap ${versionOf(game).game} --fill adds what the map is missing of the disc's.`);
      else log(`  Instructions that ran outside every function of the code map: ${where}. npm run dp -- codemap ${versionOf(game).game} --fill adds what the map is missing.`);
    }
    if (!quick && file) log(`  Clip, ${(file.length / 1e6).toFixed(2)} MB, frames ${clip[0]} to ${clip[1]}: ${where}/clip.mp4`);
    else if (!quick && encodeClips) log('  Clip: none (install ffmpeg for H.264 clips with --computer).');
    if (!quick && file && file.length > CLIP_LIMIT) log('  The clip is still over 2 MB: a shorter "clip" in the recording makes it lighter.');
    // where this step's change starts, and what share would refuse, said now, while the recording can still change
    // a recording the step changed nothing in has nothing to say about its clip, which share leaves out
    if (!quick) log(`  What this step changed: ${changedText(changed)}${changed ? (changed.heard ? ', so share leaves this clip out when another shows a change that can be seen' : '') : ', so share leaves this clip out'}.`);
    if (changed && file) for (const problem of problems) log(`  share won't put this clip in a pull request: ${problem}`);
    if (saved?.first) {
      const { write, frame, at, file, original: theirs, dreamport: mine } = saved.first;
      // on a memory card, the file that differs, and where in it
      const where = file === undefined ? `, from byte ${at} of the save memory, where the original's holds ${theirs ?? 'nothing'} and the Dreamport's ${mine ?? 'nothing'}`
        : file === null ? (frame === null ? '' : ', which the Dreamport never made') : at === null ? `, at ${file}, which is ${theirs} in the original's card and ${mine} in the Dreamport's` : `, from byte ${at} of ${file}, where the original's holds ${theirs ?? 'nothing'} and the Dreamport's ${mine ?? 'nothing'}`;
      log(`  Saves: the original wrote its save ${saved.original} time${saved.original === 1 ? '' : 's'} and the Dreamport ${saved.dreamport}, ${saved.same} the same. The first that differs is write ${write}${frame === null ? ', which the original never made' : `, at the original's frame ${frame}`}${file === undefined && at === null ? (frame === null ? '' : ', which the Dreamport never made') : where}.`);
    }
    if (showing) log(`  What the original shows as it ends: ${Object.entries(showing).map(([kind, value]) => `its ${kind} is ${typeof value === 'number' ? `${value}, which original.json gives no name` : value}`).join('; ')}.`);
    // what a kept result is judged by when it's asked again (toldBy): how the play came out, and what says where this
    // step's change starts, with the frame each of the original's functions first ran in, as that's all it takes of them
    const met = new Set(), firstRan = [];
    for (let frame = 0; ranAt && !quick && frame < frames; frame++) {
      const fresh = ranAt(frame).filter(key => !met.has(key));
      for (const key of fresh) met.add(key);
      if (fresh.length) firstRan.push([frame, fresh]);
    }
    const seen = quick ? null : {
      hashes, memory: ownMemory, stopped, change: { ran: ranAt && firstRan, differs: differing, sound: soundDiffers, picture: stretchesOf(pictureDifferent) },
      clip: clipNamed ?? clipWindow({ frames, changed: null, firstDifference }),
    };
    const allRanSet = computer && !quick && codeMap && first.ran ? new Set() : null;
    if (allRanSet) {
      for (let f = 0; f < first.ran.length; f++) {
        for (const idx of first.ran[f] ?? []) allRanSet.add(codeMap.functions[idx].key);
      }
    }
    const allRanKeys = allRanSet ? [...allRanSet].sort() : null;
    return { frames, matched: quick && firstDifference >= 0 ? hashes.length - 1 : matched, differs: differing, soundDiffers, onlyInOriginal, neverInPlay: neverSeen, ...(played ? { played } : {}), ...(saved && (saved.original || saved.dreamport) ? { saves: { original: saved.original, dreamport: saved.dreamport, same: saved.same } } : {}), ...(showing ? { shows: showing } : {}), ...(goalsHeld ? { reached: goalsHeld } : {}), unreached, changed: !!changed, ...(partsRan.length ? { partsRan } : {}), ...(allRanKeys ? { allRanKeys } : {}), functions: [...proven].sort((a, b) => a - b).map(i => codeMap.functions[i].key), seen };
    }
  } finally {
    if (soundOpen) first?.sound?.close();
    await runner?.close?.();
  }
}

// A thread of its own for each of the recordings played at once: `run` starts it with what a lane needs and the
// browser's port, and it plays the recording it's sent, each in a new page of that browser, and sends back what it
// found and said, or the error that stopped it. The first message says it's ready.
if (!isMainThread && workerData?.lane) {
  const lane = await laneFor(workerData.lane);
  let page = null;
  parentPort.on('message', async ({ at, name, follow }) => {
    try {
      page = workerData.port ? (page ? await page.another() : await joinChrome(workerData.port)) : null;
      const lines = [];
      const result = await lane.play(name, page, { log: line => lines.push(line), say: () => {}, follow });
      parentPort.postMessage({ at, result, lines });
    } catch (error) {
      parentPort.postMessage({ error: error.stack });
    }
  });
  parentPort.postMessage({});
}

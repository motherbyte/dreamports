// The proof of a recording with `players` (lib/recording.mjs): two to four GBAs on one link, each with its own buttons,
// from power-on, in the original (in the reference emulator, tools/gba/linked.mjs) and in the Dreamport (in a headless
// browser, the page's own GBAs on its own link). Every player's picture is compared at every frame, and so is every
// console's sound, as in a recording of one console (lib/sound.mjs), when the page makes each one's apart. These
// recordings prove the gameplay they show: code ported counts only the functions the code names (src/lib/entries.mjs).

import { mkdirSync, rmSync, writeFileSync, readFileSync } from 'node:fs';
import { join, relative } from 'node:path';
import { REPO, resultFolder } from './lib/paths.mjs';
import { cartridgeOf, readParts } from './lib/proof-files.mjs';
import { CELL, contentIn, finderOf, layoutOf, playedIn, startedIn } from './lib/played.mjs';
import { partsRanIn } from './lib/part-functions.mjs';
import { expand } from './lib/recording.mjs';
import { openDreamport } from './lib/dreamport.mjs';
import { runLinked } from './gba/linked.mjs';
import { png, fromColours } from './lib/png.mjs';
import { mp4 } from './lib/mp4.mjs';
import { makeFilter, soundOf, soundSaid } from './lib/sound.mjs';
import { CLIP_FRAMES, recordingHash, firstChanged, newFramesIn, clipProblems, changedText } from './lib/clips.mjs';

const BATCH = 60;
const CLIP_LIMIT = 2_000_000, CLIP_TARGET = 1_700_000, CLIP_RATE = 2_000_000;
const FRAME = [280896, 16777216];   // a Game Boy Advance frame, in ticks of its clock
const IN_PAGE = readFileSync(new URL('./lib/in-page-linked.js', import.meta.url), 'utf8');
const KEYS = { A: 1, B: 2, SELECT: 4, START: 8, RIGHT: 16, LEFT: 32, UP: 64, DOWN: 128, R: 256, L: 512 };

// frames in a row as stretches, [[first, last], …], and some of them in words
const stretchesOf = frames => {
  const stretches = [];
  for (const f of frames) {
    const last = stretches.at(-1);
    if (last && last[1] === f - 1) last[1] = f;
    else stretches.push([f, f]);
  }
  return stretches;
};
const listed = stretches => stretches.slice(0, 12).map(([a, b]) => (a === b ? a : `${a} to ${b}`)).join(', ') + (stretches.length > 12 ? ` and ${stretches.length - 12} more stretches` : '');

/** Every player's held lists, the first's from `held`, the others' from `others`. */
export const heldOf = recording => [recording.held, ...(recording.others ?? [])];

/** Plays a recording with players. Resolves like prove's: { frames, matched, differs, functions, ... }. */
export async function proveLinked(asks) {
  const opened = [];
  try {
    return await playLinked(asks, opened);
  } finally {
    for (const sound of opened) sound.close();
  }
}

// plays one, with the original's sounds it opens kept in `opened`, to be closed however it ends
async function playLinked({ page, game, recording, copy, server, main = null, quick, asked = [], codeMap = null, keysLate = false, machine, log = console.log, say = () => {} }, opened) {
  const { name, frames, players } = recording;
  const out = resultFolder(game, name);
  rmSync(out, { recursive: true, force: true });
  mkdirSync(out, { recursive: true });
  const lists = heldOf(recording).map(list => expand(list, frames));
  const bits = lists.map(frames => frames.map(list => list.reduce((mask, b) => mask | (KEYS[b] ?? 0), 0)));
  // a game that reads its buttons just after the V-blank gets each frame's a frame later in the original (prove.mjs)
  if (keysLate) for (const own of bits) own.unshift(0);
  const unknown = [...new Set(lists.flat(2))].filter(b => !(b in KEYS));
  if (unknown.length) throw new Error(`${name}: holds ${unknown.join(', ')}, which the Game Boy Advance doesn't have.`);

  say('playing the original…');
  // the page's frame f is the original's frame f + 1: what a frame shows is what the one before worked out (prove.mjs)
  const keepAt = [...new Set(asked)].filter(f => f >= 0 && f < frames);
  // the clip: the recording's, or the last five seconds, with the Dreamport's screens above and the original's below
  const clipAt = quick ? [] : Array.from({ length: Math.min(frames, recording.clip?.frames ?? CLIP_FRAMES) }, (_, i) => (recording.clip?.at ?? Math.max(0, frames - CLIP_FRAMES)) + i).filter(f => f < frames);
  // the clip's first, middle and last frames, kept as pictures beside it, as prove keeps a one-console clip's
  const clipStills = clipAt.length ? [...new Set([clipAt[0], clipAt[clipAt.length >> 1], clipAt.at(-1)])] : [];
  const pictured = [...new Set([...keepAt, ...clipStills])];
  // what ran on the consoles, for gameplay proven, when the game has a code map to count it in
  const seesPlayed = !quick && !!codeMap;
  const first = await runLinked({ copy, players, frames: frames + 1, buttons: bits, played: seesPlayed, sound: true, pictures: [...new Set([...keepAt, ...clipAt])].sort((a, b) => a - b).map(f => f + 1) });
  const expected = Array.from({ length: frames }, (_, f) => Array.from({ length: players }, (_, p) => first.hashes[(f + 1) * players + p]));

  // each console's sound lines up as its pictures do, and is heard on its own, from its own frame's start
  opened.push(...first.sounds);
  const compareSound = first.sounds.map(own => soundOf(own, machine, { ahead: BATCH })), heardOf = Array.from({ length: frames }, (_, f) => f + 1);
  say('starting the Dreamport…');
  await openDreamport(page, server, game, copy, { built: true, query: `?proof&${recording.start ?? `vs=${players}`}` });
  await page.evaluate(`window.__makeFilter = ${makeFilter}; window.__console = ${JSON.stringify({ sound: machine.sound })}; 0`);
  await page.evaluate(IN_PAGE);
  // the recording's buttons as the Dreamport names them: the first of its buttons that is each of the console's (prove.mjs)
  const named = new Map();
  for (const b of await page.evaluate('dreamportsProof.buttons')) {
    const own = b.console ?? b.gba;
    if (own && !named.has(own)) named.set(own, b.name);
  }
  const missing = Object.keys(KEYS).filter(k => lists.flat(2).includes(k) && !named.has(k));
  if (missing.length) throw new Error(`${name}: holds ${missing.join(', ')}, which the Dreamport has no button for.`);
  const buttonsOf = list => list.map(b => named.get(b));
  const hashes = [], pictureDiffers = [], heard = compareSound.map(() => []), sounds = compareSound.map(() => []);
  // a page that doesn't make each console's sound apart, as one that plays them all as one, has nothing to compare with
  // any console's alone, which is said below. Its first frames say which it is
  let apartSound = true;
  const silence = { energies: Array(16).fill(0), samples: Math.floor(machine.sound * machine.frame[0] / machine.frame[1]) };
  const hear = frame => {
    for (let p = 0; p < players; p++) {
      heard[p].push(frame[p] ?? silence);
    }
  };
  // what the Dreamport threw, when it stopped, as a version does on a path it hasn't ported yet: the frame it stopped
  // at and every one after differ, as in a recording one console plays (prove.mjs)
  let firstDifference = -1, stopped = null;
  for (let from = 0; from < frames && !(quick && firstDifference >= 0 && from > Math.max(-1, ...keepAt)); from += BATCH) {
    const count = Math.min(BATCH, frames - from);
    say(`frame ${from + count} of ${frames}`);
    const batch = Array.from({ length: count }, (_, i) => ({ players: lists.map(list => ({ held: buttonsOf(list[from + i]), ...(from + i + 1 < frames ? { next: buttonsOf(list[from + i + 1]) } : {}) })) }));
    const wanted = pictured.filter(f => f >= from && f < from + count);
    const playing = page.evaluate(`__linked.run(${from}, ${JSON.stringify(batch)}, ${JSON.stringify(expected.slice(from, from + count))}, ${JSON.stringify(wanted)}, ${JSON.stringify(clipAt.filter(f => f >= from && f < from + count))})`);
    // the original's sound is gone through for these frames while they play (prove.mjs)
    compareSound.forEach((compare, p) => compare.ahead(heardOf, sounds[p].length, from + count - 1));
    const played = await playing;
    const own = await page.evaluate('__linked.sounds()');
    if (!from) apartSound = own.every(frame => frame.length === players && frame.every(Boolean));
    own.forEach(hear);
    for (let i = 0; i < played.length; i++) {
      const f = from + i;
      hashes.push(played[i]);
      const which = played[i].map((h, p) => (h !== expected[f][p] ? p : -1)).filter(p => p >= 0);
      if (which.length) {
        pictureDiffers.push(f);
        if (firstDifference < 0) firstDifference = f;
      }
    }
    // a frame's sound is measured with the frame after it, so the batch's last waits for the next batch, unless it's the last
    const known = hashes.length >= frames || played.length < count ? hashes.length : hashes.length - 1;
    for (let p = 0; p < players; p++) {
      for (let f = sounds[p].length; f < known; f++) {
        sounds[p].push(!apartSound ? null : compareSound[p](heard[p], heardOf, f));
        if (sounds[p][f] && (firstDifference < 0 || f < firstDifference)) firstDifference = f;
      }
    }
    if (played.length < count) {
      stopped = { frame: from + played.length, threw: await page.evaluate('__linked.stoppedBy()') };
      if (firstDifference < 0) firstDifference = stopped.frame;
      break;
    }
  }

  // the first frame that differs, every player's picture of the Dreamport and the original's, side by side
  const kept = await page.evaluate('__linked.first');
  const shown = await page.evaluate('__linked.shown');
  const sheet = (ours, theirs, label) => {
    const W = 240, H = 160, rows = theirs ? 2 : 1, pixels = new Uint8Array(W * players * H * rows * 4);
    const put = (colours, row, p) => {
      const rgba = fromColours(colours);
      for (let y = 0; y < H; y++) pixels.set(rgba.subarray(y * W * 4, (y + 1) * W * 4), (((row * H + y) * players + p) * W) * 4);
    };
    ours.forEach((colours, p) => put(colours, 0, p));
    theirs?.forEach((colours, p) => colours && put(colours, 1, p));
    writeFileSync(join(out, label), png(W * players, H * rows, pixels));
  };
  if (kept) {
    sheet(kept.pictures, first.pictures.has(`${kept.frame + 1}:0`) ? Array.from({ length: players }, (_, p) => first.pictures.get(`${kept.frame + 1}:${p}`)) : null, `first-difference-${kept.frame}.png`);
  }
  for (const [frame, pictures] of Object.entries(shown)) {
    if (!keepAt.includes(+frame)) continue;
    sheet(pictures, Array.from({ length: players }, (_, p) => first.pictures.get(`${+frame + 1}:${p}`)), `frame-${frame}.png`);
  }
  // the original's alone, at the first difference, when it wasn't asked for
  if (kept && !first.pictures.has(`${kept.frame + 1}:0`)) {
    const again = await runLinked({ copy, players, frames: kept.frame + 2, buttons: bits.map(b => b.slice(0, kept.frame + 1)), pictures: [kept.frame + 1] });
    sheet(kept.pictures, Array.from({ length: players }, (_, p) => again.pictures.get(`${kept.frame + 1}:${p}`)), `first-difference-${kept.frame}.png`);
  }

  // a frame is the same when every player's picture and every console's sound is
  const soundDiffer = hashes.flatMap((_, f) => (sounds.some(own => own[f]) ? [f] : []));
  const differ = [...new Set([...pictureDiffers, ...soundDiffer])].sort((a, b) => a - b);
  const stretches = stretchesOf(differ), soundDiffers = stretchesOf(soundDiffer);
  if (stopped && stopped.frame < frames) {
    const last = stretches.at(-1);
    if (last && last[1] === stopped.frame - 1) last[1] = frames - 1;
    else stretches.push([stopped.frame, frames - 1]);
  }
  let clipFile = null, apart = 0, problems = [], changed = null;
  if (clipAt.length && hashes.length >= frames) {
    say('making the clip…');
    const all = new Uint16Array(clipAt.length * players * 240 * 160);
    clipAt.forEach((f, i) => { for (let p = 0; p < players; p++) all.set(first.pictures.get(`${f + 1}:${p}`), (i * players + p) * 240 * 160); });
    server.serve('/proof/originals', Buffer.from(all.buffer));
    const length = clipAt.length * FRAME[0] / FRAME[1];
    let bitrate = Math.round(Math.min(CLIP_RATE, CLIP_TARGET * 8 / length));
    for (let tries = 0; tries < 5; tries++) {
      const video = await page.evaluate(`__linked.video(${JSON.stringify(clipAt)}, '/proof/originals', ${bitrate})`);
      clipFile = mp4({ width: video.width, height: video.height, description: Buffer.from(video.description, 'base64'), frames: video.frames.map(f => ({ key: f.key, data: Buffer.from(f.data, 'base64') })), timescale: FRAME[1], duration: FRAME[0] });
      apart = video.apart;
      if (clipFile.length <= CLIP_LIMIT) break;
      bitrate = Math.round(bitrate * CLIP_TARGET / clipFile.length);
    }
    server.serve('/proof/originals', null);
    writeFileSync(join(out, 'clip.mp4'), clipFile);
    // and its first, middle and last frames, the Dreamport's screens above and the original's below, as the video has
    // them: share shows a clip in a pull request by clip-middle.png
    ['clip-start.png', 'clip-middle.png', 'clip-end.png'].forEach((label, k) => {
      const f = [clipAt[0], clipAt[clipAt.length >> 1], clipAt.at(-1)][k];
      if (shown[f]) sheet(shown[f], Array.from({ length: players }, (_, p) => first.pictures.get(`${f + 1}:${p}`)), label);
    });
    // what share checks before a pull request shows the clip (lib/clips.mjs): what this step changed, from main's
    // proof, as nothing here says which code ran, and how many pictures are one colour or the same as the one before,
    // from the original's, as the Dreamport's are the same where it matters, which `apart` measures
    const text = readFileSync(recording.file, 'utf8'), recordingFile = relative(REPO, recording.file).replaceAll('\\', '/');
    const own = readParts(game).filter(p => p.recording === name && Array.isArray(p.frames) && p.frames.length === 2);
    changed = firstChanged({ main, name, file: recordingFile, text, frames, differs: stretches, sound: soundDiffers, picture: stretchesOf(pictureDiffers), parts: own });
    const pictures = clipAt.map(f => Array.from({ length: players }, (_, p) => first.pictures.get(`${f + 1}:${p}`)));
    const oneColour = pictures.filter(([own]) => own.every(c => c === own[0])).length;
    const same = pictures.filter((now, i) => i > 0 && clipAt[i - 1] === clipAt[i] - 1 && now.every((own, p) => own.every((c, at) => c === pictures[i - 1][p][at]))).length;
    // the clip's frames that differ from the original's, which share won't let a pull request show
    const differing = new Set(differ);
    const clip = { from: clipAt[0], to: clipAt.at(-1), frames: clipAt.length, seconds: Math.round(length * 100) / 100, apart, differing: clipAt.filter(f => differing.has(f)).length, oneColour, same, changed, newFrames: newFramesIn(clipAt, changed), base: main?.base ?? null, bytes: clipFile.length };
    const report = { recording: name, recordingFile, recordingSha1: recordingHash(text), frames, players, clip };
    writeFileSync(join(out, 'report.json'), JSON.stringify(report, null, 2) + '\n');
    problems = clipProblems(report, text);
  }
  writeFileSync(join(out, 'hashes.json'), JSON.stringify({ ours: hashes, original: expected.slice(0, hashes.length) }));
  const matched = hashes.length - differ.length;
  const per = Array.from({ length: players }, (_, p) => hashes.filter((h, f) => h[p] !== expected[f][p]).length);
  log(`\n${name}: ${players} players, ${matched} of ${hashes.length} frames played match${firstDifference >= 0 ? `; the first that differs is ${firstDifference}, and each player's picture differs in ${per.join(', ')} frames` : ''}. Pictures: ${out}`);
  sounds.forEach((own, p) => {
    const at = own.flatMap((found, f) => (found ? [f] : []));
    if (at.length) log(`  Player ${p + 1}'s sound differs in ${at.length} frames: ${listed(stretchesOf(at))}. The first is frame ${at[0]}: ${soundSaid(own[at[0]])}.`);
    if (compareSound[p].dips.length) log(`  Frames where one band of player ${p + 1}'s sound dips for a moment, which counts as the same: ${listed(stretchesOf(compareSound[p].dips))}.`);
  });
  if (!apartSound) log('  Only its pictures are compared: the Dreamport\'s page doesn\'t make each console\'s sound apart from the others\'.');
  if (stopped) log(`  The Dreamport stopped at frame ${stopped.frame}, throwing ${stopped.threw.replace(/^Error: /, '')}, so it and every frame after differ. A path the game hasn't ported yet says so this way.`);
  if (clipFile) log(`  Clip, ${(clipFile.length / 1e6).toFixed(2)} MB, frames ${clipAt[0]} to ${clipAt.at(-1)}: ${out}/clip.mp4 (the Dreamport's screens above, the original's below)`);
  if (clipFile) log(`  What this step changed: ${changedText(changed)}${changed ? '' : ', so share leaves this clip out'}.`);
  if (changed) for (const problem of problems) log(`  share won't put this clip in a pull request: ${problem}`);
  say('');
  // what of the original's code ran on any console in the frames where every screen matched (lib/played.mjs): the
  // page's frame f is the original's frame f + 1, which the original works out in its frame f. The cartridge's data
  // those frames used counts the same way, and the functions that started in them are those the row lists as found
  // running.
  let played = null, partsRan = [];
  if (seesPlayed) {
    const matchedInOriginal = new Uint8Array(frames + 1), differing = new Set(differ);
    for (let f = 0; f < hashes.length; f++) if (!differing.has(f)) matchedInOriginal[f] = 1;
    const cartridge = cartridgeOf(copy);
    const find = finderOf(codeMap, cartridge, new Map());
    played = { set: playedIn(first.played.records, matchedInOriginal, layoutOf(codeMap), find), made: [], used: contentIn(first.played.content, matchedInOriginal, Math.ceil(cartridge(0x08000000, 0x02000000).length / CELL)) };
    // what the original ran, on any console, in each part's frames and the frame after each, whether or not they
    // matched: the part's functions, for a version whose tasks are its parts (lib/part-functions.mjs)
    partsRan = partsRanIn(readParts(game).filter(p => p.recording === name && Array.isArray(p.frames) && p.frames.length === 2 && p.frames.every(Number.isInteger)), frames, codeMap, first.played.records, find);
  }
  // what a kept result is judged by when it's asked again, as prove's is (lib/follow.mjs): what this step changed is
  // said only of one that played to its end, by the frames that differ alone
  const seen = quick ? null : { hashes, stopped: stopped && { frame: stopped.frame, error: stopped.threw }, change: clipFile ? { ran: null, differs: stretches, sound: soundDiffers, picture: stretchesOf(pictureDiffers) } : null, clip: clipAt.length ? [clipAt[0], clipAt.at(-1)] : null };
  return { frames, matched, differs: stretches, soundDiffers, neverInPlay: [], ...(played ? { played } : {}), changed: !!changed, ...(partsRan.length ? { partsRan } : {}), functions: played ? startedIn(played.set, codeMap) : [], seen };
}

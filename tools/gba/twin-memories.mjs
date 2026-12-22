// The memories of play the function check can start its calls from (twin.mjs, --memories). Every call otherwise starts
// from the memory the original has a few hundred frames after power-on, so a function that reads what only play sets
// up, a thing made when a level starts or the task that is running, finds nothing there and can't be checked.
//
// A memory is taken at the moment a function starts in play, and not at some frame it ran in: the program that calls
// the original (call.c) plays a recording as the proof tools play it and, when the processor reaches a function the
// version has a twin of, keeps the console's memory as it was just then, with what the registers and the stack held.
// So a call that starts from one is given what the game really gave the function: the memory, the arguments, and the
// stack, which a function given a pointer to something of its caller's needs. A memory taken at the end of a frame
// the function ran in would hold what the frame left, after the function and everything that ran after it, with
// nothing to say what it was called with.
//
// A function that runs every frame starts millions of times, so the program answers its 1st, 3rd, 9th start and so
// on, by threes, in each recording, and of all those every function keeps a few, EACH of them, chosen by a number made
// from the recording's name and the start's count: the same recordings give the same memories whatever order they
// were played in, which lets them be played several at once, and no two kept for a function are the same bytes.
//
// A recording ends where it got to, and one the route finder wrote ends on the frame its branch was taken (#2150):
// an enemy's task on the frame the player beats it, which no count by threes lands on. So the program answers each
// function's first start in a recording's last frame too, and a function keeps EACH of those besides, chosen the
// same way. `--memories <recording>` takes them from that recording alone, where many end in the same function.
//
// They are the game's own memory, from the contributor's copy: they're kept only on this computer, packed, and never in
// a file the repository tracks. What a play showed is kept once for every folder of work on the computer (PLAYED,
// #2666), by the play itself, the copy, the buttons and the values written, and not by who asked: which functions
// started in it and when, and the memories some function kept. So a recording is played for this once, however many
// tasks work on the game, and one whose recordings and functions are all known plays nothing. What a version's
// functions keep, .dreamports/twin/<version>/memories.json, is chosen again from that each time something changes, and
// is what playing every recording again would give.

import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, readdirSync, renameSync, rmSync, statSync, utimesSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { deflateRawSync, inflateRawSync } from 'node:zlib';
import { hardwareJobs } from '../lib/at-once.mjs';
import { LOCAL } from '../lib/paths.mjs';
import { MGBA_VERSION } from './build.mjs';
import { IMAGE, inImage } from './twin-memory.mjs';

// how many memories a function keeps, and how they're chosen: another number here takes them again
export const EACH = 4;
const LAYOUT = 3;
// how a version's list of them is written, and what a play showed: another number here writes those again
const LISTED = 4, SHOWN = 1;
// how many unpacked memories are held at once, 395 KB each
const HELD = 24;
// how many of the words a place held a call is aimed with, at most
const SEEN = 16;
/** Where what the plays showed is kept, for every folder of work on this computer (../lib/workspace.mjs). */
export const PLAYED = join(LOCAL, 'memories');
// what no check has read in this many days goes
const KEPT_DAYS = 30, DAY = 24 * 3600 * 1000;

const fnv = text => {
  let hash = 0x811C9DC5;
  for (let i = 0; i < text.length; i++) hash = Math.imul(hash ^ text.charCodeAt(i), 0x01000193) >>> 0;
  return hash;
};
// the smaller this is, the sooner a memory is kept: a number from what it is, and nothing else
const orderOf = (name, time, address) => fnv(`${name} ${time} ${address}`) * 0x10000 + (time & 0xFFFF);

/** Whether a start's count is one the program answers by itself: 1, 3, 9 and so on. */
const byThrees = time => {
  let count = time;
  while (count > 1 && count % 3 === 0) count /= 3;
  return count === 1;
};
// which of those it is, counted from 0, and past the last a play tells apart, the ones a play always gives
const THREES = 16;
const nthOf = time => Math.round(Math.log(time) / Math.log(3));
const LAST_FRAME = 0x80000000;

const buttonBytes = buttons => Buffer.from(Uint16Array.from(buttons).buffer);

/** What a set of memories is taken from, as one word: the copy, the functions and each recording as it's played. */
export function memoriesKey({ sha1, addresses, plays }) {
  const hash = createHash('sha1').update(JSON.stringify([LAYOUT, EACH, sha1, addresses]));
  for (const { name, buttons, sets } of plays) hash.update(JSON.stringify([name, buttons.length, sets])).update(buttonBytes(buttons));
  return hash.digest('hex');
}

// ---------------------------------------------------------------------------------------------------------------
// What the plays showed, kept in a folder.
//
//   plays/<play>.json   the functions looked for in that play, by their addresses, and of each every start the program
//                       answers, with the digest of its memory and what the registers held for those looked at
//   images/<digest>     a memory some function keeps, packed
//
// Each is written whole under another name first and then named, so several checks can write here at once and none
// reads half a file. Two that learn of the same play at once leave what the last one knew, and what the other did is
// learnt again if it's asked for.

const playKey = (sha1, { buttons, sets }) => createHash('sha1').update(JSON.stringify([SHOWN, MGBA_VERSION, sha1, buttons.length, sets])).update(buttonBytes(buttons)).digest('hex');
const imageFile = (store, digest) => join(store, 'images', digest.slice(0, 2), digest);
const playFile = (store, key) => join(store, 'plays', `${key}.json`);

function write(file, bytes) {
  mkdirSync(dirname(file), { recursive: true });
  const part = `${file}.${process.pid}.part`;
  writeFileSync(part, bytes);
  renameSync(part, file);
}

// how long each memory in `digests` is, packed, or null when one isn't there; each is marked as read today
function sizesIn(store, digests) {
  const now = new Date(), sizes = new Map();
  for (const digest of digests) {
    const file = imageFile(store, digest), found = statSync(file, { throwIfNoEntry: false });
    if (!found) return null;
    if (now - found.mtimeMs > DAY) try { utimesSync(file, now, now); } catch {}
    sizes.set(digest, found.size);
  }
  return sizes;
}

// takes away what no check read in KEPT_DAYS, once a day at most
function clearOld(store) {
  const mark = join(store, 'cleared'), last = statSync(mark, { throwIfNoEntry: false });
  if (last && Date.now() - last.mtimeMs < DAY) return;
  write(mark, '');
  const old = Date.now() - KEPT_DAYS * DAY;
  const folders = [join(store, 'plays')];
  try { folders.push(...readdirSync(join(store, 'images')).map(name => join(store, 'images', name))); } catch {}
  for (const folder of folders) {
    try {
      for (const name of readdirSync(folder)) if (statSync(join(folder, name)).mtimeMs < old) rmSync(join(folder, name), { force: true });
    } catch {}
  }
}

// what's known of a play: for each function looked for in it, by its address, every start, { frame, time } and, for one
// whose memory was looked at, { digest, registers, stack }
function readPlay(store, key) {
  try {
    const file = playFile(store, key), { shown, functions, starts, looked } = JSON.parse(readFileSync(file, 'utf8'));
    if (shown !== SHOWN) return new Map();
    const by = new Map(functions.map(address => [address, []])), all = [];
    for (let i = 0; i < starts.length; i += 3) {
      const start = { frame: starts[i + 1], time: starts[i + 2] };
      by.get(functions[starts[i]]).push(start);
      all.push(start);
    }
    for (const [i, digest, stack, ...registers] of looked) Object.assign(all[i], { digest, stack, registers });
    if (Date.now() - statSync(file).mtimeMs > DAY) utimesSync(file, new Date(), new Date());
    return by;
  } catch {
    // none, or one another version of the tools or a full disk left
    return new Map();
  }
}

function writePlay(store, key, by) {
  const functions = [...by.keys()].sort((a, b) => a - b), starts = [], looked = [];
  functions.forEach((address, which) => {
    for (const { frame, time, digest, registers, stack } of by.get(address)) {
      if (digest) looked.push([starts.length / 3, digest, stack, ...registers]);
      starts.push(which, frame, time);
    }
  });
  write(playFile(store, key), `${JSON.stringify({ shown: SHOWN, functions, starts, looked })}\n`);
}

// ---------------------------------------------------------------------------------------------------------------

/**
 * The memories of the functions at `addresses`, of `plays`, each { name, buttons, sets }, the buttons as bits a frame
 * and the sets as recording.mjs's originalPlay gives them, kept in `folder`. A play no check has looked at yet, or
 * not for one of these functions, is played in the original from power-on, and so is one a function now keeps a
 * memory of that none kept before, up to the frame it needs; the rest is read from `store`.
 *   open(): starts the program that calls the original, as twin.mjs's Original
 *   sha1: the copy's, which what a play shows depends on
 *   others: functions to learn of besides, as the game's not written as twins yet, so writing them plays nothing
 *   key: what they're taken from (memoriesKey), kept with them so they're taken again only when that changes
 *   playing({ plays, frames }): told before anything is played, how many plays and how many frames
 * Answers { memories, functions, bytes, played }: how many were kept, of how many functions, how much room they take,
 * and how many plays were made.
 */
export async function takeMemories({ open, sha1, addresses, others = [], plays, folder, store = PLAYED, key, log = () => {}, playing = () => {} }) {
  const functions = [...new Set([...addresses, ...others])];
  const keys = plays.map(play => playKey(sha1, play)), known = keys.map(play => readPlay(store, play));
  const lastFrame = plays.map(play => play.buttons.length - 1);
  // the memories read in this run some function may keep, packed, by their digests
  const packed = new Map();
  let played = 0;

  // How many frames two plays are the same for, from power-on: the same buttons held and the same values written, so
  // the same game, whatever comes after. Most recordings start the same way.
  const alike = new Map();
  const sameFor = (one, other) => {
    const [a, b] = one < other ? [one, other] : [other, one], pair = a * plays.length + b;
    if (!alike.has(pair)) {
      const [x, y] = [plays[a], plays[b]], end = Math.min(x.buttons.length, y.buttons.length);
      let frames = 0, set = 0;
      while (frames < end && x.buttons[frames] === y.buttons[frames]) frames++;
      while (set < x.sets.length && JSON.stringify(x.sets[set]) === JSON.stringify(y.sets[set])) set++;
      for (const { frame } of [x.sets[set], y.sets[set]].filter(Boolean)) frames = Math.min(frames, frame);
      alike.set(pair, frames);
    }
    return alike.get(pair);
  };
  // which memory a start has: its digest, or for one not looked at yet, that of the same start in a play that's the
  // same until past it, or that play's and the start's own count
  const which = (address, { play, start }) => {
    if (start.digest) return start.digest;
    let first = null;
    for (let other = 0; other < plays.length; other++) {
      if (other !== play && sameFor(play, other) <= start.frame) continue;
      const there = other === play ? start : known[other].get(address)?.find(({ time }) => time === start.time);
      if (!there) continue;
      first ??= other;
      if (!there.digest) continue;
      Object.assign(start, { digest: there.digest, registers: there.registers, stack: there.stack });
      return start.digest;
    }
    return `${first} ${start.time}`;
  };

  // of a function's starts, the counted ones and those of a play's last frame, in the order they're kept, the first
  // EACH of each that differ. One not looked at yet is taken to differ, and looked at before anything is kept.
  const first = (address, starts) => {
    const found = [], seen = new Set();
    for (const one of starts.sort((a, b) => a.order - b.order || a.play - b.play)) {
      if (found.length === EACH) break;
      const memory = which(address, one);
      if (seen.has(memory)) continue;
      seen.add(memory);
      found.push(one);
    }
    return found;
  };
  const choose = address => {
    const counted = [], ending = [];
    known.forEach((by, play) => {
      for (const start of by.get(address) ?? []) {
        const one = { order: orderOf(plays[play].name, start.time, address), play, start };
        if (byThrees(start.time)) counted.push(one);
        // one from the last frame is an ending, whether the count by threes fell on it or not
        if (start.frame === lastFrame[play]) ending.push(one);
      }
    });
    return { kept: first(address, counted), endings: first(address, ending) };
  };

  // several at once, the longest first: what a play shows doesn't depend on the others
  const playEach = async (asked, playOne) => {
    const waiting = asked.sort((a, b) => b.frames - a.frames);
    const workers = hardwareJobs({ wanted: waiting.length, max: 8, coresEach: 1, bytesEach: 220 * 1024 * 1024, bytesKept: 600 * 1024 * 1024 });
    playing({ plays: waiting.length, frames: waiting.reduce((sum, { frames }) => sum + frames, 0) });
    played += waiting.length;
    await Promise.all(Array.from({ length: Math.min(workers, waiting.length) }, async () => {
      while (waiting.length) {
        const each = waiting.shift(), original = open();
        try {
          await playOne(original, each);
        } finally {
          original.close();
        }
      }
    }));
  };
  const look = (start, { registers, stack, image }) => {
    const digest = createHash('sha1').update(image).update(Buffer.from(Uint32Array.from([...registers, stack]).buffer)).digest('hex');
    return Object.assign(start, { digest, registers, stack });
  };

  // The plays some of the functions weren't looked for in. Each says every start of those, and gives the memory of the
  // ones that would be kept as far as the plays before it tell: of a function with none kept yet, all of them.
  const learn = async asked => {
    const best = new Map(functions.map(address => [address, choose(address)]));
    const full = list => list.length === EACH && list.every(one => one.start.digest);
    // how many lists have each memory, so one that loses its last place is held no longer
    const places = new Map();
    const place = ({ start: { digest } }) => { if (digest) places.set(digest, (places.get(digest) ?? 0) + 1); };
    for (const { kept, endings } of best.values()) for (const one of [...kept, ...endings]) place(one);
    const offer = (list, one, image) => {
      const same = list.findIndex(other => other.start.digest === one.start.digest);
      if (same >= 0) {
        if (one.order < list[same].order) list[same] = one;
        return;
      }
      if (!packed.has(one.start.digest)) packed.set(one.start.digest, deflateRawSync(image, { level: 1 }));
      place(one);
      if (list.length < EACH) return list.push(one);
      const last = list.indexOf(list.reduce((worst, other) => (other.order > worst.order ? other : worst))), { digest } = list[last].start;
      list[last] = one;
      if (!digest) return;
      places.set(digest, places.get(digest) - 1);
      if (!places.get(digest)) packed.delete(digest);
    };
    await playEach(asked, async (original, { play, missing }) => {
      const { name } = plays[play], shown = new Map(missing.map(address => [address, []]));
      await original.watch(missing);
      await original.withMemory(missing.map(address => {
        const { kept } = best.get(address);
        if (!full(kept)) return 0xFFFFFFFF;
        const last = Math.max(...kept.map(one => one.order));
        let starts = LAST_FRAME | 0x7FFFFFFF << THREES;
        for (let nth = 0; nth < THREES; nth++) if (orderOf(name, 3 ** nth, address) < last) starts |= 1 << nth;
        return starts >>> 0;
      }));
      let taken = 0;
      await original.playFor(plays[play], said => {
        const address = missing[said.which], start = { frame: said.frame, time: said.time };
        taken++;
        shown.get(address).push(start);
        if (!said.image) return;
        const one = { order: orderOf(name, start.time, address), play, start }, { kept, endings } = best.get(address);
        const lists = [...(byThrees(start.time) ? [kept] : []), ...(start.frame === lastFrame[play] ? [endings] : [])];
        const wanting = lists.filter(list => !(full(list) && list.every(other => other.order < one.order)));
        if (!wanting.length) return;
        look(start, said);
        for (const list of wanting) offer(list, one, said.image);
      });
      for (const [address, starts] of shown) known[play].set(address, starts);
      writePlay(store, keys[play], known[play]);
      log(`  ${name}: ${plays[play].buttons.length.toLocaleString('en-US')} frames, ${taken.toLocaleString('en-US')} starts looked at`);
    });
  };

  // The starts a function keeps whose memory isn't here, each play as far as the last of them.
  const again = new Set();
  const fetch = async asked => {
    await playEach(asked, async (original, { play, frames, starts }) => {
      const watched = [...new Set(starts.map(({ address }) => address))];
      await original.watch(watched);
      await original.withMemory(watched.map(address => starts.filter(each => each.address === address)
        .reduce((bits, { start }) => (bits | (byThrees(start.time) && nthOf(start.time) < 31 ? 1 << nthOf(start.time) : LAST_FRAME)) >>> 0, 0)), false);
      await original.playFor({ ...plays[play], buttons: plays[play].buttons.slice(0, frames), sets: plays[play].sets.filter(({ frame }) => frame < frames) }, said => {
        const wanted = starts.find(({ address, start }) => address === watched[said.which] && start.frame === said.frame && start.time === said.time);
        if (!wanted) return;
        look(wanted.start, said);
        if (!packed.has(wanted.start.digest)) packed.set(wanted.start.digest, deflateRawSync(said.image, { level: 1 }));
        wanted.found = true;
      });
      // what's known of the play isn't what it shows, so it's looked at again from the start, once
      if (starts.some(({ found }) => !found)) {
        if (again.has(play)) throw new Error(`${plays[play].name} didn't play the same twice in the original, so no memories of play can be taken from it.`);
        again.add(play);
        known[play] = new Map();
      }
      writePlay(store, keys[play], known[play]);
    });
  };

  let chosen;
  for (;;) {
    const unknown = known.flatMap((by, play) => {
      const missing = functions.filter(address => !by.has(address));
      return missing.length ? [{ play, missing, frames: plays[play].buttons.length }] : [];
    });
    if (unknown.length) await learn(unknown);
    chosen = new Map(functions.map(address => {
      const { kept, endings } = choose(address);
      // an ending the count kept too is there once
      return [address, [...kept, ...endings.filter(ending => !ending.start.digest || !kept.some(one => one.start.digest === ending.start.digest))].sort((a, b) => a.order - b.order)];
    }));
    const wanted = new Map();
    for (const [address, memories] of chosen) {
      for (const { play, start } of memories) {
        if (start.digest && (packed.has(start.digest) || existsSync(imageFile(store, start.digest)))) continue;
        if (!wanted.has(play)) wanted.set(play, []);
        wanted.get(play).push({ address, start });
      }
    }
    if (!wanted.size) break;
    await fetch([...wanted].map(([play, starts]) => ({ play, starts, frames: Math.max(...starts.map(({ start }) => start.frame)) + 1 })));
  }

  for (const memories of chosen.values()) {
    for (const { start: { digest } } of memories) {
      if (packed.has(digest) && !existsSync(imageFile(store, digest))) write(imageFile(store, digest), packed.get(digest));
    }
  }
  const list = addresses.flatMap(address => chosen.get(address).map(({ play, start }) => [address, plays[play].name, start.frame, start.time, ...start.registers, start.stack, start.digest]));
  const sizes = sizesIn(store, new Set([...chosen.values()].flat().map(({ start }) => start.digest)));
  if (!sizes) throw new Error(`A memory of play went from ${store} as it was read: run the same command again.`);
  clearOld(store);
  mkdirSync(folder, { recursive: true });
  // what the tools before #2666 kept all of them in
  rmSync(join(folder, 'memories.bin'), { force: true });
  write(join(folder, 'memories.json'), `${JSON.stringify({ key, listed: LISTED, recordings: plays.map(play => play.name), memories: list })}\n`);
  return { memories: list.length, functions: addresses.filter(address => chosen.get(address).length).length, bytes: list.reduce((sum, memory) => sum + sizes.get(memory.at(-1)), 0), played };
}

const listOf = folder => {
  try {
    const list = JSON.parse(readFileSync(join(folder, 'memories.json'), 'utf8'));
    return list.listed === LISTED ? list : null;
  } catch {
    return null;
  }
};

/** Whether `folder` holds the memories taken from `key`, and `store` all of them. */
export function hasMemories(folder, key, store = PLAYED) {
  const list = listOf(folder);
  return list?.key === key && sizesIn(store, new Set(list.memories.map(memory => memory.at(-1)))) !== null;
}

/**
 * The memories kept in `folder`, for the check to start calls from. Answers { count, functions, of(address), any(choose) }:
 * `of` gives the memories taken as the function at that address started, and `any` one of them all, chosen by
 * `choose.below`. A memory is { recording, frame, top, own, image(), arg(i), register(i) }: where it's from, the stack
 * the function started on, whether it's the function's own (from `of`), the console's memory as an image, the
 * function's i-th argument as play gave it, from the registers and then the stack, and what register ri held, r0 to r7,
 * for a routine written by hand that takes its values in them (#1728).
 */
export function openMemories(folder, store = PLAYED) {
  const { key: memKey = null, memories } = listOf(folder), held = new Map(), by = new Map();
  const image = digest => {
    if (held.has(digest)) return held.get(digest);
    const whole = inflateRawSync(readFileSync(imageFile(store, digest)));
    if (whole.length !== IMAGE) throw new Error(`${imageFile(store, digest)} isn't a memory of play: npm run dp -- twin with --memories takes it again once it's deleted.`);
    if (held.size >= HELD) held.delete(held.keys().next().value);
    held.set(digest, whole);
    return whole;
  };
  const all = memories.map(([address, recording, frame, time, r0, r1, r2, r3, r4, r5, r6, r7, stack, digest]) => {
    const memory = {
      address, recording, frame, time, top: stack & ~3, own: false,
      image: () => image(digest),
      // r0 to r7 as the function started, for a hand-written routine that takes them (#1728)
      register: i => [r0, r1, r2, r3, r4, r5, r6, r7][i] ?? 0,
      arg(i) {
        if (i < 4) return [r0, r1, r2, r3][i];
        const where = inImage(stack + 4 * (i - 4));
        return where < 0 || where + 4 > IMAGE ? 0 : image(digest).readUInt32LE(where);
      },
    };
    if (!by.has(address)) by.set(address, []);
    by.get(address).push({ ...memory, own: true });
    return memory;
  });
  // the words each place held in the memories, every one different, in the order of the memories, for the check to
  // aim a call with what the game itself kept there (#1709)
  const words = new Map();
  const heldAt = address => {
    const where = inImage(address);
    if (where < 0 || where + 4 > IMAGE) return [];
    if (!words.has(address)) {
      const found = new Set();
      for (const memory of all) {
        found.add(memory.image().readUInt32LE(where));
        if (found.size >= SEEN) break;
      }
      words.set(address, [...found]);
    }
    return words.get(address);
  };
  return {
    key: memKey, count: all.length, functions: by.size, heldAt,
    of: address => by.get(address) ?? [],
    any: choose => (all.length ? all[choose.below(all.length)] : null),
  };
}

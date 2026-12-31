// A game's parts as the tasks of a version made a function at a time (#1871): which of the original's functions run
// in each part, kept in games/<game>/proof/part-functions.json:
//
// {
//   "original": the copy's SHA-1,
//   "from": who writes it,
//   "parts": {
//     "The main menu": ["080001C4", "0800024C"]
//   }
// }
//
// A part's line is every function of the code map the original ran in the part's frames of its recording
// (parts.json) and in the frame after each, which a frame needs run to match the original's work memory (#1899),
// whether or not a Dreamport matched them, as it's the original's side alone. Only `prove` writes it,
// as it plays the original, on a computer with the game's copy, and a part it didn't play then keeps its line.
//
// With the file, a version that keeps its proofs (lib/proofs.mjs) has its parts for tasks, in the order parts.json
// lists them, the order a player meets them. Each part's task has the functions it runs that no part before it has,
// so a function is proven once, in the first part that needs it. A part is done when each of those has its proof and
// the part is proven by its recording, its frames the same as the original's. A part with no line yet has no
// recording of the original, and its task starts with making one. Once every part has its line, the functions no
// part runs come after, in groups that sit together in the code map (groupsOf), as in a version with no such file.
// The game's foundations get no task: what a foundation is made of is in the first part that runs it.
//
// In a big game, one with a part of more than BIGGEST_PART functions no part before it runs, that would close the game
// to everyone but the few who hold a part (#2784). So there the functions of each part come in tasks of 10 to 20
// (smallGroups), cut in the code map's order from this file, which every computer has, and each names its part (`of`).
// The part's own task stays, for its recording and then for its frames, and waits while its functions are being
// proven (`divided`). The functions no recorded part runs are cut the same way and come last, and wait for no
// recording: a part recorded later takes those it runs, but for what an open task lists, which stays that task's (#3070).
//
// A twin is proven with what it calls, so where the game keeps which functions each calls (calls.mjs, #2807), its small
// tasks go by that and not by the code map's order alone: first the functions that wait on nothing missing, those that
// call none before those that call them, and then, in the code map's order, those that can't be proven yet or stand on
// one. A small circle of functions that call each other is one piece, always whole in one task (#3026). What the first
// of a part's functions call and the part doesn't run is in the part's tasks with them, even when a
// part after it runs it, so each task stands only on those before it. Only one that can be finished with what's proven
// now is opened or handed out (`atHand`).

import { existsSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { sharedProofFolder } from './paths.mjs';
import { readParts } from './proof-files.mjs';
import { beyondProof, groupsOf, inProgramOrder, MOST_IN_TASK, smallGroups } from './proofs.mjs';
import { layoutOf, playedIn, startedIn } from './played.mjs';
import { circlesOf, reachedFrom, readCalls, turnsOf } from './calls.mjs';
import { versionOf } from '../../src/lib/languages.mjs';

export const PART_FUNCTIONS = 'part-functions.json';
/** The most functions a part's task has for one person to make it, in pull requests of its own. A game with a bigger
 *  part has its functions in small tasks. The biggest of Sonic Advance, whose parts were made one a task, has 203. */
export const BIGGEST_PART = 240;
const FROM = 'The functions the original runs in each part\'s frames, as npm run dp -- prove found them: nothing else writes one';
const KEY = /^[0-9A-F]{8}(?:[/@~][\x21-\x7e]{1,80})?$/;

const fileOf = game => join(sharedProofFolder(game), PART_FUNCTIONS);

/** A part-functions.json's text read: { original, parts }, `parts` a Map of each part's name to its functions' keys.
 *  Throws on one that isn't as `prove` writes it. */
export function parsePartFunctions(text, where = PART_FUNCTIONS) {
  const wrong = () => new Error(`${where} isn't as npm run dp -- prove writes it: only it writes which functions a part runs, so take your change out and run it again.`);
  let found;
  try { found = JSON.parse(text); } catch { throw wrong(); }
  const lists = found?.parts;
  if (typeof found?.original !== 'string' || !lists || typeof lists !== 'object' || Array.isArray(lists)) throw wrong();
  const good = list => Array.isArray(list) && list.every((key, at) => typeof key === 'string' && KEY.test(key) && (at === 0 || list[at - 1] < key));
  if (!Object.values(lists).every(good)) throw wrong();
  return { original: found.original, parts: new Map(Object.entries(lists)) };
}

/** The game's part-functions.json, { original, parts }, or null when it has none: its tasks then aren't its parts. */
export function readPartFunctions(game) {
  const file = fileOf(game);
  return existsSync(file) ? parsePartFunctions(readFileSync(file, 'utf8'), `games/${game}/proof/${PART_FUNCTIONS}`) : null;
}

/** A part-functions.json's text, a part to a line, in the order `names` gives, each part's functions in order. */
export function formatPartFunctions({ original, parts }, names = [...parts.keys()]) {
  const lines = names.filter(name => parts.has(name)).map(name => `    ${JSON.stringify(name)}: ${JSON.stringify([...new Set(parts.get(name))].sort())}`);
  return `{\n  "original": ${JSON.stringify(original)},\n  "from": ${JSON.stringify(FROM)},\n  "parts": {${lines.length ? `\n${lines.join(',\n')}\n  ` : ''}}\n}\n`;
}

/** Starts a game's part-functions.json, with no part in it: from then on the tasks of its version that keeps its
 *  proofs are its parts. Answers whether it wrote the file, which it never writes over. */
export function startPartFunctions(game, original) {
  const file = fileOf(game);
  if (existsSync(file)) return false;
  writeFileSync(file, formatPartFunctions({ original, parts: new Map() }));
  return true;
}

/**
 * Keeps what `prove` found each part runs: `found` a Map of a part's name to its functions' keys, for the parts it
 * played now. A part it didn't play keeps its line, one parts.json no longer lists loses it, and a file of another
 * copy starts again. Writes nothing when the text would be the same. Answers whether it wrote. `prove` calls it only
 * for a game that has the file, which `npm run dp -- proofs <version> --parts` starts.
 */
export function keepPartFunctions(game, original, found, names = readParts(game).map(part => part.name)) {
  const file = fileOf(game), before = existsSync(file) ? readFileSync(file, 'utf8') : null;
  const kept = before === null ? null : parsePartFunctions(before, `games/${game}/proof/${PART_FUNCTIONS}`);
  const parts = new Map(kept?.original === original ? kept.parts : []);
  for (const [name, keys] of found) parts.set(name, keys);
  const text = formatPartFunctions({ original, parts }, names);
  if (text === before) return false;
  writeFileSync(file, text);
  return true;
}

/**
 * What the original ran in each part of a recording whose program says what ran and in which frames, and not which
 * functions started in each frame, as the one that links several consoles does (gba/linked.mjs, #1919): for each of
 * `parts`, those of the game that name the recording, with their `frames`, [its name, the keys of the code map's
 * functions whose first instruction ran, on any console, in one of the part's frames or in the frame after one], as
 * `prove` keeps it for a recording one console plays (#1899). `records` is what ran, as lib/played.mjs reads it, with
 * the page's frame f the original's own frame f, `frames` how many the recording has, and `find` finderOf's.
 */
export function partsRanIn(parts, frames, codeMap, records, find) {
  const layout = layoutOf(codeMap);
  return parts.map(({ name, frames: [a, b] }) => {
    const inPart = new Uint8Array(frames + 1);
    for (let frame = Math.max(0, a); frame <= b && frame < frames; frame++) inPart[frame] = inPart[frame + 1] = 1;
    return [name, startedIn(playedIn(records, inPart, layout, find), codeMap).sort()];
  });
}

/**
 * The tasks that are a game's parts, from its `parts` (parts.json's), what each runs (`ran`, a Map by name, as
 * readPartFunctions gives) and its code map: [{ name, part: true, recorded, first, functions }] in the parts' order,
 * `functions` those of the code map a proof can be given of that the part runs and no part before it does, `first`
 * the first one's key, or null with none, and `recorded` whether the part has its line. After them, once every
 * part has its line, the groups of the functions no part runs, as groupsOf gives them.
 *
 * In a big game, one with a part of more than BIGGEST_PART functions, a part with more than a task's worth comes after
 * its functions' own tasks, [{ name, first, functions, of }] as smallGroups cuts them, `of` the part's name, and is
 * `divided`. The functions no part runs are cut so too, and come last whether or not every part has its line.
 *
 * With `calls`, which functions each calls (calls.mjs, the Map parseCalls gives), a big game's small tasks go by them,
 * as the start of this file says, and each has them as its `calls`, for waitsFor, and the circles in it as `circles`. A part's have the functions its own
 * call and it doesn't run too, `added` saying how many of a task's are.
 *
 * `held` is what the open tasks list as theirs (held.mjs, #3070). One of functions keeps them as they are, and what a
 * part's task lists is in no other task, and such a part isn't divided. Each has its issue's number as `open`. The rest is cut as if those weren't there.
 */
export function partGroups(parts, ran, codeMap, calls = null, held = []) {
  const byKey = new Map(codeMap.functions.map(f => [f.key, f]));
  const kept = heldGroups(codeMap, held), holder = new Map(held.flatMap(task => task.keys.map(key => [key, task])));
  // whether an open task of functions has one
  const elsewhere = f => holder.has(f.key) && !holder.get(f.key).part;
  // a big game is one by what its parts run, whoever has what
  const taken = new Set(), counted = new Set();
  let big = false;
  const groups = parts.map(({ name }) => {
    const keys = ran.get(name), own = task => task?.part && task.name.toLowerCase() === name.toLowerCase();
    const first = (keys ?? []).filter(key => byKey.has(key) && !beyondProof(codeMap, byKey.get(key)) && !counted.has(key));
    for (const key of first) counted.add(key);
    big ||= first.length > BIGGEST_PART;
    // a program at a time on a PlayStation 2 disc, as a group of functions is, so a module's are together and in order
    const functions = inProgramOrder(codeMap, (keys ?? []).map(key => byKey.get(key)).filter(f => f && !beyondProof(codeMap, f) && !taken.has(f.key) && (!holder.get(f.key)?.part || own(holder.get(f.key)))));
    for (const f of functions) taken.add(f.key);
    const number = held.find(own)?.number;
    return { name, part: true, recorded: Boolean(keys), first: functions[0]?.key ?? null, functions, ...(number ? { open: number } : {}) };
  });
  const rest = codeMap.functions.filter(f => !taken.has(f.key));
  if (big) {
    // the functions no task has yet: those of the parts, and those no part runs
    const cut = cutter(codeMap, calls), left = new Set([...groups.flatMap(group => group.functions), ...rest.filter(f => !beyondProof(codeMap, f))].filter(f => !holder.has(f.key)));
    const open = new Set(kept), inOpen = new Set(kept.flatMap(group => group.functions));
    const divided = groups.flatMap(group => {
      const own = group.functions.filter(f => left.has(f)), whole = group.functions.length > MOST_IN_TASK && !group.open;
      for (const f of group.functions) left.delete(f);
      // the open tasks with something the part runs, or that what it runs calls, come first among its own
      const called = whole ? cut.neededBy(group.functions, new Set([...left, ...inOpen])) : [], runs = new Set(group.functions), reached = new Set([...group.functions, ...called]);
      const needed = new Set(own.length ? cut.neededBy(own, left) : []);
      const theirs = [...open].filter(task => task.functions.some(f => reached.has(f)));
      for (const task of theirs) open.delete(task);
      const mine = theirs.map(task => ({ ...cut.whole(task), of: group.name, ...(called.length ? { added: task.functions.filter(f => !runs.has(f)).length } : {}) }));
      if (!whole) return [...mine, without(group, elsewhere)];
      for (const f of needed) left.delete(f);
      const added = small => (needed.size ? { added: small.functions.filter(f => needed.has(f)).length } : {});
      return [...mine, ...cut.tasks([...own, ...needed]).map(small => ({ ...small, of: group.name, ...added(small) })), { ...group, divided: true }];
    });
    return [...divided, ...[...open].map(cut.whole), ...cut.tasks([...left])];
  }
  const parted = groups.map(group => without(group, elsewhere));
  if (!groups.every(group => group.recorded)) return [...parted, ...kept];
  return [...parted, ...aroundHeld({ ...codeMap, functions: codeMap.functions.filter(f => !taken.has(f.key) || elsewhere(f)) }, held)];
}

// a part without those of its functions that `gone` says are somebody else's
function without(group, gone) {
  if (!group.functions.some(gone)) return group;
  const functions = group.functions.filter(f => !gone(f));
  return { ...group, first: functions[0]?.key ?? null, functions };
}

// the open tasks of functions, as groups: each with the functions its issue lists, whatever the cut is now. One whose
// functions are all another's keeps its name, with none, so it's done and nobody is handed it
function heldGroups(codeMap, held) {
  const byKey = new Map(codeMap.functions.map(f => [f.key, f]));
  return held.filter(task => !task.part).map(({ number, name, keys }) => {
    const functions = keys.map(key => byKey.get(key)).filter(f => f && !beyondProof(codeMap, f));
    return { name, first: functions[0]?.key ?? null, functions, open: number };
  });
}

/** The groups of a code map's functions (groupsOf), with those the open tasks `held` as they are, in the code map's order. */
export function aroundHeld(codeMap, held) {
  if (!held.length) return groupsOf(codeMap);
  const holding = new Set(held.flatMap(task => task.keys)), place = new Map(inProgramOrder(codeMap, codeMap.functions).map((f, n) => [f.key, n]));
  return [...heldGroups(codeMap, held), ...groupsOf({ ...codeMap, functions: codeMap.functions.filter(f => !holding.has(f.key)) })]
    .sort((a, b) => (place.get(a.first) ?? Infinity) - (place.get(b.first) ?? Infinity) || 0);
}

// how a big game's functions are cut into small tasks: `tasks(functions)` gives them, `whole(group)` one that's cut already
// with what calls what, and `neededBy(functions, others)` those of `others` that the ones of `functions` which wait on
// nothing missing call, however far down
function cutter(codeMap, calls) {
  if (!calls) return { tasks: functions => smallGroups(codeMap, functions), neededBy: () => [], whole: group => group };
  const all = circlesOf(calls), turns = turnsOf(calls, all);
  const circles = all.filter(circle => turns.has(circle[0])), circleOf = new Map(circles.flatMap(circle => circle.map(key => [key, circle])));
  const free = functions => functions.filter(f => turns.has(f.key));
  const whole = group => {
    const own = new Set(group.functions.map(f => f.key)), inside = circles.filter(circle => circle.every(key => own.has(key)));
    return { ...group, calls, ...(inside.length ? { circles: inside } : {}) };
  };
  return {
    whole,
    tasks(functions) {
      const ordered = inProgramOrder(codeMap, functions);
      // a circle's functions come together, where the first of them is
      const pieces = new Map();
      for (const f of free(ordered)) {
        const piece = circleOf.get(f.key) ?? f;
        pieces.set(piece, [...pieces.get(piece) ?? [], f]);
      }
      // a stable sort, so those of one turn stay in the code map's order
      const first = [...pieces.values()].sort(([a], [b]) => turns.get(a.key) - turns.get(b.key)), later = ordered.filter(f => !turns.has(f.key));
      const together = f => pieces.get(circleOf.get(f.key) ?? f).length;
      return [...smallGroups(codeMap, first.flat(), { asGiven: true, together }), ...smallGroups(codeMap, later)].map(whole);
    },
    neededBy(functions, others) {
      const reached = reachedFrom(free(functions).map(f => f.key), calls);
      return [...others].filter(f => reached.has(f.key));
    },
  };
}

/**
 * What keeps a small task from being finished with what's proven now: { calls, whys }, `calls` the keys of the
 * functions outside it with no proof that its own unproven ones call, and `whys` those of its own that can't be proven
 * yet, by key, each with the word calls.json has for it, or 'unread' for one whose calls nobody has read. Null when
 * nothing does, or when the game doesn't keep what calls what. `states` is each function's state by its key (stateOf).
 */
export function waitsFor(group, states) {
  if (!group?.calls) return null;
  const own = new Set(group.functions.map(f => f.key)), proven = key => Boolean(states.get(key)?.kind);
  const missing = new Set(), whys = new Map();
  for (const { key } of group.functions) {
    if (proven(key)) continue;
    const known = group.calls.get(key);
    if (!known || known.why) whys.set(key, known?.why ?? 'unread');
    for (const call of known?.calls ?? []) if (!own.has(call) && !proven(call)) missing.add(call);
  }
  return missing.size || whys.size ? { calls: [...missing].sort(), whys } : null;
}

/**
 * Which of a version's tasks can be opened and handed out now, as a function of a group (#2807): any that isn't a small
 * task, and those that can be finished with what's proven now. When none of the small ones left can, every one is, as
 * what's missing is then somebody's to make first.
 */
export function atHand(groups, states) {
  const some = groups.some(group => group.calls && leftOf(group, states) && !waitsFor(group, states));
  return group => !some || !group?.calls || !waitsFor(group, states);
}

/** Whether a group is a part whose functions have tasks of their own and aren't all proven yet: there's nothing to do
 *  in its own task until they are, so it's neither opened nor handed out. */
export const waitsOnTasks = (group, states) => Boolean(group?.divided) && leftOf(group, states) === 'functions';

/**
 * A version's tasks, for one that keeps its proofs: its game's parts, each with the functions it runs, where the game
 * keeps them (partGroups), and otherwise the groups of its code map's functions (groupsOf). `proven` says whether a
 * part of that name is proven by its recording in this version, for `left`. `held` is what its open tasks hold
 * (held.mjs), which stays theirs.
 */
export function tasksOf(version, codeMap, { parts = readParts(versionOf(version).game), kept = readPartFunctions(versionOf(version).game), calls = readCalls(versionOf(version).game), held = [] } = {}) {
  return kept && parts.length ? partGroups(parts, kept.parts, codeMap, calls?.functions, held) : aroundHeld(codeMap, held);
}

/**
 * What a task still needs, as a word, or null when it's done: for a part, 'recording' while the original's play of
 * it isn't kept, 'functions' while one of its functions has no proof, and 'frames' while its recording doesn't match
 * the original on every frame of the part (`played`, the names of the parts this version has proven, or null where
 * nobody asked, which then isn't looked at). For a group of functions, 'functions' or null. `states` is each
 * function's state by its key (stateOf).
 */
export function leftOf(group, states, played = null) {
  if (group.part && !group.recorded) return 'recording';
  if (group.functions.some(f => !states.get(f.key)?.kind)) return 'functions';
  return group.part && played && !played.has(group.name) ? 'frames' : null;
}

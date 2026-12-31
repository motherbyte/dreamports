// Which functions of the original each of its functions calls (#2807), kept in games/<game>/proof/calls.json for a
// big game, whose tasks are cut by it (lib/part-functions.mjs):
//
// {
//   "original": the copy's SHA-1,
//   "from": who writes it,
//   "functions": [
//     ["00100008", ["001000F8", "0032D668"], "kernel"],
//     ["001000F0", []]
//   ]
// }
//
// Each line is a function's key in the code map, the keys of those it calls or goes on to, and, when something in it
// keeps it from being proven yet, what does: 'kernel' for one that asks the console's own system for something the
// function check doesn't answer, 'pointer' for one that calls an address it works out in a way the check can't compare,
// as one it gives more than the registers hold, and 'outside' for one that goes where no function of the code map
// starts. It's addresses alone, as the code map is, and nothing of the game's code. Only `npm run dp -- codemap <game> --calls` writes it, from the player's own copy, so a
// computer without one cuts the same tasks. A function with no line, such as one of a disc's other programs, is one
// nobody has read the calls of, and it waits as those with a reason do.

import { existsSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { sharedProofFolder } from './paths.mjs';

export const CALLS = 'calls.json';
/** What keeps a function from being proven yet, by the word its line has, as people read it. */
export const WHYS = {
  kernel: 'asks the console\'s own system for something the tools don\'t answer yet',
  pointer: 'calls an address it works out as it runs, in a way the tools can\'t compare yet',
  outside: 'goes on to code the code map has no function for',
};
const FROM = 'Which functions each function calls, read from the copy by npm run dp -- codemap --calls: nothing else writes it';
const KEY = /^[0-9A-F]{8}(?:[/@~][\x21-\x7e]{1,80})?$/;

const fileOf = game => join(sharedProofFolder(game), CALLS);

/** A calls.json's text read: { original, functions }, `functions` a Map of each function's key to { calls, why }.
 *  Throws on one that isn't as the tool writes it. */
export function parseCalls(text, where = CALLS) {
  const wrong = () => new Error(`${where} isn't as npm run dp -- codemap --calls writes it: only it writes which functions call which, so take your change out and run it again.`);
  let found;
  try { found = JSON.parse(text); } catch { throw wrong(); }
  if (typeof found?.original !== 'string' || !Array.isArray(found.functions)) throw wrong();
  const functions = new Map();
  for (const line of found.functions) {
    const [key, calls, why = null] = Array.isArray(line) ? line : [];
    if (!KEY.test(key ?? '') || functions.has(key) || !Array.isArray(calls) || !calls.every(call => KEY.test(call)) || (why !== null && !Object.hasOwn(WHYS, why))) throw wrong();
    functions.set(key, { calls, why });
  }
  return { original: found.original, functions };
}

/** The game's calls.json, as parseCalls gives it, or null when it has none: its tasks then go by the code map alone. */
export function readCalls(game) {
  const file = fileOf(game);
  return existsSync(file) ? parseCalls(readFileSync(file, 'utf8'), `games/${game}/proof/${CALLS}`) : null;
}

/** A calls.json's text, a function to a line. */
export function formatCalls({ original, functions }) {
  const lines = [...functions].map(([key, { calls, why }]) => `    ${JSON.stringify([key, calls, ...(why ? [why] : [])])}`);
  return `{\n  "original": ${JSON.stringify(original)},\n  "from": ${JSON.stringify(FROM)},\n  "functions": [${lines.length ? `\n${lines.join(',\n')}\n  ` : ''}]\n}\n`;
}

/** Writes a game's calls.json, unless it says the same already. Answers whether it wrote. */
export function writeCalls(game, calls) {
  const file = fileOf(game), text = formatCalls(calls);
  if (existsSync(file) && readFileSync(file, 'utf8') === text) return false;
  writeFileSync(file, text);
  return true;
}

/** The most functions that call each other in a circle that are taken as one piece: as many as the smallest task has
 *  (LEAST_IN_TASK in lib/proofs.mjs), so a task always has room for a whole circle. */
export const MOST_IN_CIRCLE = 10;

/**
 * The circles of functions that call each other, however far around (#3026): [[key, ...]], each with two or more, in
 * the order of `functions`. None of a circle's can be proven before the others, so they're written and proven together.
 */
export function circlesOf(functions) {
  // Tarjan's way of finding them, with a list of its own for where it is, as a game's calls go too deep for the stack
  const found = new Map(), low = new Map(), open = [], isOpen = new Set(), circles = [];
  const enter = key => {
    found.set(key, found.size);
    low.set(key, found.get(key));
    open.push(key);
    isOpen.add(key);
    return { key, calls: functions.get(key)?.calls ?? [], next: 0 };
  };
  for (const start of functions.keys()) {
    if (found.has(start)) continue;
    const path = [enter(start)];
    while (path.length) {
      const at = path.at(-1), { key } = at;
      if (at.next < at.calls.length) {
        const call = at.calls[at.next++];
        if (!found.has(call)) path.push(enter(call));
        else if (isOpen.has(call)) low.set(key, Math.min(low.get(key), found.get(call)));
        continue;
      }
      path.pop();
      if (path.length) low.set(path.at(-1).key, Math.min(low.get(path.at(-1).key), low.get(key)));
      if (low.get(key) !== found.get(key)) continue;
      const circle = open.splice(open.lastIndexOf(key));
      for (const each of circle) isOpen.delete(each);
      if (circle.length > 1) circles.push(circle);
    }
  }
  const order = new Map([...functions.keys()].map((key, at) => [key, at]));
  return circles.map(circle => circle.sort((a, b) => order.get(a) - order.get(b))).sort((a, b) => order.get(a[0]) - order.get(b[0]));
}

/**
 * The functions that wait on nothing that's missing, by key, each with its turn: 1 for one that calls none, and one
 * more than the last of those it calls for any other. Those of a circle, up to MOST_IN_CIRCLE of them, are one piece
 * with one turn, after all they call outside it. A function isn't there when it has a reason to wait, when anything it
 * calls does, however far down, or when it's in a bigger circle. One that only calls itself is there.
 */
export function turnsOf(functions, circles = circlesOf(functions)) {
  // each function's piece, by the key of its first: itself, or its circle
  const pieces = new Map([...functions.keys()].map(key => [key, [key]])), pieceOf = new Map();
  for (const circle of circles) {
    for (const key of circle) pieces.delete(key);
    if (circle.length > MOST_IN_CIRCLE) continue;
    pieces.set(circle[0], circle);
    for (const key of circle) pieceOf.set(key, circle[0]);
  }
  const callers = new Map(), left = new Map(), turns = new Map();
  for (const [piece, keys] of pieces) {
    if (keys.some(key => functions.get(key).why)) continue;
    const others = new Set(keys.flatMap(key => functions.get(key).calls).map(call => pieceOf.get(call) ?? call));
    others.delete(piece);
    left.set(piece, others.size);
    for (const call of others) callers.set(call, [...callers.get(call) ?? [], piece]);
  }
  let next = [...left.keys()].filter(piece => !left.get(piece));
  for (let turn = 1; next.length; turn++) {
    const freed = [];
    for (const piece of next) {
      for (const key of pieces.get(piece)) turns.set(key, turn);
      for (const caller of callers.get(piece) ?? []) {
        left.set(caller, left.get(caller) - 1);
        if (!left.get(caller)) freed.push(caller);
      }
    }
    next = freed;
  }
  return turns;
}

/** The keys of every function that those of `keys` call, however far down, without those of `keys`. */
export function reachedFrom(keys, functions) {
  const seen = new Set(keys), queue = [...seen];
  while (queue.length) {
    for (const call of functions.get(queue.pop())?.calls ?? []) {
      if (seen.has(call)) continue;
      seen.add(call);
      queue.push(call);
    }
  }
  for (const key of keys) seen.delete(key);
  return seen;
}

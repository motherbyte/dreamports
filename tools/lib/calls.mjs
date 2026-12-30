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
// keeps it from being proven yet, what does: 'kernel' for one that asks the console's own system or sets the
// processor's own registers, which the kit doesn't answer, 'pointer' for one that calls an address it works out, and
// 'outside' for one that goes where no function of the code map starts. It's addresses alone, as the code map is, and
// nothing of the game's code. Only `npm run dp -- codemap <game> --calls` writes it, from the player's own copy, so a
// computer without one cuts the same tasks. A function with no line, such as one of a disc's other programs, is one
// nobody has read the calls of, and it waits as those with a reason do.

import { existsSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { sharedProofFolder } from './paths.mjs';

export const CALLS = 'calls.json';
/** What keeps a function from being proven yet, by the word its line has, as people read it. */
export const WHYS = {
  kernel: 'asks the console\'s own system for something the kit doesn\'t answer yet',
  pointer: 'calls an address it works out as it runs',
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

/**
 * The functions that wait on nothing that's missing, by key, each with its turn: 1 for one that calls none, and one
 * more than the last of those it calls for any other. A function isn't there when it has a reason to wait, when
 * anything it calls does, however far down, or when it's in a ring of functions that call each other, as none of
 * those can be the first proven. One that only calls itself is there.
 */
export function turnsOf(functions) {
  const callers = new Map(), left = new Map(), turns = new Map();
  for (const [key, { calls, why }] of functions) {
    if (why) continue;
    const others = new Set(calls.filter(call => call !== key));
    left.set(key, others.size);
    for (const call of others) callers.set(call, [...callers.get(call) ?? [], key]);
  }
  let next = [...left.keys()].filter(key => !left.get(key));
  for (let turn = 1; next.length; turn++) {
    for (const key of next) turns.set(key, turn);
    const freed = [];
    for (const key of next) {
      for (const caller of callers.get(key) ?? []) {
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

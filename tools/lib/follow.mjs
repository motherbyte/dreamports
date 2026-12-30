// Plays a recording a second time, beside its proof, on a build of the game that marks each of its functions as it
// starts (wasm-functions.mjs), so the proof can be kept with what it ran and stand for as long as none of that changes
// (played-before.mjs, #2666). It compares nothing with the original: it's held to the proof's own play, by its picture
// every second and by where it stops, and a play that isn't the same says nothing of what the proof ran.

import { mkdirSync, readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { Worker, isMainThread, parentPort, workerData } from 'node:worker_threads';
import { buildGame, sourcesOf } from './c.mjs';
import { joinChrome } from './chrome.mjs';
import { openDreamport } from './dreamport.mjs';
import { makeMemoryHash } from './memory-hash.mjs';
import { LOCAL, gameFolder } from './paths.mjs';
import { buttonNames, expand, originalPlay, startSavesOf } from './recording.mjs';
import { serveRepository } from './server.mjs';
import { makeFilter } from './sound.mjs';

// how many frames the page plays each time it's asked, and how often one's picture is looked at
const BATCH = 600, EVERY = 60;
const IN_PAGE = readFileSync(new URL('./in-page.js', import.meta.url), 'utf8'), IN_PAGE_LINKED = readFileSync(new URL('./in-page-linked.js', import.meta.url), 'utf8');

/** What a play has to have in common with another to be the same one: `hashes`, every frame's picture as the proof
 *  compares it, `memory`, its work memory's, and `stopped`, where it stopped and what it threw, or null. */
export const seenIn = ({ hashes, memory = [], stopped }) => {
  const some = list => list.slice(0, stopped?.frame).filter((_, frame) => (frame + 1) % EVERY === 0);
  return { hashes: some(hashes), memory: some(memory), stopped: stopped ?? null };
};

/**
 * The game built to mark its functions, in a thread of its own, as the game itself is built beside it: { module,
 * functions }, where it is and how many it marks, those of `plays`' list (played-before.mjs), or null when it can't be
 * made or the C has changed since that list was, and then nothing says what a recording ran and no result is kept.
 */
export async function buildMarked(game, plays) {
  let why = 'it ended before its time';
  const module = await new Promise(resolve => {
    const thread = new Worker(new URL(import.meta.url), { workerData: { marks: game } });
    thread.once('message', resolve);
    thread.once('error', error => {
      why = error.message;
      resolve(null);
    });
    thread.once('exit', () => resolve(null));
  });
  if (module && await sourcesOf(gameFolder(game)) === plays.from) return { module, functions: plays.functions };
  console.log(`No result is kept for next time: ${module ? 'the C changed while it was being built' : `the build that says which functions a recording runs couldn't be made, as ${why}`}.`);
  return null;
}

if (!isMainThread && workerData?.marks) {
  const out = join(LOCAL, 'c', 'marked', ...workerData.marks.split('/'), 'game.wasm');
  mkdirSync(dirname(out), { recursive: true });
  parentPort.postMessage(await buildGame(gameFolder(workerData.marks), out, { as: 'marked' }));
}

// before any of the page's code runs: every module it starts, to read its marks from
const KEEPS_MODULES = `{
  const started = globalThis.startedModules = [];
  for (const way of ['instantiate', 'instantiateStreaming']) {
    const own = WebAssembly[way];
    WebAssembly[way] = async (...given) => {
      const made = await own.apply(WebAssembly, given);
      started.push(made.instance ?? made);
      return made;
    };
  }
}`;
// the numbers of the functions that ran, on any of the page's consoles, and how many could have
const MARKS = `(() => {
  const ran = new Set();
  let marks = 0;
  for (const { exports } of startedModules) {
    let at = 0;
    for (; exports['ran' + at]; at++) if (exports['ran' + at].value) ran.add(at);
    marks = Math.max(marks, at);
  }
  return { ran: [...ran], marks };
})()`;

/**
 * What plays recordings of `game` from `module`, its marked build: { play(recording, port), close() }. `play` opens a
 * page of its own in the browser with that port and resolves to what the play came to, as seenIn gives it, with `ran`,
 * the numbers of the functions that ran, `marks`, how many the build has, and `paths`, everything its page asked for.
 */
export async function openFollower({ game, copy, module, reference, keysLate, memory, drawLists, soundLists }) {
  const { machine } = reference, wasm = `/games/${game}/src/game.wasm`, bytes = readFileSync(module), paths = new Set();
  const server = await serveRepository({
    answer(request, response, path) {
      if (path !== wasm) {
        paths.add(path);
        return false;
      }
      response.writeHead(200, { 'content-type': 'application/wasm', 'cache-control': 'no-store' });
      response.end(bytes);
      return true;
    },
  });
  let page = null;

  // one console's, as prove.mjs plays it
  async function alone(recording) {
    const { held } = originalPlay(recording, { keysLate }), saves = Object.entries(startSavesOf(recording) ?? {});
    await openDreamport(page, server, game, copy, { built: true, query: `?proof${recording.start ? `&${recording.start}` : ''}`, saves: saves.length ? Object.fromEntries(saves.map(([key, save]) => [key, save.bytes])) : null });
    await page.evaluate(`window.__makeFilter = ${makeFilter}; window.__makeMemoryHash = ${makeMemoryHash}; Object.assign(window, ${JSON.stringify({ __quick: true, __paced: false, __drawLists: !!drawLists, __soundLists: !!soundLists, __memory: memory, __console: { id: machine.id, screen: machine.screen, frame: machine.frame, sound: machine.sound } })}); 0`);
    await page.evaluate(IN_PAGE);
    const named = buttonNames(await page.evaluate('dreamportsProof.buttons'), held, reference), presses = list => list.map(b => named.get(b));
    const found = { hashes: [], memory: [], stopped: null };
    for (let from = 0; from < held.length && !found.stopped; from += BATCH) {
      const batch = held.slice(from, from + BATCH).map(presses), after = held[from + BATCH] ? presses(held[from + BATCH]) : null;
      const played = await page.evaluate(`__proof.follow(${from}, ${JSON.stringify(batch)}, ${JSON.stringify(after)}, ${EVERY})`);
      found.hashes.push(...played.hashes);
      found.memory.push(...played.memory);
      found.stopped = played.stopped;
    }
    return found;
  }

  // several consoles', on one link, as prove-linked.mjs plays it
  async function linked(recording) {
    const { frames, players } = recording, lists = [recording.held, ...(recording.others ?? [])].map(list => expand(list, frames));
    await openDreamport(page, server, game, copy, { built: true, query: `?proof&${recording.start ?? `vs=${players}`}` });
    await page.evaluate(IN_PAGE_LINKED);
    const named = buttonNames(await page.evaluate('dreamportsProof.buttons'), lists.flat(), reference), presses = list => list.map(b => named.get(b));
    const hashes = [];
    let stopped = null;
    for (let from = 0; from < frames && !stopped; from += BATCH) {
      const count = Math.min(BATCH, frames - from);
      const batch = Array.from({ length: count }, (_, i) => ({ players: lists.map(list => ({ held: presses(list[from + i]), ...(from + i + 1 < frames ? { next: presses(list[from + i + 1]) } : {}) })) }));
      hashes.push(...await page.evaluate(`__linked.run(${from}, ${JSON.stringify(batch)}, ${JSON.stringify(batch.map(() => []))}, [])`));
      if (hashes.length < from + count) stopped = { frame: hashes.length, error: await page.evaluate('__linked.stoppedBy()') };
    }
    return seenIn({ hashes, stopped });
  }

  return {
    async play(recording, port) {
      page = page ? await page.another() : await joinChrome(port);
      paths.clear();
      await page.send('Page.addScriptToEvaluateOnNewDocument', { source: KEEPS_MODULES });
      const found = await (recording.players ? linked : alone)(recording);
      return { ...found, ...await page.evaluate(MARKS), paths: [...paths].sort() };
    },
    async close() {
      page?.disconnect();
      await server.close();
    },
  };
}

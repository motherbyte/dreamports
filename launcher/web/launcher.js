// Runs the launcher in a browser: its program (build.mjs) with the page as its window (page.js), the site's files and the
// browser's own storage as its disk (files.js), and the site's games as its modules (games.js).
//
// SPDX-License-Identifier: MIT

import { createFiles } from './files.js';
import { createGames } from './games.js';
import { createPage } from './page.js';

/** How much of a thread's calls can be put by while it waits, and how large its stack is: the launcher's own has its own. */
const KEPT = 1 << 18, STACK = 1 << 20;
/** How long a thread may keep the page from its frames, in milliseconds. */
const LONG = 4;

/**
 * `program` is the launcher's WebAssembly, compiled. `games(id)` is where a game's own is. `setup(files)` puts the
 * files it starts with in place. Ends with the number the launcher ended with.
 */
export async function runLauncher({ canvas, program, args, env = {}, games, setup = () => {}, kept = null, saved, say = (line, fd) => (fd === 2 ? console.warn(line) : console.log(line)), ...more }) {
  let own = null, files = null, now = null, inside = 0;
  const memory = () => own.memory.buffer;
  const [NORMAL, LEAVING] = [0, 1];
  // leaves the thread that runs where it is until the promise is over; asked again from there, it gives what that came to
  function wait(start) {
    if (own.asyncify_get_state() === NORMAL) {
      if (inside) return null; // a game called back, and can't be left in the middle
      now.going = start();
      own.asyncify_start_unwind(now.kept);
      return undefined;
    }
    own.asyncify_stop_rewind();
    const got = now.came;
    now.came = undefined;
    return got ?? null;
  }
  // runs a thread to its end, letting go of the page whenever it waits
  async function run(thread, go) {
    thread.kept = own.malloc(KEPT + 8);
    const again = () => new Uint32Array(memory(), thread.kept, 2).set([thread.kept + 8, thread.kept + 8 + KEPT]);
    const step = () => {
      const top = own.__stack_pointer.value;
      now = thread;
      thread.since = performance.now();
      if (thread.at) own.__stack_pointer.value = thread.at;
      try { go(); } finally {
        // what's put by leaves the stack where it was in the middle of its calls
        thread.at = own.__stack_pointer.value;
        own.__stack_pointer.value = top;
      }
    };
    again();
    step();
    while (own.asyncify_get_state() === LEAVING) {
      own.asyncify_stop_unwind();
      thread.came = await thread.going;
      if (stopped) return;
      own.asyncify_start_rewind(thread.kept);
      step();
    }
    own.free(thread.kept);
  }
  let stopped = false, fail;
  const failed = new Promise((_, no) => { fail = no; });
  const sleeping = new Map(), rested = new MessageChannel(), resting = [];
  rested.port1.onmessage = () => resting.shift()();
  const threads = {
    start(at) {
      const stack = own.malloc(STACK);
      if (!stack) return 0;
      void Promise.resolve().then(() => run({ at: stack + STACK }, () => own.web_thread_run(at))).then(() => own.free(stack)).catch(fail);
      return 1;
    },
    sleep(at, was) {
      wait(() => (new Int32Array(memory(), at, 1)[0] !== was ? Promise.resolve() : new Promise(go => {
        if (!sleeping.has(at)) sleeping.set(at, []);
        sleeping.get(at).push(go);
      })));
    },
    wake(at) {
      const all = sleeping.get(at);
      sleeping.delete(at);
      all?.forEach(go => go());
    },
    rest() {
      if (own.asyncify_get_state() === NORMAL && (now.first || inside || performance.now() - now.since < LONG)) return;
      wait(() => new Promise(go => { resting.push(go); rested.port2.postMessage(0); }));
    },
  };
  const held = createGames({ url: games, own: () => own, wait });
  const call = held.imports.call;
  held.imports.call = (...all) => { inside++; try { return call(...all); } finally { inside--; } };
  files = createFiles({ args: ['dreamports', ...args], env, memory, wait, kept, saved, say });
  await setup(files);
  const { page, tell } = createPage({ canvas, memory, wait, files: () => files, ...more });
  own = (await WebAssembly.instantiate(program, { page, thread: threads, game: held.imports, wasi_snapshot_preview1: files.wasi })).exports;
  const over = Promise.race([run({ first: true }, () => own._start()).then(() => 0), failed]).catch(error => {
    if (error.ended === undefined) throw error;
    return error.ended;
  }).finally(() => { stopped = true; });
  return { over, tell, files, exports: own };
}

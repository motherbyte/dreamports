// Runs the launcher in a browser: its program (build.mjs) with the page as its window (page.js), the site's files and the
// browser's own storage as its disk (files.js), and the site's games as its modules (games.js).
//
// SPDX-License-Identifier: MIT

import { createFiles } from './files.js';
import { createGames } from './games.js';
import { createPage } from './page.js';

/** How much of the program's stack can be put by while it waits. */
const KEPT = 1 << 20;

/**
 * `program` is the launcher's WebAssembly, compiled. `games(id)` is where a game's own is. `setup(files)` puts the
 * files it starts with in place. Ends with the number the launcher ended with.
 */
export async function runLauncher({ canvas, program, args, env = {}, games, setup = () => {}, kept = null, say = (line, fd) => (fd === 2 ? console.warn(line) : console.log(line)), ...more }) {
  let own = null, files = null, place = 0, going = null, came;
  const memory = () => own.memory.buffer;
  const [NORMAL, LEAVING] = [0, 1];
  // leaves the program where it is until the promise is over; asked again from there, it gives what that came to
  function wait(start) {
    const now = own.asyncify_get_state();
    if (now === NORMAL) {
      if (inside) return null; // a game called back, and can't be left in the middle
      going = start();
      own.asyncify_start_unwind(place);
      return undefined;
    }
    own.asyncify_stop_rewind();
    const got = came;
    came = undefined;
    return got ?? null;
  }
  let inside = 0;
  const held = createGames({ url: games, own: () => own, wait });
  const call = held.imports.call;
  held.imports.call = (...all) => { inside++; try { return call(...all); } finally { inside--; } };
  files = createFiles({ args: ['dreamports', ...args], env, memory, wait, kept, say });
  await setup(files);
  const { page, tell } = createPage({ canvas, memory, wait, files: () => files, ...more });
  own = (await WebAssembly.instantiate(program, { page, game: held.imports, wasi_snapshot_preview1: files.wasi })).exports;
  place = own.malloc(KEPT + 8);
  new Uint32Array(memory(), place, 2).set([place + 8, place + 8 + KEPT]);
  const over = (async () => {
    try {
      own._start();
      while (own.asyncify_get_state() === LEAVING) {
        own.asyncify_stop_unwind();
        came = await going;
        own.asyncify_start_rewind(place);
        own._start();
      }
      return 0;
    } catch (error) {
      if (error.ended === undefined) throw error;
      return error.ended;
    }
  })();
  return { over, tell, files, exports: own };
}

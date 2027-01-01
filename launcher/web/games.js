// A game of the site's for the launcher to run (game.c): its own WebAssembly, the one its page plays, and the few calls
// the launcher makes into it.
//
// SPDX-License-Identifier: MIT

const words = new TextDecoder(), utf8 = new TextEncoder();

/** `url(id)` is where a game's module is, `own()` the launcher's exports, and `wait` as files.js has it. */
export function createGames({ url, own, wait, onGame = () => {} }) {
  const compiled = new Map();
  let game = null, why = '';
  const mine = (at, count) => new Uint8Array(own().memory.buffer, at, count);
  const text = at => {
    const all = new Uint8Array(own().memory.buffer);
    return words.decode(all.slice(at, all.indexOf(0, at)));
  };
  const number = address => `0x${(address >>> 0).toString(16).toUpperCase().padStart(8, '0')}`;
  const asked = {
    env: new Proxy({}, {
      get: (_, name) => (name === 'kit_no_twin'
        ? address => { throw new Error(`The game called ${number(address)}, which has no code in it yet`); }
        : () => { throw new Error(`The game called ${String(name)}, which has no code in it yet`); }),
    }),
    dreamports: {
      save_read: (at, size) => own().web_save_read(at, size),
      save_write: (at, size) => own().web_save_write(at, size),
      optional_size: slot => own().web_optional_size(slot) >>> 0,
      optional_read: (slot, offset, at, size) => own().web_optional_read(slot, offset, at, size) >>> 0,
      unlock: (at, size) => own().web_unlock(at, size),
    },
  };
  const get = async id => {
    if (!compiled.has(id)) {
      const answer = await fetch(url(id));
      if (!answer.ok) throw new Error(`The game's code isn't there (${answer.status})`);
      compiled.set(id, await WebAssembly.compile(await answer.arrayBuffer()));
    }
    return (await WebAssembly.instantiate(compiled.get(id), asked)).exports;
  };
  return {
    imports: {
      load(at) {
        const id = text(at);
        const got = wait(() => get(id).then(made => ({ made }), error => ({ error })));
        if (got === undefined) return 0;
        why = got.error?.message ?? '';
        game = got.made ?? null;
        if (game) onGame(id);
        return game ? 1 : 0;
      },
      free() { game = null; onGame(null); },
      has: at => (typeof game?.[text(at)] === 'function' ? 1 : 0),
      call(at, a, b, c, d, stopped) {
        const name = text(at);
        try {
          // as a computer's module says of a call it doesn't have (kit/c/host-module.c)
          if (!game?.[name]) throw new Error(`The game's module has nothing the program can call it by: ${name}`);
          if (name === 'dp_disc_track') return game[name](a >> 8, a & 255, b, c, d) | 0;
          return game[name](a, b, c, d) | 0;
        } catch (error) {
          why = error instanceof WebAssembly.RuntimeError ? `The game stopped: ${error.message}` : error.message;
          new DataView(own().memory.buffer).setInt32(stopped, 1, true);
          return 0;
        }
      },
      why(to, room) {
        const made = utf8.encode(why).subarray(0, room - 1);
        mine(to, made.length).set(made);
        mine(to + made.length, 1)[0] = 0;
      },
      size: () => game?.memory.buffer.byteLength ?? 0,
      get(at, to, count) {
        at >>>= 0; count >>>= 0;
        if (!game || at + count > game.memory.buffer.byteLength) return 0;
        mine(to, count).set(new Uint8Array(game.memory.buffer, at, count));
        return 1;
      },
      put(at, from, count) {
        at >>>= 0; count >>>= 0;
        if (!game || at + count > game.memory.buffer.byteLength) return 0;
        new Uint8Array(game.memory.buffer, at, count).set(mine(from, count));
        return 1;
      },
    },
  };
}

// A game of the site's for the launcher to run (game.c): its own WebAssembly, the one its page plays, and the few calls
// the launcher makes into it.
//
// SPDX-License-Identifier: MIT

const words = new TextDecoder(), utf8 = new TextEncoder();

/** `url(id)` is where a game's module is, `own()` the launcher's exports, and `wait` as files.js has it. */
export function createGames({ url, own, wait, onGame = () => {} }) {
  const compiled = new Map();
  let game = null, why = '', romAt = 0, romSize = 0, slices = null, tailStart = 0;
  const mine = (at, count) => new Uint8Array(own().memory.buffer, at, count);
  const text = at => {
    const all = new Uint8Array(own().memory.buffer);
    return words.decode(all.slice(at, all.indexOf(0, at)));
  };
  const sameBytes = (buf, a, b, n) => {
    const view = new Uint8Array(buf);
    for (let i = 0; i < n; i++) if (view[a + i] !== view[b + i]) return false;
    return true;
  };
  const computeSlices = () => {
    if (!game) { slices = null; tailStart = 0; return; }
    const buf = game.memory.buffer;
    const memSize = buf.byteLength;
    const list = [];
    const push = (start, end) => {
      if (end > start && start < memSize) list.push([start >>> 0, Math.min(end, memSize) >>> 0]);
    };
    if (romSize > 0) {
      const edge = Math.min(64, romSize);
      const isGba = memSize >= 0x08000000 + romSize &&
        romAt + romSize <= 0x02000000 &&
        sameBytes(buf, romAt, 0x08000000, edge) &&
        sameBytes(buf, romAt + romSize - edge, 0x08000000 + romSize - edge, edge);
      if (isGba) {
        push(0, romAt);
        const lowStart = romAt + romSize;
        const u32 = new Uint32Array(buf, 0, 0x02000000 >>> 2);
        let lastNz = lowStart;
        const lowIdx = lowStart >>> 2;
        for (let i = (0x02000000 >>> 2) - 1; i >= lowIdx; i--) {
          if (u32[i] !== 0) { lastNz = Math.max(lowStart, (i + 1) << 2); break; }
        }
        const lowEnd = Math.min(0x02000000, ((lastNz + 0xFFFF) & ~0xFFFF) + 0x10000);
        push(lowStart, lowEnd);
        push(0x02000000, 0x02040000);
        push(0x03000000, 0x03008000);
        push(0x04000000, 0x04000400);
        push(0x05000000, 0x05000400);
        push(0x06000000, 0x06018000);
        push(0x07000000, 0x07000400);
        tailStart = 0x08000000 + romSize;
      } else {
        push(0, romAt);
        tailStart = romAt + romSize;
      }
    } else {
      tailStart = 0;
    }
    slices = list;
  };
  const stateSize = () => {
    if (!game) return 0;
    const memSize = game.memory.buffer.byteLength;
    if (!slices) return memSize;
    let total = 0;
    for (const [s, e] of slices) total += e - s;
    if (memSize > tailStart) total += memSize - tailStart;
    return total >>> 0;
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
        romAt = 0; romSize = 0; slices = null; tailStart = 0;
        if (game) onGame(id);
        return game ? 1 : 0;
      },
      free() { game = null; romAt = 0; romSize = 0; slices = null; tailStart = 0; onGame(null); },
      has: at => (typeof game?.[text(at)] === 'function' ? 1 : 0),
      call(at, a, b, c, d, stopped) {
        const name = text(at);
        try {
          // as a computer's module says of a call it doesn't have (kit/c/host-module.c)
          if (!game?.[name]) throw new Error(`The game's module has nothing the program can call it by: ${name}`);
          if (name === 'dp_disc_track') return game[name](a >> 8, a & 255, b, c, d) | 0;
          const out = game[name](a, b, c, d) | 0;
          if (name === 'dp_rom') { romAt = out >>> 0; romSize = a >>> 0; slices = null; tailStart = 0; }
          else if (name === 'dp_start') computeSlices();
          return out;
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
      state_size: () => stateSize(),
      state_get(to, cap) {
        cap >>>= 0;
        if (!game) return 0;
        const buf = game.memory.buffer;
        const memSize = buf.byteLength;
        const want = Math.min(cap, stateSize());
        const dst = mine(to, want);
        let off = 0;
        const list = slices ?? [];
        for (const [s, e] of list) {
          const n = Math.min(e - s, want - off);
          if (n <= 0) break;
          dst.set(new Uint8Array(buf, s, n), off);
          off += n;
        }
        const tStart = slices ? tailStart : 0;
        if (memSize > tStart && off < want) {
          const n = Math.min(memSize - tStart, want - off);
          dst.set(new Uint8Array(buf, tStart, n), off);
          off += n;
        }
        return off >>> 0;
      },
      state_put(from, size) {
        size >>>= 0;
        if (!game) return 0;
        const buf = game.memory.buffer;
        const memSize = buf.byteLength;
        const src = mine(from, size);
        let off = 0;
        const list = slices ?? [];
        for (const [s, e] of list) {
          const n = Math.min(e - s, size - off);
          if (n <= 0) break;
          new Uint8Array(buf, s, n).set(src.subarray(off, off + n));
          off += n;
        }
        const tStart = slices ? tailStart : 0;
        if (memSize > tStart && off < size) {
          const n = Math.min(memSize - tStart, size - off);
          new Uint8Array(buf, tStart, n).set(src.subarray(off, off + n));
          off += n;
        }
        return 1;
      },
    },
  };
}

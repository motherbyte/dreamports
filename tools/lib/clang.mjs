// The compiler for WebAssembly every tool here builds C with, Clang and its linker, as `npm ci` brings them
// (@yowasp/clang): LLVM built to WebAssembly itself, with the JavaScript its maker generates around it. It's loaded
// here and nowhere else, as it's made faster as it loads (#2666).
//
// Clang writes a syntax tree (gba/stack.mjs) three or four bytes at a time, and each write went through the generated
// JavaScript's layers: a call into a second module, a stream looked up, the bytes copied and a promise's bookkeeping,
// with a line of debugging made up and thrown away at each step. A file's tree is millions of writes, so the 0.2 seconds
// Clang takes were 10 to 15. Here what it writes to its output and its errors is gathered in one buffer as it's
// written, straight from its memory, and handed over when the buffer fills, when the other of the two is written to, and
// when the compiler ends. What's written, to which and in what order stay the same, and so do the files it makes.
//
// The JavaScript is changed as Node loads it, and only when every piece to change is there exactly once, as it is in the
// version package.json pins. Another version loads as it comes, slower and just as right (`gathers` tells which).

import { registerHooks } from 'node:module';

const BUNDLE = '/@yowasp/clang/gen/bundle.js';

// what to change in it, each [the text as it is, the text instead]
const CHANGES = [
  // the debugging lines, made up at every step of every write and printed only when JCO_DEBUG is set
  [`const _debugLog = (...args) => {
    if (!globalThis?.process?.env?.JCO_DEBUG) {
      return;
    }
    console.debug(...args);
  };`, 'const _debugLog = () => {};'],
  // the compiler's own module is given a write that gathers, for its output (1) and its errors (2) alone
  ['    ({ exports: exports1 } = yield instantiateCore(yield module0, {', `    const gathering = dreamportsGather(exports0["16"], () => exports1.memory, [null, getStdout(), getStderr()]);
    ({ exports: exports1 } = yield instantiateCore(yield module0, {`],
  ['fd_write: exports0["16"],', 'fd_write: gathering.write,'],
  // and what's left is handed over once the compiler ends, or stops
  [`    const run023 = {
      run
    };`, `    const run023 = {
      run() {
        try {
          return run();
        } finally {
          gathering.end();
        }
      }
    };`],
  // a file it writes grows by as much again when it's full, and not by each 4 KB written, all of it copied each time
  [`    const newData = new Uint8Array(Math.max(this.file.data.length, offset + contents.length));
    newData.set(this.file.data);
    newData.subarray(offset).set(contents);
    this.file.data = newData;`, `    const end = Math.max(this.file.data.length, offset + contents.length);
    let room = this.file.room;
    if (!room || room.buffer !== this.file.data.buffer || room.length < end) {
      room = this.file.room = new Uint8Array(Math.max(end, this.file.data.length * 2));
      room.set(this.file.data);
    }
    // what's between its end and here is nothing, whatever the room held there before it was cut short
    if (offset > this.file.data.length) room.fill(0, this.file.data.length, offset);
    room.set(contents, offset);
    this.file.data = room.subarray(0, end);`],
  // and is given back at its own size, while a file it was given and left alone comes back as the bytes it came as,
  // not read through each time to give it as text where it is
  ['      files[filename] = new File(tree[filename]);', `    {
      files[filename] = new File(tree[filename]);
      files[filename].given = files[filename].data;
    }`],
  ['      tree[filename] = decodeASCII && isASCII(entry.data) ? new TextDecoder().decode(entry.data) : entry.data;', `      tree[filename] = entry.data === entry.given ? entry.data
        : decodeASCII && isASCII(entry.data) ? new TextDecoder().decode(entry.data) : entry.room ? entry.data.slice() : entry.data;`],
];

// The write itself, as the compiler's module calls it (WASI's fd_write): `count` pieces, each an address and a size
// from `pieces` on, whose total goes at `written`. One of these is made for each run of the compiler, so two runs
// at once in one program don't share a buffer.
const GATHER = `
function dreamportsGather(through, memoryOf, streams) {
  let view = null, bytes = null, held = new Uint8Array(1 << 16), used = 0, to = 0;
  const end = () => {
    if (!used) return;
    const whole = held.slice(0, used);
    used = 0;
    streams[to].blockingWriteAndFlush(whole);
  };
  const write = (fd, pieces, count, written) => {
    if (fd !== 1 && fd !== 2) return through(fd, pieces, count, written);
    // its memory, looked at again once it has grown, which leaves the view it had empty
    if (bytes === null || bytes.length === 0) {
      const { buffer } = memoryOf();
      view = new DataView(buffer);
      bytes = new Uint8Array(buffer);
    }
    if (to !== fd) {
      end();
      to = fd;
    }
    let all = 0;
    for (let i = 0; i < count; i++) {
      const at = view.getUint32(pieces + i * 8, true), size = view.getUint32(pieces + i * 8 + 4, true);
      if (used + size > held.length) {
        // room for as much again, up to 16 MB, so a long tree is a few pieces and a short message holds little
        if (held.length < 1 << 24 || size > held.length) {
          const more = new Uint8Array(Math.max(held.length * 2, used + size));
          more.set(held.subarray(0, used));
          held = more;
        } else end();
      }
      if (size < 32) for (let j = 0; j < size; j++) held[used + j] = bytes[at + j];
      else held.set(bytes.subarray(at, at + size), used);
      used += size;
      all += size;
    }
    view.setUint32(written, all, true);
    return 0;
  };
  return { write, end };
}
`;

/** The compiler's JavaScript with its writes gathered, or null when any piece to change isn't there exactly once. */
export function gathered(source) {
  let changed = source;
  for (const [from, to] of CHANGES) {
    const at = changed.indexOf(from);
    if (at < 0 || changed.indexOf(from, at + 1) >= 0) return null;
    changed = changed.slice(0, at) + to + changed.slice(at + from.length);
  }
  return changed + GATHER;
}

let loading = null, gathers = false;

/** The compiler, ready to run, with its files read: { runClang, runLLVM, gathers }, as @yowasp/clang gives the first
 *  two, and whether its writes are gathered. It throws when it isn't installed. */
export function loadClang() {
  loading ??= (async () => {
    // only while it loads, and only in this thread, as a hook is a thread's own
    const hook = registerHooks({
      load(url, context, next) {
        const loaded = next(url, context);
        if (!url.endsWith(BUNDLE) || !loaded.source) return loaded;
        const source = gathered(Buffer.from(loaded.source).toString('utf8'));
        gathers = source !== null;
        return gathers ? { ...loaded, source } : loaded;
      },
    });
    let runClang, runLLVM;
    try {
      ({ runClang, runLLVM } = await import('@yowasp/clang'));
    } catch {
      loading = null;
      throw new Error('The compiler for WebAssembly isn\'t here: run npm ci in the repository\'s folder first.');
    } finally {
      hook.deregister();
    }
    // its files, read once from node_modules, quietly
    await runLLVM(null, {}, { fetchProgress: () => {} });
    return { runClang, runLLVM, gathers };
  })();
  return loading;
}

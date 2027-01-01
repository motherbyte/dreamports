// The files the launcher reads and writes, in a browser: what the C library under it asks of its system (WASI's
// preview 1), answered from memory. A file of the site's is got when it's first opened, a player's own copy is read a
// piece at a time where it lies, and what's under /profile/ is kept in the browser.
//
// SPDX-License-Identifier: MIT

const OK = 0, BADF = 8, EXIST = 20, INVAL = 28, ISDIR = 31, NOENT = 44, NOTDIR = 54, NOTEMPTY = 55, NOTSUP = 58, IO = 29;
const DIR = 3, FILE = 4, CHAR = 2;
/** The largest copy that's read whole when it's opened: any cartridge, which a game reads in the middle of a frame. */
const WHOLE = 64 << 20;
const utf8 = new TextEncoder(), words = new TextDecoder();

const clean = path => {
  const parts = [];
  for (const part of path.split('/')) {
    if (part === '..') parts.pop();
    else if (part && part !== '.') parts.push(part);
  }
  return `/${parts.join('/')}`;
};
const parentOf = path => path.slice(0, path.lastIndexOf('/')) || '/';
const nameOf = path => path.slice(path.lastIndexOf('/') + 1);

/**
 * `args` and `env` are the program's. `memory()` gives its memory as it is now, and `wait(promise)` leaves the program
 * until the promise is over, then gives what it came to (launcher.js). `kept` is where what it writes under /profile/
 * goes: { put(path, bytes), remove(path) }.
 */
export function createFiles({ args, env = {}, memory, wait, kept = null, saved = () => {}, say = () => {} }) {
  const files = new Map([['/', { dir: true, names: new Set() }]]);
  const open = new Map(), missing = new Set();
  let next = 4;

  function folder(path) {
    const found = files.get(path);
    if (found) return found;
    const made = { dir: true, names: new Set(), at: Date.now() };
    files.set(path, made);
    folder(parentOf(path)).names.add(nameOf(path));
    return made;
  }
  function add(path, file) {
    const at = clean(path);
    folder(parentOf(at)).names.add(nameOf(at));
    files.set(at, { at: Date.now(), ...file });
    return files.get(at);
  }
  /** A file whose bytes are here. */
  const put = (path, given) => {
    const held = typeof given === 'string' ? utf8.encode(given) : given;
    return add(path, { bytes: held, size: held.length });
  };
  /** A file of the site's, got when it's first opened. */
  const link = (path, url, size = 0) => add(path, { url, size });
  /** A Blob, such as the player's own copy, read where it lies. */
  const blob = (path, held) => add(path, { blob: held, size: held.size });
  const drop = path => {
    files.delete(path);
    files.get(parentOf(path))?.names.delete(nameOf(path));
  };
  const size = file => (file.bytes ? file.size : file.blob ? file.blob.size : file.size);
  const keeps = path => kept && path.startsWith('/profile/');
  const keep = path => {
    const file = files.get(path);
    if (path.startsWith('/saved/') && file?.bytes && !/\.tmp/.test(path)) saved(nameOf(path), file.bytes.slice(0, file.size));
    if (keeps(path) && file?.bytes) kept.put(path, file.bytes.slice(0, file.size));
  };

  const view = () => new DataView(memory());
  const bytes = (at, count) => new Uint8Array(memory(), at, count);
  const text = (at, count) => words.decode(bytes(at, count).slice());
  const stat = (at, file, dir) => {
    const v = view();
    for (let i = 0; i < 64; i += 8) v.setBigUint64(at + i, 0n, true);
    v.setUint8(at + 16, dir ? DIR : FILE);
    v.setBigUint64(at + 24, 1n, true);
    v.setBigUint64(at + 32, BigInt(dir ? 0 : size(file)), true);
    const when = BigInt(Math.floor(file.at ?? 0)) * 1000000n;
    for (const i of [40, 48, 56]) v.setBigUint64(at + i, when, true);
  };
  const pieces = (at, count) => {
    const v = view(), all = [];
    for (let i = 0; i < count; i++) all.push([v.getUint32(at + i * 8, true), v.getUint32(at + i * 8 + 4, true)]);
    return all;
  };
  const strings = list => ({
    sizes(count, total) {
      view().setUint32(count, list.length, true);
      view().setUint32(total, list.reduce((sum, each) => sum + utf8.encode(each).length + 1, 0), true);
      return OK;
    },
    get(pointers, at) {
      for (const each of list) {
        const made = utf8.encode(`${each}\0`);
        view().setUint32(pointers, at, true);
        bytes(at, made.length).set(made);
        pointers += 4;
        at += made.length;
      }
      return OK;
    },
  });
  const words1 = strings(args), words2 = strings(Object.entries(env).map(pair => pair.join('=')));
  const at = (fd, path, count) => {
    const base = fd === 3 ? '/' : open.get(fd)?.path;
    return base === undefined ? null : clean(`${base}/${text(path, count)}`);
  };
  let line = '';

  const wasi = {
    args_sizes_get: (count, total) => words1.sizes(count, total),
    args_get: (pointers, to) => words1.get(pointers, to),
    environ_sizes_get: (count, total) => words2.sizes(count, total),
    environ_get: (pointers, to) => words2.get(pointers, to),
    clock_res_get(_id, to) { view().setBigUint64(to, 1000000n, true); return OK; },
    clock_time_get(id, _precision, to) {
      const now = id === 0 ? Date.now() : performance.now();
      view().setBigUint64(to, BigInt(Math.round(now * 1e6)), true);
      return OK;
    },
    random_get(to, count) {
      for (let i = 0; i < count; i += 65536) crypto.getRandomValues(bytes(to + i, Math.min(65536, count - i)));
      return OK;
    },
    sched_yield: () => OK,
    poll_oneoff(_in, _out, count, to) { view().setUint32(to, count, true); return OK; },
    proc_exit(code) { throw Object.assign(new Error(`The launcher ended (${code}).`), { ended: code }); },

    fd_prestat_get(fd, to) {
      if (fd !== 3) return BADF;
      view().setUint32(to, 0, true);
      view().setUint32(to + 4, 1, true);
      return OK;
    },
    fd_prestat_dir_name(fd, to) {
      if (fd !== 3) return BADF;
      bytes(to, 1)[0] = 47;
      return OK;
    },
    fd_fdstat_get(fd, to) {
      const held = open.get(fd), v = view();
      if (fd > 3 && !held) return BADF;
      v.setUint8(to, fd < 3 ? CHAR : fd === 3 || held.file.dir ? DIR : FILE);
      v.setUint8(to + 1, 0);
      v.setUint16(to + 2, held?.append ? 1 : 0, true);
      v.setBigUint64(to + 8, 0xFFFFFFFFFFFFFFFFn, true);
      v.setBigUint64(to + 16, 0xFFFFFFFFFFFFFFFFn, true);
      return OK;
    },
    fd_fdstat_set_flags: () => OK,
    fd_filestat_get(fd, to) {
      if (fd < 3) { stat(to, { bytes: null, size: 0 }, false); return OK; }
      const file = fd === 3 ? files.get('/') : open.get(fd)?.file;
      if (!file) return BADF;
      stat(to, file, file.dir);
      return OK;
    },
    fd_filestat_set_size(fd, count) {
      const held = open.get(fd);
      if (!held) return BADF;
      grow(held.file, Number(count));
      held.file.size = Number(count);
      held.wrote = true;
      return OK;
    },
    fd_filestat_set_times: () => OK,
    path_filestat_set_times: () => OK,
    fd_advise: () => OK,
    fd_allocate: () => NOTSUP,
    fd_datasync: () => OK,
    fd_sync: () => OK,
    fd_close(fd) {
      const held = open.get(fd);
      if (!held) return BADF;
      open.delete(fd);
      if (held.wrote && files.get(held.path) === held.file) keep(held.path);
      return OK;
    },
    fd_seek(fd, offset, whence, to) {
      const held = open.get(fd);
      if (!held) return BADF;
      const from = whence === 0 ? 0 : whence === 1 ? held.at : size(held.file);
      const at2 = from + Number(offset);
      if (at2 < 0) return INVAL;
      held.at = at2;
      view().setBigUint64(to, BigInt(at2), true);
      return OK;
    },
    fd_tell(fd, to) {
      const held = open.get(fd);
      if (!held) return BADF;
      view().setBigUint64(to, BigInt(held.at), true);
      return OK;
    },
    fd_read: (fd, at2, count, to) => read(fd, at2, count, null, to),
    fd_pread: (fd, at2, count, offset, to) => read(fd, at2, count, Number(offset), to),
    fd_write: (fd, at2, count, to) => write(fd, at2, count, null, to),
    fd_pwrite: (fd, at2, count, offset, to) => write(fd, at2, count, Number(offset), to),
    fd_readdir(fd, to, room, cookie, used) {
      const held = open.get(fd), file = fd === 3 ? files.get('/') : held?.file, path = fd === 3 ? '/' : held?.path;
      if (!file?.dir) return NOTDIR;
      const names = ['.', '..', ...[...file.names].sort()];
      let filled = 0;
      for (let i = Number(cookie); i < names.length && filled < room; i++) {
        const name = utf8.encode(names[i]), entry = new Uint8Array(24 + name.length), v = new DataView(entry.buffer);
        v.setBigUint64(0, BigInt(i + 1), true);
        v.setBigUint64(8, BigInt(i + 1), true);
        v.setUint32(16, name.length, true);
        v.setUint8(20, i < 2 || files.get(clean(`${path}/${names[i]}`))?.dir ? DIR : FILE);
        entry.set(name, 24);
        const part = entry.subarray(0, room - filled);
        bytes(to + filled, part.length).set(part);
        filled += part.length;
      }
      view().setUint32(used, filled, true);
      return OK;
    },
    fd_renumber: () => NOTSUP,

    path_open(fd, _look, name, count, how, _rights, _inheriting, flags, to) {
      const path = at(fd, name, count);
      if (path === null) return BADF;
      let file = files.get(path);
      if (how & 2 && file && !file.dir) return NOTDIR;
      if (how & 1 && how & 4 && file) return EXIST;
      if (!file) {
        if (!(how & 1)) { missing.add(path); return NOENT; }
        if (!files.get(parentOf(path))?.dir) return NOENT;
        file = add(path, { bytes: new Uint8Array(0), size: 0 });
      }
      const take = () => {
        if (how & 8 && !file.dir) { file.bytes = new Uint8Array(0); file.size = 0; file.url = null; file.at = Date.now(); }
        const given = next++;
        open.set(given, { path, file, at: 0, append: Boolean(flags & 1), wrote: Boolean(how & 9) });
        view().setUint32(to, given, true);
        return OK;
      };
      // what's over was asked for here, so the program is still where it was, and this is asked once more
      const small = file.blob?.size <= WHOLE;
      if (!(file.url || small) || file.bytes || how & 8) return take();
      const got = wait(() => (small ? file.blob.arrayBuffer().then(whole => new Uint8Array(whole))
        : fetch(file.url).then(async answer => (answer.ok ? new Uint8Array(await answer.arrayBuffer()) : null))).catch(() => null));
      if (got === undefined) return OK;
      if (!got) return IO;
      file.bytes = got;
      file.size = got.length;
      return take();
    },
    path_filestat_get(fd, _look, name, count, to) {
      const path = at(fd, name, count), file = path === null ? null : files.get(path);
      if (!file) { if (path) missing.add(path); return NOENT; }
      stat(to, file, file.dir);
      return OK;
    },
    path_create_directory(fd, name, count) {
      const path = at(fd, name, count);
      if (path === null) return BADF;
      if (files.has(path)) return EXIST;
      if (!files.get(parentOf(path))?.dir) return NOENT;
      folder(path);
      return OK;
    },
    path_remove_directory(fd, name, count) {
      const path = at(fd, name, count), file = files.get(path);
      if (!file) return NOENT;
      if (!file.dir) return NOTDIR;
      if (file.names.size) return NOTEMPTY;
      drop(path);
      return OK;
    },
    path_unlink_file(fd, name, count) {
      const path = at(fd, name, count), file = files.get(path);
      if (!file) return NOENT;
      if (file.dir) return ISDIR;
      drop(path);
      if (keeps(path)) kept.remove(path);
      return OK;
    },
    path_rename(fd, name, count, fd2, name2, count2) {
      const from = at(fd, name, count), to = at(fd2, name2, count2), file = files.get(from);
      if (!file) return NOENT;
      if (from === to) return OK;
      if (!files.get(parentOf(to))?.dir) return NOENT;
      if (file.dir) {
        for (const [path, each] of [...files]) {
          if (!path.startsWith(`${from}/`)) continue;
          files.delete(path);
          files.set(to + path.slice(from.length), each);
          if (keeps(path)) kept.remove(path);
          keep(to + path.slice(from.length));
        }
      }
      drop(from);
      files.set(to, file);
      files.get(parentOf(to)).names.add(nameOf(to));
      for (const held of open.values()) if (held.file === file) held.path = to;
      if (keeps(from)) kept.remove(from);
      keep(to);
      return OK;
    },
    path_link: () => NOTSUP,
    path_symlink: () => NOTSUP,
    path_readlink: () => INVAL,
    sock_accept: () => NOTSUP, sock_recv: () => NOTSUP, sock_send: () => NOTSUP, sock_shutdown: () => NOTSUP,
  };

  function grow(file, need) {
    if (file.bytes && file.bytes.length >= need) return;
    const more = new Uint8Array(Math.max(need, (file.bytes?.length ?? 0) * 2));
    if (file.bytes) more.set(file.bytes.subarray(0, file.size));
    file.bytes = more;
  }
  function read(fd, at2, count, offset, to) {
    const held = open.get(fd);
    if (fd === 0) { view().setUint32(to, 0, true); return OK; }
    if (!held) return BADF;
    if (held.file.dir) return ISDIR;
    const all = pieces(at2, count), room = all.reduce((sum, [, n]) => sum + n, 0);
    const from = offset ?? held.at, left = Math.max(0, Math.min(room, size(held.file) - from));
    let source;
    if (held.file.bytes) source = held.file.bytes.subarray(from, from + left);
    else if (!left) source = new Uint8Array(0);
    else {
      source = piece(held.file, from, left);
      if (source === undefined) return OK;
      if (!source) return IO;
    }
    let done = 0;
    for (const [where, n] of all) {
      const part = source.subarray(done, done + n);
      bytes(where, part.length).set(part);
      done += part.length;
    }
    if (offset === null) held.at += done;
    view().setUint32(to, done, true);
    return OK;
  }
  // a piece of a copy that lies outside, got a megabyte at a time
  const AHEAD = 1 << 20;
  function piece(file, from, count) {
    const near = file.near;
    if (near && from >= near.from && from + count <= near.from + near.bytes.length) return near.bytes.subarray(from - near.from, from - near.from + count);
    const got = wait(() => file.blob.slice(from, from + Math.max(count, AHEAD)).arrayBuffer().then(b => new Uint8Array(b)).catch(() => null));
    if (!got) return got;
    file.near = { from, bytes: got };
    return got.subarray(0, count);
  }
  function write(fd, at2, count, offset, to) {
    const all = pieces(at2, count);
    let done = 0;
    if (fd === 1 || fd === 2) {
      for (const [where, n] of all) { line += text(where, n); done += n; }
      const lines = line.split('\n');
      line = lines.pop();
      lines.forEach(each => say(each, fd));
    } else {
      const held = open.get(fd);
      if (!held) return BADF;
      const file = held.file;
      let where = offset ?? (held.append ? file.size : held.at);
      for (const [from, n] of all) {
        grow(file, where + n);
        file.bytes.set(bytes(from, n), where);
        where += n;
        done += n;
        file.size = Math.max(file.size, where);
      }
      file.at = Date.now();
      held.wrote = true;
      if (offset === null) held.at = where;
    }
    view().setUint32(to, done, true);
    return OK;
  }

  return { wasi, put, link, blob, folder: path => folder(clean(path)), has: path => files.has(path), get: path => files.get(path), drop, missing, all: files };
}

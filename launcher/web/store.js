// What the launcher keeps in a browser between visits: everything under /profile/, as its folder on a computer, and the
// copies a player has it remember, which a browser lets no page find again by their place on the computer. It's kept in
// this browser's own storage (IndexedDB) and sent nowhere. What the site kept before it ran the launcher itself (#3090)
// is brought over once: saves, copies, achievements and settings.
//
// SPDX-License-Identifier: MIT

const NAME = 'dreamports-launcher', FILES = 'files';
const COPIES = '/profile/copies.tsv', BROUGHT = '/profile/.brought';

const asked = request => new Promise((done, no) => {
  request.onsuccess = () => done(request.result);
  request.onerror = () => no(request.error);
});
const opened = (name, store) => {
  const request = indexedDB.open(name, 1);
  request.onupgradeneeded = () => request.result.createObjectStore(store);
  return asked(request);
};

/** Resolves to { fill(files), put(path, bytes), remove(path), done() }, as files.js takes it. */
export async function openStore() {
  // a private window or a full disk: the launcher still runs, and keeps what it's told for as long as it's open
  const db = await opened(NAME, FILES).catch(() => null);
  const inside = (mode, act) => {
    if (!db) return Promise.resolve(null);
    try { return asked(act(db.transaction(FILES, mode).objectStore(FILES))).catch(() => null); } catch { return Promise.resolve(null); }
  };
  let files = null, going = Promise.resolve();
  const then = act => { going = going.then(act, act); };
  const copiesIn = bytes => new Set(new TextDecoder().decode(bytes).split('\n').map(line => line.split('\t')[4]).filter(path => path?.startsWith('/picked/')));
  async function keepCopies(bytes) {
    const wanted = copiesIn(bytes), here = new Set((await inside('readonly', s => s.getAllKeys())) ?? []);
    for (const path of wanted) {
      const file = files.get(path);
      if (here.has(path) || !file) continue;
      await inside('readwrite', s => s.put(file.blob ?? new Blob([file.bytes.slice(0, file.size)]), path));
      void navigator.storage?.persist?.().catch(() => {});
    }
    for (const path of here) if (path.startsWith('/picked/') && !wanted.has(path)) await inside('readwrite', s => s.delete(path));
  }
  return {
    async fill(into, brought = {}) {
      files = into;
      const [paths, all] = await Promise.all([inside('readonly', s => s.getAllKeys()), inside('readonly', s => s.getAll())]);
      paths?.forEach((path, i) => (all[i] instanceof Blob ? files.blob(path, all[i]) : files.put(path, all[i])));
      if (files.get(BROUGHT)) return;
      await bring(files, brought);
      files.put(BROUGHT, '1');
      for (const [path, file] of files.all) if (path.startsWith('/profile/') && file.bytes) this.put(path, file.bytes.slice(0, file.size));
    },
    put(path, bytes) {
      then(() => inside('readwrite', s => s.put(bytes, path)));
      if (path === COPIES) then(() => keepCopies(bytes));
    },
    remove: path => then(() => inside('readwrite', s => s.delete(path))),
    done: () => going,
  };
}

/* ---- What the site kept before ---- */
const SETTINGS = { theme: 'theme', motion: 'motion', transition: 'transition', 'logo-pose': 'logo_pose', 'logo-colour': 'logo_colour' };
// Sonic Advance's own names, from before the others
const OLD = { 'sonic-advance': { save: 'onsoku.save', achievements: 'onsoku.achievements', copies: { rom: 'main', sa2: 'sonic-advance-2', rush: 'sonic-rush' } } };
const hex = bytes => [...new Uint8Array(bytes)].map(each => each.toString(16).padStart(2, '0')).join('');
const plain = text => String(text).replace(/[\t\n\r\\]/g, '_');

/** `games` are the site's, by name, each { versions: { sha1: name }, extras: { 'its old key': 'its own name' } }. */
async function bring(files, { games = {}, storage = globalThis.localStorage } = {}) {
  const read = key => { try { return storage.getItem(key); } catch { return null; } };
  const earned = [], copies = [], settings = [];
  for (const [id, { versions = {}, extras = {} }] of Object.entries(games)) {
    const own = OLD[id] ?? {};
    const save = read(own.save ?? `${id}-c-save`);
    if (save) try { files.put(`/profile/saves/${id}.sav`, Uint8Array.from(atob(save), c => c.charCodeAt(0))); } catch { /* not a save */ }
    try {
      for (const [name, at] of Object.entries(JSON.parse(read(own.achievements ?? `${id}.achievements`) ?? '{}'))) {
        if (/^[\w.-]+$/.test(name) && Number.isFinite(at)) earned.push(JSON.stringify({ game: id, id: name, timestamp: Math.round(at) }));
      }
    } catch { /* not a list of them */ }
    for (const [key, extra] of Object.entries(extras)) {
      const on = read(key);
      if (on !== null) settings.push(`extra.${id}.${extra}\t${on === '1' ? 1 : 0}`);
    }
    for (const [key, slot] of Object.entries(own.copies ?? { rom: 'main' })) {
      const copy = await oldCopy(id, key);
      if (!copy) continue;
      const path = `/picked/before/${id}/${slot}/${plain(copy.name || 'copy')}`;
      const sha1 = hex(await crypto.subtle.digest('SHA-1', copy.buffer).catch(() => new ArrayBuffer(0)));
      if (!sha1) continue;
      files.put(path, new Uint8Array(copy.buffer));
      copies.push([id, slot, sha1, versions[sha1] ?? '', path].join('\t'));
    }
  }
  for (const [key, name] of Object.entries(SETTINGS)) if (read(`dreamports:${key}`)) settings.push(`${name}\t${plain(read(`dreamports:${key}`))}`);
  if (read('dreamports:sound')) settings.push(`menu_sounds\t${read('dreamports:sound') === 'on' ? 1 : 0}`);
  if (read('dreamports:unfinished') === 'show') settings.push('early_dreamports\t1');
  if (earned.length && !files.get('/profile/achievements.jsonl')) files.put('/profile/achievements.jsonl', `${earned.join('\n')}\n`);
  if (copies.length && !files.get(COPIES)) files.put(COPIES, `dp-copies-v1\n${copies.join('\n')}\n`);
  if (settings.length && !files.get('/profile/settings.tsv')) files.put('/profile/settings.tsv', `dp-settings-v1\n${settings.join('\n')}\n`);
}
// a copy a game's page kept, in a database of the game's own (kit/gba/rom/store.js)
async function oldCopy(id, key) {
  try {
    const known = await indexedDB.databases?.();
    if (known && !known.some(each => each.name === id)) return null;
    const db = await opened(id, 'rom');
    try { return (await asked(db.transaction('rom').objectStore('rom').get(key))) ?? null; } finally { db.close(); }
  } catch {
    return null;
  }
}

// The launcher on the site (launcher/README.md, In a browser): gets its program and the list of what's on its disk (disk.mjs), opens it at the
// place the page's address names, and keeps the address with the player from there.
//
// SPDX-License-Identifier: MIT

import { runLauncher } from './launcher.js';
import { openStore } from './store.js';

/** Where the launcher's own are, and the server it knows the site by. */
const AT = new URL('.', import.meta.url), SITE = 'https://dreamports.net';
const get = path => fetch(new URL(path, AT)).then(answer => { if (!answer.ok) throw new Error(`${path}: ${answer.status}`); return answer; });

/** The launcher's place for an address, and back (place.h). */
export const placeOf = path => {
  const [first, id, more] = path.split('/').filter(Boolean);
  const game = first === 'dreamports' ? id?.replace(/-dreamport$/, '') : id; // src/lib/entries.mjs, pageOf
  if (first === 'make') return game ? `make/${game}` : 'make';
  if (first === 'about' || first === 'profile') return first;
  if (first === 'dreamports' && game) return more === 'achievements' ? `achievements/${game}` : `game/${game}`;
  return '';
};
export const addressOf = place => {
  const [what, game] = place.split('/');
  if (what === 'make') return game ? `/make/${game}/` : '/make/';
  if (what === 'about' || what === 'profile') return `/${what}/`;
  if (what === 'achievements') return `/dreamports/${game}-dreamport/achievements/`;
  if (what === 'game' || what === 'playing') return `/dreamports/${game}-dreamport/`;
  return '/';
};
const WORDS = { make: 'Make', about: 'About', profile: 'Profile' };
const titleOf = (place, games) => {
  const [what, game] = place.split('/'), title = games[game]?.title;
  const words = title ? (what === 'make' ? `${title} · Make` : what === 'achievements' ? `${title} · Achievements` : title) : WORDS[what];
  return words ? `${words} · Dreamports` : 'Dreamports · Enhanced fan ports of classic games';
};
const depthOf = place => (!place || place === 'make' ? 0 : place.startsWith('playing') || place.startsWith('achievements') ? 2 : 1);

/** Runs it in `canvas`. `shown()` is called once its first picture is there. Ends when the player quits it. */
export async function startLauncher({ canvas, shown = () => {} }) {
  const [program, disk, store] = await Promise.all([
    get('launcher.wasm').then(answer => answer.arrayBuffer()).then(bytes => WebAssembly.compile(bytes)),
    get('disk.json').then(answer => answer.json()),
    openStore(),
  ]);
  // each screen the player goes into is a step in the browser's history, and out of it is a step back
  let tell = null, back = null, now = '';
  const here = () => history.state?.depth ?? 0;
  const place = at => {
    now = at;
    document.title = titleOf(at, disk.games);
    const next = depthOf(at), state = { depth: next };
    const address = addressOf(at) + (at && at === placeOf(location.pathname) ? location.search : '');
    if (next > here()) history.pushState(state, '', address);
    else if (next < here()) {
      back = () => history.replaceState(state, '', address);
      history.go(next - here());
    } else history.replaceState(state, '', address);
  };
  addEventListener('popstate', () => {
    if (back) { back(); back = null; return; }
    // the browser's own way back is the launcher's, which may have something of its own to close first
    for (const type of [0x300, 0x301]) tell?.(type, [41, 27, 0, 0]);
    setTimeout(() => { if (!back && here() < depthOf(now)) place(now); }, 700);
  });
  const open = placeOf(location.pathname);
  history.replaceState({ depth: 0 }, '', depthOf(open) ? addressOf(open.startsWith('make') ? 'make' : '') : location.href);
  const ask = (url, how) => {
    const to = new URL(url);
    if (to.origin === SITE) return fetch(`${to.pathname}${to.search}`, { ...how, credentials: 'omit' });
    return fetch(to, { ...how, credentials: 'omit' });
  };
  // a phone is touched before anything else, so its first picture has no keys on it
  const touched = globalThis.matchMedia?.('(hover: none) and (pointer: coarse)').matches;
  const run = await runLauncher({
    canvas, program, place, ask, named() {},
    args: [...disk.args, ...(touched ? ['--input-mode', 'touch'] : []), ...(open ? ['--open', open] : [])],
    kept: { ...store, put(path, bytes) { store.put(path, bytes); if (path === SETTINGS) tellSite(new TextDecoder().decode(bytes)); } },
    games: id => `/play/${id}/c/src/game.wasm`,
    async setup(files) {
      for (const [path, words] of disk.text) files.put(path, words);
      for (const [path, url, size] of disk.links) files.link(path, url, size);
      for (const folder of ['/profile/saves', '/tmp', '/saved', '/picked']) files.folder(folder);
      await store.fill(files, disk);
      const settings = files.get(SETTINGS);
      if (settings) tellSite(new TextDecoder().decode(settings.bytes.slice(0, settings.size)));
      const signed = files.get('/profile/auth.tsv') ? null : await carriedSignIn();
      if (signed) { files.put('/profile/auth.tsv', signed); store.put('/profile/auth.tsv', new TextEncoder().encode(signed)); }
    },
    saved(name, bytes) {
      const link = document.createElement('a');
      link.href = URL.createObjectURL(new Blob([bytes]));
      link.download = name;
      link.click();
      setTimeout(() => URL.revokeObjectURL(link.href), 60000);
    },
    open(url) {
      const to = new URL(url);
      if (to.origin === SITE) globalThis.open(`${to.pathname}${to.search}${to.hash}`, '_blank');
      else globalThis.open(to, '_blank', 'noopener');
    },
    shown,
  });
  tell = run.tell;
  const code = await run.over;
  await store.done();
  return code;
}

const SETTINGS = '/profile/settings.tsv';
// the site's own few pages, and this page's colour and icon before the launcher is there, follow its settings: they're
// noted where those look (public/boot.js, src/scripts/mark.ts)
function tellSite(text) {
  const now = Object.fromEntries(text.split('\n').map(line => line.split('\t')));
  const root = document.documentElement;
  const note = (key, value, usual) => {
    try { if (value && value !== usual) localStorage.setItem(`dreamports:${key}`, value); else localStorage.removeItem(`dreamports:${key}`); } catch { /* storage blocked */ }
  };
  note('theme', now.theme, 'system');
  note('motion', now.motion, 'full');
  note('logo-pose', now.logo_pose, 'leap');
  note('logo-colour', now.logo_colour, 'deep');
  if (now.theme === 'light' || now.theme === 'dark') root.dataset.theme = now.theme;
  else delete root.dataset.theme;
  const colours = { light: '#ffffff', dark: '#050a24' };
  for (const meta of document.querySelectorAll('meta[name="theme-color"]')) meta.content = colours[now.theme] ?? colours[/dark/.test(meta.media) ? 'dark' : 'light'];
}

// a player who was signed in to the site stays signed in: the launcher is given a sign-in of its own, as it has on a
// computer, allowed with the one this browser holds
async function carriedSignIn() {
  let player = null;
  try { player = localStorage.getItem('dreamports:player'); } catch { /* storage blocked */ }
  if (!player) return null;
  const post = (path, body) => fetch(path, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body), signal: AbortSignal.timeout(4000) })
    .then(answer => (answer.ok ? answer.json() : null)).catch(() => null);
  const started = await post('/api/app/device/start', { label: 'Dreamports on the web' });
  if (!started || !(await post('/api/app/device/approve', { code: started.user_code }))) return null;
  const given = await post('/api/app/device/poll', { device_code: started.device_code });
  if (!given?.token) return null;
  try { localStorage.removeItem('dreamports:player'); } catch { /* storage blocked */ }
  const plain = text => String(text).replace(/[\\\t\n\r]/g, '');
  return `dp-auth-v1\nserver_url\t${SITE}\nplayer_name\t${plain(given.player.name)}\ntoken\t${plain(given.token)}\nexpires_ms\t${Math.round(given.expires)}\n`;
}

// Profiles: signing in with an account the player already has, picking a name the first time, the
// player's own profile, and other players' public ones. The launcher (launcher.ts) opens and closes their views and tells each one when it
// opens, with a `view-open` event; this fills them from the site's API (worker/index.ts).

import { NAME_PATTERN, WAYS, achievementsDataOf, deviceKeyOf, isWay, type Way } from '../lib/players';
import { showTitle } from '../lib/title';
import { control } from './controls';

interface AppToken {
  id: string;
  label: string;
  created: number;
  used: number | null;
  expires: number;
}
interface Profile {
  name: string;
  public: boolean;
  since: number;
  // the accounts that sign in to it
  ways: Way[];
  // active app tokens scoped to achievements
  apps?: AppToken[];
  // the time each achievement was earned, by game and then id
  achievements: Record<string, Record<string, number>>;
}
type AppPending =
  | { kind: 'loopback'; port: number; state: string; challenge: string; label: string }
  | { kind: 'code'; code?: string; label?: string };
interface Achievement {
  id: string;
  title: string;
  description: string;
}
type Games = Record<string, { title: string; href: string }>;

// the player's name, noted in this browser while they're signed in, so /dreamports.js knows whether
// to send achievements
const PLAYER = 'dreamports:player';
// what the profile had earned when the site last said, by game, noted with the name, so a game's numbers are right on
// their first frame
const EARNED = 'dreamports:earned';
// an app sign-in request carried across browser sign-in redirects
const APP_PENDING = 'dreamports:app-auth';
const LOADING = 'Loading…';

function cleanAppLabel(raw: string): string {
  return raw.replace(/[\u0000-\u001f\u007f-\u009f]+/g, ' ').replace(/\s+/g, ' ').trim().slice(0, 60) || 'Dreamports app';
}

function normalizeDeviceCode(raw: string): string | null {
  const clean = raw.replace(/[\s-]+/g, '').toUpperCase();
  if (!/^[ABCDEFGHJKLMNPQRSTUVWXYZ23456789]{8}$/.test(clean)) return null;
  return `${clean.slice(0, 4)}-${clean.slice(4)}`;
}

function readAppPending(): AppPending | null {
  try {
    const raw = JSON.parse(sessionStorage.getItem(APP_PENDING) ?? 'null') as Partial<AppPending> | null;
    if (!raw || typeof raw !== 'object') return null;
    if (raw.kind === 'loopback') {
      if (
        typeof raw.port === 'number' &&
        Number.isInteger(raw.port) &&
        raw.port >= 1024 &&
        raw.port <= 65535 &&
        typeof raw.state === 'string' &&
        /^[A-Za-z0-9_-]{16,64}$/.test(raw.state) &&
        typeof raw.challenge === 'string' &&
        /^[A-Za-z0-9_-]{43}$/.test(raw.challenge)
      ) {
        return { kind: 'loopback', port: raw.port, state: raw.state, challenge: raw.challenge, label: cleanAppLabel(typeof raw.label === 'string' ? raw.label : '') };
      }
      return null;
    }
    if (raw.kind === 'code') {
      const code = typeof raw.code === 'string' ? normalizeDeviceCode(raw.code) ?? undefined : undefined;
      const label = typeof raw.label === 'string' ? cleanAppLabel(raw.label) : undefined;
      return code && label ? { kind: 'code', code, label } : { kind: 'code' };
    }
  } catch {}
  return null;
}

function writeAppPending(req: AppPending) {
  try {
    sessionStorage.setItem(APP_PENDING, JSON.stringify(req));
  } catch {}
}

function clearAppPending() {
  try {
    sessionStorage.removeItem(APP_PENDING);
  } catch {}
}

const byId = <T extends HTMLElement = HTMLElement>(id: string) => document.getElementById(id) as T;
const day = new Intl.DateTimeFormat('en-GB', { day: 'numeric', month: 'short', year: 'numeric' });

async function api<T = Record<string, unknown>>(path: string, method = 'GET', body?: unknown) {
  try {
    const response = await fetch(path, {
      method,
      headers: body === undefined ? undefined : { 'Content-Type': 'application/json' },
      body: body === undefined ? undefined : JSON.stringify(body),
    });
    const data = (await response.json().catch(() => ({}))) as T & { error?: string };
    return { ok: response.ok, status: response.status, data };
  } catch {
    return { ok: false, status: 0, data: { error: 'The site couldn’t be reached. Check your connection and try again.' } as T & { error?: string } };
  }
}

// the name noted, if any
function playerNoted() {
  try {
    return localStorage.getItem(PLAYER);
  } catch {
    return null;
  }
}

function notePlayer(player: Profile | null) {
  try {
    if (player) {
      localStorage.setItem(PLAYER, player.name);
      localStorage.setItem(EARNED, JSON.stringify(player.achievements));
    } else {
      localStorage.removeItem(PLAYER);
      localStorage.removeItem(EARNED);
    }
  } catch {}
}

function earnedNoted(): Profile['achievements'] | null {
  try {
    return JSON.parse(localStorage.getItem(EARNED) ?? 'null');
  } catch {
    return null;
  }
}

// what the site says about the visitor, shared by whoever wants it: asked once until the page is shown again, or until
// someone needs it new. What it says is noted at once, and a failure isn't kept, so the next to want it asks again.
interface Me {
  player: Profile | null;
  pending: Way | null;
}
let said: ReturnType<typeof api<Me>> | null = null;
let answered = false;
function askSite(again = false) {
  if (!said || (again && answered)) {
    answered = false;
    said = api<Me>('/api/me').then((answer) => {
      answered = true;
      if (answer.ok) notePlayer(answer.data.player);
      else said = null;
      return answer;
    });
  }
  return said;
}
addEventListener('pageshow', (e) => {
  if (e.persisted) said = null;
});

// ---------- Achievements ----------

// each game's own list of achievements, as static JSON generated at build time, loaded once. Without
// it (the game isn't there, as on a computer with no internet) achievements show by their ids.
const lists = new Map<string, Promise<Achievement[]>>();
function listOf(game: string) {
  let list = lists.get(game);
  if (!list) {
    list = fetch(achievementsDataOf(game))
      .then((response) => (response.ok ? response.json() : []))
      .then((items: unknown) =>
        Array.isArray(items)
          ? items.filter(
              (item): item is Achievement =>
                !!item &&
                typeof item === 'object' &&
                typeof (item as Achievement).id === 'string' &&
                typeof (item as Achievement).title === 'string' &&
                typeof (item as Achievement).description === 'string',
            )
          : [],
      )
      .catch(() => []);
    lists.set(game, list);
  }
  return list;
}

function el<K extends keyof HTMLElementTagNameMap>(tag: K, className: string, text?: string) {
  const node = document.createElement(tag);
  node.className = className;
  if (text !== undefined) node.textContent = text;
  return node;
}

const STAR =
  'M5 20H8V22H3V16H5V20ZM21 22H16V20H19V16H21V22ZM10 20H8V18H10V20ZM16 20H14V18H16V20ZM14 18H10V16H14V18ZM7 16H5V13H7V16ZM19 16H17V13H19V16ZM5 13H3V11H5V13ZM21 13H19V11H21V13ZM9 9H3V11H1V7H9V9ZM23 11H21V9H15V7H23V11ZM11 7H9V3H11V7ZM15 7H13V3H15V7ZM13 3H11V1H13V3Z';
function star() {
  const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
  svg.setAttribute('class', 'px-icon pf-star');
  svg.setAttribute('viewBox', '0 0 24 24');
  svg.setAttribute('aria-hidden', 'true');
  svg.setAttribute('shape-rendering', 'crispEdges');
  const path = document.createElementNS('http://www.w3.org/2000/svg', 'path');
  path.setAttribute('d', STAR);
  svg.append(path);
  return svg;
}

// one box per game: its name and how many of its achievements are earned, then each earned one,
// newest first. The player's own profile shows every game; a public one, the games played.
async function gameBlocks(games: Games, earned: Profile['achievements'], own: boolean) {
  const blocks: HTMLElement[] = [];
  for (const [game, info] of Object.entries(games)) {
    const got = earned[game] ?? {};
    if (!own && !Object.keys(got).length) continue;
    const list = await listOf(game);
    const byIdList = new Map(list.map((a) => [a.id, a]));
    const ids = Object.keys(got)
      .filter((id) => !list.length || byIdList.has(id))
      .sort((a, b) => got[b] - got[a]);

    const block = el('section', 'set-list pf-game');
    const head = el('div', 'set-row pf-game-head');
    const name = el('a', 'set-label');
    showTitle(name, info.title);
    control(name, info.href);
    head.append(name);
    if (list.length) head.append(el('span', 'pf-count', `${ids.length} of ${list.length}`));
    block.append(head);
    if (!ids.length) {
      block.append(el('p', 'set-row pf-none', own ? `None yet. Play ${info.title} while you’re signed in, and they’ll show up here.` : 'None yet.'));
    } else {
      const ul = el('ul', 'pf-list');
      for (const id of ids) {
        const a = byIdList.get(id);
        const li = el('li', 'set-row pf-ach');
        const text = el('span', 'set-text');
        text.append(el('span', 'set-label', a?.title ?? id));
        if (a?.description) text.append(el('span', 'set-desc', a.description));
        const when = el('time', 'pf-when', day.format(got[id]));
        when.setAttribute('datetime', new Date(got[id]).toISOString());
        li.append(star(), text, when);
        ul.append(li);
      }
      block.append(ul);
    }
    blocks.push(block);
  }
  return blocks;
}

// what this device's games earned before anyone signed in, claimed for the player who just did
async function claimDevice(games: Games) {
  for (const game of Object.keys(games)) {
    let earned: unknown = null;
    try {
      earned = JSON.parse(localStorage.getItem(deviceKeyOf(game)) ?? 'null');
    } catch {}
    if (earned && typeof earned === 'object' && Object.keys(earned).length) {
      await api('/api/achievements', 'POST', { game, earned });
    }
  }
}

// ---------- A Dreamport's page ----------

function earnedOnDevice(game: string): Record<string, number> {
  try {
    return JSON.parse(localStorage.getItem(deviceKeyOf(game)) ?? 'null') ?? {};
  } catch {
    return {};
  }
}

// its achievements, on its own page (src/components/Achievements.astro) and on its Achievements page
// (src/components/AchievementsCard.astro): each earned one's trophy is gold, those on this device and those the profile
// had when the site last said from the first frame, and what's new as soon as it answers
function startAchievements(box: HTMLElement) {
  const game = box.dataset.game!;
  const card = box.closest('dialog')!;
  const page = document.querySelector<HTMLDialogElement>(`dialog[data-card="achievements"][data-play="${game}"]`)!;
  const items = [...page.querySelectorAll<HTMLElement>('.ach')];
  const tiles = [...box.querySelectorAll<HTMLElement>('.ach-tile:not(.ach-more)')];
  const counts = [box, page].map((el) => el.querySelector<HTMLElement>('.ach-count')!);
  const bars = [box, page].map((el) => el.querySelector<HTMLElement>('.ach-bar i')!);
  const note = page.querySelector<HTMLElement>('.ach-note')!;
  const body = page.querySelector<HTMLElement>('.card-body')!;
  const word = page.querySelector<HTMLElement>('.ach-wait')!;
  // what the trophies show, once they show anything
  let shown = '';
  let slow = 0;
  function fill(group: string, list: HTMLElement[]) {
    const section = page.querySelector<HTMLElement>(`[data-group="${group}"]`)!;
    section.hidden = !list.length;
    section.querySelector('.pf-count')!.textContent = String(list.length);
    section.querySelector('ul')!.append(...list);
  }
  function paint(earned: Record<string, number>) {
    const before = shown;
    shown = JSON.stringify(earned);
    if (shown === before) return;
    const has = (item: HTMLElement) => Object.hasOwn(earned, item.dataset.id!);
    const on = items.filter(has).sort((a, b) => earned[b.dataset.id!] - earned[a.dataset.id!]);
    const off = items.filter((item) => !has(item));
    for (const item of items) {
      item.classList.toggle('is-on', has(item));
      item.querySelector('.ach-trophy')!.setAttribute('aria-label', has(item) ? 'Earned' : 'Locked');
      const time = item.querySelector('time')!;
      const at = new Date(earned[item.dataset.id!]);
      time.hidden = !has(item) || Number.isNaN(at.getTime());
      if (!time.hidden) {
        time.textContent = day.format(at);
        time.setAttribute('datetime', at.toISOString());
      }
    }
    fill('earned', on);
    fill('locked', off);
    // the row shows the earned ones first
    const order = [...on, ...off];
    tiles.forEach((tile, i) => {
      tile.classList.toggle('is-on', has(order[i]));
      tile.title = order[i].querySelector('.set-label')!.textContent!;
    });
    for (const count of counts) count.textContent = `${on.length} / ${items.length}`;
    for (const bar of bars) bar.style.width = `${(on.length / items.length) * 100}%`;
    // what the site says differently comes in softly, in the place it stays
    if (before && page.open) body.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 200, easing: 'ease-out' });
  }
  // signed in with nothing noted yet: nothing says what's earned or locked until the site does, with a word only if the
  // wait is long enough to wonder about
  function hold(on: boolean) {
    const held = page.classList.contains('is-waiting');
    page.classList.toggle('is-waiting', on);
    box.classList.toggle('is-waiting', on);
    clearTimeout(slow);
    word.textContent = '';
    if (on) slow = window.setTimeout(() => (word.textContent = LOADING), 1000);
    else if (held && page.open) body.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 200, easing: 'ease-out' });
  }
  const known = () => ({ ...earnedOnDevice(game), ...earnedNoted()?.[game] });
  async function show() {
    note.hidden = !!playerNoted();
    // what already shows stays while the site is asked again
    if (playerNoted() && !earnedNoted() && !shown) hold(true);
    else paint(known());
    if (!playerNoted()) return;
    await askSite();
    hold(false);
    paint(known());
    note.hidden = !!playerNoted();
  }
  for (const dlg of [card, page]) {
    dlg.addEventListener('view-open', show);
    // back from the game with the browser's own Back, where this page is shown as it was left
    addEventListener('pageshow', (e) => {
      if (e.persisted && dlg.open) show();
    });
  }
}

for (const box of document.querySelectorAll<HTMLElement>('.achievements[data-game]')) startAchievements(box);

// ---------- The player's own profile ----------

// what went wrong on an account's own page, as the worker names it in the address it sends the
// player back to
const TROUBLE: Record<string, (way: string) => string> = {
  cancelled: (way) => `${way} didn’t sign you in. Try again, or pick another account.`,
  taken: (way) => `That ${way} account already signs in to another profile.`,
  expired: () => 'That took too long. Try again.',
  failed: (way) => `Signing in with ${way} didn’t work. Try again in a moment.`,
};

type State = 'out' | 'pick' | 'in';

function startProfile(card: HTMLDialogElement) {
  const games = JSON.parse(card.dataset.games ?? '{}') as Games;
  const body = card.querySelector<HTMLElement>('.card-body')!;
  const title = byId('profile-title');
  const status = byId('pf-status');
  const out = byId('pf-out');
  const pick = byId<HTMLFormElement>('pf-pick');
  const inside = byId('pf-in');
  const nameInput = byId<HTMLInputElement>('pf-name');
  const age = byId<HTMLInputElement>('pf-age');
  const publicSwitch = byId('pf-public');
  const confirm = byId('pf-confirm');
  const appBox = byId('pf-app');
  const appConsent = byId('pf-app-consent');
  const appTitle = byId('pf-app-title');
  const appDesc = byId('pf-app-desc');
  const appAllow = byId('pf-app-allow');
  const appCancel = byId('pf-app-cancel');
  const appCodeForm = byId<HTMLFormElement>('pf-app-code-form');
  const appCodeInput = byId<HTMLInputElement>('pf-app-code');
  const appCodeCancel = byId('pf-app-code-cancel');
  const appsList = byId('pf-apps');
  const firstWay = out.querySelector<HTMLElement>('.pf-way')!;
  // the profile showing, once all of it is there
  let me: Profile | null = null;
  let busy = false;
  let slow = 0;
  let turn = 0;
  // where the worker sent the player back to, after an account's own page: read once, then the
  // address goes back to plain /profile/
  let back: URLSearchParams | null = location.pathname === '/profile/' && location.search ? new URLSearchParams(location.search) : null;
  if (back) history.replaceState(history.state, '', location.pathname + location.hash);
  let badAppLink = false;
  if (back?.has('app')) {
    const mode = back.get('app');
    if (mode === 'loopback') {
      const port = Number(back.get('port'));
      const state = back.get('state') ?? '';
      const challenge = back.get('challenge') ?? '';
      const label = cleanAppLabel(back.get('label') ?? '');
      if (Number.isInteger(port) && port >= 1024 && port <= 65535 && /^[A-Za-z0-9_-]{16,64}$/.test(state) && /^[A-Za-z0-9_-]{43}$/.test(challenge)) {
        writeAppPending({ kind: 'loopback', port, state, challenge, label });
      } else {
        clearAppPending();
        badAppLink = true;
      }
    } else if (mode === 'code') {
      writeAppPending({ kind: 'code' });
    }
  }

  const say = (text: string) => {
    clearTimeout(slow);
    status.textContent = text;
  };
  const wayName = (way?: string | null) => (isWay(way) ? WAYS[way] : 'That account');

  function renderAppBox() {
    const pending = me ? readAppPending() : null;
    if (!pending) {
      appBox.hidden = true;
      appConsent.hidden = true;
      appCodeForm.hidden = true;
      return;
    }
    appBox.hidden = false;
    if (pending.kind === 'loopback') {
      appConsent.hidden = false;
      appCodeForm.hidden = true;
      appTitle.textContent = `Allow ${pending.label}?`;
      appDesc.textContent = 'Lets this app keep your Dreamports achievements in sync on this device, and send the problem reports you choose to.';
      return;
    }
    if (pending.code && pending.label) {
      appConsent.hidden = false;
      appCodeForm.hidden = true;
      appTitle.textContent = `Allow ${pending.label}?`;
      appDesc.textContent = `Lets the device showing code ${pending.code} keep your Dreamports achievements in sync, and send the problem reports you choose to.`;
      return;
    }
    appConsent.hidden = true;
    appCodeForm.hidden = false;
  }

  function renderAppsList(profile: Profile) {
    const rows: HTMLElement[] = [];
    for (const app of profile.apps ?? []) {
      const row = el('div', 'set-row');
      const text = el('div', 'set-text');
      const meta = app.used ? `Signed in ${day.format(app.created)} · Last used ${day.format(app.used)}` : `Signed in ${day.format(app.created)}`;
      text.append(el('span', 'set-label', app.label), el('span', 'set-desc', meta));
      const revoke = el('button', 'btn btn--alt', 'Take away') as HTMLButtonElement;
      revoke.type = 'button';
      revoke.addEventListener('click', () =>
        step(async () => {
          const { ok, data } = await api<{ player: Profile }>(`/api/me/apps/${encodeURIComponent(app.id)}`, 'DELETE');
          if (!ok) {
            say((data as { error?: string }).error ?? 'That didn’t work. Try again.');
            return;
          }
          say(`${app.label} no longer signs in to your profile.`);
          await show(data.player);
          byId('pf-app-start-code')?.focus({ preventScroll: true });
        }),
      );
      row.append(text, revoke);
      rows.push(row);
    }
    const addRow = el('div', 'set-row');
    const addText = el('div', 'set-text');
    addText.append(
      el('span', 'set-label', 'Sign in on another device'),
      el('span', 'set-desc', 'Connect a desktop or handheld app with its 8-character code.'),
    );
    const startCode = el('button', 'btn btn--alt', 'Sign in on a device') as HTMLButtonElement;
    startCode.type = 'button';
    startCode.id = 'pf-app-start-code';
    startCode.addEventListener('click', () => {
      writeAppPending({ kind: 'code' });
      appCodeInput.value = '';
      say('');
      renderAppBox();
      appCodeInput.focus();
    });
    addRow.append(addText, startCode);
    rows.push(addRow);
    appsList.replaceChildren(...rows);
  }

  function showState(state: State, soft = card.open) {
    const before = title.textContent;
    const moved = card.dataset.state !== state;
    card.dataset.state = state;
    out.hidden = state !== 'out';
    pick.hidden = state !== 'pick';
    inside.hidden = state !== 'in';
    confirm.hidden = true;
    title.textContent = state === 'in' && me ? me.name : state === 'pick' ? 'Pick a name' : 'Sign in';
    clearTimeout(slow);
    if (status.textContent === LOADING) say('');
    // what takes another state's place comes in softly, and a name already standing there stays still
    if (soft && moved) (title.textContent === before ? { out, pick, in: inside }[state] : body).animate([{ opacity: 0 }, { opacity: 1 }], { duration: 200, easing: 'ease-out' });
  }

  // until the site answers: the name this browser knows, where it will stay, with the rest to come under it, and a
  // word only if the wait is long enough to wonder about
  function wait(name: string | null) {
    card.dataset.state = 'wait';
    out.hidden = pick.hidden = inside.hidden = true;
    title.textContent = name;
    clearTimeout(slow);
    slow = window.setTimeout(() => {
      if (!status.textContent) say(LOADING);
    }, 1000);
  }

  // the profile, or the name to pick for an account that's new here, or the way in, all of it at once
  async function show(profile: Profile | null, pending: Way | null = null, focus = false) {
    const mine = ++turn;
    notePlayer(profile);
    if (profile) {
      byId('pf-since').textContent = `Since ${day.format(profile.since)}`;
      publicSwitch.setAttribute('aria-checked', String(profile.public));
      const address = `${location.host}/players/${profile.name}/`;
      const desc = byId('pf-public-desc');
      if (profile.public) {
        desc.textContent = 'Lets anyone see your name and achievements at ';
        const link = el('a', 'linkish', address);
        control(link, `/players/${profile.name}/`);
        link.dataset.player = '';
        desc.append(link, '.');
      } else {
        desc.textContent = 'Lets anyone see your name and achievements.';
      }
      for (const row of inside.querySelectorAll<HTMLElement>('.pf-link')) {
        const way = row.dataset.way as Way;
        const linked = profile.ways.includes(way);
        const only = linked && profile.ways.length === 1;
        row.querySelector('[data-desc]')!.textContent = only ? 'It’s your only way in.' : '';
        row.querySelector<HTMLElement>('[data-link]')!.hidden = linked;
        row.querySelector<HTMLElement>('[data-unlink]')!.hidden = !linked || only;
      }
      renderAppsList(profile);
      const blocks = await gameBlocks(games, profile.achievements, true);
      // something newer has been shown while the games' lists were on their way
      if (mine !== turn) return;
      byId('pf-games').replaceChildren(...blocks);
    } else if (pending) {
      byId('pf-pick-lead').textContent = `You’re in with ${WAYS[pending]}.`;
    }
    me = profile;
    renderAppBox();
    if (!profile && !status.textContent) {
      const appReq = readAppPending();
      if (appReq) say(appReq.kind === 'loopback' ? `Sign in to connect ${appReq.label}.` : 'Sign in to enter your device code.');
    }
    showState(profile ? 'in' : pending ? 'pick' : 'out');
    // focus that was on a state now hidden, or on none yet, moves to the one showing
    focus ||= card.open && !document.activeElement?.closest('.pf-state:not([hidden])');
    if (focus) {
      const appFocus = profile && !appBox.hidden ? (!appConsent.hidden ? appAllow : appCodeInput) : null;
      (appFocus ?? (profile ? publicSwitch : pending ? nameInput : firstWay)).focus({ preventScroll: true });
    }
  }

  async function refresh(again: boolean) {
    const { ok, data } = await askSite(again);
    if (!ok) {
      say(data.error ?? 'Profiles aren’t available right now.');
      out.hidden = pick.hidden = inside.hidden = true;
      return;
    }
    const from = back;
    back = null;
    // just signed in: what this device earned comes along
    if (data.player && from?.has('signed-in')) {
      await welcome(data.player);
      say(`Welcome back, ${data.player.name}.`);
      return;
    }
    await show(data.player, isWay(data.pending) ? data.pending : null);
    if (data.player && from?.has('linked')) say(`${wayName(from.get('way'))} signs in to your profile too.`);
  }

  // one question at a time: whoever asks while one is on its way gets the same answer
  let asking: Promise<void> | null = null;
  const ask = (again = false) =>
    (asking ??= refresh(again).finally(() => {
      asking = null;
    }));

  // one step at a time
  async function step(work: () => Promise<void>) {
    if (busy) return;
    busy = true;
    card.setAttribute('aria-busy', 'true');
    try {
      await work();
    } finally {
      busy = false;
      card.removeAttribute('aria-busy');
    }
  }

  // signed in: claim the device's achievements, then show the profile with them
  async function welcome(profile: Profile) {
    notePlayer(profile);
    await claimDevice(games);
    const { ok, data } = await api<{ player: Profile | null }>('/api/me');
    await show(ok && data.player ? data.player : profile, null, true);
  }

  pick.addEventListener('submit', (e) => {
    e.preventDefault();
    step(async () => {
      const name = nameInput.value.trim();
      if (!NAME_PATTERN.test(name)) {
        say('Pick a name of 3 to 20 letters, numbers, dashes or underscores.');
        nameInput.focus();
        return;
      }
      if (!age.checked) {
        say('Tick the box to say you’re old enough.');
        age.focus();
        return;
      }
      const done = await api<{ player: Profile }>('/api/sign-up', 'POST', { name, age: true });
      if (!done.ok) {
        say(done.data.error ?? 'That didn’t work. Try again.');
        // the account's sign-in ran out: back to the start
        if (done.status === 410) await show(null, null, true);
        else nameInput.focus();
        return;
      }
      say(`Welcome, ${done.data.player.name}. Your profile is ready.`);
      await welcome(done.data.player);
    });
  });

  byId('pf-cancel').addEventListener('click', () =>
    step(async () => {
      await api('/api/sign-up', 'DELETE');
      say('');
      await show(null, null, true);
    }),
  );

  publicSwitch.addEventListener('click', () =>
    step(async () => {
      if (!me) return;
      const { ok, data } = await api<{ player: Profile }>('/api/me', 'PATCH', { public: !me.public });
      if (!ok) {
        say(data.error ?? 'That didn’t change. Try again.');
        return;
      }
      say(data.player.public ? 'Your profile is public.' : 'Your profile is private.');
      await show(data.player);
    }),
  );

  for (const row of inside.querySelectorAll<HTMLElement>('.pf-link')) {
    const way = row.dataset.way as Way;
    const unlink = row.querySelector<HTMLElement>('[data-unlink]')!;
    unlink.addEventListener('click', () =>
      step(async () => {
        const { ok, data } = await api<{ player: Profile }>(`/api/me/ways/${way}`, 'DELETE');
        if (!ok) {
          say((data as { error?: string }).error ?? 'That didn’t work. Try again.');
          return;
        }
        say(`${WAYS[way]} no longer signs in to your profile, and your other devices are signed out.`);
        await show(data.player);
        row.querySelector<HTMLElement>('[data-link]')!.focus({ preventScroll: true });
      }),
    );
  }

  appCodeForm.addEventListener('submit', (e) => {
    e.preventDefault();
    step(async () => {
      const code = normalizeDeviceCode(appCodeInput.value);
      if (!code) {
        say('Enter the 8-character code shown on your device.');
        appCodeInput.focus();
        return;
      }
      const { ok, data } = await api<{ label: string; expires: number }>('/api/app/device/lookup', 'POST', { code });
      if (!ok) {
        say((data as { error?: string }).error ?? 'That code wasn’t found or has expired.');
        appCodeInput.focus();
        return;
      }
      say('');
      writeAppPending({ kind: 'code', code, label: data.label });
      renderAppBox();
      appAllow.focus();
    });
  });

  appCodeCancel.addEventListener('click', () => {
    clearAppPending();
    appCodeInput.value = '';
    say('');
    renderAppBox();
    byId('pf-app-start-code')?.focus({ preventScroll: true });
  });

  appAllow.addEventListener('click', () =>
    step(async () => {
      const pending = readAppPending();
      if (!pending) return;
      if (pending.kind === 'loopback') {
        const { ok, data } = await api<{ redirect: string }>('/api/app/loopback/approve', 'POST', {
          port: pending.port,
          state: pending.state,
          challenge: pending.challenge,
          label: pending.label,
        });
        if (!ok) {
          say((data as { error?: string }).error ?? 'That didn’t work. Start again from the app.');
          return;
        }
        if (typeof data.redirect !== 'string' || !data.redirect.startsWith('http://127.0.0.1:')) {
          say('That app sign-in link wasn’t valid. Start again from the app.');
          return;
        }
        clearAppPending();
        renderAppBox();
        say(`Sending you back to ${pending.label}…`);
        window.location.replace(data.redirect);
        return;
      }
      if (pending.kind === 'code' && pending.code) {
        const { ok, data } = await api<{ approved: boolean; label: string }>('/api/app/device/approve', 'POST', { code: pending.code });
        if (!ok) {
          say((data as { error?: string }).error ?? 'That didn’t work. Check your code and try again.');
          return;
        }
        clearAppPending();
        appCodeInput.value = '';
        renderAppBox();
        say(`You’re signed in on ${data.label}. You can go back to your device.`);
        const refreshed = await api<{ player: Profile | null }>('/api/me');
        if (refreshed.ok && refreshed.data.player) await show(refreshed.data.player);
      }
    }),
  );

  appCancel.addEventListener('click', () =>
    step(async () => {
      const pending = readAppPending();
      if (pending?.kind === 'code' && pending.code) {
        await api('/api/app/device/deny', 'POST', { code: pending.code });
      }
      clearAppPending();
      appCodeInput.value = '';
      renderAppBox();
      say('App sign-in cancelled.');
      publicSwitch.focus({ preventScroll: true });
    }),
  );

  byId('pf-sign-out').addEventListener('click', () =>
    step(async () => {
      clearAppPending();
      await api('/api/sign-out', 'POST', {});
      say('You’re signed out. What you earn now stays on this device until you sign in again.');
      await show(null, null, true);
    }),
  );

  byId('pf-delete').addEventListener('click', () => {
    confirm.hidden = false;
    byId('pf-keep').focus();
  });
  byId('pf-keep').addEventListener('click', () => {
    confirm.hidden = true;
    byId('pf-delete').focus();
  });
  byId('pf-delete-yes').addEventListener('click', () =>
    step(async () => {
      const { ok, data } = await api('/api/me', 'DELETE');
      if (!ok) {
        say((data as { error?: string }).error ?? 'That didn’t work. Try again.');
        return;
      }
      clearAppPending();
      say('Your profile is deleted.');
      await show(null, null, true);
    }),
  );

  card.addEventListener('view-open', () => {
    // a word from the last visit gives way
    say('');
    const trouble = back?.get('trouble');
    if (trouble) say((Object.hasOwn(TROUBLE, trouble) ? TROUBLE[trouble] : TROUBLE.failed)(wayName(back?.get('way'))));
    if (badAppLink) {
      badAppLink = false;
      say('That app sign-in link wasn’t valid. Start again from the app.');
    }
    if (!me) {
      const name = playerNoted();
      if (name || back?.has('signed-in') || back?.has('new') || back?.has('linked')) wait(name);
      // signed out, as far as this browser knows: the way in shows at once
      else showState('out', false);
    }
    ask(true);
  });

  // signed in, as far as this browser knows: the profile gets ready while the launcher rests, so all of it is there on
  // the first frame it opens
  if (playerNoted() && !card.open) {
    const idle = window.requestIdleCallback ?? ((f: () => void) => window.setTimeout(f, 600));
    idle(() => {
      if (!card.open) ask();
    });
  }
}

// ---------- Another player's public profile ----------

function startPlayer(card: HTMLDialogElement, games: Games) {
  const title = byId('player-title');
  const status = byId('pl-status');
  const since = byId('pl-since');
  const box = byId('pl-games');
  const body = card.querySelector<HTMLElement>('.pf-body')!;
  let turn = 0;
  let slow = 0;

  function named(name: string) {
    title.textContent = name;
    card.dataset.title = `${name} · Dreamports`;
    if (card.open) document.title = card.dataset.title;
  }

  // the name from the address on the first frame, where it stays, and the rest all at once when the site has answered
  // and the games' lists have come, with a word where the day they joined will stand only if the wait is long enough to
  // wonder about
  async function load() {
    const mine = ++turn;
    const name = /^\/players\/([^/]+)\/$/.exec(card.dataset.path ?? location.pathname)?.[1] ?? '';
    named(NAME_PATTERN.test(name) ? name : 'Player');
    status.textContent = since.textContent = '';
    box.replaceChildren();
    clearTimeout(slow);
    slow = window.setTimeout(() => {
      since.textContent = LOADING;
      since.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 200, easing: 'ease-out' });
    }, 1000);
    const { ok, data } = await api<{ player: { name: string; since: number; achievements: Profile['achievements'] } }>(
      `/api/players/${encodeURIComponent(name)}`,
    );
    if (mine !== turn) return;
    const blocks = ok ? await gameBlocks(games, data.player.achievements, false) : [];
    // another player's page has been asked for in the meantime
    if (mine !== turn) return;
    clearTimeout(slow);
    if (ok) named(data.player.name);
    status.textContent = !ok ? (data.error ?? 'This profile couldn’t be loaded.') : blocks.length ? '' : 'No achievements yet.';
    since.textContent = ok ? `Since ${day.format(data.player.since)}` : '';
    box.replaceChildren(...blocks);
    body.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 200, easing: 'ease-out' });
  }

  card.addEventListener('view-open', load);
}

const profileCard = document.getElementById('card-profile') as HTMLDialogElement | null;
const playerCard = document.getElementById('card-player') as HTMLDialogElement | null;
if (profileCard) startProfile(profileCard);
if (profileCard && playerCard) startPlayer(playerCard, JSON.parse(profileCard.dataset.games ?? '{}'));

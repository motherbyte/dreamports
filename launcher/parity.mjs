// Behavioral parity check for the Dreamports launcher: runs one shared list of keyboard, controller,
// and mouse actions against BOTH the native C launcher (--ui-script / --trace-ui) and the website
// launcher (dist/ in headless Chrome at 1280x760), checking that every screen reaches the exact same
// state after every single press.
//
//   node launcher/parity.mjs
//
// SPDX-License-Identifier: MIT

import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, symlinkSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { parse as parseYaml } from 'yaml';
import { CONSOLES } from '../kit/consoles.js';
import { parseAchievementsList } from '../src/lib/achievements-parse.mjs';
import { buildLauncher, sdl3Flags, sharedLibExt } from '../tools/lib/c.mjs';
import { findChrome, go, openChrome, until } from '../tools/lib/chrome.mjs';
import { LOCAL, REPO } from '../tools/lib/paths.mjs';
import { serveRepository } from '../tools/lib/server.mjs';
import { currentProgress } from '../tools/lib/progress.mjs';
import { currentPortMap } from '../tools/portmap.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
export const PARITY_WIDTH = 1280;
export const PARITY_HEIGHT = 760;

/**
 * The games both launchers show while they're compared, whatever others games/ has. The presses in STEPS are counted
 * and placed for these rows, and one more game moves them (#2703). A game joins this list only along with the presses
 * its place changes.
 */
export const GAMES = [
  'crash-bandicoot-purple',
  'ghosts-n-goblins',
  'mega-man',
  'sonic-advance',
  'sonic-advance-2',
  'sonic-advance-3',
  'sonic-battle',
  'the-sims',
];

/**
 * Single shared press sequence exercised identically on both the native C launcher and the web launcher.
 * Coordinates assume a 1280x760 viewport (the launcher's own desktop reference size) and the rows of GAMES.
 */
export const STEPS = [
  // Dreamports row, with the games half ported or more (PORTED_ENOUGH) -> Make tab systems navigation -> back
  { kind: 'key', key: 'Enter', label: 'Enter on the first system opens its games' },
  { kind: 'key', key: 'Escape', label: 'Escape back to the systems' },
  { kind: 'mouse', x: 1100, y: 359, label: 'Click beside the Dreamports slots stays on catalog' },
  { kind: 'key', key: 'r', label: 'Switch to Make tab via R key' },
  { kind: 'key', key: 'ArrowRight', label: 'Make systems: gba -> nes' },
  { kind: 'key', key: 'ArrowRight', label: 'Make systems: nes -> ps2' },
  { kind: 'key', key: 'ArrowRight', label: 'Make systems: ps2 -> start' },
  { kind: 'key', key: 'ArrowRight', label: 'Bump at end of Make systems row' },
  { kind: 'key', key: 'Home', label: 'Home back to first Make system' },
  { kind: 'key', key: 'End', label: 'End to Start a Dreamport' },
  { kind: 'key', key: 'ArrowLeft', label: 'Left from Start to ps2' },
  { kind: 'key', key: 'l', label: 'Switch back to Dreamports tab via L key' },

  // Settings screen: keyboard open + controller & mouse changes + persistent effect on catalog
  { kind: 'key', key: 's', label: 'Open Settings with S' },
  { kind: 'pad', button: 'a', label: 'Toggle Menu sounds on with controller A' },
  { kind: 'pad', button: 'down', label: 'Move Settings focus to Appearance' },
  { kind: 'mouse', x: 945, y: 222, label: 'Click Dark appearance in Settings' },
  { kind: 'pad', button: 'down', label: 'Move Settings focus to Motion' },
  { kind: 'pad', button: 'right', label: 'Switch Motion to Calm with controller Right' },
  { kind: 'pad', button: 'down', label: 'Move Settings focus to Early Dreamports' },
  { kind: 'pad', button: 'a', label: 'Toggle Early Dreamports on with controller A' },
  { kind: 'pad', button: 'down', label: 'Move Settings focus to Transition' },
  { kind: 'pad', button: 'right', label: 'Switch Transition to Power with controller Right' },
  { kind: 'pad', button: 'down', label: 'Move Settings focus to Logo pose' },
  { kind: 'pad', button: 'right', label: 'Switch Logo pose to Jump with controller Right' },
  { kind: 'pad', button: 'down', label: 'Move Settings focus to Logo colour' },
  { kind: 'pad', button: 'right', label: 'Switch Logo colour to Soft with controller Right' },
  { kind: 'pad', button: 'b', label: 'Close Settings with controller B (Early Dreamports now shown)' },

  // Systems -> Games -> Inspect -> Extras -> Trophies -> back
  { kind: 'pad', button: 'right', label: 'Dreamports systems: gba -> nes' },
  { kind: 'pad', button: 'left', label: 'Dreamports systems: nes -> gba' },
  { kind: 'pad', button: 'a', label: 'Enter GBA system with controller A' },
  { kind: 'pad', button: 'right', label: 'GBA games: crash-bandicoot-purple -> sonic-advance' },
  { kind: 'key', key: 'm', label: 'Toggle sound off with M on games row' },
  { kind: 'key', key: 'Enter', label: 'Open Sonic Advance inspect page' },
  { kind: 'key', key: 's', label: 'S does not open Settings while inspect page is open' },
  { kind: 'key', key: 'a', label: 'A does not open About while inspect page is open' },
  { kind: 'key', key: '/', label: 'Slash does not open Search while inspect page is open' },
  { kind: 'mouse', x: 772, y: 228, label: 'Select second Extra tab on Sonic Advance inspect page' },
  { kind: 'mouse', x: 874, y: 525, label: 'Open Trophies page from Sonic Advance inspect page' },
  { kind: 'key', key: 'Escape', label: 'Return from Trophies back to inspect page' },
  { kind: 'key', key: 'Escape', label: 'Close inspect page back to GBA row' },
  { kind: 'mouse', x: 55, y: 726, label: 'Click Back corner button to return to Systems row' },

  // Mouse navigation on Make tab & games row
  { kind: 'mouse', x: 822, y: 28, label: 'Click R shoulder button to switch to Make tab' },
  { kind: 'key', key: 'Home', label: 'Move to GBA in Make systems row' },
  { kind: 'mouse', x: 640, y: 359, label: 'Click center GBA tile in Make tab' },
  { kind: 'key', key: 'ArrowRight', label: 'Make GBA games: crash-bandicoot-purple -> sonic-advance' },
  { kind: 'key', key: 'Enter', label: 'Open Sonic Advance Make page' },
  { kind: 'mouse', x: 686, y: 670, label: 'Expand Other languages fold on Make page' },
  { kind: 'mouse', x: 686, y: 670, label: 'Collapse Other languages fold on Make page' },
  { kind: 'key', key: 'Escape', label: 'Close Make page back to Make GBA row' },
  { kind: 'key', key: 'Escape', label: 'Back from Make GBA row to Make systems row' },
  { kind: 'mouse', x: 459, y: 28, label: 'Click L shoulder button back to Dreamports tab' },

  // Search flow (keyboard + inspect + mouse close)
  { kind: 'key', key: '/', label: 'Open Search with slash' },
  { kind: 'text', text: 'sonic', label: 'Type sonic in Search' },
  { kind: 'key', key: 'ArrowDown', label: 'Move focus from Search input to matching results' },
  { kind: 'key', key: 'ArrowRight', label: 'Move in Search results: sonic-advance -> sonic-advance-2' },
  { kind: 'key', key: 'Enter', label: 'Open sonic-advance-2 inspect page from Search results' },
  { kind: 'key', key: 'Escape', label: 'Close inspect back to Search results' },
  { kind: 'key', key: 'Escape', label: 'Close Search and enter system of selected game (gba)' },
  { kind: 'mouse', x: 1231, y: 726, label: 'Click Search corner button' },
  { kind: 'text', text: 'sims', label: 'Type sims in Search' },
  { kind: 'mouse', x: 801, y: 28, label: 'Click Search close X button and enter ps2' },
  { kind: 'mouse', x: 55, y: 726, label: 'Click Back from ps2 row to Systems row' },

  // About & Profile screens
  { kind: 'pad', button: 'y', label: 'Open About with controller Y' },
  { kind: 'mouse', x: 219, y: 362, label: 'Click Your privacy in About nav' },
  { kind: 'mouse', x: 219, y: 399, label: 'Click Credits in About nav' },
  { kind: 'mouse', x: 1237, y: 28, label: 'Click Sound status icon in About' },
  { kind: 'mouse', x: 55, y: 726, label: 'Click Back corner button from About' },
  { kind: 'key', key: 'p', label: 'Open Profile with P' },
  { kind: 'key', key: 'm', label: 'Toggle sound with M on Profile' },
  { kind: 'key', key: 'Escape', label: 'Close Profile back to catalog' },
];

function cStr(s) {
  return `"${String(s ?? '')
    .replaceAll('\\', '\\\\')
    .replaceAll('"', '\\"')
    .replaceAll('\n', '\\n')
    .replaceAll('\r', '')}"`;
}

function readFrontmatter(file) {
  const text = readFileSync(file, 'utf8');
  const m = /^---\r?\n([\s\S]*?)\r?\n---/.exec(text);
  return m ? parseYaml(m[1]) : {};
}

function consoleIdForPlatform(platform) {
  for (const [id, info] of Object.entries(CONSOLES)) {
    if (info.name === platform) return id;
  }
  return 'gba';
}

function stubModuleSource(game) {
  const extras = game.extras ?? [];
  const trophies = game.trophies ?? [];
  return `#include <stdint.h>
#include <stddef.h>
#include "module.h"
static const char *BTNS[] = { "A", "B" };
static const dp_copy_version VER[] = { { "v1", "0000000000000000000000000000000000000000", "Stub", "S1", 4 } };
static const dp_copy_slot COPIES[] = { { "main", "Stub copy", DP_COPY_CARTRIDGE, 1, ".bin", 1024, VER, 1 } };
${extras.length ? `static const dp_extra_desc EXTRAS[] = {
${extras.map((e, i) => `  { ${cStr(`ex${i}`)}, ${cStr(e.name)}, ${cStr(e.text ?? '')}, ${e.needs ? '"bonus"' : 'NULL'}, 0 },`).join('\n')}
};` : ''}
${trophies.length ? `static const dp_achievement_desc TROPHIES[] = {
${trophies.map(t => `  { ${cStr(t.id)}, ${cStr(t.title)}, ${cStr(t.description)}, 0 },`).join('\n')}
};` : ''}
static const dp_module_info INFO = {
  ${cStr(game.id)}, ${cStr(game.title)}, ${cStr(game.consoleId)}, ${cStr(game.platform)}, "direct",
  64, 48, 1, 60, 44100.0, 0, 0, BTNS, 2, COPIES, 1,
  ${extras.length ? `EXTRAS, ${extras.length}` : 'NULL, 0'},
  ${trophies.length ? `TROPHIES, ${trophies.length}` : 'NULL, 0'}
};
static uint32_t fb[64 * 48];
static const dp_module_info *m_info(void) { return &INFO; }
static int m_save_path(const char *p) { (void)p; return 1; }
static void m_save_notify(dp_save_notify_fn fn, void *u) { (void)fn; (void)u; }
static void m_unlock_notify(dp_unlock_notify_fn fn, void *u) { (void)fn; (void)u; }
static uint32_t m_sw(void) { return 1u; }
static uint32_t m_sf(void) { return 0u; }
static void m_sp(const char *w) { (void)w; }
static int m_attach(const char *id, const char *p) { (void)id; (void)p; return 1; }
static int m_attached(const char *id) { (void)id; return 0; }
static int m_eavail(const char *id) { (void)id; return 0; }
static int m_eget(const char *id) { (void)id; return 0; }
static int m_eset(const char *id, int on) { (void)id; (void)on; return 0; }
static void m_srate(int r, int raw) { (void)r; (void)raw; }
static int m_start(void) { return 1; }
static int m_step(const dp_input *in) { (void)in; return 1; }
static int m_draw(dp_frame *out) { out->pixels = fb; out->width = 64; out->height = 48; out->stride_pixels = 64; return 1; }
static int m_sound(float *l, float *r, int n) { for (int i = 0; i < n; i++) l[i] = r[i] = 0.0f; return 1; }
static int m_stop(void) { return 0; }
static const char *m_err(void) { return NULL; }
static void m_clr(void) {}
static void m_shut(void) {}
static const dp_module_api API = {
  DP_MODULE_ABI_VERSION, sizeof(dp_module_api),
  m_info, m_save_path, m_save_notify, m_unlock_notify, m_sw, m_sf, m_sp, m_attach, m_attached,
  m_eavail, m_eget, m_eset, m_srate, m_start, m_step, m_draw, m_sound, m_stop, m_err, m_clr, m_shut
};
DP_MODULE_API int dp_module_describe(uint32_t hv, uint32_t *mv, const dp_module_api **oa) {
  if (mv) *mv = DP_MODULE_ABI_VERSION;
  if (hv != DP_MODULE_ABI_VERSION) { if (oa) *oa = NULL; return 0; }
  if (oa) *oa = &API;
  return 1;
}
`;
}

/**
 * Compiles a tiny stub module for each of GAMES from its entry.md in gamesDir. The native launcher lists the games it
 * has a module of, so it shows these and no others.
 */
export function buildRepoStubModules(work, gamesDir = join(REPO, 'games')) {
  const modulesDir = join(work, 'modules');
  mkdirSync(modulesDir, { recursive: true });
  const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
  const shared = process.platform === 'win32'
    ? ['-shared']
    : process.platform === 'darwin'
      ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden']
      : ['-shared', '-fPIC', '-fvisibility=hidden'];
  for (const id of GAMES) {
    const entryPath = join(gamesDir, id, 'entry.md');
    if (!existsSync(entryPath)) throw new Error(`${entryPath} does not exist: GAMES and STEPS in launcher/parity.mjs are for the games compared`);
    const meta = readFrontmatter(entryPath);
    const achPath = join(gamesDir, id, 'src', 'achievements', 'list.js');
    const trophies = existsSync(achPath) ? parseAchievementsList(readFileSync(achPath, 'utf8'), achPath) : [];
    const src = join(work, `stub-${id}.c`);
    writeFileSync(src, stubModuleSource({
      id,
      title: meta.title ?? id,
      platform: meta.platform ?? 'Game Boy Advance',
      consoleId: consoleIdForPlatform(meta.platform),
      extras: Array.isArray(meta.extras) ? meta.extras : [],
      trophies,
    }));
    const res = spawnSync(cc, [
      '-std=c11', '-O2', ...shared, '-I', HERE, '-DDP_MODULE_BUILDING', src,
      '-o', join(modulesDir, `${id}${sharedLibExt()}`),
    ], { encoding: 'utf8', maxBuffer: 1 << 24 });
    if (res.status !== 0) {
      throw new Error(`stub module ${id} failed:\n${res.stderr || res.stdout}`);
    }
  }
  return modulesDir;
}

function serializeScript(steps) {
  return `${steps.map(s => {
    if (s.kind === 'key') return `key ${s.key}`;
    if (s.kind === 'text') return `text ${s.text}`;
    if (s.kind === 'pad') return `pad ${s.button}`;
    if (s.kind === 'mouse') return `mouse ${s.x} ${s.y}`;
    throw new Error(`unknown parity step kind: ${s.kind}`);
  }).join('\n')}\n`;
}

/**
 * gamesDir, or when a port map kept in it is behind the game's code, or a progress.json behind its recordings' results,
 * as `main` writes those some hours after (tools/portmap.mjs, tools/results.mjs), a copy of it with them made again: the
 * website's numbers are the code's and the results' own, and the launcher reads its from the files. `made` gives a
 * version's of each, as it is now.
 */
export function gamesAsTheyAre(gamesDir, work, made = { 'port-map.json': currentPortMap, 'progress.json': currentProgress }) {
  const behind = new Map();
  for (const game of readdirSync(gamesDir)) {
    for (const version of [game, `${game}/c`]) {
      for (const [name, make] of Object.entries(made)) {
        const kept = join(gamesDir, version, 'proof', name), now = make(version);
        if (now && (!existsSync(kept) || JSON.stringify(JSON.parse(readFileSync(kept, 'utf8'))) !== JSON.stringify(now))) behind.set(version, { ...behind.get(version), [name]: now });
      }
    }
  }
  if (!behind.size) return gamesDir;
  const folder = join(work, 'games-now');
  mkdirSync(folder, { recursive: true });
  // a folder's files copied and the folders in it linked, but the ones this changes something under
  const lay = (from, to, own) => {
    mkdirSync(to, { recursive: true });
    for (const entry of readdirSync(from, { withFileTypes: true })) {
      if (own.includes(entry.name)) continue;
      if (entry.isFile()) cpSync(join(from, entry.name), join(to, entry.name));
      else symlinkSync(join(from, entry.name), join(to, entry.name), 'junction');
    }
  };
  const games = new Set([...behind.keys()].map(version => version.split('/')[0]));
  lay(gamesDir, folder, [...games]);
  for (const game of games) {
    lay(join(gamesDir, game), join(folder, game), ['proof', 'c']);
    if (existsSync(join(gamesDir, game, 'c'))) lay(join(gamesDir, game, 'c'), join(folder, game, 'c'), ['proof']);
    for (const version of [game, `${game}/c`]) {
      const proof = join(gamesDir, version, 'proof');
      if (existsSync(proof)) lay(proof, join(folder, version, 'proof'), []);
      if (behind.has(version)) {
        mkdirSync(join(folder, version, 'proof'), { recursive: true });
        for (const [name, now] of Object.entries(behind.get(version))) writeFileSync(join(folder, version, 'proof', name), JSON.stringify(now));
      }
    }
  }
  return folder;
}

/** Runs the shared press sequence against the native C launcher and returns parsed trace objects. */
export function runNativeTrace(launcher, modulesDir, work, steps = STEPS, gamesDir = join(REPO, 'games')) {
  const scriptPath = join(work, 'ui-script.txt');
  const tracePath = join(work, 'native-trace.jsonl');
  const profileDir = join(work, 'native-profile');
  rmSync(profileDir, { recursive: true, force: true });
  writeFileSync(scriptPath, serializeScript(steps));
  const res = spawnSync(launcher, [
    '--allow-unsigned',
    '--ui-size', `${PARITY_WIDTH}x${PARITY_HEIGHT}`,
    '--system-theme', 'light',
    '--modules-dir', modulesDir,
    '--entries-dir', gamesDir,
    '--media-dir', join(work, 'no-media'),
    '--profile', profileDir,
    '--ui-script', scriptPath,
    '--trace-ui', tracePath,
  ], {
    encoding: 'utf8',
    timeout: 60_000,
    env: {
      ...process.env,
      SDL_VIDEODRIVER: 'dummy',
      SDL_AUDIODRIVER: 'dummy',
      SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT: '0x0000/0x0000',
    },
  });
  if (res.status !== 0) {
    throw new Error(`native launcher failed (${res.status ?? res.signal}):\n${res.stderr || res.stdout}`);
  }
  const lines = readFileSync(tracePath, 'utf8').trim().split('\n').filter(Boolean);
  return lines.map(line => JSON.parse(line));
}

const WEB_PAD_INIT = `
  window.__pad = {
    id: 'Standard Gamepad',
    index: 0,
    connected: false,
    mapping: 'standard',
    axes: [0, 0, 0, 0],
    timestamp: 0,
    buttons: Array.from({ length: 17 }, () => ({ pressed: false, touched: false, value: 0 })),
  };
  Object.defineProperty(Navigator.prototype, 'getGamepads', {
    value: () => (window.__pad.connected ? [window.__pad] : []),
    configurable: true,
  });
  window.__connectPad = () => {
    if (!window.__pad.connected) {
      window.__pad.connected = true;
      window.__pad.timestamp = performance.now();
      const ev = new Event('gamepadconnected');
      ev.gamepad = window.__pad;
      window.dispatchEvent(ev);
    }
  };
  window.__padPulse = async (btnIndex) => {
    window.__connectPad();
    window.__pad.buttons[btnIndex].pressed = true;
    window.__pad.buttons[btnIndex].value = 1;
    window.__pad.timestamp = performance.now();
    await new Promise(r => requestAnimationFrame(() => requestAnimationFrame(r)));
    window.__pad.buttons[btnIndex].pressed = false;
    window.__pad.buttons[btnIndex].value = 0;
    window.__pad.timestamp = performance.now();
    await new Promise(r => requestAnimationFrame(() => requestAnimationFrame(r)));
  };
`;

// Leaves only GAMES in the website's rows, and the systems they're for, once the page is read and before the
// launcher's own script reads them: a module runs after the document turns interactive.
const WEB_ONLY_GAMES = `
  document.addEventListener('readystatechange', () => {
    if (document.readyState !== 'interactive') return;
    const kept = new Set(${JSON.stringify(GAMES.map(id => `${id}-dreamport`))});
    for (const row of [document, ...[...document.querySelectorAll('template')].map(template => template.content)]) {
      for (const slot of row.querySelectorAll('.slot[data-game]')) if (!kept.has(slot.dataset.game)) slot.remove();
      const systems = new Set([...row.querySelectorAll('.slot[data-of]')].map(slot => slot.dataset.of));
      for (const slot of row.querySelectorAll('.slot[data-system]')) if (!systems.has(slot.dataset.system)) slot.remove();
    }
  });
`;

const PAD_INDEX = {
  a: 0, b: 1, x: 2, y: 3,
  lb: 4, l: 4, rb: 5, r: 5,
  back: 8, select: 8, start: 9,
  r3: 11, rs: 11,
  up: 12, down: 13, left: 14, right: 15,
};

function keyDescriptor(key) {
  const special = {
    ArrowUp: { key: 'ArrowUp', code: 'ArrowUp' },
    ArrowDown: { key: 'ArrowDown', code: 'ArrowDown' },
    ArrowLeft: { key: 'ArrowLeft', code: 'ArrowLeft' },
    ArrowRight: { key: 'ArrowRight', code: 'ArrowRight' },
    Enter: { key: 'Enter', code: 'Enter', text: '\r' },
    Escape: { key: 'Escape', code: 'Escape' },
    Home: { key: 'Home', code: 'Home' },
    End: { key: 'End', code: 'End' },
    Tab: { key: 'Tab', code: 'Tab' },
    Backspace: { key: 'Backspace', code: 'Backspace' },
    PageUp: { key: 'PageUp', code: 'PageUp' },
    PageDown: { key: 'PageDown', code: 'PageDown' },
    Space: { key: ' ', code: 'Space', text: ' ' },
    '/': { key: '/', code: 'Slash', text: '/' },
    '[': { key: '[', code: 'BracketLeft', text: '[' },
    ']': { key: ']', code: 'BracketRight', text: ']' },
  };
  if (special[key]) return special[key];
  if (key.length === 1 && /[a-z]/i.test(key)) {
    return { key: key.toLowerCase(), code: `Key${key.toUpperCase()}`, text: key.toLowerCase() };
  }
  return { key, code: key };
}

async function settleWeb(page) {
  await page.evaluate(`(async () => {
    const wait = ms => new Promise(r => setTimeout(r, ms));
    const row = document.getElementById('row');
    if (row && (row.classList.contains('out-l') || row.classList.contains('out-r') ||
                row.classList.contains('in-l') || row.classList.contains('in-r'))) {
      await wait(240);
    }
    for (let pass = 0; pass < 8; pass++) {
      await new Promise(r => requestAnimationFrame(() => requestAnimationFrame(r)));
      if (row && (row.classList.contains('out-l') || row.classList.contains('out-r') ||
                  row.classList.contains('in-l') || row.classList.contains('in-r'))) {
        await wait(220);
        continue;
      }
      const finite = document.getAnimations({ subtree: true }).filter(a => {
        const t = a.effect?.getComputedTiming?.();
        return t && t.iterations !== Infinity && a.playState === 'running';
      });
      if (!finite.length) break;
      await Promise.allSettled(finite.map(a => a.finished));
    }
    await new Promise(r => requestAnimationFrame(() => requestAnimationFrame(r)));
  })()`);
}

async function readWebState(page, stepIndex) {
  return page.evaluate(`((step) => {
    const root = document.documentElement;
    const launcher = document.getElementById('launcher');
    const view = launcher?.dataset.view || 'catalog';
    const openDlg = document.querySelector('dialog[open]');
    const tab = document.querySelector('#launcher .tabs .tab[aria-selected="true"]')?.dataset.filter || launcher?.dataset.filter || 'dreamports';
    const searchInput = document.getElementById('search-input');
    const searchBox = document.getElementById('search');
    const searchOpen = !!(searchBox && !searchBox.hidden);
    const searchQuery = searchOpen ? (searchInput?.value ?? '') : '';
    const sysHead = document.getElementById('sys-head');
    let system = null;
    if (sysHead && !sysHead.hidden) {
      const title = document.getElementById('sys-name')?.textContent?.trim();
      const tmpl = document.getElementById('slots-' + tab);
      const match = tmpl ? [...tmpl.content.querySelectorAll('.slot[data-system]')].find(el => el.dataset.title === title) : null;
      system = match?.dataset.system ?? null;
    }
    const rowSlots = [...document.querySelectorAll('#row .slot')];
    const slotCount = rowSlots.length || 1;
    const selSlot = rowSlots.find(s => s.classList.contains('is-sel')) ?? rowSlots[0] ?? null;
    let selectedKind = 'empty';
    let selectedId = null;
    if (selSlot) {
      if (selSlot.dataset.system) {
        selectedKind = 'system';
        selectedId = selSlot.dataset.system;
      } else if (selSlot.dataset.game) {
        selectedKind = 'game';
        selectedId = selSlot.dataset.game.replace(/-dreamport$/, '');
      } else if (selSlot.dataset.href) {
        selectedKind = 'start';
        selectedId = 'start';
      }
    }
    const game = (view === 'inspect' || view === 'make' || view === 'achievements')
      ? ((openDlg?.dataset.game ?? '').replace(/-dreamport$/, '') || null)
      : null;
    let extraIndex = null;
    if (view === 'inspect' && openDlg) {
      const tabs = [...openDlg.querySelectorAll('.x-row [role="tab"]')];
      if (tabs.length) extraIndex = Math.max(0, tabs.findIndex(t => t.getAttribute('aria-selected') === 'true'));
    }
    let othersOpen = null;
    if (view === 'make' && openDlg) {
      const fold = openDlg.querySelector('details.mk-others');
      if (fold) othersOpen = fold.classList.contains('is-open') || fold.open;
    }
    const aboutSection = view === 'about'
      ? (document.querySelector('#card-about .about-nav a[aria-current="true"]')?.dataset.sec ?? 'dreamport')
      : null;
    const hasChoices = view === 'settings'
      ? !(document.getElementById('forget-wrap')?.hidden ?? true)
      : null;
    const ls = (k) => {
      try { return localStorage.getItem('dreamports:' + k); } catch { return null; }
    };
    const isDark = root.dataset.theme ? root.dataset.theme === 'dark' : false;
    return {
      step,
      screen: view,
      input: root.dataset.input || 'keys',
      sound: document.getElementById('btn-sound')?.getAttribute('aria-checked') === 'true',
      theme: isDark ? 'dark' : 'light',
      motion: root.dataset.motion === 'calm' ? 'calm' : 'full',
      early: ls('unfinished') === 'show',
      transition: ls('transition') || 'pixels',
      logoPose: ls('logo-pose') || 'leap',
      logoColour: ls('logo-colour') || 'deep',
      tab,
      system,
      searchOpen,
      searchQuery,
      selectedKind,
      selectedId,
      slotCount,
      game,
      extraIndex,
      othersOpen,
      aboutSection,
      hasChoices,
    };
  })(${stepIndex})`);
}

/** Runs the shared press sequence against the built website in headless Chrome and returns traces. */
export async function runWebTrace(distDir, work, steps = STEPS) {
  if (!existsSync(join(distDir, 'index.html'))) {
    throw new Error(`${distDir}/index.html does not exist: run npm run build first`);
  }
  const server = await serveRepository({
    root: distDir,
    answer: async (_req, res, path) => {
      if (path === '/api/me') {
        res.writeHead(200, { 'content-type': 'application/json', 'cache-control': 'no-store' });
        res.end(JSON.stringify({ player: null }));
        return true;
      }
      return false;
    },
  });
  const page = await openChrome({ profile: join(work, 'chrome'), headless: true, fresh: true, controllers: true });
  try {
    await page.send('Emulation.setDeviceMetricsOverride', {
      width: PARITY_WIDTH,
      height: PARITY_HEIGHT,
      deviceScaleFactor: 1,
      mobile: false,
    });
    await page.send('Emulation.setEmulatedMedia', {
      media: 'screen',
      features: [
        { name: 'prefers-color-scheme', value: 'light' },
        { name: 'prefers-reduced-motion', value: 'no-preference' },
      ],
    });
    await page.send('Page.addScriptToEvaluateOnNewDocument', { source: WEB_PAD_INIT });
    await page.send('Page.addScriptToEvaluateOnNewDocument', { source: WEB_ONLY_GAMES });
    await go(page, `${server.url}/`);
    await until(page, `document.getElementById('launcher')?.classList.contains('is-laid')`, 'launcher layout', 10_000);
    await settleWeb(page);

    const states = [await readWebState(page, 0)];
    for (let i = 0; i < steps.length; i++) {
      const s = steps[i];
      if (s.kind === 'key') {
        const d = keyDescriptor(s.key);
        await page.send('Input.dispatchKeyEvent', { type: 'keyDown', ...d });
        await page.send('Input.dispatchKeyEvent', { type: 'keyUp', key: d.key, code: d.code });
      } else if (s.kind === 'text') {
        for (const ch of s.text) {
          const code = /[a-z]/i.test(ch) ? `Key${ch.toUpperCase()}` : undefined;
          await page.send('Input.dispatchKeyEvent', { type: 'keyDown', key: ch, ...(code ? { code } : {}), text: ch });
          await page.send('Input.dispatchKeyEvent', { type: 'keyUp', key: ch, ...(code ? { code } : {}) });
        }
      } else if (s.kind === 'pad') {
        const idx = PAD_INDEX[s.button];
        if (idx === undefined) throw new Error(`unknown pad button: ${s.button}`);
        await page.evaluate(`window.__padPulse(${idx})`);
      } else if (s.kind === 'mouse') {
        await page.send('Input.dispatchMouseEvent', { type: 'mouseMoved', x: s.x, y: s.y });
        await page.send('Input.dispatchMouseEvent', { type: 'mousePressed', x: s.x, y: s.y, button: 'left', clickCount: 1 });
        await page.send('Input.dispatchMouseEvent', { type: 'mouseReleased', x: s.x, y: s.y, button: 'left', clickCount: 1 });
      }
      await settleWeb(page);
      states.push(await readWebState(page, i + 1));
    }
    return states;
  } finally {
    await page.close();
    await server.close();
  }
}

/** Compares every step between the native C launcher and the website launcher. */
export async function checkParity({
  launcher = null,
  distDir = join(REPO, 'dist'),
  gamesDir = join(REPO, 'games'),
  work = join(LOCAL, 'tmp', 'launcher-parity'),
  steps = STEPS,
} = {}) {
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const program = launcher ?? buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    const games = gamesAsTheyAre(gamesDir, work);
    const modulesDir = buildRepoStubModules(work, games);
    const nativeStates = runNativeTrace(program, modulesDir, work, steps, games);
    const webStates = await runWebTrace(distDir, work, steps);
    assert.equal(nativeStates.length, steps.length + 1, `native trace count (${nativeStates.length}) != ${steps.length + 1}`);
    assert.equal(webStates.length, steps.length + 1, `web trace count (${webStates.length}) != ${steps.length + 1}`);
    const diffs = [];
    for (let i = 0; i <= steps.length; i++) {
      const nat = nativeStates[i];
      const web = webStates[i];
      const stepLabel = i === 0 ? 'initial' : steps[i - 1].label;
      for (const field of Object.keys(web)) {
        if (nat[field] !== web[field]) {
          diffs.push({ step: i, label: stepLabel, field, native: nat[field], web: web[field] });
        }
      }
    }
    return { total: steps.length + 1, diffs, nativeStates, webStates };
  } finally {
    // caller may inspect work on failure; clean on CLI success below
  }
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const work = join(LOCAL, 'tmp', 'launcher-parity');
  const { total, diffs } = await checkParity({ work });
  if (diffs.length) {
    console.error(`DIFF: ${diffs.length} field mismatches across ${total} states:`);
    for (const d of diffs.slice(0, 20)) {
      console.error(`  step ${d.step} (${d.label}) .${d.field}: native=${JSON.stringify(d.native)} web=${JSON.stringify(d.web)}`);
    }
    process.exit(1);
  }
  rmSync(work, { recursive: true, force: true });
  console.log(`ok   all ${total} launcher states match 1:1 (key, controller, mouse, text)`);
}

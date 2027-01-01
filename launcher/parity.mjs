// The launcher on a computer and the launcher on the site are one program (web/build.mjs), and this holds them to it: the
// same list of keys, controller buttons, clicks and words played in both (--ui-script, --trace-ui) leaves each in the
// same state after every press, and the same screens, a game's in-game Settings among them, come out as the same picture.
// The computer's runs with no window, and the site's in headless Chrome.
//
//   node launcher/parity.mjs
//
// A screen that differs is written beside a picture of where, in .dreamports/tmp/launcher-parity/.
// SPDX-License-Identifier: MIT

import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, rmSync, symlinkSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { parse as parseYaml } from 'yaml';
import { CONSOLES } from '../kit/consoles.js';
import { parseAchievementsList } from '../src/lib/achievements-parse.mjs';
import { buildLauncher, buildModule, buildWasm, cKit, sharedLibExt, sharedLibFlags } from '../tools/lib/c.mjs';
import { go, openChrome } from '../tools/lib/chrome.mjs';
import { LOCAL, REPO } from '../tools/lib/paths.mjs';
import { png } from '../tools/lib/png.mjs';
import { serveRepository } from '../tools/lib/server.mjs';
import { gamesAsTheyAre } from './games-now.mjs';
import { compare } from './look.mjs';
import { buildWebLauncher } from './web/build.mjs';
import { webDisk } from './web/disk.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
export const PARITY_WIDTH = 1280;
export const PARITY_HEIGHT = 760;

/**
 * The games both show while they're compared, whatever others games/ has. The presses in STEPS are counted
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
 * The presses played in both.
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
  const shared = sharedLibFlags();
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

// a game held at its third frame, with its Settings open
const IN_GAME = ['--headless', '--hold-key', 'H', '--frames', '3'];

/** The screens compared as pictures: the launcher's words, the keys pressed one a frame, and which dump it's the last frame of. */
export const PICTURES = [
  { name: 'systems-light', dump: 'catalog', keys: '........' },
  { name: 'systems-dark', dump: 'catalog', keys: '........', theme: 'dark' },
  { name: 'game-light', dump: 'catalog', keys: '.'.repeat(12), words: ['--open', 'game/sonic-advance'] },
  { name: 'game-early-dark', dump: 'catalog', keys: '.'.repeat(12), words: ['--open', 'game/the-sims'], theme: 'dark' },
  { name: 'make-light', dump: 'catalog', keys: '.'.repeat(12), words: ['--open', 'make/ghosts-n-goblins'] },
  { name: 'settings-light', dump: 'settings', keys: '........', words: ['--settings'] },
  { name: 'settings-dark', dump: 'settings', keys: 'DDDDDDDD', words: ['--settings'], theme: 'dark' },
  { name: 'about-light', dump: 'about', keys: '........', words: ['--about'] },
  { name: 'profile-light', dump: 'profile', keys: '........', words: ['--show-profile'] },
  { name: 'phone-light', dump: 'catalog', keys: '........', words: ['--input-mode', 'touch'], size: '390x844' },
  { name: 'phone-settings-light', dump: 'settings', keys: '........', words: ['--settings', '--input-mode', 'touch'], size: '390x844' },
  // in a game: its Settings, in each of its tabs
  ...[['play', 'DD..'], ['states', `]${'.'.repeat(20)}`], ['display', `]${'.'.repeat(20)}]${'.'.repeat(20)}`], ['extras', `TA${'.'.repeat(20)}`]].flatMap(([tab, keys]) => (
    ['light', 'dark'].map(theme => ({ name: `in-game-${tab}-${theme}`, dump: 'pause', keys, words: IN_GAME, game: true, theme })))),
  { name: 'in-game-phone', dump: 'pause', keys: 'DD..', words: [...IN_GAME, '--input-mode', 'touch'], game: true, size: '390x844' },
];

// A game of the project's own, for what only shows while one plays: nobody's copy is needed for it.
const MADE_UP = 'parity-game', COPY = Buffer.from('A MADE-UP CARTRIDGE');
const MADE_UP_C = `#include "console.h"
#include "page.h"
#include <stdint.h>
static uint32_t frames;
EXPORT("dp_vblank_keys") void dp_vblank_keys(uint32_t keys) { (void)keys; }
EXPORT("dp_sound_output") void dp_sound_output(int rate, int raw) { (void)rate; (void)raw; }
EXPORT("dp_extra_set") void dp_extra_set(uint32_t index, int32_t on) { (void)index; (void)on; }
void game_start(void) { frames = 0; }
void game_step(uint32_t buttons) { (void)buttons; frames++; }
void game_draw(void) {
  uint32_t *px = kit_screen(SCREEN_W, SCREEN_H);
  for (int i = 0; i < SCREEN_W * SCREEN_H; i++) px[i] = 0xFF102030u + (uint32_t)(i % SCREEN_W) * 2u;
}
void game_sound(float *left, float *right, int count) { for (int i = 0; i < count; i++) left[i] = right[i] = 0.0f; }
`;
const MADE_UP_META = {
  gameId: MADE_UP, title: 'Parity Dreamport', consoleId: 'gba', consoleName: 'Game Boy Advance',
  screenWidth: 64, screenHeight: 48, frameTicks: 1, frameClock: 60, soundRate: 48000, hasTouch: false, usesDisc: false,
  buttons: ['A', 'B', 'L', 'R', 'SELECT', 'START', 'UP', 'DOWN', 'LEFT', 'RIGHT'],
  copies: [{
    id: 'main', label: 'Made-up cartridge', kind: 'cartridge', required: true, extensions: '.gba', maxBytes: 1 << 20,
    versions: [{ name: 'Made-up', sha1: createHash('sha1').update(COPY).digest('hex'), title: 'PARITY', code: 'PA', sizeBytes: COPY.length }],
  }],
  extras: [{ id: 'extra', name: 'An extra', description: 'A made-up extra.', needsCopy: null, defaultOn: false }],
  hasExtraSet: true, hasViewSet: false,
};

// the words both are started with for a picture, with where each has its files
const wordsOf = (picture, at, dump) => [
  ...(picture.game ? [at.game, at.copy, '--no-remember'] : ['--modules-dir', at.modules]), '--allow-unsigned', '--draw-menus', 'processor',
  '--ui-size', picture.size ?? `${PARITY_WIDTH}x${PARITY_HEIGHT}`, '--theme', picture.theme ?? 'light', '--entries-dir', at.entries,
  '--media-dir', at.media, '--profile', at.profile, ...(picture.words ?? []), `--dump-${picture.dump}`, dump, '--ui-keys', picture.keys,
];
const QUIET = { SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy', SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT: '0x0000/0x0000' };

// the last frame of a dump: each frame is its width, its height, then its pixels
function lastOf(bytes, name) {
  let at = 0, last = null;
  while (at + 8 <= bytes.length) {
    const width = bytes.readUInt32LE(at), height = bytes.readUInt32LE(at + 4), size = width * height * 4;
    if (!size || at + 8 + size > bytes.length) throw new Error(`${name}'s dump is not whole frames`);
    last = { width, height, rgba: Uint8Array.from(bytes.subarray(at + 8, at + 8 + size)) };
    at += 8 + size;
  }
  if (!last) throw new Error(`${name}'s dump holds no frame`);
  for (let i = 3; i < last.rgba.length; i += 4) last.rgba[i] = 255;
  return last;
}

/**
 * The site's launcher in headless Chrome, with the site's files as its disk, the games compared and the made-up one:
 * { run(words, files), close() }, where `run` starts it with `words` and gives the last frame of, or all of, `back`.
 */
async function openSite(work, games, madeUpWasm, program) {
  const disk = await webDisk({ gamesDir: games, only: GAMES });
  const text = JSON.stringify(disk.text);
  const scripts = join(HERE, 'web');
  const server = await serveRepository({
    async answer(_request, response, path) {
      const [type, body] = path === '/' ? ['text/html', '<!doctype html><style>body { margin: 0 } canvas { display: block; width: 100vw; height: 100vh }</style><canvas></canvas>']
        : path === '/disk.json' ? ['application/json', text]
        : path === '/launcher.wasm' ? ['application/wasm', readFileSync(program)]
        : path === '/game.wasm' ? ['application/wasm', readFileSync(madeUpWasm)]
        : /^\/web\/[a-z]+\.js$/.test(path) ? ['text/javascript', readFileSync(join(scripts, path.slice(5)))] : [];
      if (!type) return false;
      response.writeHead(200, { 'content-type': type, 'cache-control': 'no-store' });
      response.end(body);
      return true;
    },
  });
  const page = await openChrome({ profile: join(work, 'chrome'), headless: true, fresh: true, webgl: true });
  await go(page, `${server.url}/`);
  return {
    async run(words, { files = {}, back, last = false }) {
      // the window is the size the words ask for, as the computer's is
      const [width, height] = words[words.indexOf('--ui-size') + 1].split('x').map(Number);
      await page.send('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: 1, mobile: false });
      const got = await page.evaluate(`(async () => {
        const { runLauncher } = await import('/web/launcher.js');
        window.program ??= await WebAssembly.compileStreaming(fetch('/launcher.wasm'));
        window.disk ??= await fetch('/disk.json').then(answer => answer.json());
        const said = [];
        const run = await runLauncher({
          canvas: document.querySelector('canvas'), program, args: ${JSON.stringify(words)}, env: ${JSON.stringify(QUIET)},
          games: () => '/game.wasm', say: line => said.push(line), ask: () => Promise.reject(new Error('nothing is asked of a server here')),
          setup(files) {
            for (const [path, text] of disk) files.put(path, text);
            for (const [path, text] of Object.entries(${JSON.stringify(files)})) files.put(path, text);
            for (const folder of ['/profile', '/tmp', '/out']) files.folder(folder);
          },
        });
        const code = await run.over, file = run.files.get(${JSON.stringify(back)});
        if (code || !file?.bytes) return { said: said.slice(-20).join('\\n'), code };
        let bytes = file.bytes.slice(0, file.size);
        if (${last}) {
          const sizes = new DataView(bytes.buffer);
          bytes = bytes.subarray(bytes.length - 8 - sizes.getUint32(0, true) * sizes.getUint32(4, true) * 4);
        }
        const url = await new Promise(done => { const reader = new FileReader(); reader.onload = () => done(reader.result); reader.readAsDataURL(new Blob([bytes])); });
        return { bytes: url.slice(url.indexOf(',') + 1) };
      })()`);
      if (got?.bytes === undefined) throw new Error(`the site's launcher ended with ${got?.code}: ${words.join(' ')}\n${got?.said}`);
      return Buffer.from(got.bytes, 'base64');
    },
    async close() {
      await page.close();
      await server.close();
    },
  };
}

/** Plays the presses in both launchers and draws the pictures in both. `diffs` and `pictures` say what isn't the same. */
export async function checkParity({
  launcher = null,
  program = null,
  gamesDir = join(REPO, 'games'),
  work = join(LOCAL, 'tmp', 'launcher-parity'),
  steps = STEPS,
  pictures = PICTURES,
} = {}) {
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  const native = launcher ?? buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
  const games = gamesAsTheyAre(gamesDir, work), modules = buildRepoStubModules(work, games);
  // with no recordings by it, as the site's has none here: the computer's looks for them beside the games' folder
  const alone = join(work, 'alone', 'games');
  mkdirSync(dirname(alone));
  symlinkSync(games, alone, 'junction');
  const kit = cKit('made-up'), source = join(work, 'parity-game.c'), copy = join(work, 'parity.gba');
  const module = join(work, `${MADE_UP}${sharedLibExt()}`), wasm = join(work, 'game.wasm');
  writeFileSync(source, MADE_UP_C);
  writeFileSync(copy, COPY);
  await buildModule([...kit.launcherHost.direct, source], module, { folders: kit.folders, meta: MADE_UP_META });
  await buildWasm([...kit.sources, source], wasm, { folders: kit.folders });
  const page = program ?? await buildWebLauncher(join(work, 'launcher.wasm'), { more: [MADE_UP_META] });
  const nativeStates = runNativeTrace(native, modules, work, steps, games);
  const site = await openSite(work, games, wasm, page);
  const diffs = [], off = [];
  let webStates;
  try {
    const at = { modules: '/modules', entries: '/modules', media: '/none', profile: '/profile', game: `/modules/${MADE_UP}.so`, copy: '/parity.gba' };
    const trace = await site.run(['--allow-unsigned', '--ui-size', `${PARITY_WIDTH}x${PARITY_HEIGHT}`, '--system-theme', 'light', '--modules-dir', at.modules,
      '--media-dir', at.media, '--profile', at.profile, '--ui-script', '/script.txt', '--trace-ui', '/out/trace'], { files: { '/script.txt': serializeScript(steps) }, back: '/out/trace' });
    webStates = trace.toString().trim().split('\n').map(line => JSON.parse(line));
    writeFileSync(join(work, 'site-trace.jsonl'), trace);
    assert.equal(nativeStates.length, steps.length + 1, 'the computer\'s launcher says its state after every press');
    assert.equal(webStates.length, steps.length + 1, 'and the site\'s does too');
    for (const [i, one] of nativeStates.entries()) {
      for (const field of new Set([...Object.keys(one), ...Object.keys(webStates[i])])) {
        if (JSON.stringify(one[field]) !== JSON.stringify(webStates[i][field])) diffs.push({ step: i, label: i ? steps[i - 1].label : 'initial', field, native: one[field], web: webStates[i][field] });
      }
    }
    for (const picture of pictures) {
      const dump = join(work, `${picture.name}.bin`), profile = join(work, `profile-${picture.name}`);
      const done = spawnSync(native, wordsOf(picture, { modules, entries: alone, media: join(work, 'no-media'), profile, game: module, copy }, dump),
        { cwd: work, encoding: 'utf8', timeout: 60_000, maxBuffer: 1 << 26, env: { ...process.env, ...QUIET } });
      if (done.status !== 0) throw new Error(`the computer's launcher ended with ${done.status ?? done.signal} at ${picture.name}:\n${done.stderr || done.stdout}`);
      const here = lastOf(readFileSync(dump), picture.name);
      rmSync(dump);
      const there = lastOf(await site.run(wordsOf(picture, at, '/out/dump'), { files: { '/parity.gba': COPY.toString() }, back: '/out/dump', last: true }), picture.name);
      const found = compare(there, here);
      if (found.same) continue;
      writeFileSync(join(work, `${picture.name}.computer.png`), png(here.width, here.height, here.rgba));
      writeFileSync(join(work, `${picture.name}.site.png`), png(there.width, there.height, there.rgba));
      if (found.where) writeFileSync(join(work, `${picture.name}.where.png`), png(here.width, here.height, found.where));
      off.push({ name: picture.name, different: found.different });
    }
  } finally {
    await site.close();
  }
  return { total: steps.length + 1, diffs, pictures: off, nativeStates, webStates };
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const work = join(LOCAL, 'tmp', 'launcher-parity');
  const { total, diffs, pictures } = await checkParity({ work });
  for (const d of diffs.slice(0, 20)) console.error(`DIFF step ${d.step} (${d.label}) .${d.field}: computer=${JSON.stringify(d.native)} site=${JSON.stringify(d.web)}`);
  for (const p of pictures) console.error(`DIFF ${p.name}: ${p.different < 0 ? 'another size' : `${p.different} pixels`}, see ${join(work, p.name)}.where.png`);
  if (diffs.length || pictures.length) process.exit(1);
  rmSync(work, { recursive: true, force: true });
  console.log(`ok   the same after each of ${total - 1} presses, and ${PICTURES.length} screens the same`);
}

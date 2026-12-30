// The launcher's look, kept as pictures. Draws each of the launcher's own screens as a window of
// 1280 by 760 would show it, with no window opened, on a catalog of made-up games, and holds each
// to its reference picture in launcher/look/. No browser and no website is part of this.
//
//   node launcher/look.mjs            draw every screen and compare it with its reference
//   node launcher/look.mjs --write    draw every screen and keep it as the new reference
//   node launcher/look.mjs --card     draw every screen as a window does, through the graphics card's list (canvas.h),
//                                     which SDL's own renderer draws here, and compare it with the same references
//
// A screen that differs is written beside a picture of where, in .dreamports/tmp/launcher-look/.
// SPDX-License-Identifier: MIT

import { execFile, spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { availableParallelism } from 'node:os';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { promisify } from 'node:util';
import { inflateSync } from 'node:zlib';
import { buildLauncher, sharedLibExt, sharedLibFlags } from '../tools/lib/c.mjs';
import { LOCAL } from '../tools/lib/paths.mjs';
import { png } from '../tools/lib/png.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));

/** Where the reference pictures are kept. */
export const LOOK_DIR = join(HERE, 'look');
/** The window every reference picture is drawn for: the launcher's own first size. */
export const LOOK_WIDTH = 1280;
export const LOOK_HEIGHT = 760;
/**
 * How far a pixel's red, green or blue may be from its reference before it counts as different, and how
 * many such pixels a picture may have. A processor that joins a multiply and an add rounds a blend's last
 * bit another way, which is no change to the look; a moved edge or a new colour is thousands of pixels.
 */
export const LOOK_CHANNEL_SLACK = 3;
export const LOOK_PIXEL_SLACK = 64;
/**
 * The same for a picture the graphics card's list drew: a card rounds each see-through part laid on another its own
 * way, and a menu has up to a dozen of them one on another, so a whole card may be a shade off, which nobody can see.
 */
export const CARD_CHANNEL_SLACK = 8;

/**
 * A PNG's size and pixels as RGBA bytes: 8 bits a channel, RGB or RGBA, not interlaced, which is every
 * reference picture kept here.
 * @param {Uint8Array} bytes
 * @returns {{ width: number, height: number, rgba: Uint8Array }}
 */
export function readPng(bytes) {
  const file = Buffer.from(bytes.buffer, bytes.byteOffset, bytes.length);
  if (file.length < 8 || file.readUInt32BE(0) !== 0x89504E47 || file.readUInt32BE(4) !== 0x0D0A1A0A) throw new Error('not a PNG');
  let header = null;
  const data = [];
  for (let at = 8; at + 12 <= file.length;) {
    const size = file.readUInt32BE(at);
    const type = file.toString('latin1', at + 4, at + 8);
    if (at + 12 + size > file.length) throw new Error('PNG cut short');
    const body = file.subarray(at + 8, at + 8 + size);
    if (type === 'IHDR') header = body;
    else if (type === 'IDAT') data.push(body);
    else if (type === 'IEND') break;
    at += 12 + size;
  }
  if (!header || header.length < 13) throw new Error('PNG with no header');
  const width = header.readUInt32BE(0);
  const height = header.readUInt32BE(4);
  const channels = header[9] === 6 ? 4 : header[9] === 2 ? 3 : 0;
  if (header[8] !== 8 || !channels || header[12] !== 0) throw new Error('only 8-bit RGB or RGBA PNGs, not interlaced, are read');
  const line = width * channels;
  const rows = inflateSync(Buffer.concat(data));
  if (rows.length < (line + 1) * height) throw new Error('PNG cut short');
  const flat = new Uint8Array(line * height);
  for (let y = 0; y < height; y++) {
    const filter = rows[y * (line + 1)];
    const from = y * (line + 1) + 1;
    const to = y * line;
    for (let x = 0; x < line; x++) {
      const left = x >= channels ? flat[to + x - channels] : 0;
      const up = y ? flat[to + x - line] : 0;
      const corner = y && x >= channels ? flat[to + x - line - channels] : 0;
      let guess = 0;
      if (filter === 1) guess = left;
      else if (filter === 2) guess = up;
      else if (filter === 3) guess = (left + up) >> 1;
      else if (filter === 4) {
        const p = left + up - corner;
        const a = Math.abs(p - left), b = Math.abs(p - up), c = Math.abs(p - corner);
        guess = a <= b && a <= c ? left : b <= c ? up : corner;
      } else if (filter !== 0) throw new Error(`PNG row filter ${filter} is not known`);
      flat[to + x] = (rows[from + x] + guess) & 255;
    }
  }
  if (channels === 4) return { width, height, rgba: flat };
  const rgba = new Uint8Array(width * height * 4);
  for (let i = 0; i < width * height; i++) {
    rgba[i * 4] = flat[i * 3];
    rgba[i * 4 + 1] = flat[i * 3 + 1];
    rgba[i * 4 + 2] = flat[i * 3 + 2];
    rgba[i * 4 + 3] = 255;
  }
  return { width, height, rgba };
}

/** The made-up games every picture shows: nothing of a real game is drawn. */
const GAMES = [
  // its page shows extras, trophies and how it is played, so the picture of a game's page has them all
  {
    id: 'look-comet', title: 'Comet Courier Dreamport', console: 'gba', consoleName: 'Game Boy Advance', year: 2002,
    controls: '[keyboard, controller]',
    extras: [
      { id: 'wide-view', name: 'Wide view', icon: 'aspect-ratio', text: 'See more of each route, with every pixel still sharp.' },
      { id: 'quick-mail', name: 'Quick mail', icon: 'zap', text: 'Hold a button and the courier runs faster.', needs: 'Comet Courier 2' },
      { id: 'fixes', name: 'Fixes', icon: 'bug', text: 'The made-up bugs, fixed.' },
    ],
    trophies: 8,
  },
  { id: 'look-harbour', title: 'Harbour Lights Dreamport', console: 'gba', consoleName: 'Game Boy Advance', year: 2004 },
  { id: 'look-orchard', title: 'Orchard Knight Dreamport', console: 'nes', consoleName: 'Nintendo Entertainment System', year: 1989 },
];

/**
 * The screens kept as pictures: the launcher's words, the keys pressed one a frame ('.' presses nothing),
 * and which dump the picture is the last frame of.
 */
export const SCREENS = [
  { name: 'systems-light', theme: 'light', dump: 'catalog', keys: '........' },
  { name: 'systems-dark', theme: 'dark', dump: 'catalog', keys: '........' },
  { name: 'games-light', theme: 'light', dump: 'catalog', keys: `A${'.'.repeat(44)}` },
  // the games row with controller hints (round A/B/Y/RS buttons and Menu/Select icons)
  { name: 'games-pad-light', theme: 'light', dump: 'catalog', keys: `A${'.'.repeat(44)}`, words: ['--input-mode', 'pad'] },
  // a system's row coming in, about 70 ms after the systems' row has gone: part faded, part way in from the right
  { name: 'games-entering-light', theme: 'light', dump: 'catalog', keys: '.A..............' },
  // a game's page once it has come in, then part way in and part way out: its picture in the air between its card
  // and its place, its words and Play on their way, and the menu fading under them
  { name: 'inspect-light', theme: 'light', dump: 'catalog', keys: `A${'.'.repeat(44)}A${'.'.repeat(50)}` },
  { name: 'inspect-opening-light', theme: 'light', dump: 'catalog', keys: `A${'.'.repeat(44)}A.......` },
  { name: 'inspect-closing-light', theme: 'light', dump: 'catalog', keys: `A${'.'.repeat(44)}A${'.'.repeat(50)}B.....` },
  // a step along the row, 96 ms in: the row on its way, the cursor's corners pinched in, the nameplate between sizes
  { name: 'games-moving-light', theme: 'light', dump: 'catalog', keys: `A${'.'.repeat(44)}R.....` },
  // and the row's end, 96 ms into its bump
  { name: 'games-bump-light', theme: 'light', dump: 'catalog', keys: `A${'.'.repeat(44)}L.....` },
  { name: 'settings-light', theme: 'light', dump: 'settings', keys: '........', words: ['--settings'] },
  { name: 'settings-dark', theme: 'dark', dump: 'settings', keys: '........', words: ['--settings'] },
  // the bottom of Settings, its launcher's own rows, Forget my choices, and Your privacy
  { name: 'settings-end-light', theme: 'light', dump: 'settings', keys: 'DDDDDDDDDDDDD', words: ['--settings'] },
  { name: 'about-light', theme: 'light', dump: 'about', keys: '........', words: ['--about'] },
  { name: 'profile-light', theme: 'light', dump: 'profile', keys: '........', words: ['--show-profile'] },
  { name: 'controls-light', theme: 'light', dump: 'controls', keys: '........', words: ['--controls'] },
  { name: 'trophies-light', theme: 'light', dump: 'achievements', keys: `A${'.'.repeat(44)}Y....` },
];

const moduleSource = game => `
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "module.h"
static const char *BTNS[] = { "A", "B" };
static const dp_copy_version VER[] = { { "v1", "0000000000000000000000000000000000000000", "Made-up", "M1", 4 } };
static const dp_copy_slot COPIES[] = { { "main", "Made-up copy", DP_COPY_CARTRIDGE, 1, ".mu", 1024, VER, 1 } };
${(game.extras ?? []).length ? `static const dp_extra_desc EXTRAS[] = {
${game.extras.map(e => `  { "${e.id}", "${e.name}", "", ${e.needs ? '"bonus"' : 'NULL'}, 0 },`).join('\n')}
};` : ''}
${game.trophies ? `static const dp_achievement_desc TROPHIES[] = {
${Array.from({ length: game.trophies }, (_, i) => `  { "t${i}", "Trophy ${i + 1}", "A made-up trophy.", 0 },`).join('\n')}
};` : ''}
static const dp_module_info INFO = {
  "${game.id}", "${game.title}", "${game.console}", "${game.consoleName}", "direct",
  64, 48, 1, 60, 44100.0, 0, 0, BTNS, 2, COPIES, 1,
  ${(game.extras ?? []).length ? `EXTRAS, ${game.extras.length}` : 'NULL, 0'}, ${game.trophies ? `TROPHIES, ${game.trophies}` : 'NULL, 0'}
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

function run(command, words, options = {}) {
  const done = spawnSync(command, words, { encoding: 'utf8', maxBuffer: 1 << 26, ...options });
  if (done.status !== 0) throw new Error(`${command} ${words.join(' ')} ended with ${done.status ?? done.signal}:\n${done.stderr || done.stdout}`);
  return done;
}

/** The made-up games as modules, with their entries, in `work`. */
function madeUpCatalog(work) {
  const modules = join(work, 'modules');
  const entries = join(work, 'entries');
  mkdirSync(modules, { recursive: true });
  const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
  const shared = sharedLibFlags();
  for (const game of GAMES) {
    const source = join(work, `${game.id}.c`);
    writeFileSync(source, moduleSource(game));
    run(cc, ['-std=c11', '-O2', ...shared, '-I', HERE, '-DDP_MODULE_BUILDING', source, '-o', join(modules, `${game.id}${sharedLibExt()}`)]);
    mkdirSync(join(entries, game.id), { recursive: true });
    const extras = (game.extras ?? []).flatMap(e => [`  - name: ${e.name}`, `    icon: ${e.icon}`, `    text: ${e.text}`, ...(e.needs ? [`    needs: ${e.needs}`] : [])]);
    writeFileSync(join(entries, game.id, 'entry.md'), [
      '---', `title: ${game.title}`, `platform: ${game.consoleName}`, `year: ${game.year}`, 'developer: Nobody',
      'summary: A made-up game for the pictures of the launcher.', 'needs: A made-up copy',
      ...(game.controls ? [`controls: ${game.controls}`] : []), ...(extras.length ? ['extras:', ...extras] : []), '---', '',
    ].join('\n'));
  }
  return { modules, entries };
}

/** The last frame of a dump the launcher wrote: each frame is its width, its height, then its pixels. */
function lastFrame(file) {
  const bytes = readFileSync(file);
  let at = 0;
  let last = null;
  while (at + 8 <= bytes.length) {
    const width = bytes.readUInt32LE(at);
    const height = bytes.readUInt32LE(at + 4);
    const size = width * height * 4;
    if (!width || !height || at + 8 + size > bytes.length) throw new Error(`${file} is not whole frames`);
    last = { width, height, rgba: new Uint8Array(bytes.buffer, bytes.byteOffset + at + 8, size) };
    at += 8 + size;
  }
  if (!last) throw new Error(`${file} holds no frame`);
  const rgba = Uint8Array.from(last.rgba);
  for (let i = 3; i < rgba.length; i += 4) rgba[i] = 255;
  return { width: last.width, height: last.height, rgba };
}

/**
 * One screen as the launcher draws it for a window of `width` by `height`.
 * @returns {Promise<{ width: number, height: number, rgba: Uint8Array }>}
 */
export async function drawScreen(launcher, catalog, screen, work, { width = LOOK_WIDTH, height = LOOK_HEIGHT, card = false } = {}) {
  const profile = join(work, `profile-${screen.name}`);
  const dump = join(work, `${screen.name}.bin`);
  rmSync(profile, { recursive: true, force: true });
  rmSync(dump, { force: true });
  await promisify(execFile)(launcher, [
    '--allow-unsigned', '--draw-menus', card ? 'card' : 'processor', '--ui-size', `${width}x${height}`, '--theme', screen.theme,
    '--modules-dir', catalog.modules, '--entries-dir', catalog.entries, '--media-dir', join(work, 'no-media'),
    '--profile', profile, ...(screen.words ?? []), `--dump-${screen.dump}`, dump, '--ui-keys', screen.keys,
  ], {
    timeout: 60_000,
    maxBuffer: 1 << 26,
    // no window, no sound, and no controller that happens to be plugged in, whose keys the corners would show
    env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy', SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT: '0x0000/0x0000' },
  });
  const last = lastFrame(dump);
  rmSync(dump, { force: true });
  return last;
}

/**
 * How a picture differs from its reference: the pixels further than the slack, and a picture of where,
 * the reference dimmed with every such pixel in red.
 */
export function compare(now, kept, slack = LOOK_CHANNEL_SLACK) {
  if (now.width !== kept.width || now.height !== kept.height) return { same: false, different: -1, where: null };
  const where = new Uint8Array(now.rgba.length);
  let different = 0;
  for (let i = 0; i < now.rgba.length; i += 4) {
    const far = Math.max(Math.abs(now.rgba[i] - kept.rgba[i]), Math.abs(now.rgba[i + 1] - kept.rgba[i + 1]), Math.abs(now.rgba[i + 2] - kept.rgba[i + 2]));
    if (far > slack) {
      different++;
      where[i] = 255;
      where[i + 1] = 0;
      where[i + 2] = 0;
    } else {
      where[i] = 128 + (kept.rgba[i] >> 1);
      where[i + 1] = 128 + (kept.rgba[i + 1] >> 1);
      where[i + 2] = 128 + (kept.rgba[i + 2] >> 1);
    }
    where[i + 3] = 255;
  }
  return { same: different <= LOOK_PIXEL_SLACK, different, where };
}

/**
 * Draws every screen, with `card` as the graphics card's list, and holds it to its reference, or keeps it as the
 * reference with `write`.
 * @returns {Promise<{ name: string, same: boolean, why: string }[]>}
 */
export async function checkLook({ write = false, card = false, launcher = null, work = join(LOCAL, 'tmp', 'launcher-look') } = {}) {
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  const program = launcher ?? buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
  const catalog = madeUpCatalog(work);
  /** One screen, drawn and held to its picture. */
  const check = async screen => {
    const now = await drawScreen(program, catalog, screen, work, { card });
    const file = join(LOOK_DIR, `${screen.name}.png`);
    if (now.width !== LOOK_WIDTH || now.height !== LOOK_HEIGHT) {
      return { name: screen.name, same: false, why: `drawn at ${now.width} by ${now.height}, not ${LOOK_WIDTH} by ${LOOK_HEIGHT}` };
    }
    if (write) {
      mkdirSync(LOOK_DIR, { recursive: true });
      const kept = existsSync(file) ? readPng(readFileSync(file)) : null;
      if (kept && compare(now, kept).different === 0) {
        return { name: screen.name, same: true, why: 'unchanged' };
      }
      writeFileSync(file, png(now.width, now.height, now.rgba));
      return { name: screen.name, same: true, why: kept ? 'rewritten' : 'new' };
    }
    if (!existsSync(file)) {
      return { name: screen.name, same: false, why: 'has no reference picture: node launcher/look.mjs --write' };
    }
    const found = compare(now, readPng(readFileSync(file)), card ? CARD_CHANNEL_SLACK : LOOK_CHANNEL_SLACK);
    if (found.same) {
      return { name: screen.name, same: true, why: found.different ? `${found.different} pixels within the slack` : 'the same' };
    }
    writeFileSync(join(work, `${screen.name}.now.png`), png(now.width, now.height, now.rgba));
    if (found.where) writeFileSync(join(work, `${screen.name}.where.png`), png(now.width, now.height, found.where));
    return {
      name: screen.name,
      same: false,
      why: found.different < 0 ? 'its reference is another size' : `${found.different} pixels differ: see ${join(work, `${screen.name}.now.png`)} and ${screen.name}.where.png`,
    };
  };
  // a few at a time: each is a launcher of its own, and most of its time is its own start
  const results = [];
  let next = 0;
  await Promise.all(Array.from({ length: Math.max(1, Math.min(4, availableParallelism())) }, async () => {
    while (next < SCREENS.length) {
      const at = next++;
      results[at] = await check(SCREENS[at]);
    }
  }));
  return results;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const write = process.argv.includes('--write');
  const results = await checkLook({ write, card: !write && process.argv.includes('--card') });
  for (const result of results) console.log(`${result.same ? 'ok  ' : 'DIFF'} ${result.name}: ${result.why}`);
  const off = results.filter(result => !result.same);
  if (off.length) {
    console.log(`\n${off.length} of ${results.length} screens differ from their reference pictures. If the change to the look is meant, run node launcher/look.mjs --write and look at the pictures before committing them.`);
    process.exit(1);
  }
}

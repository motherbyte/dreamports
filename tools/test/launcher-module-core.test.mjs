// Core launcher module ABI, audio, copy verification, profile, SDL3 direct launch, save coalescing, and optional copy streaming tests.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import { gameFolderFor } from '../../launcher/build.mjs';
import { LAUNCHER_DIR, buildModule, gameModuleMeta, moduleMetaHeader, sdl3Flags } from '../lib/c.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { readAnyCopy } from '../lib/read-copy.mjs';
import { cdFrames, madeUpPs2Disc, madeUpSound, toRaw, writeChd, writeChdV4, writeCso } from './made-up-disc.mjs';
import { buildTestLoader, buildWasmBeside, ext, launcherIn, madeUpKit, runCompile } from './launcher-shared.mjs';

test('gameModuleMeta extracts required/optional copies and extras cleanly without forge lock-in', async () => {
  const meta = await gameModuleMeta(join(REPO, 'games', 'sonic-advance'));
  assert.equal(meta.gameId, 'sonic-advance');
  assert.equal(meta.title, 'Sonic Advance Dreamport');
  assert.equal(meta.consoleId, 'gba');
  assert.equal(meta.screenWidth, 240);
  assert.equal(meta.screenHeight, 160);
  assert.equal(meta.usesDisc, false);
  assert.equal(meta.copies[0].id, 'main');
  assert.equal(meta.copies[0].required, true);
  assert.equal(meta.copies[0].versions[0].sha1, 'd842afa7dd1e84de08addb94a51506f1bcafd551');
  assert.deepEqual(
    meta.copies.map(c => ({ id: c.id, required: c.required, extensions: c.extensions, maxBytes: c.maxBytes })),
    [
      { id: 'main', required: true, extensions: '.gba,.agb,.bin', maxBytes: 32 * 1024 * 1024 },
      { id: 'sonic-rush', required: false, extensions: '.nds,.srl', maxBytes: 512 * 1024 * 1024 },
      { id: 'sonic-advance-2', required: false, extensions: '.gba,.agb,.bin', maxBytes: 32 * 1024 * 1024 },
    ],
  );
  const boost = meta.extras.find(e => e.id === 'boost-mode');
  assert.equal(boost?.needsCopy, 'sonic-advance-2');
  const widescreen = meta.extras.find(e => e.id === 'widescreen');
  assert.equal(widescreen?.needsCopy, null);
  assert.equal(JSON.stringify(meta).includes('github.com'), false);
  assert.equal(gameFolderFor('sonic-advance'), join(REPO, 'games', 'sonic-advance', 'c'));
  assert.equal(gameFolderFor('no-such-game'), null);

  const header = moduleMetaHeader(meta);
  assert.ok(header.includes('#define DP_META_IS_GBA 1'));
  assert.ok(header.includes('#define DP_META_COPY_COUNT 3'));
  assert.ok(header.includes('#define DP_META_EXTRA_COUNT 5'));

  const cMeta = await gameModuleMeta(join(REPO, 'games', 'sonic-advance', 'c'));
  assert.equal(cMeta.copies[0].versions[0]?.sha1, 'd842afa7dd1e84de08addb94a51506f1bcafd551');
  const cRush = cMeta.copies.find(c => c.id === 'sonic-rush');
  assert.equal(cRush?.extensions, '.nds,.srl');
  assert.equal(cRush?.maxBytes, 512 * 1024 * 1024);
});

test('dp_loader_open enforces DP_MODULE_ABI_VERSION handshake and dp_loader_close cleans up', () => {
  const work = join(LOCAL, 'tmp', `launcher-abi-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const loader = buildTestLoader(work);
    const shared = process.platform === 'win32'
      ? ['-shared']
      : process.platform === 'darwin'
        ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden']
        : ['-shared', '-fPIC', '-fvisibility=hidden'];

    const cases = [
      {
        name: 'mismatch-v999',
        code: `#include "module.h"\nDP_MODULE_API int dp_module_describe(uint32_t host, uint32_t *mod, const dp_module_api **api) { if (mod) *mod = 999u; if (api) *api = NULL; (void)host; return 0; }\n`,
        expectText: 'version 2, module reported version 999',
      },
      {
        name: 'mismatch-v0',
        code: `#include "module.h"\nDP_MODULE_API int dp_module_describe(uint32_t host, uint32_t *mod, const dp_module_api **api) { if (mod) *mod = 0u; if (api) *api = NULL; (void)host; return 1; }\n`,
        expectText: 'version 2, module reported version 0',
      },
      {
        name: 'bad-table-size',
        code: `#include "module.h"\nstatic const dp_module_api bad = { .abi_version = DP_MODULE_ABI_VERSION, .struct_size = 4u };\nDP_MODULE_API int dp_module_describe(uint32_t host, uint32_t *mod, const dp_module_api **api) { if (mod) *mod = DP_MODULE_ABI_VERSION; if (api) *api = &bad; (void)host; return 1; }\n`,
        expectText: 'invalid API table',
      },
      {
        name: 'no-symbol',
        code: 'int unrelated_symbol(void) { return 42; }\n',
        expectText: 'dp_module_describe',
      },
    ];

    for (const c of cases) {
      const src = join(work, `${c.name}.c`), lib = join(work, `${c.name}${ext}`);
      writeFileSync(src, c.code);
      runCompile(['-std=c11', '-O2', '-Wall', '-Wextra', '-DDP_MODULE_BUILDING', '-I', LAUNCHER_DIR, ...shared, '-o', lib, src]);
      const run = spawnSync(loader, ['--allow-unsigned', '--refuse', lib], { encoding: 'utf8' });
      assert.equal(run.status, 0, `${c.name} stderr: ${run.stderr}`);
      assert.ok(run.stdout.includes('refused:'), `${c.name} stdout: ${run.stdout}`);
      assert.ok(run.stdout.includes(c.expectText), `${c.name} expected "${c.expectText}" in: ${run.stdout}`);
    }
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('dp_module_rumble is optional: a library exporting it gives its motors, and one without still opens with rumble_fn NULL', async () => {
  const work = join(LOCAL, 'tmp', `launcher-rumble-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const loader = buildTestLoader(work);
    const shared = process.platform === 'win32'
      ? ['-shared']
      : process.platform === 'darwin'
        ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden']
        : ['-shared', '-fPIC', '-fvisibility=hidden'];
    const source = withRumble => `
#include "module.h"
#include <stddef.h>
static const char *const BUTTONS[] = { "A" };
static const dp_module_info INFO = {
  "rumble-test", "Rumble Test", "made-up", "Made-up console", "direct",
  64, 48, 1, 60, 44100.0, 0, 0, BUTTONS, 1u, NULL, 0u, NULL, 0u, NULL, 0u
};
static uint32_t fb[64 * 48];
static const dp_module_info *m_info(void) { return &INFO; }
static int m_save_path(const char *p) { (void)p; return 1; }
static void m_save_notify(dp_save_notify_fn fn, void *u) { (void)fn; (void)u; }
static void m_unlock_notify(dp_unlock_notify_fn fn, void *u) { (void)fn; (void)u; }
static uint32_t m_zero(void) { return 0u; }
static void m_sp(const char *w) { (void)w; }
static int m_attach(const char *id, const char *p) { (void)id; (void)p; return 1; }
static int m_attached(const char *id) { (void)id; return 0; }
static int m_avail(const char *id) { (void)id; return 0; }
static int m_eset(const char *id, int on) { (void)id; (void)on; return 1; }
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
  m_info, m_save_path, m_save_notify, m_unlock_notify, m_zero, m_zero, m_sp, m_attach, m_attached,
  m_avail, m_avail, m_eset, m_srate, m_start, m_step, m_draw, m_sound, m_stop, m_err, m_clr, m_shut
};
DP_MODULE_API int dp_module_describe(uint32_t hv, uint32_t *mv, const dp_module_api **oa) {
  if (mv) *mv = DP_MODULE_ABI_VERSION;
  if (hv != DP_MODULE_ABI_VERSION) { if (oa) *oa = NULL; return 0; }
  if (oa) *oa = &API;
  return 1;
}
${withRumble ? `DP_MODULE_API int dp_module_rumble(uint8_t *small, uint8_t *large) {
  if (small) *small = 1u;
  if (large) *large = 200u;
  return 1;
}` : ''}
`;
    const build = (name, withRumble) => {
      const src = join(work, `${name}.c`), lib = join(work, `${name}${ext}`);
      writeFileSync(src, source(withRumble));
      runCompile(['-std=c11', '-O2', '-Wall', '-Wextra', '-DDP_MODULE_BUILDING', '-I', LAUNCHER_DIR, ...shared, '-o', lib, src]);
      return lib;
    };
    const withRumble = build('with-rumble', true);
    const withoutRumble = build('without-rumble', false);

    const got = spawnSync(loader, ['--allow-unsigned', '--rumble', withRumble], { encoding: 'utf8' });
    assert.equal(got.status, 0, got.stderr);
    assert.equal(got.stdout.trim(), 'rumble=1:1:200');

    const missing = spawnSync(loader, ['--allow-unsigned', '--rumble', withoutRumble], { encoding: 'utf8' });
    assert.equal(missing.status, 0, missing.stderr);
    assert.equal(missing.stdout.trim(), 'rumble=none');

    // the kit's module wrapper and host-launcher's export give the same values to a module built from its wasm
    const kit = madeUpKit();
    const gameSrc = join(work, 'rumble_game.c');
    writeFileSync(gameSrc, `
#include "console.h"
#include "page.h"
EXPORT("dp_rumble") uint32_t dp_rumble(void) { return 1u | (200u << 8); }
void game_start(void) {}
void game_step(uint32_t buttons) { (void)buttons; }
void game_draw(void) { kit_screen(SCREEN_W, SCREEN_H); }
void game_sound(float *left, float *right, int count) { (void)left; (void)right; (void)count; }
`);
    const meta = {
      gameId: 'rumble-test', title: 'Rumble Test', consoleId: 'made-up', consoleName: 'Made-up console',
      screenWidth: 64, screenHeight: 48, frameTicks: 1, frameClock: 50, soundRate: 44100,
      hasTouch: false, usesDisc: false, buttons: ['A', 'B', 'START', 'UP', 'DOWN', 'LEFT', 'RIGHT'],
      copies: [{ id: 'main', label: 'Main ROM', kind: 'cartridge', required: true, extensions: '.mu', maxBytes: 1024 * 1024, versions: [] }],
      extras: [], hasExtraSet: false,
    };
    const wasm = await buildWasmBeside([gameSrc, ...kit.sources], join(work, 'rumble.wasm'), { ...kit, folders: kit.folders });
    const moduleLib = join(work, `rumble-module${ext}`);
    await buildModule(kit.launcherHost.module, moduleLib, { folders: kit.folders, module: wasm, meta });
    const kitGot = spawnSync(loader, ['--allow-unsigned', '--rumble', moduleLib], { encoding: 'utf8' });
    assert.equal(kitGot.status, 0, kitGot.stderr);
    assert.equal(kitGot.stdout.trim(), 'rumble=1:1:200');
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('buildModule direct C shared library handles copy slots, optional-copy extras gating, frames, sound, and saves', async () => {
  const work = join(LOCAL, 'tmp', `launcher-direct-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const loader = buildTestLoader(work);
    const kit = madeUpKit();
    const gameSrc = join(work, 'synthetic.c');
    writeFileSync(gameSrc, `
#include "console.h"
#include <stdint.h>

static uint8_t *sav;
static int palette_on;
static int boost_on;
static uint32_t frame_no;

void dp_extra_set(uint32_t index, int32_t enabled) {
  if (index == 0) palette_on = enabled ? 1 : 0;
  if (index == 1) boost_on = enabled ? 1 : 0;
}

void game_start(void) {
  sav = kit_save(16);
  sav[0] = kit_copy_size > 0 ? kit_copy[0] : 0;
  sav[1] = (uint8_t)kit_start_number("mode", 7);
  sav[2] = (uint8_t)(palette_on | (boost_on << 1));
  kit_save_write();
  frame_no = 0;
}

void game_step(uint32_t buttons) {
  frame_no++;
  if (buttons & BUTTON_A) {
    sav[3] = (uint8_t)(frame_no & 0xFFu);
    kit_save_write();
  }
}

void game_draw(void) {
  uint32_t *px = kit_screen(SCREEN_W, SCREEN_H);
  uint32_t color = boost_on ? 0xFF00FF00u : palette_on ? 0xFFFF0000u : 0xFF0000FFu;
  for (int i = 0; i < SCREEN_W * SCREEN_H; i++) px[i] = color;
}

void game_sound(float *left, float *right, int count) {
  for (int i = 0; i < count; i++) {
    left[i] = boost_on ? 0.25f : 0.125f;
    right[i] = -left[i];
  }
}
`);
    const meta = {
      gameId: 'synthetic-test',
      title: 'Synthetic Launcher Test',
      consoleId: 'made-up',
      consoleName: 'Made-up console',
      screenWidth: 64,
      screenHeight: 48,
      frameTicks: 1,
      frameClock: 50,
      soundRate: 44100,
      hasTouch: false,
      usesDisc: false,
      buttons: ['A', 'B', 'START', 'UP', 'DOWN', 'LEFT', 'RIGHT'],
      copies: [
        { id: 'main', label: 'Main ROM', kind: 'cartridge', required: true, extensions: '.mu', maxBytes: 1024 * 1024, versions: [{ name: 'Synthetic', sha1: '0123456789abcdef0123456789abcdef01234567', title: 'SYNTH', code: 'SY', sizeBytes: 8 }] },
        { id: 'bonus', label: 'Bonus Expansion', kind: 'cartridge', required: false, extensions: '.mu', maxBytes: 1024 * 1024, versions: [] },
      ],
      extras: [
        { id: 'palette', name: 'Alt Palette', description: 'Needs no optional copy.', needsCopy: null, defaultOn: false },
        { id: 'boost', name: 'Boost Mode', description: 'Needs Bonus Expansion.', needsCopy: 'bonus', defaultOn: false },
      ],
      hasExtraSet: true,
    };

    const lib = join(work, `synthetic${ext}`);
    await buildModule([...kit.launcherHost.direct, gameSrc], lib, { folders: kit.folders, meta });

    const copyPath = join(work, 'main.mu');
    const bonusPath = join(work, 'bonus.mu');
    writeFileSync(copyPath, Buffer.from([0x5A, 0x01, 0x02, 0x03]));
    writeFileSync(bonusPath, Buffer.from([0x77, 0x88]));

    const inspect = spawnSync(loader, [
      '--allow-unsigned',
      '--inspect', lib,
      '--toggle', 'boost=1',
      '--toggle', 'palette=1',
      '--attach', `bonus=${bonusPath}`,
      '--toggle', 'boost=1',
    ], { encoding: 'utf8' });
    assert.equal(inspect.status, 0, inspect.stderr);
    const lines = inspect.stdout.trim().split(/\r?\n/);
    assert.ok(lines.includes('abi=2'));
    assert.ok(lines.includes('build_way=direct'));
    assert.ok(lines.includes('copy=main:1:0:1:0123456789abcdef0123456789abcdef01234567'));
    assert.ok(lines.includes('copy=bonus:0:0:0:'));
    assert.ok(lines.includes('extra=palette::0:1:0'));
    assert.ok(lines.includes('extra=boost:bonus:0:0:0'));
    assert.ok(lines.some(l => l.startsWith('toggle=boost:0:0:0:Optional copy required for extra')));
    assert.ok(lines.includes('toggle=palette:1:1:1:'));
    assert.ok(lines.includes('attach=bonus:1:1:'));
    assert.ok(lines.includes('toggle=boost:1:1:1:'));

    const buttonsPath = join(work, 'buttons.txt');
    const framesOut = join(work, 'frames.bin');
    const soundOut = join(work, 'sound.bin');
    const savePath = join(work, 'game.sav');
    writeFileSync(buttonsPath, '0\n1\n0\n');

    const run = spawnSync(loader, [
      '--allow-unsigned',
      '--run', lib, copyPath, buttonsPath, framesOut, 'mode=9', soundOut,
      '--save', savePath,
      '--optional', `bonus=${bonusPath}`,
      '--extra', 'palette=1',
      '--extra', 'boost=1',
    ], { encoding: 'utf8' });
    assert.equal(run.status, 0, run.stderr);
    assert.ok(run.stdout.includes('saves=2 failed=0'), run.stdout);

    const sav = readFileSync(savePath);
    assert.equal(sav.length, 16);
    assert.equal(sav[0], 0x5A);
    assert.equal(sav[1], 9);
    assert.equal(sav[2], 3);
    assert.equal(sav[3], 2);
    assert.equal(existsSync(`${savePath}.tmp`), false);

    const frames = readFileSync(framesOut);
    assert.equal(frames.length, 3 * (8 + 64 * 48 * 4));
    assert.equal(frames.readUInt32LE(0), 64);
    assert.equal(frames.readUInt32LE(4), 48);
    assert.equal(frames.readUInt32LE(8), 0xFF00FF00);

    const sound = readFileSync(soundOut);
    assert.ok(sound.length > 0);
    assert.equal(sound.readInt16LE(0), 128);
    assert.equal(sound.readInt16LE(2), -128);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('pull-based audio ring, dynamic rate resampler, and SPSC concurrency pass cleanly', () => {
  const work = join(LOCAL, 'tmp', `launcher-audio-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const out = join(work, process.platform === 'win32' ? 'test_audio.exe' : 'test_audio');
    const libs = process.platform === 'win32' ? ['-lm'] : ['-lm', '-pthread'];
    runCompile([
      '-std=c11', '-O2', '-ffp-contract=off', '-Wall', '-Wextra', '-Wno-unused-parameter',
      '-I', LAUNCHER_DIR,
      '-o', out,
      join(LAUNCHER_DIR, 'test_audio.c'),
      join(LAUNCHER_DIR, 'audio.c'),
      ...libs,
    ]);
    const res = spawnSync(out, [], { encoding: 'utf8' });
    assert.equal(res.status, 0, res.stderr || res.stdout);
    assert.ok(res.stdout.includes('audio tests passed'), res.stdout);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('copy verification, streaming SHA-1 across cartridges and discs, and store persistence match tools/rom.mjs', async () => {
  const work = join(LOCAL, 'tmp', `launcher-copies-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const bin = join(work, process.platform === 'win32' ? 'test_copies.exe' : 'test_copies');
    runCompile([
      '-std=c11', '-O2', '-ffp-contract=off', '-Wall', '-Wextra', '-Wno-unused-parameter',
      '-I', LAUNCHER_DIR,
      '-o', bin,
      join(LAUNCHER_DIR, 'test_copies.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'setup_ui.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      '-lm',
    ]);

    // a backslash in the folder's name, as every path on Windows has, so what breaks there breaks here
    const selfDir = join(work, process.platform === 'win32' ? 'self' : 'self\\tried');
    mkdirSync(selfDir, { recursive: true });
    const selfRes = spawnSync(bin, ['--self-test', selfDir], { encoding: 'utf8' });
    assert.equal(selfRes.status, 0, selfRes.stderr || selfRes.stdout);
    assert.ok(selfRes.stdout.includes('copies tests passed'), selfRes.stdout);

    const dvdIso = madeUpPs2Disc({ dvd: true, sectors: 40 });
    const isoPath = join(work, 'game.iso');
    writeFileSync(isoPath, dvdIso);

    const csoV1Path = join(work, 'game-v1.cso');
    const csoV2Path = join(work, 'game-v2.cso');
    const zsoPath = join(work, 'game.zso');
    writeFileSync(csoV1Path, writeCso(dvdIso, { format: 'cso', version: 1, blockSize: 2048, align: 0 }));
    writeFileSync(csoV2Path, writeCso(dvdIso, { format: 'cso', version: 2, blockSize: 2048, align: 1 }));
    writeFileSync(zsoPath, writeCso(dvdIso, { format: 'zso', blockSize: 2048, align: 0 }));

    const chdV4DvdPath = join(work, 'dvd-v4.chd');
    const chdV5DvdPath = join(work, 'dvd-v5.chd');
    writeFileSync(chdV4DvdPath, writeChdV4(dvdIso, { hunkBytes: 4096 }));
    writeFileSync(chdV5DvdPath, writeChd(dvdIso, { hunkBytes: 4096, unitBytes: 2048, codecs: ['zlib', 'lzma', 'huff', 'flac'] }));

    const ps1Iso = madeUpPs2Disc({ console: 'ps1', sectors: 32, code: 'SLUS_123.45' });
    const track1 = toRaw(ps1Iso, 2);
    const track2 = madeUpSound(6);
    const cuePath = join(work, 'ps1.cue');
    const tr1Path = join(work, 'ps1-track1.bin');
    const tr2Path = join(work, 'ps1-track2.bin');
    writeFileSync(tr1Path, track1);
    writeFileSync(tr2Path, track2);
    writeFileSync(
      cuePath,
      'FILE "ps1-track1.bin" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\nFILE "ps1-track2.bin" BINARY\r\n  TRACK 02 AUDIO\r\n    INDEX 01 00:00:00\r\n',
    );

    const { data: cdData, metadata: cdMeta } = cdFrames([
      { type: 'MODE2_RAW', sectors: track1 },
      { type: 'AUDIO', sectors: track2 },
    ]);
    const chdCdPath = join(work, 'ps1-cd.chd');
    writeFileSync(chdCdPath, writeChd(cdData, { metadata: cdMeta, codecs: ['cdlz', 'cdzl', 'cdfl'] }));

    for (const [label, p, consoleId] of [
      ['DVD ISO', isoPath, 'ps2'],
      ['CSO v1', csoV1Path, 'ps2'],
      ['CSO v2', csoV2Path, 'ps2'],
      ['ZSO', zsoPath, 'ps2'],
      ['CHD v4 DVD', chdV4DvdPath, 'ps2'],
      ['CHD v5 DVD (zlib/lzma/huff/flac)', chdV5DvdPath, 'ps2'],
      ['CUE + 2 BIN tracks', cuePath, 'ps1'],
      ['CHD v5 CD (cdlz/cdzl/cdfl)', chdCdPath, 'ps1'],
    ]) {
      const expected = await readAnyCopy(p, consoleId);
      assert.ok(expected && expected.sha1, `${label}: readAnyCopy failed`);
      const res = spawnSync(bin, ['--hash-disc', p], { encoding: 'utf8' });
      assert.equal(res.status, 0, `${label}: ${res.stderr}`);
      const [gotSha1, gotSize] = res.stdout.trim().split(/\s+/);
      assert.equal(gotSha1, expected.sha1, `${label} SHA-1 mismatch`);
      assert.equal(Number(gotSize), expected.size, `${label} size mismatch`);
    }
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('profile folder, 0700 dirs, atomic settings.tsv, legacy migration, and external save backup pass cleanly', () => {
  const work = join(LOCAL, 'tmp', `launcher-profile-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const out = join(work, process.platform === 'win32' ? 'test_profile.exe' : 'test_profile');
    runCompile([
      '-std=c11', '-O2', '-ffp-contract=off', '-Wall', '-Wextra', '-Wno-unused-parameter',
      '-I', LAUNCHER_DIR,
      '-o', out,
      join(LAUNCHER_DIR, 'test_profile.c'),
      join(LAUNCHER_DIR, 'profile.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      '-lm',
    ]);
    const selfDir = join(work, 'self');
    mkdirSync(selfDir, { recursive: true });
    const res = spawnSync(out, ['--self-test', selfDir], { encoding: 'utf8' });
    assert.equal(res.status, 0, res.stderr || res.stdout);
    assert.ok(res.stdout.includes('profile tests passed'), res.stdout);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('SDL3 launcher binary runs direct C shared library cleanly with dummy video and audio drivers', async t => {
  const sdl = sdl3Flags();
  if (!sdl) {
    t.skip('libsdl3-dev is not installed on this runner');
    return;
  }
  const work = join(LOCAL, 'tmp', `launcher-sdl3-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const launcher = launcherIn(work);

    const badSrc = join(work, 'bad-abi.c'), badLib = join(work, `bad-abi${ext}`);
    const shared = process.platform === 'win32'
      ? ['-shared']
      : process.platform === 'darwin'
        ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden']
        : ['-shared', '-fPIC', '-fvisibility=hidden'];
    writeFileSync(badSrc, '#include "module.h"\nDP_MODULE_API int dp_module_describe(uint32_t host, uint32_t *mod, const dp_module_api **api) { if (mod) *mod = 999u; if (api) *api = NULL; (void)host; return 0; }\n');
    runCompile(['-std=c11', '-O2', '-Wall', '-Wextra', '-DDP_MODULE_BUILDING', '-I', LAUNCHER_DIR, ...shared, '-o', badLib, badSrc]);
    const refused = spawnSync(launcher, [badLib, join(work, 'missing.mu'), '--headless', '--allow-unsigned'], {
      encoding: 'utf8',
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' },
    });
    assert.notEqual(refused.status, 0);
    assert.ok(refused.stderr.includes('version 2, module reported version 999'), refused.stderr);

    const kit = madeUpKit();
    const gameSrc = join(work, 'synthetic.c');
    writeFileSync(gameSrc, `
#include "console.h"
#include <stdint.h>

static uint8_t *sav;
static int palette_on;
static int boost_on;

void dp_extra_set(uint32_t index, int32_t enabled) {
  if (index == 0) palette_on = enabled ? 1 : 0;
  if (index == 1) boost_on = enabled ? 1 : 0;
}

void game_start(void) {
  sav = kit_save(16);
  sav[0] = kit_copy_size > 0 ? kit_copy[0] : 0;
  sav[1] = (uint8_t)kit_start_number("mode", 7);
  sav[2] = (uint8_t)(palette_on | (boost_on << 1));
  kit_save_write();
}

void game_step(uint32_t buttons) {
  if (buttons & BUTTON_A) {
    sav[3] = 0x42u;
    kit_save_write();
  }
}

void game_draw(void) {
  uint32_t *px = kit_screen(SCREEN_W, SCREEN_H);
  uint32_t color = boost_on ? 0xFF00FF00u : 0xFF0000FFu;
  for (int i = 0; i < SCREEN_W * SCREEN_H; i++) px[i] = color;
}

void game_sound(float *left, float *right, int count) {
  for (int i = 0; i < count; i++) {
    left[i] = boost_on ? 0.25f : 0.125f;
    right[i] = -left[i];
  }
}
`);
    const meta = {
      gameId: 'sdl3-synthetic',
      title: 'SDL3 Synthetic Test',
      consoleId: 'made-up',
      consoleName: 'Made-up console',
      screenWidth: 64,
      screenHeight: 48,
      frameTicks: 1,
      frameClock: 50,
      soundRate: 44100,
      hasTouch: false,
      usesDisc: false,
      buttons: ['A', 'B', 'START', 'UP', 'DOWN', 'LEFT', 'RIGHT'],
      copies: [
        { id: 'main', label: 'Main ROM', kind: 'cartridge', required: true, extensions: '.mu', maxBytes: 1024 * 1024, versions: [] },
        { id: 'bonus', label: 'Bonus', kind: 'cartridge', required: false, extensions: '.mu', maxBytes: 1024 * 1024, versions: [] },
      ],
      extras: [
        { id: 'palette', name: 'Palette', description: 'Palette.', needsCopy: null, defaultOn: false },
        { id: 'boost', name: 'Boost', description: 'Needs Bonus.', needsCopy: 'bonus', defaultOn: false },
      ],
      hasExtraSet: true,
    };

    const lib = join(work, `synthetic${ext}`);
    await buildModule([...kit.launcherHost.direct, gameSrc], lib, { folders: kit.folders, meta });

    const copyPath = join(work, 'main.mu');
    const bonusPath = join(work, 'bonus.mu');
    const buttonsPath = join(work, 'buttons.txt');
    const framesOut = join(work, 'frames.bin');
    const soundOut = join(work, 'sound.bin');
    const savePath = join(work, 'game.sav');
    writeFileSync(copyPath, Buffer.from([0x5A, 0x01, 0x02, 0x03]));
    writeFileSync(bonusPath, Buffer.from([0x77, 0x88]));
    writeFileSync(buttonsPath, '0\n1\n0\n');

    const run = spawnSync(launcher, [
      lib, copyPath,
      '--allow-unsigned',
      '--headless',
      '--integer-scale',
      '--volume', '0.5',
      '--frames', '3',
      '--start-point', 'mode=11',
      '--save', savePath,
      '--optional', `bonus=${bonusPath}`,
      '--extra', 'palette=1',
      '--extra', 'boost=1',
      '--buttons', buttonsPath,
      '--dump', framesOut,
      '--dump-sound', soundOut,
    ], {
      encoding: 'utf8',
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' },
    });
    assert.equal(run.status, 0, run.stderr);
    assert.ok(run.stdout.includes('frames=3 saves=2 failed=0'), run.stdout);

    const mutedRun = spawnSync(launcher, [
      lib, copyPath,
      '--allow-unsigned',
      '--headless',
      '--mute',
      '--frames', '2',
    ], {
      encoding: 'utf8',
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' },
    });
    assert.equal(mutedRun.status, 0, mutedRun.stderr);

    const badVol = spawnSync(launcher, [
      lib, copyPath,
      '--allow-unsigned',
      '--headless',
      '--volume', '3.0',
    ], {
      encoding: 'utf8',
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' },
    });
    assert.equal(badVol.status, 2);

    const sav = readFileSync(savePath);
    assert.equal(sav[0], 0x5A);
    assert.equal(sav[1], 11);
    assert.equal(sav[2], 3);
    assert.equal(sav[3], 0x42);
    assert.equal(existsSync(`${savePath}.tmp`), false);

    const frames = readFileSync(framesOut);
    assert.equal(frames.length, 3 * (8 + 64 * 48 * 4));
    assert.equal(frames.readUInt32LE(0), 64);
    assert.equal(frames.readUInt32LE(4), 48);
    assert.equal(frames.readUInt32LE(8), 0xFF00FF00);

    const sound = readFileSync(soundOut);
    assert.ok(sound.length > 0);
    assert.equal(sound.readInt16LE(0), 128);
    assert.equal(sound.readInt16LE(2), -128);

    // Remembered copies + missing optional copy reporting + zero-<copy> relaunch + setup screen
    const mainBytes = Buffer.from([0x5A, 0x01, 0x02, 0x03]);
    const mainSha1 = createHash('sha1').update(mainBytes).digest('hex');
    const bonusBytes = Buffer.from([0x77, 0x88]);
    const bonusSha1 = createHash('sha1').update(bonusBytes).digest('hex');
    const wrongPath = join(work, 'wrong.mu');
    writeFileSync(wrongPath, Buffer.from([0x00, 0x11, 0x22, 0x33]));

    const pinnedMeta = {
      ...meta,
      gameId: 'sdl3-pinned-test',
      copies: [
        { id: 'main', label: 'Main ROM', kind: 'cartridge', required: true, extensions: '.mu', maxBytes: 1024 * 1024, versions: [{ name: 'Main v1', sha1: mainSha1, title: 'MAIN', code: 'M1', sizeBytes: mainBytes.length }] },
        { id: 'bonus', label: 'Bonus ROM', kind: 'cartridge', required: false, extensions: '.mu', maxBytes: 1024 * 1024, versions: [{ name: 'Bonus v1', sha1: bonusSha1, title: 'BON', code: 'B1', sizeBytes: bonusBytes.length }] },
      ],
    };
    const pinnedLib = join(work, `pinned${ext}`);
    await buildModule([...kit.launcherHost.direct, gameSrc], pinnedLib, { folders: kit.folders, meta: pinnedMeta });

    const storePath = join(work, 'profile', 'copies.tsv');
    const envDummy = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };

    // Wrong SHA-1 file refused cleanly without forgetting
    const badHashRun = spawnSync(launcher, [
      pinnedLib, wrongPath, '--allow-unsigned', '--headless', '--copies-store', storePath, '--frames', '1',
    ], { encoding: 'utf8', env: envDummy });
    assert.notEqual(badHashRun.status, 0);
    assert.ok(badHashRun.stderr.includes('did not match'), badHashRun.stderr);

    // Missing optional copy reports disabled extra, while remembering main copy
    const onlyMainRun = spawnSync(launcher, [
      pinnedLib, copyPath, '--allow-unsigned', '--headless', '--copies-store', storePath, '--frames', '2',
      '--save', join(work, 'mem.sav'),
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(onlyMainRun.status, 0, onlyMainRun.stderr);
    assert.ok(onlyMainRun.stderr.includes('Extras off without optional copy: Boost'), onlyMainRun.stderr);

    // Enabling locked extra when optional copy is missing fails cleanly
    const lockedExtra = spawnSync(launcher, [
      pinnedLib, '--allow-unsigned', '--headless', '--copies-store', storePath, '--extra', 'boost=1', '--frames', '1',
    ], { encoding: 'utf8', env: envDummy });
    assert.notEqual(lockedExtra.status, 0);
    assert.ok(lockedExtra.stderr.includes('Boost'), lockedExtra.stderr);

    // Zero <copy> CLI args launches straight into gameplay from remembered store!
    const dumpRelaunch = join(work, 'relaunch.bin');
    const relaunchRun = spawnSync(launcher, [
      pinnedLib, '--allow-unsigned', '--headless', '--copies-store', storePath, '--frames', '2',
      '--save', join(work, 'mem.sav'), '--dump', dumpRelaunch,
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(relaunchRun.status, 0, relaunchRun.stderr);
    assert.ok(relaunchRun.stdout.includes('frames=2'), relaunchRun.stdout);
    assert.equal(readFileSync(dumpRelaunch).readUInt32LE(8), 0xFF0000FF);

    // Forget copies -> zero-<copy> headless run fails cleanly when required copy is gone
    const afterForget = spawnSync(launcher, [
      pinnedLib, '--allow-unsigned', '--headless', '--copies-store', storePath, '--forget-copies', '--frames', '1',
    ], { encoding: 'utf8', env: envDummy });
    assert.notEqual(afterForget.status, 0);

    // Headless copy setup screen: --drop (reversed order) auto-matches, renders 640x400 RGBA frames, and P plays into game
    const setupDump = join(work, 'setup-frames.bin');
    const gameAfterSetupDump = join(work, 'after-setup.bin');
    const setupRun = spawnSync(launcher, [
      pinnedLib, '--allow-unsigned', '--headless', '--setup', '--copies-store', storePath,
      '--drop', bonusPath, '--drop', copyPath,
      '--ui-keys', '.P',
      '--dump-setup', setupDump,
      '--save', join(work, 'setup.sav'),
      '--dump', gameAfterSetupDump,
      '--frames', '2',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(setupRun.status, 0, setupRun.stderr);
    assert.ok(setupRun.stdout.includes('frames=2'), setupRun.stdout);
    const setupRaw = readFileSync(setupDump);
    assert.equal(setupRaw.readUInt32LE(0), 640);
    assert.equal(setupRaw.readUInt32LE(4), 400);
    assert.ok(setupRaw.length >= 2 * (8 + 640 * 400 * 4));
    // Reversed auto-matched bonus unlocks Boost default/toggle if toggled; verify clean game launch!
    assert.equal(readFileSync(gameAfterSetupDump).readUInt32LE(0), 64);

    // Relaunch with zero <copy> CLI args right after setup remembered both copies + turn Boost ON cleanly!
    const dumpBoost = join(work, 'boost-relaunch.bin');
    const boostRelaunch = spawnSync(launcher, [
      pinnedLib, '--allow-unsigned', '--headless', '--copies-store', storePath, '--extra', 'boost=1',
      '--save', join(work, 'setup.sav'), '--dump', dumpBoost, '--frames', '2',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(boostRelaunch.status, 0, boostRelaunch.stderr);
    assert.equal(readFileSync(dumpBoost).readUInt32LE(8), 0xFF00FF00);

    // Unified profile folder (--profile + DREAMPORTS_PROFILE): 0700 perms, saves/<game_id>.sav without --save, settings.tsv + CLI overrides
    const profDir = join(work, 'player-profile');
    const profRun1 = spawnSync(launcher, [
      pinnedLib, copyPath, bonusPath, '--allow-unsigned', '--headless', '--profile', profDir,
      '--buttons', buttonsPath, '--frames', '3',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(profRun1.status, 0, profRun1.stderr);
    assert.ok(profRun1.stdout.includes('frames=3 saves=2 failed=0'), profRun1.stdout);
    if (process.platform !== 'win32') {
      assert.equal(statSync(profDir).mode & 0o777, 0o700);
      assert.equal(statSync(join(profDir, 'saves')).mode & 0o777, 0o700);
    }
    const profSave = join(profDir, 'saves', 'sdl3-pinned-test.sav');
    assert.equal(existsSync(profSave), true);
    assert.equal(existsSync(`${profSave}.bak`), false);
    assert.equal(readFileSync(profSave)[3], 0x42);
    assert.equal(existsSync(join(profDir, 'copies.tsv')), true);
    assert.equal(existsSync(join(profDir, 'settings.tsv')), true);

    // Enable Boost toggle inside headless setup UI -> persisted to settings.tsv -> relaunch via DREAMPORTS_PROFILE env with zero copy/--save args!
    const dumpProfEnv = join(work, 'prof-env.bin');
    const profSetupPersist = spawnSync(launcher, [
      pinnedLib, '--allow-unsigned', '--headless', '--setup', '--profile', profDir,
      '--ui-keys', 'UADP',
      '--frames', '2',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(profSetupPersist.status, 0, profSetupPersist.stderr);
    const settingsText = readFileSync(join(profDir, 'settings.tsv'), 'utf8');
    assert.ok(settingsText.includes('extra.sdl3-pinned-test.boost\t1'), settingsText);

    // Relaunch cleanly via DREAMPORTS_PROFILE env var with zero copy/--save/--extra flags -> Boost stays ON!
    const profEnvRun = spawnSync(launcher, [
      pinnedLib, '--allow-unsigned', '--headless', '--frames', '2', '--dump', dumpProfEnv,
    ], { encoding: 'utf8', env: { ...envDummy, DREAMPORTS_PROFILE: profDir } });
    assert.equal(profEnvRun.status, 0, profEnvRun.stderr);
    assert.equal(readFileSync(dumpProfEnv).readUInt32LE(8), 0xFF00FF00);

    // CLI override precedence: --extra boost=0 overrides saved boost=1 for this run without overwriting settings.tsv
    const dumpOverride = join(work, 'prof-override.bin');
    const overrideRun = spawnSync(launcher, [
      pinnedLib, '--allow-unsigned', '--headless', '--extra', 'boost=0', '--volume', '0.4', '--frames', '2', '--dump', dumpOverride,
    ], { encoding: 'utf8', env: { ...envDummy, DREAMPORTS_PROFILE: profDir } });
    assert.equal(overrideRun.status, 0, overrideRun.stderr);
    assert.equal(readFileSync(dumpOverride).readUInt32LE(8), 0xFF0000FF);
    assert.ok(readFileSync(join(profDir, 'settings.tsv'), 'utf8').includes('extra.sdl3-pinned-test.boost\t1'));
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('kit_host_frame coalesces repeated per-frame host_save_write calls into one atomic write per frame', async () => {
  if (!sdl3Flags()) return;
  const work = join(LOCAL, 'tmp', `launcher-save-coalesce-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const launcher = launcherIn(work);
    const kit = madeUpKit();
    const modSrc = join(work, 'coalesce.c');
    writeFileSync(modSrc, [
      '#include "console.h"',
      'static uint32_t g_frame;',
      'static uint8_t *g_save;',
      'void game_start(void) { g_frame = 0u; g_save = kit_save(64u); }',
      'void game_step(uint32_t buttons) {',
      '  (void)buttons;',
      '  g_frame++;',
      '  if (g_frame == 1u) {',
      '    for (int i = 0; i < 64; i++) {',
      '      g_save[i] = (uint8_t)(i + 10);',
      '      kit_save_write();',
      '    }',
      '    g_save[0] = 0xA5u;',
      '    kit_save_write();',
      '  }',
      '}',
      'void game_draw(void) {',
      '  uint32_t *px = kit_screen(SCREEN_W, SCREEN_H);',
      '  for (int p = 0; p < SCREEN_W * SCREEN_H; p++) px[p] = 0xFF112233u;',
      '}',
      'void game_sound(float *left, float *right, int count) {',
      '  for (int i = 0; i < count; i++) { left[i] = 0.0f; right[i] = 0.0f; }',
      '}',
    ].join('\n'));
    const meta = {
      gameId: 'coalesce-test',
      title: 'Save Coalesce Test',
      consoleId: 'made-up',
      consoleName: 'Made-up console',
      screenWidth: 64,
      screenHeight: 48,
      frameTicks: 1,
      frameClock: 50,
      soundRate: 44100,
      hasTouch: false,
      usesDisc: false,
      buttons: ['A', 'B', 'START', 'UP', 'DOWN', 'LEFT', 'RIGHT'],
      copies: [
        { id: 'main', label: 'Main ROM', kind: 'cartridge', required: true, extensions: '.mu', maxBytes: 1024 * 1024, versions: [] },
      ],
      extras: [],
      hasExtraSet: false,
    };
    const modOut = join(work, `coalesce${ext}`);
    await buildModule([...kit.launcherHost.direct, modSrc], modOut, { folders: kit.folders, meta });
    const copyPath = join(work, 'game.mu');
    const savPath = join(work, 'out.sav');
    writeFileSync(copyPath, Buffer.from([1, 2, 3, 4]));
    const res = spawnSync(launcher, [
      modOut, copyPath, '--allow-unsigned', '--headless', '--save', savPath, '--frames', '2',
    ], { encoding: 'utf8', env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' }, timeout: 15000 });
    assert.equal(res.status, 0, res.stderr);
    assert.ok(res.stdout.includes('saves=1 '), res.stdout);
    const saved = readFileSync(savPath);
    assert.equal(saved.length, 64);
    assert.equal(saved[0], 0xa5);
    assert.equal(saved[63], 73);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('optional copy streaming reads slot size and bounded slices in direct C and wasm2c modules', async () => {
  if (!sdl3Flags()) return;
  const work = join(LOCAL, 'tmp', `launcher-opt-stream-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const launcher = launcherIn(work);
    const kit = madeUpKit();
    const modSrc = join(work, 'optstream.c');
    writeFileSync(modSrc, [
      '#include "console.h"',
      'static uint8_t *g_save;',
      'void game_start(void) {',
      '  g_save = kit_save(16u);',
      '  uint32_t sz = kit_optional_size(1u);',
      '  g_save[0] = (uint8_t)(sz & 0xFFu);',
      '  g_save[1] = (uint8_t)((sz >> 8) & 0xFFu);',
      '  uint32_t got1 = kit_optional_read(1u, 5u, g_save + 4, 4u);',
      '  uint32_t got2 = kit_optional_read(1u, 14u, g_save + 8, 8u);',
      '  uint32_t got3 = kit_optional_read(2u, 0u, g_save + 15, 1u);',
      '  g_save[2] = (uint8_t)got1;',
      '  g_save[3] = (uint8_t)got2;',
      '  g_save[14] = (uint8_t)got3;',
      '  kit_save_write();',
      '}',
      'void game_step(uint32_t buttons) { (void)buttons; }',
      'void game_draw(void) { uint32_t *px = kit_screen(SCREEN_W, SCREEN_H); for (int p = 0; p < SCREEN_W * SCREEN_H; p++) px[p] = 0xFF000000u; }',
      'void game_sound(float *left, float *right, int count) { for (int i = 0; i < count; i++) { left[i] = 0.0f; right[i] = 0.0f; } }',
    ].join('\n'));
    const meta = {
      gameId: 'optstream-test',
      title: 'Optional Stream Test',
      consoleId: 'made-up',
      consoleName: 'Made-up console',
      screenWidth: 64,
      screenHeight: 48,
      frameTicks: 1,
      frameClock: 50,
      soundRate: 44100,
      hasTouch: false,
      usesDisc: false,
      buttons: ['A', 'B', 'START', 'UP', 'DOWN', 'LEFT', 'RIGHT'],
      copies: [
        { id: 'main', label: 'Main ROM', kind: 'cartridge', required: true, extensions: '.mu', maxBytes: 1024 * 1024, versions: [] },
        { id: 'bonus', label: 'Bonus ROM', kind: 'cartridge', required: false, extensions: '.bin', maxBytes: 1024 * 1024, versions: [] },
      ],
      extras: [
        { id: 'bonus-fx', name: 'Bonus FX', description: 'Reads optional copy.', needsCopy: 'bonus', defaultOn: false },
      ],
      hasExtraSet: false,
    };
    const copyPath = join(work, 'main.mu');
    const bonusPath = join(work, 'bonus.bin');
    writeFileSync(copyPath, Buffer.from([1, 2, 3, 4]));
    writeFileSync(bonusPath, Buffer.from('01234ABCD56789XYZ', 'ascii')); // 17 bytes

    const directOut = join(work, `opt-direct${ext}`);
    await buildModule([...kit.launcherHost.direct, modSrc], directOut, { folders: kit.folders, meta });
    const wasm = await buildWasmBeside([modSrc, ...kit.sources], join(work, 'opt.wasm'), { ...kit, folders: kit.folders });
    const wasmOut = join(work, `opt-wasm${ext}`);
    await buildModule(kit.launcherHost.module, wasmOut, { folders: kit.folders, module: wasm, meta });

    for (const [label, modPath] of [['direct', directOut], ['wasm2c', wasmOut]]) {
      const savPath = join(work, `${label}.sav`);
      const res = spawnSync(launcher, [
        modPath, copyPath, '--optional', `bonus=${bonusPath}`, '--allow-unsigned', '--headless', '--save', savPath, '--frames', '1',
      ], { encoding: 'utf8', env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' }, timeout: 15000 });
      assert.equal(res.status, 0, `${label}: ${res.stderr}`);
      const saved = readFileSync(savPath);
      assert.equal(saved[0] | (saved[1] << 8), 17, `${label}: size`);
      assert.equal(saved[2], 4, `${label}: got1`);
      assert.equal(saved[3], 3, `${label}: got2 (clamped at EOF)`);
      assert.equal(saved.subarray(4, 8).toString('ascii'), 'ABCD', `${label}: slice 1`);
      assert.equal(saved.subarray(8, 11).toString('ascii'), 'XYZ', `${label}: slice 2`);
      assert.equal(saved[14], 0, `${label}: unattached slot 2`);
    }
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

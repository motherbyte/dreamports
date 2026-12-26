// Tests of the launcher module ABI (launcher/module.h, launcher/loader.c), shared-library compilation (tools/lib/c.mjs),
// version handshake rejection, copy slots, toggleable extras with optional-copy dependencies, and atomic saves.
import assert from 'node:assert/strict';
import { createHash, randomBytes } from 'node:crypto';
import { spawn, spawnSync } from 'node:child_process';
import { chmodSync, copyFileSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { basename, dirname, join } from 'node:path';
import { DatabaseSync } from 'node:sqlite';
import { test } from 'node:test';
import { readReport, unpackSave } from '../../kit/gba/report.js';
import { LOOK_HEIGHT, LOOK_PIXEL_SLACK, LOOK_WIDTH, SCREENS, checkLook, compare } from '../../launcher/look.mjs';
import { gameFolderFor } from '../../launcher/build.mjs';
import { LAUNCHER_DIR, buildLauncher, buildModule, buildWasm, cKit, gameModuleMeta, launcherNetLibs, moduleMetaHeader, sdl3Flags, sharedLibExt } from '../lib/c.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { readAnyCopy } from '../lib/read-copy.mjs';
import { readRecording } from '../lib/recording.mjs';
import { recordingOf } from '../reports.mjs';
import { cdFrames, madeUpPs2Disc, madeUpSound, toRaw, writeChd, writeChdV4, writeCso } from './made-up-disc.mjs';

const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
const ext = sharedLibExt();

function runCompile(args) {
  const res = spawnSync(cc, args, { encoding: 'utf8', maxBuffer: 1 << 24 });
  assert.equal(res.status, 0, `${cc} failed:\n${res.stderr}`);
  assert.equal((res.stderr || '').trim(), '', `unexpected compiler warnings:\n${res.stderr}`);
}

/** A profile folder that is signed in to the server at `url`, with syncing on. */
function signedInProfile(dir, url) {
  mkdirSync(dir, { recursive: true });
  writeFileSync(join(dir, 'settings.tsv'), `dp-profile-v1\nsync_enabled\t1\nserver_url\t${url}\n`);
  writeFileSync(join(dir, 'auth.tsv'),
    `dp-auth-v1\nserver_url\t${url}\nplayer_name\ttester\ntoken\tdpa_MADE_UP_FOR_A_LOCAL_TEST_0000\n`, { mode: 0o600 });
  return dir;
}

/** Runs the launcher with no window, giving how long it took to say how the game went, if it did, and to end.
 *  `onOver` is called with its process as soon as it has said it. */
function runTimed(launcher, args, onOver = () => {}) {
  return new Promise(done => {
    const started = Date.now();
    let over = null, stdout = '', stderr = '';
    const child = spawn(launcher, ['--allow-unsigned', '--headless', ...args], {
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' }, stdio: ['ignore', 'pipe', 'pipe'],
    });
    child.stdout.on('data', chunk => {
      stdout += chunk;
      if (over !== null || !stdout.includes('unlocks=')) return;
      over = Date.now() - started;
      onOver(child);
    });
    child.stderr.on('data', chunk => { stderr += chunk; });
    child.on('close', (status, signal) => done({ over, ended: Date.now() - started, status, signal, stdout, stderr }));
  });
}

function buildTestLoader(dir) {
  const out = join(dir, process.platform === 'win32' ? 'test_loader.exe' : 'test_loader');
  const libs = process.platform === 'linux' ? ['-ldl'] : [];
  runCompile([
    '-std=c11', '-O2', '-Wall', '-Wextra', '-Wno-unused-parameter',
    '-I', LAUNCHER_DIR,
    '-o', out,
    join(LAUNCHER_DIR, 'test_loader.c'),
    join(LAUNCHER_DIR, 'loader.c'),
    join(LAUNCHER_DIR, 'verify.c'),
    join(LAUNCHER_DIR, 'ed25519.c'),
    ...libs,
  ]);
  return out;
}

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

test('buildModule direct C shared library handles copy slots, optional-copy extras gating, frames, sound, and saves', async () => {
  const work = join(LOCAL, 'tmp', `launcher-direct-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const loader = buildTestLoader(work);
    const kit = cKit('made-up');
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
    const exeName = process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher';
    const launcher = buildLauncher(join(work, exeName));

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

    const kit = cKit('made-up');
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

test('game catalog, entry.md frontmatter, C-only extras filtering, and multi-game headless session pass cleanly', async () => {
  if (!sdl3Flags()) return;
  const work = join(LOCAL, 'tmp', 'launcher-catalog-test');
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const modDir = join(work, 'modules');
    const entriesDir = join(work, 'entries');
    const profDir = join(work, 'profile');
    mkdirSync(modDir, { recursive: true });
    mkdirSync(join(entriesDir, 'cat-sonic'), { recursive: true });

    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    const testCatalog = join(work, process.platform === 'win32' ? 'test_catalog.exe' : 'test_catalog');
    const dlLibs = process.platform === 'linux' ? ['-ldl'] : [];
    const libs = [...dlLibs, '-lm', ...(process.platform === 'win32' ? ['-lbcrypt'] : [])];
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      '-I', LAUNCHER_DIR,
      '-o', testCatalog,
      join(LAUNCHER_DIR, 'test_catalog.c'),
      join(LAUNCHER_DIR, 'catalog.c'),
      join(LAUNCHER_DIR, 'catalog_ui.c'),
      join(LAUNCHER_DIR, 'video.c'),
      join(LAUNCHER_DIR, 'h264.c'),
      join(LAUNCHER_DIR, 'labels_bg.c'),
      join(LAUNCHER_DIR, 'label_scenes.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'loader.c'),
      join(LAUNCHER_DIR, 'verify.c'),
      join(LAUNCHER_DIR, 'ed25519.c'),
      join(LAUNCHER_DIR, 'profile.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'achievements.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      ...libs,
    ]);

    const mainA = Buffer.from([0x5A, 0x01, 0x02, 0x03]);
    const mainB = Buffer.from([0x6B, 0x10, 0x20, 0x30]);
    const shaA = createHash('sha1').update(mainA).digest('hex');
    const shaB = createHash('sha1').update(mainB).digest('hex');
    const copyAPath = join(work, 'sonic.mu');
    const copyBPath = join(work, 'alpha.mu');
    writeFileSync(copyAPath, mainA);
    writeFileSync(copyBPath, mainB);

    const srcA = join(work, 'cat_sonic.c');
    writeFileSync(srcA, `
      #include <stdint.h>
      #include "module.h"
      static const char *BTNS[] = { "A", "B" };
      static const dp_copy_version VER_MAIN[] = { { "v1", "${shaA}", "Zeta", "Z1", 4 } };
      static const dp_copy_version VER_BONUS[] = { { "b1", "0000000000000000000000000000000000000000", "Bonus", "B1", 2 } };
      static const dp_copy_slot COPIES[] = {
        { "main", "Zeta ROM", DP_COPY_CARTRIDGE, 1, ".mu", 1024, VER_MAIN, 1 },
        { "bonus", "Bonus ROM", DP_COPY_CARTRIDGE, 0, ".mu", 1024, VER_BONUS, 1 },
      };
      static const dp_extra_desc EXTRAS[] = {
        { "palette", "Alt Color", "", NULL, 0 },
        { "boost", "Boost Mode", "Needs Bonus ROM.", "bonus", 0 },
      };
      static const dp_module_info INFO = {
        "cat-sonic", "Fallback Sonic Title", "mu", "Made-Up", "direct",
        64, 48, 1, 60, 44100.0, 0, 0, BTNS, 2, COPIES, 2, EXTRAS, 2, NULL, 0
      };
      static uint32_t fb[64 * 48];
      static int extra_on[2];
      static int started;
      static char spath[512];
      static dp_save_notify_fn sfn;
      static void *sctx;
      static const dp_module_info *m_info(void) { return &INFO; }
      static int m_save_path(const char *p) { snprintf(spath, sizeof spath, "%s", p ? p : ""); return 1; }
      static void m_save_notify(dp_save_notify_fn fn, void *u) { sfn = fn; sctx = u; }
      static void m_unlock_notify(dp_unlock_notify_fn fn, void *u) { (void)fn; (void)u; }
      static uint32_t m_sw(void) { return 1u; }
      static uint32_t m_sf(void) { return 0u; }
      static void m_sp(const char *w) { (void)w; }
      static int m_attach(const char *id, const char *p) { (void)id; (void)p; return 1; }
      static int m_attached(const char *id) { return id && strcmp(id, "main") == 0; }
      static int m_eavail(const char *id) { return id && strcmp(id, "palette") == 0; }
      static int m_eget(const char *id) { return (id && strcmp(id, "palette") == 0) ? extra_on[0] : 0; }
      static int m_eset(const char *id, int on) { if (id && strcmp(id, "palette") == 0) extra_on[0] = on ? 1 : 0; return 1; }
      static void m_srate(int r, int raw) { (void)r; (void)raw; }
      static int m_start(void) {
        started = 1;
        if (spath[0]) {
          FILE *f = fopen(spath, "wb");
          if (f) { uint8_t b[4] = { 1, 2, 3, 4 }; fwrite(b, 1, 4, f); fclose(f); if (sfn) sfn(b, 4, sctx); }
        }
        return 1;
      }
      static int m_step(const dp_input *in) { (void)in; return started; }
      static int m_draw(dp_frame *out) {
        uint32_t col = extra_on[0] ? 0xFF00FF00u : 0xFF0000FFu;
        for (int i = 0; i < 64 * 48; i++) fb[i] = col;
        out->pixels = fb; out->width = 64; out->height = 48; out->stride_pixels = 64;
        return 1;
      }
      static int m_sound(float *l, float *r, int n) { for (int i = 0; i < n; i++) l[i] = r[i] = 0.0f; return 1; }
      static int m_stop(void) { return 0; }
      static const char *m_err(void) { return NULL; }
      static void m_clr(void) {}
      static void m_shut(void) { started = 0; }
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
    `);

    const srcB = join(work, 'cat_beta.c');
    writeFileSync(srcB, `
      #include <stdint.h>
      #include "module.h"
      static const char *BTNS[] = { "A" };
      static const dp_copy_version VER_MAIN[] = { { "v1", "${shaB}", "Alpha", "A1", 4 } };
      static const dp_copy_slot COPIES[] = {
        { "main", "Alpha ROM", DP_COPY_CARTRIDGE, 1, ".mu", 1024, VER_MAIN, 1 },
      };
      static const dp_module_info INFO = {
        "cat-beta", "Alpha Runner", "mu", "Made-Up", "direct",
        64, 48, 1, 60, 44100.0, 0, 0, BTNS, 1, COPIES, 1, NULL, 0, NULL, 0
      };
      static uint32_t fb[64 * 48];
      static char spath[512];
      static dp_save_notify_fn sfn;
      static void *sctx;
      static const dp_module_info *m_info(void) { return &INFO; }
      static int m_save_path(const char *p) { snprintf(spath, sizeof spath, "%s", p ? p : ""); return 1; }
      static void m_save_notify(dp_save_notify_fn fn, void *u) { sfn = fn; sctx = u; }
      static void m_unlock_notify(dp_unlock_notify_fn fn, void *u) { (void)fn; (void)u; }
      static uint32_t m_sw(void) { return 1u; }
      static uint32_t m_sf(void) { return 0u; }
      static void m_sp(const char *w) { (void)w; }
      static int m_attach(const char *id, const char *p) { (void)id; (void)p; return 1; }
      static int m_attached(const char *id) { return id && strcmp(id, "main") == 0; }
      static int m_eavail(const char *id) { (void)id; return 0; }
      static int m_eget(const char *id) { (void)id; return 0; }
      static int m_eset(const char *id, int on) { (void)id; (void)on; return 0; }
      static void m_srate(int r, int raw) { (void)r; (void)raw; }
      static int m_start(void) {
        if (spath[0]) {
          FILE *f = fopen(spath, "wb");
          if (f) { uint8_t b[4] = { 9, 8, 7, 6 }; fwrite(b, 1, 4, f); fclose(f); if (sfn) sfn(b, 4, sctx); }
        }
        return 1;
      }
      static int m_step(const dp_input *in) { (void)in; return 1; }
      static int m_draw(dp_frame *out) {
        for (int i = 0; i < 64 * 48; i++) fb[i] = 0xFFFF8800u;
        out->pixels = fb; out->width = 64; out->height = 48; out->stride_pixels = 64;
        return 1;
      }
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
    `);

    const srcBadAbi = join(work, 'bad_abi.c');
    writeFileSync(srcBadAbi, `
      #include <stddef.h>
      #include "module.h"
      DP_MODULE_API int dp_module_describe(uint32_t hv, uint32_t *mv, const dp_module_api **oa) {
        (void)hv;
        if (mv) *mv = 999u;
        if (oa) *oa = NULL;
        return 0;
      }
    `);

    const sharedFlags = process.platform === 'win32'
      ? ['-shared']
      : process.platform === 'darwin'
        ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden']
        : ['-shared', '-fPIC', '-fvisibility=hidden'];
    const modA = join(modDir, `cat_sonic${ext}`);
    const modB = join(modDir, `cat_beta${ext}`);
    const modBad = join(modDir, `broken_abi${ext}`);
    runCompile(['-std=c11', '-O2', ...sharedFlags, '-I', LAUNCHER_DIR, '-DDP_MODULE_BUILDING', '-include', 'stdio.h', '-include', 'string.h', srcA, '-o', modA]);
    runCompile(['-std=c11', '-O2', ...sharedFlags, '-I', LAUNCHER_DIR, '-DDP_MODULE_BUILDING', '-include', 'stdio.h', '-include', 'string.h', srcB, '-o', modB]);
    runCompile(['-std=c11', '-O2', ...sharedFlags, '-I', LAUNCHER_DIR, '-DDP_MODULE_BUILDING', srcBadAbi, '-o', modBad]);
    writeFileSync(join(modDir, `corrupt${ext}`), Buffer.from('not a valid shared library'));

    // entry.md with JS-only extra ("JS Magic") that MUST NOT appear in the launcher catalog!
    writeFileSync(join(entriesDir, 'cat-sonic', 'entry.md'), [
      '---',
      'title: Zeta Pinned Dreamport',
      'platform: Game Boy Advance',
      'year: 2001',
      'developer: Studio A',
      'summary: Enhanced port.',
      'needs: Zeta ROM',
      'ownCopy:',
      '  confirm: I own Zeta',
      'extras:',
      '  - name: Alt Color',
      '    text: Alt color enriched from entry.',
      '  - name: JS Magic',
      '    text: JavaScript-only feature that must stay hidden.',
      "glow: '#8fd1ff'",
      '---',
    ].join('\n'));

    // 1. Run standalone C catalog parser, scanning, JS-extra filtering, and UI tests
    const catUnit = spawnSync(testCatalog, ['--scan', modDir, entriesDir, profDir], { encoding: 'utf8' });
    assert.equal(catUnit.status, 0, catUnit.stderr);
    assert.ok(catUnit.stdout.includes('catalog tests passed'), catUnit.stdout);

    // A game's proof, read from its own folder with no site asked: the code map's three functions are 100, 300 and 600
    // bytes, the C version names the first two with a stop in the second, so 10% of its code is ported, and the main
    // version, in JavaScript, names all three and has played all of it. cat-sonic has only the C one, and a capture.
    const gamesDir = join(work, 'games');
    const proofOf = (game, files) => {
      for (const [file, value] of Object.entries(files)) {
        mkdirSync(dirname(join(gamesDir, game, file)), { recursive: true });
        writeFileSync(join(gamesDir, game, file), JSON.stringify(value, null, 1));
      }
    };
    const original = { console: 'gba', name: 'A made-up copy', sha1: '0'.repeat(40) };
    const codeMap = { original: original.sha1, from: 'made up', functions: [['08000000', 100], ['08000064/2E0000EA', 300], ['08000190', 600]] };
    const cPortMap = { original: original.sha1, functions: [['08000000', 'src/a.c:1'], ['08000064/2E0000EA', 'src/a.c:9']], stops: [['08000064/2E0000EA', 'src/a.c:12', 'half_done'], [null, 'src/b.c:3', '']] };
    proofOf('proof-game', {
      'proof/original.json': original,
      'proof/code-map.json': codeMap,
      'proof/port-map.json': { original: original.sha1, functions: codeMap.functions.map(([address]) => [address, 'src/a.js:1']) },
      'proof/progress.json': { original: original.sha1, percent: 100, played: { total: 10, played: 10, percent: 100 }, content: { total: 4, read: 4, percent: 100 }, recordings: {} },
      'c/proof/port-map.json': cPortMap,
    });
    proofOf('cat-sonic', { 'proof/original.json': original, 'proof/code-map.json': codeMap, 'c/proof/port-map.json': cPortMap });
    writeFileSync(join(gamesDir, 'cat-sonic', 'entry.md'), ['---', 'title: Zeta Pinned Dreamport', 'platform: Game Boy Advance', 'screen:', '  clip: /media/zeta', '---', ''].join('\n'));
    const proofUnit = spawnSync(testCatalog, ['--proof', modDir, gamesDir, join(work, 'profile-proof'), join(REPO, 'public', 'media')], { encoding: 'utf8' });
    assert.equal(proofUnit.status, 0, proofUnit.stderr);
    assert.ok(proofUnit.stdout.includes('catalog tests passed'), proofUnit.stdout);

    // Seed copies.tsv cleanly for both games using headless direct runs
    const envDummy = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };
    rmSync(profDir, { recursive: true, force: true });
    for (const [m, cp] of [[modA, copyAPath], [modB, copyBPath]]) {
      const seed = spawnSync(launcher, [m, cp, '--allow-unsigned', '--headless', '--profile', profDir, '--frames', '1'], { encoding: 'utf8', env: envDummy });
      assert.equal(seed.status, 0, seed.stderr);
    }
    rmSync(join(profDir, 'saves'), { recursive: true, force: true });

    // 2. Launch dreamports-launcher with NO <module.so> argument!
    // Sequence: S (open Copies on Alpha) -> B (back to Catalog) -> P (play Alpha 2f)
    //        -> D (select Zeta) -> A (its page) -> D (Play) -> D (extra 0) -> A (toggle palette ON)
    //        -> P (play Zeta 2f) -> B (back to Row) -> B (quit Catalog cleanly)
    const catDump = join(work, 'catalog.bin');
    const setupDump = join(work, 'cat-setup.bin');
    const gameDump = join(work, 'cat-games.bin');
    const e2e = spawnSync(launcher, [
      '--allow-unsigned',
      '--headless',
      '--modules-dir', modDir,
      '--entries-dir', entriesDir,
      '--profile', profDir,
      '--dump-catalog', catDump,
      '--dump-setup', setupDump,
      '--dump', gameDump,
      '--frames', '2',
      '--ui-keys', 'ASBPDADDAPBBB',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(e2e.status, 0, e2e.stderr);

    const catRaw = readFileSync(catDump);
    assert.equal(catRaw.readUInt32LE(0), 640);
    assert.equal(catRaw.readUInt32LE(4), 400);
    assert.ok(catRaw.length >= 4 * (8 + 640 * 400 * 4));

    const setupRaw = readFileSync(setupDump);
    assert.equal(setupRaw.readUInt32LE(0), 640);
    assert.equal(setupRaw.readUInt32LE(4), 400);

    const frameSize = 8 + 64 * 48 * 4;
    const gameRaw = readFileSync(gameDump);
    assert.equal(gameRaw.length, 4 * frameSize);
    assert.equal(gameRaw.readUInt32LE(8), 0xFFFF8800);
    assert.equal(gameRaw.readUInt32LE(2 * frameSize + 8), 0xFF00FF00);

    assert.equal(existsSync(join(profDir, 'saves', 'cat-beta.sav')), true);
    assert.equal(existsSync(join(profDir, 'saves', 'cat-sonic.sav')), true);
    assert.ok(readFileSync(join(profDir, 'settings.tsv'), 'utf8').includes('extra.cat-sonic.palette\t1'));

    // 3. Opening Copy Setup via Copies (S) with --no-remember and activating Play (P) launches immediately without redirecting back to catalog.
    const noRemProf = join(work, 'profile-norem');
    const noRemModDir = join(work, 'mods-norem');
    mkdirSync(noRemModDir, { recursive: true });
    copyFileSync(modA, join(noRemModDir, `alpha${ext}`));
    const noRemDump = join(work, 'norem-game.bin');
    const noRemRun = spawnSync(launcher, [
      '--allow-unsigned',
      '--headless',
      '--modules-dir', noRemModDir,
      '--entries-dir', entriesDir,
      '--profile', noRemProf,
      '--no-remember',
      '--drop', copyAPath,
      '--dump', noRemDump,
      '--frames', '2',
      '--ui-keys', 'ASPBB',
    ], { encoding: 'utf8', env: envDummy, timeout: 15000 });
    assert.equal(noRemRun.status, 0, noRemRun.stderr);
    assert.equal(readFileSync(noRemDump).length, 2 * frameSize);
    assert.equal(existsSync(join(noRemProf, 'copies.tsv')), false);

    // 4. Stopping with an in-game error returns cleanly to the catalog with a visible red error note instead of closing.
    const errProf = join(work, 'profile-err');
    const errModDir = join(work, 'mods-err');
    mkdirSync(errModDir, { recursive: true });
    const errSrc = join(work, 'err_stop.c');
    writeFileSync(errSrc, `
      #include <stdint.h>
      #include <string.h>
      #include "module.h"
      static const char *BTNS[] = { "A", "B", "START", "UP", "DOWN", "LEFT", "RIGHT" };
      static const dp_copy_version VER[] = { { "v1", "${shaA}", "ErrStop", "ES", 4 } };
      static const dp_copy_slot COPIES[] = { { "main", "Game", DP_COPY_CARTRIDGE, 1, ".mu", 1024, VER, 1 } };
      static const dp_module_info INFO = {
        "err-stop", "Error Stop Game", "made-up", "Made-up console", "direct",
        64, 48, 1, 50, 44100.0, 0, 0, BTNS, 7, COPIES, 1, NULL, 0, NULL, 0
      };
      static uint32_t fb[64 * 48];
      static int steps;
      static const char *err_msg;
      static const dp_module_info *m_info(void) { return &INFO; }
      static int m_save_path(const char *p) { (void)p; return 1; }
      static void m_save_notify(dp_save_notify_fn fn, void *u) { (void)fn; (void)u; }
      static void m_unlock_notify(dp_unlock_notify_fn fn, void *u) { (void)fn; (void)u; }
      static uint32_t m_sw(void) { return 0u; }
      static uint32_t m_sf(void) { return 0u; }
      static void m_sp(const char *w) { (void)w; }
      static int m_attach(const char *id, const char *p) { (void)id; (void)p; return 1; }
      static int m_attached(const char *id) { return id && strcmp(id, "main") == 0; }
      static int m_eavail(const char *id) { (void)id; return 0; }
      static int m_eget(const char *id) { (void)id; return 0; }
      static int m_eset(const char *id, int on) { (void)id; (void)on; return 0; }
      static void m_srate(int r, int raw) { (void)r; (void)raw; }
      static int m_start(void) { steps = 0; err_msg = NULL; return 1; }
      static int m_step(const dp_input *in) {
        (void)in;
        steps++;
        if (steps >= 2) { err_msg = "The game called CreatePauseMenu, which has no code in it yet"; return 0; }
        return 1;
      }
      static int m_draw(dp_frame *out) {
        for (int i = 0; i < 64 * 48; i++) fb[i] = 0xFF00FF00u;
        out->pixels = fb; out->width = 64; out->height = 48; out->stride_pixels = 64;
        return 1;
      }
      static int m_sound(float *l, float *r, int n) { for (int i = 0; i < n; i++) l[i] = r[i] = 0.0f; return 1; }
      static int m_stop(void) { return err_msg != NULL; }
      static const char *m_err(void) { return err_msg; }
      static void m_clr(void) { err_msg = NULL; }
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
    `);
    const modErr = join(errModDir, `err-stop${ext}`);
    runCompile(['-std=c11', '-O2', ...sharedFlags, '-I', LAUNCHER_DIR, '-DDP_MODULE_BUILDING', '-include', 'string.h', errSrc, '-o', modErr]);

    // Direct CLI run still fails non-zero and prints the error.
    const directErrRun = spawnSync(launcher, [modErr, copyAPath, '--allow-unsigned', '--headless', '--profile', errProf, '--frames', '10'], { encoding: 'utf8', env: envDummy });
    assert.notEqual(directErrRun.status, 0);
    assert.ok(directErrRun.stderr.includes('The game called CreatePauseMenu, which has no code in it yet'), directErrRun.stderr);

    // Catalog run returns cleanly to inspect screen, shows error note, and keeps running until user backs out (BBB).
    const errCatDump = join(work, 'cat-err.bin');
    const errGameDump = join(work, 'err-game.bin');
    const errCatRun = spawnSync(launcher, [
      '--allow-unsigned',
      '--headless',
      '--modules-dir', errModDir,
      '--profile', errProf,
      '--dump-catalog', errCatDump,
      '--dump', errGameDump,
      '--ui-keys', 'AADA.BBB',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(errCatRun.status, 0, errCatRun.stderr);
    assert.ok(errCatRun.stderr.includes('The game called CreatePauseMenu, which has no code in it yet'), errCatRun.stderr);
    assert.equal(readFileSync(errGameDump).length, 1 * frameSize);

    const errCatRaw = readFileSync(errCatDump);
    const uiFrameBytes = 8 + 640 * 400 * 4;
    assert.ok(errCatRaw.length >= 8 * uiFrameBytes);
    const beforeErrFrame = errCatRaw.subarray(3 * uiFrameBytes + 8, 4 * uiFrameBytes);
    const afterErrFrame = errCatRaw.subarray(4 * uiFrameBytes + 8, 5 * uiFrameBytes);
    assert.equal(Buffer.compare(beforeErrFrame, afterErrFrame) !== 0, true, 'catalog inspect frame updates to render error note');

    // Desktop 1280x760 inspect page also returns cleanly from error and renders wrapped error note under Play.
    const wideCatDump = join(work, 'cat-err-wide.bin');
    const wideRun = spawnSync(launcher, [
      '--allow-unsigned',
      '--headless',
      '--ui-size', '1280x760',
      '--modules-dir', errModDir,
      '--profile', errProf,
      '--dump-catalog', wideCatDump,
      '--ui-keys', 'AADA.BBB',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(wideRun.status, 0, wideRun.stderr);
    const wideRaw = readFileSync(wideCatDump);
    const wideFrameBytes = 8 + 1280 * 760 * 4;
    assert.ok(wideRaw.length >= 8 * wideFrameBytes);
    const beforeWide = wideRaw.subarray(3 * wideFrameBytes + 8, 4 * wideFrameBytes);
    const afterWide = wideRaw.subarray(4 * wideFrameBytes + 8, 5 * wideFrameBytes);
    assert.equal(Buffer.compare(beforeWide, afterWide) !== 0, true, 'desktop 1280x760 inspect frame updates to render error note');
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('remappable keyboard and controller bindings persist in profile and drive in-game dp_input.buttons cleanly', async () => {
  if (!sdl3Flags()) return;
  const work = join(LOCAL, 'tmp', 'launcher-controls-test');
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const modDir = join(work, 'modules');
    const profDir = join(work, 'profile');
    mkdirSync(modDir, { recursive: true });

    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    const testControls = join(work, process.platform === 'win32' ? 'test_controls.exe' : 'test_controls');
    const libs = process.platform === 'win32' ? ['-lbcrypt'] : [];
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      '-I', LAUNCHER_DIR,
      '-o', testControls,
      join(LAUNCHER_DIR, 'test_controls.c'),
      join(LAUNCHER_DIR, 'controls.c'),
      join(LAUNCHER_DIR, 'controls_ui.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'profile.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'achievements.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      '-lm',
      ...libs,
    ]);

    const unitRes = spawnSync(testControls, ['--self-test', join(work, 'unit')], { encoding: 'utf8' });
    assert.equal(unitRes.status, 0, unitRes.stderr);
    assert.ok(unitRes.stdout.includes('controls tests passed'), unitRes.stdout);

    // Build a made-up GBA-console game module whose pixel reflects dp_input.buttons bit 0 (A)
    const romBytes = Buffer.from([0x7A, 0x11, 0x22, 0x33]);
    const romSha = createHash('sha1').update(romBytes).digest('hex');
    const romPath = join(work, 'ctrl.gba');
    writeFileSync(romPath, romBytes);

    const src = join(work, 'ctrl_game.c');
    writeFileSync(src, `
      #include <stdint.h>
      #include "module.h"
      static const char *BTNS[] = { "A", "B", "L", "R", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT" };
      static const dp_copy_version VER_MAIN[] = { { "v1", "${romSha}", "CtrlGame", "CG", 4 } };
      static const dp_copy_slot COPIES[] = {
        { "main", "Ctrl ROM", DP_COPY_CARTRIDGE, 1, ".gba", 1024, VER_MAIN, 1 },
      };
      static const dp_module_info INFO = {
        "ctrl-gba", "Control Test Game", "gba", "Game Boy Advance", "direct",
        64, 48, 1, 60, 44100.0, 0, 0, BTNS, 10, COPIES, 1, NULL, 0, NULL, 0
      };
      static uint32_t fb[64 * 48];
      static uint32_t held_btns;
      static const dp_module_info *m_info(void) { return &INFO; }
      static int m_save_path(const char *p) { (void)p; return 1; }
      static void m_save_notify(dp_save_notify_fn fn, void *u) { (void)fn; (void)u; }
      static void m_unlock_notify(dp_unlock_notify_fn fn, void *u) { (void)fn; (void)u; }
      static uint32_t m_sw(void) { return 0u; }
      static uint32_t m_sf(void) { return 0u; }
      static void m_sp(const char *w) { (void)w; }
      static int m_attach(const char *id, const char *p) { (void)id; (void)p; return 1; }
      static int m_attached(const char *id) { return id && strcmp(id, "main") == 0; }
      static int m_eavail(const char *id) { (void)id; return 0; }
      static int m_eget(const char *id) { (void)id; return 0; }
      static int m_eset(const char *id, int on) { (void)id; (void)on; return 0; }
      static void m_srate(int r, int raw) { (void)r; (void)raw; }
      static int m_start(void) { held_btns = 0u; return 1; }
      static int m_step(const dp_input *in) { held_btns = in ? in->buttons : 0u; return 1; }
      static int m_draw(dp_frame *out) {
        uint32_t col = (held_btns & 1u) ? 0xFF00FF00u : 0xFF0000FFu;
        for (int i = 0; i < 64 * 48; i++) fb[i] = col;
        fb[1] = 0xFF000000u | (held_btns & 0x00FFFFFFu);
        out->pixels = fb; out->width = 64; out->height = 48; out->stride_pixels = 64;
        return 1;
      }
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
    `);
    const sharedFlags = process.platform === 'win32'
      ? ['-shared']
      : process.platform === 'darwin'
        ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden']
        : ['-shared', '-fPIC', '-fvisibility=hidden'];
    const modPath = join(modDir, `ctrl_gba${ext}`);
    runCompile(['-std=c11', '-O2', ...sharedFlags, '-I', LAUNCHER_DIR, '-DDP_MODULE_BUILDING', '-include', 'string.h', src, '-o', modPath]);

    const envDummy = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };

    // 1. Seed remembered copy into profDir
    const seed = spawnSync(launcher, [modPath, romPath, '--allow-unsigned', '--headless', '--profile', profDir, '--frames', '1'], { encoding: 'utf8', env: envDummy });
    assert.equal(seed.status, 0, seed.stderr);

    // 2. Open Controls screen via Game Catalog's [Controls] button, rebind A -> key K & pad Y, return cleanly!
    // Catalog: A (Inspect 0:Play) -> R (1:Copies/ROMs) -> R (2:Controls) -> A (open Controls screen)
    // Controls: A (listen key A) -> [capture key:K] -> R (Controller col) -> A (listen pad A) -> [capture pad:Y] -> B (back to Catalog)
    // Catalog: B (back to Row) -> B (quit Catalog)
    const ctrlDump = join(work, 'controls.bin');
    const rebindRun = spawnSync(launcher, [
      '--allow-unsigned',
      '--headless',
      '--modules-dir', modDir,
      '--profile', profDir,
      '--dump-controls', ctrlDump,
      '--ui-keys', 'AARRAARABBBB',
      '--capture-keys', 'key:K,pad:Y',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rebindRun.status, 0, rebindRun.stderr);

    const ctrlRaw = readFileSync(ctrlDump);
    assert.equal(ctrlRaw.readUInt32LE(0), 640);
    assert.equal(ctrlRaw.readUInt32LE(4), 400);

    const tsv = readFileSync(join(profDir, 'controls.tsv'), 'utf8');
    assert.ok(tsv.includes('gba\tA\tkey\tK'), tsv);
    assert.ok(tsv.includes('gba\tA\tpad\tY'), tsv);

    // 3. Relaunch in a fresh process: remapped K activates bit 0 (0xFF00FF00), old default Z does NOT (0xFF0000FF), remapped pad Y activates bit 0 (0xFF00FF00)!
    const dumpK = join(work, 'hold-k.bin');
    const runK = spawnSync(launcher, [modPath, '--allow-unsigned', '--headless', '--profile', profDir, '--hold-key', 'K', '--frames', '2', '--dump', dumpK], { encoding: 'utf8', env: envDummy });
    assert.equal(runK.status, 0, runK.stderr);
    assert.equal(readFileSync(dumpK).readUInt32LE(8), 0xFF00FF00);

    const dumpZ = join(work, 'hold-z.bin');
    const runZ = spawnSync(launcher, [modPath, '--allow-unsigned', '--headless', '--profile', profDir, '--hold-key', 'Z', '--frames', '2', '--dump', dumpZ], { encoding: 'utf8', env: envDummy });
    assert.equal(runZ.status, 0, runZ.stderr);
    assert.equal(readFileSync(dumpZ).readUInt32LE(8), 0xFF0000FF);

    const dumpY = join(work, 'hold-y.bin');
    const runY = spawnSync(launcher, [modPath, '--allow-unsigned', '--headless', '--profile', profDir, '--hold-pad', 'Y', '--frames', '2', '--dump', dumpY], { encoding: 'utf8', env: envDummy });
    assert.equal(runY.status, 0, runY.stderr);
    assert.equal(readFileSync(dumpY).readUInt32LE(8), 0xFF00FF00);

    // 4. Default GBA bindings map all 10 Xbox controller and keyboard inputs to hardware KEYINPUT bits (not BTNS_GBA index)
    const defaultProf = join(work, 'default-profile');
    const seedDefault = spawnSync(launcher, [modPath, romPath, '--allow-unsigned', '--headless', '--profile', defaultProf, '--frames', '1'], { encoding: 'utf8', env: envDummy });
    assert.equal(seedDefault.status, 0, seedDefault.stderr);

    const gbaPadExpect = [
      ['A', 0x001],
      ['B', 0x002],
      ['BACK', 0x004],
      ['START', 0x008],
      ['DPAD_RIGHT', 0x010],
      ['DPAD_LEFT', 0x020],
      ['DPAD_UP', 0x040],
      ['DPAD_DOWN', 0x080],
      ['RB', 0x100],
      ['LB', 0x200],
    ];
    for (const [padBtn, expectedMask] of gbaPadExpect) {
      const dumpPad = join(work, `hold-pad-${padBtn}.bin`);
      const res = spawnSync(launcher, [modPath, '--allow-unsigned', '--headless', '--profile', defaultProf, '--hold-pad', padBtn, '--frames', '2', '--dump', dumpPad], { encoding: 'utf8', env: envDummy });
      assert.equal(res.status, 0, res.stderr);
      const gotMask = readFileSync(dumpPad).readUInt32LE(12) & 0x00FFFFFF;
      assert.equal(gotMask, expectedMask, `GBA pad ${padBtn} expected 0x${expectedMask.toString(16)}, got 0x${gotMask.toString(16)}`);
    }

    const gbaKeyExpect = [
      ['RIGHT', 0x010],
      ['ENTER', 0x008],
    ];
    for (const [keyCode, expectedMask] of gbaKeyExpect) {
      const dumpKey = join(work, `hold-key-${keyCode}.bin`);
      const res = spawnSync(launcher, [modPath, '--allow-unsigned', '--headless', '--profile', defaultProf, '--hold-key', keyCode, '--frames', '2', '--dump', dumpKey], { encoding: 'utf8', env: envDummy });
      assert.equal(res.status, 0, res.stderr);
      const gotMask = readFileSync(dumpKey).readUInt32LE(12) & 0x00FFFFFF;
      assert.equal(gotMask, expectedMask, `GBA key ${keyCode} expected 0x${expectedMask.toString(16)}, got 0x${gotMask.toString(16)}`);
    }
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('light and dark theme resolves system preference, updates UI screens, persists in profile, and leaves game pixels untouched', async () => {
  const work = join(LOCAL, 'tmp', 'launcher-theme-test');
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const testTheme = join(work, process.platform === 'win32' ? 'test_theme.exe' : 'test_theme');
    const dlLibs = process.platform === 'linux' ? ['-ldl'] : [];
    const libs = [...dlLibs, '-lm', ...(process.platform === 'win32' ? ['-lbcrypt'] : [])];
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      '-I', LAUNCHER_DIR,
      '-o', testTheme,
      join(LAUNCHER_DIR, 'test_theme.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      join(LAUNCHER_DIR, 'catalog.c'),
      join(LAUNCHER_DIR, 'catalog_ui.c'),
      join(LAUNCHER_DIR, 'video.c'),
      join(LAUNCHER_DIR, 'h264.c'),
      join(LAUNCHER_DIR, 'labels_bg.c'),
      join(LAUNCHER_DIR, 'label_scenes.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'setup_ui.c'),
      join(LAUNCHER_DIR, 'controls.c'),
      join(LAUNCHER_DIR, 'controls_ui.c'),
      join(LAUNCHER_DIR, 'loader.c'),
      join(LAUNCHER_DIR, 'verify.c'),
      join(LAUNCHER_DIR, 'ed25519.c'),
      join(LAUNCHER_DIR, 'profile.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'achievements.c'),
      ...libs,
    ]);

    const unitRes = spawnSync(testTheme, [], { encoding: 'utf8' });
    assert.equal(unitRes.status, 0, unitRes.stderr);
    assert.ok(unitRes.stdout.includes('theme tests passed'), unitRes.stdout);

    if (!sdl3Flags()) return;

    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    const modDir = join(work, 'modules');
    const profDir = join(work, 'profile');
    mkdirSync(modDir, { recursive: true });

    const romBytes = Buffer.from([0x7A, 0x11, 0x22, 0x33]);
    const romSha = createHash('sha1').update(romBytes).digest('hex');
    const romPath = join(work, 'theme.gba');
    writeFileSync(romPath, romBytes);

    const src = join(work, 'theme_game.c');
    writeFileSync(src, `
      #include <stdint.h>
      #include "module.h"
      static const char *BTNS[] = { "A", "B" };
      static const dp_copy_version VER_MAIN[] = { { "v1", "${romSha}", "ThemeGame", "TG", 4 } };
      static const dp_copy_slot COPIES[] = {
        { "main", "Theme ROM", DP_COPY_CARTRIDGE, 1, ".gba", 1024, VER_MAIN, 1 },
      };
      static const dp_module_info INFO = {
        "theme-gba", "Theme Test Game", "gba", "Game Boy Advance", "direct",
        64, 48, 1, 60, 44100.0, 0, 0, BTNS, 2, COPIES, 1, NULL, 0, NULL, 0
      };
      static uint32_t fb[64 * 48];
      static const dp_module_info *m_info(void) { return &INFO; }
      static int m_save_path(const char *p) { (void)p; return 1; }
      static void m_save_notify(dp_save_notify_fn fn, void *u) { (void)fn; (void)u; }
      static void m_unlock_notify(dp_unlock_notify_fn fn, void *u) { (void)fn; (void)u; }
      static uint32_t m_sw(void) { return 0u; }
      static uint32_t m_sf(void) { return 0u; }
      static void m_sp(const char *w) { (void)w; }
      static int m_attach(const char *id, const char *p) { (void)id; (void)p; return 1; }
      static int m_attached(const char *id) { return id && strcmp(id, "main") == 0; }
      static int m_eavail(const char *id) { (void)id; return 0; }
      static int m_eget(const char *id) { (void)id; return 0; }
      static int m_eset(const char *id, int on) { (void)id; (void)on; return 0; }
      static void m_srate(int r, int raw) { (void)r; (void)raw; }
      static int m_start(void) { return 1; }
      static int m_step(const dp_input *in) { (void)in; return 1; }
      static int m_draw(dp_frame *out) {
        for (int i = 0; i < 64 * 48; i++) fb[i] = 0xFF123456u;
        out->pixels = fb; out->width = 64; out->height = 48; out->stride_pixels = 64;
        return 1;
      }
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
    `);
    const sharedFlags = process.platform === 'win32'
      ? ['-shared']
      : process.platform === 'darwin'
        ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden']
        : ['-shared', '-fPIC', '-fvisibility=hidden'];
    const modPath = join(modDir, `theme_gba${ext}`);
    runCompile(['-std=c11', '-O2', ...sharedFlags, '-I', LAUNCHER_DIR, '-DDP_MODULE_BUILDING', '-include', 'string.h', src, '-o', modPath]);

    const envDummy = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };
    const PAGE_LIGHT = 0xFFFFFFFF; // #ffffff
    const PAGE_DARK = 0xFF240A05;  // #050a24
    const isLightCatalogPx = px => (px & 0xFF) >= 220 && ((px >> 8) & 0xFF) >= 235 && ((px >> 16) & 0xFF) === 255;
    const isDarkCatalogPx = px => (px & 0xFF) < 35 && ((px >> 8) & 0xFF) < 65 && ((px >> 16) & 0xFF) < 140;

    // 1. Default System follows OS light vs dark cleanly
    const dumpSysLight = join(work, 'sys-light.bin');
    const rSysL = spawnSync(launcher, [
      '--allow-unsigned', '--headless', '--modules-dir', modDir, '--profile', profDir,
      '--system-theme', 'light', '--dump-catalog', dumpSysLight, '--ui-keys', 'B',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rSysL.status, 0, rSysL.stderr);
    assert.ok(isLightCatalogPx(readFileSync(dumpSysLight).readUInt32LE(8)));

    const dumpSysDark = join(work, 'sys-dark.bin');
    const rSysD = spawnSync(launcher, [
      '--allow-unsigned', '--headless', '--modules-dir', modDir, '--profile', profDir,
      '--system-theme', 'dark', '--dump-catalog', dumpSysDark, '--ui-keys', 'B',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rSysD.status, 0, rSysD.stderr);
    const sysDarkBuf = readFileSync(dumpSysDark);
    assert.ok(isDarkCatalogPx(sysDarkBuf.readUInt32LE(8)));
    assert.equal(sysDarkBuf.readUInt32LE(8 + (399 * 640) * 4), PAGE_DARK);

    // 2. Toggle theme in Catalog via 'M' (System -> Light -> Dark -> persists theme=dark in settings.tsv!)
    const dumpCycle = join(work, 'cycle.bin');
    const rCycle = spawnSync(launcher, [
      '--allow-unsigned', '--headless', '--modules-dir', modDir, '--profile', profDir,
      '--system-theme', 'light', '--dump-catalog', dumpCycle, '--ui-keys', 'MMB',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rCycle.status, 0, rCycle.stderr);
    const frameSize = 8 + 640 * 400 * 4;
    const cycleBuf = readFileSync(dumpCycle);
    assert.ok(isLightCatalogPx(cycleBuf.readUInt32LE(8)));
    assert.ok(isDarkCatalogPx(cycleBuf.readUInt32LE(frameSize + 8)));
    const settingsTsv = readFileSync(join(profDir, 'settings.tsv'), 'utf8');
    assert.ok(settingsTsv.includes('theme\tdark'), settingsTsv);

    // 3. Relaunch with --system-theme light: saved 'dark' choice stays Dark
    const dumpSavedDark = join(work, 'saved-dark.bin');
    const rSaved = spawnSync(launcher, [
      '--allow-unsigned', '--headless', '--modules-dir', modDir, '--profile', profDir,
      '--system-theme', 'light', '--dump-catalog', dumpSavedDark, '--ui-keys', 'B',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rSaved.status, 0, rSaved.stderr);
    assert.ok(isDarkCatalogPx(readFileSync(dumpSavedDark).readUInt32LE(8)));

    // 4. --theme light CLI override renders Light without overwriting saved theme\tdark
    const dumpCliLight = join(work, 'cli-light.bin');
    const rCliL = spawnSync(launcher, [
      '--allow-unsigned', '--headless', '--modules-dir', modDir, '--profile', profDir,
      '--theme', 'light', '--dump-catalog', dumpCliLight, '--ui-keys', 'B',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rCliL.status, 0, rCliL.stderr);
    assert.ok(isLightCatalogPx(readFileSync(dumpCliLight).readUInt32LE(8)));
    assert.ok(readFileSync(join(profDir, 'settings.tsv'), 'utf8').includes('theme\tdark'));

    // 5. Copy Setup & Controls screens respect Dark vs Light themes
    const setupDark = join(work, 'setup-dark.bin');
    const rSetupD = spawnSync(launcher, [
      modPath, '--allow-unsigned', '--headless', '--profile', profDir, '--setup', '--dump-setup', setupDark, '--ui-keys', 'B',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rSetupD.status, 0, rSetupD.stderr);
    const setupDarkBuf = readFileSync(setupDark);
    assert.ok(isDarkCatalogPx(setupDarkBuf.readUInt32LE(8)));
    assert.equal(setupDarkBuf.readUInt32LE(8 + (399 * 640 + 639) * 4), PAGE_DARK);

    const ctrlLight = join(work, 'ctrl-light.bin');
    const rCtrlL = spawnSync(launcher, [
      '--headless', '--profile', profDir, '--controls', '--theme', 'light', '--dump-controls', ctrlLight, '--ui-keys', 'B',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rCtrlL.status, 0, rCtrlL.stderr);
    const ctrlLightBuf = readFileSync(ctrlLight);
    assert.ok(isLightCatalogPx(ctrlLightBuf.readUInt32LE(8)));
    assert.equal(ctrlLightBuf.readUInt32LE(8 + (399 * 640 + 639) * 4), PAGE_LIGHT);

    // 6. Invalid CLI theme flags fail cleanly with exit code 2
    const badTheme = spawnSync(launcher, ['--headless', '--theme', 'neon'], { encoding: 'utf8', env: envDummy });
    assert.equal(badTheme.status, 2);

    // 7. Game framebuffer pixels remain bit-identical under Light and Dark themes
    const gameDark = join(work, 'game-dark.bin');
    const gameLight = join(work, 'game-light.bin');
    const rGameD = spawnSync(launcher, [
      modPath, romPath, '--allow-unsigned', '--headless', '--profile', profDir, '--theme', 'dark', '--frames', '2', '--dump', gameDark,
    ], { encoding: 'utf8', env: envDummy });
    const rGameL = spawnSync(launcher, [
      modPath, romPath, '--allow-unsigned', '--headless', '--profile', profDir, '--theme', 'light', '--frames', '2', '--dump', gameLight,
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rGameD.status, 0, rGameD.stderr);
    assert.equal(rGameL.status, 0, rGameL.stderr);
    assert.deepEqual(readFileSync(gameDark), readFileSync(gameLight));
    assert.equal(readFileSync(gameLight).readUInt32LE(8), 0xFF123456);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('kit_unlock across direct C, wasm2c, and WebAssembly packages static lists, writes append-only achievements.jsonl, and drives Trophies UI', async () => {
  const work = join(LOCAL, 'tmp', `launcher-ach-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const testAch = join(work, process.platform === 'win32' ? 'test_achievements.exe' : 'test_achievements');
    const libs = [
      '-lm',
      ...(process.platform === 'linux' ? ['-ldl'] : []),
      ...(process.platform === 'win32' ? ['-lbcrypt'] : []),
    ];
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      '-I', LAUNCHER_DIR,
      '-o', testAch,
      join(LAUNCHER_DIR, 'test_achievements.c'),
      join(LAUNCHER_DIR, 'achievements.c'),
      join(LAUNCHER_DIR, 'achievements_ui.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      ...libs,
    ]);
    const unitDir = join(work, 'unit');
    mkdirSync(unitDir, { recursive: true });
    const unitRes = spawnSync(testAch, ['--self-test', unitDir], { encoding: 'utf8' });
    assert.equal(unitRes.status, 0, unitRes.stderr || unitRes.stdout);
    assert.ok(unitRes.stdout.includes('achievements tests passed'), unitRes.stdout);

    // Real game static achievement list parsing without executing game JS
    const sonicMeta = await gameModuleMeta(join(REPO, 'games', 'sonic-advance', 'c'));
    assert.equal(sonicMeta.achievements.length, 32);
    assert.equal(sonicMeta.achievements.find(a => a.id === 'neo-green-hill')?.beaten, true);
    assert.equal(sonicMeta.achievements.find(a => a.id === 'hundred-rings')?.beaten, false);

    const kit = cKit('made-up');
    const gameSrc = join(work, 'ach_game.c');
    writeFileSync(gameSrc, `
#include "console.h"
#include <stdint.h>

static uint32_t frame;

void game_start(void) {
  frame = 0u;
}

void game_step(uint32_t buttons) {
  (void)buttons;
  if (frame == 0u) {
    kit_unlock("first-step");
  } else if (frame == 1u) {
    kit_unlock("beat-stage");
  } else if (frame == 2u) {
    kit_unlock("not-declared");
    kit_unlock("BAD_ID");
    kit_unlock("first-step");
    kit_unlock(NULL);
    kit_unlock("");
  }
  frame++;
}

void game_draw(void) {
  uint32_t *px = kit_screen(SCREEN_W, SCREEN_H);
  uint32_t col = 0xFF204080u ^ (frame << 2);
  for (int i = 0; i < SCREEN_W * SCREEN_H; i++) px[i] = col;
}

void game_sound(float *left, float *right, int count) {
  for (int i = 0; i < count; i++) left[i] = right[i] = 0.0f;
}
`);

    const rom = Buffer.from([0x11, 0x22, 0x33, 0x44]);
    const romSha1 = createHash('sha1').update(rom).digest('hex');
    const romPath = join(work, 'ach.mu');
    writeFileSync(romPath, rom);

    // 1. WebAssembly build emits dreamports.unlock import cleanly
    const wasmOut = join(work, 'ach_game.wasm');
    await buildWasm([gameSrc, ...kit.sources], wasmOut, kit);
    const wasmUnlocked = [];
    let wasmMem = null;
    const wasmMod = new WebAssembly.Module(readFileSync(wasmOut));
    const { exports: wasmExports } = new WebAssembly.Instance(wasmMod, {
      dreamports: {
        save_read() {},
        save_write() {},
        unlock(at, size) {
          wasmUnlocked.push(new TextDecoder().decode(new Uint8Array(wasmMem.buffer, at, size)));
        },
      },
    });
    wasmMem = wasmExports.memory;
    const romAt = wasmExports.dp_rom(rom.length);
    new Uint8Array(wasmMem.buffer, romAt, rom.length).set(rom);
    wasmExports.dp_start_point(0);
    wasmExports.dp_start();
    for (let f = 0; f < 3; f++) wasmExports.dp_step(0);
    assert.deepEqual(wasmUnlocked, ['first-step', 'beat-stage', 'not-declared', 'BAD_ID', 'first-step']);

    // 2. Direct-C and wasm2c shared libraries carry static achievements in dp_module_info
    const meta = {
      gameId: 'ach-demo',
      title: 'Achievement Demo',
      consoleId: 'made-up',
      consoleName: 'Made-Up',
      screenWidth: 64,
      screenHeight: 48,
      frameTicks: 1,
      frameClock: 60,
      soundRate: 44100,
      hasTouch: false,
      usesDisc: false,
      buttons: ['A', 'B'],
      copies: [
        { id: 'main', label: 'Demo ROM', kind: 'cartridge', required: true, extensions: '.mu', maxBytes: 1024, versions: [{ name: 'v1', sha1: romSha1, title: 'ACH', code: 'AC', sizeBytes: 4 }] },
      ],
      extras: [],
      achievements: [
        { id: 'first-step', title: 'First Step', description: 'Run frame 0', beaten: false },
        { id: 'beat-stage', title: 'Stage Clear', description: 'Run frame 1', beaten: true },
      ],
      hasExtraSet: false,
    };

    const modDir = join(work, 'modules');
    mkdirSync(modDir, { recursive: true });
    const directLib = join(modDir, `ach_direct${ext}`);
    await buildModule([...kit.launcherHost.direct, gameSrc], directLib, { folders: kit.folders, meta });
    const wasmLib = join(work, `ach_wasm2c${ext}`);
    await buildModule([...kit.launcherHost.module], wasmLib, { folders: kit.folders, module: wasmOut, meta });

    const loader = buildTestLoader(work);
    for (const lib of [directLib, wasmLib]) {
      const ins = spawnSync(loader, ['--allow-unsigned', '--inspect', lib], { encoding: 'utf8' });
      assert.equal(ins.status, 0, ins.stderr);
      assert.ok(ins.stdout.includes('abi=2'), ins.stdout);
      assert.ok(ins.stdout.includes('achievement_count=2'), ins.stdout);
      assert.ok(ins.stdout.includes('achievement=first-step:0:First Step'), ins.stdout);
      assert.ok(ins.stdout.includes('achievement=beat-stage:1:Stage Clear'), ins.stdout);
    }

    if (!sdl3Flags()) return;

    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    const envDummy = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };
    const storeDirect = join(work, 'direct-achievements.jsonl');
    const storeWasm = join(work, 'wasm-achievements.jsonl');
    const profDir = join(work, 'profile');
    const dumpDirectUnlock = join(work, 'direct-unlock.bin');
    const dumpDirectRepeat = join(work, 'direct-repeat.bin');
    const dumpWasmUnlock = join(work, 'wasm-unlock.bin');

    const r1 = spawnSync(launcher, [
      directLib, romPath, '--allow-unsigned', '--headless', '--profile', profDir, '--achievements-store', storeDirect,
      '--frames', '3', '--dump', dumpDirectUnlock,
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(r1.status, 0, r1.stderr);
    assert.ok(r1.stdout.includes('unlocks=2'), r1.stdout);

    const log1 = readFileSync(storeDirect, 'utf8');
    const rows1 = log1.trim().split(/\r?\n/).map(line => JSON.parse(line));
    assert.equal(rows1.length, 2);
    assert.deepEqual(rows1.map(r => r.id), ['first-step', 'beat-stage']);
    assert.ok(rows1.every(r => r.game === 'ach-demo' && Number.isInteger(r.timestamp) && r.timestamp > 0));

    // Re-running emits 0 new unlocks, leaves file byte-for-byte identical, and produces bit-identical game frames
    const r2 = spawnSync(launcher, [
      directLib, romPath, '--allow-unsigned', '--headless', '--profile', profDir, '--achievements-store', storeDirect,
      '--frames', '3', '--dump', dumpDirectRepeat,
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(r2.status, 0, r2.stderr);
    assert.ok(r2.stdout.includes('unlocks=0'), r2.stdout);
    assert.equal(readFileSync(storeDirect, 'utf8'), log1);
    assert.deepEqual(readFileSync(dumpDirectRepeat), readFileSync(dumpDirectUnlock));

    // wasm2c build matches direct-C unlocks and pixels
    const rw = spawnSync(launcher, [
      wasmLib, romPath, '--allow-unsigned', '--headless', '--achievements-store', storeWasm,
      '--frames', '3', '--dump', dumpWasmUnlock,
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rw.status, 0, rw.stderr);
    assert.ok(rw.stdout.includes('unlocks=2'), rw.stdout);
    const rowsWasm = readFileSync(storeWasm, 'utf8').trim().split(/\r?\n/).map(line => JSON.parse(line));
    assert.deepEqual(rowsWasm.map(r => r.id), ['first-step', 'beat-stage']);
    assert.deepEqual(readFileSync(dumpWasmUnlock), readFileSync(dumpDirectUnlock));

    // Catalog Trophies UI ('Y' -> Trophies screen, 'B' -> Catalog, 'B' -> Exit) & direct --achievements mode
    const catOut = join(work, 'cat.bin');
    const achOut = join(work, 'ach-cat.bin');
    const achDirectOut = join(work, 'ach-direct.bin');
    const rc = spawnSync(launcher, [
      '--allow-unsigned', '--headless', '--modules-dir', modDir, '--profile', profDir,
      '--achievements-store', storeDirect, '--dump-catalog', catOut, '--dump-achievements', achOut,
      '--ui-keys', 'AYBBB',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rc.status, 0, rc.stderr);
    assert.ok(statSync(catOut).size >= 8 + 640 * 400 * 4);
    assert.ok(statSync(achOut).size >= 8 + 640 * 400 * 4);

    const rd = spawnSync(launcher, [
      directLib, '--allow-unsigned', '--headless', '--achievements', '--achievements-store', storeDirect,
      '--theme', 'dark', '--dump-achievements', achDirectOut, '--ui-keys', 'B',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rd.status, 0, rd.stderr);
    assert.ok(statSync(achDirectOut).size >= 8 + 640 * 400 * 4);

    // The player's profile is told behind the game and the menu: a server that never answers holds up neither. Each of
    // the game's two trophies used to stop it for 2.5 seconds here, and the way back to the menu took 10 more.
    const told = [];
    const silent = createServer(req => {
      let body = '';
      req.on('data', chunk => { body += chunk; }).on('end', () => told.push(body));
    });
    await new Promise(ready => silent.listen(0, '127.0.0.1', ready));
    try {
      const url = `http://127.0.0.1:${silent.address().port}`;
      const played = signedInProfile(join(work, 'signed-in'), url);
      // the signal a server that hangs up raises comes while the launcher waits a last moment for this one
      const game = await runTimed(launcher, [directLib, romPath, '--profile', played, '--frames', '3'],
        child => { if (process.platform !== 'win32') child.kill('SIGPIPE'); });
      assert.deepEqual([game.status, game.signal], [0, null], game.stderr);
      assert.ok(game.stdout.includes('unlocks=2'), game.stdout);
      assert.ok(game.over < 4000, `the game waited for the server: ${game.over} ms`);
      const menuStore = join(work, 'menu.jsonl');
      const menu = await runTimed(launcher, [
        '--modules-dir', modDir, '--profile', played, '--achievements-store', menuStore, '--frames', '3', '--ui-keys', 'APBB',
      ]);
      assert.deepEqual([menu.status, menu.signal], [0, null], menu.stderr);
      assert.equal(readFileSync(menuStore, 'utf8').trim().split(/\r?\n/).length, 2, 'both trophies were won from the menu');
      assert.ok(menu.ended < 9000, `the menu waited for the server: ${menu.ended} ms`);
      // One is on its way each time. It's the first trophy, with the second waiting behind it, or the whole list, which
      // takes the first one's place when the second comes before the thread that sends has started.
      const first = /^\{"game":"ach-demo","earned":\{"first-step":\d+\}\}$/;
      const both = /^\{"games":\{"ach-demo":\{"first-step":\d+,"beat-stage":\d+\}\}\}$/;
      assert.equal(told.length, 2, told.join('\n'));
      assert.ok(told.every(body => first.test(body) || both.test(body)), told.join('\n'));
    } finally {
      silent.closeAllConnections();
      silent.close();
    }
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('portable profile export and import exclude copy paths, back up differing saves, merge trophies, and drive Settings UI', async () => {
  const work = join(LOCAL, 'tmp', `launcher-profile-archive-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const testBin = join(work, process.platform === 'win32' ? 'test_profile_archive.exe' : 'test_profile_archive');
    const libs = [
      '-lm',
      ...(process.platform === 'linux' ? ['-ldl'] : []),
      ...(process.platform === 'win32' ? ['-lbcrypt'] : []),
    ];
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      '-I', LAUNCHER_DIR,
      '-o', testBin,
      join(LAUNCHER_DIR, 'test_profile_archive.c'),
      join(LAUNCHER_DIR, 'profile_archive.c'),
      join(LAUNCHER_DIR, 'settings_ui.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'profile.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'controls.c'),
      join(LAUNCHER_DIR, 'achievements.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      ...libs,
    ]);
    const selfDir = join(work, 'self');
    mkdirSync(selfDir, { recursive: true });
    const unitRes = spawnSync(testBin, ['--self-test', selfDir], { encoding: 'utf8' });
    assert.equal(unitRes.status, 0, unitRes.stderr || unitRes.stdout);
    assert.ok(unitRes.stdout.includes('profile archive tests passed'), unitRes.stdout);

    if (!sdl3Flags()) return;

    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    const envDummy = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };
    const srcProf = join(work, 'src-profile');
    const dstProf = join(work, 'dst-profile');
    const archPath = join(work, 'player.dpprofile');
    mkdirSync(join(srcProf, 'saves'), { recursive: true });

    writeFileSync(join(srcProf, 'settings.tsv'), [
      'dp-settings-v1',
      'name\tPlayer',
      'volume\t0.700000',
      'muted\t1',
      'window_scale\t0',
      'integer_scale\t1',
      'theme\tdark',
      'extra.sonic-advance.widescreen\t1',
    ].join('\n') + '\n');
    writeFileSync(join(srcProf, 'controls.tsv'), '# dreamports controls v1\ngba\tA\tkey\tK\n');
    writeFileSync(join(srcProf, 'achievements.jsonl'), '{"game":"ach-demo","id":"first-step","timestamp":1200}\n');
    writeFileSync(join(srcProf, 'saves', 'ach-demo.sav'), Buffer.from([0xAA, 0xBB, 0xCC, 0xDD]));
    writeFileSync(join(srcProf, 'copies.tsv'), '/secret/path/local-rom.gba\tsonic\tdeadbeef\n');

    // 1. CLI --export-profile creates valid .dpprofile without leaking copies.tsv
    const expRes = spawnSync(launcher, [
      '--headless', '--profile', srcProf, '--export-profile', archPath,
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(expRes.status, 0, expRes.stderr);
    assert.ok(expRes.stdout.includes('1 saves, 1 trophies'), expRes.stdout);
    const archBuf = readFileSync(archPath);
    assert.equal(archBuf.subarray(0, 8).toString('ascii'), 'DPPROF01');
    assert.equal(archBuf.includes('/secret/path/local-rom.gba'), false);
    assert.equal(archBuf.includes('copies.tsv'), false);

    // 2. CLI --import-profile into fresh profile restores everything except copies.tsv
    const impFresh = spawnSync(launcher, [
      '--headless', '--profile', dstProf, '--import-profile', archPath,
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(impFresh.status, 0, impFresh.stderr);
    assert.equal(existsSync(join(dstProf, 'copies.tsv')), false);
    assert.ok(readFileSync(join(dstProf, 'settings.tsv'), 'utf8').includes('theme\tdark'));
    assert.ok(readFileSync(join(dstProf, 'controls.tsv'), 'utf8').includes('gba\tA\tkey\tK'));
    assert.deepEqual(readFileSync(join(dstProf, 'saves', 'ach-demo.sav')), Buffer.from([0xAA, 0xBB, 0xCC, 0xDD]));

    // 3. Non-destructive merge: differing local save becomes .sav.bak, copies.tsv stays, achievements union-merge
    writeFileSync(join(dstProf, 'copies.tsv'), '/home/dst/own-copy.gba\tsonic\t1234\n');
    writeFileSync(join(dstProf, 'saves', 'ach-demo.sav'), Buffer.from([0x11, 0x22, 0x33]));
    writeFileSync(join(dstProf, 'achievements.jsonl'), '{"game":"ach-demo","id":"second-step","timestamp":3000}\n');
    const impMerge = spawnSync(launcher, [
      '--headless', '--profile', dstProf, '--import-profile', archPath,
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(impMerge.status, 0, impMerge.stderr);
    assert.ok(impMerge.stdout.includes('1 backups'), impMerge.stdout);
    assert.deepEqual(readFileSync(join(dstProf, 'saves', 'ach-demo.sav.bak')), Buffer.from([0x11, 0x22, 0x33]));
    assert.deepEqual(readFileSync(join(dstProf, 'saves', 'ach-demo.sav')), Buffer.from([0xAA, 0xBB, 0xCC, 0xDD]));
    assert.equal(readFileSync(join(dstProf, 'copies.tsv'), 'utf8'), '/home/dst/own-copy.gba\tsonic\t1234\n');
    const mergedJsonl = readFileSync(join(dstProf, 'achievements.jsonl'), 'utf8');
    assert.ok(mergedJsonl.includes('first-step') && mergedJsonl.includes('second-step'));

    // 4. Tampered archive is refused cleanly and leaves target untouched
    const badPath = join(work, 'tampered.dpprofile');
    const badBytes = Buffer.from(archBuf);
    badBytes[24] ^= 0xFF;
    writeFileSync(badPath, badBytes);
    const impBad = spawnSync(launcher, [
      '--headless', '--profile', dstProf, '--import-profile', badPath,
    ], { encoding: 'utf8', env: envDummy });
    assert.notEqual(impBad.status, 0);

    // 5. Headless --settings screen applies dropped .dpprofile live (flipping to dark) and honors Light/Dark theme
    const dropProf = join(work, 'drop-profile');
    const setLight = join(work, 'settings-light.bin');
    const setDark = join(work, 'settings-dark.bin');
    const rDrop = spawnSync(launcher, [
      '--headless', '--settings', '--profile', dropProf, '--drop', archPath,
      '--theme', 'light', '--dump-settings', setDark, '--ui-keys', 'B',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rDrop.status, 0, rDrop.stderr);
    const setDarkBuf = readFileSync(setDark);
    assert.equal(setDarkBuf.readUInt32LE(8 + (399 * 640 + 639) * 4), 0xFF240A05);
    assert.ok(readFileSync(join(dropProf, 'settings.tsv'), 'utf8').includes('theme\tdark'));

    const rLight = spawnSync(launcher, [
      '--headless', '--settings', '--profile', dropProf, '--theme', 'light',
      '--dump-settings', setLight, '--ui-keys', 'B',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rLight.status, 0, rLight.stderr);
    const setLightBuf = readFileSync(setLight);
    assert.equal(setLightBuf.readUInt32LE(8 + (399 * 640 + 639) * 4), 0xFFFFFFFF);
    assert.notEqual(setDarkBuf.readUInt32LE(8), setLightBuf.readUInt32LE(8));

    // 6. Game Catalog opens Settings via 'G' shortcut and returns cleanly with 'B'
    const catDump = join(work, 'cat-set.bin');
    const setCatDump = join(work, 'settings-cat.bin');
    const modDir = join(work, 'empty-modules');
    mkdirSync(modDir, { recursive: true });
    const rCat = spawnSync(launcher, [
      '--headless', '--modules-dir', modDir, '--profile', dropProf,
      '--dump-catalog', catDump, '--dump-settings', setCatDump, '--ui-keys', 'GBB',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rCat.status, 0, rCat.stderr);
    assert.ok(statSync(catDump).size >= 8 + 640 * 400 * 4);
    assert.ok(statSync(setCatDump).size >= 8 + 640 * 400 * 4);

    // 7. Profile measures its page before it has colours: a player's status line and the signed-in note draw
    // without reading one then (#2596). The made-up sign-in points at a local port nothing listens on.
    const playerDump = join(work, 'player.bin');
    const rPlayer = spawnSync(launcher, [
      '--headless', '--player', 'nobody', '--profile', join(work, 'player-profile'),
      '--dump-profile', playerDump, '--ui-keys', '..B',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rPlayer.status, 0, rPlayer.stderr);
    assert.ok(statSync(playerDump).size >= 8 + 640 * 400 * 4);

    const signedProf = join(work, 'signed-profile');
    mkdirSync(signedProf, { recursive: true });
    writeFileSync(join(signedProf, 'settings.tsv'), 'server_url\thttp://127.0.0.1:9\n');
    writeFileSync(join(signedProf, 'auth.tsv'),
      'dp-auth-v1\nserver_url\thttp://127.0.0.1:9\nplayer_name\ttester\ntoken\tdpa_MADE_UP_FOR_A_LOCAL_TEST_0000\n');
    const noteDump = join(work, 'signed-note.bin');
    const rNote = spawnSync(launcher, [
      '--headless', '--show-profile', '--profile', signedProf, '--drop', join(work, 'missing.dpprofile'),
      '--dump-profile', noteDump, '--ui-keys', '..B',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(rNote.status, 0, rNote.stderr);
    assert.ok(statSync(noteDump).size >= 8 + 640 * 400 * 4);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('HTTPS/loopback sync signs in via loopback and device code, joins unlocks both ways, handles 401 revocation, and stays offline by default', async () => {
  const work = join(LOCAL, 'tmp', `launcher-sync-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });

  const testSyncBin = join(work, process.platform === 'win32' ? 'test_sync.exe' : 'test_sync');
  runCompile([
    '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
    '-I', LAUNCHER_DIR,
    '-o', testSyncBin,
    join(LAUNCHER_DIR, 'test_sync.c'),
    join(LAUNCHER_DIR, 'sync.c'),
    join(LAUNCHER_DIR, 'net.c'),
    join(LAUNCHER_DIR, 'profile.c'),
    join(LAUNCHER_DIR, 'profile_archive.c'),
    join(LAUNCHER_DIR, 'achievements.c'),
    join(LAUNCHER_DIR, 'copies.c'),
    join(LAUNCHER_DIR, 'controls.c'),
    join(LAUNCHER_DIR, 'disc_hash.c'),
    '-lm',
    ...launcherNetLibs(),
  ]);

  const selfTmp = join(work, 'self');
  mkdirSync(selfTmp, { recursive: true });
  const unitRes = spawnSync(testSyncBin, ['--self-test', selfTmp], { encoding: 'utf8' });
  assert.equal(unitRes.status, 0, unitRes.stderr || unitRes.stdout);
  assert.ok(unitRes.stdout.includes('sync tests passed'), unitRes.stdout);

  // Spin up the real bundled Worker + SQLite D1 over loopback HTTP
  const { build } = await import('esbuild');
  const workerBundle = join(work, 'worker-bundle.mjs');
  await build({
    entryPoints: [join(REPO, 'worker', 'index.ts')],
    bundle: true,
    format: 'esm',
    platform: 'browser',
    outfile: workerBundle,
  });
  const worker = (await import(`file://${workerBundle}`)).default;

  const sqlite = new DatabaseSync(':memory:');
  sqlite.exec('PRAGMA foreign_keys = ON');
  const makeStmt = (sql, binds = []) => ({
    bind(...args) { return makeStmt(sql, args); },
    async first(col) {
      const row = sqlite.prepare(sql).get(...binds);
      if (row === undefined) return null;
      return col ? (row[col] ?? null) : row;
    },
    async all() {
      return { results: sqlite.prepare(sql).all(...binds) };
    },
    async run() {
      const info = sqlite.prepare(sql).run(...binds);
      return { meta: { changes: Number(info.changes ?? 0) } };
    },
    _isSelect: /^\s*SELECT\b/i.test(sql),
  });
  const db = {
    prepare(sql) { return makeStmt(sql); },
    async batch(stmts) {
      sqlite.exec('BEGIN');
      try {
        const out = [];
        for (const s of stmts) out.push(s._isSelect ? await s.all() : await s.run());
        sqlite.exec('COMMIT');
        return out;
      } catch (e) {
        sqlite.exec('ROLLBACK');
        throw e;
      }
    },
  };

  const sha256B64 = (s) => Buffer.from(createHash('sha256').update(s).digest()).toString('base64url');
  const knownLists = {
    'sonic-advance': [
      { id: 'first-ring', title: 'First Ring', description: 'Ring' },
      { id: 'zone-one', title: 'Zone One', description: 'Clear zone 1' },
      { id: 'zone-two', title: 'Zone Two', description: 'Clear zone 2' },
    ],
    'mega-man': [
      { id: 'cut-man', title: 'Cut Man', description: 'Clear Cut Man' },
    ],
  };

  let requestHits = 0;
  let evilHits = 0;
  let serverOrigin = '';
  const evilServer = createServer((_req, res) => {
    evilHits++;
    res.writeHead(200);
    res.end('nope');
  });
  await new Promise((r) => evilServer.listen(0, '127.0.0.1', r));
  const evilOrigin = `http://127.0.0.1:${evilServer.address().port}`;

  const workerEnv = {
    DB: db,
    ASSETS: {
      async fetch(req) {
        const u = req instanceof URL ? req : new URL(typeof req === 'string' ? req : req.url);
        const m = /^\/achievements\/([a-z0-9-]+)\.json$/.exec(u.pathname);
        if (m && knownLists[m[1]]) {
          return new Response(JSON.stringify(knownLists[m[1]]), {
            headers: { 'Content-Type': 'application/json' },
          });
        }
        return new Response('Not found', { status: 404 });
      },
    },
  };

  const server = createServer(async (req, res) => {
    requestHits++;
    if (req.url === '/redir') {
      res.writeHead(302, { Location: `${evilOrigin}/steal` });
      res.end();
      return;
    }
    const chunks = [];
    for await (const c of req) chunks.push(c);
    const body = Buffer.concat(chunks);
    const headers = new Headers();
    for (const [k, v] of Object.entries(req.headers)) {
      if (v !== undefined) headers.set(k, Array.isArray(v) ? v.join(', ') : v);
    }
    const wReq = new Request(`${serverOrigin}${req.url}`, {
      method: req.method,
      headers,
      body: req.method === 'GET' || req.method === 'HEAD' ? undefined : body,
    });
    const wRes = await worker.fetch(wReq, workerEnv);
    const outBuf = Buffer.from(await wRes.arrayBuffer());
    res.writeHead(wRes.status, { 'Content-Type': wRes.headers.get('Content-Type') || 'application/json' });
    res.end(outBuf);
  });
  await new Promise((r) => server.listen(0, '127.0.0.1', r));
  serverOrigin = `http://127.0.0.1:${server.address().port}`;

  try {
    // Seed D1 tables and player Alice with pre-existing remote unlocks
    await worker.fetch(new Request(`${serverOrigin}/api/me`), workerEnv);
    const now = Date.now();
    const sessionSecret = 'S'.repeat(43);
    const aliceCookie = `__Host-dreamports=${sessionSecret}`;
    sqlite.prepare('INSERT INTO players (id, name, name_key, public, created) VALUES (?, ?, ?, 1, ?)').run('p_alice', 'alice', 'alice', now - 10000);
    sqlite.prepare('INSERT INTO ways (way, account, player, created, used) VALUES (?, ?, ?, ?, ?)').run('github', 'gh_1', 'p_alice', now - 9000, now - 5000);
    sqlite.prepare('INSERT INTO sessions (hash, player, created, expires) VALUES (?, ?, ?, ?)').run(sha256B64(sessionSecret), 'p_alice', now - 5000, now + 86_400_000);
    sqlite.prepare('INSERT INTO achievements (player, game, id, earned) VALUES (?, ?, ?, ?)').run('p_alice', 'mega-man', 'cut-man', 1770000100000);
    sqlite.prepare('INSERT INTO achievements (player, game, id, earned) VALUES (?, ?, ?, ?)').run('p_alice', 'sonic-advance', 'first-ring', 1770000900000);

    const runAsync = (bin, args, opts = {}) => new Promise((resolve) => {
      const child = spawn(bin, args, { stdio: ['ignore', 'pipe', 'pipe'], ...opts });
      let stdout = '';
      let stderr = '';
      child.stdout.on('data', (c) => { stdout += c.toString(); });
      child.stderr.on('data', (c) => { stderr += c.toString(); });
      child.on('close', (code) => resolve({ status: code, stdout, stderr }));
    });

    // 1. Live redirect refusal check (302 returned, target server untouched)
    const redirRes = await runAsync(testSyncBin, ['--check-redirect', serverOrigin]);
    assert.equal(redirRes.status, 0, redirRes.stderr);
    assert.equal(evilHits, 0, 'HTTP redirect must never be followed');

    // Helper to spawn test_sync e2e command and react to first stdout line
    const runLineDriven = (args, onLine) => new Promise((resolve, reject) => {
      const child = spawn(testSyncBin, args, { stdio: ['ignore', 'pipe', 'pipe'] });
      let stdout = '';
      let stderr = '';
      let handled = false;
      child.stdout.on('data', async (chunk) => {
        stdout += chunk.toString();
        if (!handled && stdout.includes('\n')) {
          handled = true;
          try {
            await onLine(stdout);
          } catch (err) {
            child.kill();
            reject(err);
          }
        }
      });
      child.stderr.on('data', (chunk) => { stderr += chunk.toString(); });
      child.on('close', (code) => resolve({ status: code, stdout, stderr }));
    });

    // 2. End-to-end Loopback PKCE sign-in + bidirectional union sync
    const p1 = join(work, 'prof1');
    mkdirSync(p1, { recursive: true });
    writeFileSync(join(p1, 'achievements.jsonl'), [
      JSON.stringify({ game: 'sonic-advance', id: 'first-ring', timestamp: 1770000200000 }),
      JSON.stringify({ game: 'sonic-advance', id: 'zone-one', timestamp: 1770000300000 }),
    ].join('\n') + '\n');

    const lbRes = await runLineDriven(['--e2e-loopback', p1, serverOrigin], async (out) => {
      const m = /^OPEN_URL=(\S+)/m.exec(out);
      assert.ok(m, `missing OPEN_URL in:\n${out}`);
      const openUrl = new URL(m[1]);
      assert.equal(openUrl.pathname, '/profile/');
      assert.equal(openUrl.searchParams.get('app'), 'loopback');
      const approveRes = await fetch(`${serverOrigin}/api/app/loopback/approve`, {
        method: 'POST',
        headers: { Origin: serverOrigin, Cookie: aliceCookie, 'Content-Type': 'application/json' },
        body: JSON.stringify({
          port: Number(openUrl.searchParams.get('port')),
          state: openUrl.searchParams.get('state'),
          challenge: openUrl.searchParams.get('challenge'),
          label: openUrl.searchParams.get('label'),
        }),
      });
      assert.equal(approveRes.status, 200);
      const { redirect } = await approveRes.json();
      const cbRes = await fetch(redirect);
      assert.equal(cbRes.status, 200);
      assert.ok(cbRes.headers.get('content-security-policy'));
    });
    assert.equal(lbRes.status, 0, lbRes.stderr || lbRes.stdout);
    assert.ok(existsSync(join(p1, 'auth.tsv')), 'auth.tsv created after loopback sign-in');
    if (process.platform !== 'win32') {
      assert.equal(statSync(join(p1, 'auth.tsv')).mode & 0o777, 0o600, 'auth.tsv must be 0600');
    }
    const p1Ach = readFileSync(join(p1, 'achievements.jsonl'), 'utf8');
    assert.ok(p1Ach.includes('"cut-man"'), 'remote mega-man achievement pulled locally');
    const rowFirstRing = sqlite.prepare('SELECT earned FROM achievements WHERE player = ? AND game = ? AND id = ?').get('p_alice', 'sonic-advance', 'first-ring');
    assert.equal(rowFirstRing.earned, 1770000200000, 'earlier local timestamp won on remote');

    // 3. End-to-end Device-Code sign-in
    const p2 = join(work, 'prof2');
    mkdirSync(p2, { recursive: true });
    const devRes = await runLineDriven(['--e2e-device', p2, serverOrigin], async (out) => {
      const m = /^USER_CODE=([A-Z0-9-]+)/m.exec(out);
      assert.ok(m, `missing USER_CODE in:\n${out}`);
      const code = m[1];
      const lkup = await fetch(`${serverOrigin}/api/app/device/lookup`, {
        method: 'POST',
        headers: { Origin: serverOrigin, Cookie: aliceCookie, 'Content-Type': 'application/json' },
        body: JSON.stringify({ code }),
      });
      assert.equal(lkup.status, 200);
      const appv = await fetch(`${serverOrigin}/api/app/device/approve`, {
        method: 'POST',
        headers: { Origin: serverOrigin, Cookie: aliceCookie, 'Content-Type': 'application/json' },
        body: JSON.stringify({ code }),
      });
      assert.equal(appv.status, 200);
    });
    assert.equal(devRes.status, 0, devRes.stderr || devRes.stdout);
    assert.ok(existsSync(join(p2, 'auth.tsv')), 'auth.tsv created after device sign-in');
    const p2Ach = readFileSync(join(p2, 'achievements.jsonl'), 'utf8');
    assert.ok(p2Ach.includes('"zone-one"') && p2Ach.includes('"cut-man"'), 'device profile received all remote achievements');

    // 3b. What a game wins, and the whole list after it, sent behind the launcher: both reach the profile, and what
    // was won elsewhere meanwhile comes back
    const p3 = join(work, 'prof3');
    mkdirSync(p3, { recursive: true });
    copyFileSync(join(p2, 'auth.tsv'), join(p3, 'auth.tsv'));
    sqlite.prepare('DELETE FROM achievements WHERE player = ? AND game = ?').run('p_alice', 'mega-man');
    const behind = await runAsync(testSyncBin, ['--e2e-behind', p3, serverOrigin, 'mega-man', 'cut-man']);
    assert.equal(behind.status, 0, behind.stderr || behind.stdout);
    assert.ok(behind.stdout.includes('SENT_ONE=0') && behind.stdout.includes('SENT_LIST=1 GAINED=2 SIGNED_IN=1'), behind.stdout);
    const rowCutMan = sqlite.prepare('SELECT earned FROM achievements WHERE player = ? AND game = ? AND id = ?').get('p_alice', 'mega-man', 'cut-man');
    assert.equal(rowCutMan?.earned, 1770000500000, 'the unlock sent behind the game reached the profile');
    const p3Ach = readFileSync(join(p3, 'achievements.jsonl'), 'utf8');
    assert.ok(p3Ach.includes('"first-ring"') && p3Ach.includes('"zone-one"'), 'what the profile had came back');

    // 4. Full dreamports-launcher CLI sync, offline guard, Settings scroll render, and 401 revocation
    if (sdl3Flags()) {
      const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
      const envDummy = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };

      // 4a. Offline default stays zero-network even with --sync
      const pOff = join(work, 'prof_off');
      mkdirSync(pOff, { recursive: true });
      const hitsBeforeOff = requestHits;
      const offSync = await runAsync(launcher, [
        '--headless', '--profile', pOff, '--server-url', serverOrigin, '--sync',
      ], { env: envDummy });
      assert.equal(offSync.status, 0, offSync.stderr);
      assert.equal(requestHits, hitsBeforeOff, 'sync_enabled=0 must make zero HTTP requests');

      // 4b. Bidirectional union via dreamports-launcher --sync
      writeFileSync(join(p2, 'achievements.jsonl'), readFileSync(join(p2, 'achievements.jsonl'), 'utf8') +
        JSON.stringify({ game: 'sonic-advance', id: 'zone-two', timestamp: 1770000400000 }) + '\n');
      const cliSync = await runAsync(launcher, [
        '--headless', '--profile', p2, '--server-url', serverOrigin, '--sync',
      ], { env: envDummy });
      assert.equal(cliSync.status, 0, cliSync.stderr || cliSync.stdout);
      const rowZoneTwo = sqlite.prepare('SELECT earned FROM achievements WHERE player = ? AND game = ? AND id = ?').get('p_alice', 'sonic-advance', 'zone-two');
      assert.equal(rowZoneTwo.earned, 1770000400000, 'launcher CLI --sync pushed new achievement to Worker');

      // 4c. Headless Settings screen scrolls cleanly through sync rows
      const settingsDump = join(work, 'settings-sync.bin');
      const setRes = await runAsync(launcher, [
        '--headless', '--settings', '--profile', p2, '--dump-settings', settingsDump, '--ui-keys', 'DDDDDDDDB',
      ], { env: envDummy });
      assert.equal(setRes.status, 0, setRes.stderr);
      assert.ok(statSync(settingsDump).size >= 8 + 640 * 400 * 4);

      // 4d. Token revocation on site (401 clears local auth.tsv)
      const meRes = await fetch(`${serverOrigin}/api/me`, { headers: { Cookie: aliceCookie } });
      const { player } = await meRes.json();
      assert.ok(player.apps.length >= 2);
      for (const app of player.apps) {
        const del = await fetch(`${serverOrigin}/api/me/apps/${app.id}`, {
          method: 'DELETE',
          headers: { Origin: serverOrigin, Cookie: aliceCookie },
        });
        assert.equal(del.status, 200);
      }
      const revokedSync = await runAsync(launcher, [
        '--headless', '--profile', p2, '--server-url', serverOrigin, '--sync',
      ], { env: envDummy });
      assert.notEqual(revokedSync.status, 0, 'revoked token sync should fail clearly');
      assert.equal(existsSync(join(p2, 'auth.tsv')), false, '401 revocation must remove local auth.tsv');
    }
  } finally {
    server.close();
    evilServer.close();
    rmSync(work, { recursive: true, force: true });
  }
});

test('problem reports record pre-session saves, pack RFC 1951 deflate-raw cleanly, save locally, and send only on explicit action', async () => {
  const work = join(LOCAL, 'tmp', `launcher-report-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });

  const stackFlags = process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc'))
    ? ['-Wstack-usage=32768']
    : [];
  const testReportBin = join(work, process.platform === 'win32' ? 'test_report.exe' : 'test_report');
  runCompile([
    '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', ...stackFlags, '-Wno-unused-parameter',
    '-I', LAUNCHER_DIR,
    '-o', testReportBin,
    join(LAUNCHER_DIR, 'test_report.c'),
    join(LAUNCHER_DIR, 'report.c'),
    join(LAUNCHER_DIR, 'report_ui.c'),
    join(LAUNCHER_DIR, 'mark.c'),
    join(LAUNCHER_DIR, 'media.c'),
    join(LAUNCHER_DIR, 'font.c'),
    join(LAUNCHER_DIR, 'ui_draw.c'),
    join(LAUNCHER_DIR, 'profile.c'),
    join(LAUNCHER_DIR, 'profile_archive.c'),
    join(LAUNCHER_DIR, 'achievements.c'),
    join(LAUNCHER_DIR, 'copies.c'),
    join(LAUNCHER_DIR, 'controls.c'),
    join(LAUNCHER_DIR, 'disc_hash.c'),
    join(LAUNCHER_DIR, 'net.c'),
    join(LAUNCHER_DIR, 'theme.c'),
    '-lm',
    ...launcherNetLibs(),
  ]);

  const selfTmp = join(work, 'self');
  mkdirSync(selfTmp, { recursive: true });
  const unitRes = spawnSync(testReportBin, ['--self-test', selfTmp], { encoding: 'utf8' });
  assert.equal(unitRes.status, 0, unitRes.stderr || unitRes.stdout);

  // Also run Clang ASan+UBSan when available on POSIX
  if (process.platform !== 'win32') {
    const clangChk = spawnSync('clang', ['--version'], { encoding: 'utf8' });
    if (clangChk.status === 0) {
      const sanBin = join(work, 'test_report_san');
      const sanBuild = spawnSync('clang', [
        '-std=c11', '-O1', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
        '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
        '-I', LAUNCHER_DIR,
        '-o', sanBin,
        join(LAUNCHER_DIR, 'test_report.c'),
        join(LAUNCHER_DIR, 'report.c'),
        join(LAUNCHER_DIR, 'report_ui.c'),
        join(LAUNCHER_DIR, 'mark.c'),
        join(LAUNCHER_DIR, 'media.c'),
        join(LAUNCHER_DIR, 'font.c'),
        join(LAUNCHER_DIR, 'ui_draw.c'),
        join(LAUNCHER_DIR, 'profile.c'),
        join(LAUNCHER_DIR, 'profile_archive.c'),
        join(LAUNCHER_DIR, 'achievements.c'),
        join(LAUNCHER_DIR, 'copies.c'),
        join(LAUNCHER_DIR, 'controls.c'),
        join(LAUNCHER_DIR, 'disc_hash.c'),
        join(LAUNCHER_DIR, 'net.c'),
        join(LAUNCHER_DIR, 'theme.c'),
        '-lm',
        ...launcherNetLibs(),
      ], { encoding: 'utf8' });
      if (sanBuild.status === 0) {
        const sanTmp = join(work, 'self_san');
        mkdirSync(sanTmp, { recursive: true });
        const sanRun = spawnSync(sanBin, ['--self-test', sanTmp], { encoding: 'utf8' });
        assert.equal(sanRun.status, 0, sanRun.stderr || sanRun.stdout);
      }
    }
  }

  // Cross-check C RFC 1951 deflate-raw + Base64 against JS unpackSave() (DecompressionStream)
  const flash64 = Buffer.alloc(65536, 0xff);
  Buffer.from('FLASH64_START_STATE').copy(flash64, 0);
  for (let i = 0; i < 128; i++) flash64[512 + i] = (i * 7) & 0xff;
  const flash128 = Buffer.alloc(131072, 0xff);
  Buffer.from('FLASH128_HEADER_V2').copy(flash128, 0);
  flash128.fill(0x5a, 4096, 8192);
  const randomNoise = randomBytes(16384);
  const packVectors = [
    ['one-byte', Buffer.from([0x42])],
    ['ascii', Buffer.from('Hello Dreamports report save!')],
    ['flash-64k', flash64],
    ['flash-128k', flash128],
    ['incompressible', randomNoise],
  ];
  for (const [label, buf] of packVectors) {
    const binFile = join(work, `${label}.bin`);
    writeFileSync(binFile, buf);
    const pRes = spawnSync(testReportBin, ['--pack-save', binFile], { encoding: 'utf8' });
    assert.equal(pRes.status, 0, `${label}: ${pRes.stderr}`);
    const b64 = pRes.stdout.trim();
    const unpacked = await unpackSave(b64);
    assert.ok(unpacked, `${label}: unpackSave rejected packed bytes`);
    assert.deepEqual(Buffer.from(unpacked), buf, `${label}: unpackSave round-trip mismatch`);
  }

  // Build real bundled Worker + SQLite D1 server and a C game module that modifies its .sav on start
  const sqlite = new DatabaseSync(':memory:');
  sqlite.exec('PRAGMA foreign_keys = ON');
  const makeStmt = (sql, binds = []) => ({
    bind: (...args) => makeStmt(sql, args),
    async first(col) {
      const row = sqlite.prepare(sql).get(...binds);
      if (row === undefined) return null;
      return col ? (row[col] ?? null) : row;
    },
    async all() {
      return { results: sqlite.prepare(sql).all(...binds) };
    },
    async run() {
      const info = sqlite.prepare(sql).run(...binds);
      return { meta: { changes: info.changes } };
    },
    _isSelect: /^\s*SELECT\b/i.test(sql),
  });
  const DB = {
    prepare: (sql) => makeStmt(sql),
    async batch(stmts) {
      const out = [];
      for (const s of stmts) out.push(s._isSelect ? await s.all() : await s.run());
      return out;
    },
  };

  const { build } = await import('esbuild');
  const workerBundle = join(work, 'worker-report-bundle.mjs');
  await build({
    entryPoints: ['worker/index.ts'],
    bundle: true,
    format: 'esm',
    platform: 'browser',
    outfile: workerBundle,
  });
  const worker = (await import(`file://${workerBundle}`)).default;

  const gameSrc = join(work, 'report_game.c');
  writeFileSync(gameSrc, `
    #include <stdint.h>
    #include <stdio.h>
    #include <string.h>
    #include "module.h"
    static const char *const BTNS[2] = { "A", "B" };
    static const dp_module_info INFO = {
      "report-test", "Report Test Game", "gba", "Game Boy Advance", "direct",
      240, 160, 1, 60, 48000.0, 0, 0, BTNS, 2u, NULL, 0u, NULL, 0u, NULL, 0u
    };
    static char g_save_path[1024];
    static uint32_t g_fb[240 * 160];
    static uint32_t g_frame = 0;
    static const dp_module_info *m_info(void) { return &INFO; }
    static int m_set_save_path(const char *p) { snprintf(g_save_path, sizeof g_save_path, "%s", p ? p : ""); return 1; }
    static void m_set_save_notify(dp_save_notify_fn fn, void *ud) { (void)fn; (void)ud; }
    static void m_set_unlock_notify(dp_unlock_notify_fn fn, void *ud) { (void)fn; (void)ud; }
    static uint32_t m_saves_written(void) { return 1u; }
    static uint32_t m_saves_failed(void) { return 0u; }
    static void m_set_start_point(const char *w) { (void)w; }
    static int m_attach_copy(const char *s, const char *p) { (void)s; (void)p; return 1; }
    static int m_copy_attached(const char *s) { (void)s; return 1; }
    static int m_extra_available(const char *id) { (void)id; return 0; }
    static int m_extra_get(const char *id) { (void)id; return 0; }
    static int m_extra_set(const char *id, int en) { (void)id; (void)en; return 0; }
    static void m_sound_set_rate(int r, int raw) { (void)r; (void)raw; }
    static int m_start(void) {
      g_frame = 0;
      if (g_save_path[0]) {
        FILE *f = fopen(g_save_path, "wb");
        if (f) { fwrite("POST_START_OVERWRITE", 1, 20, f); fclose(f); }
      }
      return 1;
    }
    static int m_step(const dp_input *in) {
      g_frame++;
      uint32_t col = (in && (in->buttons & 1u)) ? 0xFF00FF00u : 0xFF112233u;
      for (int i = 0; i < 240 * 160; i++) g_fb[i] = col;
      return 1;
    }
    static int m_draw(dp_frame *out) { out->pixels = g_fb; out->width = 240; out->height = 160; out->stride_pixels = 240; return 1; }
    static int m_sound_render(float *l, float *r, int n) { memset(l, 0, (size_t)n * 4u); memset(r, 0, (size_t)n * 4u); return 1; }
    static int m_stopped(void) { return 0; }
    static const char *m_last_error(void) { return NULL; }
    static void m_clear_error(void) {}
    static void m_shutdown(void) {}
    static dp_module_api API = {
      DP_MODULE_ABI_VERSION, sizeof(dp_module_api), m_info,
      m_set_save_path, m_set_save_notify, m_set_unlock_notify, m_saves_written, m_saves_failed,
      m_set_start_point, m_attach_copy, m_copy_attached, m_extra_available, m_extra_get, m_extra_set,
      m_sound_set_rate, m_start, m_step, m_draw, m_sound_render, m_stopped, m_last_error, m_clear_error, m_shutdown
    };
    DP_MODULE_API int dp_module_describe(uint32_t ver, uint32_t *out_ver, const dp_module_api **out_api) {
      if (out_ver) *out_ver = DP_MODULE_ABI_VERSION;
      if (ver != DP_MODULE_ABI_VERSION) return 0;
      if (out_api) *out_api = &API;
      return 1;
    }
  `);
  const modDir = join(work, 'mods');
  mkdirSync(modDir, { recursive: true });
  const modPath = join(modDir, `report-test${ext}`);
  await buildModule([gameSrc], modPath, {
    folders: [work],
    meta: {
      gameId: 'report-test',
      title: 'Report Test Game',
      consoleId: 'gba',
      consoleName: 'Game Boy Advance',
      screenWidth: 240,
      screenHeight: 160,
      frameTicks: 1,
      frameClock: 60,
      soundRate: 48000,
      hasTouch: false,
      usesDisc: false,
      buttons: ['A', 'B'],
      copies: [],
      extras: [],
    },
  });

  let useTurnstile = false;
  let serverHits = 0;
  let reportPosts = 0;
  // the built page a launcher's report is sent from (src/pages/report.astro), as far as the Worker is concerned
  const ASSETS = { fetch: async () => new Response('<!doctype html><body><h1>Report a problem</h1></body>', { headers: { 'Content-Type': 'text/html' } }) };
  let serverOrigin = '';
  const server = createServer(async (req, res) => {
    serverHits++;
    if (req.method === 'POST' && req.url === '/api/reports') reportPosts++;
    const chunks = [];
    for await (const ch of req) chunks.push(ch);
    const body = Buffer.concat(chunks);
    const hdrs = new Headers();
    for (const [k, v] of Object.entries(req.headers)) {
      if (v !== undefined) hdrs.set(k, Array.isArray(v) ? v.join(', ') : v);
    }
    const wreq = new Request(`${serverOrigin}${req.url}`, {
      method: req.method,
      headers: hdrs,
      body: req.method === 'GET' || req.method === 'HEAD' ? undefined : body,
    });
    const env = {
      DB,
      ASSETS,
      REPORTS_KEY: 'test-report-key-0123456789abcdef',
      ...(useTurnstile ? { TURNSTILE_SITEKEY: '1x00000000000000000000AA' } : { REPORTS_UNCHECKED: 'on this computer' }),
    };
    const wres = await worker.fetch(wreq, env);
    res.statusCode = wres.status;
    wres.headers.forEach((v, k) => res.setHeader(k, v));
    res.end(Buffer.from(await wres.arrayBuffer()));
  });

  await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve));
  const { port } = server.address();
  serverOrigin = `http://127.0.0.1:${port}`;

  const runAsync = (bin, args, opts = {}) => new Promise((resolve) => {
    const child = spawn(bin, args, { stdio: ['ignore', 'pipe', 'pipe'], ...opts });
    let stdout = '';
    let stderr = '';
    child.stdout.on('data', (c) => { stdout += c.toString(); });
    child.stderr.on('data', (c) => { stderr += c.toString(); });
    child.on('close', (code) => resolve({ status: code, stdout, stderr }));
  });

  try {
    if (sdl3Flags()) {
      const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
      const envDummy = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };

      const prof = join(work, 'prof');
      mkdirSync(join(prof, 'saves'), { recursive: true });
      const initialSaveBytes = Buffer.from('PRE_SESSION_EXACT_SAVE_0123456789');
      const saveFile = join(prof, 'saves', 'report-test.sav');
      writeFileSync(saveFile, initialSaveBytes);

      const btnScript = join(work, 'buttons.txt');
      const btnLines = [];
      for (let f = 0; f < 360; f++) {
        const mask = f >= 30 && f < 90 ? 1 : (f >= 120 && f < 150 ? 2 : 0);
        btnLines.push(String(mask));
      }
      writeFileSync(btnScript, `${btnLines.join('\n')}\n`);

      // 1. Local --save-report writes replayable files with ZERO HTTP calls and preserves pre-session save
      const localOut = join(work, 'saved-locally', 'my-visit.json');
      const hitsBeforeLocal = serverHits;
      const localRes = await runAsync(launcher, [
        modPath, '--allow-unsigned', '--headless', '--profile', prof, '--server-url', serverOrigin,
        '--buttons', btnScript, '--frames', '360', '--start-point', 'zone=1',
        '--save-report', 'looked', localOut,
      ], { env: envDummy });
      assert.equal(localRes.status, 0, localRes.stderr || localRes.stdout);
      assert.equal(serverHits, hitsBeforeLocal, 'local save must make zero network requests');
      assert.equal(readFileSync(saveFile).toString(), 'POST_START_OVERWRITE', 'game overwrote its save after start');
      const rec = readRecording(localOut);
      assert.equal(rec.frames, 360);
      assert.equal(rec.start, 'zone=1');
      assert.deepEqual(rec.held, [[0, []], [30, ['A']], [90, []], [120, ['B']], [150, []]]);
      assert.equal(rec.saves['report-test.save'], 'my-visit.report-test.save.sav');
      const sideSav = join(work, 'saved-locally', rec.saves['report-test.save']);
      assert.deepEqual(readFileSync(sideSav), initialSaveBytes, 'local report captured exact pre-session .sav');

      // 2. Explicit --send-report posts to bundled Worker and round-trips via recordingOf() + unpackSave()
      writeFileSync(saveFile, initialSaveBytes);
      const sendRes = await runAsync(launcher, [
        modPath, '--allow-unsigned', '--headless', '--profile', prof, '--server-url', serverOrigin,
        '--buttons', btnScript, '--frames', '360', '--start-point', 'zone=1',
        '--send-report', 'sounded',
      ], { env: envDummy });
      assert.equal(sendRes.status, 0, sendRes.stderr || sendRes.stdout);
      assert.match(sendRes.stdout, /^report_sent=0 /m);
      assert.ok(existsSync(join(prof, 'reports')), 'profile/reports directory created');
      assert.ok(readdirSync(join(prof, 'reports')).some((f) => f.endsWith('.json')), 'local copy kept beside send');

      const fetchRes = await fetch(`${serverOrigin}/api/reports`, {
        headers: { Authorization: 'Bearer test-report-key-0123456789abcdef' },
      });
      assert.equal(fetchRes.status, 200);
      const { reports } = await fetchRes.json();
      assert.equal(reports.length, 1);
      const row = reports[0];
      const wireCheck = readReport({
        game: row.game,
        reason: row.reason,
        start: row.start,
        keptSave: row.kept_save === 1,
        saves: row.saves,
        frames: row.frames,
        buttons: String(row.buttons).split(' ').filter(Boolean),
        held: row.held,
      });
      assert.equal(typeof wireCheck, 'object', `readReport error: ${wireCheck}`);
      const converted = recordingOf(row);
      assert.ok(converted);
      assert.equal(converted.version, 'report-test/c');
      assert.deepEqual(converted.recording.held, [[0, []], [30, ['A']], [90, []], [120, ['B']], [150, []]]);
      assert.equal(converted.saves.length, 1);
      assert.deepEqual(Buffer.from(await unpackSave(converted.saves[0].packed)), initialSaveBytes);

      // 3. Turnstile-gated server saves locally without posting or bypassing Turnstile
      useTurnstile = true;
      const postsBeforeTurnstile = reportPosts;
      writeFileSync(saveFile, initialSaveBytes);
      const gatedRes = await runAsync(launcher, [
        modPath, '--allow-unsigned', '--headless', '--profile', prof, '--server-url', serverOrigin,
        '--buttons', btnScript, '--frames', '360', '--send-report', 'stopped',
      ], { env: envDummy });
      assert.notEqual(gatedRes.status, 0);
      assert.equal(reportPosts, postsBeforeTurnstile, 'must not POST when Turnstile sitekey is required');
      assert.match(gatedRes.stdout, /^report_sent=3 /m, 'reported NEEDS_BROWSER cleanly');

      // 3b. A signed-in player's report goes with their sign-in in place of the check, to the server it was made for
      const token = `dpa_${'r'.repeat(43)}`, now = Date.now();
      sqlite.prepare('INSERT INTO players (id, name, name_key, public, created) VALUES (?, ?, ?, 0, ?)').run('p_reporter', 'reporter', 'reporter', now);
      sqlite.prepare('INSERT INTO app_tokens (id, hash, player, label, created, used, expires) VALUES (?, ?, ?, ?, ?, NULL, ?)')
        .run('t_reporter', createHash('sha256').update(token).digest('base64url'), 'p_reporter', 'Test', now, now + 86_400_000);
      const signedIn = (server) => writeFileSync(join(prof, 'auth.tsv'), `dp-auth-v1\nserver_url\t${server}\nplayer_name\treporter\ntoken\t${token}\n`);
      const sendWith = async (reason, args = ['--headless'], opts = {}) => {
        writeFileSync(saveFile, initialSaveBytes);
        return runAsync(launcher, [modPath, '--allow-unsigned', ...args, '--profile', prof, '--server-url', serverOrigin,
          '--buttons', btnScript, '--frames', '310', '--send-report', reason], { env: { ...envDummy, ...opts.env } });
      };
      const kept = () => sqlite.prepare('SELECT reason, sender FROM reports ORDER BY created').all();
      signedIn(serverOrigin);
      const signedRes = await sendWith('looked');
      assert.equal(signedRes.status, 0, signedRes.stderr || signedRes.stdout);
      assert.match(signedRes.stdout, /^report_sent=0 /m);
      assert.equal(kept().length, 2, 'the signed-in report was kept');
      assert.ok(!JSON.stringify(kept()).includes('p_reporter'), 'with nothing of who sent it');
      signedIn('https://dreamports.net');
      const postsElsewhere = reportPosts;
      assert.match((await sendWith('looked')).stdout, /^report_sent=3 /m, 'a sign-in to another server stays at home');
      assert.equal(reportPosts, postsElsewhere);
      signedIn(serverOrigin);
      sqlite.prepare('DELETE FROM app_tokens').run();
      assert.match((await sendWith('looked')).stdout, /^report_sent=3 /m, 'one the site no longer takes leaves the report for the browser');
      assert.equal(kept().length, 2);
      rmSync(join(prof, 'auth.tsv'));

      // 3c. Without one, the player's browser is opened on a page here that hands the report to the site's own, which
      // sends it. The browser is a stand-in, found where Linux looks for the player's
      if (process.platform === 'linux') {
        const bin = join(work, 'bin'), opened = join(work, 'opened');
        mkdirSync(bin, { recursive: true });
        writeFileSync(join(bin, 'xdg-open'), '#!/bin/sh\nprintf %s "$1" > "$OPENED.new" && mv "$OPENED.new" "$OPENED"\n', { mode: 0o755 });
        const running = sendWith('stopped', [], { env: { PATH: `${bin}:${process.env.PATH}`, OPENED: opened } });
        for (let i = 0; i < 600 && !existsSync(opened); i++) await new Promise((r) => setTimeout(r, 50));
        const pageUrl = readFileSync(opened, 'utf8');
        assert.match(pageUrl, /^http:\/\/127\.0\.0\.1:\d+\/[\w-]{22}$/);
        const page = await fetch(pageUrl);
        assert.equal(page.headers.get('referrer-policy'), 'strict-origin', 'no-referrer would hide the page from the site');
        const html = await page.text(), taken = Date.now();
        const browserRes = await running;
        assert.ok(Date.now() - taken < 3000, 'a launcher that closes only waits for a browser that has not come yet');
        assert.equal(browserRes.status, 0, browserRes.stderr || browserRes.stdout);
        assert.match(browserRes.stdout, /^report_sent=6 /m);
        const field = /<form method="post" action="([^"]+)"><input type="hidden" name="report" value="([^"]+)">/.exec(html);
        assert.equal(field?.[1], `${serverOrigin}/report/`);
        const report = JSON.parse(field[2].replaceAll('&quot;', '"').replaceAll('&amp;', '&'));
        assert.equal(readReport(report).reason, 'stopped');
        const handOver = (from, value = JSON.stringify(report)) => fetch(field[1], { method: 'POST', headers: { Origin: from }, body: new URLSearchParams({ report: value }) });
        const sitePage = await handOver(new URL(pageUrl).origin);
        assert.equal(sitePage.status, 200);
        assert.equal(sitePage.headers.get('cache-control'), 'no-store');
        const inPage = JSON.parse(/<script type="application\/json" id="dp-report">(.*?)<\/script><\/body>/.exec(await sitePage.text())[1]);
        assert.deepEqual(inPage, { report: readReport(report) });
        const evilPage = await handOver('https://evil.example');
        assert.equal(evilPage.status, 403);
        assert.ok(!(await evilPage.text()).includes('"held"'), 'another site has nobody send a report of its making');
        assert.equal(kept().length, 2, 'and the page alone keeps nothing');
      }

      // 4. Cross-origin POST /api/reports still blocked (403)
      const evilPost = await fetch(`${serverOrigin}/api/reports`, {
        method: 'POST',
        headers: { Origin: 'https://evil.example', 'Content-Type': 'application/json' },
        body: JSON.stringify({ report: wireCheck, token: '' }),
      });
      assert.equal(evilPost.status, 403);

      // 5. Headless catalog -> play -> return -> open Report UI -> select reason -> theme -> dump pixels
      const repDump = join(work, 'report-ui.bin');
      const uiRes = await runAsync(launcher, [
        '--allow-unsigned', '--headless', '--profile', prof, '--modules-dir', modDir,
        '--frames', '320', '--dump-report', repDump, '--ui-keys', 'APFDAMBBB',
      ], { env: envDummy });
      assert.equal(uiRes.status, 0, uiRes.stderr || uiRes.stdout);
      assert.ok(existsSync(repDump) && statSync(repDump).size >= 8 + 640 * 400 * 4, 'dumped Report UI 640x400 frame');
    }
  } finally {
    server.close();
    rmSync(work, { recursive: true, force: true });
  }
});

test('in-memory asset viewer decodes ROM and ISO facts, pictures, and sounds without writing to disk', async () => {
  const work = join(LOCAL, 'tmp', `launcher-viewer-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const testBin = join(work, process.platform === 'win32' ? 'test_viewer.exe' : 'test_viewer');
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];
    const libs = [
      '-lm',
      ...(process.platform === 'linux' ? ['-ldl'] : []),
      ...(process.platform === 'win32' ? ['-lbcrypt'] : []),
    ];
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      ...stackFlag,
      '-I', LAUNCHER_DIR,
      '-o', testBin,
      join(LAUNCHER_DIR, 'test_viewer.c'),
      join(LAUNCHER_DIR, 'viewer.c'),
      join(LAUNCHER_DIR, 'viewer_ui.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      ...libs,
    ]);
    const unitDir = join(work, 'unit');
    mkdirSync(unitDir, { recursive: true });
    const unitRes = spawnSync(testBin, [unitDir], { encoding: 'utf8' });
    assert.equal(unitRes.status, 0, unitRes.stderr || unitRes.stdout);
    assert.ok(unitRes.stdout.includes('viewer tests passed'), unitRes.stdout);

    if (!sdl3Flags()) return;

    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    const shared = process.platform === 'win32'
      ? ['-shared']
      : process.platform === 'darwin'
        ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden']
        : ['-shared', '-fPIC', '-fvisibility=hidden'];

    // Create synthetic 64 KiB GBA ROM with valid header and hash.
    const romBytes = Buffer.alloc(0x10000);
    Buffer.from([0x2E, 0x00, 0x00, 0xEA]).copy(romBytes, 0);
    Buffer.from('VIEWERGBA\0\0\0', 'ascii').copy(romBytes, 0xA0);
    Buffer.from('AVWE', 'ascii').copy(romBytes, 0xAC);
    Buffer.from('01', 'ascii').copy(romBytes, 0xB0);
    romBytes[0xB2] = 0x96;
    let sum = 0;
    for (let i = 0xA0; i <= 0xBC; i++) sum -= romBytes[i];
    romBytes[0xBD] = (sum - 0x19) & 0xFF;
    for (let i = 0; i < 16; i++) {
      const col = ((i * 2) & 31) | (((31 - i) & 31) << 5) | (((i + 4) & 31) << 10);
      romBytes.writeUInt16LE(col, 0x2000 + i * 2);
    }
    for (let i = 0x400; i < 0x1400; i++) romBytes[i] = (i * 29) ^ 0x3C;

    const romPath = join(work, 'viewer-sample.gba');
    writeFileSync(romPath, romBytes);
    const romSha1 = createHash('sha1').update(romBytes).digest('hex');

    const modDir = join(work, 'modules');
    mkdirSync(modDir, { recursive: true });
    const modSrc = join(work, 'viewer_mod.c');
    const modPath = join(modDir, `viewer-test${ext}`);
    writeFileSync(modSrc, `
#include "module.h"
#include <stddef.h>
#include <string.h>
static uint32_t frame_buf[240 * 160];
static dp_frame cur_frame = { frame_buf, 240, 160, 240 };
static const char *BUTTONS[] = { "A", "B" };
static const dp_copy_version VERSIONS[] = { { "USA", "${romSha1}", "Viewer Sample (USA)", "AVWE", 65536u } };
static const dp_copy_slot COPIES[] = {
  { "main", "Viewer Sample (.gba)", DP_COPY_CARTRIDGE, 1, ".gba", 1024u * 1024u, VERSIONS, 1u }
};
static const dp_module_info INFO = {
  "viewer-test", "Viewer Test Dreamport", "gba", "Game Boy Advance", "direct",
  240, 160, 1, 60, 48000.0, 0, 0, BUTTONS, 2u, COPIES, 1u, NULL, 0u, NULL, 0u
};
static const dp_asset_fact AFACTS[] = { { "Viewer Hook", "Loaded from module" } };
static uint32_t APX[16 * 16];
static dp_asset_picture APICS[] = { { "Module Sprite", APX, 16, 16 } };
static float ASND[256];
static dp_asset_sound ASNDS[] = { { "Module Beep", ASND, ASND, 256u, 22050u } };
static dp_asset_bundle ABUNDLE;
static const dp_module_info *m_info(void) { return &INFO; }
static int m_set_save_path(const char *p) { (void)p; return 1; }
static void m_set_save_notify(dp_save_notify_fn fn, void *ud) { (void)fn; (void)ud; }
static void m_set_unlock_notify(dp_unlock_notify_fn fn, void *ud) { (void)fn; (void)ud; }
static uint32_t m_saves_written(void) { return 0u; }
static uint32_t m_saves_failed(void) { return 0u; }
static void m_set_start_point(const char *w) { (void)w; }
static int m_attach_copy(const char *id, const char *p) { (void)id; (void)p; return 1; }
static int m_copy_attached(const char *id) { (void)id; return 1; }
static int m_extra_available(const char *id) { (void)id; return 0; }
static int m_extra_get(const char *id) { (void)id; return 0; }
static int m_extra_set(const char *id, int en) { (void)id; (void)en; return 0; }
static void m_sound_set_rate(int r, int raw) { (void)r; (void)raw; }
static int m_start(void) { return 1; }
static int m_step(const dp_input *in) { (void)in; return 1; }
static int m_draw(dp_frame *out) { *out = cur_frame; return 1; }
static int m_sound_render(float *l, float *r, int n) {
  memset(l, 0, (size_t)n * sizeof(float));
  memset(r, 0, (size_t)n * sizeof(float));
  return 1;
}
static int m_stopped(void) { return 0; }
static const char *m_last_error(void) { return NULL; }
static void m_clear_error(void) {}
static void m_shutdown(void) {}
static const dp_module_api API = {
  DP_MODULE_ABI_VERSION, sizeof(dp_module_api), m_info,
  m_set_save_path, m_set_save_notify, m_set_unlock_notify, m_saves_written, m_saves_failed,
  m_set_start_point, m_attach_copy, m_copy_attached, m_extra_available, m_extra_get, m_extra_set,
  m_sound_set_rate, m_start, m_step, m_draw, m_sound_render, m_stopped, m_last_error, m_clear_error, m_shutdown
};
DP_MODULE_API int dp_module_describe(uint32_t host, uint32_t *mod, const dp_module_api **api) {
  if (mod) *mod = DP_MODULE_ABI_VERSION;
  if (api) *api = &API;
  return host == DP_MODULE_ABI_VERSION ? 1 : 0;
}
DP_MODULE_API const dp_asset_bundle *dp_module_assets(const char *copy_path) {
  (void)copy_path;
  for (int i = 0; i < 16 * 16; i++) APX[i] = 0xFF4488CCu;
  for (int i = 0; i < 256; i++) ASND[i] = (i & 8) ? 0.25f : -0.25f;
  ABUNDLE.struct_size = sizeof(ABUNDLE);
  ABUNDLE.facts = AFACTS;
  ABUNDLE.fact_count = 1u;
  ABUNDLE.pictures = APICS;
  ABUNDLE.picture_count = 1u;
  ABUNDLE.sounds = ASNDS;
  ABUNDLE.sound_count = 1u;
  return &ABUNDLE;
}
`);
    runCompile(['-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter', '-DDP_MODULE_BUILDING', ...shared, '-I', LAUNCHER_DIR, '-o', modPath, modSrc]);

    const prof = join(work, 'profile');
    mkdirSync(prof, { recursive: true });
    const envDummy = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };

    // 1. Headless --viewer-info works without a window and merges ROM facts + optional dp_module_assets.
    const infoRes = spawnSync(launcher, [
      modPath, romPath, '--allow-unsigned', '--profile', prof, '--no-remember', '--viewer-info',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(infoRes.status, 0, infoRes.stderr || infoRes.stdout);
    assert.match(infoRes.stdout, /Copy ready: yes/);
    assert.match(infoRes.stdout, /Format: rom/);
    assert.match(infoRes.stdout, /Internal title: VIEWERGBA/);
    assert.match(infoRes.stdout, /Viewer Hook: Loaded from module/);
    assert.match(infoRes.stdout, /Module Sprite \(16x16\)/);
    assert.match(infoRes.stdout, /Tiles & pixels \(128x128\)/);
    assert.match(infoRes.stdout, /Module Beep \(22050 Hz, 256 samples\)/);

    // 2. Headless --viewer renders distinct frames across parts, zoom, page, theme, and sound toggle, writing zero extracted assets.
    const beforeFiles = readdirSync(work).sort();
    const vDump = join(work, 'viewer-ui.bin');
    const vRes = spawnSync(launcher, [
      modPath, romPath, '--allow-unsigned', '--headless', '--profile', prof, '--no-remember',
      '--viewer', '--dump-viewer', vDump, '--ui-keys', 'EEZ]EMPB',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(vRes.status, 0, vRes.stderr || vRes.stdout);
    assert.ok(existsSync(vDump));
    const buf = readFileSync(vDump);
    const frameBytes = 8 + 640 * 400 * 4;
    const frameCount = Math.floor(buf.length / frameBytes);
    assert.ok(frameCount >= 5, `expected multiple rendered viewer frames, got ${frameCount}`);
    const frame0 = buf.subarray(0, frameBytes);
    const frameLast = buf.subarray((frameCount - 1) * frameBytes, frameCount * frameBytes);
    assert.equal(frame0.readUInt32LE(0), 640);
    assert.equal(frame0.readUInt32LE(4), 400);
    assert.notDeepEqual(frame0, frameLast, 'viewer frames updated across navigation and theme switch');

    // Only the explicit --dump-viewer binary may be added inside work.
    const afterFiles = readdirSync(work).filter((f) => f !== 'viewer-ui.bin').sort();
    assert.deepEqual(afterFiles, beforeFiles, 'viewer did not write any extracted images or audio to disk');

    // 3. Missing-copy state renders cleanly in viewer mode too.
    const missingDump = join(work, 'viewer-missing.bin');
    const mRes = spawnSync(launcher, [
      modPath, '--allow-unsigned', '--headless', '--profile', prof, '--no-remember',
      '--viewer', '--dump-viewer', missingDump, '--ui-keys', 'B',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(mRes.status, 0, mRes.stderr || mRes.stdout);
    assert.ok(existsSync(missingDump) && statSync(missingDump).size >= frameBytes, 'missing-copy viewer rendered');

    // 4. Catalog -> V opens Asset Viewer -> E switches part -> B returns cleanly.
    const catViewerDump = join(work, 'catalog-viewer.bin');
    const catRes = spawnSync(launcher, [
      '--allow-unsigned', '--headless', '--profile', prof, '--modules-dir', modDir,
      '--dump-viewer', catViewerDump, '--ui-keys', 'AVEBBBB',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(catRes.status, 0, catRes.stderr || catRes.stdout);
    assert.ok(existsSync(catViewerDump) && statSync(catViewerDump).size >= frameBytes, 'catalog opened Asset Viewer via V');
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('launcher look: PNG decoder, La Plata dolphin mark, cards, clips, search, look settings, and Forget my choices', () => {
  const work = join(LOCAL, 'tmp', `launcher-look-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const testBin = join(work, process.platform === 'win32' ? 'test_look.exe' : 'test_look');
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];
    const dlLibs = process.platform === 'linux' ? ['-ldl'] : [];
    const libs = [...dlLibs, '-lm', ...(process.platform === 'win32' ? ['-lbcrypt'] : [])];
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      ...stackFlag,
      '-I', LAUNCHER_DIR,
      '-o', testBin,
      join(LAUNCHER_DIR, 'test_look.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'catalog.c'),
      join(LAUNCHER_DIR, 'catalog_ui.c'),
      join(LAUNCHER_DIR, 'video.c'),
      join(LAUNCHER_DIR, 'h264.c'),
      join(LAUNCHER_DIR, 'labels_bg.c'),
      join(LAUNCHER_DIR, 'label_scenes.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'settings_ui.c'),
      join(LAUNCHER_DIR, 'loader.c'),
      join(LAUNCHER_DIR, 'verify.c'),
      join(LAUNCHER_DIR, 'ed25519.c'),
      join(LAUNCHER_DIR, 'profile.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'achievements.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      ...libs,
    ]);

    const sharePng = join(REPO, 'public', 'media', 'sonic-advance-dreamport-share.png');
    const altPng = join(REPO, 'public', 'media', 'sonic-advance-2-dreamport-share.png');
    const mediaTmp = join(work, 'media');
    const clipDir = join(mediaTmp, 'sonic-advance-clip');
    mkdirSync(clipDir, { recursive: true });
    writeFileSync(join(clipDir, '000.png'), readFileSync(sharePng));
    writeFileSync(join(clipDir, '001.png'), readFileSync(altPng));

    const unitRes = spawnSync(testBin, [sharePng, mediaTmp], { encoding: 'utf8' });
    assert.equal(unitRes.status, 0, unitRes.stderr || unitRes.stdout);
    assert.ok(unitRes.stdout.includes('look tests passed'), unitRes.stdout);

    if (!sdl3Flags()) return;

    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    const envDummy = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };
    const modDir = join(work, 'modules');
    const entriesDir = join(work, 'games');
    const prof = join(work, 'profile');
    mkdirSync(modDir, { recursive: true });
    mkdirSync(join(entriesDir, 'sonic-advance'), { recursive: true });
    mkdirSync(join(entriesDir, 'early-test'), { recursive: true });
    mkdirSync(join(prof, 'saves'), { recursive: true });

    const rom = Buffer.from([0x11, 0x22, 0x33, 0x44]);
    const sha = createHash('sha1').update(rom).digest('hex');
    const shared = process.platform === 'win32'
      ? ['-shared']
      : process.platform === 'darwin'
        ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden']
        : ['-shared', '-fPIC', '-fvisibility=hidden'];
    const srcA = join(work, 'look_sonic.c');
    const modA = join(modDir, `look-sonic${ext}`);
    writeFileSync(srcA, `
      #include "module.h"
      #include <string.h>
      static uint32_t g_fb[64 * 48];
      static dp_frame g_cur = { g_fb, 64, 48, 64 };
      static const char *BTNS[] = { "A", "B" };
      static const dp_copy_version VERS[] = {{ "usa", "${sha}", "Sonic Advance", "ASOE", 4u }};
      static const dp_copy_slot SLOTS[] = {{ "main", "Game (.gba)", DP_COPY_CARTRIDGE, 1, ".gba", 64u, VERS, 1u }};
      static const dp_module_info INFO = {
        "sonic-advance", "Sonic Advance", "gba", "Game Boy Advance", "direct",
        64, 48, 1, 60, 44100.0, 0, 0, BTNS, 2u, SLOTS, 1u, NULL, 0u, NULL, 0u
      };
      static const dp_module_info *fn_info(void) { return &INFO; }
      static int fn_save_path(const char *p) { (void)p; return 1; }
      static void fn_save_notify(dp_save_notify_fn f, void *u) { (void)f; (void)u; }
      static void fn_unlock_notify(dp_unlock_notify_fn f, void *u) { (void)f; (void)u; }
      static uint32_t fn_saves_w(void) { return 0u; }
      static uint32_t fn_saves_f(void) { return 0u; }
      static void fn_sp(const char *w) { (void)w; }
      static int fn_attach(const char *s, const char *p) { (void)s; (void)p; return 1; }
      static int fn_attached(const char *s) { (void)s; return 1; }
      static int fn_ex_avail(const char *s) { (void)s; return 0; }
      static int fn_ex_get(const char *s) { (void)s; return 0; }
      static int fn_ex_set(const char *s, int e) { (void)s; (void)e; return 0; }
      static void fn_rate(int r, int raw) { (void)r; (void)raw; }
      static int fn_start(void) { return 1; }
      static int fn_step(const dp_input *in) { (void)in; return 1; }
      static int fn_draw(dp_frame *out) { *out = g_cur; return 1; }
      static int fn_snd(float *l, float *r, int n) { memset(l, 0, (size_t)n * 4u); memset(r, 0, (size_t)n * 4u); return 1; }
      static int fn_stop(void) { return 0; }
      static const char *fn_err(void) { return NULL; }
      static void fn_clr(void) {}
      static void fn_shut(void) {}
      static const dp_module_api API = {
        DP_MODULE_ABI_VERSION, sizeof(dp_module_api), fn_info,
        fn_save_path, fn_save_notify, fn_unlock_notify, fn_saves_w, fn_saves_f,
        fn_sp, fn_attach, fn_attached, fn_ex_avail, fn_ex_get, fn_ex_set,
        fn_rate, fn_start, fn_step, fn_draw, fn_snd, fn_stop, fn_err, fn_clr, fn_shut
      };
      DP_MODULE_API int dp_module_describe(uint32_t host, uint32_t *mod, const dp_module_api **api) {
        if (mod) *mod = DP_MODULE_ABI_VERSION;
        if (api) *api = &API;
        return host == DP_MODULE_ABI_VERSION ? 1 : 0;
      }
    `);
    runCompile(['-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter', '-DDP_MODULE_BUILDING', ...shared, '-I', LAUNCHER_DIR, '-o', modA, srcA]);

    writeFileSync(join(entriesDir, 'sonic-advance', 'entry.md'),
      '---\ntitle: Sonic Advance\nplatform: Game Boy Advance\nglow: "#3076e0"\n---\n');
    writeFileSync(join(prof, 'saves', 'sonic-advance.sav'), Buffer.from([0xAA, 0xBB, 0xCC, 0xDD]));
    writeFileSync(join(prof, 'achievements.jsonl'),
      JSON.stringify({ game: 'sonic-advance', id: 'cleared', timestamp: 1770000100000 }) + '\n');

    // 1. Headless catalog with real share PNG renders 640x400 Light/Dark + Inspect frames cleanly.
    const catDump = join(work, 'cat-look.bin');
    const catRes = spawnSync(launcher, [
      '--allow-unsigned', '--headless', '--profile', prof, '--modules-dir', modDir, '--entries-dir', entriesDir,
      '--media-dir', join(REPO, 'public', 'media'), '--system-theme', 'light',
      '--dump-catalog', catDump, '--ui-keys', 'M/BTABB',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(catRes.status, 0, catRes.stderr || catRes.stdout);
    const frameBytes = 8 + 640 * 400 * 4;
    const catBuf = readFileSync(catDump);
    assert.ok(catBuf.length >= 3 * frameBytes, 'rendered multiple 640x400 catalog look frames');
    assert.notDeepEqual(catBuf.subarray(0, frameBytes), catBuf.subarray(frameBytes, 2 * frameBytes),
      'theme/mode switch changes rendered catalog frame');

    // 2. Settings screen toggles look choices (rows 0..6) cleanly and persists them to settings.tsv.
    const setDump = join(work, 'set-look.bin');
    const setRes = spawnSync(launcher, [
      '--headless', '--settings', '--profile', prof,
      '--dump-settings', setDump, '--ui-keys', 'ADADADADADADAB',
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(setRes.status, 0, setRes.stderr || setRes.stdout);
    assert.ok(statSync(setDump).size >= 6 * frameBytes, 'rendered settings look frames');
    const setTsv1 = readFileSync(join(prof, 'settings.tsv'), 'utf8');
    assert.match(setTsv1, /\nmenu_sounds\t1\n|\bmenu_sounds\t1\n/);
    assert.match(setTsv1, /\bmotion\tcalm\n/);
    assert.match(setTsv1, /\bearly_dreamports\t1\n/);
    assert.match(setTsv1, /\btransition\tpower\n/);
    assert.match(setTsv1, /\blogo_pose\tjump\n/);
    assert.match(setTsv1, /\blogo_colour\tsoft\n/);

    // 3. Forget my choices (after the 13 settings) resets look choices to defaults while preserving saves and trophies.
    const forgetRes = spawnSync(launcher, [
      '--headless', '--settings', '--profile', prof,
      '--ui-keys', `${'D'.repeat(13)}AB`,
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(forgetRes.status, 0, forgetRes.stderr || forgetRes.stdout);
    const setTsv2 = readFileSync(join(prof, 'settings.tsv'), 'utf8');
    assert.match(setTsv2, /\btheme\tsystem\n/);
    assert.match(setTsv2, /\bmenu_sounds\t0\n/);
    assert.match(setTsv2, /\bmotion\tfull\n/);
    assert.match(setTsv2, /\bearly_dreamports\t0\n/);
    assert.match(setTsv2, /\btransition\tpixels\n/);
    assert.match(setTsv2, /\blogo_pose\tleap\n/);
    assert.match(setTsv2, /\blogo_colour\tdeep\n/);
    assert.deepEqual(readFileSync(join(prof, 'saves', 'sonic-advance.sav')), Buffer.from([0xAA, 0xBB, 0xCC, 0xDD]));
    assert.match(readFileSync(join(prof, 'achievements.jsonl'), 'utf8'), /cleared/);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('Ed25519 signing enforces pre-load module verification, refuses poisoned constructors, and downloads signed releases without an account', async () => {
  const work = join(LOCAL, 'tmp', `launcher-signed-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  let server = null;
  try {
    const targetTriple = process.platform === 'win32'
      ? (process.arch === 'arm64' ? 'windows-arm64' : 'windows-x64')
      : process.platform === 'darwin'
        ? (process.arch === 'arm64' ? 'macos-arm64' : 'macos-x64')
        : (process.arch === 'arm64' ? 'linux-arm64' : 'linux-x64');
    const shared = process.platform === 'win32'
      ? ['-shared']
      : process.platform === 'darwin'
        ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden']
        : ['-shared', '-fPIC', '-fvisibility=hidden'];
    const signTool = join(LAUNCHER_DIR, 'sign.mjs');

    // 1. Offline signing tool rejects private key paths inside REPO outside .dreamports/tmp/
    const badKeyDir = join(REPO, 'launcher', `bad-key-test-${process.pid}`);
    const badKeygen = spawnSync(process.execPath, [signTool, '--keygen', badKeyDir], { encoding: 'utf8' });
    assert.notEqual(badKeygen.status, 0, 'sign.mjs must refuse keygen inside repository source tree');
    assert.equal(existsSync(badKeyDir), false, 'refused keygen must not create repo directory');

    // Generate ephemeral test signing keys inside .dreamports/tmp/
    const keyDir = join(work, 'keys');
    const keygenRes = spawnSync(process.execPath, [signTool, '--keygen', keyDir], { encoding: 'utf8' });
    assert.equal(keygenRes.status, 0, keygenRes.stderr || keygenRes.stdout);
    const privKeyPath = join(keyDir, 'dreamports-release.key');
    const pubKeyHex = readFileSync(join(keyDir, 'dreamports-release.pub'), 'utf8').trim();
    assert.match(pubKeyHex, /^[0-9a-f]{64}$/);
    if (process.platform !== 'win32') {
      assert.equal(statSync(privKeyPath).mode & 0o777, 0o600, 'private key file permissions locked to 0600');
    }

    // 2. Build a real runnable module + sign both module and manifest for local server + test_downloads
    const releaseAssetsDir = join(work, 'release-assets');
    const releaseSub = join(work, 'unit-signed');
    mkdirSync(releaseAssetsDir, { recursive: true });
    mkdirSync(releaseSub, { recursive: true });

    const gameSrc = join(work, 'signed_game.c');
    writeFileSync(gameSrc, `
#include "module.h"
#include <stdint.h>
#include <string.h>
static uint32_t fb[64 * 48];
static dp_frame cur = { fb, 64, 48, 64 };
static const char *BTNS[] = { "A", "B" };
static const dp_module_info INFO = {
  "signed-demo", "Signed Demo Game", "gba", "Game Boy Advance", "direct",
  64, 48, 1, 60, 44100.0, 0, 0, BTNS, 2u, NULL, 0u, NULL, 0u, NULL, 0u
};
static const dp_module_info *fn_info(void) { return &INFO; }
static int fn_save_path(const char *p) { (void)p; return 1; }
static void fn_save_notify(dp_save_notify_fn f, void *u) { (void)f; (void)u; }
static void fn_unlock_notify(dp_unlock_notify_fn f, void *u) { (void)f; (void)u; }
static uint32_t fn_saves_w(void) { return 0u; }
static uint32_t fn_saves_f(void) { return 0u; }
static void fn_sp(const char *w) { (void)w; }
static int fn_attach(const char *s, const char *p) { (void)s; (void)p; return 1; }
static int fn_attached(const char *s) { (void)s; return 1; }
static int fn_ex_avail(const char *s) { (void)s; return 0; }
static int fn_ex_get(const char *s) { (void)s; return 0; }
static int fn_ex_set(const char *s, int e) { (void)s; (void)e; return 0; }
static void fn_rate(int r, int raw) { (void)r; (void)raw; }
static int fn_start(void) { return 1; }
static int fn_step(const dp_input *in) { (void)in; return 1; }
static int fn_draw(dp_frame *out) {
  for (int i = 0; i < 64 * 48; i++) fb[i] = 0xFF22AA44u;
  *out = cur;
  return 1;
}
static int fn_snd(float *l, float *r, int n) {
  memset(l, 0, (size_t)n * sizeof(float));
  memset(r, 0, (size_t)n * sizeof(float));
  return 1;
}
static int fn_stop(void) { return 0; }
static const char *fn_err(void) { return NULL; }
static void fn_clr(void) {}
static void fn_shut(void) {}
static const dp_module_api API = {
  DP_MODULE_ABI_VERSION, sizeof(dp_module_api), fn_info,
  fn_save_path, fn_save_notify, fn_unlock_notify, fn_saves_w, fn_saves_f,
  fn_sp, fn_attach, fn_attached, fn_ex_avail, fn_ex_get, fn_ex_set,
  fn_rate, fn_start, fn_step, fn_draw, fn_snd, fn_stop, fn_err, fn_clr, fn_shut
};
DP_MODULE_API int dp_module_describe(uint32_t host, uint32_t *mod, const dp_module_api **api) {
  if (mod) *mod = DP_MODULE_ABI_VERSION;
  if (api) *api = &API;
  return host == DP_MODULE_ABI_VERSION ? 1 : 0;
}
`);
    const signedFilename = `signed-demo${ext}`;
    const assetModPath = join(releaseAssetsDir, signedFilename);
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      '-DDP_MODULE_BUILDING', ...shared, '-I', LAUNCHER_DIR, '-o', assetModPath, gameSrc,
    ]);
    const signModRes = spawnSync(process.execPath, [
      signTool, '--module', assetModPath, '--target', targetTriple, '--key', privKeyPath,
    ], { encoding: 'utf8' });
    assert.equal(signModRes.status, 0, signModRes.stderr || signModRes.stdout);

    // Put a copy + sig inside releaseSub so test_downloads can check tampering in `work` with matching basename
    const unitModPath = join(releaseSub, signedFilename);
    writeFileSync(unitModPath, readFileSync(assetModPath));
    writeFileSync(`${unitModPath}.sig`, readFileSync(`${assetModPath}.sig`));

    // Compile and run pure-C test_downloads (zero SDL3)
    const testDownloads = join(work, process.platform === 'win32' ? 'test_downloads.exe' : 'test_downloads');
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];
    const dlNetLibs = launcherNetLibs();
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      ...stackFlag,
      '-I', LAUNCHER_DIR,
      '-o', testDownloads,
      join(LAUNCHER_DIR, 'test_downloads.c'),
      join(LAUNCHER_DIR, 'downloads.c'),
      join(LAUNCHER_DIR, 'downloads_ui.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'verify.c'),
      join(LAUNCHER_DIR, 'ed25519.c'),
      join(LAUNCHER_DIR, 'net.c'),
      join(LAUNCHER_DIR, 'profile.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      '-lm',
      ...dlNetLibs,
    ]);

    // 3. Spin up local loopback release server with 302 redirect (/releases/latest/download/* -> /cdn/assets/*)
    let port = 0;
    let serveTamperedMod = false;
    let serveTamperedLauncher = false;
    const modBytesValid = readFileSync(assetModPath);
    const modSigValid = readFileSync(`${assetModPath}.sig`);
    const exeSuffix = process.platform === 'win32' ? '.exe' : '';
    const buildVerStub = (file, ver) => {
      const src = join(work, `${basename(file)}.c`);
      writeFileSync(src, `
#include <stdio.h>
int main(void) {
  printf("dreamports-launcher ${ver} (${targetTriple})\\n");
  return 0;
}
`);
      runCompile(['-std=c11', '-O2', '-Wall', '-Wextra', '-o', file, src]);
    };
    const launcherNextName = `dreamports-launcher${exeSuffix}`;
    const launcherNextPath = join(releaseAssetsDir, launcherNextName);
    buildVerStub(launcherNextPath, '0.2.0');
    assert.equal(spawnSync(process.execPath, [
      signTool, '--launcher', launcherNextPath, '--target', targetTriple, '--version', '0.2.0', '--key', privKeyPath,
    ], { encoding: 'utf8' }).status, 0);
    const unitLauncherPath = join(releaseSub, launcherNextName);
    writeFileSync(unitLauncherPath, readFileSync(launcherNextPath));
    writeFileSync(`${unitLauncherPath}.sig`, readFileSync(`${launcherNextPath}.sig`));
    let activeLauncherBytes = readFileSync(launcherNextPath);
    let activeLauncherSig = readFileSync(`${launcherNextPath}.sig`);
    let activeManifestBytes = Buffer.alloc(0);
    let activeManifestSig = Buffer.alloc(0);

    // every request the release server gets, to prove a folder is read with the web left alone
    const serverHits = [];
    const RID_REL = 'rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13P';
    const RID_DED = 'rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13Q';
    const RID_FORGED = 'rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13R';
    const NID_DEL = 'z6Mkw2NuWigYpfybBQacYnNvtm9K7DeJau7tiy9FeCL1HmDk';
    const SHA_REL = 'a'.repeat(40);
    const SHA_HEAD = 'b'.repeat(40);
    const SHA_TAG = 'c'.repeat(40);
    const serverHandler = (req, res) => {
      const reqUrl = new URL(req.url, `http://127.0.0.1:${port}`);
      const p = reqUrl.pathname;
      serverHits.push(p);
      // Radicle radicle-httpd v1 API + raw blob routes
      if (p === `/api/v1/repos/${RID_REL}`) {
        res.writeHead(200, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({
          payloads: { 'xyz.radicle.project': { meta: { head: SHA_HEAD } } },
          delegates: [{ id: `did:key:${NID_DEL}`, alias: 'rayzza' }],
          refs: { tags: {}, refs: { 'refs/heads/main': SHA_HEAD } },
        }));
        return;
      }
      if (p === `/api/v1/repos/${RID_REL}/remotes/${NID_DEL}`) {
        res.writeHead(200, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({
          id: NID_DEL,
          heads: { main: SHA_HEAD, releases: SHA_REL, 'v1-releases': SHA_TAG },
        }));
        return;
      }
      if (p === `/api/v1/repos/${RID_DED}`) {
        res.writeHead(200, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({
          payloads: { 'xyz.radicle.project': { meta: { head: SHA_HEAD } } },
          delegates: [`did:key:${NID_DEL}`],
          refs: { tags: {}, refs: {} },
        }));
        return;
      }
      if (p === `/api/v1/repos/${RID_DED}/remotes/${NID_DEL}`) {
        res.writeHead(200, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({ id: NID_DEL, heads: { main: SHA_HEAD } }));
        return;
      }
      if (p === `/api/v1/repos/${RID_FORGED}`) {
        res.writeHead(200, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({
          payloads: { 'xyz.radicle.project': { meta: { head: SHA_HEAD } } },
          delegates: [],
          refs: { tags: { releases: SHA_REL }, refs: {} },
        }));
        return;
      }
      for (const rawBase of [
        `/raw/${RID_REL}/${SHA_REL}`,
        `/raw/${RID_DED}/${SHA_HEAD}`,
        `/raw/${RID_REL}/${SHA_TAG}/dist`,
      ]) {
        if (p === `${rawBase}/modules-manifest.json`) {
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(activeManifestBytes);
          return;
        }
        if (p === `${rawBase}/modules-manifest.json.sig`) {
          res.writeHead(200, { 'Content-Type': 'text/plain' });
          res.end(activeManifestSig);
          return;
        }
        if (p === `${rawBase}/${signedFilename}`) {
          const body = serveTamperedMod
            ? (() => { const b = Buffer.from(modBytesValid); b[Math.floor(b.length / 2)] ^= 0x55; return b; })()
            : modBytesValid;
          res.writeHead(200, { 'Content-Type': 'application/octet-stream' });
          res.end(body);
          return;
        }
        if (p === `${rawBase}/${signedFilename}.sig`) {
          res.writeHead(200, { 'Content-Type': 'text/plain' });
          res.end(modSigValid);
          return;
        }
        if (p === `${rawBase}/${launcherNextName}`) {
          const body = serveTamperedLauncher
            ? (() => { const b = Buffer.from(activeLauncherBytes); b[Math.floor(b.length / 2)] ^= 0x55; return b; })()
            : activeLauncherBytes;
          res.writeHead(200, { 'Content-Type': 'application/octet-stream' });
          res.end(body);
          return;
        }
        if (p === `${rawBase}/${launcherNextName}.sig`) {
          res.writeHead(200, { 'Content-Type': 'text/plain' });
          res.end(activeLauncherSig);
          return;
        }
      }
      if (p === `/raw/${RID_FORGED}/${SHA_REL}/modules-manifest.json`) {
        res.writeHead(200, { 'Content-Type': 'application/json' });
        res.end(activeManifestBytes);
        return;
      }
      if (p === `/raw/${RID_FORGED}/${SHA_REL}/modules-manifest.json.sig`) {
        res.writeHead(200, { 'Content-Type': 'text/plain' });
        res.end(`${'cd'.repeat(64)}\n`);
        return;
      }
      // a copy of the releases kept somewhere else that has the signed list and none of the games' files
      if (p === '/mirror/modules-manifest.json') {
        res.writeHead(200, { 'Content-Type': 'application/json' });
        res.end(activeManifestBytes);
        return;
      }
      if (p === '/mirror/modules-manifest.json.sig') {
        res.writeHead(200, { 'Content-Type': 'text/plain' });
        res.end(activeManifestSig);
        return;
      }
      if (p === '/releases/latest/download/modules-manifest.json') {
        res.writeHead(200, { 'Content-Type': 'application/json' });
        res.end(activeManifestBytes);
        return;
      }
      if (p === '/releases/latest/download/modules-manifest.json.sig') {
        res.writeHead(200, { 'Content-Type': 'text/plain' });
        res.end(activeManifestSig);
        return;
      }
      if (p === `/releases/latest/download/${signedFilename}`) {
        res.writeHead(302, { Location: `/cdn/assets/${signedFilename}` });
        res.end();
        return;
      }
      if (p === `/releases/latest/download/${signedFilename}.sig`) {
        res.writeHead(302, { Location: `/cdn/assets/${signedFilename}.sig` });
        res.end();
        return;
      }
      if (p === `/cdn/assets/${signedFilename}`) {
        const body = serveTamperedMod
          ? (() => { const b = Buffer.from(modBytesValid); b[Math.floor(b.length / 2)] ^= 0x55; return b; })()
          : modBytesValid;
        res.writeHead(200, { 'Content-Type': 'application/octet-stream' });
        res.end(body);
        return;
      }
      if (p === `/cdn/assets/${signedFilename}.sig`) {
        res.writeHead(200, { 'Content-Type': 'text/plain' });
        res.end(modSigValid);
        return;
      }
      if (p === `/releases/latest/download/${launcherNextName}`) {
        res.writeHead(302, { Location: `/cdn/assets/${launcherNextName}` });
        res.end();
        return;
      }
      if (p === `/releases/latest/download/${launcherNextName}.sig`) {
        res.writeHead(302, { Location: `/cdn/assets/${launcherNextName}.sig` });
        res.end();
        return;
      }
      if (p === `/cdn/assets/${launcherNextName}`) {
        const body = serveTamperedLauncher
          ? (() => { const b = Buffer.from(activeLauncherBytes); b[Math.floor(b.length / 2)] ^= 0x55; return b; })()
          : activeLauncherBytes;
        res.writeHead(200, { 'Content-Type': 'application/octet-stream' });
        res.end(body);
        return;
      }
      if (p === `/cdn/assets/${launcherNextName}.sig`) {
        res.writeHead(200, { 'Content-Type': 'text/plain' });
        res.end(activeLauncherSig);
        return;
      }
      res.writeHead(404);
      res.end('not found');
    };
    server = createServer(serverHandler);
    await new Promise((resolveListen, rejectListen) => {
      server.once('error', rejectListen);
      server.listen(0, '127.0.0.1', () => {
        port = server.address().port;
        resolveListen();
      });
    });

    const baseDownloadUrl = `http://127.0.0.1:${port}/releases/latest/download`;
    const signManRes = spawnSync(process.execPath, [
      signTool, '--manifest', releaseAssetsDir, '--base-url', baseDownloadUrl,
      '--target', targetTriple, '--include-launcher', `${targetTriple}:0.2.0:${launcherNextName}`,
      '--key', privKeyPath,
    ], { encoding: 'utf8' });
    assert.equal(signManRes.status, 0, signManRes.stderr || signManRes.stdout);
    activeManifestBytes = readFileSync(join(releaseAssetsDir, 'modules-manifest.json'));
    activeManifestSig = readFileSync(join(releaseAssetsDir, 'modules-manifest.json.sig'));

    // Run C unit + crypto + vector + signature tests (modules + launchers + cross-domain rejection)
    const unitRes = spawnSync(testDownloads, [
      pubKeyHex,
      unitModPath,
      join(releaseAssetsDir, 'modules-manifest.json'),
      join(releaseAssetsDir, 'modules-manifest.json.sig'),
      work,
      unitLauncherPath,
      '0.2.0',
    ], { encoding: 'utf8' });
    assert.equal(unitRes.status, 0, unitRes.stderr || unitRes.stdout);
    assert.ok(unitRes.stdout.includes('downloads tests passed'), unitRes.stdout);

    // 4. Poisoned constructor proof: unsigned & tampered libraries NEVER load or run constructors
    const pwnedPath = join(work, 'pwned.txt');
    const pwnedEsc = pwnedPath.replace(/\\/g, '\\\\');
    const poisonSrc = join(work, 'poison_mod.c');
    const poisonLib = join(work, `poison-demo${ext}`);
    const poisonBody = process.platform === 'win32'
      ? `
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r) {
  (void)h; (void)r;
  if (reason == DLL_PROCESS_ATTACH) {
    FILE *f = fopen("${pwnedEsc}", "wb");
    if (f) { fputs("pwned\\n", f); fclose(f); }
  }
  return TRUE;
}
`
      : `
#include <stdio.h>
__attribute__((constructor)) static void on_load(void) {
  FILE *f = fopen("${pwnedEsc}", "wb");
  if (f) { fputs("pwned\\n", f); fclose(f); }
}
`;
    writeFileSync(poisonSrc, poisonBody);
    runCompile(['-std=c11', '-O2', '-Wall', '-Wextra', ...shared, '-o', poisonLib, poisonSrc]);

    const loader = buildTestLoader(work);
    const loaderUnsigned = spawnSync(loader, ['--inspect', poisonLib], { encoding: 'utf8' });
    assert.notEqual(loaderUnsigned.status, 0, 'test_loader must reject unsigned library by default');
    assert.equal(existsSync(pwnedPath), false, 'poisoned constructor must NOT run for unsigned library via test_loader');

    // Sign poisoned lib, then flip 1 byte in it -> loader must reject BEFORE dlopen/LoadLibrary
    const signPoison = spawnSync(process.execPath, [
      signTool, '--module', poisonLib, '--target', targetTriple, '--key', privKeyPath,
    ], { encoding: 'utf8' });
    assert.equal(signPoison.status, 0, signPoison.stderr || signPoison.stdout);
    const poisonBytes = readFileSync(poisonLib);
    poisonBytes[Math.floor(poisonBytes.length / 2)] ^= 0xFF;
    writeFileSync(poisonLib, poisonBytes);

    const loaderTampered = spawnSync(loader, ['--inspect', poisonLib], { encoding: 'utf8' });
    assert.notEqual(loaderTampered.status, 0, 'test_loader must reject tampered signed library');
    assert.equal(existsSync(pwnedPath), false, 'poisoned constructor must NOT run for tampered library via test_loader');

    if (!sdl3Flags()) return;

    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    const envDummy = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };
    const runAsync = (bin, args) => new Promise((resolveRun) => {
      const child = spawn(bin, args, { env: envDummy });
      let stdout = '';
      let stderr = '';
      child.stdout.on('data', d => { stdout += d; });
      child.stderr.on('data', d => { stderr += d; });
      child.on('close', status => resolveRun({ status, stdout, stderr }));
    });

    // Also prove launcher binary refuses tampered poisoned constructor BEFORE dlopen/LoadLibrary
    const launcherPoison = await runAsync(launcher, [
      poisonLib, '--headless', '--trust-pubkey', pubKeyHex, '--frames', '1',
    ]);
    assert.notEqual(launcherPoison.status, 0, 'launcher must refuse tampered signed library');
    assert.equal(existsSync(pwnedPath), false, 'poisoned constructor must NOT run in launcher');

    // Remove .sig on poisonLib too -> unsigned library refused without --allow-unsigned
    rmSync(`${poisonLib}.sig`, { force: true });
    const launcherUnsigned = await runAsync(launcher, [poisonLib, '--headless', '--frames', '1']);
    assert.notEqual(launcherUnsigned.status, 0, 'launcher must refuse unsigned library without --allow-unsigned');
    assert.equal(existsSync(pwnedPath), false, 'poisoned constructor must NOT run for unsigned library in launcher');

    // 5. Account-free signed download through 302 redirect, then strict signed launch + Get Games UI
    const prof = join(work, 'player-prof');
    mkdirSync(prof, { recursive: true });
    const dlRes = await runAsync(launcher, [
      '--headless', '--profile', prof, '--releases-url', baseDownloadUrl,
      '--trust-pubkey', pubKeyHex, '--install-game', 'signed-demo',
    ]);
    assert.equal(dlRes.status, 0, dlRes.stderr || dlRes.stdout);
    const installedMod = join(prof, 'modules', signedFilename);
    const installedSig = `${installedMod}.sig`;
    assert.equal(existsSync(installedMod), true, 'installed signed module');
    assert.equal(existsSync(installedSig), true, 'installed module signature');
    assert.deepEqual(readFileSync(installedMod), modBytesValid);
    assert.equal(existsSync(join(prof, 'modules', '.staging')), false, 'staging cleaned after install');

    // Run catalog -> Play installed signed game WITHOUT --allow-unsigned!
    const playDump = join(work, 'signed-play.bin');
    const playRes = await runAsync(launcher, [
      '--headless', '--profile', prof, '--trust-pubkey', pubKeyHex,
      '--modules-dir', join(prof, 'modules'), '--frames', '10', '--dump', playDump, '--ui-keys', 'APBB',
    ]);
    assert.equal(playRes.status, 0, playRes.stderr || playRes.stdout);
    const playBuf = readFileSync(playDump);
    assert.equal(playBuf.length, 10 * (8 + 64 * 48 * 4), 'dumped 10 frames of signed game play');
    assert.equal(playBuf.readUInt32LE(8), 0xFF22AA44);

    // Get Games UI headless Light & Dark frame render + theme toggle
    const uiDump = join(work, 'get-games-ui.bin');
    const uiRes = await runAsync(launcher, [
      '--headless', '--get-games', '--profile', prof, '--releases-url', baseDownloadUrl,
      '--trust-pubkey', pubKeyHex, '--system-theme', 'light', '--dump-downloads', uiDump, '--ui-keys', 'MMB',
    ]);
    assert.equal(uiRes.status, 0, uiRes.stderr || uiRes.stdout);
    const uiBuf = readFileSync(uiDump);
    const frameBytes = 8 + 640 * 400 * 4;
    assert.ok(uiBuf.length >= 2 * frameBytes, 'dumped Light and Dark Get Games frames');
    assert.equal(uiBuf.readUInt32LE(0), 640);
    assert.equal(uiBuf.readUInt32LE(4), 400);
    assert.notDeepEqual(uiBuf.subarray(0, frameBytes), uiBuf.subarray(frameBytes, 2 * frameBytes), 'Get Games Light/Dark themes differ');

    // 6. Tamper defense: serve tampered bytes (even with matching sha256 in a re-signed tampered manifest? Wait: check BOTH cases!)
    const profTamper = join(work, 'tamper-prof');
    mkdirSync(profTamper, { recursive: true });
    serveTamperedMod = true;

    // 6a. Tampered module bytes with original manifest & .sig -> rejected on sha256/Ed25519
    const badDl1 = await runAsync(launcher, [
      '--headless', '--profile', profTamper, '--releases-url', baseDownloadUrl,
      '--trust-pubkey', pubKeyHex, '--install-game', 'signed-demo',
    ]);
    assert.notEqual(badDl1.status, 0, 'tampered download bytes must fail install');
    assert.equal(existsSync(join(profTamper, 'modules', signedFilename)), false, 'tampered module must never reach modules/');
    const stage1 = join(profTamper, 'modules', '.staging');
    if (existsSync(stage1)) assert.deepEqual(readdirSync(stage1), []);

    // 6b. Even if manifest JSON carries the tampered module sha256 (signed by a manifest whose Ed25519 still checks out or unverified), module .sig still blocks install!
    const origManifestObj = JSON.parse(activeManifestBytes.toString('utf8'));
    const tamperedBytes = Buffer.from(modBytesValid);
    tamperedBytes[Math.floor(tamperedBytes.length / 2)] ^= 0x55;
    origManifestObj.modules[0].sha256 = createHash('sha256').update(tamperedBytes).digest('hex');
    const manTamperDir = join(work, 'man-tamper');
    mkdirSync(manTamperDir, { recursive: true });
    const fakeManPath = join(manTamperDir, 'modules-manifest.json');
    const fakeManBytes = Buffer.from(`${JSON.stringify(origManifestObj, null, 2)}\n`, 'utf8');
    writeFileSync(fakeManPath, fakeManBytes);
    // Re-sign manifest bytes cleanly in test using ephemeral key, keeping original un-updated module .sig on CDN -> module Ed25519 catches mismatch!
    const modSigBackup = readFileSync(`${assetModPath}.sig`);
    writeFileSync(assetModPath, tamperedBytes);
    // Temporarily sign manifest dir by checking what signManifestDir requires: signManifestDir verifies modules against .sig,
    // so test unauthenticated manifest signing via node:crypto directly with the offline key to prove module Ed25519 blocks even a matching-sha256 manifest!
    const { createPrivateKey, sign: nodeCryptoSign } = await import('node:crypto');
    const manPayload = Buffer.concat([
      Buffer.from('dreamports-manifest-v1\0', 'utf8'),
      createHash('sha512').update(fakeManBytes).digest(),
    ]);
    activeManifestBytes = fakeManBytes;
    activeManifestSig = Buffer.from(`${nodeCryptoSign(null, manPayload, createPrivateKey(readFileSync(privKeyPath, 'utf8'))).toString('hex')}\n`, 'utf8');
    writeFileSync(assetModPath, modBytesValid);
    writeFileSync(`${assetModPath}.sig`, modSigBackup);

    const badDl2 = await runAsync(launcher, [
      '--headless', '--profile', profTamper, '--releases-url', baseDownloadUrl,
      '--trust-pubkey', pubKeyHex, '--install-game', 'signed-demo',
    ]);
    assert.notEqual(badDl2.status, 0, 'module Ed25519 must block install even when manifest sha256 matches tampered bytes');
    assert.equal(existsSync(join(profTamper, 'modules', signedFilename)), false, 'tampered module must never reach modules/');
    const stage2 = join(profTamper, 'modules', '.staging');
    if (existsSync(stage2)) assert.deepEqual(readdirSync(stage2), []);

    // 7. Any source will do (#2354). The release server serves the true files again from here on.
    serveTamperedMod = false;
    activeManifestBytes = readFileSync(join(releaseAssetsDir, 'modules-manifest.json'));
    activeManifestSig = readFileSync(join(releaseAssetsDir, 'modules-manifest.json.sig'));
    const install = (profDir, ...sources) => runAsync(launcher, [
      '--headless', '--profile', profDir, ...sources.flatMap(src => ['--source', src]),
      '--trust-pubkey', pubKeyHex, '--install-game', 'signed-demo',
    ]);
    const installed = profDir => existsSync(join(profDir, 'modules', signedFilename))
      && readFileSync(join(profDir, 'modules', signedFilename)).equals(modBytesValid);

    // 7a. A plain folder holding a release's files is a source, and the web is never asked for anything: the
    // signed list inside it names the server's addresses, and none of them is read.
    const profFolder = join(work, 'folder-prof');
    mkdirSync(profFolder, { recursive: true });
    serverHits.length = 0;
    const fromFolder = await install(profFolder, releaseAssetsDir);
    assert.equal(fromFolder.status, 0, fromFolder.stderr || fromFolder.stdout);
    assert.ok(installed(profFolder), 'installed from a folder');
    assert.ok(fromFolder.stdout.includes(`from ${releaseAssetsDir}`), fromFolder.stdout);
    assert.deepEqual(serverHits, [], 'a folder is read with the web left alone');

    // 7b. The sources given are the player's list from then on, kept beside the settings and out of them, so a
    // profile's export, which carries settings.tsv, never carries a folder's path. The next run needs no --source.
    assert.equal(readFileSync(join(profFolder, 'sources.tsv'), 'utf8'), `dp-sources-v1\n${releaseAssetsDir}\n`);
    assert.equal(readFileSync(join(profFolder, 'settings.tsv'), 'utf8').includes(releaseAssetsDir), false);
    rmSync(join(profFolder, 'modules'), { recursive: true, force: true });
    const fromKept = await install(profFolder);
    assert.equal(fromKept.status, 0, fromKept.stderr || fromKept.stdout);
    assert.ok(installed(profFolder), 'installed from the kept source');
    assert.deepEqual(serverHits, [], 'the kept folder is read with the web left alone');

    // 7c. A source with no list in it is passed over for the next one, in the order given.
    const emptyDir = join(work, 'empty-source');
    mkdirSync(emptyDir, { recursive: true });
    const profOrder = join(work, 'order-prof');
    mkdirSync(profOrder, { recursive: true });
    const afterEmpty = await install(profOrder, emptyDir, `file://${releaseAssetsDir}`);
    assert.equal(afterEmpty.status, 0, afterEmpty.stderr || afterEmpty.stdout);
    assert.ok(installed(profOrder), 'installed from the second source');
    assert.equal(readFileSync(join(profOrder, 'sources.tsv'), 'utf8'), `dp-sources-v1\n${emptyDir}\n${releaseAssetsDir}\n`);

    // 7d. A source whose list is not signed by the release key is never trusted: alone it fails, and before a
    // good one it is passed over and named.
    const forgedDir = join(work, 'forged-source');
    mkdirSync(forgedDir, { recursive: true });
    writeFileSync(join(forgedDir, 'modules-manifest.json'), readFileSync(join(releaseAssetsDir, 'modules-manifest.json')));
    writeFileSync(join(forgedDir, 'modules-manifest.json.sig'), `${'ab'.repeat(64)}\n`);
    writeFileSync(join(forgedDir, signedFilename), modBytesValid);
    writeFileSync(join(forgedDir, `${signedFilename}.sig`), modSigValid);
    const profForged = join(work, 'forged-prof');
    mkdirSync(profForged, { recursive: true });
    const forgedAlone = await install(profForged, forgedDir);
    assert.notEqual(forgedAlone.status, 0, 'a list not signed by the release key installs nothing');
    assert.equal(existsSync(join(profForged, 'modules', signedFilename)), false);
    const forgedFirst = await install(profForged, forgedDir, releaseAssetsDir);
    assert.equal(forgedFirst.status, 0, forgedFirst.stderr || forgedFirst.stdout);
    assert.ok(installed(profForged), 'installed from the good source after the forged one');
    assert.ok(forgedFirst.stderr.includes(`Passed over ${forgedDir}`), forgedFirst.stderr);
    assert.ok(forgedFirst.stdout.includes(`from ${releaseAssetsDir}`), forgedFirst.stdout);

    // 7e. A folder with the list and a game's file changed since it was signed installs nothing, and is not
    // left for the web: the list's own addresses are for a web source only.
    const staleDir = join(work, 'stale-source');
    mkdirSync(staleDir, { recursive: true });
    writeFileSync(join(staleDir, 'modules-manifest.json'), readFileSync(join(releaseAssetsDir, 'modules-manifest.json')));
    writeFileSync(join(staleDir, 'modules-manifest.json.sig'), readFileSync(join(releaseAssetsDir, 'modules-manifest.json.sig')));
    const changed = Buffer.from(modBytesValid);
    changed[Math.floor(changed.length / 2)] ^= 0x55;
    writeFileSync(join(staleDir, signedFilename), changed);
    writeFileSync(join(staleDir, `${signedFilename}.sig`), modSigValid);
    const profStale = join(work, 'stale-prof');
    mkdirSync(profStale, { recursive: true });
    serverHits.length = 0;
    const fromStale = await install(profStale, staleDir);
    assert.notEqual(fromStale.status, 0, 'a changed file in a folder installs nothing');
    assert.equal(existsSync(join(profStale, 'modules', signedFilename)), false);
    assert.deepEqual(serverHits, [], 'a folder is never left for the web');

    // 7f. A web source that has the signed list and not the game's file: the file is read from the address
    // inside the list, and checked against the list as any other.
    const profMirror = join(work, 'mirror-prof');
    mkdirSync(profMirror, { recursive: true });
    serverHits.length = 0;
    const fromMirror = await install(profMirror, `http://127.0.0.1:${port}/mirror`);
    assert.equal(fromMirror.status, 0, fromMirror.stderr || fromMirror.stdout);
    assert.ok(installed(profMirror), 'installed through a source that has only the list');
    assert.ok(serverHits.includes(`/mirror/${signedFilename}`), 'the source is asked for the file first');
    assert.ok(serverHits.includes(`/releases/latest/download/${signedFilename}`), 'then the address inside the list');

    // 7g. `--source default` forgets the player's list, so the built-in sources are tried again. Settings opens
    // and closes here with no source asked for anything.
    assert.equal(existsSync(join(profFolder, 'sources.tsv')), true);
    const forgot = await runAsync(launcher, [
      '--headless', '--profile', profFolder, '--source', 'default', '--settings', '--ui-keys', 'B',
    ]);
    assert.equal(forgot.status, 0, forgot.stderr || forgot.stdout);
    assert.equal(existsSync(join(profFolder, 'sources.tsv')), false, 'the kept list is gone');

    // 7h. A source is a web address or a folder's full path, and nothing else.
    const badSource = await install(profMirror, 'relative/folder');
    assert.equal(badSource.status, 2, 'a path that is not full is refused');
    const badScheme = await install(profMirror, 'http://example.com/releases');
    assert.equal(badScheme.status, 2, 'plain http to another computer is refused');

    // 8. Radicle as a source of signed release files (#2430, radicle-httpd v1 API + Ed25519).
    // 8a. rad://<seed>/<rid> resolves the delegate's `releases` branch and verifies module & manifest signatures.
    const profRad = join(work, 'rad-prof');
    mkdirSync(profRad, { recursive: true });
    serverHits.length = 0;
    const radSource = `rad://127.0.0.1:${port}/${RID_REL}`;
    const fromRad = await install(profRad, radSource);
    assert.equal(fromRad.status, 0, fromRad.stderr || fromRad.stdout);
    assert.ok(installed(profRad), 'installed signed module from Radicle seed');
    assert.ok(serverHits.includes(`/api/v1/repos/${RID_REL}`), 'queries radicle-httpd repo metadata');
    assert.ok(serverHits.includes(`/api/v1/repos/${RID_REL}/remotes/${NID_DEL}`), 'queries delegate heads');
    assert.ok(serverHits.includes(`/raw/${RID_REL}/${SHA_REL}/${signedFilename}`), 'fetches binary from resolved SHA');
    assert.equal(readFileSync(join(profRad, 'sources.tsv'), 'utf8'), `dp-sources-v1\n${radSource}\n`);

    // 8b. A dedicated releases repo without a `releases` branch falls back to canonical repository head SHA.
    const profRadDed = join(work, 'rad-ded-prof');
    mkdirSync(profRadDed, { recursive: true });
    serverHits.length = 0;
    const fromRadDed = await install(profRadDed, `rad://127.0.0.1:${port}/${RID_DED}`);
    assert.equal(fromRadDed.status, 0, fromRadDed.stderr || fromRadDed.stdout);
    assert.ok(installed(profRadDed), 'installed from dedicated Radicle releases repo head');
    assert.ok(serverHits.includes(`/raw/${RID_DED}/${SHA_HEAD}/${signedFilename}`), 'resolved head SHA fallback');

    // 8c. Subpath and explicit ref (`rad://<seed>/<rid>/dist#v1-releases`) work cleanly.
    const profRadSub = join(work, 'rad-sub-prof');
    mkdirSync(profRadSub, { recursive: true });
    serverHits.length = 0;
    const fromRadSub = await install(profRadSub, `rad://127.0.0.1:${port}/${RID_REL}/dist#v1-releases`);
    assert.equal(fromRadSub.status, 0, fromRadSub.stderr || fromRadSub.stdout);
    assert.ok(installed(profRadSub), 'installed from Radicle subpath + ref');
    assert.ok(serverHits.includes(`/raw/${RID_REL}/${SHA_TAG}/dist/${signedFilename}`), 'resolved subpath and ref');

    // 8d. A Radicle seed whose manifest is not signed by the release key fails alone, and is passed over and named.
    const radForged = `rad://127.0.0.1:${port}/${RID_FORGED}`;
    const profRadForged = join(work, 'rad-forged-prof');
    mkdirSync(profRadForged, { recursive: true });
    const forgedRadAlone = await install(profRadForged, radForged);
    assert.notEqual(forgedRadAlone.status, 0, 'forged Radicle manifest must fail');
    assert.equal(existsSync(join(profRadForged, 'modules', signedFilename)), false);
    const forgedRadFirst = await install(profRadForged, radForged, radSource);
    assert.equal(forgedRadFirst.status, 0, forgedRadFirst.stderr || forgedRadFirst.stdout);
    assert.ok(installed(profRadForged), 'good Radicle seed succeeds after forged Radicle seed');
    assert.ok(forgedRadFirst.stderr.includes(`Passed over ${radForged}`), forgedRadFirst.stderr);

    // 8e. Tampered module binary served from a Radicle seed is blocked before leaving .staging/.
    serveTamperedMod = true;
    const profRadTamper = join(work, 'rad-tamper-prof');
    mkdirSync(profRadTamper, { recursive: true });
    const radTamperRes = await install(profRadTamper, radSource);
    assert.notEqual(radTamperRes.status, 0, 'tampered module from Radicle seed must fail');
    assert.equal(existsSync(join(profRadTamper, 'modules', signedFilename)), false);
    const radStage = join(profRadTamper, 'modules', '.staging');
    if (existsSync(radStage)) assert.deepEqual(readdirSync(radStage), []);
    serveTamperedMod = false;

    // 8f. Invalid Radicle sources exit cleanly with status 2.
    const badRad1 = await install(profRad, 'rad:not-valid-rid');
    assert.equal(badRad1.status, 2, 'malformed rad: RID refused');
    const badRad2 = await install(profRad, `rad://iris.radicle.xyz/${RID_REL}/../escape`);
    assert.equal(badRad2.status, 2, 'Radicle subpath traversal refused');

    // 9. Signed launcher self-update (#2346 piece 7): HTTPS, folder, Radicle, Get Dreamports UI, tamper, anti-downgrade.
    const launcherBytesOrig = readFileSync(launcher);
    const sdl = sdl3Flags();
    const copyLauncherInstall = (name) => {
      const dir = join(work, name);
      mkdirSync(dir, { recursive: true });
      const bin = join(dir, launcherNextName);
      copyFileSync(launcher, bin);
      if (process.platform !== 'win32') chmodSync(bin, 0o755);
      if (process.platform === 'win32' && sdl?.dllPath && existsSync(sdl.dllPath)) {
        copyFileSync(sdl.dllPath, join(dir, 'SDL3.dll'));
      }
      return { dir, bin };
    };
    const verCheck = await runAsync(launcher, ['--version']);
    assert.equal(verCheck.status, 0, verCheck.stderr);
    assert.match(verCheck.stdout, /^dreamports-launcher 0\.1\.0 \(/);

    // 9a. HTTPS/loopback 302 redirect self-update replaces binary cleanly with zero leftover staging files.
    const instHttp = copyLauncherInstall('self-http');
    const upHttp = await runAsync(instHttp.bin, [
      '--headless', '--profile', profRad, '--source', baseDownloadUrl,
      '--trust-pubkey', pubKeyHex, '--update-launcher',
    ]);
    assert.equal(upHttp.status, 0, upHttp.stderr || upHttp.stdout);
    assert.equal(existsSync(join(instHttp.dir, '.dreamports-update.tmp')), false, 'no staging binary left after update');
    assert.equal(existsSync(join(instHttp.dir, '.dreamports-update.tmp.sig')), false, 'no staging sig left after update');
    const postHttpVer = await runAsync(instHttp.bin, ['--version']);
    assert.equal(postHttpVer.status, 0, postHttpVer.stderr);
    assert.match(postHttpVer.stdout, /^dreamports-launcher 0\.2\.0 \(/);

    // 9b. Tampered launcher binary (both bad sig/sha and re-signed manifest with tampered sha) is rejected cleanly.
    const instTamper = copyLauncherInstall('self-tamper');
    serveTamperedLauncher = true;
    const upTamper1 = await runAsync(instTamper.bin, [
      '--headless', '--profile', profRad, '--source', baseDownloadUrl,
      '--trust-pubkey', pubKeyHex, '--update-launcher',
    ]);
    assert.notEqual(upTamper1.status, 0, 'tampered launcher download must fail');
    assert.equal(readFileSync(instTamper.bin).equals(launcherBytesOrig), true, 'failed update must not alter executable');
    assert.equal(existsSync(join(instTamper.dir, '.dreamports-update.tmp')), false);
    assert.equal(existsSync(join(instTamper.dir, '.dreamports-update.tmp.sig')), false);

    // Forge manifest JSON with tampered binary SHA-256 + valid manifest sig while keeping original launcher .sig
    const lNextBytes = readFileSync(launcherNextPath);
    const lTampered = Buffer.from(lNextBytes);
    lTampered[Math.floor(lTampered.length / 2)] ^= 0x55;
    const realManObj = JSON.parse(readFileSync(join(releaseAssetsDir, 'modules-manifest.json'), 'utf8'));
    realManObj.launchers[0].sha256 = createHash('sha256').update(lTampered).digest('hex');
    const fakeManLBytes = Buffer.from(`${JSON.stringify(realManObj, null, 2)}\n`, 'utf8');
    const fakeManLPayload = Buffer.concat([
      Buffer.from('dreamports-manifest-v1\0', 'utf8'),
      createHash('sha512').update(fakeManLBytes).digest(),
    ]);
    activeManifestBytes = fakeManLBytes;
    activeManifestSig = Buffer.from(`${nodeCryptoSign(null, fakeManLPayload, createPrivateKey(readFileSync(privKeyPath, 'utf8'))).toString('hex')}\n`, 'utf8');
    const upTamper2 = await runAsync(instTamper.bin, [
      '--headless', '--profile', profRad, '--source', baseDownloadUrl,
      '--trust-pubkey', pubKeyHex, '--update-launcher',
    ]);
    assert.notEqual(upTamper2.status, 0, 'launcher Ed25519 must block even when manifest sha256 matches tampered bytes');
    assert.equal(readFileSync(instTamper.bin).equals(launcherBytesOrig), true);
    serveTamperedLauncher = false;

    // 9c. Anti-downgrade refuses signed older release (0.0.9 < 0.1.0), and same-version (0.1.0) stays untouched.
    const oldDir = join(work, 'release-old');
    mkdirSync(oldDir, { recursive: true });
    const oldBinPath = join(oldDir, launcherNextName);
    buildVerStub(oldBinPath, '0.0.9');
    assert.equal(spawnSync(process.execPath, [
      signTool, '--launcher', oldBinPath, '--target', targetTriple, '--version', '0.0.9', '--key', privKeyPath,
    ], { encoding: 'utf8' }).status, 0);
    assert.equal(spawnSync(process.execPath, [
      signTool, '--manifest', oldDir, '--base-url', baseDownloadUrl,
      '--target', targetTriple, '--include-launcher', `${targetTriple}:0.0.9:${launcherNextName}`,
      '--key', privKeyPath,
    ], { encoding: 'utf8' }).status, 0);
    const upDowngrade = await runAsync(instTamper.bin, [
      '--headless', '--profile', profRad, '--source', oldDir,
      '--trust-pubkey', pubKeyHex, '--update-launcher',
    ]);
    assert.notEqual(upDowngrade.status, 0, 'older signed release must be refused');
    assert.equal(readFileSync(instTamper.bin).equals(launcherBytesOrig), true);

    const sameDir = join(work, 'release-same');
    mkdirSync(sameDir, { recursive: true });
    const sameBinPath = join(sameDir, launcherNextName);
    buildVerStub(sameBinPath, '0.1.0');
    assert.equal(spawnSync(process.execPath, [
      signTool, '--launcher', sameBinPath, '--target', targetTriple, '--version', '0.1.0', '--key', privKeyPath,
    ], { encoding: 'utf8' }).status, 0);
    assert.equal(spawnSync(process.execPath, [
      signTool, '--manifest', sameDir, '--base-url', baseDownloadUrl,
      '--target', targetTriple, '--include-launcher', `${targetTriple}:0.1.0:${launcherNextName}`,
      '--key', privKeyPath,
    ], { encoding: 'utf8' }).status, 0);
    const upSame = await runAsync(instTamper.bin, [
      '--headless', '--profile', profRad, '--source', sameDir,
      '--trust-pubkey', pubKeyHex, '--update-launcher',
    ]);
    assert.equal(upSame.status, 0, upSame.stderr || upSame.stdout);
    assert.equal(readFileSync(instTamper.bin).equals(launcherBytesOrig), true, 'same version leaves binary untouched');

    // Restore valid 0.2.0 manifest for folder, Radicle, forged-failover, and Get Dreamports UI checks.
    activeManifestBytes = readFileSync(join(releaseAssetsDir, 'modules-manifest.json'));
    activeManifestSig = readFileSync(join(releaseAssetsDir, 'modules-manifest.json.sig'));

    // 9d. Plain local folder source updates cleanly with zero network requests.
    const instFolder = copyLauncherInstall('self-folder');
    serverHits.length = 0;
    const upFolder = await runAsync(instFolder.bin, [
      '--headless', '--profile', profRad, '--source', releaseAssetsDir,
      '--trust-pubkey', pubKeyHex, '--update-launcher',
    ]);
    assert.equal(upFolder.status, 0, upFolder.stderr || upFolder.stdout);
    assert.deepEqual(serverHits, [], 'folder launcher update leaves web alone');
    const postFolderVer = await runAsync(instFolder.bin, ['--version']);
    assert.match(postFolderVer.stdout, /^dreamports-launcher 0\.2\.0 \(/);

    // 9e. Radicle seed + forged failover updates cleanly.
    const instRad = copyLauncherInstall('self-rad');
    serverHits.length = 0;
    const upRad = await runAsync(instRad.bin, [
      '--headless', '--profile', profRad, '--source', radForged, '--source', radSource,
      '--trust-pubkey', pubKeyHex, '--update-launcher',
    ]);
    assert.equal(upRad.status, 0, upRad.stderr || upRad.stdout);
    assert.ok(upRad.stderr.includes(`Passed over ${radForged}`), upRad.stderr);
    assert.ok(serverHits.includes(`/raw/${RID_REL}/${SHA_REL}/${launcherNextName}`));
    const postRadVer = await runAsync(instRad.bin, ['--version']);
    assert.match(postRadVer.stdout, /^dreamports-launcher 0\.2\.0 \(/);

    // 9f. Interactive/headless Get Dreamports UI activates row 0 (`DP_DOWNLOADS_ACT_UPDATE_LAUNCHER`).
    const instUi = copyLauncherInstall('self-ui');
    const uiUpRes = await runAsync(instUi.bin, [
      '--headless', '--get-games', '--profile', profRad, '--source', baseDownloadUrl,
      '--trust-pubkey', pubKeyHex, '--ui-keys', 'AB',
    ]);
    assert.equal(uiUpRes.status, 0, uiUpRes.stderr || uiUpRes.stdout);
    const postUiVer = await runAsync(instUi.bin, ['--version']);
    assert.match(postUiVer.stdout, /^dreamports-launcher 0\.2\.0 \(/);
  } finally {
    if (server) server.close();
    rmSync(work, { recursive: true, force: true });
  }
});

test('signed release bundles carry full entry.md, preview stills, proof snapshots, manifest freshness, and in-app Sources UI', async () => {
  const work = join(LOCAL, 'tmp', `launcher-bundles-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const runLauncher = (bin, args) => spawnSync(bin, args, {
      encoding: 'utf8',
      timeout: 30_000,
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' },
    });
    const targetTriple = process.platform === 'win32'
      ? (process.arch === 'arm64' ? 'windows-arm64' : 'windows-x64')
      : process.platform === 'darwin'
        ? (process.arch === 'arm64' ? 'macos-arm64' : 'macos-x64')
        : (process.arch === 'arm64' ? 'linux-arm64' : 'linux-x64');
    const shared = process.platform === 'win32'
      ? ['-shared']
      : process.platform === 'darwin'
        ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden']
        : ['-shared', '-fPIC', '-fvisibility=hidden'];
    const signTool = join(LAUNCHER_DIR, 'sign.mjs');
    const keyDir = join(work, 'keys');
    assert.equal(spawnSync(process.execPath, [signTool, '--keygen', keyDir], { encoding: 'utf8' }).status, 0);
    const privKeyPath = join(keyDir, 'dreamports-release.key');
    const pubKeyHex = readFileSync(join(keyDir, 'dreamports-release.pub'), 'utf8').trim();

    // Build a stub module named ghosts-n-goblins so signManifestDir picks up real entry.md, proof/, and public/media/
    const gngSrc = join(work, 'ghosts_stub.c');
    writeFileSync(gngSrc, `
#include "module.h"
#include <stdint.h>
#include <string.h>
static uint32_t fb[16 * 16];
static dp_frame cur = { fb, 16, 16, 16 };
static const char *BTNS[] = { "A" };
static const dp_module_info INFO = {
  "ghosts-n-goblins", "Ghosts 'n Goblins", "nes", "NES", "direct",
  16, 16, 1, 60, 44100.0, 0, 0, BTNS, 1u, NULL, 0u, NULL, 0u, NULL, 0u
};
static const dp_module_info *fn_info(void) { return &INFO; }
static int fn_save_path(const char *p) { (void)p; return 1; }
static void fn_save_notify(dp_save_notify_fn f, void *u) { (void)f; (void)u; }
static void fn_unlock_notify(dp_unlock_notify_fn f, void *u) { (void)f; (void)u; }
static uint32_t fn_saves_w(void) { return 0u; }
static uint32_t fn_saves_f(void) { return 0u; }
static void fn_sp(const char *w) { (void)w; }
static int fn_attach(const char *s, const char *p) { (void)s; (void)p; return 1; }
static int fn_attached(const char *s) { (void)s; return 1; }
static int fn_ex_avail(const char *s) { (void)s; return 0; }
static int fn_ex_get(const char *s) { (void)s; return 0; }
static int fn_ex_set(const char *s, int e) { (void)s; (void)e; return 0; }
static void fn_rate(int r, int raw) { (void)r; (void)raw; }
static int fn_start(void) { return 1; }
static int fn_step(const dp_input *in) { (void)in; return 1; }
static int fn_draw(dp_frame *out) { *out = cur; return 1; }
static int fn_snd(float *l, float *r, int n) { memset(l, 0, (size_t)n * 4u); memset(r, 0, (size_t)n * 4u); return 1; }
static int fn_stop(void) { return 0; }
static const char *fn_err(void) { return NULL; }
static void fn_clr(void) {}
static void fn_shut(void) {}
static const dp_module_api API = {
  DP_MODULE_ABI_VERSION, sizeof(dp_module_api), fn_info,
  fn_save_path, fn_save_notify, fn_unlock_notify, fn_saves_w, fn_saves_f,
  fn_sp, fn_attach, fn_attached, fn_ex_avail, fn_ex_get, fn_ex_set,
  fn_rate, fn_start, fn_step, fn_draw, fn_snd, fn_stop, fn_err, fn_clr, fn_shut
};
DP_MODULE_API int dp_module_describe(uint32_t host, uint32_t *mod, const dp_module_api **api) {
  if (mod) *mod = DP_MODULE_ABI_VERSION;
  if (api) *api = &API;
  return host == DP_MODULE_ABI_VERSION ? 1 : 0;
}
`);
    const gngFilename = `ghosts-n-goblins${ext}`;
    const olderDir = join(work, 'rel-older');
    const newerDir = join(work, 'rel-newer');
    mkdirSync(olderDir, { recursive: true });
    mkdirSync(newerDir, { recursive: true });

    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      '-DDP_MODULE_BUILDING', ...shared, '-I', LAUNCHER_DIR, '-o', join(olderDir, gngFilename), gngSrc,
    ]);
    writeFileSync(join(newerDir, gngFilename), readFileSync(join(olderDir, gngFilename)));
    assert.equal(spawnSync(process.execPath, [
      signTool, '--module', join(olderDir, gngFilename), '--target', targetTriple, '--key', privKeyPath,
    ], { encoding: 'utf8' }).status, 0);
    assert.equal(spawnSync(process.execPath, [
      signTool, '--module', join(newerDir, gngFilename), '--target', targetTriple, '--key', privKeyPath,
    ], { encoding: 'utf8' }).status, 0);

    // 1. Sign older manifest (serial 3) and newer manifest (serial 8) with entries-dir + media-dir.
    assert.equal(spawnSync(process.execPath, [
      signTool, '--manifest', olderDir, '--base-url', 'https://example.org/old',
      '--entries-dir', join(REPO, 'games'), '--media-dir', join(REPO, 'public', 'media'),
      '--serial', '3', '--target', targetTriple, '--key', privKeyPath,
    ], { encoding: 'utf8' }).status, 0);
    assert.equal(spawnSync(process.execPath, [
      signTool, '--manifest', newerDir, '--base-url', 'https://example.org/new',
      '--entries-dir', join(REPO, 'games'), '--media-dir', join(REPO, 'public', 'media'),
      '--serial', '8', '--target', targetTriple, '--key', privKeyPath,
    ], { encoding: 'utf8' }).status, 0);

    const newerManifest = JSON.parse(readFileSync(join(newerDir, 'modules-manifest.json'), 'utf8'));
    assert.equal(newerManifest.serial, 8);
    assert.equal(newerManifest.modules.length, 1);
    const modMeta = newerManifest.modules[0];
    assert.equal(modMeta.entry_filename, 'ghosts-n-goblins.entry.md');
    assert.equal(modMeta.preview_filename, 'ghosts-n-goblins.webp');
    assert.equal(modMeta.proof_filename, 'ghosts-n-goblins.proof.json');
    assert.equal(existsSync(join(newerDir, 'ghosts-n-goblins.entry.md')), true);
    assert.equal(existsSync(join(newerDir, 'ghosts-n-goblins.webp')), true);
    assert.equal(existsSync(join(newerDir, 'ghosts-n-goblins.proof.json')), true);

    if (!sdl3Flags()) return;
    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));

    // 2. Freshness preference: olderDir listed first, newerDir second -> launcher selects newerDir (serial 8 > 3).
    const profFresh = join(work, 'prof-fresh');
    mkdirSync(profFresh, { recursive: true });
    const freshInstall = runLauncher(launcher, [
      '--headless', '--profile', profFresh,
      '--source', olderDir, '--source', newerDir,
      '--trust-pubkey', pubKeyHex, '--install-game', 'ghosts-n-goblins',
    ]);
    assert.equal(freshInstall.status, 0, freshInstall.stderr || freshInstall.stdout);
    assert.ok(freshInstall.stdout.includes(`from ${newerDir}`), freshInstall.stdout);
    assert.equal(existsSync(join(profFresh, 'modules', gngFilename)), true);
    assert.equal(existsSync(join(profFresh, 'modules', 'ghosts-n-goblins.entry.md')), true);
    assert.equal(existsSync(join(profFresh, 'modules', 'ghosts-n-goblins.webp')), true);
    assert.equal(existsSync(join(profFresh, 'modules', 'ghosts-n-goblins.proof.json')), true);

    // Verify catalog reads full entry.md, preview clip frames, and proof snapshot WITHOUT --entries-dir or --media-dir.
    const catProbeBin = join(work, process.platform === 'win32' ? 'cat_probe.exe' : 'cat_probe');
    const catProbeSrc = join(work, 'cat_probe.c');
    writeFileSync(catProbeSrc, `
#include "catalog.h"
#include "verify.h"
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
  if (argc < 3) return 2;
  dp_verify_policy pol;
  dp_verify_policy_default(&pol);
  if (!dp_verify_policy_set_hex_pubkey(&pol, argv[2], NULL, 0u)) return 3;
  dp_verify_set_global_policy(&pol);
  dp_catalog cat;
  dp_catalog_init(&cat);
  dp_catalog_scan(&cat, argv[1], NULL, NULL, NULL);
  if (cat.count != 1u) { fprintf(stderr, "count=%u\\n", cat.count); return 4; }
  const dp_catalog_game *g = &cat.games[0];
  size_t blen = g->body ? strlen(g->body) : 0u;
  printf("has_entry=%d has_proof=%d ported=%d gameplay=%d parts=%u/%u preview=%u lead=%s pub=%s issue=%d body=%zu\\n",
         g->has_entry, g->has_proof, g->ported, g->gameplay, g->proven_parts, g->total_parts,
         g->preview.frame_count, g->lead, g->publisher, g->issue, blen);
  int ok = g->has_entry && g->has_proof && g->ported > 0 && g->total_parts > 0u &&
           g->preview.frame_count > 0u && strcmp(g->lead, "klaudito70") == 0 &&
           strcmp(g->publisher, "Capcom") == 0 && g->issue == 977;
  dp_catalog_free(&cat);
  return ok ? 0 : 5;
}
`);
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      '-I', LAUNCHER_DIR, '-o', catProbeBin, catProbeSrc,
      join(LAUNCHER_DIR, 'catalog.c'),
      join(LAUNCHER_DIR, 'achievements.c'),
      join(LAUNCHER_DIR, 'loader.c'),
      join(LAUNCHER_DIR, 'verify.c'),
      join(LAUNCHER_DIR, 'ed25519.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'profile.c'),
      '-lm',
      ...(process.platform === 'win32' ? [] : ['-ldl']),
    ]);
    const probeRes = spawnSync(catProbeBin, [join(profFresh, 'modules'), pubKeyHex], { cwd: work, encoding: 'utf8' });
    assert.equal(probeRes.status, 0, probeRes.stderr || probeRes.stdout);

    // 2b. Freshness tie-break: equal serial and generated_at keeps earlier source in player's order.
    const tieDir = join(work, 'rel-tie');
    mkdirSync(tieDir, { recursive: true });
    for (const f of [
      'modules-manifest.json', 'modules-manifest.json.sig',
      gngFilename, `${gngFilename}.sig`,
      'ghosts-n-goblins.entry.md', 'ghosts-n-goblins.webp', 'ghosts-n-goblins.proof.json',
    ]) {
      writeFileSync(join(tieDir, f), readFileSync(join(newerDir, f)));
    }
    const profTie = join(work, 'prof-tie');
    mkdirSync(profTie, { recursive: true });
    const tieInstall = runLauncher(launcher, [
      '--headless', '--profile', profTie,
      '--source', tieDir, '--source', newerDir,
      '--trust-pubkey', pubKeyHex, '--install-game', 'ghosts-n-goblins',
    ]);
    assert.equal(tieInstall.status, 0, tieInstall.stderr || tieInstall.stdout);
    assert.ok(tieInstall.stdout.includes(`from ${tieDir}`), tieInstall.stdout);

    // 3. Tampered companion asset (.proof.json) fails SHA-256 check, cleans staging, and installs nothing.
    const tamperDir = join(work, 'rel-tamper');
    mkdirSync(tamperDir, { recursive: true });
    for (const f of [
      'modules-manifest.json', 'modules-manifest.json.sig',
      gngFilename, `${gngFilename}.sig`,
      'ghosts-n-goblins.entry.md', 'ghosts-n-goblins.webp', 'ghosts-n-goblins.proof.json',
    ]) {
      writeFileSync(join(tamperDir, f), readFileSync(join(newerDir, f)));
    }
    writeFileSync(join(tamperDir, 'ghosts-n-goblins.proof.json'), '{"version":1,"ported":9999}\n');
    const profTamper = join(work, 'prof-tamper');
    mkdirSync(profTamper, { recursive: true });
    const tamperRes = runLauncher(launcher, [
      '--headless', '--profile', profTamper,
      '--source', tamperDir, '--trust-pubkey', pubKeyHex, '--install-game', 'ghosts-n-goblins',
    ]);
    assert.notEqual(tamperRes.status, 0, 'tampered proof companion must fail install');
    assert.equal(existsSync(join(profTamper, 'modules', gngFilename)), false);
    assert.equal(existsSync(join(profTamper, 'modules', 'ghosts-n-goblins.proof.json')), false);

    // 4. Headless Get Dreamports Sources UI flow: press S -> Enter -> type folder path -> Enter -> Escape -> Enter -> Escape.
    const profUi = join(work, 'prof-sources-ui');
    mkdirSync(profUi, { recursive: true });
    const scriptPath = join(work, 'sources-script.txt');
    const steps = ['key s', 'key Enter'];
    for (let i = 0; i < newerDir.length; i += 12) {
      steps.push(`text ${newerDir.slice(i, i + 12)}`);
    }
    steps.push('key Enter', 'key Escape', 'key Enter', 'key Escape');
    writeFileSync(scriptPath, `${steps.join('\n')}\n`);
    const uiRes = runLauncher(launcher, [
      '--headless', '--get-games', '--profile', profUi,
      '--source', olderDir, '--trust-pubkey', pubKeyHex, '--ui-script', scriptPath,
    ]);
    assert.equal(uiRes.status, 0, uiRes.stderr || uiRes.stdout);
    const savedSources = readFileSync(join(profUi, 'sources.tsv'), 'utf8');
    assert.ok(savedSources.includes(olderDir), savedSources);
    assert.ok(savedSources.includes(newerDir), savedSources);
    assert.equal(existsSync(join(profUi, 'modules', gngFilename)), true, 'installed game after adding source in UI');
    assert.equal(existsSync(join(profUi, 'modules', 'ghosts-n-goblins.webp')), true, 'installed preview after adding source in UI');
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('Step 30 3D GPU pipeline unit tests (PS2 GS decoder, software rasterizer, GLES2 mock, SDL3 GPU)', () => {
  const sdl = sdl3Flags();
  const work = join(LOCAL, 'tmp', `launcher-gpu-unit-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const out = join(work, process.platform === 'win32' ? 'test_gpu.exe' : 'test_gpu');
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];
    const gpuSources = [
      join(LAUNCHER_DIR, 'test_gpu.c'),
      join(LAUNCHER_DIR, 'gpu.c'),
      join(LAUNCHER_DIR, 'host', 'gles2.c'),
    ];
    if (sdl) gpuSources.push(join(LAUNCHER_DIR, 'host', 'sdl3_gpu.c'));
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      ...stackFlag,
      ...(sdl ? [] : ['-DDP_NO_SDL3']),
      '-I', LAUNCHER_DIR,
      ...(sdl ? sdl.cflags : []),
      '-o', out,
      ...gpuSources,
      ...(sdl ? sdl.libs : []),
      '-lm',
    ]);
    if (process.platform === 'win32' && sdl?.dllPath && existsSync(sdl.dllPath)) {
      copyFileSync(sdl.dllPath, join(work, 'SDL3.dll'));
    }

    const dummyRun = spawnSync(out, [], {
      encoding: 'utf8',
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' },
    });
    assert.equal(dummyRun.status, 0, `test_gpu (dummy) failed:\n${dummyRun.stdout}\n${dummyRun.stderr}`);
    assert.ok(dummyRun.stdout.includes('test_gpu passed'));

    if (sdl && process.platform === 'linux') {
      const offRun = spawnSync(out, [], {
        encoding: 'utf8',
        env: { ...process.env, SDL_VIDEODRIVER: 'offscreen', SDL_AUDIODRIVER: 'dummy' },
      });
      assert.equal(offRun.status, 0, `test_gpu (offscreen) failed:\n${offRun.stdout}\n${offRun.stderr}`);
      assert.ok(offRun.stdout.includes('test_gpu passed'));
    }
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test("The host's cover lies over a running game, and each transition's half over the game draws through it", () => {
  const sdl = sdl3Flags();
  if (!sdl) return;
  const work = join(LOCAL, 'tmp', `launcher-cover-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const out = join(work, process.platform === 'win32' ? 'test_cover.exe' : 'test_cover');
    const built = spawnSync(cc, [
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Wno-unused-parameter',
      '-I', LAUNCHER_DIR,
      ...sdl.cflags,
      '-o', out,
      ...['test_cover.c', 'host/sdl3.c', 'host/sdl3_gpu.c', 'host/gles2.c', 'gpu.c', 'mark.c', 'media.c', 'audio.c', 'controls.c', 'theme.c', 'touch_ui.c']
        .map(file => join(LAUNCHER_DIR, ...file.split('/'))),
      ...sdl.libs,
      '-lm',
      ...(process.platform === 'linux' ? ['-ldl'] : []),
      ...launcherNetLibs(),
    ], { encoding: 'utf8', maxBuffer: 1 << 24 });
    assert.equal(built.status, 0, `${cc} failed:\n${built.stderr}`);
    if (process.platform === 'win32' && sdl?.dllPath && existsSync(sdl.dllPath)) {
      copyFileSync(sdl.dllPath, join(work, 'SDL3.dll'));
    }
    // a hidden window on SDL's own made-up screen: nothing opens on the desktop
    const run = spawnSync(out, [], {
      encoding: 'utf8',
      timeout: 60_000,
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy', SDL_RENDER_DRIVER: 'software' },
    });
    assert.equal(run.status, 0, `test_cover failed:\n${run.stdout}\n${run.stderr}`);
    assert.ok(run.stdout.includes('test_cover passed'));
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('Step 30 signed 3D module renders dp_module_draw_list through dreamports-launcher --gpu modes', async () => {
  if (!sdl3Flags()) return;
  const work = join(LOCAL, 'tmp', `launcher-gpu-e2e-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    const signTool = join(LAUNCHER_DIR, 'sign.mjs');
    const keyDir = join(work, 'keys');
    const keygenRes = spawnSync(process.execPath, [signTool, '--keygen', keyDir], { encoding: 'utf8' });
    assert.equal(keygenRes.status, 0, keygenRes.stderr || keygenRes.stdout);
    const privKeyPath = join(keyDir, 'dreamports-release.key');
    const pubKeyHex = readFileSync(join(keyDir, 'dreamports-release.pub'), 'utf8').trim();

    const targetTriple = process.platform === 'win32'
      ? (process.arch === 'arm64' ? 'windows-arm64' : 'windows-x64')
      : process.platform === 'darwin'
        ? (process.arch === 'arm64' ? 'macos-arm64' : 'macos-x64')
        : (process.arch === 'arm64' ? 'linux-arm64' : 'linux-x64');
    const shared = process.platform === 'win32'
      ? ['-shared']
      : process.platform === 'darwin'
        ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden']
        : ['-shared', '-fPIC', '-fvisibility=hidden'];

    const modSrc = join(work, 'demo_3d.c');
    writeFileSync(modSrc, `
#include "module.h"
#include <stdint.h>
#include <string.h>

static uint32_t fb_2d[64 * 48];
static dp_frame frame_2d = { fb_2d, 64, 48, 64 };
static uint8_t gs_buf[512];
static uint32_t gs_len;
static const char *BTNS[] = { "Cross", "Circle" };
static const dp_module_info INFO = {
  .game_id = "demo-3d",
  .title = "Demo 3D Game",
  .console_id = "ps2",
  .console_name = "PlayStation 2",
  .build_way = "direct",
  .screen_width = 64,
  .screen_height = 48,
  .frame_ticks = 1,
  .frame_clock = 60,
  .sound_rate = 44100.0,
  .buttons = BTNS,
  .button_count = 2u,
};

static void put_r(uint8_t reg, uint64_t val) {
  gs_buf[gs_len++] = 'R';
  gs_buf[gs_len++] = reg;
  for (int i = 0; i < 8; i++) gs_buf[gs_len++] = (uint8_t)((val >> (i * 8)) & 0xFFu);
}

static uint64_t xyz(int x, int y, uint32_t z) {
  return (uint64_t)(uint16_t)(x << 4) |
         ((uint64_t)(uint16_t)(y << 4) << 16) |
         ((uint64_t)(z & 0xFFFFFFu) << 32) |
         (0xFFull << 56);
}

static uint64_t rgbaq(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  return (uint64_t)((uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24)) |
         (0x3F800000ull << 32);
}

static const dp_module_info *m_info(void) { return &INFO; }
static int m_save_path(const char *p) { (void)p; return 1; }
static void m_save_notify(dp_save_notify_fn h, void *u) { (void)h; (void)u; }
static void m_unlock_notify(dp_unlock_notify_fn h, void *u) { (void)h; (void)u; }
static uint32_t m_saves_w(void) { return 0u; }
static uint32_t m_saves_f(void) { return 0u; }
static void m_start_pt(const char *w) { (void)w; }
static int m_attach(const char *s, const char *p) { (void)s; (void)p; return 1; }
static int m_attached(const char *s) { (void)s; return 1; }
static int m_ex_av(const char *e) { (void)e; return 0; }
static int m_ex_get(const char *e) { (void)e; return 0; }
static int m_ex_set(const char *e, int v) { (void)e; (void)v; return 1; }
static void m_rate(int r, int raw) { (void)r; (void)raw; }

static int m_start(void) {
  for (int i = 0; i < 64 * 48; i++) fb_2d[i] = 0xFF000000u;
  return 1;
}

static int m_step(const dp_input *in) {
  (void)in;
  gs_len = 0u;
  /* ZBUF PSMZ24, TEST ZTE=1 GEQUAL */
  put_r(0x4Eu, (0x31ull << 24));
  put_r(0x47u, (1ull << 16) | (2ull << 17));
  /* Scissor [0..63] x [0..47] */
  put_r(0x40u, 0ull | (63ull << 16) | (0ull << 32) | (47ull << 48));
  /* Back red triangle z=0x400000: (8,8), (56,8), (8,42) */
  put_r(0x00u, 3ull);
  put_r(0x01u, rgbaq(255u, 0u, 0u, 0x80u));
  put_r(0x05u, xyz(8, 8, 0x400000u));
  put_r(0x05u, xyz(56, 8, 0x400000u));
  put_r(0x05u, xyz(8, 42, 0x400000u));
  /* Front green sprite z=0xA00000: (24,14) to (44,32) */
  put_r(0x00u, 6ull);
  put_r(0x01u, rgbaq(0u, 255u, 0u, 0x80u));
  put_r(0x05u, xyz(24, 14, 0xA00000u));
  put_r(0x05u, xyz(44, 32, 0xA00000u));
  gs_buf[gs_len++] = 'F';
  return 1;
}

static int m_draw(dp_frame *out) { *out = frame_2d; return 1; }
static int m_sound(float *l, float *r, int n) {
  for (int i = 0; i < n; i++) { l[i] = 0.0f; r[i] = 0.0f; }
  return 1;
}
static int m_stopped(void) { return 0; }
static const char *m_err(void) { return NULL; }
static void m_clear(void) {}
static void m_shutdown(void) {}

static const dp_module_api API = {
  .abi_version = DP_MODULE_ABI_VERSION,
  .struct_size = (uint32_t)sizeof(dp_module_api),
  .info = m_info, .set_save_path = m_save_path, .set_save_notify = m_save_notify,
  .set_unlock_notify = m_unlock_notify, .saves_written = m_saves_w, .saves_failed = m_saves_f,
  .set_start_point = m_start_pt, .attach_copy = m_attach, .copy_attached = m_attached,
  .extra_available = m_ex_av, .extra_get = m_ex_get, .extra_set = m_ex_set,
  .sound_set_rate = m_rate, .start = m_start, .step = m_step, .draw = m_draw,
  .sound_render = m_sound, .stopped = m_stopped, .last_error = m_err,
  .clear_error = m_clear, .shutdown = m_shutdown,
};

DP_MODULE_API int dp_module_describe(uint32_t host, uint32_t *mod, const dp_module_api **api) {
  if (mod) *mod = DP_MODULE_ABI_VERSION;
  if (api) *api = (host == DP_MODULE_ABI_VERSION) ? &API : NULL;
  return host == DP_MODULE_ABI_VERSION ? 1 : 0;
}

DP_MODULE_API int dp_module_draw_list(dp_draw_list_view *out) {
  if (!out || gs_len == 0u) return 0;
  memset(out, 0, sizeof *out);
  out->struct_size = (uint32_t)sizeof(*out);
  out->format = DP_DRAW_LIST_PS2_GS;
  out->bytes = gs_buf;
  out->byte_size = gs_len;
  out->width = 64;
  out->height = 48;
  return 1;
}
`);
    const modPath = join(work, `demo-3d${ext}`);
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      '-DDP_MODULE_BUILDING', ...shared, '-I', LAUNCHER_DIR, '-o', modPath, modSrc,
    ]);
    const signRes = spawnSync(process.execPath, [
      signTool, '--module', modPath, '--target', targetTriple, '--key', privKeyPath,
    ], { encoding: 'utf8' });
    assert.equal(signRes.status, 0, signRes.stderr || signRes.stdout);

    // Invalid --gpu mode exits non-zero cleanly
    const badGpu = spawnSync(launcher, ['--gpu', 'bogus'], {
      encoding: 'utf8',
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' },
    });
    assert.notEqual(badGpu.status, 0);

    // Explicit --gpu software run on signed 3D module
    const swDump = join(work, '3d-sw.bin');
    const swRes = spawnSync(launcher, [
      modPath, '--trust-pubkey', pubKeyHex, '--headless', '--gpu', 'software',
      '--frames', '3', '--dump', swDump, '--save', join(work, '3d-sw.sav'),
    ], {
      encoding: 'utf8',
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' },
    });
    assert.equal(swRes.status, 0, `3D software failed:\n${swRes.stdout}\n${swRes.stderr}`);
    assert.match(swRes.stdout, /frames=3 .*gpu=software/);

    const swBytes = readFileSync(swDump);
    const frameStride = 8 + 64 * 48 * 4;
    assert.equal(swBytes.length, 3 * frameStride);
    assert.equal(swBytes.readUInt32LE(0), 64);
    assert.equal(swBytes.readUInt32LE(4), 48);
    const px = (x, y) => swBytes.readUInt32LE(8 + (y * 64 + x) * 4);
    assert.equal(px(2, 2), 0xFF000000);   // clear black
    assert.equal(px(14, 12), 0xFF0000FF); // red back triangle
    assert.equal(px(30, 20), 0xFF00FF00); // green front sprite occluding red triangle

    // Auto mode under dummy falls back cleanly to software, and under Linux offscreen exercises SDL3 GPU if available
    const autoEnv = process.platform === 'linux'
      ? { ...process.env, SDL_VIDEODRIVER: 'offscreen', SDL_AUDIODRIVER: 'dummy' }
      : { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };
    const autoDump = join(work, '3d-auto.bin');
    const autoRes = spawnSync(launcher, [
      modPath, '--trust-pubkey', pubKeyHex, '--headless', '--gpu', 'auto',
      '--frames', '2', '--dump', autoDump, '--save', join(work, '3d-auto.sav'),
    ], { encoding: 'utf8', env: autoEnv });
    assert.equal(autoRes.status, 0, `3D auto failed:\n${autoRes.stdout}\n${autoRes.stderr}`);
    assert.match(autoRes.stdout, /frames=2 .*gpu=(software|sdl3)/);
    const autoBytes = readFileSync(autoDump);
    assert.equal(autoBytes.length, 2 * frameStride);
    const apx = (x, y) => autoBytes.readUInt32LE(8 + (y * 64 + x) * 4);
    assert.equal(apx(2, 2), 0xFF000000);
    assert.equal(apx(14, 12), 0xFF0000FF);
    assert.equal(apx(30, 20), 0xFF00FF00);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('touch controls, button opacity, headless portrait overlay, and android sign targets work cleanly', () => {
  const work = join(LOCAL, 'tmp', `launcher-touch-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const testBin = join(work, process.platform === 'win32' ? 'test_touch.exe' : 'test_touch');
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];
    const dlLibs = process.platform === 'linux' ? ['-ldl'] : [];
    const netLibs = launcherNetLibs();
    const libs = [...dlLibs, ...netLibs, '-lm', ...(process.platform === 'win32' ? ['-lbcrypt'] : [])];
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      ...stackFlag,
      '-I', LAUNCHER_DIR,
      '-o', testBin,
      join(LAUNCHER_DIR, 'test_touch.c'),
      join(LAUNCHER_DIR, 'touch_ui.c'),
      join(LAUNCHER_DIR, 'controls.c'),
      join(LAUNCHER_DIR, 'settings_ui.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      join(LAUNCHER_DIR, 'profile.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'achievements.c'),
      join(LAUNCHER_DIR, 'net.c'),
      ...libs,
    ]);
    const unitRes = spawnSync(testBin, [], { encoding: 'utf8' });
    assert.equal(unitRes.status, 0, unitRes.stderr || unitRes.stdout);
    assert.ok(unitRes.stdout.includes('touch tests passed'), unitRes.stdout);

    // Sign tool accepts android-arm64 and android-x64 targets cleanly
    const signTool = join(LAUNCHER_DIR, 'sign.mjs');
    const keyDir = join(work, 'android-keys');
    const keyRes = spawnSync(process.execPath, [signTool, '--keygen', keyDir], { encoding: 'utf8' });
    assert.equal(keyRes.status, 0, keyRes.stderr || keyRes.stdout);
    const privKeyPath = join(keyDir, 'dreamports-release.key');
    const dummyMod = join(work, `dummy-android${ext}`);
    writeFileSync(dummyMod, Buffer.from('ELF-android-test-module'));
    for (const target of ['android-arm64', 'android-x64']) {
      const sres = spawnSync(process.execPath, [
        signTool, '--module', dummyMod, '--target', target, '--key', privKeyPath,
      ], { encoding: 'utf8' });
      assert.equal(sres.status, 0, sres.stderr || sres.stdout);
      assert.match(readFileSync(`${dummyMod}.sig`, 'utf8'), /^[0-9a-f]{128}\r?\n$/);
    }

    if (!sdl3Flags()) return;

    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    const envDummy = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };
    const shared = process.platform === 'win32'
      ? ['-shared']
      : process.platform === 'darwin'
        ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden']
        : ['-shared', '-fPIC', '-fvisibility=hidden'];
    const rom = Buffer.from([0x12, 0x34, 0x56, 0x78]);
    const sha = createHash('sha1').update(rom).digest('hex');
    const romPath = join(work, 'game.gba');
    writeFileSync(romPath, rom);

    const modSrc = join(work, 'touch_mod.c');
    const modOut = join(work, `touch_mod${ext}`);
    writeFileSync(modSrc, `
      #include "module.h"
      #include <string.h>
      static uint32_t g_fb[120 * 80];
      static dp_frame g_cur = { g_fb, 120, 80, 120 };
      static const char *BTNS[] = { "A", "B" };
      static const dp_copy_version VERS[] = {{ "usa", "${sha}", "Touch Game", "TGME", 4u }};
      static const dp_copy_slot SLOTS[] = {{ "main", "Game (.gba)", DP_COPY_CARTRIDGE, 1, ".gba", 64u, VERS, 1u }};
      static const dp_module_info INFO = {
        "touch-test", "Touch Test", "gba", "Game Boy Advance", "direct",
        120, 80, 1, 60, 44100.0, 0, 0, BTNS, 2u, SLOTS, 1u, NULL, 0u, NULL, 0u
      };
      static const dp_module_info *fn_info(void) { return &INFO; }
      static int fn_save_path(const char *p) { (void)p; return 1; }
      static void fn_save_notify(dp_save_notify_fn f, void *u) { (void)f; (void)u; }
      static void fn_unlock_notify(dp_unlock_notify_fn f, void *u) { (void)f; (void)u; }
      static uint32_t fn_saves_w(void) { return 0u; }
      static uint32_t fn_saves_f(void) { return 0u; }
      static void fn_sp(const char *w) { (void)w; }
      static int fn_attach(const char *s, const char *p) { (void)s; (void)p; return 1; }
      static int fn_attached(const char *s) { (void)s; return 1; }
      static int fn_ex_avail(const char *s) { (void)s; return 0; }
      static int fn_ex_get(const char *s) { (void)s; return 0; }
      static int fn_ex_set(const char *s, int e) { (void)s; (void)e; return 0; }
      static void fn_rate(int r, int raw) { (void)r; (void)raw; }
      static int fn_start(void) { return 1; }
      static int fn_step(const dp_input *in) {
        for (int i = 0; i < 120 * 80; i++) g_fb[i] = 0xFF203040u;
        if (in && (in->buttons & 1u)) g_fb[0] = 0xFF00FF00u;
        return 1;
      }
      static int fn_draw(dp_frame *out) { *out = g_cur; return 1; }
      static int fn_snd(float *l, float *r, int n) { memset(l, 0, (size_t)n * 4u); memset(r, 0, (size_t)n * 4u); return 1; }
      static int fn_stop(void) { return 0; }
      static const char *fn_err(void) { return NULL; }
      static void fn_clr(void) {}
      static void fn_shut(void) {}
      static const dp_module_api API = {
        DP_MODULE_ABI_VERSION, sizeof(dp_module_api), fn_info,
        fn_save_path, fn_save_notify, fn_unlock_notify, fn_saves_w, fn_saves_f,
        fn_sp, fn_attach, fn_attached, fn_ex_avail, fn_ex_get, fn_ex_set,
        fn_rate, fn_start, fn_step, fn_draw, fn_snd, fn_stop, fn_err, fn_clr, fn_shut
      };
      DP_MODULE_API int dp_module_describe(uint32_t host, uint32_t *mod, const dp_module_api **api) {
        if (mod) *mod = DP_MODULE_ABI_VERSION;
        if (api) *api = &API;
        return host == DP_MODULE_ABI_VERSION ? 1 : 0;
      }
    `);
    runCompile(['-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter', '-DDP_MODULE_BUILDING', ...shared, '-I', LAUNCHER_DIR, '-o', modOut, modSrc]);

    const plainDump = join(work, 'plain.bin');
    const touchDump = join(work, 'touch.bin');
    const plainRes = spawnSync(launcher, [
      modOut, romPath, '--allow-unsigned', '--headless', '--touch-controls', 'off',
      '--frames', '3', '--dump', plainDump, '--save', join(work, 't1.sav'),
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(plainRes.status, 0, plainRes.stderr || plainRes.stdout);

    const portraitRes = spawnSync(launcher, [
      modOut, romPath, '--allow-unsigned', '--headless', '--window-size', '400x800',
      '--touch-controls', 'on', '--touch-opacity', '75',
      '--frames', '3', '--dump', touchDump, '--save', join(work, 't2.sav'),
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(portraitRes.status, 0, portraitRes.stderr || portraitRes.stdout);
    // Game frame dump bytes must remain completely untouched by the window-space touch overlay
    assert.deepEqual(readFileSync(touchDump), readFileSync(plainDump));

    // Settings UI persists Button opacity to profile and Forget resets back to 60
    const profDir = join(work, 'profile');
    const setRes = spawnSync(launcher, [
      '--headless', '--profile', profDir, '--settings',
      '--ui-keys', `${'D'.repeat(11)}RRRB`,
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(setRes.status, 0, setRes.stderr || setRes.stdout);
    assert.match(readFileSync(join(profDir, 'settings.tsv'), 'utf8'), /^touch_opacity\t75$/m);

    const fgtRes = spawnSync(launcher, [
      '--headless', '--profile', profDir, '--settings',
      '--ui-keys', `${'D'.repeat(13)}AB`,
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(fgtRes.status, 0, fgtRes.stderr || fgtRes.stdout);
    assert.match(readFileSync(join(profDir, 'settings.tsv'), 'utf8'), /^touch_opacity\t60$/m);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('PR 1: dp_host_reconfigure suppresses held keys/mouse across transitions, captures sub-frame clicks, and paces UI without double-waiting', () => {
  const sdl = sdl3Flags();
  if (!sdl) return;
  const work = join(LOCAL, 'tmp', `launcher-host-input-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const out = join(work, process.platform === 'win32' ? 'test_host_input.exe' : 'test_host_input');
    const src = join(work, 'test_host_input.c');
    writeFileSync(src, `
      #include "host/host.h"
      #include <SDL3/SDL.h>
      #include <assert.h>
      #include <stdio.h>
      #include <string.h>

      int main(void) {
        dp_host_config cfg;
        memset(&cfg, 0, sizeof cfg);
        cfg.title = "Test Host";
        cfg.screen_width = 640;
        cfg.screen_height = 400;
        cfg.headless = 1;
        cfg.headless_win_w = 640;
        cfg.headless_win_h = 400;
        cfg.sound_rate = 48000.0;

        char err[256] = {0};
        dp_host *host = dp_host_open(&cfg, err, sizeof err);
        assert(host != NULL);

        dp_host_events ev;
        dp_host_inject_key(host, DP_KEY_ENTER, 1);
        dp_host_poll(host, &ev);
        assert((ev.ui_keys & DP_UI_ACTIVATE) != 0u);

        dp_host_poll(host, &ev);
        assert((ev.ui_keys & DP_UI_ACTIVATE) == 0u);

        /* Reconfigure while Enter stays held: next poll must NOT synthesize a phantom edge */
        cfg.screen_width = 240;
        cfg.screen_height = 160;
        assert(dp_host_reconfigure(host, &cfg, err, sizeof err) == 1);
        dp_host_poll(host, &ev);
        assert((ev.ui_keys & DP_UI_ACTIVATE) == 0u);

        /* Release and press again -> edge fires cleanly */
        dp_host_inject_key(host, DP_KEY_ENTER, 0);
        dp_host_poll(host, &ev);
        dp_host_inject_key(host, DP_KEY_ENTER, 1);
        dp_host_poll(host, &ev);
        assert((ev.ui_keys & DP_UI_ACTIVATE) != 0u);
        dp_host_inject_key(host, DP_KEY_ENTER, 0);
        dp_host_poll(host, &ev);

        /* Sub-frame quick mouse down + up in one frame is still captured accurately */
        SDL_Event dn;
        memset(&dn, 0, sizeof dn);
        dn.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        dn.button.button = SDL_BUTTON_LEFT;
        dn.button.x = 120.0f;
        dn.button.y = 80.0f;
        SDL_PushEvent(&dn);

        SDL_Event up;
        memset(&up, 0, sizeof up);
        up.type = SDL_EVENT_MOUSE_BUTTON_UP;
        up.button.button = SDL_BUTTON_LEFT;
        up.button.x = 120.0f;
        up.button.y = 80.0f;
        SDL_PushEvent(&up);

        SDL_Event wh;
        memset(&wh, 0, sizeof wh);
        wh.type = SDL_EVENT_MOUSE_WHEEL;
        wh.wheel.y = -1.0f;
        SDL_PushEvent(&wh);

        dp_host_poll(host, &ev);
        assert(ev.mouse_clicked == 1);
        assert(ev.mouse_wheel_y == -1);

        /* Queued click right before reconfigure is drained so it cannot leak into next screen */
        SDL_PushEvent(&dn);
        assert(dp_host_reconfigure(host, &cfg, err, sizeof err) == 1);
        dp_host_poll(host, &ev);
        assert(ev.mouse_clicked == 0);

        uint64_t last_ns = 0ULL;
        uint32_t dt_ms = 0u;
        dp_host_pace_ui_frame(host, &last_ns, &dt_ms);
        assert(dt_ms == 16u);

        dp_host_close(host);
        printf("host input pacing tests passed\\n");
        return 0;
      }
    `);
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      ...stackFlag,
      '-I', LAUNCHER_DIR,
      ...sdl.cflags,
      '-o', out,
      src,
      join(LAUNCHER_DIR, 'host', 'sdl3.c'),
      join(LAUNCHER_DIR, 'host', 'sdl3_gpu.c'),
      join(LAUNCHER_DIR, 'host', 'gles2.c'),
      join(LAUNCHER_DIR, 'gpu.c'),
      join(LAUNCHER_DIR, 'audio.c'),
      join(LAUNCHER_DIR, 'controls.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      join(LAUNCHER_DIR, 'touch_ui.c'),
      ...sdl.libs,
      '-lm',
    ]);
    if (process.platform === 'win32' && sdl.dllPath && existsSync(sdl.dllPath)) {
      copyFileSync(sdl.dllPath, join(work, 'SDL3.dll'));
    }
    const res = spawnSync(out, [], {
      encoding: 'utf8',
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' },
    });
    assert.equal(res.status, 0, `${out} failed:\n${res.stdout}\n${res.stderr}`);
    assert.ok(res.stdout.includes('host input pacing tests passed'), res.stdout);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test("the cards' recordings decode frame for frame as ffmpeg decodes them, High profile too, and loop", () => {
  const work = join(LOCAL, 'tmp', `launcher-video-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const out = join(work, process.platform === 'win32' ? 'test_video.exe' : 'test_video');
    const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      ...stackFlag,
      '-I', LAUNCHER_DIR,
      '-o', out,
      join(LAUNCHER_DIR, 'test_video.c'),
      join(LAUNCHER_DIR, 'video.c'),
      join(LAUNCHER_DIR, 'h264.c'),
      '-lm',
    ]);
    const res = spawnSync(out, [join(REPO, 'public', 'media')], { encoding: 'utf8' });
    assert.equal(res.status, 0, `${out} failed:\n${res.stdout}\n${res.stderr}`);
    assert.match(res.stdout, /video tests passed \(11 recordings checked against ffmpeg\)/);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('launcher UI primitives, Monocraft font, baked icons, VP8L WebP stills, and native_ui host size pass cleanly', async () => {
  const work = join(LOCAL, 'tmp', `launcher-ui-prims-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const out = join(work, process.platform === 'win32' ? 'test_ui_primitives.exe' : 'test_ui_primitives');
    const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      ...stackFlag,
      '-I', LAUNCHER_DIR,
      '-o', out,
      join(LAUNCHER_DIR, 'test_ui_primitives.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      '-lm',
    ]);
    const mediaDir = join(REPO, 'public', 'media');
    const res = spawnSync(out, [mediaDir], { encoding: 'utf8' });
    assert.equal(res.status, 0, `${out} failed:\n${res.stdout}\n${res.stderr}`);
    assert.ok(res.stdout.includes('ui primitives tests passed'), res.stdout);

    /* Bit-for-bit verification of decoded VP8L stills against sharp/libwebp when available */
    let sharpMod = null;
    try {
      sharpMod = (await import('sharp')).default;
    } catch {
      sharpMod = null;
    }
    if (sharpMod) {
      const seen = new Map();
      for (const line of res.stdout.split(/\r?\n/)) {
        const m = /^WEBP (\S+) (\d+) (\d+) ([0-9a-f]{16})$/.exec(line);
        if (m) seen.set(m[1], { w: Number(m[2]), h: Number(m[3]), hash: m[4] });
      }
      assert.ok(seen.size >= 11, `expected >= 11 decoded WebP stills, got ${seen.size}`);
      for (const [name, got] of seen.entries()) {
        const { data, info } = await sharpMod(join(mediaDir, name))
          .ensureAlpha()
          .raw()
          .toBuffer({ resolveWithObject: true });
        let h = 14695981039346656037n;
        for (let i = 0; i < data.length; i++) {
          h ^= BigInt(data[i]);
          h = (h * 1099511628211n) & 0xFFFFFFFFFFFFFFFFn;
        }
        assert.equal(got.w, info.width, `${name} width`);
        assert.equal(got.h, info.height, `${name} height`);
        assert.equal(got.hash, h.toString(16).padStart(16, '0'), `${name} pixel hash matches libwebp`);
      }
    }

    /* Headless SDL3 host native_ui and dp_host_window_size verification */
    const sdl = sdl3Flags();
    if (!sdl) return;
    const hostSrc = join(work, 'host_native_ui.c');
    const hostOut = join(work, process.platform === 'win32' ? 'host_native_ui.exe' : 'host_native_ui');
    writeFileSync(hostSrc, `
      #include "host/host.h"
      #include <assert.h>
      #include <stdio.h>
      #include <stdlib.h>
      #include <string.h>
      int main(void) {
        dp_host_config cfg;
        memset(&cfg, 0, sizeof cfg);
        cfg.title = "Native UI Host Test";
        cfg.screen_width = 1280;
        cfg.screen_height = 760;
        cfg.window_scale = 1;
        cfg.sound_rate = 48000.0;
        cfg.headless = 1;
        cfg.headless_win_w = 1280;
        cfg.headless_win_h = 760;
        cfg.native_ui = 1;
        char err[256] = {0};
        dp_host *host = dp_host_open(&cfg, err, sizeof err);
        assert(host != NULL);
        int ww = 0, wh = 0;
        dp_host_window_size(host, &ww, &wh);
        assert(ww == 1280 && wh == 760);

        uint32_t *px = (uint32_t *)calloc((size_t)ww * (size_t)wh, sizeof(uint32_t));
        assert(px != NULL);
        dp_frame f = { px, ww, wh, ww };
        assert(dp_host_present(host, &f) == 1);

        dp_host_set_native_ui(host, 0);
        assert(dp_host_present(host, &f) == 1);
        dp_host_set_native_ui(host, 1);
        assert(dp_host_present(host, &f) == 1);

        free(px);
        dp_host_close(host);
        printf("host native ui tests passed\\n");
        return 0;
      }
    `);
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      ...stackFlag,
      '-I', LAUNCHER_DIR,
      ...sdl.cflags,
      '-o', hostOut,
      hostSrc,
      join(LAUNCHER_DIR, 'host', 'sdl3.c'),
      join(LAUNCHER_DIR, 'host', 'sdl3_gpu.c'),
      join(LAUNCHER_DIR, 'host', 'gles2.c'),
      join(LAUNCHER_DIR, 'gpu.c'),
      join(LAUNCHER_DIR, 'audio.c'),
      join(LAUNCHER_DIR, 'controls.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      join(LAUNCHER_DIR, 'touch_ui.c'),
      ...sdl.libs,
      '-lm',
    ]);
    if (process.platform === 'win32' && sdl.dllPath && existsSync(sdl.dllPath)) {
      copyFileSync(sdl.dllPath, join(work, 'SDL3.dll'));
    }
    const hres = spawnSync(hostOut, [], {
      encoding: 'utf8',
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' },
    });
    assert.equal(hres.status, 0, `${hostOut} failed:\n${hres.stdout}\n${hres.stderr}`);
    assert.ok(hres.stdout.includes('host native ui tests passed'), hres.stdout);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('PR 3 web-matching 1280x760 catalog UI handles Systems -> Games drilldown, carousel tabs, search, corners, and frame budget', () => {
  const work = join(LOCAL, 'tmp', `launcher-web-main-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const src = join(work, 'test_web_main.c');
    const out = join(work, process.platform === 'win32' ? 'test_web_main.exe' : 'test_web_main');
    const dlLibs = process.platform === 'linux' ? ['-ldl'] : [];
    const libs = [...dlLibs, '-lm', ...(process.platform === 'win32' ? ['-lbcrypt'] : [])];
    const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];

    writeFileSync(src, `
      #include "catalog_ui.h"
      #include "media.h"
      #include <assert.h>
      #include <stdio.h>
      #include <stdlib.h>
      #include <string.h>
      #include <time.h>
      #ifdef _WIN32
      #include <windows.h>
      #endif

      /* The processor's work this program has used, in no unit: clock() on Windows is the time on the wall, which counts
         the programs beside this one too */
      static double used(void) {
      #ifdef _WIN32
        ULONG64 cycles = 0;
        assert(QueryThreadCycleTime(GetCurrentThread(), &cycles));
        return (double)cycles;
      #else
        return (double)clock();
      #endif
      }

      /* Mixes a frame into another, a pixel at a time, as much of the drawing does. Volatile, so that no compiler does
         several pixels at once and makes the pass cost less than another compiler's */
      static volatile uint32_t mixed[1280 * 760];
      static void plain_pass(const uint32_t *pixels) {
        for (uint32_t i = 0; i < 1280u * 760u; i++) {
          uint32_t a = mixed[i], b = pixels[i], w = i & 255u;
          uint32_t rb = ((a & 0xFF00FFu) * (256u - w) + (b & 0xFF00FFu) * w) >> 8;
          uint32_t g = ((a & 0xFF00u) * (256u - w) + (b & 0xFF00u) * w) >> 8;
          mixed[i] = (rb & 0xFF00FFu) | (g & 0xFF00u);
        }
      }

      int main(int argc, char **argv) {
        const char *media_dir = (argc > 1) ? argv[1] : "";
        dp_catalog *cat = (dp_catalog *)calloc(1u, sizeof *cat);
        dp_catalog_ui *ui = (dp_catalog_ui *)malloc(sizeof *ui);
        assert(cat && ui);
        dp_catalog_init(cat);
        cat->games = (dp_catalog_game *)calloc(3u, sizeof *cat->games);
        cat->capacity = 3u;
        cat->count = 3u;

        snprintf(cat->games[0].game_id, sizeof cat->games[0].game_id, "sonic-advance");
        snprintf(cat->games[0].title, sizeof cat->games[0].title, "Sonic Advance");
        snprintf(cat->games[0].console_id, sizeof cat->games[0].console_id, "gba");
        snprintf(cat->games[0].platform, sizeof cat->games[0].platform, "Game Boy Advance");
        snprintf(cat->games[0].year, sizeof cat->games[0].year, "2001");
        cat->games[0].glow_rgba = 0xFFE07630u;
        cat->games[0].has_glow = 1;
        cat->games[0].achievement_count = 4u;
        cat->games[0].achievements_earned = 2u;
        if (media_dir[0]) {
          (void)dp_media_load_preview("sonic-advance", NULL, NULL, media_dir, &cat->games[0].preview);
        }

        snprintf(cat->games[1].game_id, sizeof cat->games[1].game_id, "ghosts-n-goblins");
        snprintf(cat->games[1].title, sizeof cat->games[1].title, "Ghosts'n Goblins");
        snprintf(cat->games[1].console_id, sizeof cat->games[1].console_id, "nes");
        snprintf(cat->games[1].platform, sizeof cat->games[1].platform, "NES");
        snprintf(cat->games[1].year, sizeof cat->games[1].year, "1986");
        if (media_dir[0]) {
          (void)dp_media_load_preview("ghosts-n-goblins", NULL, NULL, media_dir, &cat->games[1].preview);
        }

        snprintf(cat->games[2].game_id, sizeof cat->games[2].game_id, "sonic-advance-2");
        snprintf(cat->games[2].title, sizeof cat->games[2].title, "Sonic Advance 2");
        snprintf(cat->games[2].console_id, sizeof cat->games[2].console_id, "gba");
        snprintf(cat->games[2].platform, sizeof cat->games[2].platform, "Game Boy Advance");
        snprintf(cat->games[2].year, sizeof cat->games[2].year, "2002");

        dp_catalog_ui_init(ui, cat);
        dp_catalog_ui_set_size(ui, 1280, 760);
        dp_catalog_ui_set_status(ui, 1, 1);

        /* Alphabetical consoles: GBA (sys_sel=0) then NES (sys_sel=1) */
        dp_frame frame;
        dp_catalog_ui_render(ui, cat, &frame);
        assert(frame.width == 1280 && frame.height == 760 && frame.stride_pixels == 1280);
        assert(ui->in_system_view == 0 && ui->sys_sel == 0);

        /* The row stops at its first card and bumps there for 360 ms, as the site's does, and nothing is chosen anew */
        int gidx = -1;
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_LEFT, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE);
        assert(ui->sys_sel == 0 && ui->bump_ms == 1u && ui->bump_dir == -1 && ui->cam_x == 0.0f);
        for (int i = 0; i < 22; i++) dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->bump_ms > 0u);
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->bump_ms == 0u);

        /* Right moves to NES card: the row glides there in 420 ms, fastest at first, the cursor takes hold for 380 */
        assert(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE);
        assert(ui->sys_sel == 1 && strcmp(cat->games[ui->selected].console_id, "nes") == 0);
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->cam_to > 0.0f && ui->cam_x > 0.0f && ui->cam_x < ui->cam_to && ui->grab_ms > 0u);
        for (int i = 0; i < 12; i++) dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->cam_x > ui->cam_to * 0.9f && ui->cam_x < ui->cam_to); /* half the time, nearly all the way */
        for (int i = 0; i < 12; i++) dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->cam_x < ui->cam_to && ui->grab_ms == 0u);
        dp_catalog_ui_tick(ui, cat, 16u);
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->cam_x == ui->cam_to);

        /* and at its last card it stops and bumps the other way; Calm keeps it still */
        assert(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE);
        assert(ui->sys_sel == 1 && ui->bump_ms == 1u && ui->bump_dir == 1);
        ui->bump_ms = 0u;
        ui->motion = DP_MOTION_CALM;
        assert(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE);
        assert(ui->sys_sel == 1 && ui->bump_ms == 0u);
        ui->motion = DP_MOTION_FULL;
        assert(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE);
        assert(ui->in_system_view == 1 && strcmp(ui->filter_console, "nes") == 0);
        assert(ui->pane == DP_CATALOG_VIEW_ROW);

        /* The systems' row gives way to the system's: out to the left for 170 ms, drawn as it was, then the new
           one in from the right for 450; Calm cuts */
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->swap_phase == 1 && ui->swap_dir == 1 && ui->swap_ms == 0u);
        assert(ui->row_old.in_system_view == 0 && ui->row_old.sys_sel == 1);
        dp_catalog_ui_render(ui, cat, &frame);
        assert(ui->in_system_view == 1 && strcmp(ui->filter_console, "nes") == 0); /* drawing the old row leaves the new one be */
        for (int i = 0; i < 10; i++) dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->swap_phase == 1);
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->swap_phase == 2 && ui->swap_ms == 6u);
        for (int i = 0; i < 27; i++) dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->swap_phase == 2);
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->swap_phase == 0);

        /* Bottom-left [Esc <-] corner button at x=18..82 returns to Systems row */
        dp_catalog_ui_render(ui, cat, &frame);
        assert(dp_catalog_ui_step_input(ui, cat, NULL, 0u, 44, 726, 1, &gidx) == DP_CATALOG_ACT_NONE);
        assert(ui->in_system_view == 0 && ui->filter_console[0] == '\\0');

        /* [R] shoulder switches to the Make carousel tab; [L] switches back to Dreamports */
        assert(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_NEXT_PART, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE);
        assert(ui->tab_idx == 1);
        assert(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_PREV_PART, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE);
        assert(ui->tab_idx == 0);

        /* In-place top-bar search via bottom-right Search corner button & click close [Esc x] */
        assert(dp_catalog_ui_step_input(ui, cat, NULL, 0u, 1236, 726, 1, &gidx) == DP_CATALOG_ACT_NONE);
        assert(ui->search_active == 1);
        dp_catalog_ui_handle_text(ui, cat, "ghosts", 0);
        assert(strcmp(cat->games[ui->selected].game_id, "ghosts-n-goblins") == 0);
        assert(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE);
        assert(ui->search_active == 0 && ui->search_query[0] == '\\0');

        /* Steady-state 1280x760 render benchmark with cached glow/thumbs/labels */
        dp_catalog_ui_render(ui, cat, &frame);
        /* What a frame costs is judged against a plain pass over as many pixels, one made right after each frame, so a
           busy or slow computer slows both alike. It was 2.6 to 3.8 passes on every computer measured, quiet or busy,
           and 5.03 or more with each frame drawn twice (#2723) */
        double drawing = 0.0, passes = 0.0;
        for (int i = 0; i < 60; i++) {
          double t0 = used();
          dp_catalog_ui_tick(ui, cat, 16u);
          dp_catalog_ui_render(ui, cat, &frame);
          double t1 = used();
          plain_pass(frame.pixels);
          drawing += t1 - t0;
          passes += used() - t1;
        }
        printf("1280x760 render costs %.2f plain passes a frame\\n", drawing / passes);
        fflush(stdout);
        assert(drawing < 5.0 * passes);

        /* a game's page opens and closes as the site's does: its picture flies in 560 ms and back in 380, its parts
           come in 60 ms apart over 480 each and leave in 160 from wherever they are, and the menu fades under them */
        if (!ui->in_system_view) {
          assert(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE);
        }
        for (int i = 0; i < 60; i++) dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->pane == DP_CATALOG_VIEW_ROW && ui->page_phase == 0 && ui->menu_level == 1.0f);
        int page_game = ui->selected;
        assert(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE);
        assert(ui->pane == DP_CATALOG_VIEW_INSPECT);
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->page_phase == 1 && ui->page_ms == 0u && ui->page_game == page_game);
        assert(ui->menu_level < 0.94f && ui->menu_level > 0.93f);
        dp_catalog_ui_render(ui, cat, &frame);
        assert(ui->pane == DP_CATALOG_VIEW_INSPECT && ui->selected == page_game);
        for (int i = 0; i < 41; i++) {
          dp_catalog_ui_tick(ui, cat, 16u);
          dp_catalog_ui_render(ui, cat, &frame);
        }
        assert(ui->page_phase == 1 && ui->page_ms == 656u && ui->menu_level == 0.0f);
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->page_phase == 0);
        dp_catalog_ui_render(ui, cat, &frame);
        /* closed from rest: every part leaves from its place, and the row is within reach at once */
        assert(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE);
        assert(ui->pane == DP_CATALOG_VIEW_ROW && ui->selected == page_game);
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->page_phase == 2 && ui->page_ms == 0u && ui->page_open_ms == 660u);
        for (int i = 0; i < 23; i++) {
          dp_catalog_ui_render(ui, cat, &frame);
          assert(ui->pane == DP_CATALOG_VIEW_ROW && ui->selected == page_game);
          dp_catalog_ui_tick(ui, cat, 16u);
        }
        assert(ui->page_phase == 2 && ui->page_ms == 368u && ui->menu_level == 1.0f);
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->page_phase == 0);
        /* closed while still coming in: it leaves from where it had got to (#1209) */
        assert(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE);
        for (int i = 0; i < 5; i++) dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->page_phase == 1 && ui->page_ms == 64u);
        assert(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE);
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->page_phase == 2 && ui->page_ms == 0u && ui->page_open_ms == 64u);
        dp_catalog_ui_render(ui, cat, &frame);
        for (int i = 0; i < 40; i++) dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->page_phase == 0 && ui->menu_level == 1.0f);
        /* Calm: the page only fades, in 160 ms and out in 120, and the row is back 60 ms after it starts to go */
        ui->motion = DP_MOTION_CALM;
        assert(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE);
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->page_phase == 1 && ui->menu_level == 0.0f);
        for (int i = 0; i < 9; i++) {
          dp_catalog_ui_render(ui, cat, &frame);
          dp_catalog_ui_tick(ui, cat, 16u);
        }
        assert(ui->page_phase == 1 && ui->page_ms == 144u);
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->page_phase == 0);
        assert(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE);
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->page_phase == 2 && ui->menu_level == 0.0f);
        for (int i = 0; i < 3; i++) dp_catalog_ui_tick(ui, cat, 16u);
        dp_catalog_ui_render(ui, cat, &frame);
        assert(ui->page_ms == 48u && ui->menu_level == 0.0f);
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->page_phase == 2 && ui->menu_level == 1.0f);
        for (int i = 0; i < 3; i++) dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->page_phase == 2 && ui->page_ms == 112u);
        dp_catalog_ui_tick(ui, cat, 16u);
        assert(ui->page_phase == 0);
        ui->motion = DP_MOTION_FULL;

        dp_catalog_ui_free(ui);
        dp_catalog_free(cat);
        free(ui);
        free(cat);
        printf("web main screen tests passed\\n");
        return 0;
      }
    `);

    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      ...stackFlag,
      '-I', LAUNCHER_DIR,
      '-o', out,
      src,
      join(LAUNCHER_DIR, 'catalog.c'),
      join(LAUNCHER_DIR, 'catalog_ui.c'),
      join(LAUNCHER_DIR, 'video.c'),
      join(LAUNCHER_DIR, 'h264.c'),
      join(LAUNCHER_DIR, 'labels_bg.c'),
      join(LAUNCHER_DIR, 'label_scenes.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'loader.c'),
      join(LAUNCHER_DIR, 'verify.c'),
      join(LAUNCHER_DIR, 'ed25519.c'),
      join(LAUNCHER_DIR, 'profile.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'achievements.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      ...libs,
    ]);

    const res = spawnSync(out, [join(REPO, 'public', 'media')], { encoding: 'utf8' });
    assert.equal(res.status, 0, `${out} failed:\n${res.stdout}\n${res.stderr}`);
    assert.ok(res.stdout.includes('web main screen tests passed'), res.stdout);
    const catalogUiSrc = readFileSync(join(LAUNCHER_DIR, 'catalog_ui.c'), 'utf8');
    assert.equal(catalogUiSrc.includes('FONT5X7'), false, 'catalog_ui.c must not use legacy 5x7 font');
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('launcher overlay UIs and Inspect ViewBar render at native 1280x760 with Monocraft, hover, scroll, and zero leaks', () => {
  const work = join(LOCAL, 'tmp', `launcher-overlay-native-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];
    const libs = [
      '-lm',
      ...(process.platform === 'linux' ? ['-ldl'] : []),
      ...(process.platform === 'win32' ? ['-lbcrypt'] : []),
    ];
    const srcs = [
      join(LAUNCHER_DIR, 'test_overlay_native.c'),
      join(LAUNCHER_DIR, 'catalog.c'),
      join(LAUNCHER_DIR, 'catalog_ui.c'),
      join(LAUNCHER_DIR, 'video.c'),
      join(LAUNCHER_DIR, 'h264.c'),
      join(LAUNCHER_DIR, 'labels_bg.c'),
      join(LAUNCHER_DIR, 'label_scenes.c'),
      join(LAUNCHER_DIR, 'settings_ui.c'),
      join(LAUNCHER_DIR, 'about_ui.c'),
      join(LAUNCHER_DIR, 'profile_ui.c'),
      join(LAUNCHER_DIR, 'setup_ui.c'),
      join(LAUNCHER_DIR, 'controls.c'),
      join(LAUNCHER_DIR, 'controls_ui.c'),
      join(LAUNCHER_DIR, 'achievements.c'),
      join(LAUNCHER_DIR, 'achievements_ui.c'),
      join(LAUNCHER_DIR, 'downloads.c'),
      join(LAUNCHER_DIR, 'downloads_ui.c'),
      join(LAUNCHER_DIR, 'viewer.c'),
      join(LAUNCHER_DIR, 'viewer_ui.c'),
      join(LAUNCHER_DIR, 'report.c'),
      join(LAUNCHER_DIR, 'report_ui.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'loader.c'),
      join(LAUNCHER_DIR, 'verify.c'),
      join(LAUNCHER_DIR, 'ed25519.c'),
      join(LAUNCHER_DIR, 'profile.c'),
      join(LAUNCHER_DIR, 'profile_archive.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'net.c'),
    ];
    const out = join(work, process.platform === 'win32' ? 'test_overlay_native.exe' : 'test_overlay_native');
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      ...stackFlag,
      '-I', LAUNCHER_DIR,
      '-o', out,
      ...srcs,
      join(LAUNCHER_DIR, 'theme.c'),
      ...launcherNetLibs(),
      ...libs,
    ]);
    const res = spawnSync(out, [], { encoding: 'utf8' });
    assert.equal(res.status, 0, `${out} failed:\n${res.stdout}\n${res.stderr}`);
    assert.ok(res.stdout.includes('overlay native 1280x760 tests passed'), res.stdout);

    if (process.platform !== 'win32') {
      const clangChk = spawnSync('clang', ['--version'], { encoding: 'utf8' });
      if (clangChk.status === 0) {
        const sanBin = join(work, 'test_overlay_native_san');
        const sanBuild = spawnSync('clang', [
          '-std=c11', '-O1', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
          '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
          '-I', LAUNCHER_DIR,
          '-o', sanBin,
          ...srcs,
          join(LAUNCHER_DIR, 'theme.c'),
          ...launcherNetLibs(),
          ...libs,
        ], { encoding: 'utf8' });
        assert.equal(sanBuild.status, 0, `clang ASan+UBSan build failed:\n${sanBuild.stderr}`);
        const sanRun = spawnSync(sanBin, [], { encoding: 'utf8' });
        assert.equal(sanRun.status, 0, `clang ASan+UBSan run failed:\n${sanRun.stdout}\n${sanRun.stderr}`);
        assert.ok(sanRun.stdout.includes('overlay native 1280x760 tests passed'), sanRun.stdout);
      }
    }

    for (const f of ['settings_ui.c', 'about_ui.c', 'profile_ui.c', 'setup_ui.c', 'controls_ui.c', 'achievements_ui.c', 'downloads_ui.c', 'viewer_ui.c', 'report_ui.c', 'pause_ui.c']) {
      const s = readFileSync(join(LAUNCHER_DIR, f), 'utf8');
      assert.equal(s.includes('FONT5X7'), false, `${f} must not use legacy 5x7 font`);
    }
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('in-game Settings sheet pauses cleanly on H or View+Menu, toggles settings, confirms quit, and leaves A+B+Select+Start soft reset untouched', async () => {
  const work = join(LOCAL, 'tmp', `launcher-pause-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];
    const libs = [
      '-lm',
      ...(process.platform === 'linux' ? ['-ldl'] : []),
      ...(process.platform === 'win32' ? ['-lbcrypt'] : []),
    ];
    const unitSrcs = [
      join(LAUNCHER_DIR, 'test_pause.c'),
      join(LAUNCHER_DIR, 'pause_ui.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'touch_ui.c'),
      join(LAUNCHER_DIR, 'controls.c'),
      join(LAUNCHER_DIR, 'theme.c'),
    ];
    const unitBin = join(work, process.platform === 'win32' ? 'test_pause.exe' : 'test_pause');
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      ...stackFlag,
      '-I', LAUNCHER_DIR,
      '-o', unitBin,
      ...unitSrcs,
      ...libs,
    ]);
    const unitRun = spawnSync(unitBin, [], { encoding: 'utf8' });
    assert.equal(unitRun.status, 0, `${unitBin} failed:\n${unitRun.stdout}\n${unitRun.stderr}`);
    assert.ok(unitRun.stdout.includes('test_pause ok'), unitRun.stdout);

    if (process.platform !== 'win32') {
      const clangChk = spawnSync('clang', ['--version'], { encoding: 'utf8' });
      if (clangChk.status === 0) {
        const sanBin = join(work, 'test_pause_san');
        const sanBuild = spawnSync('clang', [
          '-std=c11', '-O1', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
          '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
          '-I', LAUNCHER_DIR,
          '-o', sanBin,
          ...unitSrcs,
          ...libs,
        ], { encoding: 'utf8' });
        assert.equal(sanBuild.status, 0, `clang ASan+UBSan build failed:\n${sanBuild.stderr}`);
        const sanRun = spawnSync(sanBin, [], { encoding: 'utf8' });
        assert.equal(sanRun.status, 0, `clang ASan+UBSan run failed:\n${sanRun.stdout}\n${sanRun.stderr}`);
        assert.ok(sanRun.stdout.includes('test_pause ok'), sanRun.stdout);
      }
    }

    if (!sdl3Flags()) return;

    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    const kit = cKit('made-up');
    const gameSrc = join(work, 'pause_game.c');
    writeFileSync(gameSrc, `
#include "console.h"
#include <stdint.h>

static uint32_t frame_no;
static uint32_t last_buttons;
static int palette_on;
static int view_w = SCREEN_W;
static int view_h = SCREEN_H;

void dp_vblank_keys(uint32_t keys) { (void)keys; }
void dp_sound_output(int rate, int raw) { (void)rate; (void)raw; }

void dp_extra_set(uint32_t index, int32_t enabled) {
  if (index == 0) palette_on = enabled ? 1 : 0;
}

int dp_view_set(int width, int height) {
  if (width > 0 && height > 0) {
    view_w = width;
    view_h = height;
    return 1;
  }
  return 0;
}

void game_start(void) {
  frame_no = 0;
  last_buttons = 0;
  view_w = SCREEN_W;
  view_h = SCREEN_H;
}

void game_step(uint32_t buttons) {
  frame_no++;
  last_buttons = buttons;
}

void game_draw(void) {
  uint32_t *px = kit_screen(view_w, view_h);
  uint32_t bg = palette_on ? 0xFF205030u : 0xFF102030u;
  for (int i = 0; i < view_w * view_h; i++) px[i] = bg;
  px[0] = 0xFF000000u | (frame_no & 0x00FFFFFFu);
  px[1] = 0xFF000000u | (last_buttons & 0x00FFFFFFu);
}

void game_sound(float *left, float *right, int count) {
  for (int i = 0; i < count; i++) {
    left[i] = 0.0f;
    right[i] = 0.0f;
  }
}
`);
    const copyBytes = Buffer.from('PAUSE-TEST-GBA-ROM');
    const copySha1 = createHash('sha1').update(copyBytes).digest('hex');
    const copyPath = join(work, 'pause-test.gba');
    writeFileSync(copyPath, copyBytes);

    const meta = {
      gameId: 'pause-test-gba',
      title: 'Pause Test Game',
      consoleId: 'gba',
      consoleName: 'Game Boy Advance',
      screenWidth: 64,
      screenHeight: 48,
      frameTicks: 1,
      frameClock: 60,
      soundRate: 48000,
      hasTouch: false,
      usesDisc: false,
      buttons: ['A', 'B', 'L', 'R', 'SELECT', 'START', 'UP', 'DOWN', 'LEFT', 'RIGHT'],
      copies: [
        {
          id: 'main',
          label: 'Game Cartridge',
          kind: 'cartridge',
          required: true,
          extensions: '.gba',
          maxBytes: 1024 * 1024,
          versions: [{ name: 'Test', sha1: copySha1, title: 'PAUSETEST', code: 'PT', sizeBytes: copyBytes.length }],
        },
      ],
      extras: [
        { id: 'palette', name: 'Alt Palette', description: 'Live extra toggle.', needsCopy: null, defaultOn: false },
        { id: 'widescreen', name: 'Widescreen', description: 'Wider viewport.', needsCopy: null, defaultOn: false },
      ],
      hasExtraSet: true,
      hasViewSet: true,
    };

    const modDir = join(work, 'mods');
    const entriesDir = join(work, 'entries');
    const profDir = join(work, 'profile');
    mkdirSync(modDir, { recursive: true });
    mkdirSync(join(entriesDir, 'pause-test-gba'), { recursive: true });
    const modPath = join(modDir, `pause-test-gba${ext}`);
    await buildModule([...kit.launcherHost.direct, gameSrc], modPath, { folders: kit.folders, meta });

    writeFileSync(join(entriesDir, 'pause-test-gba', 'entry.md'), [
      '---',
      'title: Pause Test Game',
      'platform: Game Boy Advance',
      'needs: GBA ROM',
      'ownCopy:',
      '  confirm: I own Pause Test Game',
      '---',
    ].join('\n'));

    const envDummy = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };
    const uiFrameBytes = 8 + 640 * 400 * 4;
    const gameFrameBytes = 8 + 64 * 48 * 4;

    // (a) Direct launch with --hold-key H opens the in-game Settings sheet, dumps it, and resumes cleanly for 3 frames.
    const hPauseDump = join(work, 'pause-h.bin');
    const hGameDump = join(work, 'game-h.bin');
    const hRun = spawnSync(launcher, [
      modPath, copyPath,
      '--allow-unsigned', '--headless', '--profile', profDir,
      '--hold-key', 'H', '--dump-pause', hPauseDump, '--ui-keys', 'A',
      '--dump', hGameDump, '--frames', '3',
    ], { encoding: 'utf8', env: envDummy, timeout: 15000 });
    assert.equal(hRun.status, 0, hRun.stderr);
    const hPauseRaw = readFileSync(hPauseDump);
    assert.equal(hPauseRaw.readUInt32LE(0), 640);
    assert.equal(hPauseRaw.readUInt32LE(4), 400);
    assert.ok(hPauseRaw.length >= uiFrameBytes);
    const hGameRaw = readFileSync(hGameDump);
    assert.equal(hGameRaw.length, 3 * gameFrameBytes);
    assert.equal(hGameRaw.readUInt32LE(2 * gameFrameBytes + 8), 0xFF000003);

    // (b) Catalog launch + View+Menu (BACK+START): pauses without leaking BACK/START, confirms Quit back to catalog, exits cleanly.
    const catPauseDump = join(work, 'pause-pad.bin');
    const catGameDump = join(work, 'game-pad.bin');
    const catRun = spawnSync(launcher, [
      '--allow-unsigned', '--headless',
      '--modules-dir', modDir, '--entries-dir', entriesDir, '--profile', profDir,
      '--hold-pad', 'BACK', '--hold-pad', 'START',
      '--dump-pause', catPauseDump, '--dump', catGameDump, '--frames', '3',
      '--ui-keys', 'APDADABB',
    ], { encoding: 'utf8', env: envDummy, timeout: 15000 });
    assert.equal(catRun.status, 0, catRun.stderr);
    const catPauseRaw = readFileSync(catPauseDump);
    assert.equal(catPauseRaw.readUInt32LE(0), 640);
    assert.equal(catPauseRaw.readUInt32LE(4), 400);
    assert.ok(catPauseRaw.length >= 4 * uiFrameBytes, `expected Settings+Quit frames, got ${catPauseRaw.length} bytes`);
    assert.equal(existsSync(catGameDump) ? readFileSync(catGameDump).length : 0, 0, 'BACK+START must pause immediately before stepping the game');

    // (c) A+B+View+Menu (BACK+START) preserves GBA soft reset and delivers all 4 buttons (0x001 | 0x002 | 0x004 | 0x008 = 0x00F).
    const softDump = join(work, 'game-softreset.bin');
    const softRun = spawnSync(launcher, [
      modPath, copyPath,
      '--allow-unsigned', '--headless', '--profile', profDir, '--no-remember',
      '--hold-pad', 'A', '--hold-pad', 'B', '--hold-pad', 'BACK', '--hold-pad', 'START',
      '--dump', softDump, '--frames', '2',
    ], { encoding: 'utf8', env: envDummy, timeout: 15000 });
    assert.equal(softRun.status, 0, softRun.stderr);
    const softRaw = readFileSync(softDump);
    assert.equal(softRaw.length, 2 * gameFrameBytes);
    assert.equal(softRaw.readUInt32LE(8), 0xFF000001);
    assert.equal(softRaw.readUInt32LE(12), 0xFF00000F);

    // (d) Wideview module support + literal 1x default: --extra widescreen=1 resizes the module viewport to 480x270 in a 1280x760 window.
    const wideDump = join(work, 'game-wide.bin');
    const wideRun = spawnSync(launcher, [
      modPath, copyPath,
      '--allow-unsigned', '--headless', '--profile', profDir, '--no-remember',
      '--window-size', '1280x760', '--extra', 'widescreen=1',
      '--dump', wideDump, '--frames', '2',
    ], { encoding: 'utf8', env: envDummy, timeout: 15000 });
    assert.equal(wideRun.status, 0, wideRun.stderr);
    const wideRaw = readFileSync(wideDump);
    const wideFrameBytes = 8 + 480 * 270 * 4;
    assert.equal(wideRaw.length, 2 * wideFrameBytes);
    assert.equal(wideRaw.readUInt32LE(0), 480);
    assert.equal(wideRaw.readUInt32LE(4), 270);

    // (e) Under touch buttons the wider view is what they leave room for at the size the original screen has there: 16 of a phone's
    // pixels for each of its own held upright, and 22 on its side. Turned on or off in the sheet, it's so from the next frame. The switch
    // is the third row from the end there, with no Resolution between Sound and Button opacity.
    for (const [size, viewW, viewH] of [['1080x2400', 66, 102], ['2400x1080', 108, 48]]) {
      for (const [atFirst, inSheet, w, h] of [[1, null, viewW, viewH], [0, 1, viewW, viewH], [1, 0, 64, 48]]) {
        const name = `${size} widescreen ${atFirst}${inSheet == null ? '' : `, then ${inSheet} in the sheet`}`;
        const touchDump = join(work, 'game-touch.bin');
        const touchRun = spawnSync(launcher, [
          modPath, copyPath,
          '--allow-unsigned', '--headless', '--profile', join(work, 'profile-touch'), '--no-remember',
          '--window-size', size, '--ui-scale', '2.625', '--touch-controls', 'on', '--extra', `widescreen=${atFirst}`,
          ...(inSheet == null ? [] : ['--hold-key', 'H', '--ui-keys', 'UUUAB']),
          '--dump', touchDump, '--frames', '2',
        ], { encoding: 'utf8', env: envDummy, timeout: 15000 });
        assert.equal(touchRun.status, 0, `${name}: ${touchRun.stderr}`);
        const touchRaw = readFileSync(touchDump);
        const touchFrameBytes = 8 + w * h * 4;
        assert.equal(touchRaw.length, 2 * touchFrameBytes, name);
        for (const at of [0, touchFrameBytes]) {
          assert.deepEqual([touchRaw.readUInt32LE(at), touchRaw.readUInt32LE(at + 4)], [w, h], name);
        }
      }
    }

    // (f) The second row from the end picks the game's size. Where the touch buttons say how large it is, there's no such row and it's
    // Sound, and the size picked before is kept for a game played without them.
    for (const [touch, scale, muted] of [['off', '3x', 0], ['auto', '3x', 0], ['on', '2x', 1]]) {
      const rowsProf = join(work, `profile-rows-${touch}`);
      mkdirSync(rowsProf);
      writeFileSync(join(rowsProf, 'settings.tsv'), 'dp-settings-v1\ndisplay_scale\t2x\n');
      const rowsRun = spawnSync(launcher, [
        modPath, copyPath,
        '--allow-unsigned', '--headless', '--profile', rowsProf, '--no-remember',
        '--touch-controls', touch, '--hold-key', 'H', '--ui-keys', 'UUAB', '--frames', '1',
      ], { encoding: 'utf8', env: envDummy, timeout: 15000 });
      assert.equal(rowsRun.status, 0, rowsRun.stderr);
      const kept = readFileSync(join(rowsProf, 'settings.tsv'), 'utf8');
      assert.match(kept, new RegExp(`^display_scale\\t${scale}$`, 'm'), `touch buttons ${touch}: the size picked`);
      assert.match(kept, new RegExp(`^muted\\t${muted}$`, 'm'), `touch buttons ${touch}: sound`);
    }

    // (g) Extras-support symbol accurately distinguishes modules implementing dp_extra_set from unfinished C ports.
    if (process.platform !== 'win32') {
      const noExtSrc = join(work, 'noext_game.c');
      writeFileSync(noExtSrc, `
#include "console.h"
void dp_vblank_keys(uint32_t keys) { (void)keys; }
void dp_sound_output(int rate, int raw) { (void)rate; (void)raw; }
void game_start(void) {}
void game_step(uint32_t buttons) { (void)buttons; }
void game_draw(void) { kit_screen(SCREEN_W, SCREEN_H); }
void game_sound(float *left, float *right, int count) { (void)left; (void)right; (void)count; }
`);
      const noExtMeta = { ...meta, gameId: 'noext-test', hasExtraSet: false, hasViewSet: false };
      const noExtMod = join(work, `noext${ext}`);
      await buildModule([...kit.launcherHost.direct, noExtSrc], noExtMod, { folders: kit.folders, meta: noExtMeta });

      const probeSrc = join(work, 'probe_syms.c');
      const probeBin = join(work, 'probe_syms');
      writeFileSync(probeSrc, `
#include <dlfcn.h>
#include <stdio.h>
static int query(const char *path, const char *sym) {
  void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!h) return -1;
  int (*fn)(void) = (int (*)(void))dlsym(h, sym);
  int r = fn ? fn() : -2;
  dlclose(h);
  return r;
}
int main(int argc, char **argv) {
  if (argc < 3) return 2;
  int sup1 = query(argv[1], "dp_module_extras_supported");
  int sup0 = query(argv[2], "dp_module_extras_supported");
  if (sup1 != 1 || sup0 != 0) {
    fprintf(stderr, "unexpected extras support: %d vs %d\\n", sup1, sup0);
    return 1;
  }
  return 0;
}
`);
      runCompile(['-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-o', probeBin, probeSrc, ...(process.platform === 'linux' ? ['-ldl'] : [])]);
      const probeRun = spawnSync(probeBin, [modPath, noExtMod], { encoding: 'utf8' });
      assert.equal(probeRun.status, 0, probeRun.stderr || probeRun.stdout);
    }
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('the launcher draws its full-size screens with no window, and each matches its reference picture', () => {
  if (!sdl3Flags()) return;
  const work = join(LOCAL, 'tmp', 'launcher-look-test');
  // a screen that differs stays in `work` beside a picture of where, which the launcher's workflow keeps
  let differs = true;
  try {
    // every screen drawn as a window of 1280 by 760 shows it, held to launcher/look/<screen>.png
    const results = checkLook({ work });
    assert.equal(results.length, SCREENS.length);
    differs = results.some(result => !result.same);
    assert.deepEqual(results.filter(result => !result.same), [], 'a screen differs: node launcher/look.mjs says which, and --write keeps a change that is meant');

    // a picture is found different by a moved edge, and not by a blend's last bit
    const kept = { width: LOOK_WIDTH, height: LOOK_HEIGHT, rgba: new Uint8Array(LOOK_WIDTH * LOOK_HEIGHT * 4).fill(200) };
    const lastBit = { ...kept, rgba: kept.rgba.map(v => v + 1) };
    assert.equal(compare(lastBit, kept).same, true);
    assert.equal(compare(lastBit, kept).different, 0);
    const moved = { ...kept, rgba: Uint8Array.from(kept.rgba) };
    for (let y = 100; y < 110; y++) for (let x = 100; x < 100 + LOOK_PIXEL_SLACK; x++) moved.rgba[(y * LOOK_WIDTH + x) * 4] = 20;
    assert.equal(compare(moved, kept).same, false);
    assert.equal(compare(moved, kept).different, 10 * LOOK_PIXEL_SLACK);
    assert.equal(compare({ width: 640, height: 400, rgba: new Uint8Array(640 * 400 * 4) }, kept).same, false);
  } finally {
    if (!differs) rmSync(work, { recursive: true, force: true });
  }
});

test('a finger scrolls every panel of the launcher and presses nothing on the way, and a tap still presses', () => {
  if (!sdl3Flags()) return;
  const work = join(LOCAL, 'tmp', `launcher-finger-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(join(work, 'modules'), { recursive: true });
  try {
    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    // a made-up game with more extras, achievements and facts than a phone shows at once
    const copy = join(work, 'copy.bin');
    writeFileSync(copy, Buffer.alloc(1024, 7));
    const list = (n, line) => Array.from({ length: n }, (_, i) => line(i)).join('\n');
    const source = join(work, 'finger.c'), module = join(work, 'modules', `finger${ext}`);
    writeFileSync(source, `
#include "module.h"
#include <string.h>
static const char *BUTTONS[] = { "A", "B", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT", "L", "R" };
static const dp_copy_version VERSIONS[] = { { "Any", "${createHash('sha1').update(readFileSync(copy)).digest('hex')}", "Made up", "MADE", 1024u } };
static const dp_copy_slot COPIES[] = { { "main", "Made-up copy", DP_COPY_CARTRIDGE, 1, ".bin", 4096u, VERSIONS, 1u } };
static const dp_extra_desc EXTRAS[] = {
${list(12, i => `  { "extra-${i}", "Made-up extra ${i}", "What number ${i} adds to the game.", NULL, 0 },`)}
};
static const dp_achievement_desc TROPHIES[] = {
${list(20, i => `  { "trophy-${i}", "Made-up trophy ${i}", "For the thing number ${i}.", 0 },`)}
};
static const dp_asset_fact FACTS[] = {
${list(24, i => `  { "Made-up fact ${i}", "Its value is ${i * 7}" },`)}
};
static const dp_module_info INFO = {
  "finger", "Finger Test", "gba", "Game Boy Advance", "direct",
  240, 160, 1, 60, 48000.0, 0, 0, BUTTONS, 10u, COPIES, 1u, EXTRAS, 12u, TROPHIES, 20u
};
static uint32_t px[240 * 160];
static const dp_module_info *m_info(void) { return &INFO; }
static int m_path(const char *p) { (void)p; return 1; }
static void m_save(dp_save_notify_fn fn, void *u) { (void)fn; (void)u; }
static void m_unlock(dp_unlock_notify_fn fn, void *u) { (void)fn; (void)u; }
static uint32_t m_none(void) { return 0u; }
static void m_words(const char *w) { (void)w; }
static int m_attach(const char *id, const char *p) { (void)id; (void)p; return 1; }
static int m_yes(const char *id) { (void)id; return 1; }
static int m_no(const char *id) { (void)id; return 0; }
static int m_set(const char *id, int on) { (void)id; (void)on; return 1; }
static void m_rate(int r, int raw) { (void)r; (void)raw; }
static int m_start(void) { return 1; }
static int m_step(const dp_input *in) { (void)in; return 1; }
static int m_draw(dp_frame *out) { out->pixels = px; out->width = 240; out->height = 160; out->stride_pixels = 240; return 1; }
static int m_sound(float *l, float *r, int n) { memset(l, 0, (size_t)n * sizeof *l); memset(r, 0, (size_t)n * sizeof *r); return 1; }
static int m_stopped(void) { return 0; }
static const char *m_error(void) { return NULL; }
static void m_nothing(void) {}
static const dp_module_api API = {
  DP_MODULE_ABI_VERSION, sizeof(dp_module_api), m_info, m_path, m_save, m_unlock, m_none, m_none, m_words, m_attach,
  m_yes, m_yes, m_no, m_set, m_rate, m_start, m_step, m_draw, m_sound, m_stopped, m_error, m_nothing, m_nothing
};
DP_MODULE_API int dp_module_describe(uint32_t host, uint32_t *mod, const dp_module_api **api) {
  if (mod) *mod = DP_MODULE_ABI_VERSION;
  if (api) *api = &API;
  return host == DP_MODULE_ABI_VERSION ? 1 : 0;
}
DP_MODULE_API const dp_asset_bundle *dp_module_assets(const char *path) {
  static dp_asset_bundle bundle;
  (void)path;
  bundle.struct_size = sizeof bundle;
  bundle.facts = FACTS;
  bundle.fact_count = 24u;
  return &bundle;
}
`);
    const shared = process.platform === 'win32' ? ['-shared']
      : process.platform === 'darwin' ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden'] : ['-shared', '-fPIC', '-fvisibility=hidden'];
    runCompile(['-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-DDP_MODULE_BUILDING', ...shared, '-I', LAUNCHER_DIR, '-o', module, source]);

    const W = 384, PULL = 96, X = 190;
    const profile = join(work, 'profile');
    /** Runs a panel with the script's lines, giving its pictures from the last on: what is written in each row of pixels. */
    const run = (args, dump, lines, H = 480) => {
      const script = join(work, 'script.txt'), bin = join(work, 'dump.bin');
      writeFileSync(script, `${lines.join('\n')}\n`);
      const res = spawnSync(launcher, [
        ...args, '--allow-unsigned', '--headless', '--frames', '400', '--profile', profile, '--ui-size', `${W}x${H}`,
        '--ui-scale', '1', '--system-theme', 'light', '--ui-script', script, `--dump-${dump}`, bin,
      ], { encoding: 'utf8', timeout: 60000, env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' } });
      assert.equal(res.status, 0, `${args.join(' ')}: ${res.stderr || res.stdout}`);
      const raw = readFileSync(bin), size = 8 + W * H * 4;
      rmSync(bin);
      assert.ok(raw.length > 0 && raw.length % size === 0 && raw.readUInt32LE(0) === W && raw.readUInt32LE(4) === H, `${dump}: ${raw.length} bytes`);
      return at => {
        const from = raw.length - (at + 1) * size + 8;
        return Array.from({ length: H }, (_, y) => {
          let row = '';
          for (let x = 20; x < W - 20; x++) row += raw[from + (y * W + x) * 4 + 1] < 110 ? '#' : ' ';
          return row.trimEnd();
        });
      };
    };
    /** How far what is written between the title and the bottom bar went up from one picture to the other. */
    const wentUp = (before, after, top = 110) => {
      let best = 0, most = 0;
      for (let d = -200; d <= 200; d++) {
        let same = 0;
        for (let y = top; y < after.length - 90; y++) if (after[y] && after[y] === before[y + d]) same++;
        if (same > most || (same === most && Math.abs(d) < Math.abs(best))) [most, best] = [same, d];
      }
      assert.ok(most >= 20, `only ${most} rows of one picture are in the other`);
      return best;
    };
    const settings = () => existsSync(join(profile, 'settings.tsv')) ? readFileSync(join(profile, 'settings.tsv'), 'utf8') : '';

    const game = [module, copy], catalog = ['--modules-dir', join(work, 'modules'), '--entries-dir', join(work, 'none'), '--media-dir', join(work, 'none')];
    const inGame = [...game, '--hold-key', 'h', '--touch-controls', 'on'];
    for (const [name, args, dump, { open = [], tall = 480, top, up = PULL - 8 } = {}] of [
      ['Settings', ['--settings'], 'settings'],
      ['About', ['--about'], 'about'],
      ['Profile', ['--show-profile'], 'profile'],
      ['Controls', ['--controls'], 'controls'],
      ["Get Dreamports' sources", ['--get-games', '--source', join(work, 'none')], 'downloads', { open: ['key s'], tall: 320 }],
      ["a game's page", catalog, 'catalog', { open: ['key Enter', 'key Enter', 'wait 60'] }],
      ['choosing a copy', [...game, '--setup'], 'setup'],
      ['Achievements', [...game, '--achievements'], 'achievements'],
      // its facts go by whole ones, of which this takes one with it
      ['the asset viewer', [...game, '--viewer'], 'viewer', { top: 250, up: 50 }],
      ['Settings in a game', inGame, 'pause'],
      ['Report a problem', inGame, 'report', { open: [...Array(5).fill('key ArrowDown'), 'key Enter'], tall: 320, top: 60 }],
    ]) {
      rmSync(profile, { recursive: true, force: true });
      run(args, dump, [...open, 'wait 10'], tall);
      const kept = settings();
      rmSync(profile, { recursive: true, force: true });
      const from = tall - 150;
      const picture = run(args, dump, [
        ...open, 'wait 3', `touch down ${X} ${from}`, 'wait 2',
        ...Array.from({ length: 16 }, (_, i) => `touch move ${X} ${from - (i + 1) * (PULL / 16)}`), 'wait 6',
        `touch up ${X} ${from - PULL}`, 'wait 6',
      ], tall);
      // the rows go as far as the finger, less what it takes to tell a pull from a tap
      assert.equal(wentUp(picture(2 + 1 + 16 + 6 + 1 + 6), picture(0), top), up, `${name} went up by as much as the finger`);
      assert.equal(settings(), kept, `${name}: the pull changed a setting`);
    }

    // a finger that lifts about where it landed presses the row, as it lifts; Menu sounds is the first one in Settings
    const press = ['wait 3', 'touch down 330 154', 'wait 2', 'touch move 333 156', 'wait 2'];
    rmSync(profile, { recursive: true, force: true });
    run(['--settings'], 'settings', press);
    assert.doesNotMatch(settings(), /^menu_sounds\t1$/m, 'nothing is pressed while the finger is down');
    run(['--settings'], 'settings', [...press, 'touch up 333 156', 'wait 2']);
    assert.match(settings(), /^menu_sounds\t1$/m, 'the row is pressed as it lifts');

    // one that lets go while moving sends the rows on, and one put on them then stops them there
    const flick = ['wait 3', 'touch down 190 330', ...[324, 318, 312, 306, 300].map(y => `touch move 190 ${y}`), 'touch up 190 300'];
    const glided = run(['--about'], 'about', [...flick, 'wait 150']), far = wentUp(glided(157), glided(0));
    assert.ok(far > 100 && far < 170, `the rows went ${far} up, of which the finger took them 22`);
    const stopped = run(['--about'], 'about', [...flick, 'wait 8', 'touch down 190 200', 'wait 9', 'touch up 190 200', 'wait 9']);
    const before = wentUp(stopped(20 + 7), stopped(20)), after = wentUp(stopped(19), stopped(0));
    assert.ok(before > 10, `they were still going, ${before} in 7 pictures`);
    assert.equal(after, 0, 'and went no further');
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('the launcher opens where and as it was left, and a run with no window leaves that alone', () => {
  if (!sdl3Flags()) return;
  const work = join(LOCAL, 'tmp', `launcher-window-${process.pid}`);
  const modules = join(work, 'modules');
  const profile = join(work, 'profile');
  const kept = join(profile, 'window.tsv');
  rmSync(work, { recursive: true, force: true });
  mkdirSync(modules, { recursive: true });
  try {
    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    // the window is a shown one on SDL's own made-up screen, 1024 by 768, so nothing opens on the desktop
    const settings = (keys, ...words) => {
      const run = spawnSync(launcher, ['--allow-unsigned', '--modules-dir', modules, '--profile', profile, '--settings', '--ui-keys', keys, ...words], {
        encoding: 'utf8',
        timeout: 60_000,
        env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy', SDL_RENDER_DRIVER: 'software' },
      });
      assert.equal(run.status, 0, run.stderr);
      return existsSync(kept) ? readFileSync(kept, 'utf8') : '';
    };
    const fullScreen = 'DDDDDDDDDA....'; // down to Full screen, and pressed
    assert.equal(settings('....'), '', 'a window nobody touched has nothing to keep');
    const filled = settings(fullScreen);
    assert.match(filled, /^dp-window-v1\nsize\t\d+\t\d+\nplace\t-?\d+\t-?\d+\nfull_screen\n$/);
    assert.equal(settings('....'), filled, 'the next start fills the screen too');
    const out = settings(fullScreen);
    assert.equal(out, filled.replace('full_screen\n', ''), 'and out of it the window is as large as it was, and where it was');
    assert.equal(settings(fullScreen, '--headless'), out, 'a run with no window neither knows nor keeps it');

    // left on a screen that's gone, and larger than the one there is
    writeFileSync(kept, 'dp-window-v1\nsize\t4000\t3000\nplace\t9000\t-4000\n');
    const back = settings(fullScreen);
    const [w, h, x, y] = /size\t(\d+)\t(\d+)\nplace\t(-?\d+)\t(-?\d+)/.exec(back).slice(1).map(Number);
    assert.ok(w >= 640 && h >= 400 && x >= 0 && y >= 0 && x + w <= 1024 && y + h <= 768, `it comes back into view: ${back}`);

    // and a file that says nothing sensible is as none
    writeFileSync(kept, 'dp-window-v1\nsize\t-5\tmany\nplace\t\n');
    assert.equal(settings(fullScreen), filled);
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
    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    const kit = cKit('made-up');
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
    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    const kit = cKit('made-up');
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
    const wasm = await buildWasm([modSrc, ...kit.sources], join(work, 'opt.wasm'), { ...kit, folders: kit.folders });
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

test('a game that stops opens the stopped view in the game, sends its report in one press, and rewinds to the frame picked', async () => {
  const work = join(LOCAL, 'tmp', `launcher-stopped-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    // the kept moments by themselves, with the strictest warnings and then the sanitizers
    const unitSrcs = [join(LAUNCHER_DIR, 'test_rewind.c'), join(LAUNCHER_DIR, 'rewind.c')];
    const unitBin = join(work, process.platform === 'win32' ? 'test_rewind.exe' : 'test_rewind');
    runCompile(['-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-I', LAUNCHER_DIR, '-o', unitBin, ...unitSrcs]);
    const unitRun = spawnSync(unitBin, [], { encoding: 'utf8' });
    assert.equal(unitRun.status, 0, `${unitBin} failed:\n${unitRun.stdout}\n${unitRun.stderr}`);
    assert.ok(unitRun.stdout.includes('test_rewind ok'), unitRun.stdout);
    if (process.platform !== 'win32' && spawnSync('clang', ['--version'], { encoding: 'utf8' }).status === 0) {
      const sanBin = join(work, 'test_rewind_san');
      const sanBuild = spawnSync('clang', [
        '-std=c11', '-O1', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-Wall', '-Wextra', '-Werror',
        '-I', LAUNCHER_DIR, '-o', sanBin, ...unitSrcs,
      ], { encoding: 'utf8' });
      assert.equal(sanBuild.status, 0, `clang ASan+UBSan build failed:\n${sanBuild.stderr}`);
      const sanRun = spawnSync(sanBin, [], { encoding: 'utf8' });
      assert.equal(sanRun.status, 0, `clang ASan+UBSan run failed:\n${sanRun.stdout}\n${sanRun.stderr}`);
    }

    if (!sdl3Flags()) return;
    const launcher = buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
    const kit = cKit('made-up');
    // counts its frames into its picture, takes more memory at frame 320, after the first moments are kept, and
    // stops at frame 600, as a game does at a read outside its memory
    const modSrc = join(work, 'stops.c');
    writeFileSync(modSrc, [
      '#include "console.h"',
      'static uint32_t frames;',
      'static uint32_t *far, sung;',
      'void game_start(void) { frames = 0; }',
      'void game_step(uint32_t buttons) {',
      '  (void)buttons;',
      '  frames++;',
      '  if (frames == 320u) { far = kit_alloc(4u << 20); far[1000] = 7u; }',
      '  if (frames > 320u && far[1000] != 7u) frames = 0x777777u;',
      '  if (frames == 600u) __builtin_trap();',
      '}',
      'void game_draw(void) { uint32_t *px = kit_screen(SCREEN_W, SCREEN_H); for (int p = 0; p < SCREEN_W * SCREEN_H; p++) px[p] = 0xFF000000u | frames; }',
      // its sound counts the samples made so far, as a console's sound moves on only as it is made
      'void game_sound(float *left, float *right, int count) { for (int i = 0; i < count; i++, sung++) { left[i] = (float)(sung % 499u) / 512.0f; right[i] = (float)(frames % 499u) / 512.0f; } }',
    ].join('\n'));
    const meta = {
      gameId: 'stops-test',
      title: 'Stops Test',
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
      copies: [{ id: 'main', label: 'Main ROM', kind: 'cartridge', required: true, extensions: '.mu', maxBytes: 1024 * 1024, versions: [] }],
      extras: [],
      hasExtraSet: false,
    };
    const copyPath = join(work, 'main.mu');
    writeFileSync(copyPath, Buffer.from([1, 2, 3, 4]));
    const wasm = await buildWasm([modSrc, ...kit.sources], join(work, 'stops.wasm'), { ...kit, folders: kit.folders });
    const modPath = join(work, `stops${ext}`);
    await buildModule(kit.launcherHost.module, modPath, { folders: kit.folders, module: wasm, meta });
    const env = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };
    const frameBytes = 8 + 64 * 48 * 4;
    const counts = raw => Array.from({ length: raw.length / frameBytes }, (_, i) => raw.readUInt32LE(i * frameBytes + 8) & 0xFFFFFF);

    // with nobody there, a game that stops ends the run with its error, as before
    const plain = spawnSync(launcher, [modPath, copyPath, '--allow-unsigned', '--headless', '--profile', join(work, 'plain')], { encoding: 'utf8', env, timeout: 60000 });
    assert.notEqual(plain.status, 0);
    assert.match(plain.stderr, /The game stopped/);

    // Rewind (A), which goes back 10 seconds, 500 frames, from the 599 played to frame 99; the game stops at 600
    // again; then Send report (D, A), which a site that can't be reached leaves on this computer; then Quit (D, A)
    const prof = join(work, 'prof');
    const gameDump = join(work, 'game.bin'), stoppedDump = join(work, 'stopped.bin'), soundDump = join(work, 'sound.bin');
    const run = spawnSync(launcher, [
      modPath, copyPath, '--allow-unsigned', '--headless', '--profile', prof, '--server-url', 'http://127.0.0.1:1',
      '--dump', gameDump, '--dump-sound', soundDump, '--dump-stopped', stoppedDump, '--ui-keys', 'ADADA',
    ], { encoding: 'utf8', env, timeout: 120000 });
    assert.equal(run.status, 0, run.stderr);
    assert.equal(run.stderr.match(/The game stopped/g)?.length, 2, run.stderr);
    const seen = counts(readFileSync(gameDump));
    const expected = [...Array.from({ length: 599 }, (_, i) => i + 1), ...Array.from({ length: 500 }, (_, i) => i + 100)];
    assert.deepEqual(seen, expected, 'every frame shown counts on from the frame gone back to');
    assert.match(run.stdout, /^frames=1099 /m);
    // and sounds the same as the first time through: the frames played again unseen made their sound too
    const sound = readFileSync(soundDump);
    const perFrame = sound.length / 1099;
    assert.ok(Number.isInteger(perFrame) && perFrame > 0, `sound: ${sound.length} bytes`);
    assert.ok(sound.subarray(599 * perFrame).equals(sound.subarray(99 * perFrame, 599 * perFrame)), 'the sound after going back is the sound those frames had');
    assert.ok(!sound.subarray(99 * perFrame, 100 * perFrame).equals(sound.subarray(100 * perFrame, 101 * perFrame)), 'the made-up sound changes from frame to frame');
    // the sheet was drawn each time it was up: once before Rewind, four times before Quit
    const sheetFrame = statSync(stoppedDump).size / 5;
    assert.ok(Number.isInteger(sheetFrame) && sheetFrame > frameBytes, `stopped view pictures: ${statSync(stoppedDump).size} bytes`);
    // the report is the visit as it was last played: the 599 frames and the one that stopped it
    const reports = readdirSync(join(prof, 'reports')).filter(name => name.endsWith('.json'));
    assert.equal(reports.length, 1);
    const report = JSON.parse(readFileSync(join(prof, 'reports', reports[0]), 'utf8'));
    assert.match(JSON.stringify(report), /stopped/);

    // whatever a game does wrong, it stops alone: the launcher stays open, twice over, as the game goes wrong again
    // after Rewind, and Quit ends it. A game built straight from C would take the launcher down with it (#2676)
    const wrongSrc = join(work, 'wrong.c');
    writeFileSync(wrongSrc, [
      '#include "console.h"',
      'static uint32_t frames, how;',
      'static volatile uint32_t none, sum;',
      // each call needs its own place on the stack, so no compiler turns them into a loop
      'static __attribute__((noinline)) uint32_t deeper(uint32_t n) { volatile uint32_t mine[256]; mine[n % 256u] = n; sum += deeper(n + 1u); return mine[(n + sum) % 256u]; }',
      'void game_start(void) { frames = 0; how = (uint32_t)kit_start_number("how", 0); }',
      'void game_step(uint32_t buttons) {',
      '  (void)buttons;',
      '  if (++frames < 600u) return;',
      '  if (how == 1u) sum = *(volatile uint32_t *)(uintptr_t)(0xFFFFFFF0u - none);',
      '  if (how == 2u) sum = deeper(none);',
      '  if (how == 3u) ((void (*)(void))(uintptr_t)(0x00ABCDEFu + none))();',
      '  if (how == 4u) sum = 600u / none;',
      '  if (how == 5u) __builtin_trap();',
      '}',
      'void game_draw(void) { uint32_t *px = kit_screen(SCREEN_W, SCREEN_H); for (int p = 0; p < SCREEN_W * SCREEN_H; p++) px[p] = 0xFF000000u | frames; }',
      'void game_sound(float *left, float *right, int count) { for (int i = 0; i < count; i++) left[i] = right[i] = 0.0f; }',
    ].join('\n'));
    const wrongWasm = await buildWasm([wrongSrc, ...kit.sources], join(work, 'wrong.wasm'), { ...kit, folders: kit.folders });
    const wrongPath = join(work, `wrong${ext}`);
    await buildModule(kit.launcherHost.module, wrongPath, { folders: kit.folders, module: wrongWasm, meta: { ...meta, gameId: 'wrong-test', title: 'Wrong Test' } });
    const wrongs = [
      ['a read outside its memory', /Out-of-bounds access/], ['calls with no end', /Call stack exhausted|Out-of-bounds access/],
      ['a call to a function that is not there', /Invalid call_indirect/], ['a division by zero', /divide by zero/], ['a stop of its own', /Unreachable instruction/],
    ];
    await Promise.all(wrongs.map(async ([what, reason], i) => {
      const dumped = join(work, `wrong-${i}.bin`);
      const run = await new Promise(done => {
        const child = spawn(launcher, [
          wrongPath, copyPath, '--allow-unsigned', '--headless', '--profile', join(work, `wrong-prof-${i}`), '--server-url', 'http://127.0.0.1:1',
          '--start-point', `how=${i + 1}`, '--dump', dumped, '--dump-stopped', `${dumped}.stopped`, '--ui-keys', 'ADDA',
        ], { env, stdio: ['ignore', 'pipe', 'pipe'], timeout: 60000 });
        let out = '', err = '';
        child.stdout.on('data', data => { out += data; });
        child.stderr.on('data', data => { err += data; });
        child.on('close', (status, signal) => done({ status, signal, out, err }));
      });
      assert.deepEqual([run.status, run.signal], [0, null], `${what} should leave the launcher open: ${run.err}`);
      const said = run.err.split('\n').filter(line => line.startsWith('The game stopped'));
      assert.equal(said.length, 2, `${what} stops the game, and again after Rewind: ${run.err}`);
      assert.ok(said.every(line => reason.test(line)), `${what}: ${run.err}`);
      assert.deepEqual(counts(readFileSync(dumped)), expected, `${what}: every frame before it is shown, and again from the one gone back to`);
    }));

    // a game that can't give its state back, built straight from C, still says it stopped, with no Rewind: A sends
    // the report, which is too short to send, and D, A quits
    const errSrc = join(work, 'err.c');
    writeFileSync(errSrc, `
      #include "module.h"
      #include <string.h>
      #ifdef FINER
      static int wide = 192, high = 144;
      #else
      static int wide = 64, high = 48;
      #endif
      static uint32_t fb[192 * 144];
      static const char *err_msg;
      static int steps;
      static const char *const BUTTONS[] = { "A" };
      static const dp_extra_desc EXTRAS[] = { { "widescreen", "Widescreen", "More around it.", NULL, 0 } };
      static const dp_module_info INFO = { "err-test", "Err Test", "made-up", "Made-up", "direct", 64, 48, 1, 50, 44100.0, 0, 0, BUTTONS, 1u, NULL, 0u, EXTRAS, 1u, NULL, 0u };
      static const dp_module_info *m_info(void) { return &INFO; }
      static int m_save_path(const char *p) { (void)p; return 1; }
      static void m_save_notify(dp_save_notify_fn fn, void *u) { (void)fn; (void)u; }
      static void m_unlock_notify(dp_unlock_notify_fn fn, void *u) { (void)fn; (void)u; }
      static uint32_t m_zero(void) { return 0u; }
      static void m_sp(const char *w) { (void)w; }
      static int m_attach(const char *id, const char *p) { (void)id; (void)p; return 1; }
      static int m_attached(const char *id) { (void)id; return 0; }
      static int m_eavail(const char *id) { (void)id; return 0; }
      static int m_eset(const char *id, int on) { (void)id; (void)on; return 1; }
      static void m_srate(int r, int raw) { (void)r; (void)raw; }
      static int m_start(void) { steps = 0; err_msg = NULL; return 1; }
      static int m_step(const dp_input *in) {
        (void)in;
        if (++steps >= 20) { err_msg = "The game called CreatePauseMenu, which has no code in it yet"; return 0; }
        return 1;
      }
      static int m_draw(dp_frame *out) {
        for (int i = 0; i < wide * high; i++) fb[i] = 0xFF00FF00u;
        out->pixels = fb; out->width = wide; out->height = high; out->stride_pixels = wide;
        return 1;
      }
      #ifdef WIDER
      DP_MODULE_API int dp_module_set_view(int width, int height) {
        if (width < 64 || height < 48 || width * height > 192 * 144) return 0;
        wide = width; high = height;
        return 1;
      }
      #endif
      static int m_sound(float *l, float *r, int n) { for (int i = 0; i < n; i++) l[i] = r[i] = 0.0f; return 1; }
      static int m_stop(void) { return err_msg != NULL; }
      static const char *m_err(void) { return err_msg; }
      static void m_clr(void) { err_msg = NULL; }
      static void m_shut(void) {}
      static const dp_module_api API = {
        DP_MODULE_ABI_VERSION, sizeof(dp_module_api),
        m_info, m_save_path, m_save_notify, m_unlock_notify, m_zero, m_zero, m_sp, m_attach, m_attached,
        m_eavail, m_eavail, m_eset, m_srate, m_start, m_step, m_draw, m_sound, m_stop, m_err, m_clr, m_shut
      };
      DP_MODULE_API int dp_module_describe(uint32_t hv, uint32_t *mv, const dp_module_api **oa) {
        if (mv) *mv = DP_MODULE_ABI_VERSION;
        if (hv != DP_MODULE_ABI_VERSION) { if (oa) *oa = NULL; return 0; }
        if (oa) *oa = &API;
        return 1;
      }
    `);
    const errMod = join(work, `err${ext}`);
    const sharedFlags = process.platform === 'win32' ? ['-shared'] : process.platform === 'darwin' ? ['-dynamiclib', '-fPIC'] : ['-shared', '-fPIC'];
    const buildErr = (out, ...flags) => runCompile(['-std=c11', '-O2', ...sharedFlags, '-I', LAUNCHER_DIR, '-DDP_MODULE_BUILDING', ...flags, errSrc, '-o', out]);
    buildErr(errMod);
    const errDump = join(work, 'err-stopped.bin');
    const errRun = spawnSync(launcher, [
      errMod, '--allow-unsigned', '--headless', '--profile', join(work, 'err-prof'), '--server-url', 'http://127.0.0.1:1',
      '--dump-stopped', errDump, '--ui-keys', 'ADA',
    ], { encoding: 'utf8', env, timeout: 60000 });
    assert.equal(errRun.status, 0, errRun.stderr);
    assert.match(errRun.stderr, /CreatePauseMenu, which has no code in it yet/);
    assert.match(errRun.stdout, /^frames=19 /m);
    assert.equal(statSync(errDump).size, sheetFrame * 3);
    assert.ok(!existsSync(join(work, 'err-prof', 'reports')) || readdirSync(join(work, 'err-prof', 'reports')).length === 0, 'a visit too short to report sends and keeps nothing');

    // Behind the sheet the game is where the window had it. Under a phone's touch buttons that's in the room they leave, 22 of the phone's
    // pixels for each of the game's on its side and 16 held upright, whatever the picked size: a wider view reaches around the original
    // screen, and a finer picture of that screen doesn't. Without them the picked size says it, so small here that the sheet hides it.
    const finerMod = join(work, `finer${ext}`), widerMod = join(work, `wider${ext}`);
    buildErr(finerMod, '-DFINER');
    buildErr(widerMod, '-DWIDER');
    await Promise.all([
      ['plain, on its side', errMod, '2400x1080', 'on', [496, 1904]], ['finer, on its side', finerMod, '2400x1080', 'on', [496, 1904]],
      ['wider, on its side', widerMod, '2400x1080', 'on', [144, 2256]], ['no touch buttons, on its side', errMod, '2400x1080', 'off', null],
      ['plain, upright', errMod, '1080x2400', 'on', [640, 1408]], ['finer, upright', finerMod, '1080x2400', 'on', [640, 1408]],
      ['wider, upright', widerMod, '1080x2400', 'on', [512, 1536]], ['no touch buttons, upright', errMod, '1080x2400', 'off', null],
    ].map(async ([what, mod, size, touch, place], i) => {
      const dumped = join(work, `behind-${i}.bin`);
      const run = await new Promise(done => {
        const child = spawn(launcher, [
          mod, '--allow-unsigned', '--headless', '--profile', join(work, `behind-prof-${i}`), '--no-remember', '--server-url', 'http://127.0.0.1:1',
          '--ui-size', size, '--ui-scale', '2.625', '--touch-controls', touch, '--extra', 'widescreen=1', '--dump-stopped', dumped, '--ui-keys', 'DA',
        ], { env, stdio: ['ignore', 'ignore', 'pipe'], timeout: 60000 });
        let err = '';
        child.stderr.on('data', data => { err += data; });
        child.on('close', status => done({ status, err }));
      });
      assert.equal(run.status, 0, `${what}: ${run.err}`);
      // how much more green than blue there is along a line beside the sheet: across under it, or down over it
      const raw = readFileSync(dumped), w = raw.readUInt32LE(0), h = raw.readUInt32LE(4), upright = h > w;
      const line = Array.from({ length: upright ? Math.floor(h * 0.3) : w }, (_, n) => {
        const px = 8 + 4 * (upright ? n * w + (w >> 1) : (h - 20) * w + n);
        return raw[px + 1] - raw[px + 2];
      });
      const most = Math.max(...line);
      if (!place) return assert.ok(most < 20, `${what}: something green shows beside the sheet, ${most}`);
      // the sheet draws the game blurred, and 1.04 times as large around its middle; its edge is where half the green is left
      const step = upright ? 2.75 : 2.5, middle = (place[0] + place[1]) / 2;
      const edges = [line.findIndex(green => green > most / 2), ...(upright ? [] : [line.findLastIndex(green => green > most / 2) + 1])];
      edges.forEach((edge, side) => {
        const expected = middle + (place[side] - middle) * 1.04;
        assert.ok(most > 80 && Math.abs(edge * step - expected) <= step, `${what}: the game's edge is at ${edge * step}, not ${expected}`);
      });
    }));
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

// Launcher in-game Settings sheet pause behavior, stopped view, and rewind tests.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { spawn, spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import { LAUNCHER_DIR, buildModule, sdl3Flags } from '../lib/c.mjs';
import { LOCAL } from '../lib/paths.mjs';
import { buildWasmBeside, cc, compileShared, ext, launcherIn, madeUpKit, runCompile } from './launcher-shared.mjs';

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
        const sanBuild = compileShared('clang', [
          '-std=c11', '-O1', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
          '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
          '-I', LAUNCHER_DIR,
          '-o', sanBin,
          ...unitSrcs,
          ...libs,
        ]);
        assert.equal(sanBuild.status, 0, `clang ASan+UBSan build failed:\n${sanBuild.stderr}`);
        const sanRun = spawnSync(sanBin, [], { encoding: 'utf8' });
        assert.equal(sanRun.status, 0, `clang ASan+UBSan run failed:\n${sanRun.stdout}\n${sanRun.stderr}`);
        assert.ok(sanRun.stdout.includes('test_pause ok'), sanRun.stdout);
      }
    }

    if (!sdl3Flags()) return;

    const launcher = launcherIn(work);
    const kit = madeUpKit();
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
      const sanBuild = compileShared('clang', [
        '-std=c11', '-O1', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-Wall', '-Wextra', '-Werror',
        '-I', LAUNCHER_DIR, '-o', sanBin, ...unitSrcs,
      ]);
      assert.equal(sanBuild.status, 0, `clang ASan+UBSan build failed:\n${sanBuild.stderr}`);
      const sanRun = spawnSync(sanBin, [], { encoding: 'utf8' });
      assert.equal(sanRun.status, 0, `clang ASan+UBSan run failed:\n${sanRun.stdout}\n${sanRun.stderr}`);
    }

    if (!sdl3Flags()) return;
    const launcher = launcherIn(work);
    const kit = madeUpKit();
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
    const wasm = await buildWasmBeside([modSrc, ...kit.sources], join(work, 'stops.wasm'), { ...kit, folders: kit.folders });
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
    const wrongWasm = await buildWasmBeside([wrongSrc, ...kit.sources], join(work, 'wrong.wasm'), { ...kit, folders: kit.folders });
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

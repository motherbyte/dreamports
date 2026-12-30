// Launcher achievements, portable profile archives, loopback and device sync, and problem report tests.
import assert from 'node:assert/strict';
import { createHash, randomBytes } from 'node:crypto';
import { spawn, spawnSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { join } from 'node:path';
import { DatabaseSync } from 'node:sqlite';
import { test } from 'node:test';
import { readReport, unpackSave } from '../../kit/gba/report.js';
import { LAUNCHER_DIR, buildModule, gameModuleMeta, launcherNetLibs, sdl3Flags } from '../lib/c.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { readRecording } from '../lib/recording.mjs';
import { recordingOf } from '../reports.mjs';
import { buildTestLoader, buildWasmBeside, cc, compileShared, ext, launcherIn, madeUpKit, runCompile, runTimed, signedInProfile } from './launcher-shared.mjs';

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
      join(LAUNCHER_DIR, 'canvas.c'),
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

    const kit = madeUpKit();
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
    await buildWasmBeside([gameSrc, ...kit.sources], wasmOut, kit);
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

    const launcher = launcherIn(work);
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
      join(LAUNCHER_DIR, 'canvas.c'),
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

    const launcher = launcherIn(work);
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
      const launcher = launcherIn(work);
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
    join(LAUNCHER_DIR, 'canvas.c'),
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
      const sanBuild = compileShared('clang', [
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
        join(LAUNCHER_DIR, 'canvas.c'),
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
      const launcher = launcherIn(work);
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

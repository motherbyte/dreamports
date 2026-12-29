// Launcher catalog scanning, controls remapping, light and dark themes, and 1280x760 catalog UI tests.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { spawnSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { test } from 'node:test';
import { LAUNCHER_DIR, sdl3Flags } from '../lib/c.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { ext, launcherIn, runCompile } from './launcher-shared.mjs';

test('game catalog, entry.md frontmatter, C-only extras filtering, and multi-game headless session pass cleanly', async () => {
  if (!sdl3Flags()) return;
  const work = join(LOCAL, 'tmp', `launcher-catalog-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const modDir = join(work, 'modules');
    const entriesDir = join(work, 'entries');
    const profDir = join(work, 'profile');
    mkdirSync(modDir, { recursive: true });
    mkdirSync(join(entriesDir, 'cat-sonic'), { recursive: true });

    const launcher = launcherIn(work);
    const testCatalog = join(work, process.platform === 'win32' ? 'test_catalog.exe' : 'test_catalog');
    const dlLibs = process.platform === 'linux' ? ['-ldl', '-lpthread'] : process.platform === 'darwin' ? ['-lpthread'] : [];
    const libs = [...dlLibs, '-lm', ...(process.platform === 'win32' ? ['-lbcrypt'] : [])];
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      '-I', LAUNCHER_DIR,
      '-o', testCatalog,
      join(LAUNCHER_DIR, 'test_catalog.c'),
      join(LAUNCHER_DIR, 'catalog.c'),
      join(LAUNCHER_DIR, 'catalog_ui.c'),
      join(LAUNCHER_DIR, 'osk_ui.c'),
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
    // Sequence: A (enter GBA) -> S (open Copies on Alpha) -> B (back to Catalog) -> P (play Alpha 2f)
    //        -> D (select Zeta) -> A (its page, Play focused) -> D (extra 0) -> A (toggle palette ON)
    //        -> P (play Zeta 2f) -> B (back to Row) -> B (back to Systems) -> B (quit Catalog cleanly)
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
      '--ui-keys', 'ASBPDADAPBBB',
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
      '--ui-keys', 'AA.A.BBB',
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
      '--ui-keys', 'AA.A.BBB',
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
  const work = join(LOCAL, 'tmp', `launcher-controls-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const modDir = join(work, 'modules');
    const profDir = join(work, 'profile');
    mkdirSync(modDir, { recursive: true });

    const launcher = launcherIn(work);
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

    // 2. Open Controls screen via Game Catalog's [Change controls] link, rebind A -> key K & pad Y, return cleanly!
    // Catalog: A (enter GBA) -> A (Inspect: Play focused) -> R (Change controls) -> A (open Controls screen)
    // Controls: A (listen key A) -> [capture key:K] -> R (Controller col) -> A (listen pad A) -> [capture pad:Y] -> B (back to Catalog)
    // Catalog: B (back to Row) -> B (back to Systems) -> B (quit Catalog)
    const ctrlDump = join(work, 'controls.bin');
    const rebindRun = spawnSync(launcher, [
      '--allow-unsigned',
      '--headless',
      '--modules-dir', modDir,
      '--profile', profDir,
      '--dump-controls', ctrlDump,
      '--ui-keys', 'AARAARABBBB',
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
  const work = join(LOCAL, 'tmp', `launcher-theme-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const testTheme = join(work, process.platform === 'win32' ? 'test_theme.exe' : 'test_theme');
    const dlLibs = process.platform === 'linux' ? ['-ldl', '-lpthread'] : process.platform === 'darwin' ? ['-lpthread'] : [];
    const libs = [...dlLibs, '-lm', ...(process.platform === 'win32' ? ['-lbcrypt'] : [])];
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      '-I', LAUNCHER_DIR,
      '-o', testTheme,
      join(LAUNCHER_DIR, 'test_theme.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      join(LAUNCHER_DIR, 'catalog.c'),
      join(LAUNCHER_DIR, 'catalog_ui.c'),
      join(LAUNCHER_DIR, 'osk_ui.c'),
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

    const launcher = launcherIn(work);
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

test('PR 3 web-matching 1280x760 catalog UI handles Systems -> Games drilldown, carousel tabs, search, corners, and frame budget', () => {
  const work = join(LOCAL, 'tmp', `launcher-web-main-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const src = join(work, 'test_web_main.c');
    const out = join(work, process.platform === 'win32' ? 'test_web_main.exe' : 'test_web_main');
    const dlLibs = process.platform === 'linux' ? ['-ldl', '-lpthread'] : process.platform === 'darwin' ? ['-lpthread'] : [];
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
      join(LAUNCHER_DIR, 'osk_ui.c'),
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

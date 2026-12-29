// Launcher H.264 recordings, UI primitives, asset viewer, and look styling tests.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { spawnSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import { LAUNCHER_DIR, sdl3Flags } from '../lib/c.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { cc, ext, launcherIn, runCompile } from './launcher-shared.mjs';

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
      ...(process.platform === 'linux' || process.platform === 'darwin' ? ['-lpthread'] : []),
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

    const launcher = launcherIn(work);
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
    const dlLibs = process.platform === 'linux' ? ['-ldl', '-lpthread'] : process.platform === 'darwin' ? ['-lpthread'] : [];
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
      join(LAUNCHER_DIR, 'osk_ui.c'),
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

    const launcher = launcherIn(work);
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

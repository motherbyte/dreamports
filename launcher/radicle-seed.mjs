// Verifies Radicle release source resolution and TLS downloads against real live public seeds
// (`iris.radicle.xyz` and `seed.radicle.garden`) for Dreamports (`rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13P`).
//
//   node launcher/radicle-seed.mjs
//
// SPDX-License-Identifier: MIT

import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { spawnSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { COMPUTER_FLAGS, LAUNCHER_DIR, buildLauncher, launcherNetLibs, sdl3Flags, sharedLibExt, sharedLibFlags } from '../tools/lib/c.mjs';
import { LOCAL, REPO } from '../tools/lib/paths.mjs';
import { keygenOffline, signManifestDir, signModuleFile } from './sign.mjs';

const DREAMPORT_RID = 'rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13P';
const PUBLIC_SEEDS = ['https://iris.radicle.xyz', 'https://seed.radicle.garden'];
const CHECK_FILES = ['forge.json', 'public/images/star.png'];

function sha256Hex(filePath) {
  return createHash('sha256').update(readFileSync(filePath)).digest('hex');
}

export function verifyRealSeeds({ work = join(LOCAL, 'tmp', `radicle-seed-${process.pid}`) } = {}) {
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
  const exe = process.platform === 'win32' ? '.exe' : '';

  try {
    const testDownloads = join(work, `test_downloads${exe}`);
    const comp = spawnSync(cc, [
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', ...COMPUTER_FLAGS,
      '-I', LAUNCHER_DIR,
      '-o', testDownloads,
      join(LAUNCHER_DIR, 'test_downloads.c'),
      join(LAUNCHER_DIR, 'downloads.c'),
      join(LAUNCHER_DIR, 'downloads_ui.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'canvas.c'),
      join(LAUNCHER_DIR, 'verify.c'),
      join(LAUNCHER_DIR, 'ed25519.c'),
      join(LAUNCHER_DIR, 'net.c'),
      join(LAUNCHER_DIR, 'profile.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      '-lm',
      ...launcherNetLibs(),
    ], { encoding: 'utf8', maxBuffer: 1 << 24 });
    assert.equal(comp.status, 0, `compile test_downloads failed:\n${comp.stderr || comp.stdout}`);

    const results = [];
    for (const seed of PUBLIC_SEEDS) {
      for (const relPath of CHECK_FILES) {
        const expectedSha = sha256Hex(join(REPO, relPath));
        const res = spawnSync(testDownloads, [
          '--real-seed', seed, DREAMPORT_RID, 'main', relPath, expectedSha,
        ], { encoding: 'utf8', timeout: 30_000 });
        assert.equal(res.status, 0, `${seed} (${relPath}) failed:\n${res.stderr || res.stdout}`);
        results.push(res.stdout.trim());
      }
    }

    if (sdl3Flags()) {
      const launcher = buildLauncher(join(work, `dreamports-launcher${exe}`));
      const keys = keygenOffline(join(work, 'keys'));
      const modSrc = join(work, 'signed_demo.c');
      writeFileSync(modSrc, `
#include <stdint.h>
#include <stddef.h>
#include "module.h"
static const char *BTNS[] = { "A" };
static const dp_copy_version VER[] = { { "v1", "0000000000000000000000000000000000000000", "Demo", "D1", 4 } };
static const dp_copy_slot COPIES[] = { { "main", "Demo copy", DP_COPY_CARTRIDGE, 1, ".bin", 4, VER, 1 } };
static const dp_module_info INFO = { "signed-demo", "Signed Demo", "gba", "Game Boy Advance", "direct", 16, 16, 1, 60, 44100.0, 0, 0, BTNS, 1, COPIES, 1, NULL, 0, NULL, 0 };
static uint32_t fb[16 * 16];
static const dp_module_info *m_info(void) { return &INFO; }
static int m_save_path(const char *p) { (void)p; return 1; }
static void m_save_notify(dp_save_notify_fn f, void *u) { (void)f; (void)u; }
static void m_unlock_notify(dp_unlock_notify_fn f, void *u) { (void)f; (void)u; }
static uint32_t m_sw(void) { return 0u; }
static uint32_t m_sf(void) { return 0u; }
static void m_sp(const char *w) { (void)w; }
static int m_attach(const char *i, const char *p) { (void)i; (void)p; return 1; }
static int m_attached(const char *i) { (void)i; return 0; }
static int m_eavail(const char *i) { (void)i; return 0; }
static int m_eget(const char *i) { (void)i; return 0; }
static int m_eset(const char *i, int o) { (void)i; (void)o; return 0; }
static void m_srate(int r, int w) { (void)r; (void)w; }
static int m_start(void) { return 1; }
static int m_step(const dp_input *in) { (void)in; return 1; }
static int m_draw(dp_frame *o) { o->pixels = fb; o->width = 16; o->height = 16; o->stride_pixels = 16; return 1; }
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
DP_MODULE_API int dp_module_describe(uint32_t h, uint32_t *m, const dp_module_api **o) {
  if (m) *m = DP_MODULE_ABI_VERSION;
  if (h != DP_MODULE_ABI_VERSION) { if (o) *o = NULL; return 0; }
  if (o) *o = &API;
  return 1;
}
`);
      const assetsDir = join(work, 'signed-assets');
      mkdirSync(assetsDir, { recursive: true });
      const filename = `signed-demo${sharedLibExt()}`;
      const modOut = join(assetsDir, filename);
      const shared = sharedLibFlags();
      const modComp = spawnSync(cc, [
        '-std=c11', '-O2', ...shared, '-I', LAUNCHER_DIR, '-DDP_MODULE_BUILDING', modSrc, '-o', modOut,
      ], { encoding: 'utf8' });
      assert.equal(modComp.status, 0, modComp.stderr || modComp.stdout);
      const target = `${process.platform === 'win32' ? 'windows' : process.platform === 'darwin' ? 'macos' : 'linux'}-${process.arch === 'arm64' ? 'arm64' : 'x64'}`;
      signModuleFile(modOut, target, keys.keyFile);
      signManifestDir({
        modulesDir: assetsDir,
        baseUrl: 'https://iris.radicle.xyz/raw/rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13P/head',
        keyPath: keys.keyFile,
        target,
      });

      const prof = join(work, 'profile');
      mkdirSync(prof, { recursive: true });
      const run = spawnSync(launcher, [
        '--headless', '--profile', prof,
        '--source', DREAMPORT_RID,
        '--source', assetsDir,
        '--trust-pubkey', keys.hexPub,
        '--install-game', 'signed-demo',
      ], {
        encoding: 'utf8',
        timeout: 45_000,
        env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' },
      });
      assert.equal(run.status, 0, `launcher failover from live Radicle seed failed:\n${run.stderr || run.stdout}`);
      assert.equal(existsSync(join(prof, 'modules', filename)), true, 'fallback install after live Radicle probe succeeded');
      results.push(`failover ok: probed ${DREAMPORT_RID}, installed ${filename} from ${assetsDir}`);
    }

    return results;
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const results = verifyRealSeeds();
  for (const line of results) console.log(`ok   ${line}`);
}

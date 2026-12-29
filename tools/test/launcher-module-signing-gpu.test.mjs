// Launcher Ed25519 signing, release bundles, 3D GPU pipeline, and host cover transition tests.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { spawn, spawnSync } from 'node:child_process';
import { chmodSync, copyFileSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { basename, join } from 'node:path';
import { test } from 'node:test';
import { LAUNCHER_DIR, launcherNetLibs, sdl3Flags } from '../lib/c.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { buildTestLoader, cc, compileShared, ext, launcherIn, runCompile } from './launcher-shared.mjs';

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

    const launcher = launcherIn(work);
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
    const launcher = launcherIn(work);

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
    const built = compileShared(cc, [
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
    ]);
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
    const launcher = launcherIn(work);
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

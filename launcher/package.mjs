/*
 * Cross-platform packager and headless verifier for the Dreamports native launcher.
 * Emits:
 *   Linux   - Dreamports-linux-<arch>.AppImage, Dreamports-linux-<arch>.tar.gz
 *   Windows - Dreamports-Setup-x64.exe (per-user NSIS), Dreamports-windows-x64.zip
 *   macOS   - Dreamports-macos-arm64.dmg, Dreamports-macos-arm64.zip (signed .app)
 *
 * SPDX-License-Identifier: MIT
 */

import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import {
  chmodSync,
  copyFileSync,
  cpSync,
  existsSync,
  mkdirSync,
  readdirSync,
  readFileSync,
  realpathSync,
  rmSync,
  statSync,
  symlinkSync,
  writeFileSync,
} from 'node:fs';
import { basename, dirname, join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { buildLauncher, sdl3Flags, sharedLibExt, sharedLibFlags } from '../tools/lib/c.mjs';
import { fetchChecked } from '../tools/lib/download.mjs';
import { LOCAL } from '../tools/lib/paths.mjs';
import { generateLauncherIcons } from './packaging/icons.mjs';

const LAUNCHER_DIR = dirname(fileURLToPath(import.meta.url));
const PACKAGING_DIR = join(LAUNCHER_DIR, 'packaging');

export const LAUNCHER_VERSION = '0.1.0';
export const APP_ID = 'net.dreamports.Launcher';

export const APPIMAGE_RUNTIMES = {
  x64: {
    archName: 'x64',
    url: 'https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64',
    sha256: '2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d',
  },
  arm64: {
    archName: 'arm64',
    url: 'https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-aarch64',
    sha256: '00cbdfcf917cc6c0ff6d3347d59e0ca1f7f45a6df1a428a0d6d8a78664d87444',
  },
};

function runTool(cmd, args, what, opts = {}) {
  const res = spawnSync(cmd, args, {
    encoding: 'utf8',
    maxBuffer: 1 << 25,
    ...opts,
  });
  if (res.error?.code === 'ENOENT') {
    throw new Error(`${what} requires "${cmd}", which is not installed or on PATH.`);
  }
  if (res.status !== 0) {
    throw new Error(`${what} failed (${cmd} ${args.join(' ')}):\n${(res.stderr || res.stdout || '').trim()}`);
  }
  return res;
}

export function sha256Buffer(buf) {
  return createHash('sha256').update(buf).digest('hex');
}

export function sha256File(path) {
  return sha256Buffer(readFileSync(path));
}

export function renderInfoPlist({ version = LAUNCHER_VERSION } = {}) {
  return `<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleDevelopmentRegion</key>
  <string>en</string>
  <key>CFBundleDisplayName</key>
  <string>Dreamports</string>
  <key>CFBundleExecutable</key>
  <string>dreamports-launcher</string>
  <key>CFBundleIconFile</key>
  <string>Dreamports</string>
  <key>CFBundleIdentifier</key>
  <string>net.dreamports.launcher</string>
  <key>CFBundleInfoDictionaryVersion</key>
  <string>6.0</string>
  <key>CFBundleName</key>
  <string>Dreamports</string>
  <key>CFBundlePackageType</key>
  <string>APPL</string>
  <key>CFBundleShortVersionString</key>
  <string>${version}</string>
  <key>CFBundleVersion</key>
  <string>${version}</string>
  <key>LSMinimumSystemVersion</key>
  <string>13.0</string>
  <key>NSHighResolutionCapable</key>
  <true/>
</dict>
</plist>
`;
}

function portableReadmeText() {
  return [
    'Dreamports Launcher',
    '===================',
    '',
    'Open Dreamports to browse installed signed modules, download signed releases',
    'from Get Dreamports (G) without an account, and play using your own legal',
    'game copies. Saves and settings live in your user profile directory and stay',
    'untouched if you upgrade or uninstall the launcher.',
    '',
    'License: MIT (see LICENSE). Website: https://dreamports.net',
    '',
  ].join('\n');
}

async function ensureAppImageRuntime(archKey, { log = console.log } = {}) {
  const spec = APPIMAGE_RUNTIMES[archKey];
  if (!spec) throw new Error(`Unsupported Linux AppImage architecture: ${archKey}`);
  const cacheDir = join(LOCAL, 'appimage');
  mkdirSync(cacheDir, { recursive: true });
  const cachePath = join(cacheDir, `runtime-${archKey}`);
  if (existsSync(cachePath)) {
    const existing = readFileSync(cachePath);
    if (sha256Buffer(existing) === spec.sha256) return cachePath;
    rmSync(cachePath, { force: true });
  }
  log(`Fetching AppImage type2-runtime (${archKey})...`);
  const bytes = await fetchChecked(spec.url, spec.sha256, `AppImage type2-runtime (${archKey})`, { log });
  writeFileSync(cachePath, bytes, { mode: 0o755 });
  return cachePath;
}

function resolveLinuxSdl3Lib(binPath) {
  const sdl = sdl3Flags();
  if (sdl?.libDir && existsSync(sdl.libDir)) {
    const names = readdirSync(sdl.libDir).filter(n => n.startsWith('libSDL3.so.0')).sort();
    if (names.length > 0) {
      return realpathSync(join(sdl.libDir, names[0]));
    }
    const base = join(sdl.libDir, 'libSDL3.so');
    if (existsSync(base)) return realpathSync(base);
  }
  const ldd = runTool('ldd', [binPath], 'Inspecting SDL3 shared library on Linux');
  for (const line of ldd.stdout.split(/\r?\n/)) {
    const m = /libSDL3\.so\S*\s*=>\s*(\S+)/.exec(line);
    if (m && m[1] !== 'not' && existsSync(m[1])) return realpathSync(m[1]);
  }
  throw new Error('Could not locate libSDL3.so.0 for Linux packaging.');
}

async function packageLinux(outDir, { icons, workDir, log = console.log } = {}) {
  const archKey = process.arch === 'arm64' ? 'arm64' : 'x64';
  const stage = join(workDir, 'linux-stage');
  rmSync(stage, { recursive: true, force: true });
  mkdirSync(stage, { recursive: true });

  const appDir = join(stage, 'Dreamports.AppDir');
  mkdirSync(join(appDir, 'usr', 'bin'), { recursive: true });
  mkdirSync(join(appDir, 'usr', 'lib'), { recursive: true });
  mkdirSync(join(appDir, 'usr', 'share', 'applications'), { recursive: true });
  mkdirSync(join(appDir, 'usr', 'share', 'icons', 'hicolor', '256x256', 'apps'), { recursive: true });
  mkdirSync(join(appDir, 'usr', 'share', 'metainfo'), { recursive: true });
  mkdirSync(join(appDir, 'usr', 'share', 'licenses', 'dreamports'), { recursive: true });

  const appBin = join(appDir, 'usr', 'bin', 'dreamports-launcher');
  log('Building Linux dreamports-launcher with $ORIGIN/../lib rpath...');
  buildLauncher(appBin, { rpaths: ['$ORIGIN/../lib'] });
  chmodSync(appBin, 0o755);

  const sdlSrc = resolveLinuxSdl3Lib(appBin);
  const sdlDest = join(appDir, 'usr', 'lib', 'libSDL3.so.0');
  copyFileSync(sdlSrc, sdlDest);
  chmodSync(sdlDest, 0o755);
  try {
    symlinkSync('libSDL3.so.0', join(appDir, 'usr', 'lib', 'libSDL3.so'));
  } catch {
    // Ignore if filesystem disallows symlinks
  }

  const readelf = spawnSync('readelf', ['-d', appBin], { encoding: 'utf8' });
  if (readelf.status === 0) {
    if (!readelf.stdout.includes('$ORIGIN/../lib')) {
      throw new Error(`Expected $ORIGIN/../lib RPATH/RUNPATH in ${appBin}, got:\n${readelf.stdout}`);
    }
    if (readelf.stdout.includes('.dreamports/sdl3')) {
      throw new Error(`Found host build rpath leak (.dreamports/sdl3) in ${appBin}.`);
    }
  }

  const appRun = join(appDir, 'AppRun');
  writeFileSync(appRun, [
    '#!/bin/sh',
    'set -eu',
    'HERE="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"',
    'export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"',
    'exec "$HERE/usr/bin/dreamports-launcher" "$@"',
    '',
  ].join('\n'), { mode: 0o755 });
  chmodSync(appRun, 0o755);

  const desktopSrc = join(PACKAGING_DIR, `${APP_ID}.desktop`);
  copyFileSync(desktopSrc, join(appDir, `${APP_ID}.desktop`));
  copyFileSync(desktopSrc, join(appDir, 'usr', 'share', 'applications', `${APP_ID}.desktop`));
  copyFileSync(icons.png256, join(appDir, `${APP_ID}.png`));
  copyFileSync(icons.png256, join(appDir, '.DirIcon'));
  copyFileSync(icons.png256, join(appDir, 'usr', 'share', 'icons', 'hicolor', '256x256', 'apps', `${APP_ID}.png`));
  copyFileSync(join(PACKAGING_DIR, `${APP_ID}.metainfo.xml`), join(appDir, 'usr', 'share', 'metainfo', `${APP_ID}.metainfo.xml`));
  copyFileSync(join(LAUNCHER_DIR, 'LICENSE'), join(appDir, 'usr', 'share', 'licenses', 'dreamports', 'LICENSE'));

  const runtimePath = await ensureAppImageRuntime(archKey, { log });
  const squashPath = join(stage, 'payload.squashfs');
  log('Building SquashFS payload for AppImage...');
  runTool('mksquashfs', [appDir, squashPath, '-root-owned', '-noappend', '-comp', 'gzip', '-quiet'], 'Packing AppImage SquashFS');

  const appImageName = `Dreamports-linux-${archKey}.AppImage`;
  const appImagePath = join(outDir, appImageName);
  const runtimeBytes = readFileSync(runtimePath);
  const squashBytes = readFileSync(squashPath);
  writeFileSync(appImagePath, Buffer.concat([runtimeBytes, squashBytes]), { mode: 0o755 });
  chmodSync(appImagePath, 0o755);

  // Portable tar.gz bundle alongside AppImage
  const tarBase = `dreamports-linux-${archKey}`;
  const tarStage = join(stage, tarBase);
  mkdirSync(join(tarStage, 'bin'), { recursive: true });
  mkdirSync(join(tarStage, 'lib'), { recursive: true });
  copyFileSync(appBin, join(tarStage, 'bin', 'dreamports-launcher'));
  chmodSync(join(tarStage, 'bin', 'dreamports-launcher'), 0o755);
  copyFileSync(sdlSrc, join(tarStage, 'lib', 'libSDL3.so.0'));
  chmodSync(join(tarStage, 'lib', 'libSDL3.so.0'), 0o755);
  copyFileSync(join(LAUNCHER_DIR, 'LICENSE'), join(tarStage, 'LICENSE'));
  writeFileSync(join(tarStage, 'README.txt'), portableReadmeText());
  writeFileSync(join(tarStage, 'dreamports-launcher'), [
    '#!/bin/sh',
    'set -eu',
    'HERE="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"',
    'export LD_LIBRARY_PATH="$HERE/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"',
    'exec "$HERE/bin/dreamports-launcher" "$@"',
    '',
  ].join('\n'), { mode: 0o755 });
  chmodSync(join(tarStage, 'dreamports-launcher'), 0o755);

  const tarballName = `Dreamports-linux-${archKey}.tar.gz`;
  const tarballPath = join(outDir, tarballName);
  runTool('tar', ['-czf', tarballPath, '-C', stage, tarBase], 'Creating Linux portable tar.gz');

  return {
    platform: 'linux',
    arch: archKey,
    appImage: appImagePath,
    tarball: tarballPath,
  };
}

function findWindres() {
  const compiler = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
  const candidates = [
    join(dirname(compiler), process.platform === 'win32' ? 'windres.exe' : 'windres'),
    process.platform === 'win32' ? 'windres.exe' : 'windres',
    'x86_64-w64-mingw32-windres',
  ];
  for (const cand of candidates) {
    const res = spawnSync(cand, ['--version'], { encoding: 'utf8' });
    if (!res.error && res.status === 0) return cand;
  }
  return null;
}

function findMakensis() {
  const candidates = [
    'makensis',
    'makensis.exe',
    'C:\\Program Files (x86)\\NSIS\\makensis.exe',
    'C:\\Program Files\\NSIS\\makensis.exe',
  ];
  for (const cand of candidates) {
    const res = spawnSync(cand, ['/VERSION'], { encoding: 'utf8' });
    if (!res.error && res.status === 0) return cand;
  }
  return null;
}

function packageWindows(outDir, { icons, workDir, log = console.log } = {}) {
  const stage = join(workDir, 'win-stage');
  rmSync(stage, { recursive: true, force: true });
  mkdirSync(stage, { recursive: true });

  const rcDir = join(workDir, 'win-res');
  mkdirSync(rcDir, { recursive: true });
  copyFileSync(icons.ico, join(rcDir, 'Dreamports.ico'));
  copyFileSync(join(PACKAGING_DIR, 'windows.manifest'), join(rcDir, 'windows.manifest'));
  copyFileSync(join(PACKAGING_DIR, 'windows.rc'), join(rcDir, 'windows.rc'));

  const extraObjects = [];
  const windres = findWindres();
  if (windres) {
    const resObj = join(rcDir, 'windows.res');
    runTool(windres, ['-O', 'coff', '-i', 'windows.rc', '-o', 'windows.res'], 'Compiling Windows resource icon and manifest', { cwd: rcDir });
    extraObjects.push(resObj);
  }

  const exePath = join(stage, 'dreamports-launcher.exe');
  log('Building Windows dreamports-launcher.exe...');
  buildLauncher(exePath, { extraObjects });
  if (!existsSync(join(stage, 'SDL3.dll'))) {
    throw new Error('Expected SDL3.dll beside Windows dreamports-launcher.exe.');
  }
  copyFileSync(join(LAUNCHER_DIR, 'LICENSE'), join(stage, 'LICENSE'));
  writeFileSync(join(stage, 'README.txt'), portableReadmeText().replace(/\n/g, '\r\n'));

  const zipPath = join(outDir, 'Dreamports-windows-x64.zip');
  rmSync(zipPath, { force: true });
  const tarExe = join(process.env.SystemRoot ?? 'C:\\Windows', 'System32', 'tar.exe');
  runTool(tarExe, ['-a', '-cf', zipPath, '-C', stage, '.'], 'Creating Windows portable zip');

  let installerPath = null;
  const makensis = findMakensis();
  if (!makensis) {
    throw new Error('NSIS (makensis) is required to build Dreamports-Setup-x64.exe on Windows.');
  }
  installerPath = join(outDir, 'Dreamports-Setup-x64.exe');
  rmSync(installerPath, { force: true });
  log('Building Windows per-user NSIS installer...');
  runTool(makensis, [
    `/DOUT_FILE=${installerPath}`,
    `/DSTAGE_DIR=${stage}`,
    `/DICON_PATH=${icons.ico}`,
    join(PACKAGING_DIR, 'installer.nsi'),
  ], 'Building NSIS installer');

  return {
    platform: 'windows',
    arch: 'x64',
    zip: zipPath,
    installer: installerPath,
    stageDir: stage,
  };
}

function resolveMacSdl3Dylib(exePath) {
  const sdl = sdl3Flags();
  if (sdl?.libDir && existsSync(sdl.libDir)) {
    const candidates = readdirSync(sdl.libDir)
      .filter(n => n === 'libSDL3.0.dylib' || n === 'libSDL3.dylib')
      .sort();
    if (candidates.length > 0) return realpathSync(join(sdl.libDir, candidates[0]));
  }
  const otool = runTool('otool', ['-L', exePath], 'Inspecting SDL3 dylib path on macOS');
  for (const line of otool.stdout.split(/\r?\n/)) {
    const m = /\s+(\S*libSDL3\S*\.dylib)\s+\(/.exec(line);
    if (m && existsSync(m[1])) return realpathSync(m[1]);
  }
  throw new Error('Could not locate libSDL3 dylib for macOS packaging.');
}

function packageMacOS(outDir, { icons, workDir, log = console.log } = {}) {
  const archKey = process.arch === 'arm64' ? 'arm64' : 'x64';
  const stage = join(workDir, 'mac-stage');
  rmSync(stage, { recursive: true, force: true });
  mkdirSync(stage, { recursive: true });

  const appBundle = join(stage, 'Dreamports.app');
  const contentsDir = join(appBundle, 'Contents');
  const macosDir = join(contentsDir, 'MacOS');
  const frameworksDir = join(contentsDir, 'Frameworks');
  const resourcesDir = join(contentsDir, 'Resources');
  mkdirSync(macosDir, { recursive: true });
  mkdirSync(frameworksDir, { recursive: true });
  mkdirSync(resourcesDir, { recursive: true });

  const exePath = join(macosDir, 'dreamports-launcher');
  log('Building macOS Dreamports.app binary with @executable_path/../Frameworks rpath...');
  buildLauncher(exePath, { rpaths: ['@executable_path/../Frameworks'] });
  chmodSync(exePath, 0o755);

  const sdlSrc = resolveMacSdl3Dylib(exePath);
  const bundledDylib = join(frameworksDir, 'libSDL3.0.dylib');
  copyFileSync(sdlSrc, bundledDylib);
  chmodSync(bundledDylib, 0o755);
  runTool('install_name_tool', ['-id', '@rpath/libSDL3.0.dylib', bundledDylib], 'Updating bundled SDL3 dylib ID');

  const otoolBefore = runTool('otool', ['-L', exePath], 'Checking executable dylib references');
  for (const line of otoolBefore.stdout.split(/\r?\n/)) {
    const m = /^\s+(\S*libSDL3\S*\.dylib)\s+\(/.exec(line);
    if (m && !m[1].startsWith('@rpath/')) {
      runTool('install_name_tool', ['-change', m[1], '@rpath/libSDL3.0.dylib', exePath], 'Rewriting SDL3 dylib reference in executable');
    }
  }
  const otoolAfter = runTool('otool', ['-L', exePath], 'Verifying clean macOS dylib references');
  const otoolDeps = otoolAfter.stdout.split(/\r?\n/).slice(1).join('\n');
  if (otoolDeps.includes('.dreamports/sdl3') || otoolDeps.includes('/Users/') || otoolDeps.includes('/opt/homebrew')) {
    throw new Error(`macOS executable still references build-host SDL3 path:\n${otoolAfter.stdout}`);
  }

  writeFileSync(join(contentsDir, 'Info.plist'), renderInfoPlist());
  if (icons.icns && existsSync(icons.icns)) {
    copyFileSync(icons.icns, join(resourcesDir, 'Dreamports.icns'));
  }
  copyFileSync(join(LAUNCHER_DIR, 'LICENSE'), join(resourcesDir, 'LICENSE'));

  const signIdentity = process.env.MACOS_SIGN_IDENTITY || '-';
  const signArgs = signIdentity === '-'
    ? ['--force', '--sign', '-']
    : ['--force', '--options', 'runtime', '--timestamp', '--sign', signIdentity];
  log(`Signing Dreamports.app with codesign identity "${signIdentity}"...`);
  runTool('codesign', [...signArgs, bundledDylib], 'Signing bundled SDL3 dylib');
  runTool('codesign', [...signArgs, appBundle], 'Signing Dreamports.app');
  runTool('codesign', ['--verify', '--deep', '--strict', appBundle], 'Verifying signed Dreamports.app');

  const zipPath = join(outDir, `Dreamports-macos-${archKey}.zip`);
  rmSync(zipPath, { force: true });
  runTool('ditto', ['-c', '-k', '--sequesterRsrc', '--keepParent', appBundle, zipPath], 'Creating macOS app zip');

  const dmgStage = join(stage, 'dmg-root');
  mkdirSync(dmgStage, { recursive: true });
  cpSync(appBundle, join(dmgStage, 'Dreamports.app'), { recursive: true });
  symlinkSync('/Applications', join(dmgStage, 'Applications'));
  copyFileSync(join(LAUNCHER_DIR, 'LICENSE'), join(dmgStage, 'LICENSE'));
  writeFileSync(join(dmgStage, 'README.txt'), portableReadmeText());

  const dmgPath = join(outDir, `Dreamports-macos-${archKey}.dmg`);
  rmSync(dmgPath, { force: true });
  runTool('hdiutil', ['create', '-volname', 'Dreamports', '-srcfolder', dmgStage, '-ov', '-format', 'UDZO', dmgPath], 'Creating macOS DMG');

  const notaryProfile = process.env.MACOS_NOTARY_PROFILE;
  if (notaryProfile && signIdentity !== '-') {
    runTool('xcrun', ['notarytool', 'submit', dmgPath, '--keychain-profile', notaryProfile, '--wait'], 'Notarizing macOS DMG');
    runTool('xcrun', ['stapler', 'staple', dmgPath], 'Stapling notarization ticket to DMG');
  }

  return {
    platform: 'macos',
    arch: archKey,
    appBundle,
    dmg: dmgPath,
    zip: zipPath,
  };
}

function buildSignedVerifyModule(verifyDir) {
  const keysDir = join(verifyDir, 'keys');
  const signScript = join(LAUNCHER_DIR, 'sign.mjs');
  runTool(process.execPath, [signScript, '--keygen', keysDir], 'Generating ephemeral test signing key');
  const pubKeyHex = readFileSync(join(keysDir, 'dreamports-release.pub'), 'utf8').trim();
  const privKeyPath = join(keysDir, 'dreamports-release.key');

  const src = join(verifyDir, 'pkg_verify_mod.c');
  const modPath = join(verifyDir, `pkg-verify${sharedLibExt()}`);
  writeFileSync(src, `
#include "module.h"
#include <stdint.h>
#include <string.h>
static uint32_t fb[64 * 48];
static dp_frame cur = { fb, 64, 48, 64 };
static const char *BTNS[] = { "A", "B" };
static const dp_module_info INFO = {
  "pkg-verify", "Package Verify Dreamport", "gba", "Game Boy Advance", "direct",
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
  for (int i = 0; i < n; i++) { l[i] = 0.25f; r[i] = -0.25f; }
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
  const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
  const shared = sharedLibFlags();
  runTool(cc, [
    '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
    '-DDP_MODULE_BUILDING', ...shared, '-I', LAUNCHER_DIR, '-o', modPath, src,
  ], 'Compiling verification module');

  const triple = process.platform === 'win32'
    ? 'windows-x64'
    : process.platform === 'darwin'
      ? (process.arch === 'arm64' ? 'macos-arm64' : 'macos-x64')
      : (process.arch === 'arm64' ? 'linux-arm64' : 'linux-x64');
  runTool(process.execPath, [
    signScript, '--module', modPath, '--target', triple, '--key', privKeyPath,
  ], 'Signing verification module');

  return { modPath, pubKeyHex };
}

function verifyHeadlessOutput(dumpBin, soundBin) {
  const frames = readFileSync(dumpBin);
  if (frames.length !== 10 * (8 + 64 * 48 * 4)) {
    throw new Error(`Expected 10 dumped frames, got ${frames.length} bytes.`);
  }
  if (frames.readUInt32LE(0) !== 64 || frames.readUInt32LE(4) !== 48 || frames.readUInt32LE(8) !== 0xFF22AA44) {
    throw new Error('Packaged headless run produced unexpected pixel output.');
  }
  const sound = readFileSync(soundBin);
  if (sound.length === 0) {
    throw new Error('Packaged headless run produced empty sound output.');
  }
}

function verifyPackagedOutputs(result, workDir, { log = console.log } = {}) {
  const verifyDir = join(LOCAL, 'tmp', `pkg-verify-${process.pid}`);
  rmSync(verifyDir, { recursive: true, force: true });
  mkdirSync(verifyDir, { recursive: true });
  try {
    const { modPath, pubKeyHex } = buildSignedVerifyModule(verifyDir);
    const dumpBin = join(verifyDir, 'frames.bin');
    const soundBin = join(verifyDir, 'sound.bin');
    const profDir = join(verifyDir, 'profile');
    mkdirSync(profDir, { recursive: true });

    const dummyEnv = {
      ...process.env,
      SDL_VIDEODRIVER: 'dummy',
      SDL_AUDIODRIVER: 'dummy',
      APPIMAGE_EXTRACT_AND_RUN: '1',
    };
    const commonArgs = [
      modPath,
      '--headless',
      '--profile', profDir,
      '--trust-pubkey', pubKeyHex,
      '--frames', '10',
      '--dump', dumpBin,
      '--dump-sound', soundBin,
    ];

    if (result.platform === 'linux') {
      log(`Verifying AppImage headlessly: ${basename(result.appImage)}...`);
      runTool(result.appImage, commonArgs, 'Running Linux AppImage headlessly', { env: dummyEnv });
      verifyHeadlessOutput(dumpBin, soundBin);

      const unpackDir = join(verifyDir, 'tar-unpack');
      mkdirSync(unpackDir, { recursive: true });
      runTool('tar', ['-xzf', result.tarball, '-C', unpackDir], 'Unpacking portable Linux tar.gz');
      const tarDump = join(verifyDir, 'tar-frames.bin');
      const tarSound = join(verifyDir, 'tar-sound.bin');
      const wrapper = join(unpackDir, `dreamports-linux-${result.arch}`, 'dreamports-launcher');
      runTool(wrapper, [
        modPath, '--headless', '--profile', profDir, '--trust-pubkey', pubKeyHex,
        '--frames', '10', '--dump', tarDump, '--dump-sound', tarSound,
      ], 'Running portable tar.gz wrapper headlessly', { env: dummyEnv });
      verifyHeadlessOutput(tarDump, tarSound);
    } else if (result.platform === 'macos') {
      log('Verifying signed macOS Dreamports.app headlessly...');
      runTool('codesign', ['--verify', '--deep', '--strict', result.appBundle], 'Verifying codesign before execution');
      const appExe = join(result.appBundle, 'Contents', 'MacOS', 'dreamports-launcher');
      runTool(appExe, commonArgs, 'Running macOS Dreamports.app headlessly', { env: dummyEnv });
      verifyHeadlessOutput(dumpBin, soundBin);
    } else if (result.platform === 'windows') {
      log('Silently installing, running headlessly, and silently uninstalling Windows NSIS package...');
      const instDir = join(verifyDir, 'installed-app');
      const fakeAppData = join(verifyDir, 'appdata');
      const playerMarker = join(fakeAppData, 'Dreamports', 'keep-player-save.txt');
      mkdirSync(dirname(playerMarker), { recursive: true });
      writeFileSync(playerMarker, 'player save data stays safe\n');

      const winEnv = { ...dummyEnv, APPDATA: fakeAppData };
      runTool(result.installer, ['/S', `/D=${instDir}`], 'Silent NSIS install', { env: winEnv });
      const installedExe = join(instDir, 'dreamports-launcher.exe');
      if (!existsSync(installedExe) || !existsSync(join(instDir, 'SDL3.dll'))) {
        throw new Error(`Silent NSIS install missing launcher files in ${instDir}`);
      }
      runTool(installedExe, commonArgs, 'Running installed Windows launcher headlessly', { env: winEnv });
      verifyHeadlessOutput(dumpBin, soundBin);

      const uninstaller = join(instDir, 'Uninstall.exe');
      runTool(uninstaller, ['/S', `_?=${instDir}`], 'Silent NSIS uninstall', { env: winEnv });
      if (existsSync(installedExe)) {
        throw new Error(`Uninstall.exe left ${installedExe} behind.`);
      }
      if (!existsSync(playerMarker)) {
        throw new Error('Uninstall.exe deleted player profile data outside install dir.');
      }
    }
    log('Packaged binary verification passed.');
  } finally {
    rmSync(verifyDir, { recursive: true, force: true });
  }
}

function writeChecksums(outDir) {
  const entries = readdirSync(outDir)
    .filter(name => name !== 'SHA256SUMS' && statSync(join(outDir, name)).isFile())
    .sort();
  const lines = entries.map(name => `${sha256File(join(outDir, name))}  ${name}\n`);
  const sumPath = join(outDir, 'SHA256SUMS');
  writeFileSync(sumPath, lines.join(''));
  return sumPath;
}

/** Builds platform packages into `outDir` and optionally runs end-to-end headless verification. */
export async function buildPackages({ outDir = join(LOCAL, 'packages'), verify = false, log = console.log } = {}) {
  const absOut = resolve(outDir);
  mkdirSync(absOut, { recursive: true });
  const workDir = join(LOCAL, 'tmp', `package-${process.pid}-${Date.now()}`);
  rmSync(workDir, { recursive: true, force: true });
  mkdirSync(workDir, { recursive: true });

  try {
    const iconsDir = join(workDir, 'icons');
    const icons = generateLauncherIcons(iconsDir);
    let result;
    if (process.platform === 'linux') {
      result = await packageLinux(absOut, { icons, workDir, log });
    } else if (process.platform === 'win32') {
      result = packageWindows(absOut, { icons, workDir, log });
    } else if (process.platform === 'darwin') {
      result = packageMacOS(absOut, { icons, workDir, log });
    } else {
      throw new Error(`Unsupported packaging platform: ${process.platform}`);
    }

    const checksums = writeChecksums(absOut);
    result.checksums = checksums;

    if (verify) {
      verifyPackagedOutputs(result, workDir, { log });
    }
    return result;
  } finally {
    rmSync(workDir, { recursive: true, force: true });
  }
}

if (process.argv[1] && resolve(process.argv[1]) === resolve(fileURLToPath(import.meta.url))) {
  const args = process.argv.slice(2);
  const outIdx = args.indexOf('--out');
  const outDir = outIdx >= 0 && args[outIdx + 1] ? args[outIdx + 1] : join(LOCAL, 'packages');
  const verify = args.includes('--verify');
  const res = await buildPackages({ outDir, verify });
  console.log(JSON.stringify(res, null, 2));
}

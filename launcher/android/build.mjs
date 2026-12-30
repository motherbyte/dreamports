/*
 * Pure-Node Android APK builder and ELF/APK verifier for the Dreamports native launcher.
 * Cross-compiles SDL3, launcher core (libmain.so), optional game modules, and Java/Dex
 * wrappers via the Android SDK & NDK without requiring Gradle.
 *
 * SPDX-License-Identifier: MIT
 */

import { spawnSync } from 'node:child_process';
import {
  cpSync,
  existsSync,
  mkdirSync,
  readdirSync,
  readFileSync,
  rmSync,
  statSync,
  writeFileSync,
} from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { deflateRawSync, inflateRawSync } from 'node:zlib';
import { buildGameModule } from '../../tools/lib/c.mjs';
import { fetchChecked } from '../../tools/lib/download.mjs';
import { buildJobs } from '../../tools/lib/jobs.mjs';
import { LOCAL, REPO } from '../../tools/lib/paths.mjs';
import { renderIconPng } from '../packaging/icons.mjs';
import { MODULE_WAY } from '../build.mjs';
import { SDL3_SOURCE_SHA256, SDL3_SOURCE_URL, SDL3_VERSION } from '../sdl3.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const LAUNCHER_DIR = dirname(HERE);
const SDL3_ANDROID_STAMP = '.dreamports-sdl3-android-version';

export const ANDROID_ALLOWED_NEEDED = new Set([
  'libSDL3.so',
  'libGLESv1_CM.so',
  'libGLESv2.so',
  'libEGL.so',
  'libOpenSLES.so',
  'libaaudio.so',
  'libandroid.so',
  'libcamera2ndk.so',
  'libmediandk.so',
  'liblog.so',
  'libm.so',
  'libdl.so',
  'libc.so',
]);

const ABI_CONFIG = {
  'arm64-v8a': {
    arch: 'arm64',
    machine: 183,
    machineName: 'aarch64',
    clangPrefix: 'aarch64-linux-android26-clang',
  },
  x86_64: {
    arch: 'x64',
    machine: 62,
    machineName: 'x86_64',
    clangPrefix: 'x86_64-linux-android26-clang',
  },
};

const CRC_TABLE = (() => {
  const table = new Uint32Array(256);
  for (let i = 0; i < 256; i++) {
    let c = i;
    for (let k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320 ^ (c >>> 1)) : (c >>> 1);
    table[i] = c >>> 0;
  }
  return table;
})();

function crc32(buf) {
  let c = 0xFFFFFFFF;
  for (let i = 0; i < buf.length; i++) c = CRC_TABLE[(c ^ buf[i]) & 0xFF] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}

function cmpVersionDesc(a, b) {
  const pa = a.replace(/[^0-9.]/g, '').split('.').map(n => Number(n) || 0);
  const pb = b.replace(/[^0-9.]/g, '').split('.').map(n => Number(n) || 0);
  const len = Math.max(pa.length, pb.length);
  for (let i = 0; i < len; i++) {
    const da = pa[i] ?? 0;
    const db = pb[i] ?? 0;
    if (da !== db) return db - da;
  }
  return b.localeCompare(a);
}

/** Discovers installed Android SDK build-tools, platform jar, NDK clang, and JDK tools cleanly. */
export function discoverAndroidToolchain(
  env = process.env,
  { abi = 'arm64-v8a', existsFn = existsSync, readdirFn = readdirSync } = {}
) {
  const cfg = ABI_CONFIG[abi];
  if (!cfg) throw new Error(`Unsupported Android ABI: ${abi}`);

  const sdkCandidates = [
    env.ANDROID_HOME,
    env.ANDROID_SDK_ROOT,
    '/usr/local/lib/android/sdk',
  ].filter(Boolean);
  const sdkRoot = sdkCandidates.find(dir => existsFn(join(dir, 'build-tools')) || existsFn(join(dir, 'platforms')));
  if (!sdkRoot) {
    throw new Error('Android SDK not found (set ANDROID_HOME or ANDROID_SDK_ROOT).');
  }

  const btDir = join(sdkRoot, 'build-tools');
  const btVersions = existsFn(btDir) ? [...readdirFn(btDir)].sort(cmpVersionDesc) : [];
  let buildToolsDir = null;
  let buildToolsVersion = null;
  for (const ver of btVersions) {
    const dir = join(btDir, ver);
    if (['aapt2', 'd8', 'zipalign', 'apksigner'].every(tool => existsFn(join(dir, tool)))) {
      buildToolsDir = dir;
      buildToolsVersion = ver;
      break;
    }
  }
  if (!buildToolsDir) {
    throw new Error(`Android build-tools with aapt2/d8/zipalign/apksigner not found under ${btDir}.`);
  }
  const buildToolsMajor = Number(/^(\d+)/.exec(buildToolsVersion)?.[1] ?? 0);

  const platDir = join(sdkRoot, 'platforms');
  const platforms = existsFn(platDir)
    ? [...readdirFn(platDir)]
        .map(name => ({ name, api: Number(/^android-(\d+)/.exec(name)?.[1] ?? 0) }))
        .filter(item => item.api >= 26 && existsFn(join(platDir, item.name, 'android.jar')))
        .sort((a, b) => b.api - a.api)
    : [];
  if (platforms.length === 0) {
    throw new Error(`No Android platform >= 26 with android.jar found under ${platDir}.`);
  }
  const androidJar = join(platDir, platforms[0].name, 'android.jar');

  const ndkPool = [
    env.ANDROID_NDK_HOME,
    env.ANDROID_NDK_LATEST_HOME,
    env.ANDROID_NDK_ROOT,
  ].filter(Boolean);
  const ndkParent = join(sdkRoot, 'ndk');
  if (existsFn(ndkParent)) {
    for (const ver of [...readdirFn(ndkParent)].sort(cmpVersionDesc)) {
      ndkPool.push(join(ndkParent, ver));
    }
  }
  if (existsFn(join(sdkRoot, 'ndk-bundle'))) ndkPool.push(join(sdkRoot, 'ndk-bundle'));

  let ndkRoot = null;
  let clang = null;
  let stripTool = null;
  for (const cand of ndkPool) {
    if (!existsFn(join(cand, 'build', 'cmake', 'android.toolchain.cmake'))) continue;
    const prebuiltDir = join(cand, 'toolchains', 'llvm', 'prebuilt');
    if (!existsFn(prebuiltDir)) continue;
    for (const host of readdirFn(prebuiltDir)) {
      const binDir = join(prebuiltDir, host, 'bin');
      const cc = join(binDir, cfg.clangPrefix);
      if (existsFn(cc)) {
        ndkRoot = cand;
        clang = cc;
        const st = join(binDir, 'llvm-strip');
        stripTool = existsFn(st) ? st : null;
        break;
      }
    }
    if (ndkRoot) break;
  }
  if (!ndkRoot || !clang) {
    throw new Error(`Android NDK LLVM toolchain (${cfg.clangPrefix}) not found.`);
  }

  const javaBin = env.JAVA_HOME && existsFn(join(env.JAVA_HOME, 'bin', 'javac'))
    ? join(env.JAVA_HOME, 'bin')
    : null;
  const javac = javaBin ? join(javaBin, 'javac') : 'javac';
  const keytool = javaBin && existsFn(join(javaBin, 'keytool')) ? join(javaBin, 'keytool') : 'keytool';

  return {
    sdkRoot,
    buildToolsDir,
    buildToolsVersion,
    buildToolsMajor,
    aapt2: join(buildToolsDir, 'aapt2'),
    d8: join(buildToolsDir, 'd8'),
    zipalign: join(buildToolsDir, 'zipalign'),
    apksigner: join(buildToolsDir, 'apksigner'),
    androidJar,
    platformApi: platforms[0].api,
    ndkRoot,
    cmakeToolchain: join(ndkRoot, 'build', 'cmake', 'android.toolchain.cmake'),
    clang,
    stripTool,
    javac,
    keytool,
  };
}

/** Validates an ELF64 shared library's architecture, 16 KB PT_LOAD alignment, DT_NEEDED libs, and exported symbols. */
export function parseElf64Info(buf) {
  if (!Buffer.isBuffer(buf) || buf.length < 64) {
    throw new Error('Not a valid ELF64 file (too short).');
  }
  if (buf[0] !== 0x7f || buf[1] !== 0x45 || buf[2] !== 0x4c || buf[3] !== 0x46) {
    throw new Error('Missing ELF magic bytes.');
  }
  if (buf[4] !== 2 || buf[5] !== 1) {
    throw new Error('Expected 64-bit little-endian ELF.');
  }
  const type = buf.readUInt16LE(16);
  const machine = buf.readUInt16LE(18);
  const machineName = machine === 183 ? 'aarch64' : machine === 62 ? 'x86_64' : `unknown-${machine}`;

  const phoff = Number(buf.readBigUInt64LE(32));
  const shoff = Number(buf.readBigUInt64LE(40));
  const phentsize = buf.readUInt16LE(54);
  const phnum = buf.readUInt16LE(56);
  const shentsize = buf.readUInt16LE(58);
  const shnum = buf.readUInt16LE(60);

  let minLoadAlign = Infinity;
  let maxLoadAlign = 0;
  let loadCount = 0;
  for (let i = 0; i < phnum; i++) {
    const off = phoff + i * phentsize;
    if (off + 56 > buf.length) break;
    const pType = buf.readUInt32LE(off);
    if (pType === 1) {
      const align = Number(buf.readBigUInt64LE(off + 48));
      loadCount++;
      if (align < minLoadAlign) minLoadAlign = align;
      if (align > maxLoadAlign) maxLoadAlign = align;
    }
  }
  const sections = [];
  for (let i = 0; i < shnum; i++) {
    const off = shoff + i * shentsize;
    if (off + 64 > buf.length) break;
    sections.push({
      type: buf.readUInt32LE(off + 4),
      offset: Number(buf.readBigUInt64LE(off + 24)),
      size: Number(buf.readBigUInt64LE(off + 32)),
      link: buf.readUInt32LE(off + 40),
      entsize: Number(buf.readBigUInt64LE(off + 56)),
    });
  }

  const readCString = (strSec, nameOff) => {
    if (!strSec || nameOff >= strSec.size) return '';
    const start = strSec.offset + nameOff;
    let end = start;
    const limit = Math.min(buf.length, strSec.offset + strSec.size);
    while (end < limit && buf[end] !== 0) end++;
    return buf.subarray(start, end).toString('utf8');
  };

  const needed = [];
  const exportedSymbols = new Set();
  for (const sec of sections) {
    if (sec.type === 6) {
      const strSec = sections[sec.link];
      const step = sec.entsize >= 16 ? sec.entsize : 16;
      for (let off = sec.offset; off + 16 <= Math.min(buf.length, sec.offset + sec.size); off += step) {
        const dTag = buf.readBigInt64LE(off);
        const dVal = Number(buf.readBigUInt64LE(off + 8));
        if (dTag === 0n) break;
        if (dTag === 1n) {
          const lib = readCString(strSec, dVal);
          if (lib) needed.push(lib);
        }
      }
    } else if (sec.type === 11) {
      const strSec = sections[sec.link];
      const step = sec.entsize >= 24 ? sec.entsize : 24;
      for (let off = sec.offset; off + 24 <= Math.min(buf.length, sec.offset + sec.size); off += step) {
        const stName = buf.readUInt32LE(off);
        const stInfo = buf[off + 4];
        const stShndx = buf.readUInt16LE(off + 6);
        const bind = stInfo >> 4;
        if (stShndx !== 0 && (bind === 1 || bind === 2)) {
          const name = readCString(strSec, stName);
          if (name) exportedSymbols.add(name);
        }
      }
    }
  }

  return {
    class: 64,
    type,
    machine,
    machineName,
    loadCount,
    minLoadAlign: loadCount > 0 ? minLoadAlign : 0,
    maxLoadAlign,
    loadAlignOk: loadCount > 0 && minLoadAlign >= 16384,
    needed,
    exportedSymbols,
  };
}

/** Verifies every `DT_NEEDED` entry belongs strictly to the Android NDK allowlist (+ explicit extra libs). */
export function checkAndroidNeededLibs(needed, allowExtra = []) {
  const allowed = new Set([...ANDROID_ALLOWED_NEEDED, ...allowExtra]);
  const disallowed = needed.filter(lib => !allowed.has(lib));
  return { ok: disallowed.length === 0, disallowed };
}

/** The app icon for Android's launcher mipmaps: the web app's Home Screen tile, as on every computer. */
export function makeIconPng(size) {
  return renderIconPng(size, size, 'rounded');
}

function readZipEntries(buf) {
  let eocdOff = -1;
  const minOff = Math.max(0, buf.length - 65557);
  for (let i = buf.length - 22; i >= minOff; i--) {
    if (buf.readUInt32LE(i) === 0x06054b50) {
      eocdOff = i;
      break;
    }
  }
  if (eocdOff < 0) throw new Error('Invalid ZIP/APK: missing EOCD record.');
  const cdCount = buf.readUInt16LE(eocdOff + 10);
  const cdOffset = buf.readUInt32LE(eocdOff + 16);

  const entries = new Map();
  let cur = cdOffset;
  for (let i = 0; i < cdCount; i++) {
    if (buf.readUInt32LE(cur) !== 0x02014b50) throw new Error('Invalid ZIP/APK: corrupt central directory.');
    const method = buf.readUInt16LE(cur + 10);
    const crc = buf.readUInt32LE(cur + 16);
    const compSize = buf.readUInt32LE(cur + 20);
    const uncompSize = buf.readUInt32LE(cur + 24);
    const nameLen = buf.readUInt16LE(cur + 28);
    const extraLen = buf.readUInt16LE(cur + 30);
    const commentLen = buf.readUInt16LE(cur + 32);
    const lfhOff = buf.readUInt32LE(cur + 42);
    const name = buf.subarray(cur + 46, cur + 46 + nameLen).toString('utf8');
    cur += 46 + nameLen + extraLen + commentLen;

    const lfhNameLen = buf.readUInt16LE(lfhOff + 26);
    const lfhExtraLen = buf.readUInt16LE(lfhOff + 28);
    const dataStart = lfhOff + 30 + lfhNameLen + lfhExtraLen;
    const rawPayload = buf.subarray(dataStart, dataStart + compSize);
    const data = method === 0 ? Buffer.from(rawPayload) : method === 8 ? inflateRawSync(rawPayload) : null;
    if (!data) throw new Error(`Unsupported ZIP compression method ${method} for ${name}.`);
    entries.set(name, { name, method, crc, compSize, uncompSize, rawPayload, data });
  }
  return entries;
}

function writeZipArchive(items, outPath) {
  const localParts = [];
  const cdParts = [];
  let offset = 0;

  for (const item of items) {
    const nameBuf = Buffer.from(item.name, 'utf8');
    const store = Boolean(item.store);
    const method = store ? 0 : 8;
    const rawData = item.data;
    const payload = store ? rawData : deflateRawSync(rawData);
    const crc = crc32(rawData);

    const lfh = Buffer.alloc(30);
    lfh.writeUInt32LE(0x04034b50, 0);
    lfh.writeUInt16LE(20, 4);
    lfh.writeUInt16LE(0, 6);
    lfh.writeUInt16LE(method, 8);
    lfh.writeUInt32LE(crc, 14);
    lfh.writeUInt32LE(payload.length, 18);
    lfh.writeUInt32LE(rawData.length, 22);
    lfh.writeUInt16LE(nameBuf.length, 26);
    localParts.push(lfh, nameBuf, payload);

    const cd = Buffer.alloc(46);
    cd.writeUInt32LE(0x02014b50, 0);
    cd.writeUInt16LE(20, 4);
    cd.writeUInt16LE(20, 6);
    cd.writeUInt16LE(method, 10);
    cd.writeUInt32LE(crc, 16);
    cd.writeUInt32LE(payload.length, 20);
    cd.writeUInt32LE(rawData.length, 24);
    cd.writeUInt16LE(nameBuf.length, 28);
    cd.writeUInt32LE(offset, 42);
    cdParts.push(cd, nameBuf);

    offset += 30 + nameBuf.length + payload.length;
  }

  const cdBuf = Buffer.concat(cdParts);
  const eocd = Buffer.alloc(22);
  eocd.writeUInt32LE(0x06054b50, 0);
  eocd.writeUInt16LE(items.length, 8);
  eocd.writeUInt16LE(items.length, 10);
  eocd.writeUInt32LE(cdBuf.length, 12);
  eocd.writeUInt32LE(offset, 16);
  mkdirSync(dirname(outPath), { recursive: true });
  writeFileSync(outPath, Buffer.concat([...localParts, cdBuf, eocd]));
}

function runTool(cmd, args, what, { cwd, env } = {}) {
  const res = spawnSync(cmd, args, {
    cwd,
    env: env ?? process.env,
    stdio: ['ignore', 'pipe', 'pipe'],
    encoding: 'utf8',
    maxBuffer: 1 << 25,
  });
  if (res.error) throw new Error(`${what} failed to spawn ${cmd}: ${res.error.message}`);
  if (res.status !== 0) {
    const tail = `${res.stdout ?? ''}\n${res.stderr ?? ''}`.trim().split('\n').slice(-30).join('\n');
    throw new Error(`${what} failed (${cmd}):\n${tail}`);
  }
  return res;
}

function walkFiles(dir, matchExt, out = []) {
  for (const ent of readdirSync(dir)) {
    const p = join(dir, ent);
    if (statSync(p).isDirectory()) walkFiles(p, matchExt, out);
    else if (p.endsWith(matchExt)) out.push(p);
  }
  return out;
}

async function ensureAndroidSdl3(tools, abi, { log = console.log } = {}) {
  const cfg = ABI_CONFIG[abi];
  const base = join(LOCAL, `sdl3-android-${cfg.arch}`);
  const srcRoot = join(base, `SDL3-${SDL3_VERSION}`);
  const buildDir = join(base, 'build');
  const installDir = join(base, 'install');
  const libSdl = join(installDir, 'lib', 'libSDL3.so');
  const stamp = join(installDir, SDL3_ANDROID_STAMP);

  if (
    existsSync(libSdl) &&
    existsSync(join(installDir, 'include', 'SDL3', 'SDL.h')) &&
    existsSync(join(srcRoot, 'android-project', 'app', 'src', 'main', 'java')) &&
    existsSync(stamp) &&
    readFileSync(stamp, 'utf8').trim() === `${SDL3_VERSION}:${abi}`
  ) {
    return { srcRoot, installDir, libSdl };
  }

  mkdirSync(base, { recursive: true });
  const tarball = join(base, `SDL3-${SDL3_VERSION}.tar.gz`);
  if (!existsSync(join(srcRoot, 'CMakeLists.txt'))) {
    log(`Downloading SDL3 ${SDL3_VERSION} source archive...`);
    const archiveBytes = await fetchChecked(
      SDL3_SOURCE_URL,
      SDL3_SOURCE_SHA256,
      `SDL3 ${SDL3_VERSION} source archive`,
      { log }
    );
    writeFileSync(tarball, archiveBytes);
    rmSync(srcRoot, { recursive: true, force: true });
    runTool('tar', ['-xf', tarball, '-C', base], 'extract SDL3 source');
  }

  rmSync(buildDir, { recursive: true, force: true });
  rmSync(installDir, { recursive: true, force: true });
  const ninjaOk = spawnSync('ninja', ['--version'], { stdio: 'ignore' }).status === 0;
  log(`Cross-compiling SDL3 ${SDL3_VERSION} for Android ${abi}...`);
  runTool(
    'cmake',
    [
      '-S', srcRoot,
      '-B', buildDir,
      ...(ninjaOk ? ['-G', 'Ninja'] : []),
      `-DCMAKE_TOOLCHAIN_FILE=${tools.cmakeToolchain}`,
      `-DANDROID_ABI=${abi}`,
      '-DANDROID_PLATFORM=android-26',
      '-DCMAKE_BUILD_TYPE=Release',
      '-DCMAKE_SHARED_LINKER_FLAGS=-Wl,-z,max-page-size=16384',
      '-DSDL_SHARED=ON',
      '-DSDL_STATIC=OFF',
      '-DSDL_TEST_LIBRARY=OFF',
      '-DSDL_TESTS=OFF',
      `-DCMAKE_INSTALL_PREFIX=${installDir}`,
    ],
    'configure SDL3 for Android'
  );
  runTool('cmake', ['--build', buildDir, '--parallel', String(buildJobs())], 'build SDL3 for Android');
  runTool('cmake', ['--install', buildDir], 'install SDL3 for Android');
  writeFileSync(stamp, `${SDL3_VERSION}:${abi}\n`);
  return { srcRoot, installDir, libSdl };
}

function buildMainSharedLib(tools, sdlInfo, outSo) {
  const cSources = [
    'main.c',
    'gpu.c',
    'loader.c',
    'apart.c',
    'ed25519.c',
    'verify.c',
    'downloads.c',
    'downloads_ui.c',
    'audio.c',
    'disc_hash.c',
    'copies.c',
    'profile.c',
    'profile_archive.c',
    'net.c',
    'sync.c',
    'report.c',
    'report_ui.c',
    'rewind.c',
    'controls.c',
    'controls_ui.c',
    'catalog.c',
    'catalog_ui.c',
    'osk_ui.c',
    'video.c',
    'h264.c',
    'media.c',
    'mark.c',
    'font.c',
    'ui_draw.c',
    'canvas.c',
    'labels_bg.c',
    'label_scenes.c',
    'setup_ui.c',
    'settings_ui.c',
    'pause_ui.c',
    'viewer.c',
    'viewer_ui.c',
    'achievements.c',
    'achievements_ui.c',
    'touch_ui.c',
    'theme.c',
    join('host', 'gles2.c'),
    join('host', 'sdl3_gpu.c'),
    join('host', 'sdl3.c'),
    join('host', 'sdl3_canvas.c'),
  ].map(name => join(LAUNCHER_DIR, name));

  mkdirSync(dirname(outSo), { recursive: true });
  runTool(
    tools.clang,
    [
      '-std=c11',
      '-O2',
      '-fwrapv',
      '-fPIC',
      '-shared',
      '-fvisibility=hidden',
      '-ffp-contract=off',
      '-Wall',
      '-Wextra',
      '-Wno-unused-parameter',
      '-Wl,-z,max-page-size=16384',
      '-I', LAUNCHER_DIR,
      '-I', join(sdlInfo.installDir, 'include'),
      '-o', outSo,
      ...cSources,
      '-L', join(sdlInfo.installDir, 'lib'),
      '-lSDL3',
      '-lGLESv2',
      '-lEGL',
      '-landroid',
      '-llog',
      '-lm',
      '-ldl',
    ],
    'compile libmain.so for Android'
  );
  if (tools.stripTool) runTool(tools.stripTool, ['--strip-unneeded', outSo], 'strip libmain.so');
}

/** Verifies APK ZIP contents, ELF64 machine/alignment/DT_NEEDED/exports, and APK signature cleanly. */
export function verifyApk(apkPath, { abi = 'arm64-v8a', apksigner = null, expectedModules = [] } = {}) {
  const cfg = ABI_CONFIG[abi];
  if (!cfg) throw new Error(`Unsupported Android ABI: ${abi}`);
  const entries = readZipEntries(readFileSync(apkPath));

  for (const reqPath of [
    'AndroidManifest.xml',
    'resources.arsc',
    'classes.dex',
    `lib/${abi}/libSDL3.so`,
    `lib/${abi}/libmain.so`,
  ]) {
    if (!entries.has(reqPath)) {
      throw new Error(`APK missing required entry: ${reqPath}`);
    }
  }
  if (entries.get('resources.arsc').method !== 0) {
    throw new Error('resources.arsc must be stored uncompressed (method 0).');
  }

  for (const modSlug of expectedModules) {
    const modPath = `lib/${abi}/libdp_${modSlug}.so`;
    if (!entries.has(modPath)) {
      throw new Error(`APK missing requested game module: ${modPath}`);
    }
  }

  const results = {};
  for (const [name, entry] of entries) {
    if (!name.startsWith(`lib/${abi}/`) || !name.endsWith('.so')) continue;
    const elf = parseElf64Info(entry.data);
    if (elf.machineName !== cfg.machineName) {
      throw new Error(`${name} ELF machine is ${elf.machineName}, expected ${cfg.machineName}.`);
    }
    if (!elf.loadAlignOk) {
      throw new Error(`${name} PT_LOAD p_align (${elf.minLoadAlign}) is below 16384 bytes.`);
    }
    const libChk = checkAndroidNeededLibs(elf.needed);
    if (!libChk.ok) {
      throw new Error(`${name} has disallowed DT_NEEDED dependencies: ${libChk.disallowed.join(', ')}.`);
    }
    if (name.endsWith('/libmain.so') && !elf.exportedSymbols.has('SDL_main')) {
      throw new Error('libmain.so does not export dynamic symbol SDL_main.');
    }
    if (name.includes('/libdp_') && !elf.exportedSymbols.has('dp_module_describe')) {
      throw new Error(`${name} does not export dp_module_describe.`);
    }
    results[name] = {
      machine: elf.machineName,
      minLoadAlign: elf.minLoadAlign,
      needed: elf.needed,
      bytes: entry.data.length,
    };
  }

  if (apksigner) {
    runTool(apksigner, ['verify', '--verbose', apkPath], 'apksigner verify');
  }

  return { entriesCount: entries.size, libraries: results };
}

/** Builds and optionally verifies the signed Android launcher APK cleanly. */
export async function buildAndroidApk({
  abi = 'arm64-v8a',
  out = join(LOCAL, 'packages', `Dreamports-${abi}.apk`),
  modules = [],
  verify = false,
  log = console.log,
} = {}) {
  const tools = discoverAndroidToolchain(process.env, { abi });
  const sdlInfo = await ensureAndroidSdl3(tools, abi, { log });

  const work = join(LOCAL, 'tmp', `android-apk-${abi}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });

  const libStage = join(work, 'lib', abi);
  mkdirSync(libStage, { recursive: true });
  cpSync(sdlInfo.libSdl, join(libStage, 'libSDL3.so'));
  if (tools.stripTool) {
    runTool(tools.stripTool, ['--strip-unneeded', join(libStage, 'libSDL3.so')], 'strip libSDL3.so');
  }

  buildMainSharedLib(tools, sdlInfo, join(libStage, 'libmain.so'));

  const expectedModules = [];
  for (const game of modules) {
    const slug = game.replace(/[^a-z0-9_]/gi, '_');
    const gameDir = join(REPO, 'games', game, 'c');
    if (!existsSync(gameDir)) throw new Error(`Missing game C directory: ${gameDir}`);
    const modOut = join(libStage, `libdp_${slug}.so`);
    const prevCc = process.env.CC;
    process.env.CC = tools.clang;
    try {
      await buildGameModule(gameDir, modOut, { way: MODULE_WAY, target: 'android' });
    } finally {
      if (prevCc === undefined) delete process.env.CC;
      else process.env.CC = prevCc;
    }
    if (tools.stripTool) runTool(tools.stripTool, ['--strip-unneeded', modOut], `strip libdp_${slug}.so`);
    expectedModules.push(slug);
  }

  // Compile SDL3 Java bridge + DreamportsActivity into classes.dex
  const javaOut = join(work, 'classes');
  const dexOut = join(work, 'dex');
  mkdirSync(javaOut, { recursive: true });
  mkdirSync(dexOut, { recursive: true });
  const sdlJavaDir = join(sdlInfo.srcRoot, 'android-project', 'app', 'src', 'main', 'java', 'org', 'libsdl', 'app');
  const javaFiles = [
    ...walkFiles(sdlJavaDir, '.java'),
    join(HERE, 'DreamportsActivity.java'),
  ];
  runTool(
    tools.javac,
    ['--release', '11', '-classpath', tools.androidJar, '-d', javaOut, ...javaFiles],
    'compile Android Java classes'
  );
  const classFiles = walkFiles(javaOut, '.class');
  runTool(
    tools.d8,
    ['--min-api', '26', '--lib', tools.androidJar, '--output', dexOut, ...classFiles],
    'dex classes with d8'
  );

  // Compile resources + manifest via aapt2
  const resSrc = join(work, 'res');
  const mipmapSizes = [
    ['mipmap-mdpi', 48],
    ['mipmap-hdpi', 72],
    ['mipmap-xhdpi', 96],
    ['mipmap-xxhdpi', 144],
    ['mipmap-xxxhdpi', 192],
  ];
  for (const [dirName, px] of mipmapSizes) {
    const dir = join(resSrc, dirName);
    mkdirSync(dir, { recursive: true });
    writeFileSync(join(dir, 'ic_launcher.png'), makeIconPng(px));
  }
  const resFlat = join(work, 'res.zip');
  const baseApk = join(work, 'base.apk');
  runTool(tools.aapt2, ['compile', '--dir', resSrc, '-o', resFlat], 'aapt2 compile resources');
  runTool(
    tools.aapt2,
    [
      'link',
      '-I', tools.androidJar,
      '--manifest', join(HERE, 'AndroidManifest.xml'),
      '--min-sdk-version', '26',
      '--target-sdk-version', String(Math.min(34, tools.platformApi)),
      '-R', resFlat,
      '-o', baseApk,
    ],
    'aapt2 link manifest and resources'
  );

  // Merge base resources/manifest + classes.dex + lib/<abi>/*.so with uncompressed stored resources.arsc and .so libs
  const baseEntries = readZipEntries(readFileSync(baseApk));
  const items = [];
  for (const [name, entry] of baseEntries) {
    items.push({
      name,
      data: entry.data,
      store: name === 'resources.arsc' || entry.method === 0,
    });
  }
  items.push({ name: 'classes.dex', data: readFileSync(join(dexOut, 'classes.dex')), store: false });
  for (const soName of readdirSync(libStage).sort()) {
    if (!soName.endsWith('.so')) continue;
    items.push({
      name: `lib/${abi}/${soName}`,
      data: readFileSync(join(libStage, soName)),
      store: true,
    });
  }

  const unalignedApk = join(work, 'unaligned.apk');
  const alignedApk = join(work, 'aligned.apk');
  writeZipArchive(items, unalignedApk);
  const alignArgs = tools.buildToolsMajor >= 35
    ? ['-f', '-P', '16', '4', unalignedApk, alignedApk]
    : ['-f', '-p', '4', unalignedApk, alignedApk];
  runTool(tools.zipalign, alignArgs, 'zipalign APK');

  const keystore = join(work, 'debug.keystore');
  runTool(
    tools.keytool,
    [
      '-genkeypair',
      '-noprompt',
      '-keystore', keystore,
      '-storepass', 'dreamports',
      '-keypass', 'dreamports',
      '-alias', 'dreamports-debug',
      '-keyalg', 'RSA',
      '-keysize', '2048',
      '-validity', '365',
      '-dname', 'CN=Dreamports Debug,O=Dreamports,C=US',
    ],
    'generate ephemeral Android debug keystore'
  );

  mkdirSync(dirname(out), { recursive: true });
  runTool(
    tools.apksigner,
    [
      'sign',
      '--ks', keystore,
      '--ks-pass', 'pass:dreamports',
      '--key-pass', 'pass:dreamports',
      '--ks-key-alias', 'dreamports-debug',
      '--out', out,
      alignedApk,
    ],
    'sign Android APK'
  );

  let verifyReport = null;
  if (verify) {
    verifyReport = verifyApk(out, { abi, apksigner: tools.apksigner, expectedModules });
  }
  rmSync(work, { recursive: true, force: true });
  return { out, abi, expectedModules, verifyReport };
}

function parseCli(argv) {
  const opts = { abi: 'arm64-v8a', out: null, modules: [], verify: false, verifyOnly: null };
  for (let i = 0; i < argv.length; i++) {
    const arg = argv[i];
    if (arg === '--abi' && argv[i + 1]) opts.abi = argv[++i];
    else if (arg === '--out' && argv[i + 1]) opts.out = resolve(argv[++i]);
    else if (arg === '--module' && argv[i + 1]) opts.modules.push(argv[++i]);
    else if (arg === '--verify') opts.verify = true;
    else if (arg === '--verify-only' && argv[i + 1]) opts.verifyOnly = resolve(argv[++i]);
    else throw new Error(`Unknown or incomplete option: ${arg}`);
  }
  if (!opts.out) opts.out = join(LOCAL, 'packages', `Dreamports-${opts.abi}.apk`);
  return opts;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const opts = parseCli(process.argv.slice(2));
  if (opts.verifyOnly) {
    const rep = verifyApk(opts.verifyOnly, { abi: opts.abi, expectedModules: opts.modules });
    console.log(JSON.stringify({ ok: true, apk: opts.verifyOnly, ...rep }, null, 2));
  } else {
    const res = await buildAndroidApk(opts);
    console.log(JSON.stringify({ ok: true, apk: res.out, abi: res.abi, verify: res.verifyReport }, null, 2));
  }
}

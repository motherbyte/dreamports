// Shared helpers, content-keyed launcher build, and object cache for tools/test/launcher-module-*.test.mjs.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { spawn, spawnSync } from 'node:child_process';
import {
  copyFileSync,
  existsSync,
  mkdirSync,
  readdirSync,
  readFileSync,
  renameSync,
  rmSync,
  statSync,
  utimesSync,
  writeFileSync,
} from 'node:fs';
import { basename, dirname, isAbsolute, join, relative, resolve, sep } from 'node:path';
import { threadId } from 'node:worker_threads';
import { LAUNCHER_DIR, buildLauncher, buildWasm, cKit, launcherNetLibs, sdl3Flags, sharedLibExt } from '../lib/c.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { oneAtATime } from '../lib/shared.mjs';

export const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
export const ext = sharedLibExt();

const CACHE_ROOT = join(LOCAL, 'c', 'launcher-test');
const BIN_CACHE = join(CACHE_ROOT, 'bin');
const OBJ_CACHE = join(CACHE_ROOT, 'obj');
const KIT_C_DIR = join(REPO, 'kit', 'c');
const BIN_NAME = process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher';
const KEPT_DAYS = 14;

const UNCACHEABLE_FLAGS = new Set([
  '-c', '-S', '-E', '-shared', '-dynamiclib', '-include', '-imacros',
  '-fwhole-program', '-combine', '-x', '-M', '-MM', '-MD', '-MMD', '-MG', '-MP', '-MF', '-MT', '-MQ',
]);

// which Mac a compiler builds for, and with which of Apple's own files
const MAC_VARS = ['SDKROOT', 'MACOSX_DEPLOYMENT_TARGET', 'DEVELOPER_DIR'];

const versions = new Map();
function compilerVersion(compiler) {
  if (!versions.has(compiler)) {
    const res = spawnSync(compiler, ['--version'], { encoding: 'utf8' });
    versions.set(compiler, `${res.status ?? ''}\0${res.stdout ?? ''}\0${res.stderr ?? ''}`);
  }
  return versions.get(compiler);
}

function isInside(file, folder) {
  const rel = relative(resolve(folder), resolve(file));
  return rel !== '' && !rel.startsWith('..') && !isAbsolute(rel);
}

function walkFiles(root, match) {
  const out = [];
  const visit = dir => {
    for (const entry of readdirSync(dir, { withFileTypes: true })) {
      const abs = join(dir, entry.name);
      if (entry.isDirectory()) {
        visit(abs);
      } else if (entry.isFile()) {
        const rel = relative(REPO, abs).split(sep).join('/');
        if (match(rel, entry.name)) out.push({ rel, abs });
      }
    }
  };
  if (existsSync(root)) visit(root);
  out.sort((a, b) => (a.rel < b.rel ? -1 : a.rel > b.rel ? 1 : 0));
  return out;
}

function hashFile(hash, rel, abs) {
  const bytes = readFileSync(abs);
  hash.update(`\0${rel}\0${bytes.length}\0`).update(bytes);
}

// Hash every header in launcher/ and kit/c/ so any header edit invalidates cached objects.
function headersDigest() {
  const hash = createHash('sha256');
  const files = [
    ...walkFiles(LAUNCHER_DIR, (_rel, name) => name.endsWith('.h')),
    ...walkFiles(KIT_C_DIR, (_rel, name) => name.endsWith('.h')),
  ];
  for (const file of files) hashFile(hash, file.rel, file.abs);
  return hash.digest('hex');
}

// Hash the SDL3 a build links, by its bytes, as the same version may be built again in the same folder.
function hashSdl(hash, sdl) {
  if (sdl.dllPath && existsSync(sdl.dllPath)) hashFile(hash, 'SDL3.dll', sdl.dllPath);
  if (!sdl.libDir) return;
  for (const name of readdirSync(sdl.libDir).filter(each => /^libSDL3\b/.test(each)).sort()) {
    const at = join(sdl.libDir, name);
    if (statSync(at).isFile()) hashFile(hash, name, at);
  }
}

// Hash every source, header, build rule, compiler identity, SDL3 flag, and relevant env var going into buildLauncher.
function launcherFingerprint(sdl) {
  const hash = createHash('sha256');
  const envVars = [
    'CC', 'CFLAGS', 'LDFLAGS', 'CPATH', 'C_INCLUDE_PATH',
    'LIBRARY_PATH', 'LD_LIBRARY_PATH', 'PKG_CONFIG_PATH', 'PKG_CONFIG_LIBDIR', 'SDL3_PREFIX',
    ...MAC_VARS,
  ].map(name => [name, process.env[name] ?? null]);
  hash.update(JSON.stringify({
    platform: process.platform,
    arch: process.arch,
    cc,
    version: compilerVersion(cc),
    netLibs: launcherNetLibs(),
    sdl,
    envVars,
  }));
  hashSdl(hash, sdl);
  hashFile(hash, 'tools/lib/c.mjs', join(REPO, 'tools', 'lib', 'c.mjs'));
  const files = [
    ...walkFiles(LAUNCHER_DIR, (rel, name) => /\.[ch]$/.test(name) && !/^launcher\/test_[^/]+\.c$/.test(rel)),
    ...walkFiles(KIT_C_DIR, (_rel, name) => /\.[ch]$/.test(name)),
  ];
  for (const file of files) hashFile(hash, file.rel, file.abs);
  return hash.digest('hex');
}

function touch(path) {
  const now = new Date();
  try {
    utimesSync(path, now, now);
  } catch {}
}

const pruned = new Set();
function pruneOld(folder, keep = null) {
  if (pruned.has(folder)) return;
  pruned.add(folder);
  const cutoff = Date.now() - KEPT_DAYS * 24 * 3600 * 1000;
  try {
    for (const name of readdirSync(folder)) {
      if (name === 'turn.db' || name.startsWith('turn.db-')) continue;
      const at = join(folder, name);
      if (keep && at === keep) continue;
      try {
        if (statSync(at).mtimeMs < cutoff) rmSync(at, { recursive: true, force: true });
      } catch {}
    }
  } catch {}
}

function parseCompileArgs(args) {
  let outFile = null;
  let externalIncludes = false;
  const compileFlags = [];
  const linkFlags = [];
  const linkArgs = [];
  const inputs = [];

  for (let i = 0; i < args.length; i++) {
    const arg = args[i];
    if (UNCACHEABLE_FLAGS.has(arg) || arg.startsWith('-flto')) return null;
    if (arg === '-o') {
      if (outFile !== null || i + 1 >= args.length) return null;
      outFile = args[++i];
      continue;
    }
    if (arg === '-I' || arg === '-isystem') {
      if (i + 1 >= args.length) return null;
      const dir = args[++i];
      if (isInside(dir, REPO) && resolve(dir) !== resolve(LAUNCHER_DIR)) return null;
      compileFlags.push(arg, dir);
      if (resolve(dir) !== resolve(LAUNCHER_DIR)) externalIncludes = true;
      continue;
    }
    if (arg.startsWith('-I') && arg.length > 2) {
      const dir = arg.slice(2);
      if (isInside(dir, REPO) && resolve(dir) !== resolve(LAUNCHER_DIR)) return null;
      compileFlags.push(arg);
      if (resolve(dir) !== resolve(LAUNCHER_DIR)) externalIncludes = true;
      continue;
    }
    if (arg === '-D' || arg === '-U') {
      if (i + 1 >= args.length) return null;
      compileFlags.push(arg, args[++i]);
      continue;
    }
    if (arg === '-L' || arg === '-l' || arg === '-framework') {
      if (i + 1 >= args.length) return null;
      linkArgs.push(arg, args[++i]);
      continue;
    }
    if (arg.startsWith('-L') || arg.startsWith('-l') || arg.startsWith('-Wl,')) {
      linkArgs.push(arg);
      continue;
    }
    if (arg === '-pthread') {
      compileFlags.push(arg);
      linkArgs.push(arg);
      continue;
    }
    if (arg.startsWith('-fsanitize=') || arg === '-g' || arg.startsWith('-g')) {
      compileFlags.push(arg);
      linkFlags.push(arg);
      continue;
    }
    if (
      arg.startsWith('-std=') || arg.startsWith('-O') || arg.startsWith('-W')
      || arg.startsWith('-f') || arg.startsWith('-D') || arg.startsWith('-U')
    ) {
      compileFlags.push(arg);
      continue;
    }
    if (!arg.startsWith('-')) {
      if (arg.endsWith('.c')) {
        inputs.push({ kind: 'c', path: arg, cacheable: isInside(arg, LAUNCHER_DIR) });
      } else if (arg.endsWith('.o') || arg.endsWith('.a')) {
        inputs.push({ kind: 'obj', path: arg, cacheable: false });
      } else {
        return null;
      }
      continue;
    }
    return null;
  }

  if (!outFile) return null;
  if (inputs.filter(item => item.cacheable).length < 2) return null;
  return { outFile, compileFlags, linkFlags, linkArgs, inputs, externalIncludes };
}

/**
 * Compiles and links a test binary while caching warning-free launcher/ object files across processes.
 * Falls back to a plain compiler call for shared libraries, single-file compiles, or unfamiliar flags.
 */
export function compileShared(compiler, args, { checkStderr = false } = {}) {
  const parsed = parseCompileArgs(args);
  if (!parsed) return spawnSync(compiler, args, { encoding: 'utf8', maxBuffer: 1 << 24 });

  const { outFile, compileFlags, linkFlags, linkArgs, inputs, externalIncludes } = parsed;
  const hdrHash = headersDigest();
  const sdl = externalIncludes ? sdl3Flags() : null;
  const baseKey = JSON.stringify({
    platform: process.platform,
    arch: process.arch,
    compiler,
    version: compilerVersion(compiler),
    compileFlags,
    hdrHash,
    sdl: sdl ? { version: sdl.version, prefix: sdl.prefix ?? null, cflags: sdl.cflags } : null,
    cpath: process.env.CPATH ?? null,
    cIncludePath: process.env.C_INCLUDE_PATH ?? null,
    mac: MAC_VARS.map(name => process.env[name] ?? null),
  });

  mkdirSync(OBJ_CACHE, { recursive: true });
  const resolved = new Array(inputs.length);
  const misses = [];

  for (let i = 0; i < inputs.length; i++) {
    const item = inputs[i];
    if (!item.cacheable) {
      resolved[i] = item;
      continue;
    }
    const rel = relative(REPO, item.path).split(sep).join('/');
    const hash = createHash('sha256').update(baseKey);
    hashFile(hash, rel, item.path);
    const objPath = join(OBJ_CACHE, `${hash.digest('hex')}.o`);
    resolved[i] = { kind: 'cached', path: item.path, objPath };
    if (existsSync(objPath)) {
      touch(objPath);
    } else {
      misses.push(i);
    }
  }

  // Rotate starting offset by pid so concurrent test files compile different shared files first.
  const start = misses.length ? process.pid % misses.length : 0;
  let wroteAny = false;
  for (let k = 0; k < misses.length; k++) {
    const idx = misses[(start + k) % misses.length];
    const item = resolved[idx];
    if (existsSync(item.objPath)) {
      touch(item.objPath);
      continue;
    }
    const tmpObj = `${item.objPath}.${process.pid}-${threadId}.part`;
    const res = spawnSync(compiler, [...compileFlags, '-c', item.path, '-o', tmpObj], {
      encoding: 'utf8',
      maxBuffer: 1 << 24,
    });
    if (res.status !== 0) {
      rmSync(tmpObj, { force: true });
      return res;
    }
    if ((res.stderr || '').trim() !== '') {
      rmSync(tmpObj, { force: true });
      if (checkStderr) return res;
      return spawnSync(compiler, args, { encoding: 'utf8', maxBuffer: 1 << 24 });
    }
    try {
      renameSync(tmpObj, item.objPath);
      wroteAny = true;
    } catch (err) {
      rmSync(tmpObj, { force: true });
      if (!existsSync(item.objPath)) throw err;
    }
  }
  if (wroteAny) pruneOld(OBJ_CACHE);

  // Compile any non-cached local .c files to temporary objects so link receives only object files.
  const localTemps = [];
  const linkInputs = [];
  try {
    for (let i = 0; i < resolved.length; i++) {
      const item = resolved[i];
      if (item.kind === 'cached') {
        linkInputs.push(item.objPath);
      } else if (item.kind === 'obj') {
        linkInputs.push(item.path);
      } else {
        const tmpLocal = join(dirname(outFile), `${basename(outFile)}.${process.pid}.${i}.o`);
        localTemps.push(tmpLocal);
        const res = spawnSync(compiler, [...compileFlags, '-c', item.path, '-o', tmpLocal], {
          encoding: 'utf8',
          maxBuffer: 1 << 24,
        });
        if (res.status !== 0 || (checkStderr && (res.stderr || '').trim() !== '')) return res;
        if ((res.stderr || '').trim() !== '') {
          return spawnSync(compiler, args, { encoding: 'utf8', maxBuffer: 1 << 24 });
        }
        linkInputs.push(tmpLocal);
      }
    }
    return spawnSync(compiler, [...linkFlags, '-o', outFile, ...linkInputs, ...linkArgs], {
      encoding: 'utf8',
      maxBuffer: 1 << 24,
    });
  } finally {
    for (const tmp of localTemps) rmSync(tmp, { force: true });
  }
}

/**
 * The made-up console's kit, for one test file at a time: getting it writes the console's header, which on a computer
 * with none yet another file would find half written.
 */
export function madeUpKit() {
  mkdirSync(join(LOCAL, 'c'), { recursive: true });
  return oneAtATime(join(LOCAL, 'c'), () => cKit('made-up'), { doing: 'writing the made-up console\'s header' });
}

/**
 * buildWasm, for test files that run at once: what it keeps of a build is moved into place, which Windows refuses while
 * another file reads the one already there, so it waits a moment and builds again, up to five times.
 */
export async function buildWasmBeside(...args) {
  for (let tries = 1; ; tries++) {
    try {
      return await buildWasm(...args);
    } catch (error) {
      if (process.platform !== 'win32' || tries === 5 || !['EPERM', 'EACCES', 'EBUSY'].includes(error.code)) throw error;
      await new Promise(done => setTimeout(done, 100 * tries));
    }
  }
}

export function runCompile(args) {
  const res = compileShared(cc, args, { checkStderr: true });
  assert.equal(res.status, 0, `${cc} failed:\n${res.stderr}`);
  assert.equal((res.stderr || '').trim(), '', `unexpected compiler warnings:\n${res.stderr}`);
}

let built = null;
let builtKey = null;

/**
 * The launcher, built once per content key and shared across concurrent test processes via oneAtATime and
 * an atomic folder rename, so an edit to launcher/, kit/c/, or build flags never reuses a stale binary.
 */
export function builtLauncher() {
  const sdl = sdl3Flags();
  if (!sdl) throw new Error('SDL3 is required to build the launcher: run node launcher/sdl3.mjs or install libsdl3-dev.');
  const key = launcherFingerprint(sdl);
  if (built && builtKey === key && existsSync(built)) return built;

  const folder = join(BIN_CACHE, key);
  const bin = join(folder, BIN_NAME);
  const needsDll = process.platform === 'win32' && Boolean(sdl.dllPath && existsSync(sdl.dllPath));
  const whole = () => existsSync(bin) && (!needsDll || existsSync(join(folder, 'SDL3.dll')));

  if (whole()) {
    touch(folder);
    built = bin;
    builtKey = key;
    return bin;
  }

  mkdirSync(BIN_CACHE, { recursive: true });
  oneAtATime(BIN_CACHE, () => {
    if (whole()) return;
    const making = join(BIN_CACHE, `${key}.making-${process.pid}-${threadId}`);
    rmSync(making, { recursive: true, force: true });
    mkdirSync(making, { recursive: true });
    try {
      buildLauncher(join(making, BIN_NAME));
      if (existsSync(folder) && !whole()) rmSync(folder, { recursive: true, force: true });
      try {
        renameSync(making, folder);
      } catch (err) {
        if (!whole()) throw err;
      }
    } finally {
      rmSync(making, { recursive: true, force: true });
    }
    pruneOld(BIN_CACHE, folder);
  }, { wait: 180000, doing: 'building the launcher' });

  touch(folder);
  built = bin;
  builtKey = key;
  return bin;
}

/** A test's own copy of the launcher in its folder `dir`, with the SDL3.dll beside it that Windows needs. */
export function launcherIn(dir) {
  const bin = builtLauncher();
  const from = dirname(bin);
  mkdirSync(dir, { recursive: true });
  for (const name of readdirSync(from)) {
    const src = join(from, name);
    if (statSync(src).isFile()) copyFileSync(src, join(dir, name));
  }
  return join(dir, basename(bin));
}

/** A profile folder that is signed in to the server at `url`, with syncing on. */
export function signedInProfile(dir, url) {
  mkdirSync(dir, { recursive: true });
  writeFileSync(join(dir, 'settings.tsv'), `dp-profile-v1\nsync_enabled\t1\nserver_url\t${url}\n`);
  writeFileSync(
    join(dir, 'auth.tsv'),
    `dp-auth-v1\nserver_url\t${url}\nplayer_name\ttester\ntoken\tdpa_MADE_UP_FOR_A_LOCAL_TEST_0000\n`,
    { mode: 0o600 },
  );
  return dir;
}

/**
 * Runs the launcher with no window, giving how long it took to say how the game went, if it did, and to end.
 * `onOver` is called with its process as soon as it has said it.
 */
export function runTimed(launcher, args, onOver = () => {}) {
  return new Promise(done => {
    const started = Date.now();
    let over = null;
    let stdout = '';
    let stderr = '';
    const child = spawn(launcher, ['--allow-unsigned', '--headless', ...args], {
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' },
      stdio: ['ignore', 'pipe', 'pipe'],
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

export function buildTestLoader(dir) {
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

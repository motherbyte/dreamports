// wasm2c, the WebAssembly group's translator of a module into C (github.com/WebAssembly/wabt, WABT, under the Apache
// License 2.0): it turns a game's own module, the one the page runs, into C the computer's compiler builds
// (lib/c.mjs, buildNative's `module`), with the few C files of its runtime beside it. A game of twins keeps its
// pointers in 32 bits and its values at the console's addresses, which no build of its C for a 64-bit computer can,
// and its module does both as it does in the browser (docs/NATIVE-LAUNCHER.md, The module turned into C: wasm2c).
//
// The program is WABT's own build of wasm2c to WebAssembly, for WASI, from its release, which Node.js runs: so it is
// the same program on every computer, with nothing to build or install, as GCC 2.7.2 is for the PlayStation (#1558).
// The runtime's C files come from WABT's repository at the commit that release names. All of it is checked against
// the SHA-256 pinned here, got once, and kept in .dreamports/wasm2c/, which never goes in a commit. `npm run dp --
// setup` gets it beforehand.

import { spawn } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, renameSync, rmSync, writeFileSync } from 'node:fs';
import { basename, dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { gunzipSync } from 'node:zlib';
import { filesIn } from './binaryen.mjs';
import { fetchChecked } from './download.mjs';
import { LOCAL } from './paths.mjs';

/** WABT's version, the same on every computer so the same module comes out as the same C everywhere. */
export const WABT_VERSION = '1.0.37';
/** The commit that version's tag names in WABT's repository, which the runtime's files are taken from. */
export const WABT_COMMIT = '5e81f6aeddf94fd7743c8c2049f5084c74ff6ab1';

// the program, in the release's build for WASI, a .tar.gz of every WABT tool, of which only wasm2c is kept
const PROGRAM = {
  url: `https://github.com/WebAssembly/wabt/releases/download/${WABT_VERSION}/wabt-${WABT_VERSION}-wasi.tar.gz`,
  sha256: '7fc60b5f513ed874fb4c81aee0ed0f20b53f6f80f161014894ab2a0e9ae2633f',
  name: `wabt-${WABT_VERSION}/bin/wasm2c`,
};
// the runtime a program built from wasm2c's C is built with, and the licence, each as the repository has it at that
// commit, from GitHub or else from jsDelivr's copy of it
const RUNTIME = {
  'wasm2c/wasm-rt.h': '189c29ac659ea79c0fb5d49d49b85a625d1491410548aa2708f581459f7f39ab',
  'wasm2c/wasm-rt-impl.h': 'dd8fbe19ba42258bb3a235017b82399c63fead4c932ad45197e77ca75b00d562',
  'wasm2c/wasm-rt-impl.c': '614b99afca52260980fd0129e7fa7432d609315973fe5e44d912f48ed201b1c1',
  'wasm2c/wasm-rt-mem-impl.c': 'f7e1f9bce7ab28eec1888f68997bbb1a1aa5f9560c28fda9182b35a7323b9bd4',
  'wasm2c/wasm-rt-mem-impl-helper.inc': '6d2eef9f61270f49a48c8ded83edecbe41aeafba1e0548f243f41fa95373a281',
  'wasm2c/wasm-rt-impl-tableops.inc': 'b3de40e60ccebb00fd3858498cffd0636673ad5848b93e2452b39888c6ebec8b',
  'wasm2c/wasm-rt-exceptions.h': 'c0609d52ecbac7bb29718b2b8e2b9d3ac6d52a3ef00095227c51e67756836a8d',
  'wasm2c/wasm-rt-exceptions-impl.c': '4e5540848e153eaebd624ed18b48e1667afc53a5ecfa707c100bdfc97acf5380',
  LICENSE: 'cfc7749b96f63bd31c3c42b5c471bf756814053e847c10f3eb003417bc523d30',
};
const sources = path => [`https://raw.githubusercontent.com/WebAssembly/wabt/${WABT_COMMIT}/${path}`, `https://cdn.jsdelivr.net/gh/WebAssembly/wabt@${WABT_COMMIT}/${path}`];

const FOLDER = join(LOCAL, 'wasm2c', WABT_VERSION);
const KEPT = ['wasm2c.wasm', ...Object.keys(RUNTIME).map(path => basename(path))];

/** Where the runtime's C files are, for a build to include and build them. */
export const WASM2C_RUNTIME = FOLDER;
/** The runtime's C files a program is built with. */
export const runtimeSources = () => ['wasm-rt-impl.c', 'wasm-rt-mem-impl.c', 'wasm-rt-exceptions-impl.c'].map(name => join(FOLDER, name));

/** Whether wasm2c is on this computer. */
export const hasWasm2c = () => KEPT.every(name => existsSync(join(FOLDER, name)));

/** Gets wasm2c and its runtime if they aren't here, saying so. */
export async function ensureWasm2c(log = console.log) {
  if (hasWasm2c()) return;
  log(`Getting wasm2c ${WABT_VERSION}, which turns a game's module into C for a computer, from WABT's release, 3 MB…`);
  const packed = await fetchChecked(PROGRAM.url, PROGRAM.sha256, `wasm2c ${WABT_VERSION}`, { log });
  // the archive's names are checked as it's read, so nothing in it is ever written outside the folder (filesIn)
  const program = filesIn(gunzipSync(packed)).get(PROGRAM.name);
  if (!program) throw new Error(`WABT ${WABT_VERSION}'s release for WASI has no ${PROGRAM.name}.`);
  const kept = { 'wasm2c.wasm': program };
  for (const [path, sha256] of Object.entries(RUNTIME)) kept[basename(path)] = await fetchChecked(sources(path), sha256, `wasm2c's ${basename(path)}`, { log });
  // written beside, then moved, so a setup stopped halfway leaves nothing that looks whole
  const making = `${FOLDER}.making-${process.pid}`;
  rmSync(making, { recursive: true, force: true });
  mkdirSync(making, { recursive: true });
  for (const [name, bytes] of Object.entries(kept)) writeFileSync(join(making, name), bytes);
  rmSync(FOLDER, { recursive: true, force: true });
  try {
    renameSync(making, FOLDER);
  } catch (error) {
    // another build got it at the same moment
    rmSync(making, { recursive: true, force: true });
    if (!hasWasm2c()) throw error;
  }
}

// Node.js runs the program through its WASI, in a process of its own for each module: this file, run as a program
// (below). Node.js's WASI can crash the process it's in. While wasm2c writes the C it makes, Node.js tells V8 of the
// memory it takes for the write, V8 may collect garbage in the middle of that call, and its collector crashes walking
// the stack: a long test that holds a lot of memory met it in five runs of eight (#2235), as the PlayStation's
// compiler did (#1661, ps1/compile-child.mjs). Apart, a crash ends only that process, and wasm2c is asked once more in
// a new one. Node.js still marks its WASI as experimental and says so on the terminal, which isn't what a person
// should see from the tools, so the process is started with its warnings left unsaid.
const SELF = fileURLToPath(import.meta.url);

/**
 * Turns the module in the file `module` into C, `out` (a .c file) and its header beside it (.h), named as a module
 * called `game`, so its functions are w2c_game_<name>. Gets wasm2c first if it isn't here. Says why, in words, when
 * wasm2c says the module can't be turned.
 */
export async function wasm2c(module, out, log, options = {}) {
  const opts = log && typeof log === 'object' ? log : options;
  const logger = typeof log === 'function' ? log : opts.log;
  const outputs = Number.isInteger(opts.numOutputs) && opts.numOutputs > 1 ? opts.numOutputs : 1;
  await ensureWasm2c(logger);
  mkdirSync(resolve(dirname(out)), { recursive: true });
  let stopped;
  for (let attempt = 0; attempt < 2; attempt++) {
    const { status, signal, said } = await apart(resolve(module), resolve(out), outputs);
    if (status === 0) return out;
    // one that ended by itself has said why: only one stopped by a signal, as Node.js's crash stops it, is asked again
    if (!signal) throw new Error(`wasm2c couldn't turn ${basename(module)} into C${said ? `: ${said}` : ''}.`);
    stopped = signal;
  }
  throw new Error(`wasm2c's process stopped twice (${stopped}) before it turned ${basename(module)} into C.`);
}

// wasm2c in a process of its own: its status, or the signal that stopped it, and what it said on its standard error
function apart(module, out, outputs = 1) {
  return new Promise((done, failed) => {
    const running = spawn(process.execPath, ['--no-warnings', SELF, module, out, String(outputs)], { stdio: ['ignore', 'ignore', 'pipe'] });
    let said = '';
    running.stderr.setEncoding('utf8').on('data', text => { said += text; });
    running.on('error', failed);
    running.on('close', (status, signal) => done({ status, signal, said: said.trim() }));
  });
}

/** WABT's licence, as its repository has it, or null before it's got. */
export const wasm2cLicence = () => (hasWasm2c() ? readFileSync(join(FOLDER, 'LICENSE'), 'utf8') : null);

// This file run as a program, `node wasm2c.mjs <module> <out> [numOutputs]`, as wasm2c() above runs it: turns the one module, with
// what wasm2c says on the process's own standard error, and ends with wasm2c's status.
if (process.argv[1] && resolve(process.argv[1]) === SELF) {
  const [module, out, numArg] = process.argv.slice(2);
  const outputs = Number.isInteger(Number(numArg)) && Number(numArg) > 1 ? Number(numArg) : 1;
  const { WASI } = await import('node:wasi');
  const run = new WASI({
    version: 'preview1', returnOnExit: true,
    args: ['wasm2c', `/in/${basename(module)}`, '-o', `/out/${basename(out)}`, '--module-name=game', ...(outputs > 1 ? [`--num-outputs=${outputs}`] : [])],
    preopens: { '/in': dirname(module), '/out': dirname(out) },
  });
  // Wrap each WASI import in a plain JS function so V8 uses a normal JS exit frame instead of Node's C++ fast-API
  // path, where AdjustAmountOfExternalAllocatedMemory during large writes triggers GC and segfaults V8 (#2235).
  const imports = Object.fromEntries(Object.entries(run.getImportObject()).map(([ns, fns]) => [
    ns,
    Object.fromEntries(Object.entries(fns).map(([k, fn]) => [k, typeof fn === 'function' ? (...a) => fn(...a) : fn])),
  ]));
  const program = new WebAssembly.Module(readFileSync(join(FOLDER, 'wasm2c.wasm')));
  process.exitCode = run.start(new WebAssembly.Instance(program, imports));
}

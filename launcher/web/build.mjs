// Builds the native launcher's own C for the browser: the same screens, presses, timing and sound as on a computer, with
// the page as its window (sdl.c, page.js) and the site's games as its modules (game.c, loader.c).
//
//   node launcher/web/build.mjs [out.wasm]
//
// The compiler is the one every game's WebAssembly is built with (@yowasp/clang), and its own C library stands under
// the launcher's reads and writes of files, which files.js answers. Binaryen's Asyncify lets the launcher wait in the
// middle of a function, as it does on a computer, while the browser shows a frame.
//
// SPDX-License-Identifier: MIT

import { execFile } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, readdirSync, renameSync, writeFileSync } from 'node:fs';
import { availableParallelism } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { promisify } from 'node:util';
import { CONSOLES } from '../../kit/consoles.js';
import { binaryen } from '../../tools/lib/binaryen.mjs';
import { gameModuleMeta, moduleMetaHeader } from '../../tools/lib/c.mjs';
import { loadClang } from '../../tools/lib/clang.mjs';
import { LOCAL, REPO } from '../../tools/lib/paths.mjs';
import { gameFolderFor } from '../build.mjs';

const FLAGS = ['--target=wasm32-wasip1', '-std=c11', '-O2', '-fwrapv', '-ffp-contract=off', '-D_GNU_SOURCE', '-D_WASI_EMULATED_SIGNAL',
  '-D_WASI_EMULATED_PROCESS_CLOCKS', '-D_WASI_EMULATED_GETPID', '-include', 'launcher/web/computer.h', '-mbulk-memory', '-msign-ext', '-mnontrapping-fptoint', '-Wall', '-Wno-unused-function'];
// before the launcher's own folders, so that what stands in for a computer's is found first
const INCLUDE = ['-Ilauncher/web', '-I.', '-Ilauncher', '-Ikit/c'];
// what a computer has and a browser doesn't: its loader, and a graphics card the launcher speaks to itself
const LEFT_OUT = new Set(['loader.c']);
const HOST = ['launcher/host/sdl3.c', 'launcher/host/sdl3_canvas.c', 'launcher/host/gles2.c'];
const KIT = ['kit/c/host.c', 'kit/c/host-disc.c', 'kit/c/host-unpack.c'];
// a module's entrypoints, each game's under names of its own
const ENTRY = ['describe', 'draw_list', 'set_view', 'extras_supported', 'rumble', 'state', 'state_restored'];
// what the launcher's screens do another way on a page (place.c, site.c)
const HERE_INSTEAD = ['-Ddp_sync_begin_loopback=web_sync_begin', ...['fetch_manifest', 'fetch_manifest_ex', 'compare_installed', 'install_game', 'install_game_ex'].map(name => `-Ddp_downloads_${name}=web_${name}`),
  '-Ddp_downloads_check_updates_cached=web_check_updates'];
/** What leaves the launcher waiting until the page comes back to it. */
export const WAITS = ['page.wait', 'page.fetch', 'thread.sleep', 'thread.rest', 'game.load', 'wasi_snapshot_preview1.path_open', 'wasi_snapshot_preview1.fd_read'];

const cFiles = folder => readdirSync(join(REPO, folder)).filter(name => name.endsWith('.c')).map(name => `${folder}/${name}`);
/** The games the site has in C. */
export const webGames = () => readdirSync(join(REPO, 'games'), { withFileTypes: true })
  .filter(e => e.isDirectory() && gameFolderFor(e.name)).map(e => e.name).sort();

// every header, and the sources by their paths, as the compiler's own files
function tree(extra = {}) {
  const root = {};
  const put = (path, text) => {
    const parts = path.split('/');
    let at = root;
    for (const part of parts.slice(0, -1)) at = at[part] ??= {};
    at[parts.at(-1)] = text;
  };
  for (const folder of ['launcher', 'launcher/host', 'launcher/web', 'launcher/web/SDL3', 'kit/c']) {
    for (const name of readdirSync(join(REPO, folder))) if (/\.[ch]$/.test(name) && !name.startsWith('test_')) put(`${folder}/${name}`, readFileSync(join(REPO, folder, name), 'utf8'));
  }
  for (const [path, text] of Object.entries(extra)) put(path, text);
  return root;
}

export async function buildWebLauncher(out = join(LOCAL, 'launcher', 'web', 'launcher.wasm'), { log = console.log, part = null, more = [] } = {}) {
  // `more` is games of a test's own, by what their modules say of them (moduleMetaHeader)
  const games = [...webGames(), ...more.map(meta => meta.gameId)];
  const made = {};
  const own = [];
  for (const [i, game] of games.entries()) {
    const meta = { ...(more.find(meta => meta.gameId === game) ?? await gameModuleMeta(gameFolderFor(game))), hasExtraSet: false, hasViewSet: false };
    made[`web/game${i}/module-meta.h`] = moduleMetaHeader(meta);
    own.push({ source: 'kit/c/host-launcher.c', object: `game${i}.o`, flags: ['-DKIT_MODULE', '-DDP_MODULE_BUILDING', ...(CONSOLES[meta.consoleId].disc ? ['-DKIT_DISC'] : []),
      `-Iweb/game${i}`, ...ENTRY.map(name => `-Ddp_module_${name}=web_game${i}_${name}`)] });
  }
  made['web/games.c'] = ['#include "game.h"',
    ...games.map((_, i) => `int web_game${i}_describe(uint32_t, uint32_t *, const dp_module_api **);\nint web_game${i}_draw_list(dp_draw_list_view *);\nint web_game${i}_set_view(int, int);\n`
      + `int web_game${i}_extras_supported(void);\nint web_game${i}_rumble(uint8_t *, uint8_t *);\nint web_game${i}_state(dp_state_part *, int);\nvoid web_game${i}_state_restored(void);`),
    'const web_game web_games[] = {', ...games.map((id, i) => `  { "${id}", ${ENTRY.map(name => `web_game${i}_${name}`).join(', ')} },`), '  { 0 }', '};', ''].join('\n');
  const sources = [
    ...cFiles('launcher').filter(path => !/\/test_/.test(path) && !LEFT_OUT.has(path.split('/').at(-1))),
    ...HOST, ...cFiles('launcher/web'), ...KIT, 'web/games.c',
  ].map(source => ({ source, object: `${source.replaceAll('/', '_')}.o`, flags: source.startsWith('kit/') ? ['-DKIT_MODULE', '-DKIT_DISC'] : source === 'launcher/main.c' ? HERE_INSTEAD : [] })).concat(own);
  const files = tree(made);
  // a file built before, from the same words, by the same compiler and with the same headers, is taken as it was
  const keep = join(LOCAL, 'launcher', 'web', 'objects');
  mkdirSync(keep, { recursive: true });
  const headers = createHash('sha256').update(readFileSync(join(REPO, 'package-lock.json')));
  const walk = (at, path) => Object.keys(at).sort().forEach(name => (typeof at[name] === 'string'
    ? name.endsWith('.h') && !path.startsWith('web/') && headers.update(`${path}${name}\0${at[name]}\0`) : walk(at[name], `${path}${name}/`)));
  walk(files, '');
  const common = headers.digest('hex');
  const wordsOf = path => path.split('/').reduce((at, part) => at?.[part], files) ?? '';
  const objects = {}, wrong = [];
  const heldAt = ({ source, flags }) => {
    const own = flags.filter(flag => flag.startsWith('-Iweb/')).map(flag => wordsOf(`${flag.slice(2)}/module-meta.h`)).join('');
    return join(keep, `${createHash('sha256').update([common, source, ...FLAGS, ...flags, ...INCLUDE, wordsOf(source), own].join('\0')).digest('hex')}.o`);
  };
  // the compiler builds a file at a time, so many of them are shared out among a few of it
  const left = sources.filter(each => !existsSync(heldAt(each)));
  const many = Math.min(4, Math.ceil(availableParallelism() / 2), Math.ceil(left.length / 4));
  if (!part && many > 1) {
    await Promise.all(Array.from({ length: many }, (_, i) => promisify(execFile)(process.execPath,
      [fileURLToPath(import.meta.url), ...(more.length ? ['--more', JSON.stringify(more)] : []), '--part', left.filter((_, n) => n % many === i).map(each => each.object).join(',')], { cwd: REPO }).catch(() => {})));
  }
  const { runClang } = await loadClang();
  for (const { source, object, flags } of sources) {
    if (part && !part.includes(object)) continue;
    const held = heldAt({ source, flags });
    if (existsSync(held)) { objects[object] = new Uint8Array(readFileSync(held)); continue; }
    let said = '';
    const hear = bytes => { if (bytes) said += new TextDecoder().decode(bytes); };
    try {
      const got = await runClang(['clang', ...FLAGS, ...flags, ...INCLUDE, '-c', '-o', object, source], files, { stdout: hear, stderr: hear, fetchProgress: () => {} });
      objects[object] = got[object];
      writeFileSync(`${held}.${process.pid}`, got[object]);
      renameSync(`${held}.${process.pid}`, held);
    } catch (error) {
      wrong.push(`${source} didn't build for the browser: ${said || error.message}`);
      continue;
    }
    if (/warning:/.test(said)) log(said);
  }
  if (part) return out;
  if (wrong.length) throw new Error(wrong.join('\n'));
  let said = '';
  const hear = bytes => { if (bytes) said += new TextDecoder().decode(bytes); };
  let linked;
  try {
    linked = await runClang(['clang', '--target=wasm32-wasip1', '-o', 'launcher.wasm', ...Object.keys(objects), '-lwasi-emulated-signal', '-lwasi-emulated-process-clocks', '-lwasi-emulated-getpid',
      '-Wl,-z,stack-size=4194304', '-Wl,--export=__stack_pointer', '-Wl,--export=malloc', '-Wl,--export=free', '-Wl,--max-memory=2147483648'], objects, { stdout: hear, stderr: hear, fetchProgress: () => {} });
  } catch (error) {
    throw new Error(`The launcher didn't link for the browser: ${said || error.message}`);
  }
  const tools = await binaryen();
  const module = tools.readBinary(linked['launcher.wasm']);
  try {
    module.setFeatures(tools.Features.MutableGlobals | tools.Features.BulkMemory | tools.Features.BulkMemoryOpt | tools.Features.SignExt | tools.Features.NontrappingFPToInt);
    tools.setOptimizeLevel(2);
    tools.setShrinkLevel(1);
    tools.setPassArgument('asyncify-ignore-imports', null);
    tools.setPassArgument('asyncify-imports', WAITS.join(','));
    module.runPasses(['asyncify']);
    tools.setPassArgument('asyncify-imports', null);
    module.optimize();
    mkdirSync(dirname(out), { recursive: true });
    writeFileSync(out, module.emitBinary());
  } finally {
    module.dispose();
  }
  return out;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const given = name => (process.argv.includes(name) ? process.argv[process.argv.indexOf(name) + 1] : null);
  if (given('--part')) {
    await buildWebLauncher(undefined, { part: given('--part').split(','), more: JSON.parse(given('--more') ?? '[]') });
    process.exit(0);
  }
  const from = Date.now();
  const out = await buildWebLauncher(process.argv[2]);
  console.log(`${out}: ${(readFileSync(out).length / 1e6).toFixed(2)} MB in ${((Date.now() - from) / 1000).toFixed(1)} s`);
  if (!existsSync(out)) process.exitCode = 1;
}

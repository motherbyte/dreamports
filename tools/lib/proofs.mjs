// A version's proofs, function by function (docs/STANDARD.md#twins-and-their-proof): which of the original's
// functions has a twin that was proven, and by which of the two proofs. They're kept in games/<version>/proof/, those of
// the twins in src/<file>.c in proofs/<file>.json (#2776, proof-pieces.mjs), beside proofs.json, which names the copy:
//
// {
//   "functions": [
//     ["080001C4", "bytes", "1f0c…", "9a3e…"],
//     ["0800024C", "memory", "77b2…", "c41d…", 2000],
//     ["08000300", "memory", "5e0a…", "d27c…", 40000, [[1, 20000], [2, 20000]]]
//   ]
// }
//
// A line is a function of the code map by its key, the kind of proof, "bytes" when `npm run dp -- match` found its
// twin comes out as the original's bytes and "memory" when `npm run dp -- twin` found it leaves the same memory, a
// mark of the twin as it was written then, a mark of the original's function as the copy had it, and for "memory"
// how many calls were compared, and, for one whose calls took every path only over several runs of the check, each
// run's seed and calls (#1768). Only those two tools write a line, and only for a twin with no stop in it. A mark is
// the start of a SHA-1: the twin's of its own code, of what its file holds outside every function, of the game's
// own headers the file includes, and of the helpers its code reaches that are the twin of no function (helpers.mjs),
// without their comments, and the original's of its bytes. So a proof goes stale by itself: once the twin's code
// changes, or a line of its file outside the functions, or a header of its file, or a helper it relies on, or the
// code map gives the function other bytes, its line no longer counts, and the tool has to prove it again. The
// original's mark is taken the way the console's code is laid out. A Super Nintendo function's is of its bytes in the
// ROM with the processor's mode it starts in, as the code map says it, and the address its code runs at, bank and all
// (snes/functions.mjs, addressOf): the same bytes read in another mode are other instructions, and run from another
// bank they call and push other addresses. A Nintendo 64 function's is of its bytes in the cartridge, where the code
// the cartridge starts has them, with the address the game's boot code loads that code at (n64/functions.mjs,
// programOf): its jumps and calls are absolute, so the same bytes loaded elsewhere go elsewhere.
//
// A function `match` found different can still start as the original's does: "starts" lists each such one, its key,
// the two marks, and how many of its first bytes are the same, `["08012D4C", "1f0c…", "9a3e…", 64]`. It's no proof of
// the function, and nothing counts it as one: it says only that the function's start, where the console's compiler
// saves registers and takes its frame, is the original's, which the console's stack goes by (gba/stack.mjs). Only
// `match` writes it, and the list is left out while it's empty.
//
// "removed" lists the functions main had proven whose twin was taken out on purpose, by key, `["08012D4C"]`, which
// `npm run dp -- proofs <version> --removed <function>` writes, so `proofs --check` doesn't take their proofs for lost
// (lost-proofs.mjs, #2714). A function whose twin is back goes from it the next time `match` or `twin` keeps a proof,
// and the list is left out while it's empty.
//
// proofs.json is also how a version says it's made this way, a function at a time: with it, the version's tasks are
// groups of functions from its code map (groupsOf), `find` and `ready` go by each function's proof, and a Dreamport
// isn't done while a function has none. `npm run dp -- proofs <version> --start` writes an empty one, and a version
// without the file is made a part at a time, as before, and nothing here touches it.

import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, readdirSync, renameSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { dirname, join, relative, resolve, sep } from 'node:path';
import { HERE } from './files.mjs';
import { gameFolder, LOCAL, REPO } from './paths.mjs';
import { oneAtATime } from './shared.mjs';
import { aboutNames, ADDRESSES, FROM, keptNames, keptProofs, nameFiles, pathsOf, pieceOf, placesIn, proofFiles, PROOFS, proofsText, writeKept } from './proof-pieces.mjs';
import { originalReader } from '../gba/unpack.mjs';
import { cartridgeOf, functionKey, hex, inBootProgram, namedByAddress, readCodeMap, readOriginal } from './proof-files.mjs';
import { copyWith } from './copies.mjs';
import { helpersOf } from './helpers.mjs';
import { librariesFile, versionLibraries } from './libraries.mjs';
import { versionTwins } from './twins.mjs';
import { codeOf, piecesIn, runIn, throughOf } from '../gba/match.mjs';
import { contractsIn } from '../nes/twin.mjs';
import { cartOfLayout, mapOf, placeIn, readCartridge, ROM } from '../snes/cartridge.mjs';
import { addressOf as snesAddressOf } from '../snes/functions.mjs';
import { contractsIn as gbContractsIn } from '../gbc/twin.mjs';
import { n64Cartridge, programOf as n64ProgramOf } from '../n64/functions.mjs';
import { codeFiles, portMap } from '../portmap.mjs';
import { keptPiece, keptProgram } from '../ps2/original-program.mjs';
import { exeReader, keptProgram as keptPs1Program, readProgram } from '../ps1/functions.mjs';
import { functionBytes, keptGamecubeCode, readGamecubeCode } from '../gamecube/functions.mjs';
import { stoppedFunctions } from '../../src/lib/entries.mjs';
import { versionOf, writtenIn } from '../../src/lib/languages.mjs';

export { PROOFS };
/** The consoles whose functions' proofs the tools keep, so a version on one can be made a function at a time, and a
 *  new game on one is (tasks.mjs, #1864). */
export const KEEPS_PROOFS = ['gba', 'nes', 'snes', 'n64', 'gb', 'gbc', 'ps1', 'ps2', 'psp', 'nds', 'gamecube'];
/** The two proofs, by what a line calls each, with how people say it. */
export const KINDS = { bytes: 'the same bytes', memory: 'the same memory' };
const MARK = /^[0-9a-f]{16}$/;
// a function's key in the code map (proof-files.mjs, functionKey)
const KEY = /^[0-9A-F]{8}(?:\/[0-9A-F]{16})?(?:@[^~]+)?(?:~vu)?$/;

// how a group of functions is cut from the code map: at most this many, this much code, and never over this much
// of the cartridge that isn't a function, which is the game's data
const MOST_FUNCTIONS = 12, MOST_BYTES = 2048, WIDEST_GAP = 0x400;
// how a big game's functions are cut into tasks (smallGroups): at least this many each, and at most
export const LEAST_IN_TASK = 10, MOST_IN_TASK = 20;

// where the console starts a Game Boy game
const GB_START = 0x0100;
// where a Game Boy Advance cartridge starts, and where its code does, after its header
const GBA_CARTRIDGE = 0x08000000, GBA_AFTER_HEADER = 0x080000C0;

/**
 * Why neither proof reaches a function of a code map yet, or null for one a proof can be given of: 'memory' for one
 * the game makes in its work memory, but in a program the cartridge keeps packed, whose bytes `match` unpacks, and 'start' for a cartridge's start. On the Game Boy Advance that is the jump at
 * the cartridge's first address, which is part of its header, and the code right after the header that it goes to:
 * they run once, before any function is called, and never come back, so no call of them can be compared, and they
 * aren't C the console's compiler built. In a Dreamport that work is the kit's. A PlayStation 2 function of another
 * program of the disc, a module for its second processor or another for the EE, and a vector unit's program each
 * have their proof by `twin` (ps2/twin.mjs). On the Super Nintendo it's 'reset' for the function the console starts
 * the cartridge at, its reset vector's: it sets the game up and goes round its main loop, and never comes back, so no
 * call of it can be compared with a twin's, and it's the frames of play that say a Dreamport does what it does. On
 * the Nintendo 64 it's the function the cartridge's boot code jumps to, at the address the code loads at, which never
 * comes back either. The code map says where each is (`layout`), so a computer with no copy of the game knows. On the
 * PlayStation Portable it's 'start' for the program's start, which its code map names: the console starts its first
 * thread there, and it goes round the game's loop and never comes back.
 */
export function beyondProof(codeMap, f) {
  if (f.bytes && !namedByAddress(codeMap).includes(f)) return 'memory';
  // a PlayStation Portable program's start, which its code map names: the console starts the program's first thread
  // there, and it goes round the game's loop and never comes back
  if (codeMap.console === 'psp') return codeMap.start && functionKey(f) === codeMap.start ? 'start' : null;
  if (codeMap.console === 'snes') return codeMap.layout && f.address === snesReset(codeMap.layout) ? 'reset' : null;
  // and on the Nintendo 64, the function at the address the code loads at, where the boot code jumps to
  if (codeMap.console === 'n64') return /^[0-9A-F]{8}$/.test(codeMap.layout?.load ?? '') && f.address === parseInt(codeMap.layout.load, 16) ? 'reset' : null;
  // and on the GameCube, the function the program its disc boots starts at
  if (codeMap.console === 'gamecube') return /^[0-9A-F]{8}$/.test(codeMap.layout?.entry ?? '') && !f.program && f.address === parseInt(codeMap.layout.entry, 16) ? 'reset' : null;
  // a Game Boy game starts at $0100 and never comes back from there
  if ((codeMap.console === 'gb' || codeMap.console === 'gbc') && f.address === GB_START) return 'start';
  const starts = codeMap.console === 'gba' && codeMap.functions.some(each => each.address === GBA_CARTRIDGE && each.size === 4);
  return starts && (f.address === GBA_CARTRIDGE || f.address === GBA_AFTER_HEADER) ? 'start' : null;
}

// where a Super Nintendo cartridge's reset vector is in its ROM, by its layout as a code map keeps it
const resets = new WeakMap();
function snesReset(layout) {
  if (!resets.has(layout)) {
    const cart = cartOfLayout(layout), { what, at } = placeIn(mapOf(cart), cart.reset);
    resets.set(layout, what === ROM ? at : null);
  }
  return resets.get(layout);
}

/** A mark of some text or bytes: the first 16 digits of its SHA-1. */
export const markOf = what => createHash('sha1').update(what).digest('hex').slice(0, 16);

// where a version keeps its proofs, by its path in the repository
const folderOf = version => `games/${version}/proof`;

/** Whether a version is made a function at a time: it keeps its proofs. */
export const asksForProofs = version => HERE.read(`${folderOf(version)}/${PROOFS}`) !== null;

/** A version's proofs read, from its pieces as one (keptProofs, proof-pieces.mjs): { original, functions }, `functions`
 *  a Map of each key to { kind, twin, original, calls, runs, built }, `runs` for a proof over several runs, each
 *  [seed, calls], `built` the optional 16-hex finished-build mark of a memory proof, and with `starts`, a Map, and
 *  `removed`, a Set of keys, when it has any. Throws, saying what's wrong `where`, when it isn't one. */
export function parseProofs(found, where = PROOFS) {
  const lines = found?.functions;
  const goodMemory = line => {
    if (!Number.isInteger(line[4]) || line[4] <= 0) return false;
    if (line.length === 5) return true;
    if (line.length === 6) return (typeof line[5] === 'string' && MARK.test(line[5])) || (Array.isArray(line[5]) && goodRuns(line[5], line[4]));
    if (line.length === 7) return Array.isArray(line[5]) && goodRuns(line[5], line[4]) && typeof line[6] === 'string' && MARK.test(line[6]);
    return false;
  };
  const good = line => Array.isArray(line) && KEY.test(line[0]) && Object.hasOwn(KINDS, line[1]) && MARK.test(line[2]) && MARK.test(line[3])
    && (line[1] === 'memory' ? goodMemory(line) : line.length === 4);
  if (!found || typeof found.original !== 'string' || !Array.isArray(lines) || !lines.every(good)) {
    throw new Error(`${where} isn't as npm run dp -- match and npm run dp -- twin write it: only they write a function's proof, so take your changes to it back and run them again.`);
  }
  const functions = new Map(lines.map(([key, kind, twin, original, calls, fifth, sixth]) => {
    if (kind !== 'memory') return [key, { kind, twin, original }];
    const runs = Array.isArray(fifth) ? fifth : null;
    const built = typeof fifth === 'string' ? fifth : typeof sixth === 'string' ? sixth : null;
    return [key, { kind, twin, original, calls, ...(runs ? { runs } : {}), ...(built ? { built } : {}) }];
  }));
  if (functions.size !== lines.length) throw new Error(`${where} lists a function twice: only npm run dp -- match and npm run dp -- twin write it.`);
  const started = found.starts ?? [];
  const goodStart = line => Array.isArray(line) && line.length === 4 && KEY.test(line[0]) && MARK.test(line[1]) && MARK.test(line[2]) && Number.isInteger(line[3]) && line[3] > 0;
  if (!Array.isArray(started) || !started.every(goodStart)) throw new Error(`${where} isn't as npm run dp -- match writes it: only it writes which functions start as the original's do, so take your changes to it back and run it again.`);
  const starts = new Map(started.map(([key, twin, original, bytes]) => [key, { twin, original, bytes }]));
  const out = found.removed ?? [], removed = new Set(Array.isArray(out) ? out : []);
  if (!Array.isArray(out) || !out.every(key => typeof key === 'string' && KEY.test(key)) || removed.size !== out.length || out.some(key => functions.has(key))) {
    throw new Error(`${where} isn't as npm run dp -- proofs --removed writes it: only it lists a function whose twin was taken out, so take your changes to it back and run it again.`);
  }
  return { original: found.original, functions, ...(starts.size ? { starts } : {}), ...(removed.size ? { removed } : {}) };
}

// the runs a proof by the same memory over several of them says: two or more, each [seed, calls], no seed twice, as
// the same seed makes the same calls again, adding up to its calls
const goodRuns = (runs, calls) => Array.isArray(runs) && runs.length > 1
  && runs.every(run => Array.isArray(run) && run.length === 2 && Number.isInteger(run[0]) && run[0] >= 0 && Number.isInteger(run[1]) && run[1] > 0)
  && new Set(runs.map(([seed]) => seed)).size === runs.length && runs.reduce((sum, [, each]) => sum + each, 0) === calls;

/** A version's proofs as its files have them, all together, or null for a version that keeps none. */
export function readProofs(version) {
  const kept = keptProofs(HERE, folderOf(version));
  return kept && parseProofs(kept, `${folderOf(version)}/${PROOFS}`);
}

// a version's proofs, as readProofs gives them, with its lines as JSON has them
const linesOf = ({ original, functions, starts = new Map(), removed = new Set() }) => ({
  original,
  functions: [...functions].map(([key, { kind, twin, original: theirs, calls, runs, built }]) => [key, kind, twin, theirs, ...(kind === 'memory' ? [calls, ...(runs ? [runs] : []), ...(built ? [built] : [])] : [])]),
  starts: [...starts].map(([key, { twin, original: theirs, bytes }]) => [key, twin, theirs, bytes]),
  removed: [...removed],
});

/** A version's proofs as one proofs.json, a function to a line, in the code map's order. */
export const formatProofs = proofs => proofsText({ ...linesOf(proofs), from: FROM });

// how long a tool waits for its turn to write a version's proofs, in milliseconds: each turn is about a second in the
// biggest game, and one that gives up loses what it found
const TURN = 10 * 60 * 1000;

/**
 * Runs `work`, which reads a version's proofs and writes them again, while no other tool in this folder does (#2814):
 * of two `match` or `twin` runs that ended at the same moment, the second to write took out what the first had just
 * kept. Everything `work` goes by has to be read in it, the twins' marks too. One turn can't be taken inside another.
 */
export function changingProofs(version, work) {
  const dir = join(LOCAL, 'locks', `proofs-${version.replace(/[^\w.-]+/g, '-')}`);
  mkdirSync(dir, { recursive: true });
  return oneAtATime(dir, work, { wait: TURN, doing: `keeping proofs of ${version}` });
}

/** Writes a version's proofs, each in the piece of the file its twin is in, as `marks` has it (twinMarks), or, for one
 *  with no twin, in the piece it was in. Answers whether that changed any file. Only in a turn of changingProofs. */
export function writeProofs(version, proofs, marks) {
  const folder = folderOf(version), were = placesIn(HERE, folder);
  const placeOf = key => (marks.has(key) ? pieceOf(marks.get(key).file) : were.get(key) ?? null);
  return writeKept(REPO, HERE, folder, PROOFS, proofFiles(folder, linesOf(proofs), placeOf)) > 0;
}

/** Starts a version's proofs, with none in it: from then on it's made a function at a time. Answers whether it wrote
 *  the file, which it never writes over. */
export function startProofs(version) {
  return changingProofs(version, () => !asksForProofs(version) && writeProofs(version, { original: readOriginal(version).sha1, functions: new Map() }, new Map()));
}

/**
 * What of a version isn't in the piece it goes in: { proofs, names }. `proofs` are the keys of the functions whose proof
 * isn't in the piece of the file their twin is in, as a branch from before #2776 has them, or as a twin moved to another
 * file leaves its own; one with no twin goes nowhere, and stays. `names` is a Map of each name in addresses.json that a
 * file of the version says to that file, the first that does. A name no file says, such as a call the compiler writes
 * by itself, stays there.
 */
export function outOfPlace(version) {
  const folder = folderOf(version), were = placesIn(HERE, folder), kept = readProofs(version);
  const marks = kept ? twinMarks(version) : null;
  const proofs = kept ? [...new Set([...kept.functions.keys(), ...kept.starts?.keys() ?? []])].filter(key => marks.has(key) && were.get(key) !== pieceOf(marks.get(key).file)) : [];
  const left = [...keptNames(HERE, folder)].filter(([, { piece }]) => piece === null).map(([name]) => name), names = new Map();
  if (left.length) {
    const code = codeFiles(gameFolder(version), 'c').filter(file => file.endsWith('.c')).sort()
      .map(file => [relative(gameFolder(version), file).split(sep).join('/'), new Set(codeOf(readFileSync(file, 'utf8')).match(/[A-Za-z_]\w*/g))]);
    for (const name of left) {
      const first = code.find(([, words]) => words.has(name));
      if (first) names.set(name, first[0]);
    }
  }
  return { proofs, names };
}

/** Puts what outOfPlace finds of a version in its pieces, and answers it. No proof changes, only where it's kept. */
export const place = version => changingProofs(version, () => placeNow(version));
function placeNow(version) {
  const found = outOfPlace(version), folder = folderOf(version);
  if (found.proofs.length) writeProofs(version, readProofs(version), twinMarks(version));
  if (found.names.size) {
    const names = new Map([...keptNames(HERE, folder)].map(([name, { address, piece }]) => [name, { address, piece: found.names.has(name) ? pieceOf(found.names.get(name)) : piece }]));
    writeKept(REPO, HERE, folder, ADDRESSES, nameFiles(folder, names, aboutNames(HERE, folder)));
  }
  return found;
}

// the game's own headers a file of C includes, and those they include, each once, in the order they're met: a name in
// quotes that is beside the file or in one of the version's `folders`. The kit's and the build's aren't the game's
// (`read(path)` gives a file's text, or null when it isn't there: the computer's own files unless something else is given)
export function headersOf(file, folders, read = onDisk, found = new Map(), codeCache = null) {
  for (const [, name] of (read(file) ?? '').matchAll(/^[ \t]*#[ \t]*include[ \t]*"([^"\n]+)"/gm)) {
    const header = [dirname(file), ...folders].map(folder => join(folder, name)).find(path => read(path) !== null);
    if (!header || found.has(header)) continue;
    let stripped;
    if (codeCache?.has(header)) stripped = codeCache.get(header);
    else {
      stripped = codeOf(read(header));
      codeCache?.set(header, stripped);
    }
    found.set(header, stripped);
    headersOf(header, folders, read, found, codeCache);
  }
  return found;
}

const onDisk = path => (existsSync(path) && statSync(path).isFile() ? readFileSync(path, 'utf8') : null);

/**
 * Every twin a version in C has, as it's written now: a Map of each function's key in the code map to
 * { name, file, line, mark }, the twin's name, its file in the version's folder, its line and its mark. On the Game
 * Boy Advance a twin is a function whose comment names the original's (lib/twins.mjs); on the NES one with a contract
 * beside it, whose words are part of what's marked (nes/twin.mjs); on the Super Nintendo what a contract calls, the
 * contract's words and the C function's code both marked, at the place in the ROM the address in its label is, as
 * the code map says the cartridge is laid out (snes/contracts.mjs). A function the game makes in its work memory has
 * no twin here, as neither proof reaches one yet.
 */
export function twinMarks(version, codeMap = readCodeMap(version)) {
  if (!codeMap || writtenIn(versionOf(version).language) !== 'c') return new Map();
  return marksIn(codeMap, versionTwins(version));
}

// the text of all a version's marks are taken from: its C and headers, its libraries', and what names its twins
function codeText(version) {
  const { game } = versionOf(version), text = createHash('sha1');
  const libraries = existsSync(librariesFile(version)) ? versionLibraries(version, readOriginal(version).console) : [];
  const shared = ['code-map.json', 'names.json'].map(name => join(gameFolder(game), 'proof', name));
  for (const file of [...codeFiles(gameFolder(version), 'c'), ...libraries.flatMap(library => library.files), librariesFile(version), ...shared]) text.update(`${file}\0${onDisk(file) ?? ''}\0`);
  return text.digest('hex');
}

function listCHFiles(folder, out = []) {
  if (!existsSync(folder)) return out;
  for (const entry of readdirSync(folder, { withFileTypes: true }).sort((a, b) => (a.name < b.name ? -1 : a.name > b.name ? 1 : 0))) {
    if (entry.name.startsWith('.')) continue;
    const full = join(folder, entry.name);
    if (entry.isDirectory()) listCHFiles(full, out);
    else if (/\.[ch]$/.test(entry.name)) out.push(full);
  }
  return out;
}

function builtMarksRoot(version) {
  let root = REPO;
  const run = spawnSync('git', ['rev-parse', '--git-common-dir'], { cwd: REPO, encoding: 'utf8' });
  if (run.status === 0 && run.stdout.trim()) {
    const common = resolve(REPO, run.stdout.trim());
    if (common.endsWith(`${sep}.git`)) root = dirname(common);
  }
  return join(root, '.dreamports', 'proofs', 'built-marks', ...version.split('/'));
}

function builtInputHash(version) {
  const { game } = versionOf(version), original = readOriginal(version);
  const consoleDir = original.console === 'gb' ? 'gbc' : original.console;
  const hash = createHash('sha1').update('built-marks-v1\0').update(codeText(version)).update('\0');
  for (const each of new Set([game, version])) {
    for (const path of pathsOf(HERE, `games/${each}/proof`, ADDRESSES)) {
      hash.update(`${path}\0${HERE.read(path) ?? ''}\0`);
    }
  }
  for (const kitDir of [join(REPO, 'kit', 'c'), join(REPO, 'kit', consoleDir, 'c')]) {
    for (const file of listCHFiles(kitDir)) hash.update(`${relative(REPO, file)}\0${onDisk(file) ?? ''}\0`);
  }
  for (const toolFile of [join(REPO, 'tools', 'lib', 'wasm-functions.mjs'), join(REPO, 'tools', 'rebuilt-proofs.mjs')]) {
    hash.update(`${relative(REPO, toolFile)}\0${onDisk(toolFile) ?? ''}\0`);
  }
  return hash.digest('hex').slice(0, 20);
}

const parseBuiltMarks = text => {
  const data = JSON.parse(text);
  return {
    built: new Map(Object.entries(data.built ?? {})),
    bytesOriginal: new Map(Object.entries(data.bytesOriginal ?? {})),
  };
};

/**
 * Finished-build marks of `version`, computed once by `tools/rebuilt-proofs.mjs --marks` and cached under
 * `.dreamports/proofs/built-marks/<version>/`, or null when the WebAssembly compiler isn't installed or the build fails.
 * With `at`, computes the marks of that git commit without reading the working tree cache.
 */
export function builtMarksOf(version, { at = null } = {}) {
  if (!version || typeof version !== 'string') return null;
  if (!existsSync(join(REPO, 'node_modules', '@yowasp', 'clang'))) return null;
  if (!existsSync(join(gameFolder(versionOf(version).game), 'proof', 'original.json')) && !existsSync(join(gameFolder(version), 'proof', 'original.json'))) return null;
  const helper = join(REPO, 'tools', 'rebuilt-proofs.mjs');
  if (!existsSync(helper)) return null;
  const tmpDir = join(LOCAL, 'tmp');
  mkdirSync(tmpDir, { recursive: true });
  const tmpFile = join(tmpDir, `built-marks-${process.pid}-${Date.now()}.json`);
  if (at) {
    try {
      const run = spawnSync(process.execPath, [helper, '--marks', version, '--at', at, '--out', tmpFile], { cwd: REPO, encoding: 'utf8', maxBuffer: 2 ** 26 });
      if (run.status !== 0 || !existsSync(tmpFile)) return null;
      return parseBuiltMarks(readFileSync(tmpFile, 'utf8'));
    } catch {
      return null;
    } finally {
      rmSync(tmpFile, { force: true });
    }
  }
  let cacheFile;
  try {
    cacheFile = join(builtMarksRoot(version), `${builtInputHash(version)}.json`);
  } catch {
    return null;
  }
  const cacheDir = dirname(cacheFile);
  if (existsSync(cacheFile)) {
    try {
      return parseBuiltMarks(readFileSync(cacheFile, 'utf8'));
    } catch { /* corrupt cache entry: rebuild */ }
  }
  try {
    const run = spawnSync(process.execPath, [helper, '--marks', version, '--out', tmpFile], { cwd: REPO, encoding: 'utf8', maxBuffer: 2 ** 26 });
    if (run.status !== 0 || !existsSync(tmpFile)) return null;
    const text = readFileSync(tmpFile, 'utf8');
    const parsed = parseBuiltMarks(text);
    try {
      mkdirSync(cacheDir, { recursive: true });
      const part = `${cacheFile}.${process.pid}.part`;
      writeFileSync(part, text);
      renameSync(part, cacheFile);
      const entries = readdirSync(cacheDir).filter(name => name.endsWith('.json'))
        .map(name => ({ file: join(cacheDir, name), mtime: statSync(join(cacheDir, name), { throwIfNoEntry: false })?.mtimeMs ?? 0 }))
        .sort((a, b) => b.mtime - a.mtime);
      for (const old of entries.slice(16)) rmSync(old.file, { force: true });
    } catch { /* best-effort cache write */ }
    return parsed;
  } catch {
    return null;
  } finally {
    rmSync(tmpFile, { force: true });
  }
}

const BUILT_SKIP_CONSOLES = new Set(['nes', 'gb', 'gbc']);

function twinMatchesMark(key, line, twinMark, consoleName, built) {
  if (line.twin === twinMark) return true;
  if (!built) return false;
  if (line.kind === 'bytes' && consoleName === 'gba') return built.bytesOriginal?.get(key) === line.original;
  if (line.kind === 'memory' && !BUILT_SKIP_CONSOLES.has(consoleName) && line.built) return built.built?.get(key) === line.built;
  return false;
}

/**
 * A version's code as a check starts, taken before the check reads any of it: what keepProofs and keepRuns
 * (twin-runs.mjs) go by to keep nothing of a function whose code changed while it was checked (#2816). Null for a
 * version that keeps no proofs.
 */
export function codeAsItIs(version) {
  if (!asksForProofs(version)) return null;
  const text = codeText(version);
  return { text, marks: twinMarks(version) };
}

/** Every twin's mark now, and `changed(key)`, whether a function's twin isn't as `was`, from codeAsItIs, has it. */
export function codeSince(version, was) {
  const marks = codeText(version) === was.text ? was.marks : twinMarks(version);
  return { marks, changed: key => marks.get(key)?.mark !== was.marks.get(key)?.mark };
}

/** Takes in `was` the twins of `keys` as the check itself has just written them, as `match --permute --write` does. */
export function wroteItself(version, was, keys) {
  if (!was) return;
  const now = twinMarks(version);
  for (const key of keys) if (now.has(key)) was.marks.set(key, now.get(key));
}

/** The same, of a version's `folder`, its `files` of C and what each defines, `twinsOf`, and for a file of a shared
 *  library its twins' addresses, `givenOf`, as versionTwins gives them, with `read(path)` for a file's text, or null,
 *  when the files aren't the computer's own. A library's file is named as the repository has it, kit/... */
export function marksIn(codeMap, { folder, files, twinsOf, givenOf = () => null, read = onDisk }) {
  const marks = new Map();
  const own = [join(folder, 'src'), folder].filter(path => read !== onDisk || existsSync(path));
  // a file that takes a shared library a second time includes the library's C (../gba/match.mjs, takenAgain)
  const again = [...own, ...new Set(files.filter(givenOf).map(file => dirname(file)))];
  const foldersOf = file => (twinsOf.get(file)?.some(twin => twin.renames) ? again : own);
  // a function by where it is: its address in the program the game boots, and its whole key in another program or a
  // vector unit's (../gba/match.mjs, keyIn)
  const byAddress = namedByAddress(codeMap);
  const keyAt = new Map([...byAddress.map(f => [f.address, f.key]), ...codeMap.functions.filter(f => !f.bytes && !inBootProgram(f)).map(f => [f.key, f.key])]);
  const inFolder = file => (givenOf(file) ? relative(REPO, file) : relative(folder, file)).split(sep).join('/');
  // what a twin is built with beside its own code: what its file holds outside every function, and the game's own
  // headers the file includes
  const around = new Map(), textCache = new Map(), headerCodeCache = new Map();
  const readCached = path => {
    if (!textCache.has(path)) textCache.set(path, read(path));
    return textCache.get(path);
  };
  const built = file => {
    if (!around.has(file)) around.set(file, [piecesIn(readCached(file) ?? '').rest.map(piece => piece.text).join('\n'), ...headersOf(file, foldersOf(file), readCached, new Map(), headerCodeCache).values()].join('\n'));
    return around.get(file);
  };
  // the mark of each twin found, once every one is: of its own code and what it's built with, and of the helpers it
  // relies on that are no twin (helpers.mjs), each with what its own file builds it with. One with none keeps the mark
  // it always had
  const found = [];
  const marked = () => {
    const twins = new Set(found.map(({ file, twin }) => `${file}\n${twin.name}`)), headerPieces = new Map();
    // and one that names a function of the original's the code map has none of is that one's twin, not a helper
    for (const [file, its] of twinsOf) for (const twin of its) if (twin.address !== null || twin.keyed) twins.add(`${file}\n${twin.name}`);
    const inHeader = header => {
      if (!headerPieces.has(header)) headerPieces.set(header, piecesIn(readCached(header) ?? ''));
      return headerPieces.get(header);
    };
    const reached = helpersOf(files.map(file => ({
      file, pieces: piecesIn(readCached(file) ?? '', [], givenOf(file), codeMap.console),
      headers: [...headersOf(file, foldersOf(file), readCached, new Map(), headerCodeCache).keys()].map(inHeader),
    })), (file, name) => twins.has(`${file}\n${name}`));
    for (const { key, file, twin, more } of found) {
      const helpers = reached(file, twin.name, `${more}${twin.code}`), code = helpers.filter(helper => helper.code !== null).map(helper => helper.code);
      const elsewhere = [...new Set(helpers.map(helper => helper.file))].filter(each => each !== file).map(built);
      marks.get(key).mark = markOf([`${more}${twin.code}\n${built(file)}`, ...(code.length ? [...code, ...elsewhere] : [])].join('\n'));
    }
    return marks;
  };
  const keep = (address, twin, file, more = '') => {
    const key = keyAt.get(address);
    if (key === undefined || marks.has(key) || !twin.code) return;
    marks.set(key, { name: twin.name, file: inFolder(file), line: twin.line, mark: null });
    found.push({ key, file, twin, more });
  };
  if (codeMap.console === 'nes' || codeMap.console === 'gb' || codeMap.console === 'gbc') {
    const banks = Math.floor(Math.max(...codeMap.functions.map(f => f.address)) / 0x4000) + 1;
    // a twin with a contract beside it, as each of these consoles' check reads them (nes/twin.mjs, gbc/twin.mjs)
    const read_ = codeMap.console === 'nes' ? (text, file) => contractsIn(text, banks, givenOf(file)) : text => gbContractsIn(text, banks);
    for (const file of files) {
      const defined = new Map(twinsOf.get(file).map(twin => [twin.name, twin]));
      for (const contract of read_(read(file) ?? '', file).contracts) {
        const twin = defined.get(/^[A-Za-z_]\w*/.exec(contract.call)?.[0]);
        if (twin) keep(contract.offset, twin, file, `${contract.text}\n`);
      }
    }
    return marked();
  }
  if (codeMap.console === 'snes') {
    const map = mapOf(cartOfLayout(codeMap.layout));
    for (const file of files) {
      const defined = new Map(piecesIn(read(file) ?? '', [], null, 'snes').functions.map(written => [written.name, written]));
      for (const twin of twinsOf.get(file)) {
        const { what, at } = placeIn(map, twin.address), written = defined.get(twin.name);
        if (what === ROM && written) keep(at, { name: twin.name, line: written.line, code: written.code }, file, `${twin.code}\n`);
      }
    }
    return marked();
  }
  for (const file of files) {
    for (const twin of twinsOf.get(file)) {
      if (twin.keyed) keep(functionKey(twin.keyed), twin, file);
      if (twin.address === null) continue;
      // how a hand-written routine takes and gives is part of what its twin is, as an NES twin's contract is (#1710)
      const more = twin.registers ? `${twin.registers.text}\n` : '';
      keep(twin.address, twin, file, more);
      // a twin of a run (gba/match.mjs, throughOf) is the twin of each function of it, and one whose run isn't one, which
      // neither check compares, of its own alone: it would take every proof between its two addresses with it (#2910)
      const through = throughOf(twin, byAddress);
      if (through) for (const f of runIn(byAddress, twin.address, through, codeMap.copies) ?? []) keep(f.address, twin, file, more);
    }
  }
  return marked();
}

/** What reads the original's functions for their marks, from the copy this computer knows, or null without one:
 *  `mark(f)` of a function of the code map. A PlayStation 2 game's are read from the program its disc boots, as a
 *  tool that read it off the disc kept it on this computer (../ps2/original-program.mjs). */
export function originalMarks(version, codeMap = readCodeMap(version)) {
  const original = readOriginal(version), copy = copyWith(original.sha1);
  if (!copy || !existsSync(copy.path)) return null;
  if ((codeMap?.console ?? original.console) === 'ps2') {
    const read = keptProgram(original.sha1);
    // another program's, or a vector unit's, is somewhere else on the disc: its bytes are kept by its key once the
    // function check has read it, and until then nothing is known of it, which is null
    return read && (f => (f.program || f.vu ? (keptPiece(original.sha1, f.key) ? markOf(keptPiece(original.sha1, f.key)) : null) : markOf(read(f.address, f.size))));
  }
  // a PlayStation game's, from the program its disc boots, as match and twin keep it on this computer as they read it,
  // and until one has nothing is known of it
  if ((codeMap?.console ?? original.console) === 'ps1') {
    const exe = readProgram(copy.path) ?? keptPs1Program(original.sha1);
    return exe && (read => f => markOf(read(f.address, f.size)))(exeReader(exe));
  }
  // a Nintendo 64 function's, from the code the cartridge starts, in the console's byte order whatever order the
  // copy's in, with where it loads; null for one outside that code, of which nothing is known
  if ((codeMap?.console ?? original.console) === 'n64') {
    let program = null;
    return f => {
      const { load, text } = program ??= n64ProgramOf(n64Cartridge(copy.path)), at = f.address - load;
      return at < 0 || at + f.size > text.length ? null : markOf(Buffer.concat([Buffer.from(`${load.toString(16).toUpperCase().padStart(8, '0')}\n`), text.subarray(at, at + f.size)]));
    };
  }
  // a GameCube game's, from the program its disc boots or the module a function's key names, as twin keeps them on
  // this computer as it reads them, and until one has nothing is known of them
  if ((codeMap?.console ?? original.console) === 'gamecube') {
    const code = readGamecubeCode(copy.path) ?? keptGamecubeCode(original.sha1);
    return code && (f => (functionBytes(code, f) ? markOf(functionBytes(code, f)) : null));
  }
  const cartridge = cartridgeOf(copy.path, codeMap?.console ?? original.console);
  // a Nintendo DS game's, from whichever program or overlay of the cartridge the function is in, or nothing known of
  // one the cartridge doesn't have there
  if ((codeMap?.console ?? original.console) === 'nds') return f => (bytes => (bytes ? markOf(bytes) : null))(cartridge.code(f));
  // a Super Nintendo function's, with the mode it starts in and the address its code runs at, as the top of this
  // file says
  if ((codeMap?.console ?? original.console) === 'snes') {
    let cart = null;
    const runsAt = f => snesAddressOf(f.address, cart ??= readCartridge(cartridge.copy())).toString(16).toUpperCase().padStart(6, '0');
    return f => markOf(Buffer.concat([Buffer.from(`${f.mode ?? ''} ${runsAt(f)}\n`), cartridge(f.address, f.size)]));
  }
  if ((codeMap?.console ?? original.console) === 'gba') {
    let read = null;
    return f => (bytes => (bytes.length === f.size ? markOf(bytes) : null))((read ??= originalReader(cartridge.copy(), codeMap))(f.address, f.size));
  }
  return f => markOf(cartridge(f.address, f.size));
}

/**
 * Where each function of a version stands, in the code map's order: [{ key, address, size, twin, kind, why, calls }].
 * `twin` is { name, file, line } or null, `kind` 'bytes' or 'memory' for one whose proof holds, and `why` what keeps
 * the others from one: 'no twin', 'stop', its twin has a path marked as left out, 'unproven', 'twin changed' or
 * 'original changed', its proof is of other code than is there now. `beyond` says why no proof reaches a function
 * yet, as beyondProof gives it, for one that none does. With `mark`, what originalMarks gives, the original's side is
 * looked at too, and without it only the twin's, as on a computer with no copy of the game.
 */
export function stateOf(version, { codeMap = readCodeMap(version), proofs = readProofs(version), marks = twinMarks(version, codeMap), built = undefined, stopped = stoppedFunctions(portMap(version)), mark = originalMarks(version, codeMap) } = {}) {
  const kept = proofs?.functions ?? new Map();
  let builtMarks = built;
  if (builtMarks === undefined && version && codeMap.functions.some(f => {
    const twin = marks.get(f.key), line = kept.get(f.key);
    return twin && !stopped.has(f.key) && line && line.twin !== twin.mark;
  })) {
    builtMarks = builtMarksOf(version);
  }
  return codeMap.functions.map(f => {
    const twin = marks.get(f.key) ?? null, line = kept.get(f.key);
    let why = !twin ? 'no twin' : stopped.has(f.key) ? 'stop' : !line ? 'unproven' : twinMatchesMark(f.key, line, twin.mark, codeMap.console, builtMarks) ? null : 'twin changed';
    if (!why && mark) {
      const originalMark = mark(f);
      if (originalMark !== null && line.original !== originalMark) why = 'original changed';
    }
    return {
      key: f.key, address: f.address, size: f.size, ...(beyondProof(codeMap, f) ? { beyond: beyondProof(codeMap, f) } : {}),
      twin: twin && { name: twin.name, file: twin.file, line: twin.line },
      kind: why ? null : line.kind, why, ...(why || !line.calls ? {} : { calls: line.calls }), ...(why || !line.runs ? {} : { runs: line.runs }),
    };
  });
}

/** How many of a version's functions have each proof and how many have none: { functions, bytes, memory, unproven }. */
export function countsOf(states) {
  const counts = { functions: states.length, bytes: 0, memory: 0, unproven: 0 };
  for (const state of states) counts[state.kind ?? 'unproven']++;
  return counts;
}

// numbers as a sentence lists them: 1, 2 and 3
const listed = numbers => (numbers.length < 2 ? String(numbers[0]) : `${numbers.slice(0, -1).join(', ')} and ${numbers.at(-1)}`);

/** A function's state in a few words, as the tools and a task say it. */
export function stateText(state) {
  if (state.kind) return `proven by ${KINDS[state.kind]}${state.calls ? `, over ${state.calls.toLocaleString('en')} calls${state.runs ? ` in ${state.runs.length} runs, seeds ${listed(state.runs.map(([seed]) => seed))}` : ''}` : ''}`;
  return {
    'no twin': state.beyond === 'memory' ? 'no twin yet, and the game makes it in its work memory, which no proof reaches yet'
      : state.beyond === 'start' ? 'the cartridge\'s start, which is the kit\'s to do and no proof reaches yet'
        : state.beyond === 'reset' ? 'where the console starts the cartridge, which never comes back, so no proof reaches it yet' : 'no twin yet',
    stop: 'not proven: its twin has a stop, a path marked as left out',
    unproven: 'not proven yet',
    'twin changed': 'not proven: its twin changed since its proof, or a helper it relies on did',
    'original changed': 'not proven: its proof is of other bytes than the copy has there',
  }[state.why];
}

/**
 * Keeps what `match` or `twin` found in a version's proofs, for a version that keeps them. `was` is its code as the
 * check started (codeAsItIs): of a function whose twin has changed since, what the check found is of code that's gone,
 * so nothing is kept of it, and a proof another session made of the new code stays. `kind` is the tool's
 * proof, `proven` the keys of the functions it found the same, each with `calls` for 'memory', and `runs` for one
 * proven over several runs (each [seed, calls]), and `failed` the
 * keys of those it tried and didn't. A twin with a stop is never kept as proven, whatever the tool found. The same
 * bytes are the stronger proof, so a line that says them stays when `twin` finds the same memory too, and a line of
 * the other kind stays when this tool's own proof fails, as it's still what it says. A line whose twin has gone,
 * or isn't in the code map, goes. Answers null for a version that keeps none, or
 * { kept, stopped, already, since, changed }: the keys newly kept, those left out for a stop, those the stronger proof
 * has already, those found proven whose twin has changed since, and whether the file was written. Any number of tools
 * that end at once each keep theirs, one at a time.
 */
export function keepProofs(version, was, found) {
  if (!asksForProofs(version)) return null;
  if (!was) throw new Error('keepProofs needs the version\'s code as the check started: codeAsItIs, before it reads any.');
  return changingProofs(version, () => keepNow(version, was, found));
}

function keepNow(version, was, { kind, proven: right = [], failed: wrong = [], starts: begun = null }) {
  const proofs = readProofs(version), codeMap = readCodeMap(version), original = readOriginal(version);
  const mark = originalMarks(version, codeMap);
  if (!mark) throw new Error(`A proof is of ${original.name} as your copy has it. Show the tools your copy first: npm run dp -- rom <file>.`);
  const { marks, changed } = codeSince(version, was);
  const proven = right.filter(({ key }) => !changed(key)), failed = wrong.filter(key => !changed(key)), starts = begun?.filter(({ key }) => !changed(key));
  const built = kind === 'memory' && !BUILT_SKIP_CONSOLES.has(codeMap.console) ? builtMarksOf(version) : null;
  const { functions, result } = withProofs(proofs.functions, {
    kind, proven, failed, functions: codeMap.functions, marks, stopped: stoppedFunctions(portMap(version)), mark, built, console: codeMap.console,
  });
  // which functions start as the original's do: `match` says so of each one it found different (`starts`, each
  // { key, bytes }), and one lasts while its twin and the original are as they were and no proof by bytes has it
  const byKey = new Map(codeMap.functions.map(f => [f.key, f]));
  const started = new Map(proofs.starts ?? []);
  if (kind === 'bytes') for (const key of [...proven.map(f => f.key), ...failed]) started.delete(key);
  for (const { key, bytes } of starts ?? []) if (bytes > 0 && byKey.has(key) && marks.has(key)) started.set(key, { twin: marks.get(key).mark, original: mark(byKey.get(key)), bytes });
  for (const [key, line] of started) {
    if (!byKey.has(key) || marks.get(key)?.mark !== line.twin || mark(byKey.get(key)) !== line.original || functions.get(key)?.kind === 'bytes') started.delete(key);
  }
  const removed = new Set([...proofs.removed ?? []].filter(key => byKey.has(key) && !marks.has(key)));
  return { ...result, since: right.map(({ key }) => key).filter(changed), changed: writeProofs(version, { original: original.sha1, functions, starts: started, removed }, marks) };
}

/** A version's proofs, as readProofs gives them, with the functions of `keys` listed as removed and no line of them
 *  left: their twins were taken out on purpose. */
export function withRemoved({ original, functions, starts = new Map(), removed = new Set() }, keys) {
  const left = lines => new Map([...lines].filter(([key]) => !keys.includes(key)));
  return { original, functions: left(functions), starts: left(starts), removed: new Set([...removed, ...keys]) };
}

/**
 * What keepProofs keeps, with nothing read or written: `kept` is the lines there are, a Map as readProofs gives,
 * `functions` the code map's, `marks` each twin's as twinMarks gives them, `stopped` the keys of the functions with a
 * stop, and `mark(f)` the original's. Answers { functions, result }, the lines to keep and what was done.
 */
export function withProofs(kept, { kind, proven = [], failed = [], functions: all, marks, stopped, mark, built = null, console: consoleName = null }) {
  const byKey = new Map(all.map(f => [f.key, f]));
  const functions = new Map([...kept].filter(([key]) => byKey.has(key) && marks.has(key)));
  const markCache = new Map();
  const markOfKey = key => {
    if (!markCache.has(key)) markCache.set(key, mark(byKey.get(key)));
    return markCache.get(key);
  };
  const holds = key => functions.has(key) && twinMatchesMark(key, functions.get(key), marks.get(key).mark, consoleName, built) && [null, functions.get(key).original].includes(markOfKey(key));
  const result = { kept: [], stopped: [], already: [] };
  for (const { key, calls, runs } of proven) {
    if (!byKey.has(key) || !marks.has(key)) continue;
    const orig = markOfKey(key);
    if (orig === null) continue;
    if (stopped.has(key)) {
      result.stopped.push(key);
      functions.delete(key);
    } else if (kind === 'memory' && functions.get(key)?.kind === 'bytes' && holds(key)) result.already.push(key);
    else {
      const builtMark = kind === 'memory' && built?.built?.get(key) ? built.built.get(key) : null;
      functions.set(key, { kind, twin: marks.get(key).mark, original: orig, ...(kind === 'memory' ? { calls, ...(runs ? { runs } : {}), ...(builtMark ? { built: builtMark } : {}) } : {}) });
      result.kept.push(key);
    }
  }
  for (const key of failed) if (functions.has(key) && (functions.get(key).kind === kind || !holds(key))) functions.delete(key);
  return { functions, result };
}

/** What `match` and `twin` say after their totals of what keepProofs did, as lines. */
export function keptText(version, result, kind) {
  if (!result) return [];
  const count = (keys, words) => `${keys.length.toLocaleString('en')} function${keys.length === 1 ? '' : 's'} ${words}`;
  return [
    ...(result.kept.length ? [`${count(result.kept, `kept as proven by ${KINDS[kind]}`)} in games/${version}/proof/proofs/.`] : []),
    ...(result.already.length ? [`${count(result.already, `already proven by ${KINDS.bytes}, the stronger proof, which stays`)}.`] : []),
    ...(result.stopped.length ? [`${count(result.stopped, 'not kept as proven')}: ${result.stopped.join(', ')} ${result.stopped.length === 1 ? 'has a stop in its twin' : 'have a stop in their twins'}, a path marked as left out, and a function isn't proven until every path of it is written (docs/STANDARD.md#stops).`] : []),
    ...(result.since.length ? [`${count(result.since, 'not kept as proven')}: the code of ${result.since.join(', ')} changed while the check ran, in its twin, its file, a header or a helper, so what was checked isn't what's there now. Run it again.`] : []),
  ];
}

// the program of a PlayStation 2 disc a function is in, the one the disc boots being none, and a vector unit's apart
const program = f => `${f.program ?? ''}${f.vu ? '~vu' : ''}`;

/** Some of a code map's functions in the order a task lists them: a PlayStation 2 disc's programs one after another,
 *  the one it boots first, as each one's addresses are its own, and each program's in the code map's order. */
export function inProgramOrder(codeMap, functions) {
  const place = new Map(codeMap.functions.map((f, n) => [f.key, n]));
  return [...functions].sort((a, b) => (program(a) < program(b) ? -1 : program(a) > program(b) ? 1 : place.get(a.key) - place.get(b.key)));
}

/**
 * A version's tasks: the code map's functions that a proof can be given of (beyondProof), in groups that sit together,
 * [{ name, first, functions }], each `functions` those of the map. A group ends after 12 functions or two
 * kilobytes of code, and where more than a kilobyte of the cartridge that isn't a function comes before the next,
 * or, on the NES, another bank. Its name is its first and last function: "Functions 080001C4 to 0800024C".
 */
export function groupsOf(codeMap) {
  const groups = [];
  let group = null, bytes = 0;
  const bank = f => (['nes', 'gb', 'gbc'].includes(codeMap.console) ? Math.floor(f.address / 0x4000) : 0);
  for (const f of inProgramOrder(codeMap, codeMap.functions.filter(f => !beyondProof(codeMap, f)))) {
    const last = group?.at(-1);
    if (!group || group.length >= MOST_FUNCTIONS || bytes + f.size > MOST_BYTES || f.address - (last.address + last.size) > WIDEST_GAP || bank(f) !== bank(last) || program(f) !== program(last)) {
      group = [];
      bytes = 0;
      groups.push(group);
    }
    group.push(f);
    bytes += f.size;
  }
  return groups.map(functions => ({ name: groupName(functions), first: functions[0].key, functions }));
}

/**
 * Some of a code map's functions, `functions`, cut into tasks of LEAST_IN_TASK to MOST_IN_TASK of them, for a game whose
 * parts are too big for a task each (lib/part-functions.mjs, #2784): [{ name, first, functions }] in the code map's
 * order, a PlayStation 2 disc's programs one after another. A task with enough of them ends where two kilobytes of
 * code or its program do, whatever lies between two of them, and what would be left over with too few goes in with the
 * task before, or shares its functions with it. So only a list with fewer than LEAST_IN_TASK gives a smaller one, and
 * the same list always comes out cut the same. With `asGiven` it's cut in the order it's in, as a list that goes by
 * what calls what is (#2807), and `together` then says how many of the list's functions from this one on stay in one
 * task, up to LEAST_IN_TASK, as those that call each other in a circle do (#3026): 1 for one that stands alone.
 */
export function smallGroups(codeMap, functions, { asGiven = false, together = () => 1 } = {}) {
  const list = asGiven ? functions : inProgramOrder(codeMap, functions), groups = [], starts = new Set();
  let group = [], bytes = 0;
  for (let at = 0; at < list.length;) {
    const piece = list.slice(at, at + together(list[at])), size = piece.reduce((sum, f) => sum + f.size, 0);
    if (group.length + piece.length > MOST_IN_TASK || (group.length >= LEAST_IN_TASK && (bytes + size > MOST_BYTES || program(piece[0]) !== program(group.at(-1))))) {
      groups.push(group);
      group = [];
      bytes = 0;
    }
    group.push(...piece);
    starts.add(piece[0]);
    bytes += size;
    at += piece.length;
  }
  if (group.length && group.length < LEAST_IN_TASK && groups.length) {
    const both = [...groups.pop(), ...group];
    // in halves, or as near to it as leaves every piece whole
    let half = Math.ceil(both.length / 2);
    for (let off = 0; !starts.has(both[half]); half += off % 2 ? off : -off) off++;
    groups.push(...(both.length <= MOST_IN_TASK ? [both] : [both.slice(0, half), both.slice(half)]));
  } else if (group.length) groups.push(group);
  return groups.map(functions => ({ name: groupName(functions), first: functions[0].key, functions }));
}

const groupName = functions => (functions.length === 1 ? `Function ${functions[0].key}` : `Functions ${functions[0].key} to ${functions.at(-1).key}`);

/** The group someone means by `named`: a task's name or title, as "Functions 080001C4 to 0800024C in C", or the
 *  address of any function in it, as 0x080001C8, or a function's key, as 000007A4@SOUND.IRX for one of a program of a
 *  PlayStation 2 disc that isn't the one it boots. A task's name that no group goes by any more, as the code map found
 *  more functions since it was opened and its group ends elsewhere now, means the group its first function is in.
 *  null when none goes by it. */
export function groupNamed(groups, named) {
  const whole = String(named).trim().replace(/^Task:\s*/i, '').toLowerCase(), said = whole.replace(/\s+in\s+\w+$/i, '');
  const byName = groups.find(group => group.name.toLowerCase() === whole) ?? groups.find(group => group.name.toLowerCase() === said);
  if (byName) return byName;
  // its first function's key, or the one key said: another program's is its address in that program, so never an address alone
  const key = (/^functions? (\S+)(?: to \S+)?$/.exec(said)?.[1] ?? whole).replace(/^0x/, '');
  const byKey = /[@~]/.test(key) ? groups.find(group => group.functions.some(f => f.key.toLowerCase() === key)) : null;
  if (byKey) return byKey;
  const digits = /^(?:0x|\$)?([0-9a-f]{4,8})$/i.exec(String(named).trim())?.[1] ?? /^functions? ([0-9a-f]{8})(?: to \S+)?$/.exec(said)?.[1];
  if (!digits) return null;
  const address = parseInt(digits, 16);
  return groups.find(group => group.functions.some(f => !f.program && !f.vu && address >= f.address && address < f.address + f.size)) ?? null;
}

/** A function's address as people read it: 0x080001C4. */
export const addressText = f => `0x${hex(f.address)}`;

/** Whether every function of a version's group has its proof, from its states by key. */
export const groupProven = (group, states) => group.functions.every(f => states.get(f.key)?.kind);

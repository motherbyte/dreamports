// A step that only proves functions shows those functions' proofs in a clip's place (docs/STANDARD.md#clips):
//
// - In a game made a function at a time that has no recording yet, nothing of it plays yet, so there's no frame to
//   compare and no whole proof to record (lib/clips.mjs, lib/same-proof.mjs).
// - In a game made a function at a time that already has recordings, a step that only adds new proven twins (leaving
//   every existing function, piece of data, address owner, memory limit, recording, and shown result unchanged) shows
//   those added functions' proofs too, backed by a build comparison against main.
//
// `share` asks this of the commit it shares, the pull request's Clips check asks it again of what would merge
// (tools/clips-check.mjs), and `dp proofs --check` compares the built WebAssembly module against main on GitHub.

import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync } from 'node:fs';
import { dirname, join, relative, sep } from 'node:path';
import { HERE, filesAt } from './files.mjs';
import { helpersOf } from './helpers.mjs';
import { LOCAL, REPO, gameFolder } from './paths.mjs';
import { hex, readCodeMap } from './proof-files.mjs';
import { asksForProofs, headersOf, KINDS, marksIn, originalMarks, PROOFS, readProofs, stateOf } from './proofs.mjs';
import { librariesFile, versionLibraries } from './libraries.mjs';
import { codeOf, piecesIn, twinsIn } from '../gba/match.mjs';
import { codeFiles, portMap, readShifts } from '../portmap.mjs';
import { stoppedFunctions } from '../../src/lib/entries.mjs';
import { versionOf } from '../../src/lib/languages.mjs';

const C = /\.[ch]$/;
// a folder no file is in, for the version's files when they're given as texts
const ROOT = '/version';
const count = n => n.toLocaleString('en');
const toPosix = path => path.split(sep).join('/');

/** What every line says for a game with no recording yet. */
export const NOTHING_PLAYS = 'has no recording yet, so nothing of it plays';
/** What every line says for a recorded game when a step only adds proven twins and changes no frame. */
export const NO_FRAME_CHANGED = 'changes no frame of its recordings';

/** A function's line for the pull request: its twin's name, its address and its kind of proof. */
export const proofLine = f => `- \`${f.name}\`, 0x${hex(f.address)}: ${KINDS[f.kind]}${f.calls ? `, over ${count(f.calls)} calls` : ''}`;

/** The lines for the pull request, under Clips, in a clip's place: each function the step adds or changes, with its proof. */
export function proofLines(title, functions, { recordings = 0 } = {}) {
  if (recordings > 0) {
    if (!functions.length) return `No clip: ${title} ${NO_FRAME_CHANGED}, and this step adds no function: only declarations its proven twins are built with.`;
    return [`No clip: ${title} ${NO_FRAME_CHANGED}, and this step only adds proven functions. ${functions.length === 1 ? 'The function it adds is a twin' : `Each of the ${count(functions.length)} functions it adds is a twin`}, with its proof in \`${PROOFS}\`:`, '', ...functions.map(proofLine)].join('\n');
  }
  if (!functions.length) return `No clip: ${title} ${NOTHING_PLAYS}, and this step adds or changes no function: only declarations its proven twins are built with.`;
  return [`No clip: ${title} ${NOTHING_PLAYS}, and this step only proves functions. ${functions.length === 1 ? 'The function it adds or changes is a twin' : `Each of the ${count(functions.length)} functions it adds or changes is a twin`}, with its proof in \`${PROOFS}\`:`, '', ...functions.map(proofLine)].join('\n');
}

/** Whether a text shows proofs in a clip's place, as proofLines writes them. */
export const showsProofs = text => {
  const s = String(text);
  return s.includes(NOTHING_PLAYS) || s.includes(NO_FRAME_CHANGED);
};

// why a function that isn't proven isn't, after its name
const WHY = {
  'no twin': 'isn\'t a twin, so no proof is of it',
  stop: 'has a stop in it, a path left out, so it isn\'t proven',
  unproven: `has no line in proof/proofs/: npm run dp -- match or npm run dp -- twin proves it`,
  'twin changed': `has a line in proof/proofs/ that is of other code: it changed after its proof, or a helper it relies on, a line of its file outside the functions or a header did, or the line wasn't written by match or twin. Prove it again`,
  'original changed': `has a line in proof/proofs/ that is of other bytes than the copy has there`,
};

/**
 * What a step proves of a version, and what of it no proof covers, from texts alone:
 *   codeMap  the game's code map
 *   before   the version's files of C on main, a Map of each path in its folder, as src/act.c, to its text
 *   after    the same as the step leaves them
 *   others   the paths of the code it changes that aren't C
 *   proofs   its proofs as the step leaves them, read (parseProofs), or null
 *   stopped  the keys of the functions with a stop, shifts as the game's labels have them
 *   mark     what marks the original's functions, on a computer with the copy, or null
 *   usedBefore(name)  whether the version's code on main uses a name
 * Answers { functions, problems }: each function the step adds or changes that is a proven twin,
 * { key, address, name, file, kind, calls }, and why its proofs can't stand in for a clip, as sentences, or none.
 */
export function provenStep({ codeMap, before, after, others = [], proofs, stopped = new Set(), shifts = [], mark = null, usedBefore = wordsOf(before), libraries = [], states: precomputedStates = null, libRead = null }) {
  if (!proofs) return { functions: [], problems: [`It keeps no ${PROOFS}, so none of its functions has a proof.`] };
  const libTexts = new Map(), libGiven = new Map(), libFiles = [];
  for (const lib of libraries) {
    for (const [relPath, text] of lib.files) {
      const full = join(REPO, relPath);
      libTexts.set(full, text);
      libGiven.set(full, lib.functions);
      libFiles.push(full);
    }
  }
  const read = path => {
    const inside = relative(ROOT, path);
    if (!inside.startsWith('..')) return after.get(toPosix(inside)) ?? null;
    if (libTexts.has(path)) return libTexts.get(path);
    return libRead ? libRead(path) : null;
  };
  // a twin's comment names its original as the game's console writes an address, as every tool that reads twins
  // takes it (lib/twins.mjs): read as the Game Boy Advance's, a PlayStation 2 game would have none (#2128)
  const console = codeMap.console ?? 'gba';
  const piecesOf = text => piecesIn(text, shifts, null, console);
  const pieces = new Map([...after].map(([path, text]) => [path, piecesOf(text)]));
  const sources = [...after.keys()].filter(path => path.endsWith('.c')).sort();
  const twinsOf = new Map([
    ...sources.map(path => [join(ROOT, path), twinsIn(after.get(path), shifts, null, console)]),
    ...libFiles.map(full => [full, twinsIn(libTexts.get(full), [], libGiven.get(full), console)]),
  ]);
  const marks = marksIn(codeMap, {
    folder: ROOT,
    files: [...sources.map(path => join(ROOT, path)), ...libFiles],
    twinsOf,
    givenOf: path => libGiven.get(path) ?? null,
    read,
  });
  const statesList = precomputedStates ?? stateOf(null, { codeMap, proofs, marks, stopped, mark });
  const states = new Map(statesList.map(state => [state.key, state]));
  const keyOf = new Map([...marks].map(([key, twin]) => [`${twin.file}\n${twin.name}`, key]));
  const stateIn = (path, name) => states.get(keyOf.get(`${path}\n${name}`)) ?? { why: 'no twin' };
  // the names of the twins that are proven, wherever they are
  const provenNames = new Set([...marks].filter(([key]) => states.get(key)?.kind).map(([, twin]) => twin.name));

  // the headers each file of C is built with, and so which files a proof is of
  const headers = new Map(sources.map(path => [path, [...headersOf(join(ROOT, path), [join(ROOT, 'src'), ROOT], read).keys()].map(header => toPosix(relative(ROOT, header)))]));
  const allProven = path => {
    const own = pieces.get(path).functions;
    return own.length > 0 && own.every(f => stateIn(path, f.name).kind) && headers.get(path).every(header => !pieces.get(header)?.functions.length);
  };
  const covered = path => {
    if (path.endsWith('.c')) return allProven(path);
    const built = sources.filter(source => headers.get(source).includes(path));
    return built.length > 0 && !pieces.get(path).functions.length && built.every(allProven);
  };

  const problems = [], functions = [], said = new Set(), changedExisting = [];
  // the functions already said not to be proven, as path and name: what keeps a file from being covered
  const named = new Set();
  const short = text => (text.length > 60 ? `${text.slice(0, 57)}…` : text);
  for (const path of others) problems.push(`${path} isn't C, and a proof is of a twin in C.`);
  const paths = [...new Set([...before.keys(), ...after.keys()])].sort().filter(path => (before.get(path) ?? null) !== (after.get(path) ?? null));
  const none = { functions: [], rest: [] };
  const piecesBefore = new Map(paths.map(path => [path, before.has(path) ? piecesOf(before.get(path)) : none]));
  const beforeAddrs = new Map();
  for (const [, text] of before) {
    for (const f of piecesOf(text).functions) {
      if (f.address === null) continue;
      if (!beforeAddrs.has(f.address)) beforeAddrs.set(f.address, new Set());
      beforeAddrs.get(f.address).add(f.name);
    }
  }
  const afterIdentities = new Set();
  for (const [, p] of pieces) for (const f of p.functions) afterIdentities.add(`${f.name}\0${f.address}\0${f.code}`);

  // first the functions: each one added or changed is a proven twin, and none goes but a twin proven elsewhere
  for (const path of paths) {
    const old = piecesBefore.get(path), made = pieces.get(path) ?? none;
    const codeBefore = new Map(old.functions.map(f => [f.name, `${f.address} ${f.code}`]));
    for (const f of made.functions) {
      if (codeBefore.get(f.name) === `${f.address} ${f.code}`) continue;
      if (codeBefore.has(f.name) || (f.address !== null && beforeAddrs.has(f.address) && !beforeAddrs.get(f.address).has(f.name))) {
        changedExisting.push(f.name);
      }
      const state = stateIn(path, f.name);
      if (state.key) said.add(state.key);
      if (state.kind) functions.push({ key: state.key, address: state.address, name: f.name, file: path, kind: state.kind, ...(state.calls ? { calls: state.calls } : {}) });
      else {
        problems.push(`${f.name}, in ${path}, ${WHY[state.why]}.`);
        named.add(`${path}\n${f.name}`);
      }
    }
    for (const f of old.functions.filter(f => !made.functions.some(each => each.name === f.name))) {
      if (!afterIdentities.has(`${f.name}\0${f.address}\0${f.code}`)) changedExisting.push(f.name);
      if (!provenNames.has(f.name)) problems.push(`${f.name} is taken out of ${path}, and no proof shows the game without it.`);
    }
    // a file that held only functions proven elsewhere now goes with them; one that held anything else isn't covered
    if (!after.has(path) && !old.functions.length) problems.push(`${path} is taken out, and no proof is of what was built with it.`);
  }
  // then every line of its proofs: nothing that was proven went stale, and none is there that no tool could have written
  for (const key of proofs.functions.keys()) {
    const state = states.get(key);
    if (said.has(key)) continue;
    if (!state) problems.push(`proof/proofs/ has a line for ${key}, which isn't a function of the code map.`);
    else if (state.why) {
      problems.push(`${state.twin?.name ?? key}${state.twin ? `, in ${state.twin.file},` : ''} ${WHY[state.why]}.`);
      if (state.twin) named.add(`${state.twin.file}\n${state.twin.name}`);
    }
  }
  // then what the files hold outside their functions
  const unproven = path => [...pieces.get(path).functions.filter(f => !stateIn(path, f.name).kind).map(f => `${path}\n${f.name}`), ...headers.get(path).flatMap(header => (pieces.get(header)?.functions ?? []).map(f => `${header}\n${f.name}`))];
  for (const path of paths.filter(each => after.has(each))) {
    if (covered(path)) continue;
    // a file kept from being covered only by functions said above is covered once they're proven: saying so again,
    // line by line, would bury what there is to do
    const built = path.endsWith('.c') ? [path] : sources.filter(source => headers.get(source).includes(path));
    const inWay = [...built.flatMap(unproven), ...(path.endsWith('.c') ? [] : pieces.get(path).functions.map(f => `${path}\n${f.name}`))];
    if (inWay.length && inWay.every(each => named.has(each))) continue;
    // a file that other code is built with too: nothing of it changes or goes, and what's added can't reach that code
    const left = piecesBefore.get(path).rest.map(piece => piece.text);
    const added = [];
    for (const piece of pieces.get(path).rest) {
      const at = left.indexOf(piece.text);
      if (at >= 0) left.splice(at, 1);
      else added.push(piece);
    }
    const whose = path.endsWith('.c') ? 'holds code with no proof' : built.length ? 'is also built into code with no proof' : 'is built into no file of proven twins';
    for (const text of left) problems.push(`${path} ${whose}, and the step changes or takes out a line of it outside its functions: ${short(text)}`);
    for (const piece of added) {
      const name = /^#\s*define\s+([A-Za-z_]\w*)/.exec(piece.text)?.[1];
      if (piece.pre && !name) problems.push(`${path} ${whose}, and the step adds a line for the preprocessor to it, which can change that code: ${short(piece.text)}`);
      else if (piece.pre && usedBefore(name)) problems.push(`${path} ${whose}, and the step defines ${name} in it, a name the game's code on main already uses, so it can change that code.`);
      else if (!piece.pre && /\b(?:__attribute__|__asm__|__asm|asm)\b/.test(piece.text)) problems.push(`${path} ${whose}, and the step adds a declaration that says how something is built: ${short(piece.text)}`);
    }
  }
  const uniqueChanged = [...new Set(changedExisting)].sort();
  return { functions: functions.sort((a, b) => a.address - b.address), problems, ...(uniqueChanged.length ? { changedExisting: uniqueChanged } : {}) };
}

// what says whether a version's code uses a name, from its files' texts
function wordsOf(files) {
  const words = new Set([...files.values()].flatMap(text => codeOf(text).match(/[A-Za-z_]\w*/g) ?? []));
  return name => words.has(name);
}

const git = args => {
  const run = spawnSync('git', args, { cwd: REPO, encoding: 'utf8', maxBuffer: 2 ** 28 });
  return run.status === 0 ? run.stdout : null;
};

/** How many recordings a commit has of a version's game, the game's own and the version's. */
export function recordingsAt(version, commit) {
  const folders = [...new Set([versionOf(version).game, version])].map(each => `games/${each}/proof/recordings/`);
  return folders.reduce((sum, folder) => sum + (git(['ls-tree', '--name-only', `${commit}:${folder}`]) ?? '').split('\n').filter(name => name.endsWith('.json')).length, 0);
}

function libraryChangeProblems(version, consoleName, base, current) {
  const { game } = versionOf(version);
  const from = filesAt(base, [`games/${game}/proof`, `games/${version}/proof`, 'kit']);
  if (from.read(`games/${version}/proof/libraries.json`) === null) return [];
  let oldLibs;
  try {
    oldLibs = versionLibraries(version, consoleName, from);
  } catch (error) {
    return [error.message];
  }
  const nowById = new Map(current.map(lib => [lib.id, lib]));
  const problems = [];
  for (const old of oldLibs) {
    const now = nowById.get(old.id);
    if (!now) {
      problems.push(`It removes shared library ${old.id} from proof/libraries.json.`);
      continue;
    }
    if (now.variant !== old.variant) {
      problems.push(`It changes the variant of shared library ${old.id} from ${old.variant} to ${now.variant}.`);
      continue;
    }
    for (const [name, addr] of old.functions) {
      if (now.functions.get(name) !== addr) problems.push(`It changes or removes ${name} in shared library ${old.id}.`);
    }
    for (const [name, addr] of old.values) {
      if (now.values.get(name) !== addr) problems.push(`It changes or removes value ${name} in shared library ${old.id}.`);
    }
  }
  return problems;
}

function unchangedHelperKeys(codeMap, before, after, libraries, libRead, proofs, shifts) {
  const consoleName = codeMap.console ?? 'gba';
  const mapOfSide = (sideMap, isBefore) => {
    const readSide = path => {
      const inside = relative(ROOT, path);
      if (!inside.startsWith('..')) return sideMap.get(toPosix(inside)) ?? null;
      return libRead(path);
    };
    const sources = [...sideMap.keys()].filter(path => path.endsWith('.c')).sort();
    const libFiles = libraries.flatMap(lib => [...lib.files.keys()].map(rel => ({ full: join(REPO, rel), functions: lib.functions })));
    const allTwins = new Map([
      ...sources.map(path => [join(ROOT, path), twinsIn(sideMap.get(path), shifts, null, consoleName)]),
      ...libFiles.map(({ full, functions }) => [full, twinsIn(readSide(full) ?? '', [], functions, consoleName)]),
    ]);
    const twinNames = new Set();
    for (const [file, list] of allTwins) for (const t of list) if (t.address !== null || t.keyed) twinNames.add(`${file}\n${t.name}`);
    const reached = helpersOf([
      ...sources.map(path => {
        const full = join(ROOT, path);
        const headers = [...headersOf(full, [join(ROOT, 'src'), ROOT], readSide).keys()].map(h => piecesIn(readSide(h) ?? ''));
        return { file: full, pieces: piecesIn(sideMap.get(path), shifts, null, consoleName), headers };
      }),
      ...libFiles.map(({ full, functions }) => {
        const headers = [...headersOf(full, [dirname(full)], readSide).keys()].map(h => piecesIn(readSide(h) ?? ''));
        return { file: full, pieces: piecesIn(readSide(full) ?? '', [], functions, consoleName), headers };
      }),
    ], (file, name) => twinNames.has(`${file}\n${name}`));
    const byKey = new Map();
    const addrToKey = new Map(codeMap.functions.map(f => [f.address, f.key]));
    for (const [file, list] of allTwins) {
      for (const t of list) {
        const key = t.address !== null ? addrToKey.get(t.address) : undefined;
        if (!key) continue;
        const more = t.registers ? `${t.registers.text}\n` : '';
        const h = reached(file, t.name, `${more}${t.code}`).filter(item => item.code !== null).map(item => `${item.file}\n${item.name}\n${item.code}`);
        byKey.set(key, `${more}${t.code}\n---\n${h.join('\n')}`);
      }
    }
    return isBefore ? byKey : byKey;
  };
  const beforeMap = mapOfSide(before, true), afterMap = mapOfSide(after, false);
  const ok = new Set();
  for (const [key, line] of proofs.functions) {
    if (!beforeMap.has(key) || beforeMap.get(key) !== afterMap.get(key)) continue;
    if (line.built || (consoleName === 'gba' && line.kind === 'bytes')) ok.add(key);
  }
  return ok;
}

/**
 * Compares the built WebAssembly module of `version` against `base` (Section 4.3) when `@yowasp/clang` is installed.
 * Returns an array of problem sentences, or empty when every old function and named data symbol matches, no address
 * gained a new owner, and memory stays within its limits.
 */
export function compareBuildWithMain(version, base) {
  if (!base || !existsSync(join(REPO, 'node_modules', '@yowasp', 'clang'))) return [];
  const helper = join(REPO, 'tools', 'rebuilt-proofs.mjs');
  if (!existsSync(helper)) return [];
  const tmpDir = join(LOCAL, 'tmp');
  mkdirSync(tmpDir, { recursive: true });
  const tmpFile = join(tmpDir, `compare-build-${process.pid}-${Date.now()}.json`);
  try {
    const run = spawnSync(process.execPath, [helper, '--compare-build', version, base, '--out', tmpFile], { cwd: REPO, encoding: 'utf8', maxBuffer: 2 ** 26 });
    if (existsSync(tmpFile)) {
      const parsed = JSON.parse(readFileSync(tmpFile, 'utf8'));
      return parsed.ok ? [] : (parsed.problems?.length ? parsed.problems : ['The built game differs from main.']);
    }
    const detail = `${run.stderr ?? ''}\n${run.stdout ?? ''}`.trim().split('\n')[0];
    return [detail || `The built game of ${version} could not be compared with main.`];
  } catch (error) {
    return [error.message];
  } finally {
    rmSync(tmpFile, { force: true });
  }
}

/**
 * What the files here prove of a version since the commit `base` of main: { keeps, functions, problems, changedExisting? },
 * as provenStep gives them, with `keeps` whether the version keeps its proofs at all. The step's side is read from the
 * files as they are, which the pull request's check has as what would merge, and `committed` asks that they're the
 * last commit's, as `share` shares a commit.
 */
export function stepProofs(version, base, { committed = false } = {}) {
  if (!asksForProofs(version)) return { keeps: false, functions: [], problems: [] };
  const folder = gameFolder(version), inRepo = `games/${version}/`;
  const problems = [];
  if (committed && (git(['status', '--porcelain', '--', `games/${versionOf(version).game}`]) ?? '').trim()) problems.push(`games/${versionOf(version).game}/ has changes that aren't committed, and its proofs are held to the commit: commit them first.`);
  if ((git(['diff', '--name-only', base, '--', 'kit/']) ?? '').trim()) problems.push(`It changes kit/, which isn't a step that only proves ${version}'s functions.`);
  const codeMap = readCodeMap(version);
  if (!codeMap) return { keeps: true, functions: [], problems: [...problems, `games/${versionOf(version).game}/proof/ has no code map.`] };
  let proofs = null;
  try {
    proofs = readProofs(version);
  } catch (error) {
    return { keeps: true, functions: [], problems: [...problems, error.message] };
  }
  const consoleName = codeMap.console ?? 'gba';
  let takenLibs = [];
  if (existsSync(librariesFile(version))) {
    try {
      takenLibs = versionLibraries(version, consoleName, HERE);
    } catch (error) {
      return { keeps: true, functions: [], problems: [...problems, error.message] };
    }
    problems.push(...libraryChangeProblems(version, consoleName, base, takenLibs));
  }
  const libraries = takenLibs.map(lib => ({
    files: new Map(lib.files.map(f => [toPosix(relative(REPO, f)), readFileSync(f, 'utf8')])),
    functions: lib.functions,
  }));
  const libRead = path => (existsSync(path) ? readFileSync(path, 'utf8') : null);
  const after = new Map(codeFiles(folder, 'c').map(file => [toPosix(relative(folder, file)), readFileSync(file, 'utf8')]));
  // main's side: each file of C it has of the version, from git where it isn't the file here
  const onMain = (git(['ls-tree', '-r', '--name-only', base, '--', inRepo]) ?? '').split('\n').filter(path => C.test(path) && !/\/(?:proof|node_modules)\//.test(path));
  const changed = (git(['diff', '--name-only', '--no-renames', base, '--', inRepo]) ?? '').split('\n').filter(Boolean);
  const before = new Map(onMain.map(path => {
    const here = path.slice(inRepo.length);
    return [here, changed.includes(path) || !after.has(here) ? git(['show', `${base}:${path}`]) ?? '' : after.get(here)];
  }));
  const others = changed.filter(path => path.startsWith(`${inRepo}src/`) && !C.test(path));
  const shifts = readShifts(version), stopped = stoppedFunctions(portMap(version)), mark = originalMarks(version, codeMap);
  try {
    let states = null;
    if (existsSync(join(REPO, 'node_modules', '@yowasp', 'clang'))) {
      states = stateOf(version, { codeMap, proofs, stopped, mark });
    }
    const step = provenStep({ codeMap, before, after, others, proofs, stopped, shifts, mark, libraries, libRead, states });
    // In lightweight Clips runs without @yowasp/clang, do not falsely reject untouched proofs whose built mark
    // (or GBA byte proof) is verified by Check with the real compilers.
    if (!states && step.problems.length) {
      const okKeys = unchangedHelperKeys(codeMap, before, after, libraries, libRead, proofs, shifts);
      if (okKeys.size) {
        const lineByKey = proofs.functions;
        const fakeStates = stateOf(null, { codeMap, proofs, marks: marksIn(codeMap, {
          folder: ROOT,
          files: [...[...after.keys()].filter(p => p.endsWith('.c')).sort().map(p => join(ROOT, p)), ...libraries.flatMap(l => [...l.files.keys()].map(rel => join(REPO, rel)))],
          twinsOf: new Map([
            ...[...after.keys()].filter(p => p.endsWith('.c')).sort().map(p => [join(ROOT, p), twinsIn(after.get(p), shifts, null, consoleName)]),
            ...libraries.flatMap(l => [...l.files.entries()].map(([rel, text]) => [join(REPO, rel), twinsIn(text, [], l.functions, consoleName)])),
          ]),
          givenOf: fp => {
            const rel = toPosix(relative(REPO, fp));
            return libraries.find(l => l.files.has(rel))?.functions ?? null;
          },
          read: fp => {
            const inside = relative(ROOT, fp);
            return !inside.startsWith('..') ? after.get(toPosix(inside)) ?? null : libRead(fp);
          },
        }), stopped, mark }).map(st => (st.why === 'twin changed' && okKeys.has(st.key) ? { ...st, why: null, kind: lineByKey.get(st.key).kind } : st));
        const retried = provenStep({ codeMap, before, after, others, proofs, stopped, shifts, mark, libraries, libRead, states: fakeStates });
        return { keeps: true, functions: retried.functions, problems: [...problems, ...retried.problems], ...(retried.changedExisting ? { changedExisting: retried.changedExisting } : {}) };
      }
    }
    return { keeps: true, functions: step.functions, problems: [...problems, ...step.problems], ...(step.changedExisting ? { changedExisting: step.changedExisting } : {}) };
  } catch (error) {
    // a version whose files can't be read as the tools read them is covered by nothing, and says why
    return { keeps: true, functions: [], problems: [...problems, error.message] };
  }
}

/**
 * Why a version's proofs can't stand in for a clip of a step, as sentences, or none when they can. `step` is what
 * stepProofs found of it, and `recordings` how many the game has on main and in the step, { main, now }. With `text`,
 * the pull request's, each function's line and the right header phrase have to be in it, as share wrote them.
 */
export function standProblems(version, step, recordings, text = null, { recordingsChanged = false, resultsChanged = false, buildProblems = [] } = {}) {
  const game = versionOf(version).game;
  if (!step.keeps) return [`${version} keeps no ${PROOFS}: it's made a part at a time, and a function's proof stands in for a clip only in a game made a function at a time.`];
  if (recordingsChanged || recordings.now !== recordings.main) return [`${game}'s recordings changed, which a clip always shows.`];
  const recorded = Boolean(recordings.main || recordings.now);
  if (recorded && resultsChanged) return [`games/${version}/proof/results/ isn't main's, so the step changes what the proof shows, and a clip shows that.`];
  if (step.problems.length) return [`Not everything it changes of ${version}'s code is covered by a proof, and code with no proof is shown in a clip, which takes a recording that plays it: ${step.problems.join(' ')}`];
  if (recorded && step.changedExisting?.length) return [`${game} has recordings, and this step changes ${step.changedExisting.join(', ')}, which main already had: only a step that adds new proven twins stands in by its functions' proofs alone, and one that changes code main already has shows a clip or the record of a whole proof.`];
  if (buildProblems.length) return [`The built game isn't the same as main's outside the new twins: ${buildProblems.join(' ')}`];
  if (text === null) return [];
  const expectedPhrase = recorded ? NO_FRAME_CHANGED : NOTHING_PLAYS;
  const lines = new Set(String(text).split('\n').map(line => line.trim()));
  const missing = step.functions.map(proofLine).filter(line => !lines.has(line));
  if (!String(text).includes(expectedPhrase) || missing.length) return [`The text doesn't name ${missing.length ? `${count(missing.length)} of the functions` : 'what'} the step proves of ${version}, each with its proof: run npm run dp -- share again and paste .dreamports/share/clips.md under Clips as it is.`];
  return [];
}

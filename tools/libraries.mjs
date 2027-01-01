// npm run dp -- libraries [<version>] [--find | --hash | --frames] [--shared <game> <game>] [--check]: the shared libraries in the kit (lib/libraries.mjs), code a console's
// games share without having written it, written once as twins and taken by every version that has it (#1508).
//
// With nothing named it says, for each console with a library, how much of its known shared code is proven: every
// function in its libraries' library.json, counted by the size of the original's, and proven once its twin has a proof
// that still holds in a version that takes the library, as that version's proofs.json says (lib/proofs.mjs). The
// number can fall when a library is added, as it says how much of what's known is proven. With a version, it lists the
// libraries the version takes and where each of their functions stands.
//
// A proof never carries from one game to another: `match` and `twin` prove a library's function on each version's own
// copy, at the addresses its proof/libraries.json gives. What carries over is the C.
//
// Each console with tools for it finds a library in a new game itself (gba/libraries.mjs, nes/libraries.mjs):
//
//   --find    with a version, finds each library of its console in its copy and writes where in its
//             proof/libraries.json: a function the library's compiler rebuilds by building it and comparing every byte
//             but where an address goes, and one no compiler rebuilds by its short hash, as the library.json keeps it.
//             Then `match` and `twin` prove them on the copy, as any twin
//   --hash    with a version, writes into each library's library.json the short hash of every function the version
//             proves by the same memory and no version proves by the same bytes, as no compiler rebuilds it: the first
//             16 digits of a SHA-1 of the original's bytes with every address masked, which --find finds it by
//   --frames  with a version, assembles each routine of its libraries' tables of routines in assembly (library.json's
//             "frames") with the tools' own assembler, fills in each address as the version gives it, and compares the
//             routine with its copy's bytes: the same, or where it differs, which says the table is wrong for it, as
//             the original's instructions are what the console runs. ARM code the assembler leaves out isn't compared
//   --shared  lists the functions two games on this computer share, with every address masked, by each one's address
//             and size, as a code map has them, which is how a new library is found
//
//   --check   changes nothing and fails when a library or a version's libraries.json breaks a rule, which `npm run
//             check` uses: a library has its NOTICE.md, every function its files define is in its library.json and
//             the other way round, it names no address of any game, its files' names are its own on each of its
//             consoles, and each function a version takes starts where its code map has one of the library's size.

import { existsSync, mkdirSync, readdirSync, readFileSync, writeFileSync } from 'node:fs';
import { basename, join, relative, sep } from 'node:path';
import { LOCAL, REPO, gameFolder, proofFolder } from './lib/paths.mjs';
import { cartridgeOf, hex, inBootProgram, keptVersions, prepareCopy, readCodeMap, readOriginal } from './lib/proof-files.mjs';
import { copyWith } from './lib/copies.mjs';
import { HERE } from './lib/files.mjs';
import { aboutNames, ADDRESSES, keptNames, nameFiles, pieceOf, writeKept } from './lib/proof-pieces.mjs';
import { librariesFile, LIBRARY, libraryIds, namesOnly, readLibrary, versionLibraries } from './lib/libraries.mjs';
import { asksForProofs, stateOf, stateText } from './lib/proofs.mjs';
import { isShared, moveFile, moveLabels, pairGames } from './lib/reuse-files.mjs';
import { findReusableTwins } from './lib/reuse-twins.mjs';
import { extractFunctionSpan } from './lib/permute-c.mjs';
import { versionTwins } from './lib/twins.mjs';
import { cKit } from './lib/c.mjs';
import { twinsIn } from './gba/match.mjs';
import { nesNames } from './nes/functions.mjs';
import { namesOf } from './portmap.mjs';
import { CONSOLES } from './consoles.mjs';
import { versionOf, writtenIn } from '../src/lib/languages.mjs';
import { sharedText } from '../src/lib/shared-map.mjs';

const USAGE = 'Usage: npm run dp -- libraries [<version>] [--find | --hash | --frames] [--shared <game> <game>] [--reuse <from-version> <to-version> [--write [<file of C>...]]] [--check]';
// each console's way of finding a library in a game, for the consoles that have one
const FINDERS = { gba: './gba/libraries.mjs', nes: './nes/libraries.mjs', ps1: './ps1/libraries.mjs' };
const count = n => n.toLocaleString('en');
const plural = (n, word, words = `${word}s`) => `${count(n)} ${n === 1 ? word : words}`;
const inRepo = path => relative(REPO, path).split(sep).join('/');

// how many bytes a library's twin says its routine runs on for, `dp:run <bytes>` in the comment before it, or its own size
function runOf(f) {
  const text = readFileSync(f.file, 'utf8'), at = text.search(new RegExp(`^[^\\n/*;]*\\b${f.name}\\([^;]*\\)\\s*\\{`, 'm'));
  const before = at < 0 ? '' : text.slice(0, at).trimEnd(), open = before.endsWith('*/') ? before.lastIndexOf('/*') : before.length;
  return Number(/\bdp:run (\d+)/.exec(before.slice(open))?.[1] ?? f.size);
}

export async function run(args) {
  const check = args.includes('--check'), finding = args.includes('--find'), hashing = args.includes('--hash'), sharing = args.includes('--shared'), framing = args.includes('--frames'), reusing = args.includes('--reuse'), write = args.includes('--write');
  const rest = args.filter(arg => !['--check', '--find', '--hash', '--shared', '--frames', '--reuse', '--write'].includes(arg));
  for (const arg of rest) if (arg.startsWith('--')) throw new Error(`libraries has no ${arg}.\n${USAGE}`);
  if (reusing) {
    if (rest.length < 2 || (rest.length > 2 && !write)) throw new Error(`--reuse needs two versions, such as sonic-advance/c sonic-advance-2/c.\n${USAGE}`);
    return reuseTwins(rest[0], rest[1], { write, asked: rest.slice(2) });
  }
  if (write) throw new Error(`--write is for --reuse.\n${USAGE}`);
  if (sharing) {
    if (rest.length !== 2) throw new Error(`--shared needs two games.\n${USAGE}`);
    return shared(rest[0], rest[1]);
  }
  if ((finding || hashing) && rest.length !== 1) throw new Error(`${finding ? '--find' : '--hash'} needs a version, such as sonic-advance/c.\n${USAGE}`);
  if (framing) {
    if (rest.length !== 1) throw new Error(`--frames needs a version, such as sonic-advance/c.\n${USAGE}`);
    return framesIn(rest[0]);
  }
  if (finding) return findIn(rest[0]);
  if (hashing) return hashIn(rest[0]);
  if (rest.length > 1) throw new Error(USAGE);
  if (check) {
    const problems = checkLibraries();
    if (problems.length) throw new Error(problems.join('\n'));
    const ids = libraryIds(), taking = keptVersions().filter(version => existsSync(librariesFile(version)));
    console.log(`${plural(ids.length, 'shared library', 'shared libraries')} and the ${plural(taking.length, 'version')} that take${taking.length === 1 ? 's' : ''} them keep their rules.`);
    return 0;
  }
  if (rest.length) return showVersion(rest[0]);
  const consoles = sharedCode();
  if (!consoles.length) {
    console.log('The kit has no shared library yet (tools/README.md, Shared libraries).');
    return 0;
  }
  for (const each of consoles) {
    console.log(`${sharedText(each)}.`);
    for (const library of each.libraries) console.log(`  ${library.id}  ${count(library.proven)} of ${plural(library.functions, 'function')} proven, ${library.versions.length ? `taken by ${library.versions.join(', ')}` : 'taken by no version yet'}`);
  }
  return 0;
}

/** Where a library's function stands, best first: proven by the same bytes, by the same memory, written and not proven yet, not written yet. */
export const STATES = ['bytes', 'memory', 'written', 'unwritten'];

/**
 * Each console's shared code, for every console with a library, in kit/consoles.js's order: { id, name, libraries,
 * functions, bytes, proven, provenBytes, versions, games }, how many versions and games take its libraries, `libraries` each { id, functions, proven, bytes, provenBytes,
 * versions, cells }, `cells` each of its functions in library.json's order as { name, size, state }, one of STATES.
 * A function of a library is each one library.json lists, written or not, once however many variants have its file.
 * It's proven on a console when it has a proof that holds in at least one version on that console, of `versions`,
 * that takes it, as a library in kit/c/lib/ is built anew for each console. The original's side of a proof is the
 * copy's, which isn't here, so a proof counts by its twin's mark alone, as `proofs --check` counts it without one.
 */
export function sharedCode(versions = keptVersions()) {
  const libraries = libraryIds().map(id => readLibrary(id)).filter(library => library.twins);
  const best = new Map(), takenBy = new Map();
  const keyOf = (id, library, f) => `${id}\n${library.id}\n${f.file ? inRepo(f.file) : ''}\n${f.name}`;
  for (const version of versions) {
    if (!existsSync(librariesFile(version))) continue;
    const id = readOriginal(version).console, taken = versionLibraries(version, id);
    for (const each of taken) takenBy.set(`${id}\n${each.id}`, [...(takenBy.get(`${id}\n${each.id}`) ?? []), version]);
    if (!asksForProofs(version)) continue;
    const states = new Map(stateOf(version, { mark: null }).map(state => [state.address, state]));
    for (const each of taken) {
      for (const [name, address] of each.functions) {
        const f = each.library.functions.find(one => one.name === name && each.files.includes(one.file));
        const state = states.get(address);
        if (!f || !state?.kind || state.why) continue;
        const key = keyOf(id, each.library, f);
        if (!best.has(key) || STATES.indexOf(state.kind) < STATES.indexOf(best.get(key))) best.set(key, state.kind);
      }
    }
  }
  const consoles = [];
  for (const id of Object.keys(CONSOLES)) {
    const own = libraries.filter(library => library.consoles.includes(id));
    if (!own.length) continue;
    const listed = own.map(library => {
      const cells = library.functions.map(f => ({ name: f.name, size: f.size, state: best.get(keyOf(id, library, f)) ?? (f.file ? 'written' : 'unwritten') }));
      const proven = cells.filter(cell => cell.state === 'bytes' || cell.state === 'memory');
      return {
        id: library.id, functions: cells.length, proven: proven.length, bytes: cells.reduce((sum, cell) => sum + cell.size, 0),
        provenBytes: proven.reduce((sum, cell) => sum + cell.size, 0), versions: takenBy.get(`${id}\n${library.id}`) ?? [], cells,
      };
    });
    const sum = key => listed.reduce((total, library) => total + library[key], 0);
    const versions = new Set(listed.flatMap(library => library.versions));
    consoles.push({
      id, name: CONSOLES[id].name, libraries: listed, functions: sum('functions'), bytes: sum('bytes'), proven: sum('proven'), provenBytes: sum('provenBytes'),
      versions: versions.size, games: new Set([...versions].map(version => versionOf(version).game)).size,
    });
  }
  return consoles;
}

// a console's way of finding a library in a game, or an error that says it has none yet
async function finderOf(id) {
  if (!FINDERS[id]) throw new Error(`The tools find a shared library in a game on ${Object.keys(FINDERS).map(each => `the ${CONSOLES[each].name}`).join(' and ')}, and on no other console yet (docs/CONSOLES.md).`);
  return import(FINDERS[id]);
}

// Each routine of the tables of routines in assembly a version's libraries keep (library.json's "frames"), assembled and
// compared with the version's copy, where the version says each is.
async function framesIn(version) {
  const { original, rom } = await copyOf(version);
  if (original.console !== 'gba') throw new Error('A library\'s table of routines in assembly is read on the Game Boy Advance only.');
  const { assemble } = await import('./gba/thumb.mjs');
  const { versionTwins } = await import('./lib/twins.mjs');
  const { named, twins, libraries } = versionTwins(version);
  const CARTRIDGE = 0x08000000;
  let tables = 0, differ = 0;
  for (const { library, functions } of libraries) {
    if (!library.frames) continue;
    tables++;
    const made = assemble(readFileSync(library.frames, 'utf8'));
    const code = Buffer.from(made.sections['.text'].bytes);
    const routines = [...made.symbols].filter(([, symbol]) => symbol.function && symbol.section === '.text').sort((a, b) => a[1].at - b[1].at);
    const addressOf = name => functions.get(name) ?? named.get(name) ?? (twins.get(name)?.size === 1 ? [...twins.get(name)][0] : null);
    // where the copy has a place of the table: in the routine it's in, as far on from the routine's start
    const placeOf = at => {
      const owner = routines.filter(([, symbol]) => symbol.at <= at).at(-1);
      const start = owner ? addressOf(owner[0]) : null;
      return start === null ? null : (start & ~1) + at - owner[1].at;
    };
    for (const { at, kind, name, addend } of made.relocations) {
      const symbol = made.symbols.get(name);
      let target = symbol?.section === '.text' ? placeOf(symbol.at) : addressOf(name);
      if (target === null) continue;
      if (symbol?.function) target |= 1;
      target += addend;
      if (kind === 'word') code.writeUInt32LE(target >>> 0, at);
      else {
        const from = placeOf(at);
        if (from === null) continue;
        const jump = (target & ~1) - (from + 4);
        code.writeUInt16LE(0xF000 | ((jump >> 12) & 0x7FF), at);
        code.writeUInt16LE(0xF800 | ((jump >> 1) & 0x7FF), at + 2);
      }
    }
    const left = new Set(made.unassembled.flatMap(each => Array.from({ length: each.bytes }, (_, k) => each.at + k)));
    console.log(`${library.id}, ${inRepo(library.frames)}:`);
    for (const [name, symbol] of routines) {
      const address = addressOf(name), size = made.sizes.get(name);
      if (address === null || size === undefined) {
        console.log(`  ${name}: ${address === null ? `${version} gives it no address` : 'its table gives it no .size'}, so it isn't compared`);
        continue;
      }
      const from = (address & ~1) - CARTRIDGE;
      let first = -1, skipped = 0;
      for (let k = 0; k < size; k++) {
        if (left.has(symbol.at + k)) skipped++;
        else if (first < 0 && code[symbol.at + k] !== rom[from + k]) first = k;
      }
      const arm = skipped ? `, and ${plural(skipped, 'byte')} of ARM code the assembler leaves out` : '';
      if (first < 0) console.log(`  0x${hex(address & ~1)}  ${name}: the same, ${plural(size - skipped, 'byte')}${arm}`);
      else {
        differ++;
        const at = first & ~1;
        console.log(`  0x${hex(address & ~1)}  ${name}: differs from +0x${at.toString(16)}, the table's ${code.readUInt16LE(symbol.at + at).toString(16).padStart(4, '0')} and the copy's ${rom.readUInt16LE(from + at).toString(16).padStart(4, '0')}${arm}`);
      }
    }
  }
  if (!tables) console.log(`None of the libraries ${version} takes has a table of routines in assembly.`);
  else if (differ) console.log(`${plural(differ, 'routine')} of the tables differ${differ === 1 ? 's' : ''} from the copy: the copy's instructions are the original's, so the table is wrong there.`);
  return differ ? 1 : 0;
}

// a game's copy on this computer, checked, as the tools read it: its bytes, or a PlayStation's program, and what reads
// `size` of them at an address
async function copyOf(version) {
  const original = readOriginal(version), copy = copyWith(original.sha1);
  if (!copy) throw new Error(`This reads ${original.name}. Show the tools your copy first: npm run dp -- rom <file>.`);
  await prepareCopy(copy.path, original.console);
  const read = cartridgeOf(copy.path, original.console);
  return { original, rom: read.copy(), read };
}

/** A library.json's text, as the tools write it: each function on a line of its own, as proofs.json's are. */
export function formatLibrary(found) {
  const { functions = [], ...rest } = found;
  const head = JSON.stringify(rest, null, 2).replace(/\n}$/, '');
  return `${head}${Object.keys(rest).length ? ',' : ''}\n  "functions": [\n${functions.map(entry => `    ${JSON.stringify(entry)}`).join(',\n')}\n  ]\n}\n`;
}

// --find: each library of the version's console in its copy, written into its libraries.json
async function findIn(version) {
  const { original, rom } = await copyOf(version);
  if (writtenIn(versionOf(version).language) !== 'c') throw new Error(`A shared library is C: name a game's version in C, such as ${versionOf(version).game}/c.`);
  const finder = await finderOf(original.console), codeMap = readCodeMap(version);
  if (!codeMap) throw new Error(`games/${versionOf(version).game}/proof/ has no code map yet: npm run dp -- codemap ${versionOf(version).game} makes one.`);
  const file = librariesFile(version);
  const kept = existsSync(file) ? JSON.parse(readFileSync(file, 'utf8')) : { about: '', libraries: {} };
  const results = [];
  // a library of names alone, with no twin written yet, has nothing to find by
  for (const library of libraryIds().map(id => readLibrary(id)).filter(each => each.consoles.includes(original.console) && !namesOnly(each))) {
    const found = await finder.find({ library, rom, codeMap, version });
    const written = library.functions.filter(f => f.file && (found.variant === null || library.variants.get(found.variant).includes(f.file))).length;
    console.log(`${library.id}${found.variant ? `, variant ${found.variant}` : ''}: ${count(found.functions.size)} of ${plural(written, 'function')} found`);
    for (const [name, address] of [...found.functions].sort((a, b) => a[1] - b[1])) console.log(`  0x${hex(address)}  ${name}${found.unmatched?.has(name) ? ', placed by a call or its file\'s order: its instructions aren\'t the library\'s as built, and match says what differs' : ''}`);
    for (const { name, why } of found.missing) console.log(`  Not found   ${name}: ${why}`);
    for (const error of found.errors) console.log(`  Didn't build  ${error}`);
    for (const problem of found.problems) console.log(`  Doesn't agree  ${problem}`);
    if (found.functions.size) results.push({ library, found });
  }
  // a version's libraries.json gives each name once: a function of one library isn't another's value, as a call to it
  // finds it as that library's twin, and a value two libraries name is the first's
  const functionsOf = new Set(results.flatMap(({ found }) => [...found.functions.keys()])), given = new Set();
  for (const { library, found } of results) {
    const values = [...found.values].filter(([name]) => !functionsOf.has(name) && !given.has(name));
    for (const [name] of [...found.functions, ...values]) given.add(name);
    const at = [...found.functions, ...values].sort((a, b) => a[1] - b[1] || a[0].localeCompare(b[0])).map(([name, address]) => [name, hex(address)]);
    kept.libraries[library.id] = { ...(found.variant === null ? {} : { variant: found.variant }), at: Object.fromEntries(at) };
  }
  if (!results.length) {
    console.log(`No shared library of the ${CONSOLES[original.console].name}'s was found in ${original.name}, so ${inRepo(file)} is as it was.`);
    return 0;
  }
  kept.about = `Where ${original.name} has each shared library's functions and the values they name, as npm run dp -- libraries --find found them`;
  writeFileSync(file, `${JSON.stringify(kept, null, 2)}\n`);
  console.log(`Written: ${inRepo(file)}. Next: npm run dp -- match ${version} proves each function on your copy, and npm run dp -- twin ${version} those match can't.`);
  return 0;
}

// --hash: the short hash of each function the version proves by the same memory alone, into its library's library.json
async function hashIn(version) {
  const { original, read } = await copyOf(version);
  const finder = await finderOf(original.console);
  if (!asksForProofs(version)) throw new Error(`${version} keeps no proofs, and a short hash is written only of a function proven by the same memory.`);
  const states = new Map(stateOf(version, { mark: null }).map(state => [state.address, state]));
  const best = new Map(sharedCode().filter(each => each.id === original.console).flatMap(each => each.libraries.flatMap(library => library.cells.map(cell => [`${library.id}\n${cell.name}`, cell.state]))));
  let written = 0;
  for (const each of versionLibraries(version, original.console)) {
    const file = join(each.library.folder, LIBRARY), found = JSON.parse(readFileSync(file, 'utf8'));
    let changed = false;
    for (const [name, address] of each.functions) {
      const state = states.get(address), entry = found.functions.find(([own, , path]) => own === name && path && each.files.includes(join(each.library.folder, path)));
      if (!entry || state?.kind !== 'memory' || state.why || best.get(`${each.id}\n${name}`) === 'bytes') continue;
      const hash = finder.shortHash(read(address, entry[1]));
      if (entry[3] === hash) continue;
      entry[3] = hash;
      changed = true;
      written++;
      console.log(`  ${each.id}  ${name}: ${hash}`);
    }
    if (changed) writeFileSync(file, formatLibrary(found));
  }
  console.log(written ? `${plural(written, 'short hash', 'short hashes')} written, of functions ${version} proves by the same memory and no version by the same bytes.` : `No function ${version} takes from a library is proven by the same memory alone without a short hash already.`);
  return 0;
}

function leadingCommentBefore(source, start) {
  const before = source.slice(0, start).trimEnd();
  if (!before.endsWith('*/')) return '';
  const open = before.lastIndexOf('/*');
  return open < 0 ? '' : before.slice(open);
}

// --reuse: copy unique proven twins whose masked bytes match unproven functions in another game on the same console
async function reuseTwins(fromVersion, toVersion, { write = false, asked = [] } = {}) {
  if (writtenIn(versionOf(fromVersion).language) !== 'c' || writtenIn(versionOf(toVersion).language) !== 'c') {
    throw new Error('--reuse compares versions in C, such as sonic-advance/c sonic-advance-2/c.');
  }
  const from = await copyOf(fromVersion);
  const to = await copyOf(toVersion);
  if (from.original.console !== to.original.console) {
    throw new Error(`${fromVersion} and ${toVersion} are on two consoles, and twins are reused on the same console.`);
  }
  const fromCodeMap = readCodeMap(fromVersion), toCodeMap = readCodeMap(toVersion);
  if (!fromCodeMap || !toCodeMap) throw new Error(`Both ${fromVersion} and ${toVersion} need proof/code-map.json first.`);
  if (!asksForProofs(fromVersion)) throw new Error(`${fromVersion} keeps no proofs to reuse.`);
  const finder = await finderOf(from.original.console);
  const fromStates = stateOf(fromVersion, { codeMap: fromCodeMap });
  const fromTwins = versionTwins(fromVersion);
  if (from.original.console === 'gba') {
    return reuseFiles({ fromVersion, toVersion, write, asked, twins: fromTwins, states: fromStates, shortHash: finder.shortHash, from: { functions: fromCodeMap.functions, read: from.read }, to: { functions: toCodeMap.functions, read: to.read } });
  }
  if (asked.length) throw new Error(`--reuse takes files by name only on the Game Boy Advance.\n${USAGE}`);
  const toTwins = versionTwins(toVersion);
  const existingNames = new Set(toTwins.definedIn.keys());
  const existingToKeys = new Set();
  if (asksForProofs(toVersion)) {
    for (const st of stateOf(toVersion, { codeMap: toCodeMap })) {
      if (st.twin || st.kind) existingToKeys.add(st.key);
    }
  }
  const fileTextCache = new Map();
  const readCached = path => {
    if (!fileTextCache.has(path)) fileTextCache.set(path, readFileSync(path, 'utf8'));
    return fileTextCache.get(path);
  };
  const provenTwins = new Map();
  for (const st of fromStates) {
    if (!st.kind || st.why || !st.twin) continue;
    if (existingNames.has(st.twin.name)) continue;
    const srcPath = fromTwins.definedIn.get(st.twin.name);
    if (!srcPath || !existsSync(srcPath)) continue;
    const srcText = readCached(srcPath);
    const span = extractFunctionSpan(srcText, st.twin.name);
    if (!span) continue;
    provenTwins.set(st.key, {
      name: st.twin.name,
      kind: st.kind,
      code: span.text,
      comment: leadingCommentBefore(srcText, span.start),
    });
  }
  const found = findReusableTwins({
    console: from.original.console,
    fromFunctions: fromCodeMap.functions,
    toFunctions: toCodeMap.functions,
    fromRead: from.read,
    toRead: to.read,
    shortHash: finder.shortHash,
    provenTwins,
    existingToTwins: existingToKeys,
    fromAddresses: fromTwins.named,
    toAddresses: toTwins.named,
  });
  const header = [
    `/* Reused proven twins matched by masked bytes from ${fromVersion} into ${toVersion}.`,
    ' * Verify every function on the target game copy with `match` or `twin` before claiming it proven.',
    ' */',
    '',
  ].join('\n');
  const cText = header + found.matched.map(item => item.code).join('\n\n') + (found.matched.length ? '\n' : '');
  const outDir = join(LOCAL, 'reuse', ...toVersion.split('/'));
  mkdirSync(outDir, { recursive: true });
  writeFileSync(join(outDir, 'reused.c'), cText);
  writeFileSync(join(outDir, 'addresses.json'), `${JSON.stringify({ about: `Literal-pool addresses mapped from ${fromVersion} to ${toVersion}`, addresses: found.discoveredAddresses }, null, 2)}\n`);
  console.log(`Matched ${plural(found.matched.length, 'unique function')} (${count(found.totalBytes)} bytes) from ${fromVersion} to ${toVersion}, skipped ${count(found.skippedAmbiguous)} ambiguous match${found.skippedAmbiguous === 1 ? '' : 'es'}.`);
  console.log(`Discovered ${plural(Object.keys(found.discoveredAddresses).length, 'address', 'addresses')}${found.conflictedAddresses.length ? `, skipped ${count(found.conflictedAddresses.length)} conflicting` : ''}.`);
  console.log(`Written: ${inRepo(join(outDir, 'reused.c'))} and ${inRepo(join(outDir, 'addresses.json'))}.`);
  if (write && found.matched.length) {
    const fromGame = versionOf(fromVersion).game.replace(/[^a-z0-9]+/gi, '_');
    const targetFile = join(gameFolder(toVersion), 'src', `reused_${fromGame}.c`);
    mkdirSync(join(gameFolder(toVersion), 'src'), { recursive: true });
    writeFileSync(targetFile, cText);
    if (Object.keys(found.discoveredAddresses).length) {
      // the names go in the new file's own piece, but those the version gives an address already
      const proof = `games/${toVersion}/proof`, names = keptNames(HERE, proof), piece = pieceOf(`src/reused_${fromGame}.c`);
      for (const [name, address] of Object.entries(found.discoveredAddresses)) if (!names.has(name)) names.set(name, { address, piece });
      writeKept(REPO, HERE, proof, ADDRESSES, nameFiles(proof, names, aboutNames(HERE, proof)));
    }
    console.log(`Applied to ${inRepo(targetFile)}. Next: run npm run dp -- match ${toVersion} ${inRepo(targetFile)} (or twin for unmatched functions).`);
  }
  return 0;
}

// --reuse on the Game Boy Advance: the files of C of one game whose functions another has too, each taken whole with its
// headers and every address changed for the other game's (lib/reuse-files.mjs, #3077)
const SHARED_ENOUGH = 1 / 4;
function reuseFiles({ fromVersion, toVersion, write, asked, twins, states, shortHash, from, to }) {
  const pairs = pairGames({ from, to, shortHash });
  const sizes = new Map(from.functions.map(f => [f.address, f.size]));
  const proven = new Set(states.filter(st => st.kind && !st.why && st.twin).map(st => st.twin.name));
  const sourceFolder = join(gameFolder(fromVersion), 'src'), targetFolder = join(gameFolder(toVersion), 'src');
  const ready = versionTwins(toVersion), writtenThere = new Set([...ready.twins.values()].flatMap(all => [...all]));
  const files = [];
  for (const [file, defined] of twins.twinsOf) {
    if (!file.startsWith(sourceFolder + sep)) continue;
    // a twin of a function the code map has in pieces is the twin of every piece, and shared only with all of them
    const own = defined.filter(twin => twin.address !== null && sizes.has(twin.address) && proven.has(twin.name)).map(twin => {
      const last = twin.through ?? twin.address;
      return { ...twin, size: last - twin.address + sizes.get(last), pieces: from.functions.filter(f => f.address >= twin.address && f.address <= last).map(f => f.address) };
    });
    const here = own.filter(twin => isShared(twin, pairs) && !writtenThere.has(pairs.functions.get(twin.address)));
    if (!here.length) continue;
    const bytes = list => list.reduce((sum, twin) => sum + twin.size, 0);
    files.push({ file, helpers: defined.filter(twin => twin.address === null).map(twin => twin.name), name: relative(sourceFolder, file).split(sep).join('/'), own, here, bytes: bytes(here), of: bytes(own) });
  }
  files.sort((x, y) => y.bytes / y.of - x.bytes / x.of || y.bytes - x.bytes);
  for (const name of asked) if (!files.some(each => each.name === basename(name))) throw new Error(`${fromVersion} has no ${basename(name)} with a function ${toVersion} still needs.`);
  const chosen = files.filter(each => (asked.length ? asked.some(name => basename(name) === each.name) : each.bytes / each.of >= SHARED_ENOUGH || each.here.length / each.own.length > 1 / 2));
  const sum = (list, of) => list.reduce((total, each) => total + of(each), 0);
  for (const each of chosen) console.log(`  ${each.name}: ${each.here.length} of its ${plural(each.own.length, 'function')}, ${count(each.bytes)} of ${count(each.of)} bytes`);
  const rest = files.filter(each => !chosen.includes(each));
  console.log(`${plural(sum(chosen, each => each.here.length), 'function')}, ${count(sum(chosen, each => each.bytes))} bytes, of ${fromVersion}'s have the same code in ${toVersion}, in ${plural(chosen.length, 'file')}.${rest.length ? ` ${plural(rest.length, 'other file')} with less than a quarter in common, ${plural(sum(rest, each => each.here.length), 'function')}, mostly a few lines alike by chance: name one after --write to take it.` : ''}`);
  if (!write) {
    console.log(`Nothing is written without --write. With it, each comes over with its headers and this game's addresses, and ${toVersion} then proves each function on its own copy.`);
    return 0;
  }

  const outDir = join(LOCAL, 'reuse', ...toVersion.split('/'));
  const where = address => pairs.functions.get(address) ?? pairs.calls.get(address) ?? pairs.values.get(address);
  const moved = new Map(), skipped = [], unknown = new Map(), given = new Map(twins.named);
  for (const [name, all] of twins.twins) if (all.size === 1) given.set(name, [...all][0]);
  for (const each of chosen) {
    if (existsSync(join(targetFolder, each.name))) {
      skipped.push(each.name);
      continue;
    }
    const made = moveFile({ source: readFileSync(each.file, 'utf8'), twins: each.own, helpers: each.helpers, pairs, given });
    moved.set(each.name, made.text);
    if (made.unknown.length) unknown.set(each.name, made.unknown);
    if (made.left.length) {
      mkdirSync(outDir, { recursive: true });
      writeFileSync(join(outDir, each.name), `// What ${fromVersion}'s ${each.name} has that ${toVersion}'s code has another way: a start for its own\n${made.left.map(twin => `\n${twin.text}\n`).join('')}`);
    }
  }
  // the headers they include, and those include, that the version hasn't got
  const headers = new Map(), looked = [...moved.values()];
  while (looked.length) {
    for (const [, name] of looked.pop().matchAll(/^\s*#include "([^"]+)"/gm)) {
      const file = join(sourceFolder, name);
      if (headers.has(name) || !existsSync(file)) continue;
      const missing = new Set(), text = moveLabels(readFileSync(file, 'utf8'), where, missing, given);
      headers.set(name, existsSync(join(targetFolder, name)) ? null : text);
      looked.push(text);
      if (missing.size && headers.get(name) !== null) unknown.set(name, [...missing]);
    }
  }
  mkdirSync(targetFolder, { recursive: true });
  for (const [name, text] of [...moved, ...headers]) if (text !== null) writeFileSync(join(targetFolder, name), text);

  // the names each file needs the address of, a value's and a function's nobody has written here yet, in its own piece
  const proof = `games/${toVersion}/proof`, names = keptNames(HERE, proof), now = versionTwins(toVersion), unplaced = new Map();
  for (const [file, text] of moved) {
    for (const name of new Set(text.replace(/\/\*[\s\S]*?\*\/|\/\/.*|"[^"\n]*"/g, ' ').match(/\b[A-Za-z_]\w*\b/g))) {
      if (!given.has(name) || names.has(name) || now.named.has(name) || now.definedIn.has(name)) continue;
      const address = where(given.get(name)) ?? (where(given.get(name) | 1) ?? 0) - 1;
      if (address >= 0) names.set(name, { address: hex(address), piece: pieceOf(`src/${file}`) });
      else unplaced.set(name, [...unplaced.get(name) ?? [], file]);
    }
  }
  writeKept(REPO, HERE, proof, ADDRESSES, nameFiles(proof, names, aboutNames(HERE, proof)));
  console.log(`Written: ${plural(moved.size, 'file')} of C and ${plural([...headers.values()].filter(text => text !== null).length, 'header')} in games/${toVersion}/src/, and the names they need in ${proof}/addresses/. What those files have that this game has another way is in ${inRepo(outDir)}/.`);
  if (skipped.length) console.log(`Left as they are, as the version has a file of the name: ${skipped.join(', ')}.`);
  if (unplaced.size) console.log(`Names with no address found in this copy, to give by hand: ${[...unplaced].map(([name, at]) => `${name} (${at.join(', ')})`).join(', ')}.`);
  if (unknown.size) console.log(`Addresses and labels still the other game's:\n${[...unknown].map(([name, all]) => `  ${name}: ${all.join(', ')}`).join('\n')}`);
  console.log(`Next: npm run dp -- match ${toVersion}, then npm run dp -- twin ${toVersion} on each match can't prove.`);
  return 0;
}

// --shared: the functions two games share, with every address masked
async function shared(first, second) {
  const games = [];
  for (const game of [first, second]) games.push({ game, ...await copyOf(game), codeMap: readCodeMap(game) });
  if (games[0].original.console !== games[1].original.console) throw new Error(`${first} and ${second} are on two consoles, and a library is one console's.`);
  for (const { game, codeMap } of games) if (!codeMap) throw new Error(`games/${versionOf(game).game}/proof/ has no code map yet.`);
  const finder = await finderOf(games[0].original.console);
  const hashes = ({ codeMap, read }) => {
    const out = new Map();
    for (const f of codeMap.functions.filter(each => !each.bytes)) {
      const bytes = read(f.address, f.size);
      if (bytes.length !== f.size) continue;
      const key = `${f.size}\n${finder.shortHash(bytes)}`;
      if (!out.has(key)) out.set(key, []);
      out.get(key).push(f);
    }
    return out;
  };
  const [a, b] = games.map(hashes);
  const pairs = [];
  for (const [key, ours] of a) if (b.has(key)) pairs.push([ours, b.get(key)]);
  pairs.sort((x, y) => x[0][0].address - y[0][0].address);
  for (const [ours, theirs] of pairs) console.log(`  ${ours.map(f => `0x${hex(f.address)}`).join(' ')}  ${theirs.map(f => `0x${hex(f.address)}`).join(' ')}  ${count(ours[0].size)} bytes`);
  const bytes = pairs.reduce((sum, [ours]) => sum + ours[0].size, 0);
  console.log(`${plural(pairs.length, 'function')} of ${first} ${pairs.length === 1 ? 'is' : 'are'} in ${second} too, with every address masked, ${count(bytes)} bytes: each line is where ${first} has it, then where ${second} does, and its size.`);
  return 0;
}

// one version's libraries, and where each of their functions stands
function showVersion(version) {
  const original = readOriginal(version);
  if (!existsSync(librariesFile(version))) {
    console.log(`${version} takes no shared library: its proof/libraries.json would say which (tools/README.md, Shared libraries).`);
    return 0;
  }
  const taken = versionLibraries(version, original.console);
  const states = asksForProofs(version) ? new Map(stateOf(version, { mark: null }).map(state => [state.address, state])) : null;
  for (const each of taken) {
    console.log(`${each.id}${each.variant ? `, variant ${each.variant}` : ''}: ${plural(each.functions.size, 'function')} in this copy, of the ${count(each.library.functions.filter(f => each.files.includes(f.file)).length)} it has`);
    for (const [name, address] of [...each.functions].sort((a, b) => a[1] - b[1])) {
      const state = states?.get(address);
      console.log(`  0x${hex(address)}  ${name}: ${!states ? 'its proofs aren\'t kept: the version is made a part at a time' : state ? stateText(state) : 'no function of the code map starts here'}`);
    }
  }
  return 0;
}

/** Every rule a library or a version's libraries.json breaks, as sentences, or none. */
export function checkLibraries(versions = keptVersions()) {
  const problems = [], libraries = [];
  for (const id of libraryIds()) {
    try {
      libraries.push(readLibrary(id));
    } catch (error) {
      problems.push(error.message);
    }
  }
  // the names of a library's files, which no other file a game of its console is built with may have, as the kit's
  // folders and every library's are all on its include path: the kit's own files first, then each library's
  const places = new Map(), kits = new Set();
  const place = (id, name, where) => {
    const key = `${id}\n${name}`;
    if (places.has(key) && places.get(key) !== where) problems.push(`${where} has the name of ${places.get(key)}, and both can be built into one game on the ${CONSOLES[id].name}: give the library's file a name of its own.`);
    else places.set(key, where);
  };
  for (const id of new Set(libraries.flatMap(library => library.consoles))) {
    for (const folder of cKit(id).folders) for (const name of existsSync(folder) ? readdirSync(folder) : []) if (/\.[ch]$/.test(name) && !kits.has(`${id}\n${name}`)) {
      kits.add(`${id}\n${name}`);
      places.set(`${id}\n${name}`, inRepo(join(folder, name)));
    }
  }
  for (const library of libraries) {
    const notice = join(library.folder, 'NOTICE.md');
    if (!existsSync(notice) || !readFileSync(notice, 'utf8').trim()) problems.push(`${inRepo(notice)} isn't there: each library has a notice that names each source its twins were written from, by repository and commit, or says it was written from nothing but the console's own code.`);
    const listed = new Map(library.functions.filter(f => f.file).map(f => [`${f.file}\n${f.name}`, f]));
    for (const id of library.consoles) for (const name of readdirSync(library.folder).filter(each => /\.[ch]$/.test(each))) place(id, name, inRepo(join(library.folder, name)));
    // what is the console's own work names the console's own places, and has no twins
    if (!library.twins) continue;
    for (const file of [...library.files, ...readdirSync(library.folder).filter(name => name.endsWith('.h')).map(name => join(library.folder, name)), ...(library.frames ? [library.frames] : [])]) {
      const text = readFileSync(file, 'utf8');
      // a library names no address of any game: where its copy has each thing is the version's to say
      text.split('\n').forEach((line, i) => {
        // each of its consoles' ways of naming an address, once each: the Game Boy Advance's for a console with none of its own
        const ways = [...new Map(library.consoles.map(id => namesOf(id)).map(way => [way.pattern, way])).values()];
        const named = [...new Set(ways.flatMap(({ pattern, bases, address }) => [...line.matchAll(pattern)].filter(([, , digits]) => !bases.has(address(digits))).map(([name]) => name)))];
        if (library.consoles.includes('nes')) named.push(...nesNames(line, 32).map(([name]) => name));
        if (named.length) problems.push(`${inRepo(file)}:${i + 1} names ${named.join(', ')}, an address of a game: a library names none, and each version gives its own in its proof/libraries.json.`);
      });
      if (!file.endsWith('.c')) continue;
      for (const twin of twinsIn(text, [], new Map())) {
        if (!listed.has(`${file}\n${twin.name}`)) problems.push(`${inRepo(file)}:${twin.line} defines ${twin.name}, which ${inRepo(join(library.folder, 'library.json'))} doesn't list: every function of a library is a twin, with the size of the original's.`);
        listed.delete(`${file}\n${twin.name}`);
      }
    }
    for (const f of listed.values()) problems.push(`${inRepo(join(library.folder, 'library.json'))} lists ${f.name} in ${basename(f.file)}, which doesn't define it, or defines it static.`);
  }
  // a short hash is kept only of a function no compiler rebuilds, which no version proves by the same bytes
  for (const each of problems.length ? [] : sharedCode(versions)) {
    for (const library of each.libraries) {
      const hashed = new Set(libraries.find(one => one.id === library.id).functions.filter(f => f.hash).map(f => f.name));
      for (const cell of library.cells) if (hashed.has(cell.name) && cell.state === 'bytes') problems.push(`${library.id}'s ${cell.name} has a short hash in its library.json, and a version proves it by the same bytes: a hash is kept only of a function no compiler rebuilds, so take it out.`);
    }
  }
  for (const version of versions) {
    if (!existsSync(librariesFile(version))) continue;
    const where = inRepo(librariesFile(version));
    if (writtenIn(versionOf(version).language) !== 'c') {
      problems.push(`${where}: a shared library is C, and ${version} isn't a version in C.`);
      continue;
    }
    let taken;
    try {
      taken = versionLibraries(version, readOriginal(version).console);
    } catch (error) {
      problems.push(error.message);
      continue;
    }
    const codeMap = readCodeMap(version);
    const sizes = new Map((codeMap?.functions ?? []).filter(inBootProgram).map(f => [f.address, f.size]));
    for (const each of taken) {
      for (const [name, address] of each.functions) {
        const f = each.library.functions.find(one => one.name === name && each.files.includes(one.file));
        if (!sizes.has(address)) problems.push(`${where} gives ${each.id}'s ${name} 0x${hex(address)}, where the code map has no function starting.`);
        // a routine whose twin says its run, as one code map holds in pieces another can hold whole (#3077)
        else if (sizes.get(address) !== f.size && !(sizes.get(address) > f.size && sizes.get(address) <= runOf(f))) problems.push(`${where} gives ${each.id}'s ${name} 0x${hex(address)}, where the code map's function is ${count(sizes.get(address))} bytes, and the library's is ${count(f.size)}: it isn't the library's function, or another variant's.`);
      }
    }
  }
  return problems;
}

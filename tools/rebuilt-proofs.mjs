// npm run test:rebuilt-proofs [-- <version>...]: builds every function kept as proven by the same bytes again, with the
// compiler its console's games were built with, and compares it with the mark proofs.json keeps of the original's
// (#2751). It needs nobody's copy of a game, so Check runs it on GitHub for each pull request that can change one.
//
// proofs --check looks at a twin's text and its headers, which say nothing of the addresses it's built with, nor of a
// call the compiler writes by itself, as its own division is: #2749 put one address right in addresses.json, and a
// function that called it by mistake was no longer the original's with every check passing.
//
// The Game Boy Advance only: on the PlayStation, the PlayStation 2 and the Nintendo 64, match reads where some places
// are from the original's own instructions, which a computer with no copy hasn't got. It changes no file of the
// repository, and says nothing of the original but the address of each function that comes out different.

import { spawnSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, symlinkSync, writeFileSync } from 'node:fs';
import { join, dirname, relative, resolve, sep } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { LOCAL, REPO, gameFolder } from './lib/paths.mjs';
import { hardwareJobs } from './lib/at-once.mjs';
import { functionKey, hex, inBootProgram, namedByAddress, keptVersions, readCodeMap, readOriginal } from './lib/proof-files.mjs';
import { asksForProofs, markOf, readProofs } from './lib/proofs.mjs';
import { versionTwins } from './lib/twins.mjs';
import { withBuildTools } from './gba/build.mjs';
import { buildCompilers, isCompilerBuilt } from './gba/agbcc.mjs';
import { addressFinder, compilerAt, filesIn, matchFile, readCompiler, runIn, throughOf, withLibraries } from './gba/match.mjs';
import { versionOf } from '../src/lib/languages.mjs';

/**
 * Which proofs by the same bytes don't come out of the build any more, as [{ key, name, why }].
 * @param {Map<string, { kind: string, original: string }>} kept the version's proofs, as readProofs gives them
 * @param {{ name: string, address: number, made: Buffer, missing: string[], run?: { address: number, size: number }[] | null }[]} built
 *   each twin as matchFile built it
 * @param {(address: number) => number | null} sizeOf how long the code map says the function at an address is
 * @param {(address: number) => string} [keyOf] the key its proof is kept by, which for a function of a program the game
 *   unpacks into its work memory is its address and first bytes (lib/proof-files.mjs, namedByAddress)
 */
export function notTheSame(kept, built, sizeOf, keyOf = hex) {
  const found = new Map();
  for (const f of built) {
    // a twin of a run is the twin of each function of it
    for (const { address, size } of f.run ?? [{ address: f.address, size: sizeOf(f.address) }]) {
      const key = keyOf(address), line = kept.get(key);
      if (line?.kind !== 'bytes' || size === null || found.get(key)?.same) continue;
      // the mark is of the function as long as the code map has it, with the zeros that line up the one after it
      const bytes = Buffer.alloc(size), from = address - f.address;
      f.made.copy(bytes, 0, from, from + size);
      const same = !f.missing.length && markOf(bytes) === line.original;
      found.set(key, { name: f.name, same, why: f.missing.length ? `has no address for ${f.missing.join(', ')}` : 'comes out as other bytes' });
    }
  }
  return [...kept].filter(([key, line]) => line.kind === 'bytes' && !found.get(key)?.same)
    .map(([key]) => ({ key, name: found.get(key)?.name ?? null, why: found.get(key)?.why ?? 'was built by no file' }));
}

async function rebuildWithMarks(version) {
  const original = readOriginal(version), codeMap = readCodeMap(version), compiler = readCompiler(original, 'original.json');
  const kept = readProofs(version).functions;
  const sizes = new Map(namedByAddress(codeMap).map(f => [f.address, f.size])), sizeOf = address => sizes.get(address) ?? null;
  const keys = new Map(namedByAddress(codeMap).map(f => [f.address, f.key])), keyOf = address => keys.get(address) ?? hex(address);
  const { folder, shifts, files, twinsOf, twins, named, libraries, givenOf } = versionTwins(version, null);
  const libraryOf = new Map(libraries.flatMap(({ library, files: its }) => its.map(file => [file, library])));
  const addressOf = addressFinder({ named, twins, shifts, startsFunction: address => sizes.has(address) });
  const jobs = files.flatMap(file => {
    const library = libraryOf.get(file) ?? null;
    if (library) {
      const given = library.compilers[original.console];
      return given ? [{ file, library, compiler: readCompiler({ compiler: given }, 'library.json') }] : [];
    }
    // as match does: a file is built the way the code its twins are of was
    return [{ file, library, compiler: compilerAt(compiler, twinsOf.get(file).find(twin => twin.address !== null)?.address ?? -1) }];
  });
  const needed = [...new Set(jobs.map(job => job.compiler.name))].filter(name => !isCompilerBuilt(name));
  if (needed.length) withBuildTools(console.log, tools => buildCompilers(needed, console.log, tools));

  const trees = new Map(), built = [], errors = [], queue = [...jobs];
  const treeFor = root => trees.get(root) ?? trees.set(root, filesIn(root)).get(root);
  const one = async ({ file, library, compiler: way }) => {
    const root = library?.folder ?? folder;
    const own = { files: treeFor(root), includes: library ? [root] : [dirname(file), join(folder, 'src')] };
    // as match does: a file that takes a shared library a second time includes the library's C
    const again = !library && twinsOf.get(file).some(twin => twin.renames);
    const from = again ? withLibraries(root, own, libraries.map(each => ({ folder: each.library.folder, files: treeFor(each.library.folder) }))) : own;
    const result = await matchFile({
      file, root, ...from, compiler: way, shifts, addressOf, given: givenOf(file),
      work: join(LOCAL, 'rebuilt', version, library ? join('lib', library.id) : '', relative(root, file).replace(/\.c$/, '')),
      // nothing of the original is here to compare with but the marks
      original: (_, bytes) => ({ bytes: Buffer.alloc(bytes) }), sizeOf,
      runOf: (address, through) => runIn(namedByAddress(codeMap), address, through, codeMap.copies),
      runEnd: (address, runBytes) => throughOf({ address, runBytes }, namedByAddress(codeMap)),
    });
    if (result.error) errors.push(`${relative(REPO, file).split(sep).join('/')} didn't build: ${result.error.split('\n')[0]}`);
    else built.push(...result.functions.filter(f => f.address !== null && !f.elsewhere));
  };
  await Promise.all(Array.from({ length: hardwareJobs({ wanted: jobs.length, max: 8, bytesEach: 150 * 1024 * 1024 }) }, async () => {
    while (queue.length) await one(queue.shift());
  }));
  const bytesOriginal = {};
  for (const f of built) {
    if (f.missing.length) continue;
    for (const { address, size } of f.run ?? [{ address: f.address, size: sizeOf(f.address) }]) {
      if (size === null) continue;
      const bytes = Buffer.alloc(size), from = address - f.address;
      f.made.copy(bytes, 0, from, from + size);
      bytesOriginal[keyOf(address)] = markOf(bytes);
    }
  }
  return { count: [...kept.values()].filter(line => line.kind === 'bytes').length, wrong: notTheSame(kept, built, sizeOf, keyOf), errors, bytesOriginal };
}

/** Builds a Game Boy Advance version's files again: { count, wrong, errors }, how many proofs by the same bytes it
 *  keeps, the ones that aren't any more, as notTheSame gives them, and what the compiler said of a file it couldn't build. */
export async function rebuild(version) {
  const { count, wrong, errors } = await rebuildWithMarks(version);
  return { count, wrong, errors };
}

const loadRepoModule = (...parts) => import(pathToFileURL(join(REPO, ...parts)).href);

async function buildRelocs(version, out) {
  const cMod = await loadRepoModule('tools', 'lib', 'c.mjs');
  const folder = gameFolder(version);
  const parts = await cMod.partsOf(folder);
  const table = parts.twins?.codeOf ? cMod.TWIN_FINDER : null;
  await cMod.buildWasm(parts.sources, out, {
    ...parts.kit,
    folders: [...parts.all, join(folder, 'src')],
    flags: parts.flags,
    addressOf: parts.twins?.addressOf ?? null,
    codeOf: parts.twins?.codeOf ?? null,
    cacheKey: parts.twins?.cacheKey,
    table: parts.twins?.table ?? null,
    as: 'relocs',
  });
  return { parts, table };
}

async function computeBuiltMarks(version, { withBytesOriginal = true } = {}) {
  const original = readOriginal(version), codeMap = readCodeMap(version);
  const built = {};
  let bytesOriginal = {};
  if (!['nes', 'gb', 'gbc'].includes(original.console)) {
    const wasmMod = await loadRepoModule('tools', 'lib', 'wasm-functions.mjs');
    const relocsPath = join(LOCAL, 'tmp', `relocs-${process.pid}.wasm`);
    mkdirSync(dirname(relocsPath), { recursive: true });
    try {
      const { parts, table } = await buildRelocs(version, relocsPath);
      const wasmBytes = readFileSync(relocsPath);
      const fnMarks = wasmMod.twinBuiltMarks(wasmBytes, {
        addressOf: parts.twins?.addressOf ?? (() => null),
        codeOf: parts.twins?.codeOf ?? (() => null),
        table,
      });
      const byAddress = namedByAddress(codeMap);
      const keyAt = new Map([
        ...byAddress.map(f => [f.address, f.key]),
        ...codeMap.functions.filter(f => !f.bytes && !inBootProgram(f)).map(f => [f.key, f.key]),
      ]);
      const { twinsOf } = versionTwins(version);
      if (codeMap.console === 'snes') {
        const snesCart = await loadRepoModule('tools', 'snes', 'cartridge.mjs');
        const map = snesCart.mapOf(snesCart.cartOfLayout(codeMap.layout));
        for (const list of twinsOf.values()) {
          for (const twin of list) {
            const fnHash = fnMarks.get(twin.name);
            if (!fnHash || twin.address === null) continue;
            const { what, at } = snesCart.placeIn(map, twin.address);
            const key = what === snesCart.ROM ? keyAt.get(at) : undefined;
            if (key !== undefined && !Object.hasOwn(built, key)) built[key] = markOf(`${twin.code}\n${fnHash}`);
          }
        }
      } else {
        for (const list of twinsOf.values()) {
          for (const twin of list) {
            const fnHash = fnMarks.get(twin.name);
            if (!fnHash) continue;
            if (twin.keyed) {
              const key = keyAt.get(functionKey(twin.keyed));
              if (key !== undefined && !Object.hasOwn(built, key)) built[key] = markOf(fnHash);
            }
            if (twin.address === null) continue;
            const more = twin.registers ? `${twin.registers.text}\n` : '';
            const stamped = markOf(`${more}${fnHash}`);
            const firstKey = keyAt.get(twin.address);
            if (firstKey !== undefined && !Object.hasOwn(built, firstKey)) built[firstKey] = stamped;
            const through = throughOf(twin, byAddress);
            if (through) {
              for (const f of runIn(byAddress, twin.address, through, codeMap.copies) ?? []) {
                if (!Object.hasOwn(built, f.key)) built[f.key] = stamped;
              }
            }
          }
        }
      }
    } finally {
      rmSync(relocsPath, { force: true });
    }
  }
  if (withBytesOriginal && original.console === 'gba') {
    const res = await rebuildWithMarks(version);
    bytesOriginal = res.bytesOriginal;
  }
  return { built, bytesOriginal };
}

function withCommitTree(version, commit, fn) {
  const { game } = versionOf(version);
  const tmp = join(LOCAL, 'tmp', `tree-${process.pid}-${Date.now()}`);
  mkdirSync(tmp, { recursive: true });
  try {
    const archived = spawnSync('git', ['archive', commit, '--', `games/${game}`, 'kit'], { cwd: REPO, maxBuffer: 2 ** 28 });
    if (archived.status !== 0) throw new Error(`git archive failed for ${commit}: ${archived.stderr?.toString('utf8') ?? ''}`);
    const untar = spawnSync('tar', ['-x', '-C', tmp], { input: archived.stdout, maxBuffer: 2 ** 28 });
    if (untar.status !== 0) throw new Error(`tar extract failed for ${commit}: ${untar.stderr?.toString('utf8') ?? ''}`);
    cpSync(join(REPO, 'package.json'), join(tmp, 'package.json'));
    cpSync(join(REPO, 'src'), join(tmp, 'src'), { recursive: true });
    cpSync(join(REPO, 'tools'), join(tmp, 'tools'), {
      recursive: true,
      filter: src => relative(join(REPO, 'tools'), src).split(sep)[0] !== 'test',
    });
    symlinkSync(join(REPO, 'node_modules'), join(tmp, 'node_modules'));
    mkdirSync(join(tmp, '.dreamports', 'c'), { recursive: true });
    mkdirSync(join(tmp, '.dreamports', 'tmp'), { recursive: true });
    for (const rel of [['c', 'objects'], ['c', 'modules'], ['agbcc']]) {
      const from = join(LOCAL, ...rel), to = join(tmp, '.dreamports', ...rel);
      if (existsSync(from)) symlinkSync(from, to);
    }
    return fn(tmp);
  } finally {
    rmSync(tmp, { recursive: true, force: true });
  }
}

async function writeRelocsWithMeta(version, wasmOut, metaOut) {
  const { parts, table } = await buildRelocs(version, wasmOut);
  const addrMod = await loadRepoModule('tools', 'lib', 'wasm-addresses.mjs');
  const bytes = Uint8Array.from(readFileSync(wasmOut));
  const sections = addrMod.sectionsOf(bytes);
  const { imported } = addrMod.importsAndExports(bytes, sections);
  const symbols = addrMod.symbolsOf(bytes, sections, imported);
  const addresses = [], codes = [];
  const addressOf = parts.twins?.addressOf ?? (() => null);
  const codeOf = parts.twins?.codeOf ?? (() => null);
  const seen = new Set();
  for (const sym of symbols) {
    if (!sym.name || seen.has(sym.name)) continue;
    seen.add(sym.name);
    const addr = addressOf(sym.name);
    if (addr !== null) addresses.push([sym.name, addr]);
    const code = codeOf(sym.name);
    if (code !== null) codes.push([sym.name, code]);
  }
  mkdirSync(dirname(metaOut), { recursive: true });
  writeFileSync(metaOut, JSON.stringify({ addresses, codes, table }));
}

function optionValue(args, flag) {
  const at = args.indexOf(flag);
  return at >= 0 ? args[at + 1] ?? null : null;
}

async function runMode(asked) {
  if (asked[0] === '--marks') {
    const version = asked[1], out = optionValue(asked, '--out'), at = optionValue(asked, '--at');
    if (!version) throw new Error('Usage: node tools/rebuilt-proofs.mjs --marks <version> [--out <file>] [--at <commit>]');
    const result = at
      ? withCommitTree(version, at, tmp => {
          const tmpOut = join(tmp, '.dreamports', 'tmp', 'marks.json');
          const child = spawnSync(process.execPath, [join(tmp, 'tools', 'rebuilt-proofs.mjs'), '--marks', version, '--no-bytes', '--out', tmpOut], { cwd: tmp, encoding: 'utf8', maxBuffer: 2 ** 26 });
          if (child.status !== 0) throw new Error((child.stderr || child.stdout || 'Failed to compute built marks at commit.').trim());
          return JSON.parse(readFileSync(tmpOut, 'utf8'));
        })
      : await computeBuiltMarks(version, { withBytesOriginal: !asked.includes('--no-bytes') });
    const text = JSON.stringify(result);
    if (out) {
      mkdirSync(dirname(out), { recursive: true });
      writeFileSync(out, text);
    } else console.log(text);
    return 0;
  }
  if (asked[0] === '--relocs-out') {
    const version = asked[1], wasmOut = optionValue(asked, '--wasm'), metaOut = optionValue(asked, '--meta');
    if (!version || !wasmOut || !metaOut) throw new Error('Usage: node tools/rebuilt-proofs.mjs --relocs-out <version> --wasm <file> --meta <file>');
    await writeRelocsWithMeta(version, wasmOut, metaOut);
    return 0;
  }
  if (asked[0] === '--compare-build') {
    const version = asked[1], base = asked[2], out = optionValue(asked, '--out');
    if (!version || !base) throw new Error('Usage: node tools/rebuilt-proofs.mjs --compare-build <version> <baseCommit> [--out <file>]');
    const wasmMod = await loadRepoModule('tools', 'lib', 'wasm-functions.mjs');
    const afterWasm = join(LOCAL, 'tmp', `cmp-after-${process.pid}.wasm`), afterMeta = join(LOCAL, 'tmp', `cmp-after-${process.pid}.json`);
    mkdirSync(dirname(afterWasm), { recursive: true });
    let result;
    try {
      await writeRelocsWithMeta(version, afterWasm, afterMeta);
      const afterInfo = JSON.parse(readFileSync(afterMeta, 'utf8'));
      const before = withCommitTree(version, base, tmp => {
        const bw = join(tmp, '.dreamports', 'tmp', 'before.wasm'), bm = join(tmp, '.dreamports', 'tmp', 'before.json');
        const child = spawnSync(process.execPath, [join(tmp, 'tools', 'rebuilt-proofs.mjs'), '--relocs-out', version, '--wasm', bw, '--meta', bm], { cwd: tmp, encoding: 'utf8', maxBuffer: 2 ** 26 });
        if (child.status !== 0) throw new Error((child.stderr || child.stdout || 'Failed to build base commit.').trim());
        return { wasm: readFileSync(bw), info: JSON.parse(readFileSync(bm, 'utf8')) };
      });
      const beforeAddrs = new Map(before.info.addresses), beforeCodes = new Map(before.info.codes);
      const afterAddrs = new Map(afterInfo.addresses), afterCodes = new Map(afterInfo.codes);
      result = wasmMod.compareBuilds(before.wasm, readFileSync(afterWasm), {
        addressOfBefore: name => beforeAddrs.get(name) ?? null,
        codeOfBefore: name => beforeCodes.get(name) ?? null,
        addressOfAfter: name => afterAddrs.get(name) ?? null,
        codeOfAfter: name => afterCodes.get(name) ?? null,
        table: afterInfo.table ?? before.info.table ?? null,
      });
    } finally {
      rmSync(afterWasm, { force: true });
      rmSync(afterMeta, { force: true });
    }
    const text = JSON.stringify(result);
    if (out) {
      mkdirSync(dirname(out), { recursive: true });
      writeFileSync(out, text);
    } else console.log(text);
    return result.ok ? 0 : 1;
  }
  return null;
}

async function run(asked) {
  const mode = await runMode(asked);
  if (mode !== null) return mode;
  const versions = (asked.length ? asked : keptVersions()).filter(version => asksForProofs(version) && readOriginal(version).console === 'gba');
  if (asked.length && versions.length < asked.length) throw new Error('Name versions of Game Boy Advance games that keep their proofs, such as sonic-advance/c.');
  const said = [];
  for (const version of versions) {
    const { count, wrong, errors } = await rebuild(version);
    console.log(`${version}: ${(count - wrong.length).toLocaleString('en')} of ${count.toLocaleString('en')} proofs by the same bytes come out the same, built again.`);
    said.push(...errors, ...wrong.map(({ key, name, why }) => `${version}: 0x${key}${name ? `, ${name},` : ''} is kept as proven by the same bytes and ${why}.`));
  }
  if (!said.length) return 0;
  console.error(`${said.join('\n')}\nA name's address in addresses.json, a header or the function itself changed. Put it right until npm run dp -- match <version> <function> says it's the same.`);
  return 1;
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) process.exitCode = await run(process.argv.slice(2));

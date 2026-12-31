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

import { join, dirname, relative, resolve, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { LOCAL, REPO } from './lib/paths.mjs';
import { hardwareJobs } from './lib/at-once.mjs';
import { hex, namedByAddress, keptVersions, readCodeMap, readOriginal } from './lib/proof-files.mjs';
import { asksForProofs, markOf, readProofs } from './lib/proofs.mjs';
import { versionTwins } from './lib/twins.mjs';
import { withBuildTools } from './gba/build.mjs';
import { buildCompilers, isCompilerBuilt } from './gba/agbcc.mjs';
import { addressFinder, compilerAt, filesIn, matchFile, readCompiler, runIn, throughOf, withLibraries } from './gba/match.mjs';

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

/** Builds a Game Boy Advance version's files again: { count, wrong, errors }, how many proofs by the same bytes it
 *  keeps, the ones that aren't any more, as notTheSame gives them, and what the compiler said of a file it couldn't build. */
export async function rebuild(version) {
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
  return { count: [...kept.values()].filter(line => line.kind === 'bytes').length, wrong: notTheSame(kept, built, sizeOf, keyOf), errors };
}

async function run(asked) {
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

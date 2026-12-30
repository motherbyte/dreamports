// npm run test:ps2-match: match on the PlayStation 2 (../ps2/match.mjs), with Sony's own compiler and assembler for the
// EE, on a program of the project's own (ps2-match/program.c and small.c), so it needs nobody's copy of any game. Its
// original is made as a game's was: the same C compiled by Sony's compiler and linked by Sony's own linker, built from
// the same source (../ps2/gcc.mjs), which puts each function and each of the files' values where it will and fills in
// every address itself, so nothing of match's reading of an object is in it. Then match has to find each function the
// same, with the pieces of the file's values it reaches where the original's instructions point; one whose C was
// changed, or whose text was, differs and the rest don't; a name with no address can't be the same; and a small value
// is reached through $gp. Last, `npm run dp -- match` on a made-up game with that program as its copy, which the test
// removes after. Then the same program built by each of SN Systems' builds of GCC (../ps2/sn.mjs), which many studios
// used, fetched and run through wibo: match with that build finds every function the same. Each compiler also builds a
// file that includes the kit's header (ps2-match/floats.c), where a float sum written plainly is told from the kit's,
// and a file of the kit's min and max (ps2-match/minmax.c), each one instruction of the console and a call apart.

import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { LOCAL, REPO, gameFolder, proofFolder } from '../lib/paths.mjs';
import { arch, platform } from 'node:os';
import { assembleEe, linkEe } from '../ps2/gcc.mjs';
import { SN_GCC, WIBO, hasRosetta, runSnGcc } from '../ps2/sn.mjs';
import { compileFile, floatSumsIn, loadedOf, matchFile, objectOf } from '../ps2/match.mjs';
import { sectionsOf } from '../ps2/functions.mjs';
import { gpOf } from '../ps2/twin.mjs';
import { decode } from '../ps2/ee.mjs';

const HERE = fileURLToPath(new URL('./ps2-match/', import.meta.url));
const WORK = join(LOCAL, 'tmp', 'ps2-match-test');
const GAME = 'test-ps2-match', VERSION = `${GAME}/c`;
const COPIES = join(LOCAL, 'copies.json');
// how the made-up program is built: Sony's compiler at -O2, and one file with small values reached through $gp
const COMPILER = { name: 'ee-gcc', version: '2.9-ee-991111-01', flags: ['-O2', '-G0'] };
const SMALL = { ...COMPILER, flags: ['-O2', '-G8'] };
const LOAD = 0x00100000;
// the program's start, which points $gp as a game's does, and what its files use and don't define: a function that
// prints and two counts, written here as the assembler takes them
const START = `.set noreorder
.globl _start
.ent _start
_start:
 lui $28,%hi(_gp)
 addiu $28,$28,%lo(_gp)
 jr $31
 nop
.end _start
.globl Print
.ent Print
Print:
 jr $31
 nop
.end Print
.data
.globl gFrame
gFrame: .word 7
.globl gTotal
gTotal: .word 0
`;

const failures = [];
const check = (ok, what) => {
  console.log(`  ${ok ? 'ok' : 'FAILED'}: ${what}`);
  if (!ok) failures.push(what);
};
const dp = (...args) => {
  const { status, stdout, stderr } = spawnSync(process.execPath, [join(REPO, 'tools', 'dp.mjs'), ...args], { cwd: REPO, encoding: 'utf8', maxBuffer: 2 ** 26 });
  return { status, out: stdout + stderr };
};
const tracked = () => spawnSync('git', ['status', '--porcelain', '--untracked-files=no'], { cwd: REPO, encoding: 'utf8' }).stdout;
const hex8 = address => address.toString(16).toUpperCase().padStart(8, '0');
const byName = result => Object.fromEntries((result.functions ?? []).map(f => [f.name, f]));

// the names a linked program's symbol table gives, each { address, size }
function symbolsOf(elf) {
  const sections = sectionsOf(elf), table = sections.find(s => s.type === 2), strings = sections.find(s => s.name === '.strtab');
  const found = new Map();
  for (let o = table.offset; o + 16 <= table.offset + table.size; o += 16) {
    const name = elf.toString('latin1', strings.offset + elf.readUInt32LE(o), elf.indexOf(0, strings.offset + elf.readUInt32LE(o)));
    if (name) found.set(name, { address: elf.readUInt32LE(o + 4), size: elf.readUInt32LE(o + 8) });
  }
  return found;
}

// a file of the program with each function's address written where @ and its name stand
const withAddresses = (text, where) => text.replace(/@(\w+)/g, (whole, name) => (where.has(name) ? `0x${hex8(where.get(name).address)}` : whole));

async function main() {
  rmSync(WORK, { recursive: true, force: true });
  mkdirSync(join(WORK, 'src'), { recursive: true });
  const log = line => console.log(`    ${line}`);
  const write = (name, text) => writeFileSync(join(WORK, 'src', name), text);
  const sources = Object.fromEntries(['program.c', 'program.h', 'small.c'].map(name => [name, readFileSync(join(HERE, name), 'utf8')]));
  for (const [name, text] of Object.entries(sources)) write(name, text);

  console.log('A program of the project\'s own, compiled by Sony\'s compiler and linked by Sony\'s linker:');
  const objects = [];
  for (const [name, compiler] of [['program', COMPILER], ['small', SMALL]]) {
    const built = await compileFile({ file: join(WORK, 'src', `${name}.c`), compiler, work: join(WORK, 'original', name), log });
    check(!built.error, `${name}.c builds with EE-GCC ${compiler.version} ${compiler.flags.join(' ')}${built.error ? `: ${built.error}` : ''}`);
    if (built.error) return;
    objects.push({ name: `${name}.o`, bytes: built.object });
  }
  const start = await assembleEe(START, { flags: ['-mabi=eabi'], log });
  const linked = start.error ? start : await linkEe([{ name: 'start.o', bytes: start.object }, ...objects], { args: ['-Ttext', `0x${hex8(LOAD)}`, '-e', '_start'], log });
  check(!linked.error, `Sony's linker makes a program of them${linked.error ? `: ${linked.error}` : ''}`);
  if (linked.error) return;
  const elf = linked.program, where = symbolsOf(elf), program = loadedOf(elf), gp = gpOf(elf);
  check(gp === where.get('_gp')?.address && elf.readUInt32LE(36) === 0x20924001, `which points $gp where the linker put _gp, 0x${hex8(gp ?? 0)}, and is a program for the console as a game's is`);
  for (const name of ['program.c', 'small.c']) write(name, withAddresses(sources[name], where));

  const addressOf = name => where.get(name)?.address ?? null;
  const against = { program, gp, addressOf, sizeOf: address => [...where.values()].find(each => each.address === address && each.size)?.size ?? null };
  const matching = (name, extra = {}) => matchFile({ file: join(WORK, 'src', name), compiler: COMPILER, work: join(WORK, 'built', name.replace(/\.c$/, '')), log, ...against, ...extra });

  console.log('match, against that program:');
  const same = await matching('program.c');
  const functions = byName(same);
  for (const name of ['Weigh', 'Tell', 'Blend']) {
    check(functions[name]?.same === true && functions[name].address === where.get(name).address, `${name} is the same as the program's, at 0x${hex8(where.get(name).address)}${functions[name]?.same ? '' : `: ${JSON.stringify({ ...functions[name], made: undefined, ours: undefined, theirs: undefined })}`}`);
  }
  check(functions.Nobody?.address === null && functions.Nobody.same === undefined, 'a function with no address above it is compared with nothing');
  check(same.unknown?.length === 0, 'every name has an address');
  const rodata = sectionsOf(elf).find(s => s.name === '.rodata');
  const inRodata = value => value.address >= rodata.address && value.address < rodata.address + rodata.size;
  check(functions.Weigh.data.some(value => value.name.startsWith('.rodata+') && value.same && inRodata(value) && value.bytes >= 20),
    `Weigh's switch reads a table of addresses of the file's own, found where the original's instructions point: ${functions.Weigh.data.map(value => `${value.name} at 0x${hex8(value.address ?? 0)}`).join(', ')}`);
  check(functions.Weigh.data.some(value => value.name === 'sWeights' && value.same && value.address === where.get('sWeights').address), 'and its table of weights, a static array with values, by its name');
  check(functions.Tell.data.filter(value => value.name.startsWith('.rodata') && value.same && inRodata(value)).length === 2, 'Tell\'s two texts are found and the same');
  check(functions.Tell.data.some(value => value.name === 'sCount' && value.same && value.address >= program.load + program.text.length), 'and its count, which starts at zero, is past the program\'s file');
  check(functions.Blend.calls.includes(where.get('Weigh').address) && functions.Blend.calls.includes(where.get('Tell').address), 'a call to a function of the same file goes where the original has it');
  const small = byName(await matching('small.c', { compiler: SMALL }));
  check(small.Bump?.same === true && small.Bump.data.some(value => value.name === 'gSmall' && value.address === where.get('gSmall').address), 'a small value is reached through $gp, where the linker put it');
  check(small.Put?.same === true && small.Put.data.some(value => value.name.startsWith('.lit4') && value.same), 'and a float constant kept in .lit4 is reached through kind 8 and is the same');
  write('small.c', withAddresses(sources['small.c'], where).replace('1.6f', '1.7f'));
  const wrongLit = byName(await matching('small.c', { compiler: SMALL }));
  check(wrongLit.Put?.same === false && wrongLit.Put.differing === 0 && wrongLit.Put.data.some(value => value.name.startsWith('.lit4') && !value.same), 'and a wrong float constant there differs');
  write('small.c', withAddresses(sources['small.c'], where));
  const noGp = byName(await matching('small.c', { compiler: SMALL, gp: 0 }));
  check(noGp.Bump?.same === false, 'and isn\'t the same when the program says nothing of where $gp points');
  const otherFlags = byName(await matching('small.c'));
  check(otherFlags.Bump?.same === false, 'nor built with -G0, which reaches it another way');

  // what an object's places are read as, beside what Sony's linker made of them: the code's words, once filled, are
  // the program's, which the checks above hold; here, that every kind was met
  const kinds = new Set(objects.flatMap(o => [...objectOf(o.bytes).sections.values()].flatMap(section => section.relocations.map(r => r.kind))));
  check(['hi16', 'lo16', 'jump26', 'word32', 'gprel16'].every(kind => kinds.has(kind)), `the two objects hold every kind of place a linker fills in: ${[...kinds].sort().join(', ')}`);

  console.log('One line changed at a time:');
  const changed = (from, to) => write('program.c', withAddresses(sources['program.c'], where).replace(from, to));
  changed('return x + 2;', 'return x + 3;');
  const wrong = byName(await matching('program.c'));
  check(wrong.Weigh?.same === false && wrong.Weigh.differing === 1 && wrong.Weigh.longer === 0, `Weigh, with x + 2 changed to x + 3, differs: ${wrong.Weigh?.differing} of ${wrong.Weigh?.words} words, first at +${wrong.Weigh?.first}`);
  check(wrong.Tell?.same === true && wrong.Blend?.same === true, 'and the other functions are still the same');
  changed('"done"', '"gone"');
  const text = byName(await matching('program.c'));
  check(text.Tell?.same === false && text.Tell.differing === 0 && text.Tell.data.some(value => !value.same && /differs/.test(value.why)), `Tell, with a text changed, has the same code and differs in its value: ${text.Tell?.data.filter(value => !value.same).map(value => `${value.name} ${value.why}`).join(', ')}`);
  check(text.Weigh?.same === true, 'and Weigh, which doesn\'t reach it, is still the same');
  changed('{ 2, 4, 8, 16 }', '{ 2, 4, 8, 17 }');
  const table = byName(await matching('program.c'));
  check(table.Weigh?.same === false && table.Weigh.differing === 0 && table.Weigh.data.some(value => value.name === 'sWeights' && !value.same), 'and with a weight changed, Weigh\'s code is the same and its table isn\'t');
  write('program.c', withAddresses(sources['program.c'], where));
  const missing = await matching('program.c', { addressOf: name => (name === 'gFrame' ? null : addressOf(name)) });
  const without = byName(missing);
  check(without.Weigh?.same === false && without.Weigh.missing.includes('gFrame') && missing.unknown.includes('gFrame'), 'a function that uses a name with no address isn\'t the same, and the name is said');
  check(without.Blend?.same === true, 'and one that doesn\'t use it still is');
  write('program.c', `${withAddresses(sources['program.c'], where)}\nvoid Broken(void) { return 1 +; }\n`);
  const broken = await matching('program.c');
  check(/program\.c:\d+/.test(broken.error ?? ''), `C that doesn't build says where: ${(broken.error ?? '').split('\n').find(line => /program\.c:\d+/.test(line))}`);

  console.log('npm run dp -- match on a made-up game with the program as its copy:');
  await wholeGame(elf, where, sources);
  console.log('A file that includes the kit\'s header:');
  await withKit(COMPILER, `EE-GCC ${COMPILER.version}`, start, log);
  await withMinMax(COMPILER, start, log);
  await withSn(sources, start, log);
  await withSnFloats(log);
}

// ee_min and ee_max of the kit's header, built by each compiler the tools have (#2940): each becomes one min.s or
// max.s, the original's bytes, and stays a call with DREAMPORTS_FLOATS_APART
async function withMinMax(compiler, start, log) {
  const compilers = [compiler];
  const here = WIBO[`${platform()}-${arch()}`];
  if (here && !(here.rosetta && !hasRosetta())) {
    for (const version of Object.keys(SN_GCC)) compilers.push({ name: 'sn-gcc', version, flags: ['-O2', '-G0'] });
  }
  for (const each of compilers) {
    const name = each.name === 'sn-gcc' ? `SN Systems' GCC ${each.version}` : `EE-GCC ${each.version}`;
    const folder = join(WORK, `minmax-${each.name}-${each.version}`), file = join(folder, 'minmax.c');
    mkdirSync(folder, { recursive: true });
    const text = readFileSync(join(HERE, 'minmax.c'), 'utf8');
    writeFileSync(file, text);
    const built = await compileFile({ file, compiler: each, work: join(folder, 'original', 'minmax'), log });
    check(!built.error, `with ${name}, a file of the kit's min and max builds${built.error ? `: ${built.error}` : ''}`);
    if (built.error) continue;
    const linked = await linkEe([{ name: 'start.o', bytes: start.object }, { name: 'minmax.o', bytes: built.object }], { args: ['-Ttext', `0x${hex8(LOAD)}`, '-e', '_start'], log });
    if (linked.error) {
      check(false, `Sony's linker makes a program of the min and max: ${linked.error}`);
      continue;
    }
    const elf = linked.program, where = symbolsOf(elf);
    writeFileSync(file, withAddresses(text, where));
    const found = byName(await matchFile({
      file, compiler: each, work: join(folder, 'built', 'minmax'), log, program: loadedOf(elf), gp: gpOf(elf),
      addressOf: key => where.get(key)?.address ?? null, sizeOf: address => [...where.values()].find(each => each.address === address && each.size)?.size ?? null,
    }));
    const instructionsIn = code => Array.from({ length: code.length / 4 }, (_, i) => decode(code.readUInt32LE(i * 4))?.name ?? '');
    check(found.Low?.same === true && !found.Low.plain && instructionsIn(found.Low.made).includes('min.s'),
      `${name}: ee_min is min.s, the original's bytes, and not a plain float instruction`);
    check(found.High?.same === true && !found.High.plain && instructionsIn(found.High.made).includes('max.s'),
      `${name}: ee_max is max.s, the original's bytes, and not a plain float instruction`);
    check(found.Mixed?.same === true && found.Mixed.plain === true,
      `${name}: a plain sum beside ee_min is still told apart`);
    const apart = await compileFile({ file, compiler: each, work: join(folder, 'apart', 'minmax'), apart: true, log });
    const made = apart.error ? null : objectOf(apart.object), code = made?.sections.get('.text');
    const calls = new Set((code?.relocations ?? []).filter(r => r.symbol).map(r => r.symbol));
    const apartIn = key => {
      const f = made?.functions.find(each => each.name === key);
      return Boolean(code && f && !floatSumsIn(code.bytes.subarray(f.at, f.at + f.size)));
    };
    check(!apart.error && calls.has('ee_min') && calls.has('ee_max') && apartIn('Low') && apartIn('High'),
      `${name}: with DREAMPORTS_FLOATS_APART, ee_min and ee_max stay calls${apart.error ? `: ${apart.error}` : ''}`);
  }
}

// The same program built by each of SN Systems' builds of GCC, which the tools fetch and run through wibo, and linked
// by Sony's linker: match with that build finds every function the same, and with Sony's own compiler doesn't, as the
// two save a function's registers differently.
async function withSn(sources, start, log) {
  console.log('The same program, built by SN Systems\' builds of GCC:');
  const here = WIBO[`${platform()}-${arch()}`];
  if (!here || (here.rosetta && !hasRosetta())) {
    console.log(`  (not tried: wibo, which runs them, isn't for ${platform()} ${arch()}${here?.rosetta ? ' without Rosetta 2' : ''})`);
    return;
  }
  for (const version of Object.keys(SN_GCC)) {
    const sn = { name: 'sn-gcc', version, flags: ['-O2', '-G0'] }, small = { ...sn, flags: ['-O2', '-G8'] };
    const folder = join(WORK, `sn-${version}`);
    mkdirSync(folder, { recursive: true });
    for (const [name, text] of Object.entries(sources)) writeFileSync(join(folder, name), text);
    const objects = [];
    for (const [name, compiler] of [['program', sn], ['small', small]]) {
      const built = await compileFile({ file: join(folder, `${name}.c`), compiler, work: join(folder, 'original', name), log });
      if (built.error) {
        check(false, `${name}.c builds with SN Systems' GCC ${version}: ${built.error}`);
        return;
      }
      objects.push({ name: `${name}.o`, bytes: built.object });
    }
    const linked = await linkEe([{ name: 'start.o', bytes: start.object }, ...objects], { args: ['-Ttext', `0x${hex8(LOAD)}`, '-e', '_start'], log });
    if (linked.error) {
      check(false, `Sony's linker makes a program of SN's objects: ${linked.error}`);
      return;
    }
    const elf = linked.program, where = symbolsOf(elf);
    for (const name of ['program.c', 'small.c']) writeFileSync(join(folder, name), withAddresses(sources[name], where));
    const against = { program: loadedOf(elf), gp: gpOf(elf), addressOf: name => where.get(name)?.address ?? null, sizeOf: address => [...where.values()].find(each => each.address === address && each.size)?.size ?? null };
    const matching = (name, compiler) => matchFile({ file: join(folder, name), compiler, work: join(folder, 'built', name.replace(/\.c$/, '')), log, ...against });
    const same = byName(await matching('program.c', sn)), bump = byName(await matching('small.c', small));
    check(['Weigh', 'Tell', 'Blend'].every(name => same[name]?.same === true) && bump.Bump?.same === true, `SN Systems' GCC ${version}, through wibo: every twin is the same as the program it built`);
    const sony = byName(await matching('program.c', COMPILER));
    check(sony.Tell?.same === false && sony.Blend?.same === false, 'and built with Sony\'s own compiler they differ, as the two save a function\'s registers another way');
    await withKit(sn, `SN Systems' GCC ${version}`, start, log);
    // a long constant, which SN's own assembler wrote another way than the GNU one the tools run (#2826)
    writeFileSync(join(folder, 'constant.c'), 'unsigned long Clear(unsigned long a) { return a & 0xFFFFFFFC000FFFFFul; }\n');
    const constant = await compileFile({ file: join(folder, 'constant.c'), compiler: sn, work: join(folder, 'built', 'constant'), log });
    const code = constant.object && objectOf(constant.object).sections.get('.text').bytes, words = code ? Array.from({ length: code.length / 4 }, (_, n) => code.readUInt32LE(n * 4)) : [];
    const at = words.findIndex(word => (word & 0xFFE0FFFF) >>> 0 === 0x3C008001), low = words.slice(at + 1, at + 4).map(word => word & 0xFFFF);
    check(at >= 0 && low[0] === 0xFFFF && (low[1] >>> 6 & 31) === 3 && (low[1] & 63) === 0x38 && low[2] === 7, `and a long constant is written as SN's own assembler wrote it: ${constant.error ?? words.map(hex8).join(' ')}`);
  }
}

// A function with a small variable and float constants, built by each of SN Systems' builds of GCC at -G8: the
// variable is reached through $gp, the constants are in the code as SN's own assembler wrote them, and there is no
// .lit4 section; at -G0 the object is byte for byte what the compiler's own driver makes without the rewrite (#2944).
async function withSnFloats(log) {
  console.log('A small variable and float constants, built by SN Systems\' builds of GCC:');
  const here = WIBO[`${platform()}-${arch()}`];
  if (!here || (here.rosetta && !hasRosetta())) {
    console.log(`  (not tried: wibo, which runs them, isn't for ${platform()} ${arch()}${here?.rosetta ? ' without Rosetta 2' : ''})`);
    return;
  }
  const folder = join(WORK, 'sn-floats');
  mkdirSync(folder, { recursive: true });
  const file = join(folder, 'mix.c');
  writeFileSync(file, 'float small = 0.0f;\nfloat Mix(float x) { small = x * 1.6f + 3.14159f; return small + 0.1f; }\n');
  for (const version of Object.keys(SN_GCC)) {
    const compiler = { name: 'sn-gcc', version, flags: ['-O2', '-G8'] };
    const built = await compileFile({ file, compiler, work: join(folder, `g8-${version}`), log });
    if (built.error) {
      check(false, `mix.c builds with SN Systems' GCC ${version} -G8: ${built.error}`);
      continue;
    }
    const object = objectOf(built.object), code = object.sections.get('.text').bytes;
    const words = Array.from({ length: code.length / 4 }, (_, i) => code.readUInt32LE(i * 4));
    const instructions = words.map((word, i) => decode(word, i * 4));
    const mtc1At = instructions.filter(d => d?.name === 'mtc1' && d.rt === 1).length;
    const swc1Gp = instructions.some(d => d?.name === 'swc1' && d.rs === 28);
    const gprel16 = [...object.sections.get('.text').relocations].some(r => r.kind === 'gprel16' && r.section === '.sdata');
    check(!object.sections.has('.lit4') && mtc1At >= 3 && !instructions.some(d => d?.name === 'lwc1') && swc1Gp && gprel16,
      `SN Systems' GCC ${version} -G8: a small variable goes through $gp and floats are in the code, with no .lit4: ${instructions.map(d => d?.name).join(' ')}`);
    const temporary = join(folder, `tmp-${version}`);
    mkdirSync(temporary, { recursive: true });
    const direct = await runSnGcc(version, ['-O2', '-G0', '-c', 'mix.c', '-o', `direct-${version}.o`], { cwd: folder, temporary, log: () => {} });
    const g0 = await compileFile({ file, compiler: { ...compiler, flags: ['-O2', '-G0'] }, work: join(folder, `g0-${version}`), log });
    const same = direct.ok && g0.object && existsSync(join(folder, `direct-${version}.o`)) && readFileSync(join(folder, `direct-${version}.o`)).equals(g0.object);
    check(same, `SN Systems' GCC ${version} -G0 makes the same object as the compiler's own driver${same ? '' : `: ${direct.said || g0.error || 'they differ'}`}`);
  }
}

// a file that includes the kit's header, built as it is by the console's compiler (#2829), and a float sum written plainly,
// whose bytes are the original's and whose answer in a Dreamport isn't
async function withKit(compiler, called, start, log) {
  const folder = join(WORK, `kit-${compiler.version}`), file = join(folder, 'floats.c'), text = readFileSync(join(HERE, 'floats.c'), 'utf8');
  mkdirSync(folder, { recursive: true });
  writeFileSync(file, text);
  const built = await compileFile({ file, compiler, work: join(folder, 'original', 'floats'), log });
  check(!built.error, `with ${called}, a file that includes the kit's header builds as it is${built.error ? `: ${built.error}` : ''}`);
  if (built.error) return;
  const linked = await linkEe([{ name: 'start.o', bytes: start.object }, { name: 'floats.o', bytes: built.object }], { args: ['-Ttext', `0x${hex8(LOAD)}`, '-e', '_start'], log });
  if (linked.error) {
    check(false, `Sony's linker makes a program of it: ${linked.error}`);
    return;
  }
  const elf = linked.program, where = symbolsOf(elf);
  writeFileSync(file, withAddresses(text, where));
  const found = byName(await matchFile({
    file, compiler, work: join(folder, 'built', 'floats'), log, program: loadedOf(elf), gp: gpOf(elf),
    addressOf: name => where.get(name)?.address ?? null, sizeOf: address => [...where.values()].find(each => each.address === address && each.size)?.size ?? null,
  }));
  check(['Cut', 'Below', 'Moved', 'Whole'].every(name => found[name]?.same === true && !found[name].plain) && floatSumsIn(found.Cut.made) && floatSumsIn(found.Below.made) && !floatSumsIn(found.Moved.made),
    'its sums of the kit\'s are the console\'s own instructions, and each such function is the same');
  check(found.Rounded?.same === true && found.Rounded.plain === true, 'and one that adds two floats plainly is told apart, as a Dreamport would round it another way');
}

// the program as a game's copy, its C as the game's version in C, and match run on it as a person runs it
async function wholeGame(elf, where, sources) {
  const before = tracked(), copies = existsSync(COPIES) ? readFileSync(COPIES) : null;
  const tidy = () => {
    for (const path of [gameFolder(GAME), join(LOCAL, 'match', GAME), join(LOCAL, 'results', GAME)]) rmSync(path, { recursive: true, force: true });
  };
  tidy();
  try {
    const copy = join(WORK, `${GAME}.elf`);
    writeFileSync(copy, elf);
    const bump = where.get('Bump'), put = where.get('Put');
    const compiler = { ...COMPILER };
    const original = { console: 'ps2', name: 'Test PlayStation 2 Match (World)', title: GAME, code: '', sha1: createHash('sha1').update(elf).digest('hex'), compiler };
    mkdirSync(proofFolder(GAME), { recursive: true });
    writeFileSync(join(proofFolder(GAME), 'original.json'), `${JSON.stringify(original, null, 2)}\n`);
    const named = ['gFrame', 'gTotal', 'Print'].map(name => [name, hex8(where.get(name).address)]);
    writeFileSync(join(proofFolder(GAME), 'addresses.json'), `${JSON.stringify({ about: 'The test\'s names.', addresses: Object.fromEntries(named) }, null, 2)}\n`);
    let run = dp('rom', copy);
    check(run.status === 0 && run.out.includes(GAME), `rom knows the program's copy${run.status ? `: ${run.out.trim().split('\n').at(-1)}` : ''}`);
    run = dp('codemap', GAME);
    check(run.status === 0, `its code map is found in the copy: ${run.out.trim().split('\n').at(-1)}`);
    mkdirSync(join(gameFolder(VERSION), 'src'), { recursive: true });
    for (const file of ['program.c', 'small.c']) writeFileSync(join(gameFolder(VERSION), 'src', file), withAddresses(sources[file], where));
    writeFileSync(join(gameFolder(VERSION), 'src', 'program.h'), sources['program.h']);
    // a version is there once it has its page
    writeFileSync(join(gameFolder(VERSION), 'index.html'), '<!doctype html>\n');
    run = dp('proofs', VERSION, '--start');
    check(run.status === 0, `its proofs start with none: ${run.out.trim().split('\n').at(-1)}`);
    // small.c's functions were built with -G8, as original.json says nothing of them: match tries it and names the file
    run = dp('match', VERSION, 'Bump');
    const proposed = `games/${GAME}/proof/stretches/${hex8(bump.address)}.json`;
    const contents = `{ "from": "${hex8(bump.address)}", "to": "${hex8(bump.address + bump.size - 1)}", "name": "ee-gcc", "version": "2.9-ee-991111-01", "flags": ["-O2", "-G8"] }`;
    check(run.status === 0 && run.out.includes(proposed) && run.out.includes(contents) && run.out.includes(`npm run dp -- match ${VERSION}`),
      `a -G8 function given as -G0 names the stretch file to write and what to run next: ${run.out.trim().split('\n').find(line => line.includes('$gp differs'))}`);
    check(/0 of 1 function the same/.test(run.out), 'and it is not counted as the same from the flag match tried');
    const proofs = join(gameFolder(VERSION), 'proof', 'proofs');
    const kept = existsSync(proofs) ? readdirSync(proofs).flatMap(name => readFileSync(join(proofs, name), 'utf8')) : [];
    check(!kept.some(text => text.includes(`"${hex8(bump.address)}"`)), 'and no proof is kept from the flag match tried');
    // when the other flag still differs, match says $gp differs and that it didn't settle it
    writeFileSync(join(gameFolder(VERSION), 'src', 'small.c'), withAddresses(sources['small.c'], where).replace('gSmall += x;', 'gSmall += x + 1;'));
    run = dp('match', VERSION, 'Bump');
    check(run.status === 0 && /\$gp differs.*-G8 didn't settle it/.test(run.out), `when -G8 still differs it says so: ${run.out.trim().split('\n').find(line => line.includes('$gp differs'))}`);
    writeFileSync(join(gameFolder(VERSION), 'src', 'small.c'), withAddresses(sources['small.c'], where));
    // four different wrong forms of a function's twin: the first three and a repeated third say nothing, and the
    // fourth says to prove it by the same memory with twin (#2958)
    const programFile = join(gameFolder(VERSION), 'src', 'program.c');
    const rightProgram = readFileSync(programFile, 'utf8');
    const weigh = where.get('Weigh').address, weighAt = `0x${hex8(weigh)}`;
    const tryWeigh = n => {
      writeFileSync(programFile, rightProgram.replace('case 0: return x + 2;', `case 0: return x + ${n};`));
      return dp('match', VERSION, 'Weigh');
    };
    for (const [n, which] of [[3, 'the first'], [4, 'the second'], [5, 'the third']]) {
      run = tryWeigh(n);
      check(run.status === 0 && !run.out.includes('Use twin'), `${which} wrong form of Weigh differs and doesn't say to use twin`);
    }
    run = tryWeigh(5);
    check(run.status === 0 && !run.out.includes('Use twin'), 'and running the third wrong form again unchanged still doesn\'t');
    run = tryWeigh(6);
    const useTwin = `  Use twin  ${weighAt} Weigh: 4 forms of it have differed. When its C does what the original does, stop changing it to get the same bytes, and prove it by the same memory: npm run dp -- twin ${VERSION} ${weighAt}`;
    check(run.status === 0 && run.out.includes(useTwin), `the fourth wrong form says to use twin: ${run.out.trim().split('\n').find(line => line.includes('Use twin'))}`);
    writeFileSync(programFile, rightProgram);
    run = dp('match', VERSION, 'Weigh');
    check(run.status === 0 && new RegExp(`The same {2}${weighAt} Weigh`).test(run.out) && !run.out.includes('Use twin'), 'the right code is the same, and clears the forms kept');
    const tries = join(LOCAL, 'match', VERSION, 'tries', `${hex8(weigh)}.json`);
    check(!existsSync(tries), 'the tries file is gone once the function is the same');
    run = tryWeigh(7);
    check(run.status === 0 && !run.out.includes('Use twin'), 'and a new wrong form after that says nothing');
    writeFileSync(programFile, rightProgram);
    // a stretch that already covers the address is named instead of a second one that overlaps
    mkdirSync(join(proofFolder(GAME), 'stretches'), { recursive: true });
    const earlier = hex8(bump.address - 4);
    writeFileSync(join(proofFolder(GAME), 'stretches', `${earlier}.json`), `{ "from": "${earlier}", "to": "${hex8(bump.address + bump.size - 1)}", "name": "ee-gcc", "version": "2.9-ee-991111-01", "flags": ["-O2", "-G0"] }\n`);
    run = dp('match', VERSION, 'Bump');
    const existing = `games/${GAME}/proof/stretches/${earlier}.json`;
    check(run.status === 0 && run.out.includes(existing) && !run.out.includes(proposed), `a stretch already covering the address is named instead of a second one: ${run.out.trim().split('\n').find(line => line.includes('$gp differs'))}`);
    rmSync(join(proofFolder(GAME), 'stretches', `${earlier}.json`));
    // the stretch files match named, written by hand as a person writes them
    for (const each of [bump, put]) {
      const from = hex8(each.address), to = hex8(each.address + each.size - 1);
      writeFileSync(join(proofFolder(GAME), 'stretches', `${from}.json`), `{ "from": "${from}", "to": "${to}", "name": "ee-gcc", "version": "2.9-ee-991111-01", "flags": ["-O2", "-G8"] }\n`);
    }
    run = dp('match', VERSION);
    if (run.status !== 0 || !/5 of 5 functions the same/.test(run.out)) console.log(run.out);
    check(run.status === 0 && /5 of 5 functions the same/.test(run.out), `every twin is the same, each file built its own way: ${run.out.trim().split('\n').filter(line => /functions? the same/.test(line)).join(' ')}`);
    // a file from outside the version, as one tries a function out before its twin is in it (#2889): small.c's is built
    // as its stretches of the original were
    mkdirSync(join(WORK, 'elsewhere'), { recursive: true });
    for (const file of ['program.c', 'program.h', 'small.c']) writeFileSync(join(WORK, 'elsewhere', file), readFileSync(join(gameFolder(VERSION), 'src', file)));
    run = dp('match', VERSION, join(WORK, 'elsewhere', 'program.c'), join(WORK, 'elsewhere', 'small.c'));
    check(run.status === 0 && /5 of 5 functions the same/.test(run.out), `and so is every one of two files from outside the version: ${run.out.trim().split('\n').at(-1)}`);
    // several wrong forms of Weigh under names of their own in one file from outside: one line says to put it in the
    // version's own files, and none when one of them is the right one (#2972)
    const formsFile = join(WORK, 'elsewhere', 'forms.c');
    const weighForm = (name, n) => `/* ${name}, ${weighAt}: a form */\nint ${name}(int kind, int x) {\n  switch (kind) {\n    case 0: return x + ${n};\n    case 1: return x * 5;\n    case 2: return x - gFrame;\n    case 3: return x / 9;\n    case 4: return sWeights[x & 3];\n    default: return 0;\n  }\n}\n`;
    const formsSource = () => `#include "program.h"\nstatic short sWeights[4] = { 2, 4, 8, 16 };\n${['WeighA', 'WeighB', 'WeighC', 'WeighD'].map((name, i) => weighForm(name, 3 + i)).join('\n')}`;
    const simpleForm = (name, n) => `/* ${name}, ${weighAt}: a wrong form */\nint ${name}(int kind, int x) {\n  return kind + x + ${n};\n}\n`;
    const mixedSource = `#include "program.h"\nstatic short sWeights[4] = { 2, 4, 8, 16 };\n${['WeighA', 'WeighB', 'WeighC', 'WeighD'].map((name, i) => name === 'WeighC' ? weighForm(name, 2) : simpleForm(name, 20 + i)).join('\n')}`;
    // the version's own Weigh must not have a proof that still holds, so its proof is made stale for this check
    writeFileSync(programFile, rightProgram.replace('case 0: return x + 2;', 'case 0: return x + 9;'));
    writeFileSync(formsFile, formsSource());
    run = dp('match', VERSION, formsFile);
    const twinLines = run.out.split('\n').filter(line => line.includes('Use twin'));
    check(run.status === 0 && twinLines.length === 1
      && new RegExp(`^  Use twin  ${weighAt} Weigh[A-D]: 4 forms of it have differed\\. When its C does what the original does, stop changing it to get the same bytes, put it in the version's own files, and prove it by the same memory: npm run dp -- twin ${VERSION} ${weighAt}$`).test(twinLines[0]),
    `a file from outside with four wrong forms of Weigh under names of their own prints one Use twin line: ${twinLines.join(' | ')}`);
    writeFileSync(formsFile, mixedSource);
    run = dp('match', VERSION, formsFile);
    check(run.status === 0 && !run.out.includes('Use twin') && new RegExp(`The same {2}${weighAt} WeighC`).test(run.out), 'and none when one of its forms is the right one');
    writeFileSync(programFile, rightProgram);
    run = dp('match', VERSION, 'Weigh');
    const listing = join(LOCAL, 'match', VERSION, `${hex8(where.get('Weigh').address)}.txt`);
    check(run.status === 0 && new RegExp(`The same {2}0x${hex8(where.get('Weigh').address)} Weigh`).test(run.out) && existsSync(listing) && readFileSync(listing, 'utf8').includes('jr      $ra'),
      'one function asked for by name is compared alone, with its instructions beside the original\'s kept out of the repository');
  } finally {
    tidy();
    if (copies) writeFileSync(COPIES, copies);
    else rmSync(COPIES, { force: true });
  }
  check(!existsSync(gameFolder(GAME)), 'nothing is left behind');
  check(tracked() === before, 'nothing the repository tracks has changed');
}

main().then(() => {
  rmSync(WORK, { recursive: true, force: true });
  if (failures.length) {
    console.log(`\n${failures.length} failed.`);
    process.exit(1);
  }
  console.log('\nmatch on the PlayStation 2 says the same of what is the same, and where it differs of what isn\'t.');
}).catch(error => {
  console.error(error.stack ?? error.message);
  process.exit(1);
});

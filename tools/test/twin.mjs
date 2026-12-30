// npm run test:twin: tries the function check (../twin.mjs) with a program of the project's own (twin/program.c), so
// it needs nobody's copy of any game. The console's own compiler builds the program into a made-up cartridge, each
// function at the address its comment names, and the reference emulator runs that as the original. The same C is the
// twins, built on the console's kit as a game's are. Then the check has to say every twin leaves the same memory, and
// has to find each twin the test spoils: a `>` turned to `>=`, found only because what the function reads is changed;
// a byte written to the kit's video memory as if it were plain memory, where the kit does what the hardware would,
// though a byte written through a pointer that leads into the palette, video memory or the sprites' list, as the
// check can make one, lands as the console lands it; a
// function reached only through a pointer; a function that divides through the BIOS, followed there and back; a twin
// that never comes back, stopped and not hung; a function whose ways two runs take between them, and neither alone,
// proven over both, of which a run that differs is no part; the call a twin differs at, kept with the memory it
// started from and made again by itself, which says the same difference after one call of the original and is no
// proof; and a twin that calls
// something nothing built defines, which is said and not guessed at. A twin that names a function and a value of
// another file is linked with that file, one written with the build's twins.h, as a game that keeps the console's
// memory is, is checked as it is, and one that takes a struct as it is leaves the rest of its file checked. A function
// that goes through a list of pointers to structs, empty in the memory it's called from, has its paths taken only
// once the check makes a struct up where a pointer leads to none, laid out as agbcc's debugging records of its C say.
// A function that reads through a pointer the game keeps to a table in the cartridge, a list of pointers to numbers,
// has the path no number of the table takes taken only once the check makes the table up in the work memory, with
// the numbers its pointers lead to made up too, and one that reads a number far into such a table's list once the
// stretch it reads is moved there. A function that writes through a pointer in the struct it's given has
// the path that pointer takes into the same struct taken only once the check points it there now and then, in a
// struct made up and in one the memory holds.
//
// Then the cartridge is given a game to play (twin/play.c), and the check memories of that play (--memories): a
// function that reads what only play makes isn't checked from the memory of power-on and is from its own memories, a
// wrong twin of it is found, the same recording and seed give the same memories and the same calls, and nothing of
// the memories is in a file the repository tracks.

import { execFileSync, spawnSync } from 'node:child_process';
import { cpSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { basename, dirname, join, relative } from 'node:path';
import { fileURLToPath } from 'node:url';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { withBuildTools } from '../gba/build.mjs';
import { buildCompilers, isCompilerBuilt } from '../gba/agbcc.mjs';
import { twinsHeader } from '../lib/c.mjs';
import { addressFinder, matchFile, runIn, throughOf, twinsIn } from '../gba/match.mjs';
import { aimedBelow, armIn, checkFile, detoursFrom, detoursOf, ensureCaller, givesBackUsed, joins, keeping, landing, noteAlongside, ontoPlace, openBuild, openCaller, openOriginal, sourceFor, throughSteps } from '../gba/twin.mjs';
import { asWritten as keptAsWritten } from '../gba/twin-bytes.mjs';
import { typesOfFile } from '../gba/twin-shapes.mjs';
import { IMAGE, inImage } from '../gba/twin-memory.mjs';
import { callsFolder, keepCall, readCall } from '../lib/twin-calls.mjs';
import { hasMemories, memoriesKey, openMemories, takeMemories } from '../gba/twin-memories.mjs';
import { AIMED, BIOS, cartridge, CHAIN, compiler, DIVIDES, FUNCTIONS, GIVES, INSIDE, KEPT, LINKED, LINKED_LENGTH, NAMED, PEEK, PEEK_LENGTH, PLAYED, REGISTER, SETTLED, SPILL_LENGTH, STACK_ARGS, TABLE, THROUGH, TURN, TURN_LENGTH, TWICE, TWICE_PIECES, VIA, VIDEO, withAimed, withChain, withDivision, withGives, withInside, withKept, withLinked, withPeek, withPlay, withRegister, withSettled, withStackArgs, withTable, withThrough, withTurn, withTwice, withVideo, withWrapped, WRAPPED, withStamped, STAMPED, withAnswered, ANSWERED, withShown, SHOWN, withMultiplied, MULTIPLIED, withStepped, STEPPED, withCaught, CAUGHT, withLooped, LOOPED, withFar, FAR } from './twin/cartridge.mjs';

const HERE = fileURLToPath(new URL('./twin/', import.meta.url));
const work = join(LOCAL, 'tmp', 'twin-test');
const CALLS = 400;

const failures = [];
const check = (ok, what) => {
  console.log(`  ${ok ? 'ok' : 'FAILED'}: ${what}`);
  if (!ok) failures.push(what);
};

rmSync(work, { recursive: true, force: true });
mkdirSync(work, { recursive: true });
if (!isCompilerBuilt(compiler.name)) withBuildTools(console.log, tools => buildCompilers([compiler.name], console.log, tools));
ensureCaller(console.log);

console.log('A program of the project\'s own, as a cartridge and as twins:');
const addressOf = addressFinder({ named: NAMED });
const first = await matchFile({
  file: join(HERE, 'program.c'), compiler, work: join(work, 'built', 'program'), addressOf: name => addressOf(name) ?? VIA[name] ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!first.error, `the program builds with ${compiler.name}${first.error ? `: ${first.error}` : ''}`);
if (first.error) process.exit(1);
const assembly = readFileSync(join(work, 'built', 'program.s'), 'utf8');
check(Object.keys(FUNCTIONS).every((name, i, names) => i === names.length - 1 || first.functions.find(f => f.name === name).length <= FUNCTIONS[names[i + 1]] - FUNCTIONS[name]), 'each function fits where the cartridge has it');
check(/strb/.test(assembly) && /_call_via_r/.test(assembly), 'it writes single bytes and calls through a pointer');
// and the function that divides through the BIOS, from a file of its own
const divides = await matchFile({
  file: join(HERE, 'bios.c'), compiler, work: join(work, 'built', 'bios'), addressOf: name => addressOf(name) ?? BIOS[name] ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!divides.error && /bl\tDiv|bl Div/.test(readFileSync(join(work, 'built', 'bios.s'), 'utf8')), `the function that divides builds with ${compiler.name} and calls the cartridge's stub for the BIOS's division${divides.error ? `: ${divides.error}` : ''}`);
// and a function that gives back what its caller keeps, from a file of its own
const gives = await matchFile({
  file: join(HERE, 'gives.c'), compiler, work: join(work, 'built', 'gives'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!gives.error, `the function that gives back a value and its caller build with ${compiler.name}${gives.error ? `: ${gives.error}` : ''}`);
// and a function that reads video memory, from a file of its own
const looks = await matchFile({
  file: join(HERE, 'video.c'), compiler, work: join(work, 'built', 'video'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!looks.error, `the function that reads video memory builds with ${compiler.name}${looks.error ? `: ${looks.error}` : ''}`);
// and a function that changes a register of the hardware, from a file of its own
const shifts = await matchFile({
  file: join(HERE, 'register.c'), compiler, work: join(work, 'built', 'register'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!shifts.error, `the function that changes a register builds with ${compiler.name}${shifts.error ? `: ${shifts.error}` : ''}`);
// and a function with a branch made-up calls almost never take, from a file of its own
const rare = await matchFile({
  file: join(HERE, 'aim.c'), compiler, work: join(work, 'built', 'aim'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!rare.error, `the function with a rare branch builds with ${compiler.name}${rare.error ? `: ${rare.error}` : ''}`);
// and a function whose last branch goes by a value it keeps on its own stack, from a file of its own
const stashing = await matchFile({
  file: join(HERE, 'kept.c'), compiler, work: join(work, 'built', 'kept'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!stashing.error && stashing.functions.find(f => f.name === 'Stash')?.length <= 0x80, `the function that keeps a value on its stack builds with ${compiler.name} and fits its place${stashing.error ? `: ${stashing.error}` : ''}`);
// and a function that tests the same place twice with a store through a pointer between, from a file of its own
const settling = await matchFile({
  file: join(HERE, 'settled.c'), compiler, work: join(work, 'built', 'settled'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!settling.error && ['Settle', 'Reach'].every(name => settling.functions.find(f => f.name === name)?.length <= 0x80), `the functions that test the same place twice and a place worked out from two values build with ${compiler.name} and fit their places${settling.error ? `: ${settling.error}` : ''}`);
// and a function whose last way only a place that wraps round takes, from a file of its own
const wrapping = await matchFile({
  file: join(HERE, 'wrapped.c'), compiler, work: join(work, 'built', 'wrapped'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!wrapping.error && wrapping.functions.find(f => f.name === 'Wrap')?.length <= 0x80, `the function that tests a place that wraps round builds with ${compiler.name} and fits its place${wrapping.error ? `: ${wrapping.error}` : ''}`);
// and a function that reads a register of the hardware through a pointer, from a file of its own
const showing = await matchFile({
  file: join(HERE, 'shown.c'), compiler, work: join(work, 'built', 'shown'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!showing.error && showing.functions.find(f => f.name === 'Peer')?.length <= 0x80, `the function that reads a register through a pointer builds with ${compiler.name} and fits its place${showing.error ? `: ${showing.error}` : ''}`);
// and a function that takes seven arguments, one pointing into its own stack arguments, from a file of its own
const stackArgs = await matchFile({
  file: join(HERE, 'stacked.c'), compiler, work: join(work, 'built', 'stacked'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!stackArgs.error && stackArgs.functions.find(f => f.name === 'StackArgs')?.length <= 0x80, `the function that takes seven arguments builds with ${compiler.name} and fits its place${stackArgs.error ? `: ${stackArgs.error}` : ''}`);
// and a function that tests a word with bits set, turned round and cleared, from a file of its own
const stamping = await matchFile({
  file: join(HERE, 'stamped.c'), compiler, work: join(work, 'built', 'stamped'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!stamping.error && stamping.functions.find(f => f.name === 'Stamp')?.length <= 0x80, `the function that tests a word with bits set builds with ${compiler.name} and fits its place${stamping.error ? `: ${stamping.error}` : ''}`);
// and two functions, one of which acts on what the other gives back, from a file of their own
const answering = await matchFile({
  file: join(HERE, 'answered.c'), compiler, work: join(work, 'built', 'answered'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!answering.error && ['Ask', 'Judge'].every(name => answering.functions.find(f => f.name === name)?.length <= 0x80), `the function that acts on what another gives back builds with ${compiler.name} and fits its place${answering.error ? `: ${answering.error}` : ''}`);
// and a function that goes through a list of pointers to structs, from a file of its own
const listed = await matchFile({
  file: join(HERE, 'through.c'), compiler, work: join(work, 'built', 'through'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!listed.error, `the function that goes through a list of pointers builds with ${compiler.name}${listed.error ? `: ${listed.error}` : ''}`);
// and a function that reads through a pointer the game keeps to a table in the cartridge, from a file of its own
const tabled = await matchFile({
  file: join(HERE, 'table.c'), compiler, work: join(work, 'built', 'table'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!tabled.error, `the function that reads through a pointer to a table in the cartridge builds with ${compiler.name}${tabled.error ? `: ${tabled.error}` : ''}`);
// and a function that writes through a pointer in the struct it's given, from a file of its own
const spilled = await matchFile({
  file: join(HERE, 'inside.c'), compiler, work: join(work, 'built', 'inside'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!spilled.error && spilled.functions.find(f => f.name === 'Pour')?.length <= 0x1000 - (INSIDE.Pour - 0x08000000), `the function that writes through a pointer in its struct builds with ${compiler.name} and fits the cartridge${spilled.error ? `: ${spilled.error}` : ''}`);
const chained = await matchFile({
  file: join(HERE, 'chain.c'), compiler, work: join(work, 'built', 'chain'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!chained.error && ['Span', 'Walk'].every(name => chained.functions.find(f => f.name === name)?.length <= 0x80), `the functions that check cancelled sums and four-element pointer chains build with ${compiler.name} and fit their places${chained.error ? `: ${chained.error}` : ''}`);
// and a function that tests a value worked out by multiplying values it reads, from a file of its own
const multiplying = await matchFile({
  file: join(HERE, 'multiplied.c'), compiler, work: join(work, 'built', 'multiplied'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!multiplying.error && multiplying.functions.find(f => f.name === 'Slope')?.length <= 0x80 && /\tmul\t/.test(readFileSync(join(work, 'built', 'multiplied.s'), 'utf8')), `the function that tests a product builds with ${compiler.name}, multiplies and fits its place${multiplying.error ? `: ${multiplying.error}` : ''}`);
// and a function that tests two divisions' answers against each other, from a file of its own
const stepping = await matchFile({
  file: join(HERE, 'stepped.c'), compiler, work: join(work, 'built', 'stepped'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!stepping.error && stepping.functions.find(f => f.name === 'Step')?.length <= 0x80 && (readFileSync(join(work, 'built', 'stepped.s'), 'utf8').match(/bl\tDiv/g) ?? []).length === 2, `the function that tests two divisions builds with ${compiler.name}, divides twice through the BIOS and fits its place${stepping.error ? `: ${stepping.error}` : ''}`);
// and a function that tests a character's place against a hook's on the screen, from a file of its own
const catching = await matchFile({
  file: join(HERE, 'caught.c'), compiler, work: join(work, 'built', 'caught'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!catching.error && catching.functions.find(f => f.name === 'Catch')?.length <= 0x80, `the function that tests a place against a hook's builds with ${compiler.name} and fits its place${catching.error ? `: ${catching.error}` : ''}`);
// and a function that goes round a loop once for each of two characters, testing each one's bits of a byte by the
// loop's count, from a file of its own
const looping = await matchFile({
  file: join(HERE, 'looped.c'), compiler, work: join(work, 'built', 'looped'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!looping.error && looping.functions.find(f => f.name === 'Ride')?.length <= 0x80 && /\t(asr|lsr)\tr\d, r\d, r\d\r?\n/.test(readFileSync(join(work, 'built', 'looped.s'), 'utf8')), `the function that goes round a loop for two characters builds with ${compiler.name}, shifts by a register and fits its place${looping.error ? `: ${looping.error}` : ''}`);
const copy = join(work, 'cartridge.gba');
// and a function that reads a number far into a list a table in the cartridge points to, from a file of its own
const reaching = await matchFile({
  file: join(HERE, 'far.c'), compiler, work: join(work, 'built', 'far'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!reaching.error, `the function that reads far into one of a table's lists builds with ${compiler.name}${reaching.error ? `: ${reaching.error}` : ''}`);
writeFileSync(copy, withFar(withLooped(withCaught(withStepped(withMultiplied(withChain(withStackArgs(withShown(withAnswered(withStamped(withWrapped(withSettled(withKept(withLinked(withInside(withTable(withThrough(withPeek(withTwice(withTurn(withAimed(withRegister(withVideo(withGives(withDivision(cartridge(assembly), readFileSync(join(work, 'built', 'bios.s'), 'utf8')), readFileSync(join(work, 'built', 'gives.s'), 'utf8')), readFileSync(join(work, 'built', 'video.s'), 'utf8')), readFileSync(join(work, 'built', 'register.s'), 'utf8')), readFileSync(join(work, 'built', 'aim.s'), 'utf8'))))), readFileSync(join(work, 'built', 'through.s'), 'utf8')), readFileSync(join(work, 'built', 'table.s'), 'utf8')), readFileSync(join(work, 'built', 'inside.s'), 'utf8'))), readFileSync(join(work, 'built', 'kept.s'), 'utf8')), readFileSync(join(work, 'built', 'settled.s'), 'utf8')), readFileSync(join(work, 'built', 'wrapped.s'), 'utf8')), readFileSync(join(work, 'built', 'stamped.s'), 'utf8')), readFileSync(join(work, 'built', 'answered.s'), 'utf8')), readFileSync(join(work, 'built', 'shown.s'), 'utf8')), readFileSync(join(work, 'built', 'stacked.s'), 'utf8')), readFileSync(join(work, 'built', 'chain.s'), 'utf8')), readFileSync(join(work, 'built', 'multiplied.s'), 'utf8')), readFileSync(join(work, 'built', 'stepped.s'), 'utf8')), readFileSync(join(work, 'built', 'caught.s'), 'utf8')), readFileSync(join(work, 'built', 'looped.s'), 'utf8')), readFileSync(join(work, 'built', 'far.s'), 'utf8')));

// what git says has changed in the repository, to see that nothing the check keeps is among it
const changed = () => execFileSync('git', ['status', '--porcelain', '--untracked-files=all'], { cwd: REPO, encoding: 'utf8' });
const before = changed();

const { original, start, stack } = await openOriginal(copy, 2);
check(stack >= 0x03007000 && stack < 0x03008000, `the original's functions are called on the game's own stack, at 0x0${stack.toString(16).toUpperCase()}`);
// the program as it is, or with one thing replaced, in a folder of its own
let variants = 0;
const program = (...replaced) => {
  if (!replaced.length) return join(HERE, 'program.c');
  const folder = join(work, `changed-${++variants}`);
  cpSync(HERE, folder, { recursive: true });
  let source = readFileSync(join(HERE, 'program.c'), 'utf8');
  for (const [from, to] of replaced) {
    if (!source.includes(from)) throw new Error(`The program has no "${from}" for the test to change.`);
    source = source.replace(from, to);
  }
  writeFileSync(join(folder, 'program.c'), source);
  return join(folder, 'program.c');
};
// how long the cartridge's functions are, as a game's code map says it
const lengths = new Map([...reaching.functions.filter(f => FAR[f.name]).map(f => [FAR[f.name], f.length]), ...looping.functions.filter(f => LOOPED[f.name]).map(f => [LOOPED[f.name], f.length]), ...catching.functions.filter(f => CAUGHT[f.name]).map(f => [CAUGHT[f.name], f.length]), ...stepping.functions.filter(f => STEPPED[f.name]).map(f => [STEPPED[f.name], f.length]), ...multiplying.functions.filter(f => MULTIPLIED[f.name]).map(f => [MULTIPLIED[f.name], f.length]), ...chained.functions.filter(f => CHAIN[f.name]).map(f => [CHAIN[f.name], f.length]), ...stackArgs.functions.filter(f => STACK_ARGS[f.name]).map(f => [STACK_ARGS[f.name], f.length]), ...showing.functions.filter(f => SHOWN[f.name]).map(f => [SHOWN[f.name], f.length]), ...answering.functions.filter(f => ANSWERED[f.name]).map(f => [ANSWERED[f.name], f.length]), ...stamping.functions.filter(f => STAMPED[f.name]).map(f => [STAMPED[f.name], f.length]), ...wrapping.functions.filter(f => WRAPPED[f.name]).map(f => [WRAPPED[f.name], f.length]), ...settling.functions.filter(f => SETTLED[f.name]).map(f => [SETTLED[f.name], f.length]), ...stashing.functions.filter(f => KEPT[f.name]).map(f => [KEPT[f.name], f.length]), ...spilled.functions.filter(f => INSIDE[f.name]).map(f => [INSIDE[f.name], f.length]), ...listed.functions.filter(f => THROUGH[f.name]).map(f => [THROUGH[f.name], f.length]), ...tabled.functions.filter(f => TABLE[f.name]).map(f => [TABLE[f.name], f.length]), ...rare.functions.filter(f => AIMED[f.name]).map(f => [AIMED[f.name], f.length]), ...first.functions.map(f => [FUNCTIONS[f.name], f.length]), ...divides.functions.filter(f => DIVIDES[f.name]).map(f => [DIVIDES[f.name], f.length]), ...gives.functions.filter(f => GIVES[f.name]).map(f => [GIVES[f.name], f.length]), ...looks.functions.filter(f => VIDEO[f.name]).map(f => [VIDEO[f.name], f.length]), ...shifts.functions.filter(f => REGISTER[f.name]).map(f => [REGISTER[f.name], f.length])]);
const sizeOf = address => lengths.get(address) ?? null;
const checking = async (file, options = {}, more = {}) => {
  const result = await checkFile({
    original, start, copy, file, addressOf, sizeOf, options: { calls: CALLS, seconds: 1, ...options }, ...more,
  });
  return { ...result, by: Object.fromEntries((result.functions ?? []).map(f => [f.name, f])) };
};
const sameBut = (result, names) => Object.keys(FUNCTIONS).every(name => names.includes(name) || result.by[name]?.kind === 'same');

try {
  const right = await checking(program());
  check(!right.error && !right.missing, `the twins build${right.error ? `: ${right.error}` : ''}`);
  for (const name of Object.keys(FUNCTIONS)) {
    check(right.by[name]?.kind === 'same' && right.by[name].compared === CALLS, `${name} leaves the same memory over ${CALLS} calls${right.by[name]?.kind === 'same' ? '' : `: ${right.by[name]?.line}`}`);
  }

  check(Object.keys(FUNCTIONS).every(name => right.by[name]?.whole === true), `and their calls took every path of the original's, which makes each a proof${Object.keys(FUNCTIONS).filter(name => right.by[name]?.whole !== true).map(name => `: ${name}, ${right.by[name]?.line}`).join('')}`);
  const still = await checking(program(), { changes: false });
  check(still.by.Fall?.kind === 'same' && still.by.Fall.whole === false && /left out/.test(still.by.Fall.line) && /never taken|always taken/.test(still.by.Fall.line),
    `calls that never take a branch of the original's leave the same memory and are no proof: ${still.by.Fall?.line}`);
  const unmapped = await checking(program(), {}, { sizeOf: () => null });
  check(unmapped.by.Step?.kind === 'same' && unmapped.by.Step.whole === false, 'and neither is a function the code map doesn\'t have');

  console.log('A twin with > turned to >=:');
  const spoiled = program(['if (y > FLOOR)', 'if (y >= FLOOR)']);
  const untouched = await checking(spoiled, { changes: false });
  check(untouched.by.Fall?.kind === 'same', 'isn\'t found while nothing the function reads is changed');
  const found = await checking(spoiled);
  check(found.by.Fall?.kind === 'differs' && /at 0x0300010[0-7], in the work memory/.test(found.by.Fall.line), `is found once it is: ${found.by.Fall?.line}`);
  check(sameBut(found, ['Fall']), 'and every other twin is still the same');
  const again = await checking(spoiled);
  check(again.by.Fall?.line === found.by.Fall?.line, 'the same seed finds it at the same call');
  const other = await checking(spoiled, { seed: 7 });
  check(other.by.Fall?.kind === 'differs', 'and another seed finds it too');

  console.log('The call a twin differs at, kept and made again by itself:');
  const differed = found.by.Fall?.began, callsAt = join(work, 'calls');
  check(differed?.start?.length === IMAGE && differed.number >= 1 && Array.isArray(differed.args) && Array.isArray(differed.changed) && right.by.Fall?.began === undefined,
    'a run gives what that call started from, the memory, what it was given and what was changed for it, and gives none for a twin that is the same');
  keepCall(callsAt, 'Fall', { ...differed, name: 'Fall' });
  const read = readCall(callsAt, 'Fall');
  const rest = ({ start: memory, ...others }) => JSON.stringify(others);
  check(read?.start.equals(differed.start) && rest(read) === rest({ ...differed, name: 'Fall' }) && readCall(callsAt, 'Step') === null,
    'kept in a folder and read back it\'s the same call, and a function with none kept has none');
  // how many calls the original makes, to see that one call is all a replay makes
  let made = 0;
  const calling = original.call.bind(original);
  original.call = asked => {
    made++;
    return calling(asked);
  };
  const replayed = await checking(spoiled, {}, { only: FUNCTIONS.Fall, replay: read });
  check(made === 1 && replayed.functions?.length === 1 && replayed.by.Fall?.replayed === true, `made again, the original is called once, and no other function is: ${made} call${made === 1 ? '' : 's'}`);
  check(replayed.by.Fall?.kind === 'differs' && replayed.by.Fall.line === found.by.Fall.line, `and it says the difference the run said: ${replayed.by.Fall?.line ?? replayed.error}`);
  made = 0;
  const mended = await checking(program(), {}, { only: FUNCTIONS.Fall, replay: read });
  check(made === 1 && mended.by.Fall?.kind === 'same' && /^call [\d,]+, Fall\(.*: the twin leaves the same memory as the original/.test(mended.by.Fall.line), `with the twin put right, the same call leaves the same memory: ${mended.by.Fall?.line ?? mended.error}`);
  check(mended.by.Fall?.whole === undefined && mended.by.Fall?.compared === undefined && mended.by.Fall?.ran === undefined, 'which is one call and no proof: nothing says its paths were taken');
  delete original.call;
  const stale = await checking(spoiled, {}, { only: FUNCTIONS.Fall, replay: { ...read, sp: 0x03007E00 } });
  check(stale.by.Fall?.kind === 'stale', `and a call kept by a build with the console's stack isn't made again by one without: ${stale.by.Fall?.line ?? stale.error}`);

  console.log('Two runs, each taking a way of a branch the other never takes:');
  // from the memory of power-on, nothing changed, the ball never gets past the floor; from the same memory with it
  // high and falling, it always does
  const high = Buffer.from(start);
  high.writeInt16LE(200, inImage(NAMED.get('gBall') + 2));
  high.writeInt16LE(3, inImage(NAMED.get('gBall') + 4));
  const under = await checking(program(), { changes: false });
  const over = await checking(program(), { changes: false, seed: 2 }, { start: high });
  check(under.by.Fall?.kind === 'same' && under.by.Fall.whole === false && over.by.Fall?.kind === 'same' && over.by.Fall.whole === false, `each run alone leaves the same memory and leaves a way out: ${under.by.Fall?.line}; ${over.by.Fall?.line}`);
  const firstRun = [{ seed: 1, calls: under.by.Fall?.compared, ran: under.by.Fall?.ran ?? [] }];
  const both = await checking(program(), { changes: false, seed: 2 }, { start: high, earlier: address => (address === FUNCTIONS.Fall ? firstRun : []) });
  check(both.by.Fall?.whole === true && JSON.stringify(both.by.Fall.runs) === JSON.stringify([[1, CALLS], [2, CALLS]]) && /with the calls of seed 1 before it, 800 in all/.test(both.by.Fall.line), `with the first run's ways, the second takes every path, a proof over both runs: ${both.by.Fall?.line}`);
  const wrongBoth = await checking(spoiled, {}, { earlier: address => (address === FUNCTIONS.Fall ? firstRun : []) });
  check(wrongBoth.by.Fall?.kind === 'differs' && wrongBoth.by.Fall.whole === undefined && wrongBoth.by.Fall.runs === undefined, `and a run that finds a twin different is no part of one, whatever runs came before it: ${wrongBoth.by.Fall?.line}`);

  console.log('A byte written to video memory:');
  const plain = await checking(program(['VIDEO8(TILES + at, colour);', 'gba_vram[at] = colour;']));
  check(plain.by.Paint?.kind === 'differs' && /at 0x060000[0-9A-F]{2}, in the video memory/.test(plain.by.Paint.line), `a twin that writes one byte of a background tile differs, as the console writes two: ${plain.by.Paint?.line}`);
  const sprite = await checking(program(['VIDEO8(SPRITE_TILES + at, colour);', 'gba_vram[SPRITE_TILES - TILES + at] = colour;']));
  check(sprite.by.Paint?.kind === 'differs' && /at 0x060100[0-9A-F]{2}, in the video memory/.test(sprite.by.Paint.line), `and one that writes a sprite's tile differs, as the console drops it: ${sprite.by.Paint?.line}`);
  check(sameBut(plain, ['Paint']) && sameBut(sprite, ['Paint']), 'and every other twin is still the same');

  console.log('A byte written through a pointer into the palette, video memory or the sprites\' list:');
  // the pointer the program keeps, led into each memory, and the frame, whose lowest byte is written there
  const pointed = address => {
    const image = Buffer.from(start);
    image.writeUInt32LE(address, inImage(NAMED.get('gMark')));
    image.writeUInt32LE(0x5A, inImage(NAMED.get('gFrame')));
    return image;
  };
  const MARKS = [[0x05000011, 'the palette, which writes it to both bytes of its halfword'], [0x06000021, 'a background tile, which does the same'], [0x06010031, 'a sprite tile, which drops it'], [0x07000041, 'the sprites\' list, which drops it too']];
  for (const [address, what] of MARKS) {
    const marked = await checking(join(HERE, 'video.c'), { changes: false }, { start: pointed(address), only: VIDEO.Mark });
    check(marked.by.Mark?.kind === 'same' && marked.by.Mark.compared === CALLS, `a twin that writes it as plain memory leaves what the console leaves at 0x0${address.toString(16).toUpperCase()}, in ${what}${marked.by.Mark?.kind === 'same' ? '' : `: ${marked.by.Mark?.line ?? marked.error}`}`);
  }
  const asWritten = await checking(join(HERE, 'video.c'), { changes: false }, { start: pointed(0x06000021), only: VIDEO.Mark, build: openBuild({ root: HERE, bytes: false }) });
  check(asWritten.by.Mark?.kind === 'differs' && /at 0x0600002[01], in the video memory/.test(asWritten.by.Mark.line), `which a twin built to write it as written doesn't: ${asWritten.by.Mark?.line ?? asWritten.error}`);

  console.log('A shared library, its copies made as they are asked for:');
  // a file of a game that calls one of a library in a folder of its own, which includes a header beside it, each built
  // from a copy in a third folder, as a check of some of a version's files makes them (#2742)
  const parts = join(work, 'library'), [ofGame, ofLibrary, ofCopies] = ['game', 'library', 'copies'].map(name => join(parts, name));
  for (const folder of [ofGame, ofLibrary, ofCopies]) mkdirSync(folder, { recursive: true });
  const caller = join(ofGame, 'caller.c'), callee = join(ofLibrary, 'callee.c');
  writeFileSync(caller, '#include "gba.h"\n\nunsigned callee(unsigned n);\n\n/** Caller, 0x08000200: one more than the library gives. */\nunsigned Caller(unsigned n) {\n  return callee(n) + 1;\n}\n');
  writeFileSync(join(ofLibrary, 'beside.h'), '#define BESIDE 7\n');
  writeFileSync(callee, '#include "gba.h"\n#include "beside.h"\n\n/** callee, 0x08000240: seven more. */\nunsigned callee(unsigned n) {\n  return n + BESIDE;\n}\n');
  const copied = new Map(), copies = {
    get: file => copied.get(file), has: file => copied.has(file), keys: () => copied.keys(),
    ensure: async file => {
      if (!copied.has(file)) copied.set(file, join(ofCopies, basename(file)));
      cpSync(file, copied.get(file));
      return copied.get(file);
    },
  };
  const libraried = openBuild({ root: ofGame, files: [caller, callee], definedIn: new Map([['Caller', new Set([caller])], ['callee', new Set([callee])]]), stacked: copies });
  const ofTheLibrary = await libraried.unit(callee), together = await libraried.link({ file: caller, addressOf: () => null });
  check(!ofTheLibrary.error, `the library's file builds with the header beside it${ofTheLibrary.error ? `: ${ofTheLibrary.error}` : ''}`);
  const unmade = JSON.stringify(together.imports ?? []).includes('"callee"');
  check(!together.error && !unmade, `and the game's file is linked with it${together.error ? `: ${together.error}` : unmade ? ', though it was left as a function nothing built defines' : ''}`);

  console.log('A register of the hardware, changed:');
  const shifted = await checking(join(HERE, 'register.c'));
  check(shifted.by.Shift?.kind === 'same' && shifted.by.Shift.compared === CALLS, `each call of the twin starts from the hardware the original's does, as the kit's registers are put back${shifted.by.Shift?.kind === 'same' ? '' : `: ${shifted.by.Shift?.line ?? shifted.error}`}`);
  check(shifted.by.Bias?.kind === 'same' && shifted.by.Bias.compared === CALLS, `a twin that keeps the console's registers itself, in console_io, starts each call from the original's${shifted.by.Bias?.kind === 'same' ? '' : `: ${shifted.by.Bias?.line ?? shifted.error}`}`);
  check(shifted.by.Await?.kind === 'unchecked' && /a DMA the console's clock started wrote memory/.test(shifted.by.Await.line), `and a call in which a DMA the V-blank started writes memory is set aside, as a twin has no clock: ${shifted.by.Await?.line ?? shifted.error}`);
  check(shifted.by.Fetch?.kind !== 'same' && /left for 0x00000100, where a twin can't follow/.test(shifted.by.Fetch?.line ?? ''), `and so is one whose DMA copies from the BIOS, which a DMA can't read: ${shifted.by.Fetch?.line ?? shifted.error}`);
  check(shifted.by.Ready?.kind === 'same' && shifted.by.Ready.whole === true, `a call reads the line count and the V-blank as it started, as a twin with no clock does, and some calls start outside the V-blank, so every path is taken: ${shifted.by.Ready?.line ?? shifted.error}`);
  check(shifted.by.Picture?.kind === 'same' && shifted.by.Picture.whole === true, `and one that adds 228 to a line of the picture takes that way too, as a call outside the V-blank starts on one: ${shifted.by.Picture?.line ?? shifted.error}`);
  check(shifted.by.Mode?.kind === 'same' && shifted.by.Mode.compared === CALLS, `a twin that reads the display's control through the kit's display registers starts each call from the original's, as the console set it at power-on${shifted.by.Mode?.kind === 'same' ? '' : `: ${shifted.by.Mode?.line ?? shifted.error}`}`);

  console.log('What the link port received and SIOCNT, in ARM code:');
  const link = { isArm: address => address === LINKED.Linked || address === LINKED.Slot, sizeOf: address => (address === LINKED.Linked || address === LINKED.Slot ? LINKED_LENGTH : sizeOf(address)) };
  const linked = await checking(join(HERE, 'link.c'), {}, link);
  check(linked.by.Linked?.kind === 'same' && linked.by.Linked.compared === CALLS && linked.by.Linked.whole === true, `a function that reads what the first console sent is given other values there, the mark its ARM code compares with among them, so every path is taken, and its twin leaves the same memory: ${linked.by.Linked?.line ?? linked.error}`);
  check(linked.by.Slot?.kind === 'same' && linked.by.Slot.compared === CALLS && linked.by.Slot.whole === true, `and a function that reads SIOCNT (0x04000128) is given other slot values there too, so every path is taken, and its twin leaves the same memory: ${linked.by.Slot?.line ?? linked.error}`);
  const otherMark = join(work, `changed-${++variants}`);
  cpSync(HERE, otherMark, { recursive: true });
  writeFileSync(join(otherMark, 'link.c'), readFileSync(join(HERE, 'link.c'), 'utf8').replace('== 0xFEFE', '== 0xFEFF').replace('== 2)', '== 3)'));
  const mismarked = await checking(join(otherMark, 'link.c'), {}, link);
  check(mismarked.by.Linked?.kind === 'differs', `and a twin that waits for another mark differs: ${mismarked.by.Linked?.line ?? mismarked.error}`);
  check(mismarked.by.Slot?.kind === 'differs', `and a twin that checks another SIOCNT slot differs: ${mismarked.by.Slot?.line ?? mismarked.error}`);

  console.log('A word read where none starts, in ARM code:');
  const arm = { isArm: address => address === TURN.Turn, sizeOf: address => (address === TURN.Turn ? TURN_LENGTH : sizeOf(address)) };
  const turned = await checking(join(HERE, 'turn.c'), {}, arm);
  check(turned.by.Turn?.kind === 'same' && turned.by.Turn.compared === CALLS && turned.by.Turn.whole === true, `a twin that says dp:unaligned, and turns the word as the processor does, has every call compared, and leaves the same memory${turned.by.Turn?.kind === 'same' ? '' : `: ${turned.by.Turn?.line ?? turned.error}`}`);
  const plainRead = join(work, `changed-${++variants}`);
  cpSync(HERE, plainRead, { recursive: true });
  writeFileSync(join(plainRead, 'turn.c'), readFileSync(join(HERE, 'turn.c'), 'utf8').replace('u32 word = *(volatile u32 *)0x03000020;\n  *(volatile u32 *)0x03000024 = word >> 16 | word << 16;', '*(volatile u32 *)0x03000024 = *(volatile u32 *)0x03000022;'));
  const misread = await checking(join(plainRead, 'turn.c'), {}, arm);
  check(misread.by.Turn?.kind === 'differs', `one that reads it as C would differs: ${misread.by.Turn?.line ?? misread.error}`);
  const unmarked = join(work, `changed-${++variants}`);
  cpSync(HERE, unmarked, { recursive: true });
  writeFileSync(join(unmarked, 'turn.c'), readFileSync(join(HERE, 'turn.c'), 'utf8').replace(', dp:unaligned:', ':'));
  const aside = await checking(join(unmarked, 'turn.c'), {}, arm);
  check(aside.by.Turn?.kind !== 'same' && /where a twin can't follow/.test(aside.by.Turn?.line ?? ''), `and without the mark its calls are set aside, as before: ${aside.by.Turn?.line ?? aside.error}`);

  console.log('A routine that takes and gives in registers no C function uses:');
  const peek = { sizeOf: address => (address === PEEK.Peek ? PEEK_LENGTH : address === PEEK.Spill ? SPILL_LENGTH : sizeOf(address)) };
  const peeked = await checking(join(HERE, 'peek.c'), {}, peek);
  check(peeked.by.Peek?.kind === 'same' && peeked.by.Peek.compared === CALLS && peeked.by.Peek.whole === true, `a twin whose comment says it takes r2 and gives r3, dp:registers, leaves the same memory and gives back the same in r3${peeked.by.Peek?.kind === 'same' ? '' : `: ${peeked.by.Peek?.line ?? peeked.error}`}`);
  const reworded = (from, to) => {
    const folder = join(work, `changed-${++variants}`);
    cpSync(HERE, folder, { recursive: true });
    writeFileSync(join(folder, 'peek.c'), readFileSync(join(HERE, 'peek.c'), 'utf8').replace(from, to));
    return join(folder, 'peek.c');
  };
  const asC = await checking(reworded(', dp:registers r3 = Peek((const unsigned char *)r2)', ''), {}, peek);
  check(asC.by.Peek?.kind !== 'same' && asC.by.Peek?.kind !== undefined, `without it, it's called as C calls a function, from r0, and isn't the same: ${asC.by.Peek?.line ?? asC.error}`);
  const off = await checking(reworded('r3 = Peek((const unsigned char *)r2)', 'r3 = Peek((const unsigned char *)r2) + 1'), {}, peek);
  check(off.by.Peek?.kind === 'differs' && /in r3, as its comment's dp:registers r3 = /.test(off.by.Peek.line), `and with a line that works it out wrong, it differs in r3: ${off.by.Peek?.line ?? off.error}`);
  check(peeked.by.Spill?.kind === 'same' && peeked.by.Spill.compared === CALLS && peeked.by.Spill.whole === true, `one whose comment says it takes r4 and r5 and gives nothing back leaves the same memory${peeked.by.Spill?.kind === 'same' ? '' : `: ${peeked.by.Spill?.line ?? peeked.error}`}`);
  const fromR0 = await checking(reworded(', dp:registers Spill(r4, r5)', ''), {}, peek);
  check(fromR0.by.Spill?.kind !== 'same' && fromR0.by.Spill?.kind !== undefined, `and without it, it's called from r0 and r1 and isn't the same: ${fromR0.by.Spill?.line ?? fromR0.error}`);

  console.log('A routine the code map holds as two functions, a Thumb start and the ARM code it goes on into:');
  const isArm = armIn(readFileSync(copy));
  check(!isArm(TWICE.Twice) && isArm(TWICE_PIECES[1].address) && isArm(TURN.Turn), 'its Thumb start is called as Thumb, though the words after it look like ARM, and its ARM part is ARM');
  const pieces = {
    isArm, sizeOf: address => TWICE_PIECES.find(piece => piece.address === address)?.size ?? sizeOf(address),
    runOf: twin => (throughOf(twin, TWICE_PIECES) === null ? null : runIn(TWICE_PIECES, twin.address, throughOf(twin, TWICE_PIECES))),
  };
  const twice = await checking(join(HERE, 'twice.c'), {}, pieces);
  check(twice.by.Twice?.kind === 'same' && twice.by.Twice.whole === true && twice.by.Twice.run?.join() === TWICE_PIECES.map(piece => piece.address).join(), `a twin that says how long the routine is, dp:run, leaves the same memory, its calls took every path of both, each read as the code it is, and it's the twin of both${twice.by.Twice?.kind === 'same' ? `: ${twice.by.Twice.line}` : `: ${twice.by.Twice?.line ?? twice.error}`}`);
  const longer = join(work, `changed-${++variants}`);
  cpSync(HERE, longer, { recursive: true });
  writeFileSync(join(longer, 'twice.c'), readFileSync(join(HERE, 'twice.c'), 'utf8').replace('dp:run 28', 'dp:run 30'));
  const unended = await checking(join(longer, 'twice.c'), {}, pieces);
  check(unended.by.Twice?.run === undefined, `one whose length ends in the middle of a function is the twin of its first alone: ${unended.by.Twice?.line ?? unended.error}`);

  console.log('A byte read from video memory:');
  const looked = await checking(join(HERE, 'video.c'));
  check(looked.by.Look?.kind === 'same' && looked.by.Look.compared === CALLS, `a twin that reads it where the kit keeps it is the same over every call, with the byte changed for some of them${looked.by.Look?.kind === 'same' ? '' : `: ${looked.by.Look?.line ?? looked.error}`}`);

  console.log('A function that divides through the BIOS:');
  const divided = await checking(join(HERE, 'bios.c'));
  check(divided.by.Share?.kind === 'same' && divided.by.Share.compared === CALLS && divided.by.Share.whole === true, `the original is followed into the BIOS and back, and its twin, which divides itself, leaves the same memory over every call${divided.by.Share?.kind === 'same' ? '' : `: ${divided.by.Share?.line ?? divided.error}`}`);
  const shared = join(work, `changed-${++variants}`);
  cpSync(HERE, shared, { recursive: true });
  writeFileSync(join(shared, 'bios.c'), readFileSync(join(HERE, 'bios.c'), 'utf8').replace('gFrame = Div(total, gSteps[kind & 3]);', 'gFrame = Div(total, gSteps[kind & 3]) + 1;'));
  const halved = await checking(join(shared, 'bios.c'));
  check(halved.by.Share?.kind === 'differs' && /at 0x0300002[0-3], in the work memory/.test(halved.by.Share.line), `and a wrong twin of it is found: ${halved.by.Share?.line ?? halved.error}`);

  // an answer its caller keeps on the stack, 24 bytes over where the call starts: the BIOS does its work on the game's
  // stack, under the call's, so what the function writes over it is the function's, not the BIOS's to put back (#2151)
  await original.set(start);
  const answerAt = stack + 24, answerWas = start.readUInt32LE(inImage(answerAt));
  const added = await original.call({ address: DIVIDES.ShareTo | 1, args: [90, 1, answerAt], changes: [], limit: 100000 });
  const answered = Buffer.from(start);
  for (const run of added.runs) run.bytes.copy(answered, run.at);
  check(added.ended === 0 && answered.readUInt32LE(inImage(answerAt)) === (answerWas + 45) >>> 0, `and what a function that divides writes to an answer its caller keeps on the stack is seen: ${added.ended === 0 ? `0x${answered.readUInt32LE(inImage(answerAt)).toString(16)} there, from 0x${answerWas.toString(16)}` : `the call ended with ${added.ended}`}`);

  // and one it keeps where the BIOS's own stack is, which the BIOS writes over as it divides: no twin can know what's
  // left there, so the call is set aside, named by the place; a little under that stack, it's compared (#2524)
  const biosPlace = 0x03007FD8, underPlace = 0x03007F40;
  await original.set(start);
  const overBios = await original.call({ address: DIVIDES.ShareTo | 1, args: [90, 1, biosPlace], changes: [], limit: 100000 });
  check(overBios.ended === 2 && overBios.leftFor === biosPlace, `a call that writes where the BIOS kept its own stack is one a twin can't follow: it ended with ${overBios.ended}, for 0x0${overBios.leftFor.toString(16).toUpperCase()}`);
  await original.set(start);
  const underBios = await original.call({ address: DIVIDES.ShareTo | 1, args: [90, 1, underPlace], changes: [], limit: 100000 });
  check(underBios.ended === 0 && underBios.runs.some(run => run.at <= inImage(underPlace) && run.at + run.bytes.length > inImage(underPlace)), `and one that writes under what it used is compared: it ended with ${underBios.ended}`);

  console.log('A twin that gives back nothing:');
  // which of the cartridge's functions give back what a caller uses, read from the callers' instructions
  const givesBack = givesBackUsed(readFileSync(copy), [...lengths].map(([address, size]) => ({ address, size })));
  check(givesBack(GIVES.Count) !== null && givesBack(FUNCTIONS.Step) === null && givesBack(GIVES.Keep) === null, 'the callers\' instructions say Count gives back what its caller uses, and nothing is said of a function nothing uses the value of');
  const counted = await checking(join(HERE, 'gives.c'), {}, { givesBack });
  check(counted.by.Count?.kind === 'same' && counted.by.Keep?.kind === 'same', `a twin that gives back what the original does is the same${counted.by.Count?.kind === 'same' ? '' : `: ${counted.by.Count?.line ?? counted.error}`}`);
  const silent = join(work, `changed-${++variants}`);
  cpSync(HERE, silent, { recursive: true });
  writeFileSync(join(silent, 'gives.c'), readFileSync(join(HERE, 'gives.c'), 'utf8')
    .replace('u32 Count(void) {\n  return ++gFrame;', 'void Count(void) {\n  ++gFrame;')
    .replace('gBall.hits = Count();', 'Count();\n  gBall.hits = gFrame;'));
  const unchecked = await checking(join(silent, 'gives.c'));
  check(unchecked.by.Count?.kind === 'same', 'a twin that gives back nothing leaves the same memory, which alone would pass it, as it passed 0x08011DBC of the pilot');
  const caught = await checking(join(silent, 'gives.c'), {}, { givesBack });
  check(caught.by.Count?.kind === 'differs' && /gives back nothing/.test(caught.by.Count.line) && new RegExp(`0x0${(GIVES.Keep).toString(16).toUpperCase().slice(0, 5)}`).test(caught.by.Count.line), `and it differs once the check reads what its caller does with r0: ${caught.by.Count?.line ?? caught.error}`);

  // a flag among others, read as a halfword and masked: aimed at, only its bit changes, where the nearest number,
  // 0xFFFF below 0x0001, sets the others too (#1570)
  const flag = sourceFor(0x0001, 2, 0, [[5, 0x100]], value => value !== 0, 0);
  check(flag === 0x0101, `a flag aimed at changes only its own bit: 0x${flag?.toString(16)}`);

  console.log('A branch made-up calls almost never take:');
  const unaimed = await checking(join(HERE, 'aim.c'), { aim: false });
  check(unaimed.by.Unlock?.kind === 'same' && unaimed.by.Unlock.whole === false && /left out/.test(unaimed.by.Unlock.line), `without aiming, the calls leave it out and it isn't proven: ${unaimed.by.Unlock?.line ?? unaimed.error}`);
  const aimedAt = await checking(join(HERE, 'aim.c'));
  check(aimedAt.by.Unlock?.kind === 'same' && aimedAt.by.Unlock.whole === true && /aimed at a branch way/.test(aimedAt.by.Unlock.line), `aimed at, its calls take it and every path, and it's proven: ${aimedAt.by.Unlock?.line ?? aimedAt.error}`);
  const nearly = join(work, `changed-${++variants}`);
  cpSync(HERE, nearly, { recursive: true });
  writeFileSync(join(nearly, 'aim.c'), readFileSync(join(HERE, 'aim.c'), 'utf8').replace('gBall.hits = 99;', 'gBall.hits = 98;'));
  const missed = await checking(join(nearly, 'aim.c'), { aim: false });
  check(missed.by.Unlock?.kind === 'same', `a twin wrong on that branch alone isn't found without aiming: ${missed.by.Unlock?.line ?? missed.error}`);
  const hit = await checking(join(nearly, 'aim.c'));
  check(hit.by.Unlock?.kind === 'differs' && /at 0x0300010[67], in the work memory/.test(hit.by.Unlock.line), `and is found by an aimed call: ${hit.by.Unlock?.line ?? hit.error}`);
  // Stash's last branch goes by a count it keeps on its stack and reads back: followed through the stack, the count
  // is aimed with, and aimed at again, another value than the nearest, which is a count of none and ends it first (#2059)
  const unstashed = await checking(join(HERE, 'kept.c'), { aim: false });
  check(unstashed.by.Stash?.kind === 'same' && unstashed.by.Stash.whole === false && /left out/.test(unstashed.by.Stash.line), `without aiming, the branch that goes by a value kept on the stack is left out: ${unstashed.by.Stash?.line ?? unstashed.error}`);
  const stashed = await checking(join(HERE, 'kept.c'));
  check(stashed.by.Stash?.kind === 'same' && stashed.by.Stash.whole === true && /aimed at a branch way/.test(stashed.by.Stash.line), `aimed at through the stack, and past the nearest value, its calls take every path, and it's proven: ${stashed.by.Stash?.line ?? stashed.error}`);
  const offStack = join(work, `changed-${++variants}`);
  cpSync(HERE, offStack, { recursive: true });
  writeFileSync(join(offStack, 'kept.c'), readFileSync(join(HERE, 'kept.c'), 'utf8').replace('gBall.hits = 55;', 'gBall.hits = 54;'));
  const unfound = await checking(join(offStack, 'kept.c'), { aim: false });
  check(unfound.by.Stash?.kind === 'same', `a twin wrong on that branch alone isn't found without aiming: ${unfound.by.Stash?.line ?? unfound.error}`);
  const refound = await checking(join(offStack, 'kept.c'));
  check(refound.by.Stash?.kind === 'differs' && /at 0x0300010[67], in the work memory/.test(refound.by.Stash.line), `and is found by a call aimed through the stack: ${refound.by.Stash?.line ?? refound.error}`);
  // Settle tests what holds a thing twice, and lets go of it the first time, so its inner way the second time needs
  // the store between, through a pointer it reads, to move the thing under the hold: the check moves the store onto
  // the hold, and then aims what it stores there through the store (#2170)
  const unsettled = await checking(join(HERE, 'settled.c'), { aim: false });
  check(unsettled.by.Settle?.kind === 'same' && unsettled.by.Settle.whole === false && /left out/.test(unsettled.by.Settle.line), `without aiming, the second test's inner way is left out: ${unsettled.by.Settle?.line ?? unsettled.error}`);
  const settled = await checking(join(HERE, 'settled.c'));
  check(settled.by.Settle?.kind === 'same' && settled.by.Settle.whole === true && /aimed at a branch way/.test(settled.by.Settle.line), `aimed through a store of the call's own, its calls take every path, and it's proven: ${settled.by.Settle?.line ?? settled.error}`);
  const offHold = join(work, `changed-${++variants}`);
  cpSync(HERE, offHold, { recursive: true });
  writeFileSync(join(offHold, 'settled.c'), readFileSync(join(HERE, 'settled.c'), 'utf8').replace('gBall.hits = 77;', 'gBall.hits = 76;'));
  const unheld = await checking(join(offHold, 'settled.c'), { aim: false });
  check(unheld.by.Settle?.kind === 'same', `a twin wrong on that way alone isn't found without aiming: ${unheld.by.Settle?.line ?? unheld.error}`);
  const reheld = await checking(join(offHold, 'settled.c'));
  check(reheld.by.Settle?.kind === 'differs' && /at 0x0300010[67], in the work memory/.test(reheld.by.Settle.line), `and is found by a call aimed through the store: ${reheld.by.Settle?.line ?? reheld.error}`);
  // Reach tests a place worked out from a byte and a halfword after a call that pushes it and pops it again: followed
  // through the push and the pop, and through the halfword where the byte can't take it far enough, it's aimed at
  check(unsettled.by.Reach?.kind === 'same' && unsettled.by.Reach.whole === false && /left out/.test(unsettled.by.Reach.line), `without aiming, the place worked out from two values is left out: ${unsettled.by.Reach?.line ?? unsettled.error}`);
  check(settled.by.Reach?.kind === 'same' && settled.by.Reach.whole === true, `aimed through the halfword, across the call's push and pop, its calls take every path, and it's proven: ${settled.by.Reach?.line ?? settled.error}`);
  const offReach = join(work, `changed-${++variants}`);
  cpSync(HERE, offReach, { recursive: true });
  writeFileSync(join(offReach, 'settled.c'), readFileSync(join(HERE, 'settled.c'), 'utf8').replace('gBall.hits = 44;', 'gBall.hits = 43;'));
  const reached = await checking(join(offReach, 'settled.c'));
  check(reached.by.Reach?.kind === 'differs' && /at 0x0300010[67], in the work memory/.test(reached.by.Reach.line), `and a twin wrong on that way alone is found: ${reached.by.Reach?.line ?? reached.error}`);
  // Peer reads a register through a pointer, which a version that keeps them where the console does reads as it (#2188)
  const peered = await checking(join(HERE, 'shown.c'));
  check(peered.by.Peer?.kind === 'same' && peered.by.Peer.compared === CALLS, `a register read through a pointer is the original's for a version that keeps them where the console does: ${peered.by.Peer?.line ?? peered.error}`);
  // StackArgs takes seven arguments, the fourth pointing into the words of its own stack arguments (#2253)
  const stackedArgs = await checking(join(HERE, 'stacked.c'));
  check(stackedArgs.by.StackArgs?.kind === 'same' && stackedArgs.by.StackArgs.compared === CALLS, `a function that takes seven arguments leaves the same memory: ${stackedArgs.by.StackArgs?.line ?? stackedArgs.error}`);
  const pointedArg = await checking(join(HERE, 'stacked.c'), {}, {
    only: STACK_ARGS.StackArgs,
    replay: { number: 1, args: [0, 0, 0, stack + 8, 10, 20, 0x00070005], changed: [], start, top: 0, spare: [], sp: 0, stackTop: stack, begins: null },
  });
  check(pointedArg.by.StackArgs?.kind === 'same', `a call whose fourth argument points into its own stack arguments leaves the same memory as the original: ${pointedArg.by.StackArgs?.line ?? pointedArg.error}`);
  const shownLine = '#ifndef MATCHING\nconst u32 console_registers_at = 0x04000000;\n#endif\n';
  for (const [what, instead] of [['nowhere', ''], ['in a console_io of its own', '#ifndef MATCHING\nu16 console_io[0x210];\n#endif\n']]) {
    const unshown = join(work, `changed-${++variants}`);
    cpSync(HERE, unshown, { recursive: true });
    const text = readFileSync(join(HERE, 'shown.c'), 'utf8');
    if (!text.includes(shownLine)) throw new Error('shown.c has no console_registers_at for the test to take out.');
    writeFileSync(join(unshown, 'shown.c'), text.replace(shownLine, instead));
    const blind = await checking(join(unshown, 'shown.c'));
    check(blind.by.Peer?.kind === 'differs', `and it differs for one that keeps them ${what}, as its Dreamport has nothing there: ${blind.by.Peer?.line ?? blind.error}`);
  }
  // Stamp tests a word after an orr, an eor, a bic and an and, so its inner way needs a word worked back through them (#2183)
  const bitless = await checking(join(HERE, 'stamped.c'), { aim: false });
  check(bitless.by.Stamp?.kind === 'same' && bitless.by.Stamp.whole === false && /left out/.test(bitless.by.Stamp.line), `without aiming, the word with bits set is left out: ${bitless.by.Stamp?.line ?? bitless.error}`);
  const bitten = await checking(join(HERE, 'stamped.c'));
  check(bitten.by.Stamp?.kind === 'same' && bitten.by.Stamp.whole === true && /aimed at a branch way/.test(bitten.by.Stamp.line), `aimed through the orr, the eor and the bic, its calls take every path, and it's proven: ${bitten.by.Stamp?.line ?? bitten.error}`);
  const offStamp = join(work, `changed-${++variants}`);
  cpSync(HERE, offStamp, { recursive: true });
  writeFileSync(join(offStamp, 'stamped.c'), readFileSync(join(HERE, 'stamped.c'), 'utf8').replace('gBall.hits = 47;', 'gBall.hits = 48;'));
  const rebitten = await checking(join(offStamp, 'stamped.c'));
  check(rebitten.by.Stamp?.kind === 'differs' && /at 0x0300010[67], in the work memory/.test(rebitten.by.Stamp.line), `and a twin wrong on that way alone is found: ${rebitten.by.Stamp?.line ?? rebitten.error}`);
  // Slope tests a product of three words, one turned round, shifted down, so its inner way needs a word worked back
  // through two multiplications (#2379)
  const unslid = await checking(join(HERE, 'multiplied.c'), { aim: false });
  check(unslid.by.Slope?.kind === 'same' && unslid.by.Slope.whole === false && /left out/.test(unslid.by.Slope.line), `without aiming, the product is left out: ${unslid.by.Slope?.line ?? unslid.error}`);
  const slid = await checking(join(HERE, 'multiplied.c'));
  check(slid.by.Slope?.kind === 'same' && slid.by.Slope.whole === true && /aimed at a branch way/.test(slid.by.Slope.line), `aimed through the multiplications, its calls take every path, and it's proven: ${slid.by.Slope?.line ?? slid.error}`);
  const offSlope = join(work, `changed-${++variants}`);
  cpSync(HERE, offSlope, { recursive: true });
  writeFileSync(join(offSlope, 'multiplied.c'), readFileSync(join(HERE, 'multiplied.c'), 'utf8').replace('gBall.hits = 51;', 'gBall.hits = 52;'));
  const reslid = await checking(join(offSlope, 'multiplied.c'));
  check(reslid.by.Slope?.kind === 'differs' && /at 0x0300010[67], in the work memory/.test(reslid.by.Slope.line), `and a twin wrong on that way alone is found: ${reslid.by.Slope?.line ?? reslid.error}`);
  // Step goes by whether two divisions through the BIOS give the same answer, which compares nothing the check can see
  // inside them, so its inner way needs the total set just under the number it's divided by (#2385)
  const unstepped = await checking(join(HERE, 'stepped.c'), { aim: false });
  check(unstepped.by.Step?.kind === 'same' && unstepped.by.Step.whole === false && /left out/.test(unstepped.by.Step.line), `without aiming, the step is left out: ${unstepped.by.Step?.line ?? unstepped.error}`);
  const passed = await checking(join(HERE, 'stepped.c'));
  check(passed.by.Step?.kind === 'same' && passed.by.Step.whole === true && /aimed at a branch way/.test(passed.by.Step.line), `aimed at the number the division turns at, its calls take every path, and it's proven: ${passed.by.Step?.line ?? passed.error}`);
  const offStep = join(work, `changed-${++variants}`);
  cpSync(HERE, offStep, { recursive: true });
  writeFileSync(join(offStep, 'stepped.c'), readFileSync(join(HERE, 'stepped.c'), 'utf8').replace('gBall.hits = 53;', 'gBall.hits = 54;'));
  const restepped = await checking(join(offStep, 'stepped.c'));
  check(restepped.by.Step?.kind === 'differs' && /at 0x0300010[67], in the work memory/.test(restepped.by.Step.line), `and a twin wrong on that way alone is found: ${restepped.by.Step?.line ?? restepped.error}`);
  // Catch tests the hook's place, then the character's against it: a hook placed to pass that test is off the screen,
  // where the call is gone before it, so its inner way needs the character's place changed, the comparison's other
  // value (#2394)
  const unhooked = await checking(join(HERE, 'caught.c'), { aim: false });
  check(unhooked.by.Catch?.kind === 'same' && unhooked.by.Catch.whole === false && /left out/.test(unhooked.by.Catch.line), `without aiming, the catch is left out: ${unhooked.by.Catch?.line ?? unhooked.error}`);
  const hooked = await checking(join(HERE, 'caught.c'));
  check(hooked.by.Catch?.kind === 'same' && hooked.by.Catch.whole === true && /aimed at a branch way/.test(hooked.by.Catch.line), `aimed at the comparison's other value, its calls take every path, and it's proven: ${hooked.by.Catch?.line ?? hooked.error}`);
  const offCatch = join(work, `changed-${++variants}`);
  cpSync(HERE, offCatch, { recursive: true });
  writeFileSync(join(offCatch, 'caught.c'), readFileSync(join(HERE, 'caught.c'), 'utf8').replace('gBall.hits = 57;', 'gBall.hits = 58;'));
  const rehooked = await checking(join(offCatch, 'caught.c'));
  check(rehooked.by.Catch?.kind === 'differs' && /at 0x0300010[67], in the work memory/.test(rehooked.by.Catch.line), `and a twin wrong on that way alone is found: ${rehooked.by.Catch?.line ?? rehooked.error}`);
  // Ride's test of whose turn it is compares only the loop's own count, so only its second pass takes the inner way, and
  // that pass gets there only once its own bits of a byte, shifted by the count, and its own place are aimed at (#2399)
  const unridden = await checking(join(HERE, 'looped.c'), { aim: false });
  check(unridden.by.Ride?.kind === 'same' && unridden.by.Ride.whole === false && /left out/.test(unridden.by.Ride.line), `without aiming, the second pass's way is left out: ${unridden.by.Ride?.line ?? unridden.error}`);
  const ridden = await checking(join(HERE, 'looped.c'));
  check(ridden.by.Ride?.kind === 'same' && ridden.by.Ride.whole === true && /aimed at a branch way/.test(ridden.by.Ride.line), `aimed at the loop's second pass, its calls take every path, and it's proven: ${ridden.by.Ride?.line ?? ridden.error}`);
  const offRide = join(work, `changed-${++variants}`);
  cpSync(HERE, offRide, { recursive: true });
  writeFileSync(join(offRide, 'looped.c'), readFileSync(join(HERE, 'looped.c'), 'utf8').replace('gBall.hits = 59;', 'gBall.hits = 61;'));
  const reridden = await checking(join(offRide, 'looped.c'));
  check(reridden.by.Ride?.kind === 'differs' && /at 0x0300010[67], in the work memory/.test(reridden.by.Ride.line), `and a twin wrong on that way alone is found: ${reridden.by.Ride?.line ?? reridden.error}`);
  // Ask goes by what Judge gives back, which only two values that fit each other give, so its inner way needs Judge's own
  // comparisons aimed at from outside it, one after another (#2185)
  const unasked = await checking(join(HERE, 'answered.c'), { calls: 2000, aim: false });
  check(unasked.by.Ask?.kind === 'same' && unasked.by.Ask.whole === false && /left out/.test(unasked.by.Ask.line), `without aiming, what another function gives back is left out: ${unasked.by.Ask?.line ?? unasked.error}`);
  const asked = await checking(join(HERE, 'answered.c'), { calls: 2000 });
  check(asked.by.Ask?.kind === 'same' && asked.by.Ask.whole === true && /aimed at a branch way/.test(asked.by.Ask.line), `aimed at the comparisons inside the function it called, its calls take every path, and it's proven: ${asked.by.Ask?.line ?? asked.error}`);
  const offAsk = join(work, `changed-${++variants}`);
  cpSync(HERE, offAsk, { recursive: true });
  writeFileSync(join(offAsk, 'answered.c'), readFileSync(join(HERE, 'answered.c'), 'utf8').replace('gBall.hits = 49;', 'gBall.hits = 50;'));
  const reasked = await checking(join(offAsk, 'answered.c'), { calls: 2000 });
  check(reasked.by.Ask?.kind === 'differs' && /at 0x0300010[67], in the work memory/.test(reasked.by.Ask.line), `and a twin wrong on that way alone is found: ${reasked.by.Ask?.line ?? reasked.error}`);
  // where nothing a called function compared came from anywhere, what it was given is aimed at: a word set to a small number
  const givenAt = 0x02000000, picked = { from: list => list[0], below: () => 0 };
  const given = aimedBelow({ address: 0x08000001, span: 10 }, { order: [], depth: 1, given: [{ value: 5, from: { kind: 1, bytes: 2, where: givenAt, steps: [] } }],
    witness: { start: Buffer.alloc(IMAGE), changed: [[givenAt, 2, 5]], args: [] } }, picked, () => [], () => Buffer.alloc(10));
  check(given?.changed.at(-1)?.[2] === 0, `a value a called function was given is aimed at where it compared nothing the check can change: ${JSON.stringify(given?.changed)}`);
  // Wrap tests a place against a view's in 32 bits and then in 16, so its inner way needs each near an end of what it
  // can hold: the view's put there first, and then the place aimed at from that call, past the tests before (#2180)
  const around = { calls: 2000 };
  const unwrapped = await checking(join(HERE, 'wrapped.c'), { ...around, aim: false });
  check(unwrapped.by.Wrap?.kind === 'same' && unwrapped.by.Wrap.whole === false && /left out/.test(unwrapped.by.Wrap.line), `without aiming, the place that wraps round is left out: ${unwrapped.by.Wrap?.line ?? unwrapped.error}`);
  const wrapped = await checking(join(HERE, 'wrapped.c'), around);
  check(wrapped.by.Wrap?.kind === 'same' && wrapped.by.Wrap.whole === true && /aimed at a branch way/.test(wrapped.by.Wrap.line), `aimed with the view at the end of its range and the earlier tests as they went, its calls take every path, and it's proven: ${wrapped.by.Wrap?.line ?? wrapped.error}`);
  const offWrap = join(work, `changed-${++variants}`);
  cpSync(HERE, offWrap, { recursive: true });
  writeFileSync(join(offWrap, 'wrapped.c'), readFileSync(join(HERE, 'wrapped.c'), 'utf8').replace('gBall.hits = 45;', 'gBall.hits = 46;'));
  const rewrapped = await checking(join(offWrap, 'wrapped.c'), around);
  check(rewrapped.by.Wrap?.kind === 'differs' && /at 0x0300010[67], in the work memory/.test(rewrapped.by.Wrap.line), `and a twin wrong on that way alone is found: ${rewrapped.by.Wrap?.line ?? rewrapped.error}`);
  // the count as the comparison reads it: one more than a halfword, as a halfword, made signed. The nearest value that
  // isn't above none gives none, and another gives one below it
  const ofCount = [[1, 1], [2, 16], [3, 16], [2, 16], [4, 16]], noneOrLess = value => (value | 0) <= 0;
  const nearestCount = sourceFor(5, 2, 6, ofCount, noneOrLess, 0), anotherCount = sourceFor(5, 2, 6, ofCount, noneOrLess, 0, [], () => 0);
  check(nearestCount === 0xFFFF && anotherCount === 0x7FFF, `the nearest value that fits is the one that gives a count of none, 0x${nearestCount?.toString(16)}, and another gives a count below it: 0x${anotherCount?.toString(16)}`);
  // a halfword of 0 reads the same signed or not, and a signed comparison wants it below 0, which no unsigned value
  // is: read as signed where unsigned finds nothing (#2060). One that only reads unsigned still finds nothing
  const below = sourceFor(0, 2, 0, [], value => (value | 0) === -77, -77);
  check(below === 0xFFB3, `a halfword of 0 a signed comparison wants at -77 is aimed with 0xFFB3: ${below === null ? 'nothing' : `0x${below.toString(16)}`}`);
  const anyBelow = sourceFor(0, 1, 0, [], value => (value | 0) < 0, 0, [], () => 0);
  check(anyBelow === 0x80, `and aimed at again, another value below 0 is found the same way: ${anyBelow === null ? 'nothing' : `0x${anyBelow.toString(16)}`}`);
  check(sourceFor(0x8000, 2, 0x8000, [], value => (value | 0) < 0, 0) === null, 'a halfword that reads only as unsigned is never aimed below 0');
  // a flag of a word, read and masked: aimed at, only its bit changes too
  const wide = sourceFor(0x00000001, 4, 0, [[5, 0x10000], [3, 15]], value => value > 1, 1);
  check(wide === 0x00010001, `a word's flag aimed at changes only its own bit: 0x${wide?.toString(16)}`);
  // and only its bit, though the game kept a word there in play that sets it too, as that word can clear another flag
  // the call's way goes by, as the right hook rail's player being dead (#2170)
  const kept = sourceFor(0x80, 4, 0, [[5, 8]], value => value !== 0, 0, [0x08]);
  check(kept === 0x88, `a word's flag aimed at keeps its other flags over a word the game kept there: 0x${kept?.toString(16)}`);
  // a word compared in whole pixels after a shift, as a position kept in 256ths is, is aimed at through the shift
  const pixels = sourceFor(0x1000, 4, 0x10, [[1, 16], [4, 8]], value => (value | 0) > 480, 480);
  check(pixels === 0x1E0F0 && (pixels + 16) >> 8 === 481, `a word compared after a shift is aimed at through it: 0x${pixels?.toString(16)}`);
  // and one compared after a multiplication and a shift, as a speed times a slope kept in 16ths is, through the
  // multiplication: the quotient rounded toward 0 comes out a step short, and the one above it gives the number (#2379)
  const sloped = [[9, 3], [4, 4]], slopedTo = sourceFor(7, 4, throughSteps(7, sloped), sloped, value => value === 100, 100);
  check(slopedTo === 534 && throughSteps(slopedTo, sloped) === 100, `a word compared after a multiplication is aimed at through it, a step past the quotient: ${slopedTo}`);
  check(throughSteps(0xFFFFFFFF, [[9, 0xFFFFFFFF]]) === 1 && sourceFor(5, 4, 0, [[9, 0]], value => value === 1, 1) === null,
    'a multiplication wraps round in 32 bits, as the processor\'s does, and nothing is aimed through one by 0, which every value comes out of at 0');
  // three tests, as the right hook rail makes them: a flag, what holds a thing against what it should, and the flag
  // again, each with its branch, in made-up code: cmp r0, #0 / beq, cmp r0, r1 / bne, cmp r0, #0 / beq
  const code = Buffer.alloc(12);
  [0x2800, 0xD000, 0x4288, 0xD100, 0x2800, 0xD000].forEach((op, i) => code.writeUInt16LE(op, 2 * i));
  const bytesOf = () => code, flagAt = { kind: 1, bytes: 4, where: 0x03000010, steps: [[5, 8]] }, hold = { kind: 1, bytes: 4, where: 0x03000014, steps: [] };
  const tests = [{ pc: 0x08000000, when: 1, from: [flagAt, { kind: 0 }] }, { pc: 0x08000004, when: 4, from: [hold, { kind: 0 }] }, { pc: 0x08000008, when: 9, from: [flagAt, { kind: 0 }] }];
  const lastWay = { where: 0x0800000A, cond: 0, taken: false };
  // a witness no value takes the last way: the test between the flag's two, which it went one way, is aimed at next
  const fromWitness = { address: 0x08000000, span: code.length, aim: { detours: [] } };
  detoursFrom(fromWitness, lastWay, { compare: tests[2], compares: tests, ran: [[0x08000002, 4], [0x08000006, 4], [0x0800000A, 2]], madeAt: tests.map(test => test.pc) }, bytesOf);
  const [between] = fromWitness.aim.detours;
  check(fromWitness.aim.detours.length === 1 && between.branch.where === 0x08000006 && between.branch.taken === true && between.target === lastWay,
    `a witness no value takes the way it's aimed at is aimed first at the test between the two of the same place: ${fromWitness.aim.detours.map(detour => `0x${detour.branch.where.toString(16)}`).join(', ') || 'none'}`);
  // an aimed call that made the last test again and still went the old way: the test it made that its witness never
  // did is aimed at next, and one that took the way is aimed at no more
  const fromCall = { address: 0x08000000, span: code.length, aim: { detours: [] } };
  const aimedAtLast = { branch: lastWay, compare: tests[2], madeAt: [0x08000000, 0x08000008], depth: 0, onto: false };
  detoursOf(fromCall, aimedAtLast, { ended: 0, ran: [[0x08000002, 4], [0x08000006, 4], [0x0800000A, 2]], compares: tests, stores: [] }, {}, bytesOf);
  detoursOf(fromCall, aimedAtLast, { ended: 0, ran: [[0x08000002, 4], [0x08000006, 2], [0x0800000A, 4]], compares: tests, stores: [] }, {}, bytesOf);
  check(fromCall.aim.detours.length === 1 && fromCall.aim.detours[0].branch.where === 0x08000006 && fromCall.aim.detours[0].depth === 1,
    `an aimed call that still went the old way is aimed next at the test its witness never made: ${fromCall.aim.detours.map(detour => `0x${detour.branch.where.toString(16)}`).join(', ') || 'none'}`);
  // a branch over a few instructions, every branch among them going where it goes, changes nothing after it; one over a
  // call does: cmp r0, #0 / beq over a bl, cmp r0, r1 / bne over a mov, mov, mov
  const away = Buffer.alloc(20);
  [0x2800, 0xD002, 0xF000, 0xF800, 0x2000, 0x4288, 0xD101, 0x2000, 0x2000, 0x2000].forEach((op, i) => away.writeUInt16LE(op, 2 * i));
  const awayCode = { address: 0x08000000, span: away.length, aim: { detours: [] } }, awayBytes = () => away;
  check(!joins(awayCode, 0x08000002, awayBytes) && joins(awayCode, 0x0800000C, awayBytes), 'a branch over a call goes on otherwise, and one over a few instructions that only skips them joins again');
  // a call that left: aimed at the last branch it went one way before it left, but not one that joins again
  const left = { address: 0x08000000, span: away.length, aim: { detours: [] } };
  const leftTests = [{ pc: 0x08000000, when: 1, from: [hold, { kind: 0 }] }, { pc: 0x0800000A, when: 4, from: [hold, { kind: 0 }] }];
  detoursOf(left, { branch: { where: 0x08000010, cond: 0, taken: true }, compare: { pc: 0x0800000E }, madeAt: [], depth: 0, onto: false }, { ended: 2, ran: [[0x08000002, 4], [0x0800000C, 4]], compares: leftTests, stores: [] }, {}, awayBytes);
  check(left.aim.detours.length === 1 && left.aim.detours[0].branch.where === 0x08000002 && left.aim.detours[0].branch.taken === true,
    `a call that left is aimed next at the last branch it went one way, past one that joins again: ${left.aim.detours.map(detour => `0x${detour.branch.where.toString(16)}`).join(', ') || 'none'}`);
  // a place on the screen worked out from a halfword, 256 times it as a signed halfword, tested against its top edge:
  // the value nearest what it held wraps the place round to the far side, and the one whose place lands nearest the
  // edge stays on the screen
  const screen = Buffer.alloc(IMAGE), heightAt = 0x03000010, height = [[2, 8], [1, 128], [2, 16], [4, 16], [1, 128]];
  screen.writeUInt16LE(0x8B, inImage(heightAt));
  const onScreen = value => (value | 0) >= 0, heightNow = throughSteps(0x8B, height);
  const nearest = sourceFor(0x8B, 2, heightNow, height, onScreen, 0), landed = landing({ start: screen, changed: [], args: [] }, { kind: 1, bytes: 2, where: heightAt, steps: height }, heightNow, onScreen, 0)?.changed.at(-1)?.[2];
  check(nearest !== null && (throughSteps(nearest, height) | 0) > 288 && landed !== undefined && (throughSteps(landed, height) | 0) < 8,
    `a halfword aimed at a screen's edge lands just inside it, where the nearest value wraps past the far edge: ${landed === undefined ? 'none' : throughSteps(landed, height) | 0} for ${nearest === null ? 'none' : throughSteps(nearest, height) | 0}`);
  // a store moved onto a place by the halfword its address came from, as a task's data is, and what the call read through
  // that halfword, and what other calls read through it, moved with it, but not over the place or what it read itself
  const memory = Buffer.alloc(IMAGE), slotAt = 0x03000020, base = { kind: 1, bytes: 2, where: slotAt, steps: [[1, 0x03000040]] };
  memory.writeUInt16LE(0x0100, inImage(slotAt));
  [[0x03000100, 0x11111111], [0x03000108, 0x22222222], [0x03000110, 0x33333333]].forEach(([at, value]) => memory.writeUInt32LE(value, inImage(at)));
  const moving = {
    start: memory, changed: [], args: [], compare: { when: 10 },
    stores: [{ pc: 0x08000020, address: 0x03000140, bytes: 4, when: 5, from: base }],
    loads: [{ address: 0x03000100, bytes: 4, from: base }, { address: 0x03000108, bytes: 4, from: base }], reads: [[slotAt, 2], [0x03000200, 4], [0x030001C8, 4]],
  };
  const alongside = new Map();
  noteAlongside(alongside, { stores: [{ pc: 0x08000020, address: 0x03000340, bytes: 4, from: base }], loads: [{ address: 0x03000310, bytes: 4, from: base }] });
  const moved = ontoPlace(moving, { kind: 1, bytes: 4, where: 0x03000200 }, { from: list => list[0], below: () => 0 }, alongside)?.changed ?? [];
  const at = address => moved.find(([where]) => where === address)?.[2];
  check(at(slotAt) === 0x01C0 && at(0x030001C0) === 0x11111111 && at(0x030001D0) === 0x33333333 && at(0x030001C8) === undefined && at(0x03000200) === undefined,
    `a store moved onto a place takes what its pointer leads to along, but over what the call read itself: ${moved.map(([where, , value]) => `0x${where.toString(16)}=0x${value.toString(16)}`).join(' ')}`);
  // every read and write a twin's C makes through a pointer is kept as written, and its own locals are left to be made
  // keeping: cmp r0, #176   beq   cmp r0, #20   bls   bx lr, a byte as it is and then with 100 added in 8 bits: 176 is
  // the nearest to 200 that comes out at 20 or less, and 175 the nearest that isn't the 176 the first test is for
  const keepCode = Buffer.alloc(10), keepAt = 0x02000000;
  [0x28B0, 0xD000, 0x2814, 0xD900, 0x4770].forEach((op, at) => keepCode.writeUInt16LE(op, 2 * at));
  const keepPlace = steps => [{ kind: 1, bytes: 1, where: keepAt, steps }, { kind: 0 }];
  const keptFrom = firstTest => keeping({ address: 0x08000001, span: 10 }, { where: 0x08000006 }, {
    start: Buffer.alloc(IMAGE), changed: [[keepAt, 1, 200]], args: [],
    compare: { pc: 0x08000004, when: 2, a: 44, b: 20, test: false, from: keepPlace([[1, 100], [5, 255]]) },
    compares: [{ pc: 0x08000000, when: 1, a: 200, b: firstTest, test: false, from: keepPlace([]), also: [] }],
  }, keepPlace([[1, 100], [5, 255]])[0], 44, value => value <= 20, (at, size) => keepCode.subarray(0, size));
  check(keptFrom(176)?.changed.at(-1)?.[2] === 175 && keptFrom(170)?.changed.at(-1)?.[2] === 176, `an aimed value leaves the earlier test of the same place as it went, past the nearest that doesn't: ${keptFrom(176)?.changed.at(-1)?.[2]} and ${keptFrom(170)?.changed.at(-1)?.[2]}`);
  // faster; a function not to be made faster stays not inlined, and the rest may be inlined again
  const asIs = keptAsWritten(['define void @f(ptr %p) #1 {', '  %a = alloca i32', '  %b = getelementptr inbounds i8, ptr %a, i32 2', '  store i32 1, ptr %a', '  %1 = load i32, ptr @g', '  store i16 2, ptr %b', '  store i32 %1, ptr %p', '  ret void', '}', 'attributes #0 = { noinline nounwind optnone }', 'attributes #1 = { noinline nounwind }'].join('\n')).split('\n');
  check(asIs[3] === '  store i32 1, ptr %a' && asIs[4] === '  %1 = load volatile i32, ptr @g' && asIs[5] === '  store i16 2, ptr %b' && asIs[6] === '  store volatile i32 %1, ptr %p'
    && asIs[9] === 'attributes #0 = { noinline nounwind optnone }' && asIs[10] === 'attributes #1 = { nounwind }', `a twin's reads and writes through a pointer are kept as written: ${asIs.slice(3, 7).join(' | ')}`);

  console.log('A list of pointers to structs, empty in the memory it\'s called from:');
  // the file's types as the console's compiler lays them out, from its debugging records
  const typesOf = file => typesOfFile({ file, root: dirname(file), includes: [dirname(file)], compiler, work: join(work, 'types', `${variants}-${basename(file, '.c')}`) });
  const types = await typesOf(join(HERE, 'through.c'));
  const shape = types.values?.get('gShapes');
  check(shape?.kind === 'array' && shape.count === null && shape.of?.to?.size === 8 && shape.of.to.fields.find(field => field.name === 'size')?.offset === 4 && shape.of.to.fields.find(field => field.name === 'size').type.to?.size === 4,
    'agbcc\'s debugging records say the list holds pointers to structs of 8 bytes, as many as the C doesn\'t say, each with a pointer to a struct of 4 at 4');
  const blind = await checking(join(HERE, 'through.c'));
  check(blind.by.Tally?.kind === 'same' && blind.by.Tally.whole === false && /left out/.test(blind.by.Tally.line), `without the C's types, a call that follows a pointer the list holds leaves for the BIOS, and its paths are left out: ${blind.by.Tally?.line ?? blind.error}`);
  const typed = await checking(join(HERE, 'through.c'), {}, { typesOf });
  check(typed.by.Tally?.kind === 'same' && typed.by.Tally.whole === true && /given a struct made up/.test(typed.by.Tally.line), `with them, such a call is made again with a struct made up where it points, and the calls take every path: ${typed.by.Tally?.line ?? typed.error}`);
  const past = join(work, `changed-${++variants}`);
  cpSync(HERE, past, { recursive: true });
  writeFileSync(join(past, 'through.c'), readFileSync(join(HERE, 'through.c'), 'utf8').replace('if (shape->kind == 3)', 'if (shape->kind >= 3)'));
  const unseen = await checking(join(past, 'through.c'));
  check(unseen.by.Tally?.kind === 'same', `a twin wrong only past a struct the memory has none of isn't found without them: ${unseen.by.Tally?.line ?? unseen.error}`);
  const seen = await checking(join(past, 'through.c'), {}, { typesOf });
  check(seen.by.Tally?.kind === 'differs' && /at 0x030000B[4-7], in the work memory/.test(seen.by.Tally.line), `and is found with them: ${seen.by.Tally?.line ?? seen.error}`);

  // Tally keeps its caller's registers on the stack, and here the list's one shape starts 4 bytes under them, so the
  // pointer in it to its size is one of them: a twin has no reason to have it, so the call is set aside, named by the
  // place, and not followed to wherever that register leads (#2528)
  const pushed = [];
  for (let n = 2; n <= 8; n++) {
    await original.set(start);
    const shape = stack - 4 * n - 4;
    const call = await original.call({ address: THROUGH.Tally | 1, args: [], changes: [[NAMED.get('gShapes'), 4, shape], [NAMED.get('gShapeCount'), 1, 1]], limit: 100000 });
    if (call.ended === 2 && call.leftFor === shape + 4) pushed.push(n);
  }
  await original.set(start);
  const onto = stack - 4 * (pushed[0] ?? 2);
  const led = await original.call({ address: THROUGH.Tally | 1, args: [], changes: [[NAMED.get('gShapes'), 4, onto], [NAMED.get('gShapeCount'), 1, 1]], limit: 100000 });
  check(led.ended === 2 && led.leftFor === onto, `and so is one whose pointer leads right there: for 0x0${led.leftFor.toString(16).toUpperCase()}`);
  check(pushed.length > 0, `a call a pointer takes onto its own stack is one a twin can't follow: with the shape 4 bytes under ${pushed.join(', ') || 'no number of'} words pushed`);

  console.log('A pointer the game keeps to a table in the cartridge, a list of pointers to numbers:');
  const kinds = (await typesOf(join(HERE, 'table.c'))).values?.get('gTable');
  check(kinds?.kind === 'pointer' && kinds.to?.size === 8 && kinds.to.fields[0]?.type?.to?.kind === 'pointer' && kinds.to.fields[0].type.to.to?.size === 2,
    'agbcc\'s debugging records say it points to a struct of 8 bytes, whose first value points to pointers to numbers of 2 bytes');
  const tableBlind = await checking(join(HERE, 'table.c'));
  check(tableBlind.by.Measure?.kind === 'same' && tableBlind.by.Measure.whole === false && /left out/.test(tableBlind.by.Measure.line), `without the C's types, no number the table has takes the path that needs its top two bits, and it's left out: ${tableBlind.by.Measure?.line ?? tableBlind.error}`);
  const tableTyped = await checking(join(HERE, 'table.c'), {}, { typesOf });
  check(tableTyped.by.Measure?.kind === 'same' && tableTyped.by.Measure.whole === true && /after them made again from calls that read a table in the cartridge/.test(tableTyped.by.Measure.line), `with them, after the function's own calls, calls that read the table are made again with it made up in the work memory, its numbers made up too, and the calls take every path: ${tableTyped.by.Measure?.line ?? tableTyped.error}`);
  const wider = join(work, `changed-${++variants}`);
  cpSync(HERE, wider, { recursive: true });
  writeFileSync(join(wider, 'table.c'), readFileSync(join(HERE, 'table.c'), 'utf8').replace('gWide += 2;', 'gWide += 3;'));
  const narrow = await checking(join(wider, 'table.c'));
  check(narrow.by.Measure?.kind === 'same', `a twin wrong only on that path isn't found without them: ${narrow.by.Measure?.line ?? narrow.error}`);
  const widened = await checking(join(wider, 'table.c'), {}, { typesOf });
  check(widened.by.Measure?.kind === 'differs' && /at 0x030000C[89AB], in the work memory/.test(widened.by.Measure.line), `and is found with them: ${widened.by.Measure?.line ?? widened.error}`);

  console.log('A number far into one of the lists a table in the cartridge points to:');
  const unused = join(work, `changed-${++variants}`);
  cpSync(HERE, unused, { recursive: true });
  const farText = readFileSync(join(HERE, 'far.c'), 'utf8');
  writeFileSync(join(unused, 'far.c'), `${farText.slice(0, farText.indexOf('/** Slide'))}void Slide(void) {}\n`);
  check((await typesOf(join(unused, 'far.c'))).values?.get('gLevel')?.to?.fields?.length === 3, 'a table\'s pointer the file only declares, as one that only a function it calls reads, is known all the same');
  const farTyped = await checking(join(HERE, 'far.c'), {}, { typesOf });
  check(farTyped.by.Slide?.kind === 'same' && farTyped.by.Slide.whole === true, `the stretch of a list the call read is moved to the work memory with its numbers made up, the rest of the table as the cartridge has it, and the calls take every path: ${farTyped.by.Slide?.line ?? farTyped.error}`);
  const steeper = join(work, `changed-${++variants}`);
  cpSync(HERE, steeper, { recursive: true });
  writeFileSync(join(steeper, 'far.c'), readFileSync(join(HERE, 'far.c'), 'utf8').replace('gSlid += 2;', 'gSlid += 3;'));
  const steep = await checking(join(steeper, 'far.c'), {}, { typesOf });
  check(steep.by.Slide?.kind === 'differs' && /at 0x0300014[89AB], in the work memory/.test(steep.by.Slide.line), `and a twin wrong only on that path is found: ${steep.by.Slide?.line ?? steep.error}`);

  console.log('A pointer in a struct made up, which one path needs to point into that struct:');
  const insideTyped = await checking(join(HERE, 'inside.c'), {}, { typesOf });
  check(insideTyped.by.Pour?.kind === 'same' && insideTyped.by.Pour.whole === true && /given a struct made up/.test(insideTyped.by.Pour.line), `with the C's types, the struct's pointer points now and then into the struct itself, at its count, and the calls take every path: ${insideTyped.by.Pour?.line ?? insideTyped.error}`);
  const eight = join(work, `changed-${++variants}`);
  cpSync(HERE, eight, { recursive: true });
  writeFileSync(join(eight, 'inside.c'), readFileSync(join(HERE, 'inside.c'), 'utf8').replace('gSpilled += 7;', 'gSpilled += 8;'));
  const into = await checking(join(eight, 'inside.c'), {}, { typesOf });
  // the call that finds it: the pointer to the strip set to where a struct is made up, and the strip's own pointer to
  // its count, 4 bytes on
  const strip = /0x030000D0 was set to 0x([0-9A-F]{8})/.exec(into.by.Pour?.line ?? '')?.[1];
  const pointsIn = strip && new RegExp(`0x${strip} was set to 0x${(parseInt(strip, 16) + 4).toString(16).toUpperCase().padStart(8, '0')}`).test(into.by.Pour.line);
  check(into.by.Pour?.kind === 'differs' && /at 0x030000D[4-7], in the work memory/.test(into.by.Pour.line) && pointsIn, `and a twin wrong only on that path is found, by a call whose strip points to its own count: ${into.by.Pour?.line ?? into.error}`);

  // a strip the memory holds, with its pointer somewhere else: after the function's own calls, a call that read the
  // pointer is made again with it pointed into the strip
  const held = Buffer.from(start);
  held.writeUInt32LE(0x03000200, inImage(NAMED.get('gStrip')));
  held.writeUInt32LE(0x03000300, inImage(0x03000200));
  held.writeUInt16LE(5, inImage(0x03000204));
  held.writeUInt16LE(9, inImage(0x03000206));
  const heldTyped = await checking(join(HERE, 'inside.c'), {}, { typesOf, start: held });
  check(heldTyped.by.Pour?.kind === 'same' && heldTyped.by.Pour.whole === true && /after them made again from calls that read .*a pointer in a struct, with it pointed into that struct/.test(heldTyped.by.Pour.line), `and with a strip the memory holds, calls that read its pointer are made again after the function's own with it pointed into the strip, and take every path: ${heldTyped.by.Pour?.line ?? heldTyped.error}`);

  console.log('Cancelled offsets in a sum and a four-element null pointer array:');
  const spanStart = Buffer.from(start);
  spanStart.writeInt32LE(20 << 8, inImage(NAMED.get('gCarrier')));
  spanStart.writeUInt32LE(0x03000300, inImage(NAMED.get('gCarrier') + 4));
  spanStart.writeInt32LE(10, inImage(NAMED.get('gEdge')));
  spanStart.writeInt8(-15, inImage(0x03000300));
  spanStart.writeInt8(-5, inImage(0x03000302));
  const chainTyped = await checking(join(HERE, 'chain.c'), {}, { typesOf, start: spanStart });
  check(chainTyped.by.Span?.kind === 'same' && chainTyped.by.Span.whole === true, `Span takes every path when c is traced through (x + a) + (c - a): ${chainTyped.by.Span?.line ?? chainTyped.error}`);
  check(chainTyped.by.Walk?.kind === 'same' && chainTyped.by.Walk.whole === true, `Walk reaches i == 4 across four null-initialized pointers with MADE_UP = 5: ${chainTyped.by.Walk?.line ?? chainTyped.error}`);

  console.log('A function called through a pointer:');
  const stepped = await checking(program(['gFrame += 3;', 'gFrame += 4;']));
  check(stepped.by.Step?.kind === 'differs' && stepped.by.Run?.kind === 'differs', `a wrong twin reached only through a pointer is found from the function that calls it: ${stepped.by.Run?.line}`);
  const chosen = await checking(program(['which & 1 ? Step : Skip', 'which & 1 ? Skip : Step']));
  check(chosen.by.Choose?.kind === 'differs' && /at 0x0300004[0-3]/.test(chosen.by.Choose.line), `and a twin that keeps the address of the wrong function differs where the address is kept: ${chosen.by.Choose?.line}`);

  console.log('A twin over two files, and one written with the build\'s twins.h:');
  const split = program(['gFrame += 3;', 'gFrame += step_size() + kNothing;'], ['#include "program.h"', '#include "program.h"\nu32 step_size(void);\nextern const u32 kNothing;']);
  const beside = join(split, '..', 'more.c');
  writeFileSync(beside, '#include "program.h"\nconst u32 kNothing = 0;\n/** what Step moves the frame on by */\nu32 step_size(void) { return 3; }\n');
  const joined = await checking(split, {}, { files: [split, beside] });
  check(sameBut(joined, []), `a function and a value another file of the version defines are found by what that file built defines${joined.error ? `: ${joined.error}` : joined.missing ? `: no address for ${joined.missing}` : ''}`);
  const apart = await checking(split);
  check(apart.missing?.includes('kNothing'), 'and without that file the value has no address, which is said');
  const headers = join(work, 'twins');
  mkdirSync(headers, { recursive: true });
  writeFileSync(join(headers, 'twins.h'), twinsHeader(twinsIn(readFileSync(join(HERE, 'program.c'), 'utf8')), NAMED));
  const named = program(['#include "program.h"', '#include "program.h"\n#include "twins.h"'], ['which & 1 ? Step : Skip', 'which & 1 ? TWIN_ADDRESS(Step) : TWIN_ADDRESS(Skip)'], ['if (gHandler) gHandler();', 'if (gHandler) TWIN(gHandler)();']);
  const written = await checking(named, {}, { includes: [join(named, '..'), headers] });
  check(sameBut(written, []), `a twin that names functions by their addresses with twins.h, and calls through its table, leaves the same memory${written.error ? `: ${written.error}` : ''}`);
  // a game of twins has its own table in one of its files, and in the check an address it has no twin of is the
  // check's to set aside as one a twin can't follow, rather than the table's to stop the game on: here the table leaves
  // out Skip, which Run is then handed
  const header = readFileSync(join(headers, 'twins.h'), 'utf8'), partial = join(work, 'twins-partial'), stopping = join(work, 'twins-stopping');
  for (const folder of [partial, stopping]) mkdirSync(folder, { recursive: true });
  const leftOut = header.replace(/TWIN_OF\(Skip\) ?/, '');
  check(leftOut !== header, 'a table can leave out Skip');
  writeFileSync(join(partial, 'twins.h'), leftOut);
  writeFileSync(join(stopping, 'twins.h'), leftOut.replace('#define TWIN_NONE(address) return __twin_no_code(address);', '#define TWIN_NONE(address) __builtin_trap();'));
  const tabled = program(['#include "program.h"', '#include "program.h"\n#include "twins.h"'], ['which & 1 ? Step : Skip', 'which & 1 ? TWIN_ADDRESS(Step) : TWIN_ADDRESS(Skip)'], ['if (gHandler) gHandler();\n}', 'if (gHandler) TWIN(gHandler)();\n}\n\nTWIN_TABLE']);
  const own = await checking(tabled, {}, { includes: [join(tabled, '..'), partial] });
  check(sameBut(own, []), `and so does one whose file has the game's own table, with no twin for an address Run is handed${own.error ? `: ${own.error}` : `: ${own.by.Run?.line}`}`);
  const stopped = await checking(tabled, {}, { includes: [join(tabled, '..'), stopping] });
  check(stopped.by.Run?.kind === 'stopped' && /unreachable/.test(stopped.by.Run.line), `where a table that stops there stops the twin: ${stopped.by.Run?.line ?? stopped.error}`);

  console.log('A twin that never comes back:');
  const began = Date.now();
  const endless = program(['return value * gSteps[kind & 3] + gFrame;', 'if (kind == 7) for (;;) gFrame++;\n  return value * gSteps[kind & 3] + gFrame;']);
  const stuck = await checking(endless);
  check(stuck.by.Scale?.kind === 'never' && /still going after 1 second/.test(stuck.by.Scale.line), `is stopped and said: ${stuck.by.Scale?.line}`);
  check(sameBut(stuck, ['Scale']) && Date.now() - began < 60000, 'and the others are still checked, in a thread started again');
  const stuckAgain = await checking(endless, {}, { only: FUNCTIONS.Scale, replay: stuck.by.Scale?.began });
  check(stuckAgain.by.Scale?.kind === 'never' && stuckAgain.by.Scale.line === stuck.by.Scale?.line, `and that call made again by itself is stopped and said the same: ${stuckAgain.by.Scale?.line ?? stuckAgain.error}`);

  console.log('What can\'t be checked:');
  const alone = await checking(program(['VIDEO8(TILES + at, colour);', '{ void nothing_built(void); nothing_built(); }']));
  check(alone.by.Paint?.kind === 'unchecked' && /the twin calls nothing_built/.test(alone.by.Paint.line), `a twin that calls something nothing built defines isn't checked, and which is said: ${alone.by.Paint?.line}`);
  check(sameBut(alone, ['Paint']), 'and the others are');
  const one = await checking(program(), {}, { only: FUNCTIONS.Sum });
  check(one.functions?.length === 1 && one.by.Sum?.kind === 'same', 'one function can be checked by itself');
  const whole = await checking(program(['/** Run, 0x08000380', 'struct Pair { s32 a, b; };\n/** Take, 0x080003C0: one of a pair, given whole */\ns32 Take(struct Pair pair) { return pair.a; }\n\n/** Run, 0x08000380']));
  check(whole.by.Take?.kind === 'unchecked' && /can't read what it takes/.test(whole.by.Take.line) && sameBut(whole, []), `a twin that takes a struct as it is isn't called, and the rest of its file is checked${whole.error ? `: ${whole.error}` : ''}`);
  const nameless = await checking(program(), {}, { addressOf: name => (name === 'gFrame' ? null : addressOf(name)) });
  check(nameless.missing?.includes('gFrame'), 'a value with no address stops the file, and its name is said');
  const broken = await checking(program(['gFrame += 3;', 'gFrame += ;']));
  check(/program\.c:\d+/.test(broken.error ?? ''), `C that doesn't build says where: ${(broken.error ?? '').split('\n')[0]}`);
} finally {
  original.close();
}

console.log('Memories of play:');
// the same program with a game to play: twin/play.c beside it, built the same way, and a start that runs it
const play = await matchFile({
  file: join(HERE, 'play.c'), compiler, work: join(work, 'built', 'play'), addressOf: name => addressOf(name) ?? null,
  sizeOf: () => null, original: (address, bytes) => ({ bytes: Buffer.alloc(bytes) }),
});
check(!play.error, `the part of the program that only play reaches builds with ${compiler.name}${play.error ? `: ${play.error}` : ''}`);
if (play.error) process.exit(1);
const played = join(work, 'played.gba');
writeFileSync(played, withPlay(readFileSync(copy), readFileSync(join(work, 'built', 'play.s'), 'utf8')));
// 150 frames of someone's play, a bit for each button held: nothing, then A, which makes the stage, then B for a while
const held = frame => (frame >= 20 && frame < 30 ? 1 : 0) | (frame >= 60 && frame < 90 ? 2 : 0);
const plays = [{ name: 'made-up-play', buttons: Array.from({ length: 150 }, (_, frame) => held(frame)), sets: [] }];
const addresses = [...Object.values(FUNCTIONS), PLAYED.Shine, PLAYED.Glow, PLAYED.Spare, PLAYED.Meet];
// each from nothing, unless given a store another one learnt, and how many plays of the original each made
const taking = async (name, { store = join(work, `${name}-played`), of = addresses, from = plays, others = [] } = {}) => {
  const folder = join(work, name), key = memoriesKey({ sha1: 'made up', addresses: of, plays: from });
  let opened = 0;
  const open = () => {
    opened++;
    return openCaller(played);
  };
  const taken = await takeMemories({ open, sha1: 'made up', addresses: of, others, plays: from, folder, store, key });
  return { folder, store, key, taken, opened, list: readFileSync(join(folder, 'memories.json'), 'utf8'), memories: openMemories(folder, store) };
};
const kept = await taking('memories');
const own = kept.memories.of(PLAYED.Shine);
check(kept.taken.functions === 4 && own.length >= 2 && own.length <= 5 && kept.memories.of(PLAYED.Glow).length >= 2, `the play gives Shine ${own.length} memories of its own, Glow, Spare and Meet some too, and the functions it never ran none`);
// the play's last frame is where it got to, so each function it ran then has a memory of it besides (#2150)
check([PLAYED.Shine, PLAYED.Glow].every(address => kept.memories.of(address).filter(memory => memory.frame === plays[0].buttons.length - 1).length === 1), 'Shine and Glow each have one memory of the play\'s last frame, which no count by threes fell on');
check(own.every(memory => memory.frame >= 20 && memory.image().readUInt32LE(0x40060) === 0x02000400 && [1, 7].includes(memory.arg(0))), 'each from a frame after the stage was made, with the stage in it and what Shine was given');

// how long Shine is in the cartridge, as a game's code map says it, so the check can say which of its paths ran
const shineLength = play.functions.find(f => f.name === 'Shine').length, glowLength = play.functions.find(f => f.name === 'Glow').length, spareLength = play.functions.find(f => f.name === 'Spare').length, meetLength = play.functions.find(f => f.name === 'Meet').length;
const second = await openOriginal(played, 2);
const shining = async (file, options = {}, memories = null, more = {}) => {
  const result = await checkFile({ original: second.original, start: second.start, copy: played, file, addressOf, memories, sizeOf: address => (address === PLAYED.Shine ? shineLength : address === PLAYED.Glow ? glowLength : address === PLAYED.Spare ? spareLength : address === PLAYED.Meet ? meetLength : null), options: { calls: CALLS, seconds: 1, ...options }, ...more });
  return { ...result, by: Object.fromEntries((result.functions ?? []).map(f => [f.name, f])) };
};
// play.c as it is, or with one thing replaced, in a folder of its own
const playFile = (...replaced) => {
  if (!replaced.length) return join(HERE, 'play.c');
  const folder = join(work, `changed-${++variants}`);
  cpSync(HERE, folder, { recursive: true });
  let source = readFileSync(join(HERE, 'play.c'), 'utf8');
  for (const [from, to] of replaced) {
    if (!source.includes(from)) throw new Error(`The program has no "${from}" for the test to change.`);
    source = source.replace(from, to);
  }
  writeFileSync(join(folder, 'play.c'), source);
  return join(folder, 'play.c');
};
try {
  const cold = await shining(playFile());
  check(cold.by.Shine?.kind === 'unchecked' && /the original left for 0x0000000[0-9A-F], where a twin can't follow/.test(cold.by.Shine.line), `from the memory of power-on, a function that reads what only play makes isn't checked: ${cold.by.Shine?.line ?? cold.error}`);
  const warm = await shining(playFile(), {}, kept.memories);
  check(warm.by.Shine?.kind === 'same' && warm.by.Shine.compared === CALLS, `from its memories of play it leaves the same memory over ${CALLS} calls${warm.by.Shine?.kind === 'same' ? '' : `: ${warm.by.Shine?.line ?? warm.error}`}`);
  check(warm.by.Shine?.whole === true && /took every path of the original's/.test(warm.by.Shine.line), `and those calls took every path of the original's, which a proof by the same memory asks from memories of play too: ${warm.by.Shine?.line}`);
  // Glow runs code play put in the fast work memory, which loads a constant from beside itself: that's the code's, and
  // the check never changes it, as it would a value the function read (#1518)
  check(warm.by.Glow?.kind === 'same' && warm.by.Glow.compared === CALLS, `a function that runs code in the work memory leaves the same memory over ${CALLS} calls, the constant that code keeps beside itself left as it is${warm.by.Glow?.kind === 'same' ? '' : `: ${warm.by.Glow?.line ?? warm.error}`}`);
  // Spare's own memories never have a spare room, and the room another memory of play has is what a call is aimed with
  check(kept.memories.of(PLAYED.Spare).length >= 2 && kept.memories.of(PLAYED.Spare).every(memory => memory.image().readUInt32LE(0x408) === 0), 'Spare\'s own memories of play have no spare room');
  check(warm.by.Spare?.kind === 'same' && warm.by.Spare.whole === true, `and its calls still take both ways, aimed with the room the game kept there in another memory (#1709): ${warm.by.Spare?.line ?? warm.error}`);
  // Meet's own memories have the stage's place above the box or below it, never inside, and a word play kept there
  // passes one edge of the box and misses the other, so only the number next to an edge takes its calls inside (#2391)
  const places = kept.memories.of(PLAYED.Meet).map(memory => memory.image().readInt32LE(0x410) >> 8);
  check(places.length >= 2 && places.includes(0) && places.includes(200) && places.every(at => at === 0 || at === 200), `Meet's own memories of play have the place above the box and below it, never inside: ${places.join(', ')}`);
  const unmet = await shining(playFile(), { aim: false }, kept.memories);
  check(unmet.by.Meet?.kind === 'same' && unmet.by.Meet.whole === false && /left out/.test(unmet.by.Meet.line), `without aiming, the way inside the box is left out: ${unmet.by.Meet?.line ?? unmet.error}`);
  check(warm.by.Meet?.kind === 'same' && warm.by.Meet.whole === true && /aimed at a branch way/.test(warm.by.Meet.line), `aimed, the place lands just inside the box's edge, its calls take every path, and it's proven: ${warm.by.Meet?.line ?? warm.error}`);
  const unmatched = await shining(playFile(['stage->room->lamp->lit += 3;', 'stage->room->lamp->lit += 4;']), {}, kept.memories);
  check(unmatched.by.Meet?.kind === 'differs' && /at 0x0200044[0-3], in the work memory/.test(unmatched.by.Meet.line), `and a twin wrong on that way alone is found: ${unmatched.by.Meet?.line ?? unmatched.error}`);
  const one = await shining(playFile(), { calls: 1 }, kept.memories);
  check(one.by.Shine?.kind === 'same' && one.by.Shine.whole === false && /left out/.test(one.by.Shine.line), `and a single call from a memory of play, which can't take a branch both ways, is the same and no proof: ${one.by.Shine?.line}`);
  const others = await checkFile({ original: second.original, start: second.start, copy: played, file: program(), addressOf, memories: kept.memories, options: { calls: CALLS, seconds: 1 } });
  check(Object.keys(FUNCTIONS).every(name => others.functions?.find(f => f.name === name)?.kind === 'same'), 'and the functions play never ran are still the same, from power-on memory and from another function\'s');

  const wrong = playFile(['if (light > FULL)', 'if (light >= FULL)']);
  const missed = await shining(wrong);
  check(missed.by.Shine?.kind === 'unchecked', 'a wrong twin of it isn\'t found from the memory of power-on, where nothing of it runs');
  const caught = await shining(wrong, {}, kept.memories);
  check(caught.by.Shine?.kind === 'differs' && /from the memory of made-up-play at frame \d+/.test(caught.by.Shine.line) && /at 0x0200044[0-3], in the work memory/.test(caught.by.Shine.line), `and is from a memory of play: ${caught.by.Shine?.line ?? caught.error}`);

  // the call it differs at has the memory of play it started from with it, so it's made again with no memories at all
  const recalled = await shining(wrong, {}, null, { only: PLAYED.Shine, replay: caught.by.Shine?.began });
  check(recalled.by.Shine?.kind === 'differs' && recalled.by.Shine.line === caught.by.Shine?.line, `and that call made again by itself, with no memories of play to hand, says the same: ${recalled.by.Shine?.line ?? recalled.error}`);
  const relit = await shining(playFile(), {}, null, { only: PLAYED.Shine, replay: caught.by.Shine?.began });
  check(relit.by.Shine?.kind === 'same', `and with the twin as it should be, leaves the same memory: ${relit.by.Shine?.line ?? relit.error}`);

  const retaken = await taking('memories-again');
  const everyImage = ({ memories }) => addresses.flatMap(address => memories.of(address).map(memory => memory.image()));
  const sameImages = (one, other) => everyImage(one).every((image, i) => image.equals(everyImage(other)[i]));
  check(retaken.list === kept.list && sameImages(retaken, kept), 'the same recording gives the same memories again');

  // what a play showed is kept for the next check of the game that asks, whoever does (#2666): nothing is played twice,
  // and what comes out is what playing everything again gives
  const known = await taking('memories-known', { store: kept.store });
  check(known.opened === 0 && known.list === kept.list, 'and the next check of the game has them with nothing played');
  check(hasMemories(known.folder, known.key, kept.store) && !hasMemories(known.folder, `${known.key}0`, kept.store), 'which says whose they are');
  const two = [...plays, { name: 'made-up-longer', buttons: [...plays[0].buttons, ...Array.from({ length: 60 }, (_, i) => (i % 20 < 10 ? 2 : 0))], sets: [] }];
  const both = await taking('memories-both', { from: two }), added = await taking('memories-added', { store: kept.store, from: two });
  check(both.list !== kept.list && added.list === both.list && sameImages(added, both), 'a recording more gives the memories both give from nothing');
  check(both.opened === 2 && added.opened === 1, `with that recording alone played: ${added.opened} play, where from nothing it's ${both.opened}`);
  const [, ...later] = addresses, fewer = await taking('memories-fewer', { of: later, others: addresses }), written = await taking('memories-written', { store: fewer.store });
  check(fewer.list !== kept.list && written.opened === 0 && written.list === kept.list, 'a function written after the plays were made has its memories, with nothing played');
  const back = await taking('memories-back', { store: kept.store });
  check(back.opened === 0 && back.list === kept.list, 'and a recording that goes leaves the memories there were before it');
  // a memory that went, what's known of the play cut short, and what's known of it that isn't so
  const { store, key } = written, digest = JSON.parse(kept.list).memories[0].at(-1), [known1] = readdirSync(join(store, 'plays')), playedIn = join(store, 'plays', known1);
  check(hasMemories(written.folder, key, store), 'every memory it names is there');
  rmSync(join(store, 'images', digest.slice(0, 2), digest));
  check(!hasMemories(written.folder, key, store), 'and one that isn\'t any more is missed');
  const again = await taking('memories-gone', { store });
  check(again.opened === 1 && again.list === kept.list && sameImages(again, kept), 'then taken again, the same');
  writeFileSync(playedIn, readFileSync(playedIn).subarray(0, 40));
  const short = await taking('memories-short', { store });
  check(short.opened === 1 && short.list === kept.list, 'what\'s known of a play is learnt again when its file was cut short');
  const untrue = JSON.parse(readFileSync(playedIn, 'utf8'));
  writeFileSync(playedIn, JSON.stringify({ ...untrue, starts: untrue.starts.map((n, i) => (i % 3 === 1 && n > 40 && n < 140 ? n - 1 : n)), looked: [] }));
  const put = await taking('memories-untrue', { store });
  check(put.opened === 2 && put.list === kept.list && sameImages(put, kept), 'and so it is when it says what the play doesn\'t show');
  const recaught = await shining(wrong, {}, retaken.memories);
  check(recaught.by.Shine?.line === caught.by.Shine?.line, 'and the same seed the same calls, so the difference is found at the same one');
  const elsewhere = await shining(wrong, { seed: 7 }, kept.memories);
  check(elsewhere.by.Shine?.kind === 'differs', 'and another seed finds it too');

  const began = Date.now();
  const stuck = await shining(playFile(['lamp->light = light;', 'if (by == 7) for (;;) lamp->lit++;\n  lamp->light = light;']), {}, kept.memories);
  check(stuck.by.Shine?.kind === 'never' && /still going after 1 second/.test(stuck.by.Shine.line) && Date.now() - began < 60000, `a twin that never comes back from a memory of play is stopped and said: ${stuck.by.Shine?.line ?? stuck.error}`);

  const inside = relative(REPO, kept.folder);
  // by git's answer, as what it prints back has / where Windows' paths have \
  const ignored = spawnSync('git', ['check-ignore', '-q', inside], { cwd: REPO }).status === 0;
  check(!inside.startsWith('..') && inside.startsWith('.dreamports') && ignored, `the memories are in ${inside.split('\\').join('/')}/, which git leaves out`);
  // a version's calls kept to be made again are beside its memories
  const callsIn = relative(REPO, callsFolder('made-up/c'));
  check(callsIn.split('\\').join('/') === '.dreamports/twin/made-up/c/calls' && spawnSync('git', ['check-ignore', '-q', callsIn], { cwd: REPO }).status === 0, `and the call a run keeps to be made again goes in ${callsIn.split('\\').join('/')}/, which git leaves out too`);
  const after = changed();
  check(after === before, `and nothing the repository tracks has changed${after === before ? '' : `: ${after.trim().split('\n').slice(0, 3).join('; ')}`}`);
} finally {
  second.original.close();
}

rmSync(work, { recursive: true, force: true });
if (failures.length) {
  console.error(`\n${failures.length} failed.`);
  process.exit(1);
}
console.log('\nThe function check says the same of what is the same, and finds what isn\'t.');

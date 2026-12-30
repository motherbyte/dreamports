// npm run test:stack: the console's stack in a Dreamport (kit/gba/c/stack.c, ../gba/stack.mjs), measured against the
// reference emulator with a program of the project's own (stack/leftovers.c), so it needs nobody's copy of any game.
// The console's own compiler builds the program into a made-up cartridge, each function at the address its comment
// names, and mGBA runs it. In it, Keep keeps gKept's address in a register across its call of Push, which saves that
// register on the stack with its return address, and Read then hands Copy a struct it set one word of, where those
// were left. The same C, built for a Dreamport with the stack's calls added from the compiler's own assembly, has to
// copy the same words and leave the stack the same, and without them it has to copy others.
//
// A call to the BIOS pushes on the game's stack too (kit/gba/c/stack.h, gba_stack_swi): Split divides through it and
// Fill copies through it, each by a stub of the cartridge's, a swi and back, whose twins are the kit's own BIOS
// library's. What the BIOS pushed is on mGBA's stack afterwards, and on the Dreamport's with the stubs saying their
// swi, and not without. And in the function check, Under has a word set in the 8 bytes its division took under its
// frame: the same memory as the original's with the library's stub, and not with one that says nothing.
//
// The rest of the program has what the arithmetic of a register can't say, each a rule of the stack's own
// (../gba/stack.mjs): a call through a pointer (Through), a pointer into memory the Dreamport keeps elsewhere (Far), a
// register that holds a local worked out from memory (Local), a function proven only at its start (Pass, under
// Wrap), and a routine the cartridge has in assembly, whose twin is C (Hand, from stack/routines.s, as a library's
// table keeps one), and a parameter kept in a register across a call, one the C may set again to an address of its own
// (Hold) and one with a number added (Field), a register only a branch says the number of (Pick, #2119), and a field
// the C reads through a pointer in memory into a register (Data, #2218), and a local the compiler keeps in the frame on
// one way and in a register on another, so it stores it there only on the first (Sense, #2224), all under Params. With
// each rule the stack is mGBA's, and without it it isn't.
//
// And the function check (../gba/twin.mjs) builds the same copy for a call of Again, which does what Main's first two
// calls do in one call: the same memory as the original's with the copy, and not without it. And for a call of Top,
// which copies what it pushed itself: the register the check's call starts with and where it goes back to, which the
// program that calls the original says (#1896).

import { mkdirSync, readdirSync, readFileSync, rmSync, utimesSync, writeFileSync } from 'node:fs';
import { dirname, join, relative } from 'node:path';
import { fileURLToPath } from 'node:url';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { WASM_FLAGS, buildWasm } from '../lib/c.mjs';
import { compileFile } from '../gba/match.mjs';
import { buildCompilers, isCompilerBuilt } from '../gba/agbcc.mjs';
import { withBuildTools } from '../gba/build.mjs';
import { ensureOriginal, runOriginal } from '../gba/original.mjs';
import { memorySpec } from '../lib/memory.mjs';
import { openStacks, reachedFrom, stackedCopy, stackOfFile, syntaxOf, withStack } from '../gba/stack.mjs';
import { routineMap } from '../gba/stack-map.mjs';
import { checkFile, ensureCaller, openBuild, openOriginal } from '../gba/twin.mjs';
import { madeUpGame } from './made-up-game.mjs';
import { BIOS, CARTRIDGE, VIA, place } from './twin/cartridge.mjs';

const HERE = fileURLToPath(new URL('./stack/', import.meta.url));
const WORK = join(LOCAL, 'tmp', 'stack-test');
const PROGRAM = join(HERE, 'leftovers.c'), ROUTINES = join(HERE, 'routines.s');
const compiler = { name: 'agbcc', flags: ['-mthumb-interwork', '-O2', '-fprologue-bugfix'] };
const FUNCTIONS = { Keep: 0x08000200, Push: 0x08000240, Inner: 0x08000280, Read: 0x080002C0, Copy: 0x08000300, Main: 0x08000740, Deep: 0x08000380, Through: 0x080003C0, Far: 0x08000400, Local: 0x08000440, Pass: 0x08000480, Wrap: 0x080004C0, Take: 0x08000600, Look: 0x08000640, Hand: 0x08000700, Again: 0x08000800, Top: 0x08000880, Hold: 0x08000A00, Field: 0x08000A40, Params: 0x08000C80, Pick: 0x08000AC0, Spare: 0x08000B00, Four: 0x08000B40, Wide: 0x08000B80, Wider: 0x08000C00, Twice: 0x08000D00, Data: 0x08000D40, Slots: 0x08000D80, Probe: 0x08000E00, Sense: 0x08000E40, Low: 0x08001080, Senses: 0x080010C0, Within: 0x08001140, Heavy: 0x08001180, Beside: 0x08001200, Shift: 0x080012C0, Spill: 0x08001340, More: 0x08001400, Lift: 0x08001540, Fork: 0x08001580, Give: 0x080015C0, Given: 0x08001600 };
// those the cartridge has as the console's compiler builds the C, all but the routine in assembly
const COMPILED = new Set(Object.keys(FUNCTIONS).filter(name => name !== 'Hand'));
const NAMED = new Map([['gKept', 0x03000100], ['gOther', 0x03000104], ['gInner', 0x03000108], ['gDone', 0x0300010C], ['gOut', 0x03000110],
  ['gMore', 0x03000120], ['gFirst', 0x03000124], ['gSecond', 0x03000128], ['gThrough', 0x0300012C], ['gSeen', 0x03000130], ['gSeed', 0x03000134], ['gLocal', 0x03000138], ['gPass', 0x0300013C], ['gWrap', 0x03000140], ['gHanded', 0x03000144], ['gTop', 0x03000148], ['gTopLeft', 0x03000200],
  ['gThroughLeft', 0x03000180], ['gFarLeft', 0x03000198], ['gLocalLeft', 0x030001B0], ['gPassLeft', 0x030001C8], ['gHandLeft', 0x030001E0],
  ['gFar', 0x0E000000]]);
// the functions that call the BIOS, and what they keep; the cartridge's stubs for its division and its copy, swi 6 and
// swi 11 and back; and the kit's library of those stubs, whose twins say each swi to the stack
const SWI = { Split: 0x08000900, Fill: 0x08000940, Poke: 0x08000980, Under: 0x080009C0 };
Object.assign(FUNCTIONS, SWI);
for (const name of Object.keys(SWI)) COMPILED.add(name);
for (const [name, address] of [['gSplit', 0x0300014C], ['gFill', 0x03000150], ['gFilled', 0x03000154], ['gUnder', 0x03000160], ['gSplitLeft', 0x03000220], ['gFillLeft', 0x03000240]]) NAMED.set(name, address);
// what Hold and Field are handed, and what they left (#2117)
for (const [name, address] of [['gHeld', 0x03000164], ['gHoldLeft', 0x03000260], ['gFieldLeft', 0x03000278], ['gBox', 0x03000290], ['gPick', 0x03000168], ['gPickLeft', 0x030002A0],
  ['gSpared', 0x0300016C], ['gSpareLeft', 0x030002B8], ['gWider', 0x030002D0], ['gWide', 0x030002E8], ['gFour', 0x03000170]]) NAMED.set(name, address);
// the two words Twice may keep the address of, and what it left (#2216)
for (const [name, address] of [['gTwiceA', 0x03000300], ['gTwiceB', 0x03000304], ['gTwiceLeft', 0x03000308]]) NAMED.set(name, address);
// the struct Data reads a field of, the pointer to it in memory, what it saw and what it left (#2218)
for (const [name, address] of [['gSlotOwn', 0x03000320], ['gSlot', 0x03000328], ['gSlotSeen', 0x0300032C], ['gSlotLeft', 0x03000330]]) NAMED.set(name, address);
// what Probe gives back and what Sense left (#2224)
for (const [name, address] of [['gProbe', 0x03000348], ['gSenseLeft', 0x0300034C]]) NAMED.set(name, address);
// what Within saw of the field its test read and what it left (#2241)
for (const [name, address] of [['gWithinSeen', 0x03000364], ['gWithinLeft', 0x03000368], ['gHeavy', 0x03000380], ['gBesideLeft', 0x03000398]]) NAMED.set(name, address);
// what Shift and Spill keep and left (#2316), and where the cartridge has the const ShiftInfo struct
for (const [name, address] of [['gShifted', 0x030003B0], ['gShiftLeft', 0x030003B4], ['gSpilled', 0x030003CC], ['gSpill', 0x030003D0], ['gSpillLeft', 0x030003D4]]) NAMED.set(name, address);
// what Lift keeps and left (#2408)
for (const [name, address] of [['gLifted', 0x030003EC], ['gLiftLeft', 0x030003F0]]) NAMED.set(name, address);
// what Fork keeps and left, each way (#2661)
for (const [name, address] of [['gForked', 0x03000408], ['gForkLeft', 0x0300040C], ['gForkLeft2', 0x03000424]]) NAMED.set(name, address);
// what Give hands on and left (#2734)
for (const [name, address] of [['gGiven', 0x0300043C], ['gGiveLeft', 0x03000440]]) NAMED.set(name, address);
const SHIFT_INFO = 0x08001500;
// what the compiler calls to call through a pointer in r4 to r7, as Sense does, beside the four the made-up cartridge
// has: bx r4 to bx r7
const VIA_HIGH = { _call_via_r4: 0x08000520, _call_via_r5: 0x08000524, _call_via_r6: 0x08000528, _call_via_r7: 0x0800052C };
const STUBS = { Div: BIOS.Div, CpuSet: 0x08000518 }, SWI_OF = { Div: 6, CpuSet: 11 };
const BIOS_FILE = join(REPO, 'kit', 'gba', 'c', 'lib', 'bios', 'bios.c');
const biosCompiler = { name: 'agbcc', flags: ['-mthumb-interwork', '-O2'] };
// where mGBA's BIOS goes back to from the routine a swi runs, which a copy's routine saves, and the copy Fill asks for
const BIOS_BACK = 0x000000A4, FILL_CONTROL = 0x04000001;
// where the Dreamport keeps what the console has at gFar, and the console's address of a pointer into it
const FAR_HERE = 0x03000500, FAR_BYTES = 0x100;
// the start, in ARM at 0x080000C0: ldr r0, =Main + 1; mov lr, pc; bx r0; and then b . at 0x080000CC, where Main
// comes back to
const START = [0xE59F0008, 0xE1A0E00F, 0xE12FFF10, 0xEAFFFFFE, FUNCTIONS.Main + 1], BACK = 0x080000CC;
// what's compared: the program's values, and the stack under Main's own frame, whose first push is the start's r4,
// which no C gives
const VALUES = { address: 0x03000100, bytes: 0x358 }, STACK = { address: 0x03007E00, bytes: 0xF4 };

let failed = 0;
const check = (ok, what) => {
  console.log(`  ${ok ? 'ok' : 'FAILED'}: ${what}`);
  if (!ok) failed++;
};
const words = (bytes, from, count) => Array.from({ length: count }, (_, i) => bytes.readUInt32LE(from + 4 * i));
const hex = n => `0x${n.toString(16).toUpperCase()}`;

if (!isCompilerBuilt(compiler.name)) withBuildTools(console.log, tools => buildCompilers([compiler.name], console.log, tools));
ensureOriginal(console.log);
mkdirSync(WORK, { recursive: true });

console.log('The console\'s stack in a Dreamport, beside the reference emulator, on a made-up program:');

// the cartridge, as the console's compiler builds the program
const built = await compileFile({ file: PROGRAM, compiler, work: join(WORK, 'leftovers') });
if (built.error) throw new Error(built.error);
const { rom } = madeUpGame({ size: 0x80000 });
START.forEach((word, i) => rom.writeUInt32LE(word, 0xC0 + 4 * i));
rom.writeUInt8(12, SHIFT_INFO - CARTRIDGE + 28);
place(rom, built.assembly, FUNCTIONS, new Map([...NAMED, ['gShiftInfo', SHIFT_INFO], ...Object.entries(STUBS), ...Object.entries(VIA_HIGH)]));
// no function runs into the next one's place
{
  const made = [...built.made.symbols].filter(([name, symbol]) => symbol.function && FUNCTIONS[name]).map(([name, symbol]) => ({ name, at: symbol.at })).sort((a, b) => a.at - b.at);
  const places = Object.values(FUNCTIONS).sort((a, b) => a - b);
  made.forEach((f, i) => {
    const bytes = (made[i + 1]?.at ?? built.made.sections['.text'].bytes.length) - f.at, next = places.find(address => address > FUNCTIONS[f.name]);
    if (next !== undefined && FUNCTIONS[f.name] + bytes > next) throw new Error(`${f.name} is ${bytes} bytes, more than its place in the made-up cartridge has.`);
  });
}
// the stubs: swi 6 and swi 11, each with bx lr after it
for (const [name, address] of Object.entries(STUBS)) {
  rom.writeUInt16LE(0xDF00 | SWI_OF[name], address - CARTRIDGE);
  rom.writeUInt16LE(0x4770, address - CARTRIDGE + 2);
}
// Hand as the routine in assembly, over what the compiler made of its twin
const routines = readFileSync(ROUTINES, 'utf8');
place(rom, routines, { Hand: FUNCTIONS.Hand }, new Map(Object.entries(FUNCTIONS).map(([name, address]) => [name, address + 1])));
// what the compiler calls to call through a pointer: bx r0 to bx r3
Object.values(VIA).forEach((address, register) => rom.writeUInt16LE(0x4700 | register << 3, address - CARTRIDGE));
Object.values(VIA_HIGH).forEach((address, k) => rom.writeUInt16LE(0x4700 | (4 + k) << 3, address - CARTRIDGE));
const cartridge = join(WORK, 'cartridge.gba');
writeFileSync(cartridge, rom);
const ran = await runOriginal({ copy: cartridge, frames: 3, buttons: [0, 0, 0], memory: { spec: memorySpec([VALUES, STACK], 2) } });
const theirs = Buffer.from(ran.memory.bytes);
const theirOut = words(theirs, 0x10, 4), theirStack = theirs.subarray(VALUES.bytes);
check(theirOut[0] === 5 && theirOut[1] === NAMED.get('gKept'), `in mGBA, Copy finds what Push saved: ${theirOut.map(hex).join(', ')}`);

// the same C for a Dreamport: with the stack's calls, from the compiler's own assembly, and without them
// the kit's BIOS library first: what each of its stubs leaves of r1 to r3, which the program's calls of them keep (#2120)
const biosMap = await stackOfFile({ file: BIOS_FILE, root: dirname(BIOS_FILE), includes: [dirname(BIOS_FILE)], compiler: biosCompiler, work: join(WORK, 'bios-g') });
if (biosMap.error) throw new Error(biosMap.error);
const keeps = new Map(Object.entries(biosMap.functions).filter(([, f]) => f.leaves.length).map(([name, f]) => [name, f.leaves]));
const map = await stackOfFile({ file: PROGRAM, root: HERE, includes: [HERE], compiler, work: join(WORK, 'leftovers-g'), keeps });
if (map.error) throw new Error(map.error);
const keep = map.functions.Keep?.calls.find(c => c.callee === 'Push'), read = map.functions.Read;
check(keep?.regs?.r4?.symbol === 'gKept', `the compiler's assembly says Keep holds gKept's address in r4 at its call of Push: ${JSON.stringify(keep?.regs)}`);
check(JSON.stringify(map.functions.Push?.pushes) === JSON.stringify([{ reg: 'r4', slot: -8 }, { reg: 'lr', slot: -4 }]), 'and Push saves r4 and its return address');
check(read?.locals.some(l => l.name === 'box' && l.fbreg === 0 && l.bytes === 16) && read.frame === 16, 'and Read keeps its box at its frame\'s start, 16 bytes');
const kit = [join(REPO, 'kit', 'c'), join(REPO, 'kit', 'gba', 'c')];
const inRepo = path => relative(REPO, path).split('\\').join('/');
const args = [...WASM_FLAGS, '-std=c11', '-O2', '-funsigned-char', ...kit.flatMap(folder => ['-I', inRepo(folder)])];
const text = readFileSync(PROGRAM, 'utf8');
const files = { tools: { test: { stack: { 'leftovers.c': Buffer.from(text) } } }, kit: { c: {}, gba: { c: { 'stack.h': readFileSync(join(REPO, 'kit', 'gba', 'c', 'stack.h')) } } } };
const tree = await syntaxOf(PROGRAM, REPO, args, files);
// a file clang can't read says what clang said of it, where it once said only that clang stopped (#2240)
const unread = { tools: { test: { stack: { 'unread.c': Buffer.from('int Unread(void) { return Undeclared(); }\n') } } } };
const unreadSaid = await syntaxOf(join(HERE, 'unread.c'), REPO, args, unread).then(() => '', error => error.message);
check(unreadSaid.startsWith('Clang didn\'t read unread.c:\n') && /Undeclared/.test(unreadSaid), `a file clang can't read stops with what clang said of it: ${unreadSaid.split('\n').slice(0, 2).join(' ')}`);
const addressOf = name => (FUNCTIONS[name] ? FUNCTIONS[name] + 1 : null);
const table = routineMap(routines).routines;
const stacked_ = async (options = {}) => withStack({ file: inRepo(PROGRAM), text, tree: await syntaxOf(PROGRAM, REPO, args, files), map, matched: COMPILED, addressOf, routines: table, keeps, ...options });
const made = await stacked_();
// the kit's BIOS library with the stack's calls, as a version's build takes it: each stub's start, from the compiler's
// own assembly of it, and in its C the swi it says
const biosText = readFileSync(BIOS_FILE, 'utf8');
// with the kit's headers, as its stack.h takes the C library's
const headers = folder => Object.fromEntries(readdirSync(folder).filter(name => name.endsWith('.h')).map(name => [name, readFileSync(join(folder, name))]));
const biosFiles = { kit: { c: headers(kit[0]), gba: { c: { ...headers(kit[1]), lib: { bios: { 'bios.c': Buffer.from(biosText) } } } } } };
const biosMade = withStack({ file: inRepo(BIOS_FILE), text: biosText, tree: await syntaxOf(BIOS_FILE, REPO, args, biosFiles), map: biosMap, matched: new Set(Object.keys(biosMap.functions)), addressOf: name => (STUBS[name] ? STUBS[name] + 1 : null) });
const biosStacked = join(WORK, 'bios-stacked.c'), biosQuiet = join(WORK, 'bios-quiet.c'), biosWork = join(WORK, 'bios-work.c');
writeFileSync(biosStacked, `${biosMade.header}\n${biosMade.text}`);
// the same with no stub saying its swi
writeFileSync(biosQuiet, `${biosMade.header}\n${biosMade.text.replace(/gba_stack_swi\([^;]*;/g, '')}`);
// the BIOS's work, which a version's own hardware does: a division, and a copy or a fill of words or halfwords
writeFileSync(biosWork, `int console_div(int num, int denom) { return num / denom; }
int console_mod(int num, int denom) { return num % denom; }
void console_cpu_set(const void *src, void *dest, unsigned int control) {
  unsigned int count = control & 0x1FFFFF, fixed = control >> 24 & 1, i;
  if (control >> 26 & 1) for (i = 0; i < count; i++) ((unsigned int *)dest)[i] = ((const unsigned int *)src)[fixed ? 0 : i];
  else for (i = 0; i < count; i++) ((unsigned short *)dest)[i] = ((const unsigned short *)src)[fixed ? 0 : i];
}
void console_cpu_fast_set(const void *src, void *dest, unsigned int control) { console_cpu_set(src, dest, control | 0x04000000); }
void console_vblank_intr_wait(void) {}
`);
// the one gap the program has: the probe Sense loads again before each call, from where Senses handed it on the stack,
// which a register holds that neither Probe nor the call through it pushes
const probeGap = gap => /^Sense line \d+, r\d at its call of a function through a pointer: a load from memory$/.test(gap);
const otherGaps = made.gaps.filter(gap => !probeGap(gap));
check(otherGaps.length === 0 && made.gaps.some(probeGap), `the program's stack has no gaps but the probe Sense loads again before each call${otherGaps.length ? `: ${otherGaps.join('; ')}` : ''}`);
const stacked = join(WORK, 'stacked.c'), plain = join(WORK, 'plain.c'), run = join(WORK, 'run.c');
writeFileSync(stacked, `${made.header}\n${made.text}`);
writeFileSync(plain, text);
// the start as the cartridge's: the stack where mGBA's start leaves it, and Main called from the ARM start
// with the module's memory reaching the fast work memory, where the console keeps both
writeFileSync(run, `#include "stack.h"\nconst unsigned char gShiftInfo[32] = { [28] = 12 };\nvoid Main(void);\nstatic uint32_t far(uint32_t pointer) { return pointer - ${hex(FAR_HERE)}u < ${hex(FAR_BYTES)}u ? ${hex(NAMED.get('gFar'))}u + (pointer - ${hex(FAR_HERE)}u) : pointer; }\n__attribute__((export_name("run"))) void run(void) {\n  unsigned have = __builtin_wasm_memory_size(0), need = (0x03008000u + 65535) / 65536;\n  if (have < need) __builtin_wasm_memory_grow(0, need - have);\n  gba_stack_addresses(far);\n  gba_stack_start(0x03007F00u);\n  gba_stack_call(${hex(BACK)}u);\n  Main();\n}\n`);
const dreamport = async (program, name, bios = biosStacked) => {
  const out = join(WORK, `${name}.wasm`);
  await buildWasm([program, bios, biosWork, run, join(REPO, 'kit', 'gba', 'c', 'stack.c'), join(REPO, 'kit', 'c', 'libc.c')], out, { folders: kit, flags: ['-funsigned-char', '-Wl,--export-table'], addressOf: n => (n === 'gFar' ? FAR_HERE : NAMED.get(n) ?? null) });
  const imports = { env: new Proxy({}, { get: (_, n) => () => { throw new Error(`called ${String(n)}`); } }) };
  const { instance } = await WebAssembly.instantiate(readFileSync(out), imports);
  instance.exports.run();
  const memory = Buffer.from(instance.exports.memory.buffer);
  return { out: words(memory, NAMED.get('gOut'), 4), left: name_ => words(memory, NAMED.get(name_), 6), stack: memory.subarray(STACK.address, STACK.address + STACK.bytes) };
};
const mine = await dreamport(stacked, 'stacked'), without = await dreamport(plain, 'plain', BIOS_FILE);
// with Push not proven by the same bytes: its frame still takes its room, so Keep's saved register is where Copy
// finds it, and Push's own two pushes are left out, and listed
const unproven = withStack({ file: inRepo(PROGRAM), text, tree: await syntaxOf(PROGRAM, REPO, args, files), map, matched: new Set([...COMPILED].filter(name => name !== 'Push')), addressOf, routines: table });
const partly = join(WORK, 'partly.c');
writeFileSync(partly, `${unproven.header}\n${unproven.text}`);
const part = await dreamport(partly, 'partly');
check(mine.out.every((w, i) => w === theirOut[i]), `with the stack, Copy copies the same words: ${mine.out.map(hex).join(', ')}`);
const differs = stack => [...stack].map((b, i) => (b !== theirStack[i] ? i : -1)).filter(i => i >= 0);
const differing = differs(mine.stack).length;
check(differing === 0, `and the stack under Main's frame is the same, byte for byte: ${STACK.bytes - differing} of ${STACK.bytes}`);
check(!without.out.every((w, i) => w === theirOut[i]), `without it, Copy copies other words: ${without.out.map(hex).join(', ')}`);
check(part.out[0] === theirOut[0] && part.out[1] === 0 && part.out[2] === 0 && part.out[3] === theirOut[3], `with Push not proven by its bytes, its frame keeps its room, so Copy still finds what Keep saved, and Push's own pushes are left out: ${part.out.map(hex).join(', ')}`);
check(unproven.gaps.some(gap => gap.startsWith('Push: not proven by the same bytes')), `and that's listed: ${unproven.gaps.join('; ')}`);

// each rule alone: without it the stack isn't mGBA's
const built_ = async (name, options) => {
  const one = await stacked_(options), path = join(WORK, `${name}.c`);
  writeFileSync(path, `${one.header}\n${one.text}`);
  return { ...(await dreamport(path, name)), gaps: one.gaps.filter(gap => !probeGap(gap)) };
};
const theirLeft = name => words(theirs, NAMED.get(name) - VALUES.address, 6);
const sameLeft = (run, name) => run.left(name).every((w, i) => w === theirLeft(name)[i]);
const show = list => list.map(hex).join(', ');
check(['gThroughLeft', 'gFarLeft', 'gLocalLeft', 'gPassLeft', 'gHandLeft'].every(name => sameLeft(mine, name)), `what each of the later functions left is what mGBA's left: ${show(theirLeft('gThroughLeft'))}; ${show(theirLeft('gFarLeft'))}; ${show(theirLeft('gLocalLeft'))}; ${show(theirLeft('gPassLeft'))}; ${show(theirLeft('gHandLeft'))}`);
const via = map.functions.Through?.calls.find(c => c.callee === null);
check(via?.through && via.returnOffset === via.offset + 4, `the compiler's assembly has Through's call through a pointer, in ${via?.through}`);
check(theirLeft('gThroughLeft').includes(FUNCTIONS.Through + via.returnOffset + 1), 'and mGBA\'s stack has where it goes back to');
const noThrough = await built_('no-through', { without: new Set(['through']) });
check(!sameLeft(noThrough, 'gThroughLeft') && sameLeft(noThrough, 'gFarLeft'), `without the call through a pointer, where Deep goes back to is missing: ${show(noThrough.left('gThroughLeft'))}`);
check(theirLeft('gFarLeft').includes(NAMED.get('gFar')), 'mGBA\'s stack has the pointer Far keeps, at the console\'s address');
const noPointers = await built_('no-pointers', { without: new Set(['pointers']) });
check(!sameLeft(noPointers, 'gFarLeft') && noPointers.left('gFarLeft').includes(FAR_HERE) && sameLeft(noPointers, 'gThroughLeft'), `without the console's address of a pointer, the one Far keeps is the Dreamport's own: ${show(noPointers.left('gFarLeft'))}`);
const home = map.functions.Local?.registers.find(l => l.name === 'local'), call = map.functions.Local?.calls.find(c => c.callee === 'Deep');
check(home && call?.regs?.[home.reg]?.unknown !== undefined && call.writers[home.reg].every(w => !w.entry), `the compiler keeps Local's local in ${home?.reg}, which its arithmetic can't follow: ${call?.regs?.[home?.reg]?.unknown}`);
const noLocals = await built_('no-locals', { without: new Set(['locals']) });
check(!sameLeft(noLocals, 'gLocalLeft') && noLocals.gaps.filter(gap => gap.startsWith('Local ')).length === 1 && sameLeft(noLocals, 'gFarLeft'), `without the local a register holds, it's missing, and listed: ${show(noLocals.left('gLocalLeft'))}; ${noLocals.gaps.join('; ')}`);
// Pass proven only at its start: what it pushes is kept, and Main's other register reaches Deep through it, while its
// own register and where Deep goes back to stay out; not proven at all, those are out too
const start = map.functions.Pass?.start, passAt = FUNCTIONS.Pass - CARTRIDGE, twinAt = built.made.symbols.get('Pass').at;
const sameStart = start && !start.loads && Buffer.compare(rom.subarray(passAt, passAt + start.bytes), Buffer.from(built.made.sections['.text'].bytes).subarray(twinAt, twinAt + start.bytes)) === 0;
check(sameStart && start.bytes >= 2, `Pass's start is ${start?.bytes} bytes, the cartridge's own`);
const others = new Set([...COMPILED].filter(name => name !== 'Pass'));
const startOnly = await built_('start-only', { matched: others, starts: new Set(['Pass']) }), notAtAll = await built_('not-at-all', { matched: others });
const wrong = run => run.left('gPassLeft').filter((w, i) => w !== theirLeft('gPassLeft')[i]).length;
const passed = theirLeft('gPassLeft').indexOf(NAMED.get('gMore'));
check(passed >= 0 && startOnly.left('gPassLeft')[passed] === NAMED.get('gMore') && notAtAll.left('gPassLeft')[passed] !== NAMED.get('gMore'),
  'with Pass proven only at its start, the register of Main\'s it doesn\'t save reaches Deep, which saves it as mGBA\'s does, and with Pass not proven at all it doesn\'t');
check(wrong(startOnly) > 0 && wrong(startOnly) < wrong(notAtAll), `its own register and where Deep goes back to stay out: ${wrong(startOnly)} of the six words differ, and ${wrong(notAtAll)} with Pass not proven at all (${show(startOnly.left('gPassLeft'))}; ${show(notAtAll.left('gPassLeft'))})`);
check(startOnly.gaps.some(gap => gap.startsWith('Pass: proven only at its start')), `and that's listed: ${startOnly.gaps.join('; ')}`);

// Hand from the table: the routine's pushes, its high register saved through a low one, the number and the parameter it
// keeps, and where Inner goes back to, as mGBA's; without the table, its twin only takes the room the compiler gives
// its C, and they're missing
const hand = table.Hand;
check(hand?.instrs.filter(ins => ins.writes.length).length === 4 && hand.instrs.find(ins => ins.anchor?.kind === 'call')?.sp === -28, `the table gives Hand's four stores to the stack and its call 28 bytes down: ${JSON.stringify(hand?.instrs.flatMap(ins => ins.writes.map(w => w.slot)))}`);
check(theirLeft('gHandLeft')[1] === NAMED.get('gHanded') && theirLeft('gHandLeft')[3] === NAMED.get('gDone'), `mGBA's stack has the parameter Hand kept on its frame, the start's r8 it saved through r4, and Main's registers: ${show(theirLeft('gHandLeft'))}`);
const noRoutines = await built_('no-routines', { without: new Set(['routines']) });
check(!sameLeft(noRoutines, 'gHandLeft') && sameLeft(noRoutines, 'gPassLeft'), `without the table, what Hand left is missing: ${show(noRoutines.left('gHandLeft'))}`);
check(made.text.includes('gba_stack_asm_enter(&gba_asm_Hand)') && noRoutines.gaps.some(gap => gap.startsWith('Hand:')), `its twin starts from the table's frame, and without the table that's listed: ${noRoutines.gaps.filter(gap => gap.startsWith('Hand:')).join('; ')}`);

// A call to the BIOS: what it pushes on the game's stack is there afterwards, as mGBA's BIOS leaves it. After Split's
// division, where the stub goes back to, above r2, which no C gives and is a gap; after Fill's copy, all of what Look
// reads: one of Main's registers and where the copy's routine goes back to in the BIOS, which that routine saved, the
// copy's third value, which was in r2, where the stub goes back to, and Main's register Fill saved
const divides = map.functions.Split?.calls.find(c => c.callee === 'Div'), copies = map.functions.Fill?.calls.find(c => c.callee === 'CpuSet');
const splitBack = FUNCTIONS.Split + (divides?.returnOffset ?? 0) + 1, fillBack = FUNCTIONS.Fill + (copies?.returnOffset ?? 0) + 1;
check(divides && theirLeft('gSplitLeft')[4] === splitBack, `mGBA's stack has where Split's division goes back to, which the BIOS pushed: ${show(theirLeft('gSplitLeft'))}`);
check(mine.left('gSplitLeft')[4] === splitBack, `and so has the Dreamport's: ${show(mine.left('gSplitLeft'))}`);
const filled = theirLeft('gFillLeft');
check(copies && filled[1] === NAMED.get('gMore') && filled[2] === BIOS_BACK && filled[3] === FILL_CONTROL && filled[4] === fillBack && filled[5] === NAMED.get('gDone'),
  `mGBA's stack has what the BIOS pushed for Fill's copy, a register of Main's, where its routine goes back to, r2 and where the stub goes back to: ${show(filled)}`);
check(sameLeft(mine, 'gFillLeft'), `and so has the Dreamport's, word for word: ${show(mine.left('gFillLeft'))}`);
const noSwi = await dreamport(stacked, 'no-swi', biosQuiet);
check(noSwi.left('gSplitLeft')[4] !== splitBack && !sameLeft(noSwi, 'gFillLeft') && sameLeft(noSwi, 'gHandLeft'), `with no stub saying its swi, they're missing: ${show(noSwi.left('gSplitLeft'))}; ${show(noSwi.left('gFillLeft'))}`);

// A parameter kept in a register across a call (#2117): Hold's, which its C may set to an address of its own frame, so
// the arithmetic can't say which of the two the register holds, and Field's with a number added, a word of the box
const holds = map.functions.Hold?.calls.find(c => c.callee === 'Deep'), heldIn = map.functions.Hold?.params?.find(p => p.name === 'held')?.location?.reg;
check(heldIn && holds?.regs?.[heldIn]?.unknown !== undefined, `the compiler keeps Hold's parameter in ${heldIn}, which its arithmetic can't follow: ${holds?.regs?.[heldIn]?.unknown}`);
check(theirLeft('gHoldLeft').includes(NAMED.get('gHeld')) && sameLeft(mine, 'gHoldLeft'), `mGBA's stack has the pointer Hold was handed, which Deep saved, and so has the Dreamport's: ${show(theirLeft('gHoldLeft'))}`);
const noParams = await built_('no-params', { without: new Set(['params']) });
check(!sameLeft(noParams, 'gHoldLeft') && noParams.gaps.filter(gap => !/^Sense line \d+, r7 /.test(gap)).length === 1 && noParams.gaps[0].startsWith('Hold') && sameLeft(noParams, 'gLocalLeft'), `without the parameter a register holds, it's missing, and listed: ${show(noParams.left('gHoldLeft'))}; ${noParams.gaps.join('; ')}`);
// A local set in two places and kept in a register across a call (#2216): Twice's, the address of one of two words
// by the seed, which the arithmetic can't say, as the paths to the call disagree
const twices = map.functions.Twice?.calls.find(c => c.callee === 'Deep');
const twiceIn = Object.keys(twices?.regs ?? {}).find(reg => twices.regs[reg].unknown !== undefined);
check(twiceIn, `the compiler keeps Twice's local in a register its arithmetic can't follow at its call of Deep: ${JSON.stringify(twices?.regs)}`);
check(theirLeft('gTwiceLeft').includes(NAMED.get('gTwiceB')) && sameLeft(mine, 'gTwiceLeft'), `mGBA's stack has the address Twice set the second time, which Deep saved, and so has the Dreamport's: ${show(theirLeft('gTwiceLeft'))}`);
check(!sameLeft(noLocals, 'gTwiceLeft') && noLocals.gaps.some(gap => gap.startsWith('Twice ')), `without the local a register holds, it's missing, and listed: ${show(noLocals.left('gTwiceLeft'))}`);
// A field the C reads into a register kept across a call (#2218): Data's, the 16-bit field 6 bytes into the slot the
// pointer in memory names, read through a macro, which no local of a word holds, so the arithmetic stops at the load
const datas = map.functions.Data?.calls.find(c => c.callee === 'Deep');
const dataIn = Object.keys(datas?.loads ?? {}).find(reg => datas.regs[reg]?.unknown === 'a load from memory');
const dataLoad = datas?.loads?.[dataIn];
check(dataLoad?.bytes === 2 && !dataLoad.signed && dataLoad.offset === 6 && dataLoad.base.loaded?.symbol === 'gSlot' && !map.functions.Data.registers.some(r => r.name === 'data'),
  `the compiler keeps Data's field in ${dataIn}, loaded through the pointer it read from gSlot, which its arithmetic can't follow and no local of a word holds: ${JSON.stringify(dataLoad)}`);
check(theirLeft('gSlotLeft').includes(0x2218) && sameLeft(mine, 'gSlotLeft'), `mGBA's stack has the field Data read, which Deep saved, and so has the Dreamport's: ${show(theirLeft('gSlotLeft'))}`);
// And one an if's test reads, where the if leaves when the test fails (#2241): Within's, the slot's field it's handed,
// which the compiler loads for the test straight into the register it keeps across the call, as no line but the test's
// reads it
const withins = map.functions.Within?.calls.find(c => c.callee === 'Deep');
const withinIn = Object.keys(withins?.loads ?? {}).find(reg => withins.regs[reg]?.unknown === 'a load from memory');
const withinLoad = withins?.loads?.[withinIn];
// the lines of Within's test and Beside's
const [withinTest, besideTest] = text.split('\n').flatMap((line, i) => (line.includes('if (!(top <= slot->data') ? [i + 1] : []));
check(withinLoad?.bytes === 2 && withinLoad.offset === 6 && withinLoad.base.value?.param === 'slot' && withinLoad.line === withinTest,
  `the compiler keeps Within's field in ${withinIn}, loaded through the slot it's handed on the test's line: ${JSON.stringify(withinLoad)}`);
check(theirLeft('gWithinLeft').includes(0x2241) && sameLeft(mine, 'gWithinLeft'), `mGBA's stack has the field Within's test read, which Deep saved, and so has the Dreamport's: ${show(theirLeft('gWithinLeft'))}`);
// Beside's, which the compiler moves to r10 from the low register it loaded it in, so the map follows the move back to
// the load
const besides = map.functions.Beside?.calls.find(c => c.callee === 'Heavy');
const besideLoad = besides?.loads?.r10;
check(besideLoad?.bytes === 2 && besideLoad.offset === 6 && besideLoad.base.value?.param === 'slot' && besideLoad.line === besideTest && besides.writers.r10.length === 1,
  `the compiler keeps Beside's field in r10, moved there from the register it loaded it in on the test's line: ${JSON.stringify(besideLoad)}`);
check(theirLeft('gBesideLeft').includes(0x2241) && sameLeft(mine, 'gBesideLeft'), `mGBA's stack has the field Beside's test read, which Heavy saved from r10, and so has the Dreamport's: ${show(theirLeft('gBesideLeft'))}`);
const noFields = await built_('no-fields', { without: new Set(['fields']) });
const fieldGaps = [...new Set(noFields.gaps.map(gap => gap.split(' ')[0]))].sort().join(' ');
check(!sameLeft(noFields, 'gSlotLeft') && !sameLeft(noFields, 'gWithinLeft') && !sameLeft(noFields, 'gBesideLeft') && fieldGaps === 'Beside Data Within' && sameLeft(noFields, 'gTwiceLeft'),
  `without the fields the C reads, they're missing, and listed: ${show(noFields.left('gSlotLeft'))}; ${show(noFields.left('gWithinLeft'))}; ${show(noFields.left('gBesideLeft'))}; ${noFields.gaps.join('; ')}`);
// A local the compiler gives a word of the frame and stores there on one line that sets it and not on another
// (#2224): Sense's offset, stored where it's set to -step, as it's read after a probe, and kept in a register where
// it's set to step * 2, read once by the probe that follows. The first Sense stores -5, and the second leaves it
const senseLine = code => text.split('\n').findIndex(line => line.trim() === code) + 1;
const senseAt = map.functions.Sense?.locals.find(l => l.name === 'offset');
const senseStores = (map.functions.Sense?.stores ?? []).filter(s => senseAt && s.fbreg === senseAt.fbreg);
check(senseAt && senseStores.length === 1 && senseStores[0].line === senseLine('offset = -step;') && senseLine('offset = step * 2;') > 0,
  `the compiler keeps Sense's offset in a word of its frame, which it stores only on the line that sets it to -step: ${JSON.stringify(senseStores.map(s => s.line))}`);
const sensed = theirLeft('gSenseLeft').indexOf(-5 >>> 0);
check(sensed >= 0 && !theirLeft('gSenseLeft').includes(10) && sameLeft(mine, 'gSenseLeft'), `mGBA's stack has the -5 the first Sense stored, which the second left as it was, and so has the Dreamport's: ${show(theirLeft('gSenseLeft'))}`);
const noStores = await built_('no-stores', { without: new Set(['stores']) });
check(noStores.left('gSenseLeft')[sensed] === 10 && !sameLeft(noStores, 'gSenseLeft') && sameLeft(noStores, 'gSlotLeft'), `with every line that sets it writing the frame's word, the second Sense's 10 is there instead: ${show(noStores.left('gSenseLeft'))}`);
const fields = map.functions.Field?.calls.find(c => c.callee === 'Deep');
const fieldIn = Object.keys(fields?.regs ?? {}).find(reg => fields.regs[reg].param === 'box');
check(fieldIn && fields.regs[fieldIn].add === 8, `the compiler's assembly says Field holds its parameter with 8 added in ${fieldIn} at its call of Deep: ${JSON.stringify(fields?.regs?.[fieldIn])}`);
check(theirLeft('gFieldLeft').includes(NAMED.get('gBox') + 8) && sameLeft(mine, 'gFieldLeft'), `mGBA's stack has the address of the box's word, which Deep saved, and so has the Dreamport's: ${show(theirLeft('gFieldLeft'))}`);

// A register only a branch says (#2119): Pick's number, worked out from memory, at the call of Deep in its case 3
const picks = map.functions.Pick?.calls.filter(c => c.callee === 'Deep') ?? [];
const pickIn = Object.keys(picks[0]?.regs ?? {}).find(reg => 'const' in picks[0].regs[reg]);
check(picks.length === 2 && pickIn && picks.map(c => c.regs[pickIn]?.const).join() === '3,5', `the compiler's assembly says Pick holds the number of each case in ${pickIn} at its calls of Deep, as the branches to them say: ${JSON.stringify(picks.map(c => c.regs))}`);
check(theirLeft('gPickLeft').includes(3) && sameLeft(mine, 'gPickLeft'), `mGBA's stack has the number of the case Pick went to, which Deep saved, and so has the Dreamport's: ${show(theirLeft('gPickLeft'))}`);

// r2 at a call of the BIOS (#2120): the kit's stubs leave it as they were called, as mGBA's BIOS pops it after the swi,
// so Spare's second division has its pointer in r2 too, which the BIOS pushes
check(JSON.stringify(keeps.get('Div')) === '[2]' && JSON.stringify(keeps.get('Mod')) === '[2]' && !keeps.has('VBlankIntrWait'), `the library's map says its divisions leave r2 and its wait doesn't: ${JSON.stringify([...keeps])}`);
const spares = map.functions.Spare?.calls.filter(c => c.callee === 'Div') ?? [];
check(spares.length === 2 && spares.every(c => c.args.r2?.param === 'out'), `and Spare has its parameter in r2 at both its divisions: ${JSON.stringify(spares.map(c => c.args.r2))}`);
check(theirLeft('gSpareLeft').includes(NAMED.get('gSpared')) && sameLeft(mine, 'gSpareLeft'), `mGBA's stack has the r2 its BIOS pushed, and so has the Dreamport's: ${show(theirLeft('gSpareLeft'))}`);
const noR2 = await built_('no-bios-r2', { without: new Set(['bios r2']) });
check(!sameLeft(noR2, 'gSpareLeft') && sameLeft(noR2, 'gPickLeft'), `without r2 said at the call, it's missing: ${show(noR2.left('gSpareLeft'))}`);
// a register that holds another of the caller's as the function started (#2120): Wide saves Wider's high registers
// through low ones and calls Four with them there, which Four pushes
const fours = map.functions.Wide?.calls.find(c => c.callee === 'Four');
const through = Object.entries(fours?.regs ?? {}).filter(([reg, v]) => v.caller && v.caller !== reg);
check(through.length >= 1, `the compiler's assembly says Wide holds its caller's ${through.map(([reg, v]) => `${v.caller} in ${reg}`).join(' and ')} at its call of Four: ${JSON.stringify(fours?.regs)}`);
check(through.length >= 1 && differs(mine.stack).length === 0, `and the Dreamport's stack is mGBA's, with what Four pushed of them`);
const noCallers = await built_('no-callers', { without: new Set(['callers']) });
check(differs(noCallers.stack).length > 0 && noCallers.gaps.some(gap => gap.startsWith('Wide ')), `without it, the stack differs in ${differs(noCallers.stack).length} bytes, and that's listed: ${noCallers.gaps.filter(gap => gap.startsWith('Wide ')).join('; ')}`);

// A register shifted by a byte from a const global, and an entry-block compiler spill outside DWARF locals (#2316):
// Shift keeps count << gShiftInfo.shift in r4 across Deep, and Spill stores out into its frame at entry.
check(theirLeft('gShiftLeft').includes(3 << 12) && sameLeft(mine, 'gShiftLeft'), `mGBA's stack has the shifted count Shift kept across Deep, and so has the Dreamport's: ${show(theirLeft('gShiftLeft'))}`);
const noReads = await built_('no-reads', { without: new Set(['reads']) });
check(!sameLeft(noReads, 'gShiftLeft') && noReads.gaps.some(gap => gap.startsWith('Shift ')) && sameLeft(noReads, 'gSpillLeft'),
  `without const-global reads, Shift's register is missing, and listed: ${show(noReads.left('gShiftLeft'))}; ${noReads.gaps.filter(gap => gap.startsWith('Shift ')).join('; ')}`);
check(theirLeft('gSpillLeft').includes(NAMED.get('gSpill')) && sameLeft(mine, 'gSpillLeft'), `mGBA's stack has the pointer Spill stored in its frame at entry, and so has the Dreamport's: ${show(theirLeft('gSpillLeft'))}`);
const noSpills = await built_('no-spills', { without: new Set(['spills']) });
check(!sameLeft(noSpills, 'gSpillLeft') && sameLeft(noSpills, 'gShiftLeft'), `without entry spill stores, Spill's stored pointer is missing: ${show(noSpills.left('gSpillLeft'))}`);

// A parameter's own value shifted left by a number, kept in a register across a call (#2408): Lift keeps count << 8
// in a register across Deep, which Deep pushes
const lifts = map.functions.Lift?.calls.find(c => c.callee === 'Deep');
const liftIn = Object.keys(lifts?.regs ?? {}).find(reg => lifts.regs[reg].param === 'count' && lifts.regs[reg].shl === 8);
check(liftIn, `the compiler's assembly says Lift keeps count shifted left by 8 in a register at its call of Deep: ${JSON.stringify(lifts?.regs)}`);
check(theirLeft('gLiftLeft').includes(3 << 8) && sameLeft(mine, 'gLiftLeft'), `mGBA's stack has the shifted count Lift kept across Deep, and so has the Dreamport's: ${show(theirLeft('gLiftLeft'))}`);
const noShifts = await built_('no-shifts', { without: new Set(['shifts']) });
check(!sameLeft(noShifts, 'gLiftLeft') && noShifts.gaps.some(gap => gap.startsWith('Lift ')) && sameLeft(noShifts, 'gShiftLeft'),
  `without a parameter shifted by a number, Lift's register is missing, and listed: ${show(noShifts.left('gLiftLeft'))}; ${noShifts.gaps.filter(gap => gap.startsWith('Lift ')).join('; ')}`);

// The paths to a call disagree about a register, each having left a number in it (#2661): Fork keeps 0x480 one way and
// 0x1234 the other in a register across Deep, which saves it, and the copy says which line ran last
const forks = map.functions.Fork?.calls.find(c => c.callee === 'Deep');
const forkIn = Object.keys(forks?.sets ?? {}).find(reg => forks.sets[reg].length === 2 && forks.sets[reg].some(set => set.value.const === 0x480) && forks.sets[reg].some(set => set.value.const === 0x1234));
check(forkIn && forks.regs[forkIn].unknown === 'the paths to here disagree', `the compiler's assembly says Fork's paths leave 0x480 or 0x1234 in a register at its call of Deep: ${JSON.stringify(forks?.sets)}`);
check(theirLeft('gForkLeft').includes(0x1234) && theirLeft('gForkLeft2').includes(0x480) && sameLeft(mine, 'gForkLeft') && sameLeft(mine, 'gForkLeft2'),
  `mGBA's stack has the number Fork kept across Deep each way, and so has the Dreamport's: ${show(theirLeft('gForkLeft'))}; ${show(theirLeft('gForkLeft2'))}`);
const noPaths = await built_('no-paths', { without: new Set(['paths']) });
check(!sameLeft(noPaths, 'gForkLeft') && noPaths.gaps.some(gap => gap.startsWith('Fork ')) && sameLeft(noPaths, 'gLiftLeft'),
  `without the numbers the paths leave, Fork's register is missing, and listed: ${show(noPaths.left('gForkLeft'))}; ${noPaths.gaps.filter(gap => gap.startsWith('Fork ')).join('; ')}`);

// A register nothing else says, copied straight into a call's argument (#2734): Give adds to a number in place and hands
// it to Given, which saves the register it's in, so the copy says what the call is given
const gives = map.functions.Give?.calls.find(c => c.callee === 'Given');
const giveIn = Object.keys(gives?.handed ?? {}).find(reg => gives.handed[reg] === 0);
check(giveIn && gives.regs[giveIn].unknown, `the compiler's assembly says Give copies a register into Given's first argument: ${JSON.stringify(gives?.handed)}`);
check(sameLeft(mine, 'gGiveLeft'), `what Give and Given left is mGBA's: ${show(theirLeft('gGiveLeft'))}`);
const noHanded = await built_('no-handed', { without: new Set(['handed']) });
check(!sameLeft(noHanded, 'gGiveLeft') && noHanded.gaps.some(gap => gap.startsWith('Give ')) && sameLeft(noHanded, 'gForkLeft'),
  `without what a call is given, Give's register is missing, and listed: ${show(noHanded.left('gGiveLeft'))}; ${noHanded.gaps.filter(gap => gap.startsWith('Give ')).join('; ')}`);

// A file's copy is kept from one run to the next, and made again only when something it's made from changes (#2070):
// the program in a folder of its own, with a header it includes and one it doesn't
console.log('A copy kept from one run to the next:');
{
  const src = join(WORK, 'kept-src'), keptIn = join(WORK, 'kept-copies'), own = join(src, 'leftovers.c');
  for (const folder of [src, keptIn]) rmSync(folder, { recursive: true, force: true });
  mkdirSync(src, { recursive: true });
  const put = (name, content) => writeFileSync(join(src, name), content);
  put('leftovers.c', `#include "taken.h"\n${text}`);
  put('taken.h', '#define TAKEN 1\n');
  put('left.h', '#define LEFT 1\n');
  // the files clang's tree is read from, as they are on the disk now
  const treeNow = () => {
    const tree = { kit: { c: {}, gba: { c: { 'stack.h': readFileSync(join(REPO, 'kit', 'gba', 'c', 'stack.h')) } } } };
    let at = tree;
    for (const part of inRepo(src).split('/')) at = at[part] ??= {};
    for (const name of readdirSync(src)) at[name] = readFileSync(join(src, name));
    return tree;
  };
  const ownArgs = [...args, '-I', inRepo(src)], defined = Object.entries(FUNCTIONS).map(([name, address]) => ({ name, address }));
  const copying = (more = {}) => stackedCopy({
    file: own, repo: REPO, out: keptIn, root: src, includes: [src], compiler, args: ownArgs, filesTree: treeNow(), clang: 'made up', defined, matched: COMPILED,
    routines: table, routinesFrom: routines, addressOf, valueOf: name => NAMED.get(name) ?? null, ...more,
  });
  const onDisk = () => readFileSync(join(keptIn, 'leftovers.c'), 'utf8');
  const first = await copying();
  // the same copy as the three steps make by hand
  const byHand = withStack({
    file: inRepo(own), text: readFileSync(own, 'utf8'), tree: await syntaxOf(own, REPO, ownArgs, treeNow()), map: await stackOfFile({ file: own, root: src, includes: [src], compiler, work: join(WORK, 'kept-by-hand') }),
    matched: COMPILED, addressOf, routines: table, valueOf: name => NAMED.get(name) ?? null,
  });
  const firstText = onDisk();
  check(first.made === true && firstText === `${byHand.header}\n#line 1 "leftovers.c"\n${byHand.text}` && JSON.stringify(first.gaps) === JSON.stringify(byHand.gaps), 'the first run makes the copy, the one the three steps make by hand');
  const second = await copying();
  check(second.made === false && second.copy === first.copy && onDisk() === firstText && JSON.stringify(second.gaps) === JSON.stringify(first.gaps), 'the next run takes it as it is, with its gaps, and makes nothing');
  put('left.h', '#define LEFT 2\n');
  check((await copying()).made === false, 'and so does one after a change to a header the file doesn\'t include');
  put('taken.h', '#define TAKEN 2\n');
  check((await copying()).made === true && (await copying()).made === false, 'a change to a header it includes makes it again, once');
  put('leftovers.c', `#include "taken.h"\n${text}\n// a line more\n`);
  const longer = await copying();
  check(longer.made === true && onDisk().endsWith('// a line more\n') && (await copying()).made === false, 'and so does a change to the file itself');
  // a function of another file that the copy asked the address of, and one it never asked of
  const moved = name => (name === 'Keep' ? FUNCTIONS.Keep + 0x11 : name === 'Nobody' ? 0x08000001 : addressOf(name));
  const unmoved = onDisk(), elsewhere = await copying({ addressOf: moved });
  check(elsewhere.made === true && onDisk() !== unmoved, 'a twin it names that moves makes it again, and the copy is another');
  check((await copying({ addressOf: moved })).made === false && (await copying()).made === true, 'and one it never names changes nothing, while the old address back makes it again');
  check((await copying({ valueOf: name => (name === 'gNothing' ? 0x03000FF0 : NAMED.get(name) ?? null) })).made === false, 'a value it never asks after changes nothing');
  check((await copying({ matched: new Set([...COMPILED].filter(name => name !== 'Push')) })).made === true && (await copying()).made === true, 'a function that loses its proof by the same bytes makes it again, and so does getting it back');
  check((await copying({ same: new Map([['Hand', 4]]) })).made === true && (await copying()).made === true, 'and so does what match says of a function\'s start');
  check((await copying({ compiler: { ...compiler, flags: [...compiler.flags, '-fno-inline'] } })).made === true && (await copying()).made === true, 'another flag for the console\'s compiler makes it again');
  check((await copying({ clang: 'another' })).made === true && (await copying()).made === true, 'and so does another version of the compiler that writes the tree');
  check((await copying({ routinesFrom: `${routines}\n` })).made === true && (await copying()).made === true, 'and another table of routines');
  writeFileSync(join(keptIn, 'leftovers.c'), `${onDisk()}\n`);
  check((await copying()).made === true && (await copying()).made === false, 'a copy that isn\'t the one written is made again');
  check((await copying({ clang: null })).made === true && (await copying({ clang: null })).made === true, 'and with no compiler\'s version to go by, nothing is kept');
  // which files a file can take in, read from its text: by name, wherever they are, and all of them when it can't be read
  const map = entries => new Map(Object.entries(entries).map(([path, content]) => [path, Buffer.from(content)]));
  const some = map({ 'src/a.c': '#include "x/b.h"\n# include <c.h>\n// #include NAME\n', 'kit/b.h': '%:include "d.h"\n', 'lib/b.h': '#embed "t.dat"\n', 'src/c.h': '', 'kit/d.h': '', 'lib/t.dat': '', 'src/e.h': '', 'src/other.c': '' });
  check(reachedFrom('src/a.c', some).join() === 'kit/b.h,kit/d.h,lib/b.h,lib/t.dat,src/a.c,src/c.h', `a file takes in every file its includes name, by name, in every folder, and those they name: ${reachedFrom('src/a.c', some).join(', ')}`);
  check(reachedFrom('src/a.c', map({ 'src/a.c': '#define NAME "b.h"\n/* one */ #include NAME\n', 'src/b.h': '', 'src/e.h': '' })).length === 3, 'with an include a macro names, every file there is');
  check(reachedFrom('src/a.c', map({ 'src/a.c': '#if defined(__has_include)\n#if __has_include("e.h") && __has_include(<g.h>)\n#endif\n#endif\n', 'src/e.h': '', 'src/f.h': '' })).join() === 'src/a.c,src/e.h', 'a file asked after with __has_include is taken like one included, and one that isn\'t there yet is none');
  check(reachedFrom('src/a.c', map({ 'src/a.c': '#if __has_include(NAME)\n#endif\n', 'src/e.h': '', 'src/f.h': '' })).length === 3 && reachedFrom('src/a.c', map({ 'src/a.c': '#define HAS __has_include\n', 'src/e.h': '', 'src/f.h': '' })).length === 3, 'and with one a macro asks after, or the question under another name, every file there is');
  check(reachedFrom('src/a.c', map({ 'src/a.c': '#inc\\\nlude "e.h"\n', 'src/e.h': '', 'src/f.h': '' })).join() === 'src/a.c,src/e.h', 'a directive split over two lines is read as the compiler joins it');
}

// A version's copies are made several at once, on threads that are handed what they're all made from (openStacks, #2666):
// a version of its own, with a file for each of three functions, one with none, and one the console's compiler refuses
console.log('A version\'s copies, made several at once:');
{
  const GAME = 'test-stacked-copies', VERSION = `${GAME}/c`, game = join(REPO, 'games', GAME), folder = join(game, 'c'), src = join(folder, 'src');
  const FILES = {
    'first.c': ['First', 0x08001000, 'int First(int a) {\n  int b = Second(a + 1);\n  return Second(b) + a;\n}'],
    'second.c': ['Second', 0x08001040, 'int Second(int a) { int out[2]; Third(out, a); return out[0] + out[1]; }'],
    'third.c': ['Third', 0x08001080, 'void Third(int *out, int a) { out[0] = a; out[1] = gCount; }'],
    'plain.c': [null, null, 'int plain(int a) { return a; }'],
    'refused.c': ['Refused', 0x080010C0, 'void Refused(void) { this is no C }'],
  };
  const written = (name, more = '') => {
    const [function_, address, code] = FILES[name];
    return `extern int gCount;\nint Second(int a);\nvoid Third(int *out, int a);\n${address === null ? '' : `/** ${function_}, 0x0${address.toString(16).toUpperCase()}: made up. */\n`}${code}\n${more}`;
  };
  const own = Object.keys(FILES).map(name => join(src, name)), sha = 'a'.repeat(40);
  const opened = where => {
    const tree = { kit: { c: {}, gba: { c: { 'stack.h': readFileSync(join(REPO, 'kit', 'gba', 'c', 'stack.h')) } } }, games: { [GAME]: { c: { src: Object.fromEntries(readdirSync(src).map(name => [name, readFileSync(join(src, name))])) } } } };
    return openStacks({ game: VERSION, folder, args: [...args, '-I', inRepo(src)], filesTree: tree, out: join(WORK, where), repo: REPO, clang: 'made up' });
  };
  const kept = where => own.map(file => ['', 'kept/'].map(under => {
    const path = join(WORK, where, `${under}${file.slice(src.length + 1)}${under ? '.json' : ''}`);
    try { return readFileSync(path, 'utf8'); } catch { return null; }
  }));
  const tidy = () => { for (const path of [game, join(WORK, 'at-once'), join(WORK, 'one-by-one')]) rmSync(path, { recursive: true, force: true }); };
  tidy();
  try {
    for (const path of [src, join(game, 'proof'), join(folder, 'proof')]) mkdirSync(path, { recursive: true });
    for (const name of Object.keys(FILES)) writeFileSync(join(src, name), written(name));
    writeFileSync(join(folder, 'index.html'), '<!doctype html>\n');
    writeFileSync(join(game, 'proof', 'original.json'), JSON.stringify({ console: 'gba', name: 'Made up', title: 'MADE UP', code: 'MADE', sha1: sha, compiler: { name: compiler.name, flags: compiler.flags }, workMemory: [{ address: '02000000', bytes: 4 }] }));
    writeFileSync(join(folder, 'proof', 'proofs.json'), JSON.stringify({ original: sha, from: 'test', functions: Object.values(FILES).filter(([, address]) => address).map(([, address]) => [address.toString(16).toUpperCase().padStart(8, '0'), 'bytes', '0123456789abcdef', 'fedcba9876543210']) }));
    const names = files => files.map(file => file.slice(src.length + 1)).join(', ');
    const stacks = await opened('at-once');
    check(names(stacks.stale(own)) === 'first.c, second.c, third.c, refused.c', `before any is made, those with a function are to be: ${names(stacks.stale(own))}`);
    const copies = await stacks.copies(own);
    check(own.slice(0, 3).every(file => copies.get(file).made) && copies.get(own[3]) === null, 'those with a function are made, and the one with none is built as it is');
    check(/refused\.c/.test(copies.get(own[4]).error ?? ''), `and one the console's compiler refuses says why: ${copies.get(own[4]).error?.split('\n').find(line => line.includes('refused.c'))}`);
    // one asked for by itself is made in the program, with no thread
    for (const file of own.slice(0, 3)) await (await opened('one-by-one')).copies([file]);
    check(kept('at-once').slice(0, 3).flat().every(text => text?.length > 100) && JSON.stringify(kept('at-once')) === JSON.stringify(kept('one-by-one')), 'each copy and its note are the ones made one at a time');
    check(/gba_stack_call\(/.test(kept('at-once')[0][0]), `with the stack\'s calls in them: ${/gba_stack_call\([^)]*\)/.exec(kept('at-once')[0][0])?.[0]}`);
    // an edit is found by what the file holds and not by when it was written, as a cache put back is newer than the edit (#2664)
    const later = new Date(Date.now() + 60_000);
    for (const file of own.slice(0, 3)) utimesSync(join(WORK, 'at-once', 'kept', `${file.slice(src.length + 1)}.json`), later, later);
    writeFileSync(own[0], written('first.c', '// a line more\n'));
    check(names((await opened('at-once')).stale(own)) === 'first.c, refused.c', 'and after an edit to one of them, that one is to be made again, whatever their dates say');
  } finally {
    tidy();
  }
}

// The function check builds a version's twins as its build does, from the copies with the stack's calls in, and starts
// each call's stack where the original's call starts (../gba/twin.mjs): Again's call of Read then finds what Keep's
// calls left, as the original's does, and built from the file as it is, what the module's own stack holds
console.log('The function check, with the console\'s stack:');
ensureCaller(console.log);
const opened = await openOriginal(cartridge, 3);
const checked = async (copies, name = 'Again') => {
  const result = await checkFile({
    original: opened.original, start: opened.start, copy: cartridge, file: PROGRAM, build: openBuild({ root: HERE, files: [PROGRAM], stacked: copies }),
    only: FUNCTIONS[name], addressOf: name => (name === 'gShiftInfo' ? SHIFT_INFO : NAMED.get(name) ?? null), options: { calls: 50, seconds: 2 },
  });
  return result.functions?.find(f => f.name === name) ?? { line: result.error ?? `no address for ${result.missing}` };
};
try {
  const onStack = await checked(new Map([[PROGRAM, stacked]]));
  check(onStack.kind === 'same', `built as the version's build builds it, Again leaves the same memory as the original's: ${onStack.line}`);
  const plainly = await checked(null);
  check(plainly.kind === 'differs' && /at 0x0300011[0-9A-F]/.test(plainly.line), `built from its file as it is, it differs at gOut, where Copy puts Read's box: ${plainly.line}`);
  const top = await checked(new Map([[PROGRAM, stacked]]), 'Top');
  check(top.kind === 'same', `Top copies the register and the return address it pushed, the ones the original's call starts with: ${top.line}`);
  const topPlainly = await checked(null, 'Top');
  check(topPlainly.kind === 'differs' && /at 0x030002(0[0-9A-F]|1[0-7])/.test(topPlainly.line), `and built from its file as it is, it differs there: ${topPlainly.line}`);
  // Under's division takes the stack 8 bytes under its box, and Poke then sets a word in them: the stack's own, put
  // back after the call on both sides, once the twin's stub says its swi
  const under = async (copy, replay = null) => {
    const result = await checkFile({
      original: opened.original, start: opened.start, copy: cartridge, file: PROGRAM,
      build: openBuild({ root: HERE, files: [PROGRAM, BIOS_FILE, biosWork], stacked: new Map([[PROGRAM, stacked], [BIOS_FILE, copy]]) }),
      only: FUNCTIONS.Under, addressOf: name => (name === 'gShiftInfo' ? SHIFT_INFO : NAMED.get(name) ?? null), options: { calls: 50, seconds: 2 }, replay,
    });
    return result.functions?.find(f => f.name === 'Under') ?? { line: result.error ?? `no address for ${result.missing}` };
  };
  const said = await under(biosStacked);
  check(said.kind === 'same', `with the library's stub, which says its swi, Under leaves the same memory as the original's: ${said.line}`);
  const quiet = await under(biosQuiet);
  check(quiet.kind === 'differs' && /at 0x03007[0-9A-F]{3}/.test(quiet.line), `with a stub that says nothing, it differs on the stack, in the 8 bytes the BIOS took: ${quiet.line}`);
  // that call made again by itself (#2069), on the stack and with the registers it started with, which the run kept
  check(quiet.began?.sp === opened.stack && quiet.began.begins?.kept.length === 8, `the run keeps where that call's stack started and what r4 to r11 held: 0x0${quiet.began?.sp?.toString(16).toUpperCase()}`);
  const quietAgain = await under(biosQuiet, quiet.began);
  check(quietAgain.kind === 'differs' && quietAgain.line === quiet.line, `made again by itself, it differs on the stack as the run said: ${quietAgain.line}`);
  const saidAgain = await under(biosStacked, quiet.began);
  check(saidAgain.kind === 'same', `and with the library's stub the same call leaves the same memory: ${saidAgain.line}`);
} finally {
  opened.original.close();
}

if (failed) {
  console.log(`${failed} failed.`);
  process.exit(1);
}
console.log('The Dreamport leaves the console\'s stack as the original does.');

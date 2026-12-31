// The function check for a PlayStation 2 game (../twin.mjs): one function of the original, run in Play!'s own processor
// code (call.cpp, original.mjs), and its twin, built as a Dreamport to WebAssembly, are called from the same memory,
// thousands of times, with the same arguments, and what each leaves in every memory the EE sees (the console's 32 MB,
// the scratchpad, the hardware's and the GS's registers, the vector units' memories and the IOP's), and what each gave
// back, are compared byte for byte. It's the proof a twin has where no compiler gives the original's bytes back
// (docs/STANDARD.md).
//
// The twins are built as the PlayStation's are (../ps1/twin.mjs), on the console's kit in C, with the console's
// addresses given after linking, and then with every address the module reads or writes folded by its top byte through
// a table (../lib/wasm-fold.mjs), as the console's wiring and its kernel's own TLB entries take them: so the C says
// 0x0012A0B0, 0x70000010 or 0x12000070, keeps pointers to them in memory and follows them, and each lands where the
// original's image has that memory. A twin names the function of the original it's the twin of in the comment just above
// it, as /** 0x00123450: */ or func_00123450, and a value the C names and doesn't define is the game's, at the address
// its proof/addresses/ gives, or the one in its label, as D_00123450.
//
// A call is made as Sony's compiler for the EE makes one: integer arguments in a0 to a3 and then t0 to t3, floats in f12
// to f19, any past those on the stack from where sp points, eight bytes apart, a 32-bit value spread to 64 bits by its
// sign, as the processor keeps one, and the upper half of each of the 128-bit registers left as anything; sp, ra and gp, the register the program reaches its small values through, as the
// program has them; and any value in every other register, so a function that reads one it wasn't given differs. A
// function gives back what its C says in v0, all 64 bits of it, or a float in f0, and keeps s0 to s7, gp, sp, fp and
// f20 to f31 for its caller. The original's own saves on the stack, below where the call starts it, aren't compared, as
// a twin keeps those in its own stack.
//
// Every call starts from the program as the console loads it, unless the check is given memories of play
// (twin-memories.mjs, --memories): the console's memory as it was each time a function started in play, with the
// registers it started with, so a function is called with what the game really gave it.
//
// A twin can name a function outside the program the disc boots by its code map's key, as 0x00000120@SOUND.IRX: a
// module for the IOP (twin-iop.mjs), another program for the EE, or a vector unit's program, 0x00340010~vu
// (twin-vu.mjs), each checked in a build of its own, as its addresses are its own. And the EE's code works on vector unit 0 in macro mode, so every call gives the twin the
// unit's registers through the kit and compares what each side left in them.
//
// What a function is given decides which of its paths run, so the check learns as it goes: the original says what
// each call read, and later calls change a few of those values, mostly to numbers at the edges of what a value holds,
// and give pointers it read as arguments, but never a word that points back into the function's own code, which is a
// switch's table. About half of the calls go on from one before them, kept for each way through the function any
// took, with a little of it changed (../lib/call-variations.mjs), to the numbers the function's own code has in it
// and to values the call read elsewhere among others, and the rest are made up from nothing. The same memory is a
// proof of the paths the calls took, and of no other, so the original also says which of its instructions ran and
// which way each branch went, and a function counts as proven only when every instruction ran and each branch went
// both ways (../lib/played.mjs).
//
// A call through a pointer to a function with no twin is answered by one made up, on both sides alike, as a request of
// the console's system is (requests.mjs), and the twin's is held to the original's (#3032). The function called may
// change anything, so such a call is made again a few times with something it read changed meanwhile. One given a place on
// the function's own stack is given a local of the twin's, held to what the original wrote there over the whole of it, as
// the compiler says how long each of a function's locals is (#3052).

import { existsSync } from 'node:fs';
import { join, relative, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Worker } from 'node:worker_threads';
import { gameFolder, LOCAL, REPO } from '../lib/paths.mjs';
import { functionKey, hex, inBootProgram, readCodeMap, readOriginal } from '../lib/proof-files.mjs';
import { copyWith } from '../lib/copies.mjs';
import { readAnyCopy } from '../lib/read-copy.mjs';
import { twinsFolder } from '../lib/c.mjs';
import { versionTwins } from '../lib/twins.mjs';
import { asksForProofs, codeAsItIs, keepProofs, keptText } from '../lib/proofs.mjs';
import { readUnreachable, waysLeft } from '../lib/played.mjs';
import { foldAddresses } from '../lib/wasm-fold.mjs';
import { FLOAT_EDGES, likely, numbersIn as sharedNumbersIn, ownNumber, variations } from '../lib/call-variations.mjs';
import { versionOf, writtenIn } from '../../src/lib/languages.mjs';
import { openBuild } from '../gba/twin.mjs';
import { keyIn } from '../gba/match.mjs';
import { findFunctions, findModuleFunctions, programOf as discProgram, ps2Program } from './functions.mjs';
import { pointerCalls } from './pointer-calls.mjs';
import { stackOf } from './stack-places.mjs';
import { leadsOf, reachedIn } from './reached.mjs';
import { keepPiece, keepProgram, programReader } from './original-program.mjs';
import { iopMachine, LOAD, loadModule } from './twin-iop.mjs';
import { checkProgram, KICKS_CODE, statusOf, unitRegister } from './twin-vu.mjs';
import { vuInstructionsOf } from './ledger.mjs';
import { hasMemories, memoriesKey, openMemories, startsIn, takeMemories } from './twin-memories.mjs';
import { ANSWERED, CALLED_SP, letsOthersRun, REQUEST, requestText } from './requests.mjs';
import { memoriesOfPlay as sharedMemoriesOfPlay } from '../lib/memories-of-play.mjs';
import { addressAt, buildCaller, CAME_BACK, EE_REGISTERS, ELSEWHERE, endText, EXCEPTION, inImage, KERNEL, KINDS, MISALIGNED, Original, OUT_OF_STEPS, REGISTERS, REQUESTS, REWROTE, SYSCALL, SYSTEM, VU, VU_REGISTERS } from './original.mjs';

const WORKER = fileURLToPath(new URL('./twin-worker.mjs', import.meta.url));
// what openBuild names the function a call through a pointer meets when nothing built is the twin of its address
const NO_CODE = '__twin_no_code';
// and the function every call through a pointer asks first (#3032)
const CALLED = '__twin_called';
// what the function that says a twin's types is called, after the twin's own call
export const TYPES = '__types';
const IMAGE = KINDS.ee.image;
// where the module keeps what the console has nothing at, the table it folds by, the map of pages a call wrote, and its
// own values and stack: from 0x03000000, which no address of the console's folds to, and its memory to 64 MB, past
// which it grows
const NOWHERE = { at: 0x02300000, bytes: 0x00100000 }, TABLE = 0x02400000, WRITTEN = 0x02410000;
const LAYOUT = { base: 0x03000000, memory: 0x04000000, code: address => address, own: 0x00080000 };

/** The table a module's addresses are folded by, two words for each top byte: what to keep and where it goes. The
 *  console's memory and its mirrors, the scratchpad, the hardware's registers, the vector units' memories, the GS's
 *  registers and the IOP's memory each go where original.mjs lays them in the image; the module's own values and stack,
 *  from 0x03000000 to 0x0FFFFFFF, stay where they are; and every other address goes to `nowhere`. */
export function foldTable() {
  const table = new Uint32Array(512);
  const set = (top, mask, start) => { table[top * 2] = mask; table[top * 2 + 1] = start; };
  for (let top = 0; top < 256; top++) set(top, NOWHERE.bytes - 1, NOWHERE.at);
  for (let top = 0x03; top <= 0x0F; top++) set(top, 0xFFFFFFFF, 0);
  // physical addresses: below 0x20000000 as they are, through 0x80000000 and 0xA0000000 as the kernel sees them
  for (const physical of [0x00, 0x80, 0xA0]) {
    set(physical, 0x01FFFFFF, 0);
    set(physical + 0x01, 0x01FFFFFF, 0);
    set(physical + 0x10, 0x0000FFFF, 0x02210000);
    set(physical + 0x11, 0x0000FFFF, 0x02220000);
    set(physical + 0x12, 0x00001FFF, 0x02230000);
    set(physical + 0x1C, 0x001FFFFF, 0x02000000);
  }
  // the console's memory again, as the kernel's TLB entries give it uncached, and the scratchpad
  for (const top of [0x20, 0x21, 0x30, 0x31]) set(top, 0x01FFFFFF, 0);
  set(0x70, 0x00003FFF, 0x02200000);
  return table;
}

/** What the check does unless it's told otherwise. */
export const DEFAULTS = {
  calls: 2000,       // how many calls of each function are compared
  seed: 1,           // what the made-up arguments and values come from, so a run can be had again
  seconds: 2,        // how long a twin may take over one call
  limit: 1000000,    // how many instructions the original may run in one call
};
// how many calls a proof by the same memory is over, at the least
const KEPT_FROM = 1000;
// how many calls may be made for each one that has to be compared
const TRIES = 4;
// where a call's stack starts, near the top of the console's memory, where it comes back to, an address in the
// kernel's own memory where no game has code, and how far below its stack the original's own saves may go
const STACK = 0x01FFFF00, BACK = 0x00001000, SAVES = 0x10000;
// the registers a function keeps for its caller: s0 to s7, gp, sp and fp, and the floats f20 to f31
const KEPT = [16, 17, 18, 19, 20, 21, 22, 23, 28, 29, 30], KEPT_FLOATS = [20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31];
// the numbers that sit at the edges of what a value can hold
const EDGES = [0, 1, 2, 3, 4, 7, 8, 0xF, 0x10, 0x7F, 0x80, 0xFF, 0x100, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF];

const count = n => n.toLocaleString('en-US');
const inRepo = path => relative(REPO, path).split(sep).join('/');
const at = address => `0x${hex(address >>> 0)}`;
// a place in the console's memory, its 32 MB or its scratchpad, that a pointer can point at
const inMemory = value => { const place = inImage(value >>> 0); return place >= 0 && (place < 0x02000000 || (place >= 0x02200000 && place < 0x02204000)); };

/** What makes up arguments and values, the same from the same seed. `free(below)` gives a place in memory nothing is
 *  at, for a processor whose memory isn't the EE's. */
export function chooser(seed, free = null) {
  let state = (seed >>> 0) || 1;
  const next = () => {
    state = (state + 0x6D2B79F5) >>> 0;
    let t = state;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return (t ^ (t >>> 14)) >>> 0;
  };
  const below = n => next() % n;
  // a number at an edge, a small one, or any
  const number = () => [() => EDGES[below(EDGES.length)], () => below(256), next][below(3)]() >>> 0;
  // a place in the console's memory, above where a program loads and below its stack, or one a call read: mostly where
  // a quadword starts, as the EE's compiler lines up what it makes, and now and then only a doubleword or a word, as a
  // place inside something is
  const place = pointers => (pointers.length && below(2) ? pointers[below(pointers.length)] : free ? free(below) : (0x01000000 + below(0xF0000) * 16 + [0, 0, 0, 0, 8, 4][below(6)]) >>> 0);
  return {
    next, below,
    /** An argument of a type, { bits, signed, pointer, float }: a number, or a BigInt for 64 bits. `earlier` is the
     *  pointers the call was already given: now and then a pointer is nothing, and about half the time it's one of
     *  those or a few words past it, as where a run of values ends is given beside where it starts. */
    value(type, pointers, earlier = []) {
      if (type.pointer) {
        const way = below(16);
        if (way === 0) return 0;
        return way <= 8 && earlier.length ? (earlier[below(earlier.length)] + 4 * below(8)) >>> 0 : place(pointers);
      }
      if (type.boolean) return below(2);
      if (type.float) return [() => FLOAT_EDGES[below(FLOAT_EDGES.length)], next, () => (0x3E000000 + below(0x2000000)) >>> 0][below(3)]() >>> 0;
      if (type.bits === 64) return BigInt.asUintN(64, (BigInt(type.signed && below(2) ? -1 : 0) << 32n) | BigInt(number())) ^ (below(3) ? 0n : BigInt(next()) << 32n);
      const value = number();
      if (type.bits === 32) return value;
      return (type.signed ? (value << (32 - type.bits)) >> (32 - type.bits) : value & (2 ** type.bits - 1)) >>> 0;
    },
    /** A value of so many bytes for a place a call read. */
    sized(bytes, pointers) {
      const value = bytes === 4 && below(4) === 0 ? place(pointers) : number();
      return bytes === 4 ? value >>> 0 : value & (2 ** (bytes * 8) - 1);
    },
    /** A value of so many bytes a function is likely to tell from others: one of `numbers`, those of its own code,
     *  or of `seen`, what a call read, or one beside it, or a float; or any, as `sized` gives. */
    likely(bytes, pointers, numbers, seen) {
      return likely(this, FLOAT_EDGES, bytes, pointers, numbers, seen);
    },
  };
}

/** The numbers a function's own code has in it, to compare or work with, as 32 bits (../lib/call-variations.mjs). */
export function numbersIn(wordAt, f, points = inMemory) {
  return sharedNumbersIn(wordAt, f, points);
}

/** A call's arguments, one for each of its parameters, each pointer made up knowing those before it. */
function argumentsOf(params, choose, pointers) {
  const earlier = [];
  return params.map(type => {
    const value = choose.value(type, pointers, earlier);
    if (type.pointer) earlier.push(value);
    return value;
  });
}

/** What a function of a file of C takes and gives back, as its C writes it: { params, returns }, each { pointer: true }
 *  for what's written as a pointer, an array or a function, and { written } for any other type, by its name, which
 *  only the compiler can say the size and kind of (wrapOf, typeOf); `returns` is null for nothing. null when the file
 *  has no function of that name. */
export function signatureOf(text, name) {
  const code = text.replace(/\/\*[^]*?\*\/|\/\/[^\n]*/g, comment => comment.replace(/[^\n]/g, ' '));
  const found = new RegExp(`(?:^|[;}\\n])([^;{}()=#]*)\\b${name}\\s*\\(((?:[^(){};]|\\([^(){};]*\\))*)\\)\\s*\\{`).exec(code);
  if (!found) return null;
  const written = type => {
    const plain = type.replace(/\b(const|volatile|register|static|inline|extern)\b/g, ' ').replace(/\s+/g, ' ').trim();
    return /[*[(]/.test(plain) ? { pointer: true } : { written: plain };
  };
  const params = [];
  let depth = 0, each = '';
  for (const c of `${found[2]},`) {
    if (c === ',' && !depth) {
      const param = each.trim();
      // without its name, the last word, unless that word is the type's own
      if (param && param !== 'void') params.push(written(/[*[(]/.test(param) ? param : param.replace(/\b[A-Za-z_]\w*\s*$/, word => (/^(char|short|int|long|unsigned|signed|float|double)\s*$/.test(word) ? word : ''))));
      each = '';
      continue;
    }
    if (c === '(') depth++;
    if (c === ')') depth--;
    each += c;
  }
  const gives = found[1].replace(/\b(static|inline|extern)\b/g, ' ').trim();
  return { params, returns: /^void$/.test(gives) ? null : written(gives) };
}

// what the compiler says of a type by its name, as a number: its size, its class as __builtin_classify_type gives
// it, shifted 8, and whether it's a signed number narrower than a word, shifted 16
const codeOf = type => (type.pointer ? '0x504u' : `((unsigned)sizeof(${type.written}) | (unsigned)__builtin_classify_type(*(${type.written} *)0) << 8 | (unsigned)(__builtin_types_compatible_p(${type.written}, signed char) || __builtin_types_compatible_p(${type.written}, char) || __builtin_types_compatible_p(${type.written}, short)) << 16)`);

/** The line of C the check calls a twin by, and learns its types from. Each argument and what comes back cross as 64
 *  bits, and the bytes of each are laid into a value of its own type, so a float crosses as its bits and a number as
 *  itself, whatever the C calls the type. Beside it a function gives the compiler's word on each type, the arguments'
 *  and then what comes back, which typeOf reads. A type the C never completes gets a line the compiler refuses, which
 *  openBuild takes as a twin it can't call. */
export function wrapOf({ name, params, returns, call }) {
  const taken = params.map((_, i) => `unsigned long long a${i}`).join(', ') || 'void';
  const passed = params.map((type, i) => (type.pointer ? `(void *)(unsigned)a${i}` : `({ ${type.written} v; __builtin_memcpy(&v, &a${i}, sizeof v < 8 ? sizeof v : 8); v; })`)).join(', ');
  const body = !returns ? `${name}(${passed}); return 0;`
    : returns.pointer ? `return (unsigned)${name}(${passed});`
      : `${returns.written} v = ${name}(${passed}); unsigned long long out = 0; __builtin_memcpy(&out, &v, sizeof v < 8 ? sizeof v : 8); return out;`;
  const types = [...params, ...(returns ? [returns] : [])];
  return `unsigned long long ${call}(${taken}) { ${body} } __attribute__((export_name("${call}${TYPES}"))) unsigned ${call}${TYPES}(unsigned k) { static const unsigned types[] = { ${[...types.map(codeOf), '0'].join(', ')} }; return k < ${types.length} ? types[k] : 0; }`;
}

/** A type as the EE's calls carry it, { bits, signed, pointer, float, boolean }, from the compiler's word on it
 *  (wrapOf): a whole number, an enum or a pointer in a register, a float in the FPU's, and a double as its 64 bits in
 *  a whole register, as the EE has no doubles of its own. null for what no register carries: a struct or a union as it
 *  is, and anything longer than 64 bits. */
export function typeOf(code) {
  const bytes = code & 0xFF, kind = (code >>> 8) & 0xFF, signed = Boolean(code >>> 16 & 1);
  if (kind === 5) return { bits: 32, signed: false, pointer: true };
  if (kind === 8) return bytes === 4 ? { bits: 32, float: true } : bytes === 8 ? { bits: 64, signed: false } : null;
  if (kind === 4) return { bits: 8, signed: false, boolean: true };
  if ((kind === 1 || kind === 2 || kind === 3) && [1, 2, 4, 8].includes(bytes)) return { bits: bytes * 8, signed };
  return null;
}

// ADDU, OR and DADDU with no shift, which move a register when the other one is zero, by their low eleven bits
const MOVES = [0x21, 0x25, 0x2D];
// the instructions with a number in them that write the register they name second: the sums, tests and logic with a
// number, DADDI and DADDIU, and every load of a whole number, LDL, LDR and LQ among them
const WRITES_RT = new Set([0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x18, 0x19, 0x1A, 0x1B, 0x1E, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x37]);

/**
 * The register the program reaches its small values through, gp: as its start sets it, with LUI and ADDIU or ORI, in
 * gp itself or in another register the start then moves into gp, as `lui a0`, `addiu a0, a0` and `move gp, a0` do.
 */
export function gpOf(elf) {
  const { entry, wordAt } = programOf(elf);
  // the address each register holds so far, where the start made one: its upper half alone, or the whole of it
  const made = new Map();
  for (let address = entry; address < entry + 64 * 4; address += 4) {
    const word = wordAt(address);
    if (word === null) break;
    const op = word >>> 26, rs = (word >>> 21) & 31, rt = (word >>> 16) & 31, rd = (word >>> 11) & 31, imm = word & 0xFFFF;
    if (op === 0x0F) made.set(rt, { value: imm << 16, whole: false });
    else if ((op === 0x09 || op === 0x0D) && rs === rt && made.has(rs) && !made.get(rs).whole) {
      const high = made.get(rs).value;
      made.set(rt, { value: (op === 0x0D ? high | imm : high + ((imm << 16) >> 16)) >>> 0, whole: true });
    } else if (op === 0 && MOVES.includes(word & 0x7FF) && (rs === 0 || rt === 0)) {
      // a move: ADDU, OR or DADDU of a register and zero
      const from = made.get(rs === 0 ? rt : rs);
      if (from) made.set(rd, from);
      else made.delete(rd);
    } else if (op === 0) made.delete(rd);
    else if (WRITES_RT.has(op)) made.delete(rt);
    if (made.get(28)?.whole) return made.get(28).value;
  }
  return 0;
}

// the program's segments as they load, and the word at an address of them, or null
function programOf(elf) {
  if (elf.readUInt32BE(0) !== 0x7F454C46) throw new Error('This isn\'t a program for the PlayStation 2\'s processor: it has no ELF header.');
  const segments = [];
  for (let n = 0; n < elf.readUInt16LE(44); n++) {
    const o = elf.readUInt32LE(28) + n * 32;
    if (elf.readUInt32LE(o) !== 1) continue;
    segments.push({ offset: elf.readUInt32LE(o + 4), address: elf.readUInt32LE(o + 8), file: elf.readUInt32LE(o + 16), memory: elf.readUInt32LE(o + 20) });
  }
  const wordAt = address => {
    const s = segments.find(each => address >= each.address && address + 4 <= each.address + each.file);
    return s ? elf.readUInt32LE(s.offset + address - s.address) : null;
  };
  return { entry: elf.readUInt32LE(24), segments, wordAt };
}

/** Whether an EE instruction is a branch that may or may not go: the conditional branches, likely or not, on registers
 *  and on the coprocessors' conditions, but those that compare a register with itself or test r0. */
export function isConditional(word) {
  const op = word >>> 26, rs = (word >>> 21) & 31, rt = (word >>> 16) & 31;
  if (op === 0x01) return rs !== 0 && [0x00, 0x01, 0x02, 0x03, 0x10, 0x11, 0x12, 0x13].includes(rt);
  if ([0x04, 0x05, 0x14, 0x15].includes(op)) return rs !== rt;
  if ([0x06, 0x07, 0x16, 0x17].includes(op)) return rs !== 0;
  if (op >= 0x10 && op <= 0x12) return rs === 8 && rt <= 3;
  return false;
}

/** Each instruction of a function and, of those, the conditional branches, as offsets in it, for waysLeft. */
export const instructionsOf = (elf, f) => instructionsIn(programOf(elf).wordAt, f);

/** The same, of a program whose words `wordAt(address)` gives, or null where it has none, and of those only the ones in
 *  `reached`, the offsets that count (reached.mjs), when it's given. */
export function instructionsIn(wordAt, f, reached = null) {
  const instructions = new Set(), branches = new Set();
  for (let offset = 0; offset < f.size; offset += 4) {
    const word = wordAt(f.address + offset);
    if (word === null || (reached && !reached.has(offset))) continue;
    instructions.add(offset);
    if (isConditional(word)) branches.add(offset);
  }
  return { instructions, branches };
}

// where a program's words lead, found once for each, as it takes reading all of it
const leads = new WeakMap();
function leadsIn(elf) {
  if (!leads.has(elf)) {
    leads.set(elf, leadsOf(programOf(elf).segments.map(s => {
      const words = new Uint32Array(s.file >>> 2);
      for (let n = 0; n < words.length; n++) words[n] = elf.readUInt32LE(s.offset + n * 4);
      return { address: s.address, words };
    })));
  }
  return leads.get(elf);
}

/**
 * The offsets of a function of a program for the EE that count, all but code nothing leads to that does nothing, or
 * null to count them all: when where its code goes can't be told, or when the calls ran one of those it would leave
 * out, `ran` the addresses that did.
 */
export function reachedOf(elf, f, ran = new Map()) {
  const reached = reachedIn(programOf(elf).wordAt, f, leadsIn(elf));
  return reached && [...ran.keys()].every(address => reached.has(address - f.address)) ? reached : null;
}

/** The image every call starts from: the program where it loads, its zeros past its file, and nothing else. */
export function imageOf(elf) {
  const { segments } = programOf(elf), image = new Uint8Array(IMAGE);
  for (const s of segments) {
    const place = inImage(s.address);
    if (place < 0 || place + s.memory > 0x02000000 || ((s.address & 0x1FFFFFFF) + s.memory > STACK - SAVES && (s.address & 0x1FFFFFFF) < STACK + 0x100)) {
      throw new Error(`The program loads at ${at(s.address)}, ${count(s.memory)} bytes, where the check's stack or its memory can't be.`);
    }
    image.set(elf.subarray(s.offset, s.offset + s.file), place);
  }
  return image;
}

// The thread that runs the twins of one module, started again when a twin doesn't come back in time.
class Runner {
  constructor(module, seconds, { table = foldTable(), image = IMAGE, twins = [], layouts = null } = {}) {
    this.module = module;
    this.seconds = seconds;
    this.table = table;
    this.size = image;
    this.twins = twins;
    // how the module's functions keep their stacks, asked for the first time a call needs it (#3052)
    this.layoutsOf = layouts;
    this.layouts = null;
    this.image = null;
  }

  async start() {
    this.worker = new Worker(WORKER, { workerData: { module: this.module, table: this.table, tableAt: TABLE, written: WRITTEN, nowhere: NOWHERE, image: this.size, noCode: NO_CODE, called: CALLED, twins: this.twins } });
    this.waiting = null;
    this.worker.on('message', message => this.waiting?.(message));
    this.worker.on('error', error => this.waiting?.({ stopped: String(error.message ?? error) }));
    const ready = await this.next();
    if (ready.stopped) throw new Error(ready.stopped);
    if (this.image) await this.ask({ set: this.image });
    if (this.layouts) await this.ask({ layouts: this.layouts });
  }

  next() {
    return new Promise(resolve => { this.waiting = resolve; });
  }

  ask(message) {
    const answer = this.next();
    this.worker.postMessage(message);
    return answer;
  }

  async set(image) {
    this.image = image;
    if (!this.worker) await this.start();
    else await this.ask({ set: image });
  }

  /** The compiler's word on each of a twin's types, its arguments' and then what it gives back (wrapOf). */
  async types(name, count) {
    return (await this.ask({ types: `${name}${TYPES}`, count })).types;
  }

  /** A twin's call: { gave, differs }, { stopped }, or { never: true } when it was still going after its seconds. With
   *  `asked`, { requests, meanwhile, own, needs }, its requests of the console's system, and its calls through a pointer
   *  to what has no twin, are held to the original's. */
  async call(name, args, changes, chunks, skip, unit = null, asked = null) {
    let timer;
    const late = new Promise(resolve => { timer = setTimeout(() => resolve({ never: true }), this.seconds * 1000); });
    const answer = await Promise.race([this.ask({ call: name, args, changes, chunks, skip, unit, ...asked }), late]);
    clearTimeout(timer);
    if (answer.never) {
      await this.worker.terminate();
      await this.start();
    }
    if (answer.stopped !== 'layouts') return answer;
    this.layouts = await this.layoutsOf();
    await this.ask({ layouts: this.layouts });
    return this.call(name, args, changes, chunks, skip, unit, asked);
  }

  close() {
    return this.worker?.terminate();
  }
}

// the 64 bits a register's lowest two words hold
const doubleOf = (words, at) => (BigInt(words[at + 1] >>> 0) << 32n) | BigInt(words[at] >>> 0);
// a 32-bit value as the EE keeps it in a register: spread to 64 bits by its sign
const spread = value => [value >>> 0, value & 0x80000000 ? 0xFFFFFFFF : 0];

/**
 * The EE as the check calls its functions: how Sony's compiler for it makes a call, and what a function keeps. The IOP
 * is another (twin-iop.mjs). Each says its `kind` (original.mjs), how many `words` its registers are, where a call's
 * `stack` starts and where it comes `back` to, and:
 *   places(params)  where each argument goes, and `room`, the bytes above sp a caller gives the function
 *   start(registers, gp)  the registers a call always starts with, among the others' any values
 *   give(registers, changes, sp, place, type, value)  an argument put where a caller puts it
 *   played(registers, image, sp, place, type)  an argument read back from where play's caller put it
 *   kept(left, registers)  the name of a register the function should have kept and didn't, or undefined
 *   theirs(left, type) and ours(gave, type)  what the original and the twin gave back, to compare
 *   inMemory(value)  whether a value is a place a pointer can point at
 *   asks, `own`     whether its code asks the console's system for things the check answers (requests.mjs), and the
 *                   stretches of the image its processor writes without saying, compared only as a call ends
 */
export const EE = {
  kind: 'ee', words: EE_REGISTERS.words, stack: STACK, back: BACK,
  // the first eight whole numbers and the first eight floats in registers, and the rest on the stack from where sp
  // points, a slot of eight bytes each, in the order they're written
  places(params) {
    let integers = 0, floats = 0, slots = 0;
    const places = params.map(type => (type.float ? (floats < 8 ? { float: floats++ } : { slot: slots++ }) : integers < 8 ? { register: integers++ } : { slot: slots++ }));
    return { places, room: 8 * slots };
  },
  start(registers, gp) {
    const gpr = (n, low, high = 0) => { registers[n * 4] = low >>> 0; registers[n * 4 + 1] = high >>> 0; registers[n * 4 + 2] = registers[n * 4 + 3] = 0; };
    registers[0] = registers[1] = registers[2] = registers[3] = 0;
    gpr(29, STACK);
    gpr(31, BACK);
    gpr(28, ...spread(gp));
    registers[EE_REGISTERS.fcsr] = 0x01000001;
    for (let n = EE_REGISTERS.status; n <= EE_REGISTERS.divide; n++) registers[n] = 0;
  },
  // whole numbers in a0 to a3 and t0 to t3, floats in f12 on
  give(registers, changes, sp, place, type, value) {
    const low = Number(BigInt(value) & 0xFFFFFFFFn), high = Number(BigInt(value) >> 32n);
    if (place.float !== undefined) registers[EE_REGISTERS.fpr + 12 + place.float] = low;
    else if (place.register !== undefined) [registers[(4 + place.register) * 4], registers[(4 + place.register) * 4 + 1]] = type.bits === 64 ? [low, high] : spread(low);
    else {
      // on the stack a caller stores a word, and the other half of the slot too for 64 bits
      changes.push([sp + 8 * place.slot, 4, low]);
      if (type.bits === 64) changes.push([sp + 8 * place.slot + 4, 4, high]);
    }
  },
  played(registers, image, sp, place, type) {
    const at = place.float !== undefined ? EE_REGISTERS.fpr + 12 + place.float : place.register !== undefined ? (4 + place.register) * 4 : null;
    const words = at !== null ? [registers[at], registers[at + 1]] : [0, 4].map(n => new DataView(image.buffer).getUint32(inImage(sp + 8 * place.slot) + n, true));
    if (type.bits === 64) return (BigInt(words[1] >>> 0) << 32n) | BigInt(words[0] >>> 0);
    return type.bits === 32 ? words[0] >>> 0 : (type.signed ? (words[0] << (32 - type.bits)) >> (32 - type.bits) : words[0] & (2 ** type.bits - 1)) >>> 0;
  },
  kept(left, registers) {
    const register = KEPT.find(n => [0, 1, 2, 3].some(w => left[n * 4 + w] >>> 0 !== registers[n * 4 + w] >>> 0));
    const float = KEPT_FLOATS.find(n => left[EE_REGISTERS.fpr + n] >>> 0 !== registers[EE_REGISTERS.fpr + n] >>> 0);
    return register !== undefined ? `$${REGISTERS[register]}` : float !== undefined ? `$f${float}` : undefined;
  },
  // a float in f0, or v0, all 64 bits of it, which hold a narrower value spread by its sign, as the processor keeps a
  // 32-bit one, or by its type's
  theirs: (left, { float }) => (float ? BigInt(left[EE_REGISTERS.fpr] >>> 0) : doubleOf(left, 8)),
  ours: (gave, { bits, float, signed }) => (float ? gave & 0xFFFFFFFFn : BigInt.asUintN(64, bits === 32 || signed ? BigInt.asIntN(bits, gave) : BigInt.asUintN(bits, gave))),
  inMemory,
  typeOf,
  asks: true, own: [[0x02224000, 0x02225000]],
  table: foldTable,
  // vector unit 0's registers of the EE's, as the kit's vu_registers has a unit's (original.mjs, VU_REGISTERS): VF0
  // and VI0 as they always read, the whole numbers' 16 bits, and the status flag as the EE reads it, which Play! keeps
  // as the MAC flags, their sticky bits and the division's
  unit(registers) {
    const words = new Array(VU_REGISTERS.words).fill(0), E = EE_REGISTERS, V = VU_REGISTERS;
    for (let n = 4; n < 128; n++) words[V.vf + n] = registers[E.vf + n] >>> 0;
    words[V.vf + 3] = 0x3F800000;
    for (let n = 0; n < 4; n++) words[V.acc + n] = registers[E.acc + n] >>> 0;
    for (let n = 1; n < 16; n++) words[V.vi + n] = registers[E.vi + n] & 0xFFFF;
    for (const name of ['q', 'i', 'p', 'r']) words[V[name]] = registers[E[name]] >>> 0;
    words[V.status] = statusOf(registers[E.mac], registers[E.status], registers[E.divide]);
    words[V.mac] = registers[E.mac] >>> 0;
    words[V.clip] = registers[E.clip] >>> 0;
    return words;
  },
};


// How the console's system answers a call (requests.mjs). An answer that varies with the call has a place of its own,
// past every address, as a value the call read there, so a later call can go on from it with another: the Status
// register's, and each answer's, eight bytes on from the one before.
const STATUS = 0xF000F000, ANSWERS = 0xF0000000, ANSWERS_KEPT = 64;
const EIE = 0x00010000, RUNNING = 0x70030C01;

/** What the console's system may answer a call, { status, numbers, slots, meanwhile }, as original.mjs takes it: the
 *  Status register mostly as a game finds it, with interrupts on or off; each answer what the request was given first,
 *  as a semaphore's is, half the time, and otherwise mostly nothing, a refusal or a small number; and now and then a
 *  value another thread or an interrupt changes meanwhile, at one of `places`, each [address, bytes]. For a function that
 *  calls through a pointer, `gives()` says what a made-up function gives back instead, or null for what it was given
 *  first, as one that gives back the object it's called on does. */
export function answersOf(choose, places, gives = null) {
  const status = [RUNNING, RUNNING, (RUNNING & ~EIE) >>> 0, choose.next()][choose.below(4)];
  const slots = Array.from({ length: ANSWERS_KEPT }, () => (gives ? gives() : choose.below(2) ? null : [0, 0xFFFFFFFF, choose.below(256), choose.next()][choose.below(4)]));
  return { status, numbers: ANSWERED, slots, meanwhile: meanwhileOf(choose, places) };
}
function meanwhileOf(choose, places) {
  if (!places.length || choose.below(2)) return [];
  return Array.from({ length: 1 + choose.below(2) }, () => {
    const [address, bytes] = places[choose.below(places.length)];
    return [choose.below(4), address, bytes, choose.sized(bytes, [])];
  });
}

// A call that went on asking and never came back, made again: one of the words it read, `reads`, changes as one of its
// first requests is made, as another thread changes what the call waits for (#3027). Null when none of its requests lets
// another thread run, or it read nothing.
const WAITS = 6, WAITED = 16, EXTRAS = 8, BESIDE = 0x400;
function waitOver(choose, requests, reads) {
  const which = requests.slice(0, WAITED).flatMap(({ kind }, n) => (letsOthersRun(kind) ? [n] : []));
  if (!which.length || !reads.length) return null;
  const [address, bytes] = reads[choose.below(reads.length)];
  return [[which[choose.below(which.length)], address, bytes, choose.sized(bytes, [])]];
}

// What a function called through a pointer may change, for a call to be made again with (#3032): one of the words it
// read, `reads`, [address, bytes, value], as one of its first `count` requests is made, to a value `likely(bytes)`
// gives. A word that points at something points now and then at another beside it, given likely values where the call
// read the first, as a place nothing is at is all 0 and says little of which was used. One of `places`, on its own
// stack, is [address, bytes, value, from, to], and changes as one of the requests from `from` up to `to` is made, while
// the function called may still have it (#3052).
function changedBy(choose, count, reads, places, likely, inMemory) {
  if (places.length && (!reads.length || choose.below(2))) {
    const [address, bytes, , from, to] = places[choose.below(places.length)];
    return [[from + choose.below(Math.min(to - from, WAITED)), address, bytes, likely(bytes)]];
  }
  const which = choose.below(Math.min(count, WAITED)), [address, bytes, was] = reads[choose.below(reads.length)];
  if (bytes !== 4 || !inMemory(was) || !choose.below(3)) return [[which, address, bytes, likely(bytes)]];
  const by = BESIDE * (1 + choose.below(8)), of = reads.filter(([at]) => at >= was && at < was + BESIDE).slice(0, 16);
  return [[which, address, 4, (was + by) >>> 0], ...of.map(([at, size]) => [which, at + by, size, likely(size)])];
}

/** `answers` with what `changes` has for them, and the changes that are the memory's. */
function answersChanged(answers, changes) {
  const slots = [...answers.slots];
  let { status } = answers;
  for (const [address, , value] of changes) {
    if (address === STATUS) status = value >>> 0;
    else if (address >= ANSWERS) slots[(address - ANSWERS) / 8] = value >>> 0;
  }
  return { answers: { ...answers, status, slots }, changes: changes.filter(([address]) => address < ANSWERS) };
}

// what a call was answered, as values it read
function answersRead(requests, status) {
  const kept = requests.slice(0, ANSWERS_KEPT);
  return [
    ...(kept.some(({ kind, number }) => kind === REQUEST.mfc0 && number === 12) ? [[STATUS, 4, status]] : []),
    ...kept.flatMap(({ kind, number, answer }, n) => (kind === REQUEST.syscall || kind === REQUEST.di || kind === REQUEST.call || (kind === REQUEST.mfc0 && number !== 12) ? [[ANSWERS + 8 * n, 4, answer]] : [])),
  ];
}

/**
 * Calls one function of the original and its twin until `options.calls` calls were compared, each from the image with
 * a few values changed, on `machine`, the EE unless said. `f` is { name, address, size, params, returns, call }, and
 * `numbers`, those of its own code (numbersIn). Answers what the check came to: { compared, aside, ran, result }, `result` null while every call compared was the same, or what wasn't.
 */
export async function checkFunction({ f, original, runner, gp, options, choose, image, memories = [], machine = EE }) {
  // what the console's system answers comes from numbers of its own, so a function that asks it nothing is given the
  // same calls as ever
  const asking = machine.asks ? chooser((options.seed ^ 0x5EED5EED) >>> 0) : null;
  // what a function made up for a call through a pointer gives back: nothing or one, as a test does, a place in memory,
  // as what looks a thing up does, or a number the function's own code is likely to ask for
  const gives = () => [() => null, () => asking.below(2), () => asking.sized(4, pointers), () => asking.likely(4, pointers, numbers, [])][asking.below(4)]();
  // whether it calls through a pointer, itself or in a function it calls
  let through = Boolean(f.calls?.size);
  const pool = [], pooled = new Set(), pointers = [], ran = new Map(), aside = {}, numbers = [...new Set([0, ...f.numbers ?? []])], before = variations(choose.below);
  const { places, room } = machine.places(f.params), placed = address => inImage(address, machine.kind);
  // Where the calls start from: the function's own memories of play, a share of the calls from each, one after
  // another, or the program as the console loads it for a function with none. A memory's first call is the one play
  // made, with every register and the stack as they were, and the rest change what it was given.
  const sources = memories.length ? memories : [null];
  let compared = 0, number = 0, source = -1, made = 0, from = null;
  // a call that waited for another thread and is made again, { args, changes, answers, tries }, which isn't one of the tries
  let again = null, repeats = 0;
  // the last call that called through a pointer, for those made again from it, `left` more, and how many were compared
  let changing = null, extras = 0;
  while (compared < options.calls && number - repeats < options.calls * TRIES) {
    if (!again && changing?.left && extras < compared) {
      const { count: asked, reads: were, places, left: _, ...call } = changing;
      changing.left--;
      repeats++;
      again = { ...call, answers: { ...call.answers, meanwhile: changedBy(asking, asked, were, places, bytes => asking.likely(bytes, pointers, numbers, [...were, ...places].map(([, , value]) => value)), machine.inMemory) }, tries: WAITS, extra: true };
    }
    number++;
    const turn = Math.floor((number - 1) * sources.length / options.calls) % sources.length;
    if (turn !== source) {
      from?.drop();
      source = turn;
      from = sources[source];
      made = 0;
      before.clear();
      again = changing = null;
      // the image only when it's another than the last call started from
      if (runner.image !== (from?.image ?? image)) {
        await original.image(from?.image ?? image);
        await runner.set(from?.image ?? image);
      }
    }
    const asPlayed = !again && from !== null && made++ === 0;
    // the stack as the call has it: the program's, or play's as the function started
    const sp = from ? from.registers[29 * 4] >>> 0 : machine.stack;
    // the original's own saves below its stack, which a twin keeps in its own, and the arguments above it, which the
    // call is given and may change
    const skip = [[placed(sp - SAVES), placed(sp) + room]];
    const onStack = address => address >= sp - SAVES && address < sp;
    const read = address => placed(address) >= 0 && !(address >= sp - SAVES && address < sp + room) && !(address >= f.code.from && address < f.code.to);
    const registers = from ? [...from.registers] : Array.from({ length: machine.words }, () => choose.next());
    // what play gave the function, read back from where a caller puts it
    const earlier = asPlayed || again ? null : before.next();
    const varied = again ?? (earlier && before.vary(earlier, {
      argument: (k, given) => {
        const type = f.params[k];
        return !type.pointer && !type.boolean && choose.below(2) ? ownNumber(type, numbers, choose) : choose.value(type, pointers, given.filter((_, n) => n < k && f.params[n].pointer));
      },
      value: (bytes, { reads }) => choose.likely(bytes, pointers, numbers, reads.map(([, , value]) => value)),
    }));
    const args = varied ? [...varied.args] : asPlayed ? f.params.map((type, k) => machine.played(registers, from.image, sp, places[k], type)) : argumentsOf(f.params, choose, pointers);
    let answers = again ? again.answers : asking && (earlier?.answers ? { ...earlier.answers, meanwhile: asking.below(4) ? earlier.answers.meanwhile.filter(([, address]) => !onStack(address)) : meanwhileOf(asking, pool.filter(([address]) => !onStack(address))) } : answersOf(asking, pool.filter(([address]) => !onStack(address)), through ? gives : null));
    let changes = varied ? [...varied.changes] : [];
    if (answers) ({ answers, changes } = answersChanged(answers, changes));
    if (!asPlayed && !varied && pool.length && choose.below(2)) {
      for (let k = 1 + choose.below(3); k; k--) {
        const [address, bytes] = pool[choose.below(pool.length)];
        changes.push([address, bytes, choose.sized(bytes, pointers)]);
      }
    }
    // what was put in memory for it, before what a caller puts on the stack
    const put = [...changes], reads = [], unwritten = [], stacked = [];
    if (!from) machine.start(registers, gp);
    // the arguments, as the caller puts them
    if (!asPlayed) f.params.forEach((type, k) => machine.give(registers, changes, sp, places[k], type, args[k]));
    const answer = await original.call({ address: f.address, span: f.size, limit: options.limit, registers, changes, answers }), { requests = [] } = answer;
    // whether a call through a pointer was given a place on the stack, where what's read with nothing written is what
    // the function called left there: a value like any other the call reads, which later calls change (#3052)
    const lends = requests.some(({ kind, given }) => kind === REQUEST.call && given.slice(0, 16).some((word, n) => n % 2 === 0 && word >= given[CALLED_SP * 2] && word < sp));
    for (const { address, bytes, value, fresh } of answer.reads) {
      if (lends && onStack(address)) {
        stacked.push([address, bytes, value]);
        if (fresh) {
          unwritten.push([address, bytes, value]);
          if (!pooled.has(address)) {
            pooled.add(address);
            pool.push([address, bytes]);
          }
        }
      }
      // a word that points back into the function's own code is a switch's table, the compiler's and not the caller's
      if (!read(address) || (bytes === 4 && value >= f.code.from && value < f.code.to)) continue;
      reads.push([address, bytes, value]);
      if (!pooled.has(address)) {
        pooled.add(address);
        pool.push([address, bytes]);
      }
      // a place on its own stack is none a caller could give it
      if (bytes === 4 && machine.inMemory(value) && !onStack(value) && pointers.length < 256 && !pointers.includes(value >>> 0)) pointers.push(value >>> 0);
    }
    const reason = answer.end === CAME_BACK ? null
      : answer.end === KERNEL || answer.end === SYSCALL || answer.end === SYSTEM || answer.end === REQUESTS ? 'kernel' : answer.end === ELSEWHERE ? 'elsewhere' : answer.end === EXCEPTION ? 'exception'
        : answer.end === OUT_OF_STEPS ? 'steps' : answer.end === MISALIGNED ? 'misaligned' : answer.end === VU ? 'vu' : answer.end === REWROTE ? 'code' : 'other';
    if (reason) {
      aside[reason] = (aside[reason] ?? 0) + 1;
      aside[`${reason}Text`] ??= machine.endText?.(answer) ?? endText(answer);
      const tries = again?.tries ?? 0, meanwhile = asking && tries < WAITS && (answer.end === REQUESTS || answer.end === OUT_OF_STEPS) ? waitOver(asking, requests, reads) : null;
      if (meanwhile) repeats++;
      again = meanwhile && { args, changes: put, answers: { ...answers, meanwhile }, tries: tries + 1 };
      continue;
    }
    const extra = again?.extra ?? false;
    again = null;
    const left = answer.registers;
    const unkept = machine.kept(left, registers);
    if (unkept !== undefined) {
      aside.kept = (aside.kept ?? 0) + 1;
      aside.keptText ??= unkept;
      continue;
    }
    // vector unit 0's registers, which the EE's code reaches in macro mode, as the call starts
    const twin = await runner.call(f.call, args, changes, answer.chunks, skip, machine.unit ? { number: 0, words: machine.unit(registers) } : null, answers && { requests, meanwhile: answers.meanwhile, own: machine.own, needs: f.calls, frame: { from: skip[0][0], to: placed(sp), end: skip[0][1], code: f.code, stack: f.stack }, fresh: lends ? answer.reads.filter(({ fresh }) => fresh).map(({ address, fresh }) => [placed(address), fresh]) : [] });
    const call = { number, args, changes, requests, meanwhile: answers?.meanwhile.filter(([n]) => n < requests.length && letsOthersRun(requests[n].kind)) ?? [], hardware: answer.hardware, ...(from ? { from: { play: from.play, number: from.number, asPlayed } } : {}) };
    if (twin.never) return { compared, aside, ran, result: { kind: 'never', ...call } };
    if (twin.stopped === 'unbuilt') {
      aside.unbuilt = (aside.unbuilt ?? 0) + 1;
      aside.unbuiltText ??= twin.unbuilt;
      continue;
    }
    if (twin.stopped === 'mismatch' || twin.stopped === 'stack') {
      aside[twin.stopped] = (aside[twin.stopped] ?? 0) + 1;
      continue;
    }
    if (twin.stopped) return { compared, aside, ran, result: { kind: 'stopped', why: twin.stopped, ...call } };
    if (twin.asked) return { compared, aside, ran, result: { kind: 'differs', asked: { ...twin.asked, differs: twin.differs && { ...addressAt(twin.differs.at, machine.kind), ours: twin.differs.ours, theirs: twin.differs.theirs } }, ...call } };
    // what each gave back
    if (f.returns) {
      const theirs = machine.theirs(left, f.returns), ours = machine.ours(BigInt.asUintN(64, BigInt(twin.gave)), f.returns);
      if (ours !== theirs) return { compared, aside, ran, result: { kind: 'differs', gave: { ours, theirs, float: Boolean(f.returns.float), digits: f.returns.float || (machine.kind !== 'ee' && f.returns.bits !== 64) ? 8 : 16 }, ...call } };
    }
    // and what each left in vector unit 0's registers
    if (machine.unit && twin.unit) {
      const theirs = machine.unit(left), k = theirs.findIndex((word, n) => word >>> 0 !== twin.unit[n] >>> 0);
      if (k >= 0) return { compared, aside, ran, result: { kind: 'differs', register: { name: unitRegister(k), ours: twin.unit[k] >>> 0, theirs: theirs[k] >>> 0 }, ...call } };
    }
    if (twin.differs) return { compared, aside, ran, result: { kind: 'differs', memory: { ...addressAt(twin.differs.at, machine.kind), ours: twin.differs.ours, theirs: twin.differs.theirs }, ...call } };
    // One that called through a pointer is made again a few times, each with something it read changed meanwhile, as the
    // function called may change anything: a twin that keeps an old value differs. They're beside the calls asked for,
    // and no more than those.
    if (extra) extras++;
    else {
      compared++;
      const calls = requests.some(({ kind }) => kind === REQUEST.call);
      through ||= calls;
      // what of each place on its stack it was given may change: what it reads itself, and as often anything there, as
      // a later call may be given the same
      const lent = (twin.places ?? []).map(({ which, address, bytes, lasts }) => ({ from: sp + address - placed(sp), bytes, when: [which, lasts ? requests.length : which + 1] }));
      const places = stacked.flatMap(([address, bytes, value]) => lent.filter(place => address >= place.from && address + bytes <= place.from + place.bytes).map(({ when }) => [address, bytes, value, ...when]));
      for (let n = Math.max(lent.length && EXTRAS, places.length); n; n--) {
        const { from: start, bytes, when } = lent[asking.below(lent.length)], at = start + asking.below(bytes), word = at - (at % 4);
        places.push(word >= start && word + 4 <= start + bytes ? [word, 4, 0, ...when] : [at, 1, 0, ...when]);
      }
      changing = calls && (reads.length || places.length) ? { args, changes: put, answers, count: requests.length, reads, places, left: EXTRAS } : null;
    }
    answer.ran.forEach((ways, i) => { if (ways) ran.set(f.address + i * 4, (ran.get(f.address + i * 4) ?? 0) | ways); });
    before.keep({ args, changes: put, reads: [...answersRead(requests, answers?.status), ...reads, ...unwritten], answers }, Buffer.from(answer.ran).toString('latin1'));
  }
  from?.drop();
  return { compared, aside, ran, result: null };
}

const argText = value => (typeof value === 'bigint' ? `0x${value.toString(16).toUpperCase().padStart(16, '0')}` : at(value));

/** A call as a line says it: its number, the function with what it was given, and what was changed for it. */
export function callText(name, { number, args, changes, from, requests = [], meanwhile = [] }) {
  const set = changes.length ? `, after ${changes.map(([address, bytes, value]) => `${at(address)} was set to 0x${(value >>> 0).toString(16).toUpperCase().padStart(bytes * 2, '0')}`).join(' and ')}` : '';
  const played = from ? `, ${from.asPlayed ? 'as play made it, ' : ''}from the memory of ${from.play} at its start ${count(from.number)}` : '';
  const others = meanwhile.map(([n, address, bytes, value]) => `, with ${at(address)} set to 0x${(value >>> 0).toString(16).toUpperCase().padStart(bytes * 2, '0')} as request ${n + 1} was made`).join('');
  const shown = requests.slice(0, 4).map(({ kind, answer, number: which, given }) => (kind === REQUEST.call ? `${requestText({ kind, number: which })}, answered ${at(answer)}` : kind === REQUEST.syscall || kind === REQUEST.mfc0 ? `${requestText({ kind, number: which, args: [0, 2, 4, 6, 8, 10].map(n => given[n]) })}, answered ${at(answer)}` : requestText({ kind, number: which, args: [given[0]] })));
  const asked = shown.length ? `, which ${requests.every(({ kind }) => kind === REQUEST.call) ? 'made' : 'asked the console\'s system for'} ${shown.join('; ')}${requests.length > shown.length ? `; and ${count(requests.length - shown.length)} more` : ''}` : '';
  return `call ${count(number)}, ${name}(${args.map(argText).join(', ')})${set}${played}${asked}${others}`;
}

// where a twin's requests of the console's system part from the original's
function askedText({ which, ours, theirs, word, differs, short, place }) {
  // a place on the function's own stack given to a call through a pointer
  if (place) {
    const call = `request ${which + 1}, ${requestText(theirs)}`, argument = `argument ${place.argument + 1}`, byte = value => `0x${value.toString(16).toUpperCase().padStart(2, '0')}`;
    if (place.none) return `${call}, is given a place on the function's own stack as ${argument}, and the twin gives it ${at(ours.args[place.argument])}, which is no local of its own`;
    if (place.least) return `${call}, is given a place on the function's own stack as ${argument}, where the original keeps at least ${count(place.least)} bytes, and the twin's local has ${count(place.bytes)}`;
    return `${call}, is given a place on the function's own stack as ${argument}, and ${place.offset ? `${count(place.offset)} bytes on from it` : 'there'} the twin's local has ${byte(place.ours)} and the original ${byte(place.theirs)}, which may be left from an earlier use of the same place`;
  }
  // a call through a pointer that's given less than the original's code gives it
  if (short) {
    const many = (n, what) => `${n} ${what}${n === 1 ? '' : 's'}`, both = ({ integers, floats }) => [integers || !floats ? many(integers, 'whole number') : null, floats ? many(floats, 'float') : null].filter(Boolean).join(' and ');
    return `the original gives the function it calls at ${at(theirs.number)} at least ${both(short)}, and the twin gives it ${both(short.given)}`;
  }
  if (!ours) return `the twin came back without making request ${which + 1} of the original's, ${requestText(theirs)}`;
  if (!theirs) return `the twin made a request more than the original's ${count(which)}, ${requestText(ours)}`;
  if (differs) return `as request ${which + 1} was made, ${requestText(theirs)}, the twin had left 0x${differs.ours.toString(16).toUpperCase().padStart(2, '0')} at ${at(differs.address)}, in ${differs.name}, and the original 0x${differs.theirs.toString(16).toUpperCase().padStart(2, '0')}`;
  if (word) return `request ${which + 1}, ${requestText(theirs)}, points at a structure whose word at ${word.offset} is ${at(word.ours)} in the twin and ${at(word.theirs)} in the original`;
  return `request ${which + 1}${[ours, theirs].some(({ kind }) => kind === REQUEST.call) ? '' : ' of the console\'s system'} was ${requestText(ours)}, in the twin, and ${requestText(theirs)}, in the original`;
}

/** What a function's check came to, as { kind, line }: `kind` is 'same', 'differs', 'never', 'stopped', 'few' or
 *  'unchecked', and `line` what to say after its address and name. */
export function outcome(f, { compared, aside, result }, { calls, seconds }) {
  const byte = value => `0x${value.toString(16).toUpperCase().padStart(2, '0')}`;
  const hardware = result?.hardware ? ' The original used the hardware\'s registers in this call, which are compared as memory.' : '';
  if (result?.kind === 'differs') {
    const word = value => `0x${value.toString(16).toUpperCase().padStart(result.gave.digits, '0')}`;
    const gave = result.gave?.stop ? `the twin says the program stops at ${word(result.gave.ours)} and the original's stopped at ${word(result.gave.theirs)}` : result.gave ? `the twin gave back ${word(result.gave.ours)} and the original ${word(result.gave.theirs)}${result.gave.float ? ', as floats\' bits' : ''}` : null;
    const memory = result.memory ? `at ${at(result.memory.address)}, in ${result.memory.name}, the twin left ${byte(result.memory.ours)} and the original ${byte(result.memory.theirs)}` : null;
    const packet = !result.packet ? null : result.packet.count ? `the twin sent the GS ${result.packet.count.ours} packet${result.packet.count.ours === 1 ? '' : 's'} and the original ${result.packet.count.theirs}`
      : result.packet.at ? `the twin's packet ${result.packet.number} starts at ${at(result.packet.at.ours)} of the unit's data memory and the original's at ${at(result.packet.at.theirs)}`
        : `at byte ${result.packet.byte} of packet ${result.packet.number} the twin sent the GS ${result.packet.ours === null ? 'nothing' : byte(result.packet.ours)} and the original ${result.packet.theirs === null ? 'nothing' : byte(result.packet.theirs)}`;
    const register = result.register ? `in vector unit ${result.register.unit ?? 0}'s ${result.register.name} the twin left ${at(result.register.ours)} and the original ${at(result.register.theirs)}` : null;
    return { kind: 'differs', line: `${callText(f.name, result)}: ${[result.asked ? askedText(result.asked) : null, memory, register, packet, gave].filter(Boolean).join(', and ')}.${hardware}` };
  }
  if (result?.kind === 'never') return { kind: 'never', line: `${callText(f.name, result)}: the original came back and the twin was still going after ${seconds} second${seconds === 1 ? '' : 's'}.` };
  if (result?.kind === 'stopped') return { kind: 'stopped', line: `${callText(f.name, result)}: the original came back and the twin stopped (${result.why}).` };
  if (compared >= calls) return { kind: 'same', line: `${count(compared)} calls` };
  // what kept the rest from being compared, the most common first
  const why = Object.entries({
    kernel: `the original ${aside.kernelText}, which the check doesn't answer`,
    elsewhere: `the original ${aside.elsewhereText}`,
    exception: `the original ${aside.exceptionText}`,
    steps: `the original didn't come back within ${count(DEFAULTS.limit)} instructions`,
    misaligned: `the original ${aside.misalignedText}`,
    vu: `the original ${aside.vuText}`,
    kept: `the original changed ${aside.keptText}, which a function keeps for its caller`,
    unbuilt: `the twin calls ${aside.unbuiltText}, which nothing built is the twin of`,
    code: 'the original wrote its own code memory, which a program in C can\'t follow',
    stack: 'a call through a pointer was given more than the registers hold, or a place on the stack the check can\'t follow',
    mismatch: 'a call through a pointer met a function that takes or gives something else, which WebAssembly stops',
  }).filter(([key]) => aside[key]).sort(([a], [b]) => aside[b] - aside[a]).map(([key, text]) => `${text} (${count(aside[key])} calls)`).join(', and ');
  if (!compared) return { kind: 'unchecked', line: `no call could be compared: ${why}.` };
  return { kind: 'few', line: `only ${count(compared)} of ${count(calls)} calls could be compared, all the same: ${why}.` };
}

const NO_REGISTER = 'it takes or gives something no register carries, a struct or a union as it is, or more than 64 bits';
const LABELS = { same: 'The same memory', differs: 'Differs', never: 'Never came back', stopped: 'Stopped', few: 'Too few calls', unchecked: 'Not checked' };

/** The twins of a version, ready to be built for the check a file at a time (../gba/twin.mjs). */
export function openPs2Build({ root, files, shifts, givenOf, includes, placed, own = LAYOUT.own, more = '' }) {
  return openBuild({ called: true, more, kitNames: ['vu_registers', 'vu_data'], root, files, shifts, givenOf, console: 'ps2', layout: { ...LAYOUT, own }, includes, signature: signatureOf, wrap: wrapOf, ...(placed ? { placed } : {}) });
}

/**
 * Checks the twins of one file of C against a PlayStation 2 program, `elf`, its bytes, or `program`, { image, gp,
 * wordAt }, the image its calls start from, its gp and its words by address, on `machine`, the EE unless said, with
 * `build`, as openPs2Build gives one, `only` the address of the one function to check or null, `addressOf(name)` where the console keeps a
 * value, `sizeOf(address)` how long the original's function there is, and `memories`, of play, for the calls to start
 * from, as twin-memories.mjs's openMemories gives them, or none. Answers { error }, { missing }, or { functions }, each
 * { name, address, kind, line, compared, whole, left, dead }, `dead` the addresses of its code nothing leads to, which isn't counted.
 */
export async function checkFile({ elf = null, program = { image: imageOf(elf), gp: gpOf(elf), wordAt: programOf(elf).wordAt }, machine = EE, build, file, only = null, addressOf, sizeOf, original, options = {}, memories = null, ruledOut = new Map(), log = () => {} }) {
  const all = { ...DEFAULTS, ...Object.fromEntries(Object.entries(options).filter(([, value]) => value !== undefined)) };
  const linked = await build.link({ file, only, addressOf });
  if (linked.error) return { error: linked.error };
  if (linked.missing.length) return { missing: linked.missing };
  const functions = [];
  for (const twin of linked.unit.twins) {
    if (twin.address === null || (only !== null && twin.address !== only)) {
      if (twin.address === null && only === null) functions.push({ name: twin.name, address: null, line: twin.line });
      continue;
    }
    if (linked.unit.unknown.includes(twin.name)) functions.push({ name: twin.name, address: twin.address, kind: 'unchecked', line: 'it takes or gives a type its file never completes, so the check can\'t call it' });
  }
  const runner = new Runner(foldAddresses(linked.module, { table: TABLE, written: WRITTEN }), all.seconds, { table: machine.table(), image: KINDS[machine.kind].image, twins: linked.twins, layouts: linked.layouts });
  try {
    const { image, gp } = program;
    await original.image(image);
    if (machine.asks) await original.twins(linked.twins);
    await runner.set(image);
    const choose = chooser(all.seed, machine.free ?? null);
    for (const call of linked.calls) {
      const size = sizeOf(call.address);
      if (!size) {
        functions.push({ name: call.name, address: call.address, kind: 'unchecked', line: 'no function of the code map starts there' });
        continue;
      }
      // what each argument and what comes back is, as the compiler has it
      const types = (await runner.types(call.call, call.params.length + (call.returns ? 1 : 0))).map(machine.typeOf);
      if (types.includes(null)) {
        functions.push({ name: call.name, address: call.address, kind: 'unchecked', line: NO_REGISTER });
        continue;
      }
      const f = { ...call, params: types.slice(0, call.params.length), returns: call.returns ? types.at(-1) : null, size, code: { from: call.address, to: call.address + size } };
      f.numbers = numbersIn(program.wordAt, f, machine.inMemory);
      // its calls through a pointer, and how much each is surely given
      if (machine.asks) {
        f.calls = pointerCalls(program.wordAt, f);
        f.stack = stackOf(program.wordAt, f);
      }
      const checked = await checkFunction({ f, original, runner, gp, options: all, choose, image, memories: memories?.of(f.address) ?? [], machine });
      const { kind, line } = outcome(f, checked, all);
      // jumps and nops nothing leads to never run, so no call is asked to (#2824): a module's for the IOP all count
      const every = instructionsIn(program.wordAt, f), counted = elf ? instructionsIn(program.wordAt, f, reachedOf(elf, f, checked.ran)) : every;
      const { total, left } = waysLeft(counted, f.address, checked.ran, ruledOut);
      const dead = [...every.instructions].filter(offset => !counted.instructions.has(offset)).map(offset => f.address + offset);
      functions.push({ name: f.name, address: f.address, kind, line, compared: checked.compared, whole: kind === 'same' && !left.length, left, total, dead });
      log(f.name);
    }
  } finally {
    await runner.close();
  }
  return { functions };
}

/**
 * Takes the memories of play for a version's twins, unless the ones kept are from the same copy, functions and
 * recordings, as ../lib/memories-of-play.mjs does, from the EE's starts. Answers them, as openMemories does.
 */
export function memoriesOfPlay({ game, original, copy, addresses, names = [], folder = join(LOCAL, 'twin', game, 'ps2'), log = console.log }) {
  return sharedMemoriesOfPlay({ console: 'ps2', memories: { memoriesKey, takeMemories, startsIn, hasMemories, openMemories }, game, original, copy, addresses, names, folder, log });
}

/** The function check of a PlayStation 2 game's version in C, as the tool runs it: 0, or 3 when a twin isn't the same. */
export async function twin(asked, options = {}, log = console.log) {
  const all = { ...DEFAULTS, ...Object.fromEntries(Object.entries(options).filter(([, value]) => value !== undefined)) };
  // a game's name alone means its version in C
  const game = writtenIn(versionOf(asked).language) !== 'c' && existsSync(gameFolder(`${versionOf(asked).game}/c`)) ? `${versionOf(asked).game}/c` : asked;
  if (all.frames !== undefined) throw new Error('--frames is for a Game Boy Advance game: on the PlayStation 2 every call starts from the program as the console loads it.');
  const { game: base, language } = versionOf(game);
  const original = readOriginal(game);
  if (writtenIn(language) !== 'c') throw new Error(`twin builds C: name a game's version in C, such as ${base}/c.`);
  const codeMap = readCodeMap(game);
  if (!codeMap) throw new Error(`games/${base}/proof/ has no code map yet: npm run dp -- codemap ${base} makes one.`);
  const copy = copyWith(original.sha1);
  if (!copy) throw new Error(`twin calls the functions of ${original.name}. Show the tools your copy first: npm run dp -- rom <file>.`);
  if ((await readAnyCopy(copy.path, original.console))?.sha1 !== original.sha1) throw new Error(`${copy.path} isn't ${original.name} any more: npm run dp -- rom checks it again.`);
  const elf = await ps2Program(copy.path);
  // kept for the proofs, which read the original's functions as they go
  keepProgram(original.sha1, elf);

  // the code as it is before any of it is read, as a proof is only of code that's still there when it's kept
  const was = codeAsItIs(game);
  const { folder, shifts, files, twinsOf, twins, named, givenOf } = versionTwins(game, all.addresses ?? null);
  // a value is the game's, at the address its proof/addresses/ gives, a twin's, or the one in its label
  const label = /^[A-Za-z][A-Za-z0-9]*_(0[01][0-9A-Fa-f]{6})$/;
  const addressOf = name => named.get(name) ?? (twins.get(name)?.size === 1 ? [...twins.get(name)][0] : null) ?? (label.test(name) ? parseInt(name.slice(-8), 16) : null);
  // the twins of functions outside the program the disc boots, each named by its code map's key: a module's for the
  // IOP, or another program's for the EE
  const keyed = files.flatMap(file => twinsOf.get(file).filter(t => t.keyed).map(t => ({ ...t.keyed, name: t.name, file })));
  const modules = [...new Set(keyed.filter(t => !t.vu).map(t => t.program))].sort();
  // and the vector units' programs, by the file each is uploaded from, the boot program first
  const placeOf = t => (t.vu ? `${t.program ?? ''}~vu` : t.program);
  const uploads = [...new Set(keyed.filter(t => t.vu).map(placeOf))].sort();
  let chosen = files.filter(file => twinsOf.get(file).some(t => t.address !== null)), only = null, onlyIn = null;
  if (all.function) {
    // one of another program's, by its key or its twin's name
    // with as few digits as it's typed with
    const typed = /^(?:0x)?([0-9A-Fa-f]{1,8})((?:@[^~]+)?(?:~vu)?)$/.exec(all.function);
    const asked = typed?.[2] ? keyIn(`0x${typed[1].padStart(8, '0')}${typed[2]}`) : null, byName = keyed.filter(t => t.name === all.function);
    const other = asked ? keyed.find(t => t.address === asked.address && t.program === asked.program && Boolean(t.vu) === Boolean(asked.vu)) ?? asked : byName.length === 1 ? byName[0] : null;
    if (other) {
      if (!other.file) throw new Error(`No function in games/${game}/ says it's the twin of ${all.function}: the comment above it names the key, as in /** 0x${functionKey(other)}: what it does */.`);
      only = other.address;
      onlyIn = placeOf(other);
      chosen = [];
    } else {
      only = twins.get(all.function)?.size === 1 ? [...twins.get(all.function)][0]
        : /^(0x)?[0-9A-Fa-f]{1,8}$/.test(all.function) ? parseInt(all.function.replace(/^0x/, ''), 16)
          : label.test(all.function) ? parseInt(all.function.slice(-8), 16) : null;
      if (only === null) throw new Error(`No twin in games/${game}/ is called ${all.function}: name a function by its address, as 0x00123450, its label, its twin's name, or its key in another program, as 0x00000120@MODULE.IRX.`);
      chosen = files.filter(file => twinsOf.get(file).some(t => t.address === only));
      if (!chosen.length) throw new Error(`No function in games/${game}/ says it's the twin of ${all.function}: the comment above it names the address, as in /** 0x${hex(only)}: what it does */.`);
    }
  }
  const wanted = place => (onlyIn === null ? !all.function : place === onlyIn);
  const groups = modules.filter(wanted), units = uploads.filter(wanted);
  if (!chosen.length && !groups.length && !units.length) {
    log(`games/${game}/ has no twins yet.`);
    return 0;
  }
  // the functions of the program the disc boots: another program's, or a vector unit's, can have the same address
  const sizes = new Map(codeMap.functions.filter(inBootProgram).map(f => [f.address, f.size]));
  const found = new Map(findFunctions(elf).map(f => [f.address, f.size]));
  const header = await twinsFolder(folder);
  const includes = [...(existsSync(join(folder, 'src')) ? [join(folder, 'src')] : []), ...(header ? [header.folder] : [])];
  const build = openPs2Build({ root: folder, files, shifts, givenOf, includes });
  const { ways: ruledOut } = readUnreachable(game);
  // memories of play, for every twin of the version, so one function asked for by itself starts where it does in a
  // check of them all
  const everyAddress = [...new Set(files.flatMap(file => twinsOf.get(file).map(t => t.address).filter(address => address !== null)))].sort((a, b) => a - b);
  const memories = all.memories && chosen.length ? await memoriesOfPlay({ game, original, copy: copy.path, addresses: everyAddress, names: Array.isArray(all.memories) ? all.memories : [], log }) : null;
  const totals = { same: 0, differs: 0, never: 0, stopped: 0, few: 0, unchecked: 0 }, failed = [], unnamed = new Set();
  const proven = [], differing = [];
  // what a file's check found, said, with each function by `keyOf` its address there
  const say = (file, result, keyOf = address => ({ key: hex(address), text: at(address) })) => {
    const where = inRepo(file);
    if (result.error) {
      const said = result.error.split('\n');
      if (chosen.length + groups.length + units.length === 1) log(`${where}\n  Didn't build: ${said.join('\n  ')}`);
      failed.push(`${where}: ${said.find(line => /error/.test(line)) ?? said[0]}`);
      return;
    }
    if (result.missing) {
      log(`${where}\n  Not checked: no address for ${result.missing.join(', ')}`);
      for (const name of result.missing) unnamed.add(name);
      return;
    }
    if (!result.functions.length) return;
    log(where);
    for (const f of result.functions) {
      if (f.address === null) {
        log(`  No address  ${f.name}${f.line ? `, line ${f.line}` : ''}: the comment above it names the function of the original it's the twin of`);
        continue;
      }
      const { key, text } = keyOf(f.address);
      totals[f.kind]++;
      if (f.whole) proven.push({ key, calls: f.compared });
      else if (['differs', 'never', 'stopped'].includes(f.kind)) differing.push(key);
      log(`  ${LABELS[f.kind]}  ${text} ${f.name}${f.kind === 'same' ? ', ' : ': '}${f.line}`);
      if (f.kind === 'same' && f.left.length) log(`    Its calls left out ${count(f.left.length)} of its ${count(f.total)} instructions and branch ways, such as ${f.left.slice(0, 3).map(([address, how]) => `${keyOf(address).text.replace(/@.*$/, '')} ${how}`).join(', ')}: it isn't proven until calls take those too.`);
      if (f.dead?.length) log(`    ${count(f.dead.length)} of its instructions ${f.dead.length === 1 ? "isn't" : "aren't"} counted, as nothing in the program leads there and they do nothing: ${f.dead.slice(0, 3).map(address => keyOf(address).text.replace(/@.*$/, '')).join(', ')}${f.dead.length > 3 ? ' and on' : ''}.`);
    }
  };
  const program = await buildCaller(log);
  if (chosen.length) {
    const caller = new Original(program, 'ee');
    try {
      for (const file of chosen) {
        const result = await checkFile({ elf, build, file, only, addressOf, sizeOf: address => sizes.get(address) ?? found.get(address) ?? null, original: caller, options: all, memories, ruledOut });
        // a twin named by a key has no address in this program, and is said with its own
        if (result.functions) result.functions = result.functions.filter(f => f.address !== null || !twinsOf.get(file).find(t => t.name === f.name)?.keyed);
        say(file, result);
      }
    } finally {
      caller.close();
    }
  }
  // each other program's twins by themselves, as its addresses are its own
  for (const name of groups) {
    const bytes = await discProgram(copy.path, name);
    if (!bytes) {
      log(`Your copy has no ${name}, which ${count(keyed.filter(t => t.program === name).length)} twins name: npm run dp -- codemap ${base} lists the disc's programs.`);
      totals.unchecked += keyed.filter(t => t.program === name && !t.vu).length;
      continue;
    }
    // a module for the IOP, loaded where the check loads one, or another program for the EE, where it says it loads
    const iop = bytes.readUInt16LE(16) === 0xFF80, loaded = iop ? loadModule(bytes) : null, load = iop ? LOAD : 0;
    const own = keyed.filter(t => t.program === name && !t.vu);
    const ownSizes = new Map(codeMap.functions.filter(f => f.program === name && !f.vu).map(f => [f.address, f.size]));
    const ownFound = new Map((iop ? findModuleFunctions(bytes) : findFunctions(bytes)).map(f => [f.address, f.size]));
    const sizeOf = address => ownSizes.get(address - load) ?? ownFound.get(address - load) ?? null;
    const ownBuild = openPs2Build({ root: folder, files, shifts, givenOf, includes, ...(iop ? { own: LOAD } : {}), placed: t => (t.keyed && !t.keyed.vu && t.keyed.program === name ? load + t.keyed.address : null) });
    // a value of the program's is at the address its label gives, from a module's start, or a twin's
    const ownLabel = iop ? /^[A-Za-z][A-Za-z0-9]*_([0-9A-Fa-f]{8})$/ : label;
    const ownAddressOf = symbol => {
      const twin = own.filter(t => t.name === symbol);
      if (twin.length === 1) return load + twin[0].address;
      const digits = ownLabel.exec(symbol)?.[1];
      return digits && (!iop || parseInt(digits, 16) < loaded.size) ? load + parseInt(digits, 16) : null;
    };
    const keyOf = address => ({ key: functionKey({ address: address - load, program: name }), text: `0x${hex(address - load)}@${name}` });
    const read = iop ? null : programReader(bytes);
    const caller = new Original(program, iop ? 'iop' : 'ee');
    try {
      // a module's code is the module: a call through a made-up pointer goes into empty memory, which runs as
      // instructions that do nothing, all the way round to where the call comes back to
      if (iop) await caller.code(LOAD, LOAD + loaded.size);
      for (const file of [...new Set(own.filter(t => only === null || t.address === only).map(t => t.file))]) {
        const result = await checkFile({
          ...(iop ? { program: { image: loaded.image, gp: 0, wordAt: address => loaded.wordAt(address - LOAD) }, machine: iopMachine(loaded, NOWHERE) } : { elf: bytes }),
          build: ownBuild, file, only: only === null ? null : load + only, addressOf: ownAddressOf, sizeOf, original: caller, options: all,
        });
        if (result.functions) {
          result.functions = result.functions.filter(f => f.address !== null);
          // kept for the proofs, which read the original's functions as they go: as the disc has them, before a
          // module's addresses are moved
          for (const f of result.functions.filter(f => sizeOf(f.address))) {
            const words = Buffer.alloc(sizeOf(f.address));
            if (iop) for (let n = 0; n + 4 <= words.length; n += 4) words.writeUInt32LE(loaded.wordAt(f.address - LOAD + n) ?? 0, n);
            keepPiece(original.sha1, keyOf(f.address).key, iop ? words : read(f.address, words.length));
          }
        }
        say(file, result, keyOf);
      }
    } finally {
      caller.close();
    }
  }
  // each file's vector unit programs, in vector unit 1 by themselves
  for (const place of units) {
    const from = place.slice(0, -3) || null, own = keyed.filter(t => t.vu && placeOf(t) === place);
    const bytes = from ? await discProgram(copy.path, from) : null;
    if (from && !bytes) {
      log(`Your copy has no ${from}, which ${count(own.length)} twins name: npm run dp -- codemap ${base} lists the disc's files.`);
      totals.unchecked += own.length;
      continue;
    }
    // an upload's pairs, by where its first is: an EE address in the boot program, or a place in a file
    const boot = programReader(elf), read = (address, size) => (from ? bytes.subarray(address, address + size) : boot(address, size));
    const mapped = codeMap.functions.filter(f => f.vu && (f.program ?? null) === from);
    // where the VIF's MPG command, in the word before an upload, says the unit keeps it
    const unitAddress = address => { const word = read(address - 4, 4); return word.length === 4 ? (word.readUInt16LE(0) * 8) & 0x3FF8 : null; };
    const keyOf = address => ({ key: functionKey({ address, ...(from ? { program: from } : {}), vu: true }), text: `0x${hex(address)}${from ? `@${from}` : ''}~vu` });
    const unitBuild = openPs2Build({ root: folder, files, shifts, givenOf, includes, more: KICKS_CODE, placed: t => (t.keyed?.vu && placeOf(t.keyed) === place ? t.keyed.address : null) });
    const caller = new Original(program, 'vu1');
    try {
      for (const file of [...new Set(own.filter(t => only === null || t.address === only).map(t => t.file))]) {
        const linked = await unitBuild.link({ file, only, addressOf: () => null });
        if (linked.error || linked.missing?.length) {
          say(file, linked.error ? { error: linked.error } : { missing: linked.missing }, keyOf);
          continue;
        }
        const runner = new Runner(foldAddresses(linked.module, { table: TABLE, written: WRITTEN }), all.seconds, { image: KINDS.vu1.image });
        const functions = [];
        try {
          const choose = chooser(all.seed);
          for (const call of linked.calls) {
            const size = mapped.find(f => f.address === call.address)?.size ?? null, starts = size && unitAddress(call.address);
            if (!size || starts === null || starts + size > 0x4000) {
              functions.push({ name: call.name, address: call.address, kind: 'unchecked', line: 'no vector unit program of the code map starts there' });
              continue;
            }
            if (call.params.length || !call.returns) {
              functions.push({ name: call.name, address: call.address, kind: 'unchecked', line: 'a vector unit program\'s twin takes nothing and gives back where the program stops, as unsigned name(void)' });
              continue;
            }
            // the unit's image: its data memory, empty, and its code memory with every program this file uploads
            // where the unit keeps it, this one last
            const image = new Uint8Array(KINDS.vu1.image);
            for (const other of [...mapped.filter(f => f.address !== call.address), { address: call.address, size }]) {
              const where = unitAddress(other.address);
              if (where !== null && where + other.size <= 0x4000) image.set(read(other.address, other.size), 0x4000 + where);
            }
            await caller.image(image);
            await runner.set(image);
            const f = { ...call, address: starts, size };
            const checked = await checkProgram({ f, original: caller, runner, options: all, choose, image });
            const { kind, line } = outcome(f, checked, all);
            const { total, left } = waysLeft(vuInstructionsOf(read(call.address, size)), starts, checked.ran, new Map());
            // said by where in the program each is, as its key goes by where it's uploaded from
            functions.push({ name: f.name, address: call.address, kind, line, compared: checked.compared, whole: kind === 'same' && !left.length, left: left.map(([address, how]) => [call.address + address - starts, how]), total });
            keepPiece(original.sha1, keyOf(call.address).key, Buffer.from(read(call.address, size)));
          }
        } finally {
          await runner.close();
        }
        say(file, { functions }, keyOf);
      }
    } finally {
      caller.close();
    }
  }
  if (unnamed.size) log(`No address for ${[...unnamed].join(', ')}: give each in games/${game}/proof/addresses/<file>.json, named as the file of C is, or name it by its label, as D_00123450.`);
  if (failed.length && chosen.length + groups.length + units.length > 1) log(`${count(failed.length)} file${failed.length === 1 ? '' : 's'} didn't build as twins. The first is ${failed[0]}. Name a function of a file to see all the compiler said of it.`);
  const checked = Object.values(totals).reduce((sum, n) => sum + n, 0);
  log(`${count(totals.same)} of ${count(checked)} function${checked === 1 ? '' : 's'} left the same memory as the original's and gave back the same, over ${count(all.calls)} calls each, ${memories ? `from ${count(memories.count)} memories of play, which ${count(memories.functions)} of the version's functions have their own of, and the program as the console loads it for the rest` : 'from the program as the console loads it'} (seed ${all.seed}).`);
  if (totals.same) log(`${count(proven.length)} of those ${count(totals.same)} took every path of the original's function in their calls, which is what makes the same memory a proof.`);
  // a proof is found with the game's own names, and over enough calls to be worth the name
  if (asksForProofs(game)) {
    if (all.addresses) log('Nothing was kept as proven: --addresses is for trying a file out, and a proof is found with the game\'s own names.');
    else if (all.calls < KEPT_FROM) log(`Nothing was kept as proven: a proof by the same memory is over ${count(KEPT_FROM)} calls or more.`);
    else for (const line of keptText(game, keepProofs(game, was, { kind: 'memory', proven, failed: differing }), 'memory')) log(line);
  }
  return totals.differs || totals.never || totals.stopped ? 3 : 0;
}

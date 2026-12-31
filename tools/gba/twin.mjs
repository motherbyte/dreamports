// The function check for a Game Boy Advance game (../twin.mjs): one function of the original, in the reference
// emulator (call.c), and its twin, built as a Dreamport to WebAssembly, are called from the same memory, thousands of
// times, with the same arguments, and what each leaves in the console's memory and gives back is compared byte for
// byte. It's the proof a twin has when no compiler gives the original's bytes back (docs/STANDARD.md).
//
// The twins are built from the same C the console's compiler builds, with the compiler `npm ci` brings, and then
// given the console's addresses (../lib/wasm-addresses.mjs): each value they name sits where the console has it, a
// function's address is the original's, and a call through a pointer finds the twin. They're built on the console's
// kit, the folders and sources the game's own build takes (../lib/c.mjs), so a twin's hardware work is the kit's and
// what it leaves in the kit's video memory, colours and sprites is what's compared. Each file is built once, and a
// file's check links it with the files that define what it names, found by what each one built says it defines.
//
// What a function is given decides which of its paths run, so the check learns as it goes. The program that calls
// the original says which values each call read from memory and which numbers it compared with or loaded, and the
// calls after it change those values, mostly to those numbers and the ones beside them, so a `>` written as `>=`
// meets the one value that tells them apart. A call that follows a pointer the version's C says points to a struct,
// where the memory has none, is made again with one made up, laid out as the C has it (twin-shapes.mjs).
//
// Every call starts from the memory the original has a few hundred frames after power-on, unless the check is given
// memories of play (twin-memories.mjs, --memories): the console's memory as it was each time a function started in
// one of the game's recordings, with what it was given. A function's calls then start from its own, as they were and
// with what it reads changed, and go on from what each leaves, so one that reads what only play sets up is checked.
//
// The same memory is a proof of the paths the calls took, and of no other. So the program also says which of the
// function's own instructions each call ran and which way each went on, and a function counts as proven only when,
// over the calls compared, every instruction of the original's ran and each of its branches went both ways
// (pathsLeft). One whose calls left a path out is said to be the same as far as they went, with the first of what
// never ran. In a version that keeps its proofs (../lib/proofs.mjs), each function proven is kept there as proven by
// the same memory, and one that differs loses that line. Only this tool and `match` write them. A function whose
// calls took every path only with those of runs of other seeds before, kept on this computer, is proven over those
// runs together, as each call of each was compared the same (../lib/twin-runs.mjs, #1768).
//
// A difference can come tens of thousands of calls into a run. So the call a function's twin differs at, stops at or
// never comes back from is kept on this computer with what it started from (../lib/twin-calls.mjs), and --replay makes
// that one call again by itself, in the original and in the twin as it's written now, and says what it leaves. A
// replay is one call: it proves nothing, and keeps no proof and no run (#2069).

import { spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { basename, dirname, isAbsolute, join, relative, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Worker } from 'node:worker_threads';
import { loadClang } from '../lib/clang.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { hex, namedByAddress, readCodeMap, readOriginal, readRecordings } from '../lib/proof-files.mjs';
import { originalPlay } from '../lib/recording.mjs';
import { copyWith, verifyCopySha1 } from '../lib/copies.mjs';
import { hardwareJobs } from '../lib/at-once.mjs';
import { cKit, keptObject, lazyStackedCopies, SAME_FLAGS, stackedCopies, twinsFolder, WASM_FLAGS } from '../lib/c.mjs';
import { scopeTwinsInTree, versionTwins } from '../lib/twins.mjs';
import { asksForProofs, codeAsItIs, keepProofs, keptText, originalMarks } from '../lib/proofs.mjs';
import { keepRuns, readRuns, runsBefore } from '../lib/twin-runs.mjs';
import { callsFolder, keepCall, readCall } from '../lib/twin-calls.mjs';
import { NOT_TAKEN, TAKEN, WENT_ELSEWHERE, WENT_ON, instructionsOf, readUnreachable, waysLeft } from '../lib/played.mjs';
import { functionNames, namesOf, placeAddresses, wasmReachableHash } from '../lib/wasm-addresses.mjs';
import { versionOf, writtenIn } from '../../src/lib/languages.mjs';
import { resolve } from '../read.mjs';
import { build, CALLER, isBuilt, isCallerBuilt } from './build.mjs';
import { looksLikeArm, withLongJumps } from './functions.mjs';
import { readCopy } from './header.mjs';
import { KEY } from './original.mjs';
import { addressFinder, compilerAt, filesIn, piecesIn, readCompiler, runIn, throughOf, twinsIn } from './match.mjs';
import { reachedFrom } from './stack.mjs';
import { addressAt, CARTRIDGE, IMAGE, inImage } from './twin-memory.mjs';
import { hasMemories, memoriesKey, openMemories, takeMemories } from './twin-memories.mjs';
import { shapesOf, typesOfFile } from './twin-shapes.mjs';
import { asWritten, byteStores, STORE8_C } from './twin-bytes.mjs';

const WORKER = fileURLToPath(new URL('./twin-worker.mjs', import.meta.url));
// the names the check adds to a module: what calls a twin, what finds the twin of an address, and what's called for an
// address with no twin
const CALL = '__twin_call_', CODE = '__twin_code', NO_CODE = '__twin_no_code', CODE_AS = '__twin_code_as', CALLED = '__twin_called';
// the module's own values and stack go above everything the console has, so they're never in its way
const OWN_BASE = 0x0A000000;
// How a twin is built: as the game's own build builds C, with what its console's compiler takes for granted, which
// the kit names (cKit's twinFlags). What's the check's own: GNU C, which C written for the console's compiler is, and
// no warnings, which are the game's build's to give.
// with what only the function check's build of a kit asks for, as a kit that notes what the check compares does
const flagsFor = kit => [...WASM_FLAGS, '-std=gnu11', ...SAME_FLAGS, ...kit.twinFlags, ...(kit.checkFlags ?? []), '-w', '-Wno-int-conversion'];
// where the compiler finds the kit's folders and any other folder outside the C's own, beside the C: the compiler
// `npm ci` brings doesn't find a file through a folder above
const KIT = '__kit', ELSEWHERE = '__from';
// what of the kit the thread that runs the twins reaches by name: the copy, and where the module's own values are,
// which the kit's and the version's hardware are among, the registers a version keeps itself, or that it keeps them where
// the console does, and the console's stack's start for a call and how far down it went (twin-worker.mjs). Its display
// registers, video memory, colours and sprites are where the console has them, as the check builds it (cKit's twinFlags)
const KIT_NAMES = ['kit_copy', 'kit_copy_size', '__global_base', '__data_end', 'console_io', 'console_registers_at', 'gba_stack_begin', 'gba_stack_lowest', 'gba_stack_reg', 'gba_stack_call'];
// how many bytes of the hardware's registers call.c gives, which a version that keeps the console's registers itself,
// in its own console_io, is given before each call (#1527)
const REGISTERS = 0x400;
// the display's status, and its bit that says the display is in the V-blank, and the line count
const DISPSTAT = 0x04000004, DISPSTAT_VBLANK = 1, VCOUNT = 0x04000006;
// what the link port received from each of the four consoles and SIOCNT at 0x04000128, a halfword each, which the
// hardware alone writes
const LINK = 0x04000120, LINKED = 5;
// whether some code keeps a word beside it, where words start
const holdsWord = (bytes, word) => {
  for (let at = 0; at + 4 <= bytes.length; at += 4) if (bytes.readUInt32LE(at) === word) return true;
  return false;
};

/** What the check does unless it's told otherwise. */
export const DEFAULTS = {
  calls: 2000,       // how many calls of each function are compared
  seed: 1,           // what the made-up arguments and values come from, so a run can be had again
  frames: 600,       // how long the original plays from power-on before the first call
  seconds: 2,        // how long a twin may take over one call
  limit: 500000,     // how many instructions the original may run in one call
  changes: true,     // whether what a function reads is changed between calls
  aim: true,         // whether calls are aimed at the branch ways no call took yet, when changes are made
};
// how many calls may be made for each one that has to be compared, and how many with nothing compared before a
// function is given up on
const TRIES = 4, HOPELESS = 400;
// how call.c sends a comparison: four words, then each value's origin, two words and ten steps of two, then when in the
// call it was made and each value's second origin; a store of the function's own, four words and where its address
// came from; and a place read through an address that came from somewhere, two words and where it came from (#2170)
const ORIGIN_BYTES = 4 * (2 + 2 * 10), AIM_BYTES = 16 + 4 * ORIGIN_BYTES + 4, STORE_BYTES = 16 + ORIGIN_BYTES, LOAD_BYTES = 8 + ORIGIN_BYTES;
// after how many calls compared, and every how many, a function's branch ways no call took are worked out to aim
// calls at; how many calls to keep as witnesses to each; and how many aimed calls each gets before it's left
// A comparison's witnesses keep changing through a run, each call that made it as likely to be one as any other, and
// each new one brings a few more aimed calls, as the first few can all start where an earlier test of the same place
// undoes what an aimed call changed (#2170)
const AIM_AFTER = 10, AIM_EVERY = 50, WITNESSES = 8, AIM_TRIES = 48, AIM_TRIES_MORE = 6;
// An aimed call that makes its comparison again and still goes the old way can have gone another way before it, where
// a test its witness never made undid what was changed, as the right hook rail's first test lets go of the player the
// aimed call put a flag on, and so can a witness no value takes the other way: such a branch on the way is aimed at
// next, from that call, a few deep, and a few kept at a time (#2170)
const DETOURS = 16, DETOUR_DEPTH = 6;
// A branch that goes by what a called function gave back has no value to change before it, and the numbers the answer
// was chosen by are compared inside: those are aimed at one at a time, each leaving the ones before it as they went,
// until the answer sends the branch the other way, this many deep (#2185)
const BENEATH_DEPTH = 24, BENEATH_LOOKS = 12;
// A branch that goes by a loop's own count, as a loop over the characters tests whether it's the partner's turn, has no
// value to change either, and only another pass of the loop takes its other way: that pass is aimed back onto the way
// there, test by test, from this many witnesses' calls each, this many tests deep (#2399)
const PASS_TRIES = 2, PASS_DEPTH = 16;
// how many structs, one through another, a call is made again with, each time it leaves through a pointer to one, and
// how many times it's made again with another for each
const MADE_UP = 5, MADE_AGAIN = 8;
// After a function's calls, as many as a quarter of them more, each a call that came back after reading a pointer to
// one of the game's own structs in the cartridge, made again with it made up in the work memory (#1759), or after
// reading a pointer to a number or a pointer in a struct in the work memory, made again with it pointing into a struct
// it read (#1767): of those calls, how many are kept for it, at most, of each set of the branches with a way no call
// took that it reached, and of how many such sets
const TABLES = 4, TABLE_WITNESSES = 2, TABLE_SETS = 16;
// the fewest calls of a function a proof by the same memory is made of
export const KEPT_FROM = 1000;
// how often the memory goes back to how the original left it: after this many calls, or this many in a row that
// couldn't be compared, so made-up values don't pile up until nothing runs any more
const FRESH_EVERY = 256, FRESH_AFTER = 12;
// how many calls in a row that couldn't be compared, each after a value was changed, before that value is left alone
const BLAMED = 6;

const count = n => n.toLocaleString('en-US');
const inRepo = path => relative(REPO, path).split(sep).join('/');
const at = address => `0x${hex(address >>> 0)}`;

/** Builds the program that calls the original's functions if it isn't built yet. */
export function ensureCaller(log) {
  if (!isBuilt() || !isCallerBuilt()) build(log);
}

// ---------------------------------------------------------------------------------------------------------------
// The original: the program that calls its functions, kept running, asked and answered in turn (call.c).

class Original {
  constructor(copy) {
    this.child = spawn(CALLER, [copy], { stdio: ['pipe', 'pipe', 'pipe'] });
    this.held = [];
    this.offset = 0;
    this.bytes = 0;
    this.said = '';
    this.wake = null;
    this.over = null;
    this.child.stdout.on('data', chunk => {
      this.held.push(chunk);
      this.bytes += chunk.length;
      this.wake?.();
    });
    this.child.stderr.on('data', chunk => { this.said += chunk; });
    this.child.stdin.on('error', () => {});
    const end = error => {
      this.over ??= error;
      this.wake?.();
    };
    this.child.on('error', error => end(new Error(`The program that calls the original's functions didn't run: ${error.message}`)));
    this.child.on('close', () => end(new Error(`The program that calls the original's functions stopped${this.said.trim() ? `: ${this.said.trim()}` : '.'}`)));
  }

  // the next `n` bytes it says, consuming from head chunks with a cursor to avoid repeated Buffer.concat
  async take(n) {
    while (this.bytes < n) {
      if (this.over) throw this.over;
      await new Promise(done => { this.wake = done; });
      this.wake = null;
    }
    this.bytes -= n;
    if (!n) return Buffer.alloc(0);
    const first = this.held[0];
    if (first && first.length - this.offset >= n) {
      const slice = first.subarray(this.offset, this.offset + n);
      this.offset += n;
      if (this.offset === first.length) {
        this.held.shift();
        this.offset = 0;
      }
      return slice;
    }
    const out = Buffer.allocUnsafe(n);
    let pos = 0;
    while (pos < n) {
      const head = this.held[0];
      const avail = head.length - this.offset;
      const takeNow = Math.min(avail, n - pos);
      head.copy(out, pos, this.offset, this.offset + takeNow);
      pos += takeNow;
      this.offset += takeNow;
      if (this.offset === head.length) {
        this.held.shift();
        this.offset = 0;
      }
    }
    return out;
  }

  ask(letter, numbers = [], more = null) {
    const message = Buffer.alloc(1 + 4 * numbers.length);
    message.write(letter, 0, 'latin1');
    numbers.forEach((number, i) => message.writeUInt32LE(number >>> 0, 1 + 4 * i));
    this.child.stdin.write(more ? Buffer.concat([message, more]) : message);
  }

  async play(frames) {
    this.ask('f', [frames]);
    await this.take(4);
  }

  /** Where a call's stack starts, how long the cartridge is, what r4 to r11 hold as a call starts (`kept`) and where
   *  a call goes back to (`back`). */
  async about() {
    this.ask('i');
    const said = await this.take(44);
    return { stack: said.readUInt32LE(0), cartridge: said.readUInt32LE(4), kept: Array.from({ length: 8 }, (_, i) => said.readUInt32LE(8 + 4 * i)), back: said.readUInt32LE(40) };
  }

  /** The hardware's registers as the console has them now, which each call starts from: 1 KB, each halfword at its
   *  distance from 0x04000000. */
  async registers() {
    this.ask('r');
    return Buffer.from(await this.take(REGISTERS));
  }

  /** The console's memory, as an image. */
  async image() {
    this.ask('m');
    return Buffer.from(await this.take(IMAGE));
  }

  async set(image) {
    this.ask('s', [], image);
    await this.take(4);
  }

  /** The stack the calls after this start on: an address, or 0 for the game's own. */
  async top(address) {
    this.ask('t', [address]);
    await this.take(4);
  }

  /** The functions to see start in play, by their addresses. */
  async watch(addresses) {
    this.ask('w', [addresses.length, ...addresses]);
    await this.take(4);
  }

  /** Which starts of those functions a play gives with their memory from now on: a number for each, whose bit n is its
   *  3^n-th start and whose top bit its starts in the play's last frame. The others are given with none, or with
   *  `rest` false not at all. */
  async withMemory(starts, rest = true) {
    this.ask('k', [rest ? 1 : 0, ...starts]);
    await this.take(4);
  }

  /** Plays from power-on, `buttons` the bits held at each frame and `sets` the values written to the work memory as a
   *  frame starts, and gives `each` every start call.c answers: { which, frame, time } and, for one that comes with its
   *  memory, { registers, stack, image }, the image only until `each` comes back. */
  async playFor({ buttons, sets = [] }, each) {
    this.ask('p', [buttons.length, ...buttons, sets.length, ...sets.flatMap(({ frame, address, bytes, value }) => [frame, address, bytes, value])]);
    for (;;) {
      const which = (await this.take(4)).readUInt32LE(0);
      if (which === 0xFFFFFFFF) {
        await this.take(4);
        return;
      }
      const said = await this.take(12), frame = said.readUInt32LE(0), time = said.readUInt32LE(4);
      if (!said.readUInt32LE(8)) {
        each({ which, frame, time });
        continue;
      }
      const head = await this.take(36), rest = Array.from({ length: 9 }, (_, i) => head.readUInt32LE(i * 4));
      each({ which, frame, time, registers: rest.slice(0, 8), stack: rest[8], image: await this.take(IMAGE) });
    }
  }

  /** Takes the last call back, with what was changed for it. */
  async undo() {
    this.ask('u');
    await this.take(4);
  }

  /** One call, as call.c answers it: how it `ended`, what it `gave`, the `hardware` it used, where it `leftFor`, the
   *  values it read, the numbers it loaded, the `pairs` of values it compared, each stretch of the image it changed,
   *  and, of the `span` bytes the function is long, each instruction that `ran`, with the ways it went on. `spare` is
   *  what the registers no argument fills hold, 0 unless given. */
  async call({ address, span = 0, args, changes, limit, spare = [], unaligned = false, gives = 0, takes = 4, beneath = null }) {
    // a comparison of the function's own asked about, for those made in the call before it (call.c, #2185)
    const asked = beneath ? `${beneath.pc}:${beneath.nth}` : '';
    if (asked !== (this.asked ?? '')) {
      this.ask('b', beneath ? [beneath.pc, beneath.nth] : [0, 0]);
      await this.take(4);
      this.asked = asked;
    }
    // a hand-written routine gives back in the register its twin's comment names (#1710)
    if (gives !== (this.gives ?? 0)) {
      this.ask('g', [gives]);
      await this.take(4);
      this.gives = gives;
    }
    // a twin that says it follows reads and writes where no halfword or word starts has those calls compared
    if (Boolean(unaligned) !== Boolean(this.unaligned)) {
      this.ask('a', [unaligned ? 1 : 0]);
      await this.take(4);
      this.unaligned = Boolean(unaligned);
    }
    // a hand-written routine that takes r4 and up has them set as the call starts, and nothing on the stack (#1728)
    const high = takes > 4 ? args.slice(4, takes).map(value => value ?? 0) : [];
    if (high.length || this.high) {
      this.ask('h', [high.length, ...high]);
      await this.take(4);
      this.high = high.length > 0;
    }
    const registers = [0, 1, 2, 3].map(i => args[i] ?? spare[i] ?? 0), onStack = takes > 4 ? [] : args.slice(4);
    this.ask('c', [address, span, ...registers, limit, onStack.length, ...onStack, changes.length, ...changes.flat()]);
    const head = await this.take(40);
    const [ended, gave, steps, hardware, leftFor, readCount, numberCount, pairCount, runCount, tableCount] = Array.from({ length: 10 }, (_, i) => head.readUInt32LE(i * 4));
    const lists = await this.take(readCount * 8 + numberCount * 4 + pairCount * 8 + tableCount * 8);
    const reads = Array.from({ length: readCount }, (_, i) => [lists.readUInt32LE(i * 8), lists.readUInt32LE(i * 8 + 4)]);
    const numbers = Array.from({ length: numberCount }, (_, i) => lists.readUInt32LE(readCount * 8 + i * 4));
    const pairs = Array.from({ length: pairCount }, (_, i) => [lists.readUInt32LE(readCount * 8 + numberCount * 4 + i * 8), lists.readUInt32LE(readCount * 8 + numberCount * 4 + i * 8 + 4)]);
    // and what it read of the cartridge, besides its code's own constants
    const tableReads = Array.from({ length: tableCount }, (_, i) => [0, 4].map(half => lists.readUInt32LE(readCount * 8 + numberCount * 4 + pairCount * 8 + i * 8 + half)));
    const runs = [];
    for (let i = 0; i < runCount; i++) {
      const run = await this.take(8);
      const where = run.readUInt32LE(0), length = run.readUInt32LE(4);
      runs.push({ at: where, bytes: Buffer.from(await this.take(length)) });
    }
    // each of the function's own instructions that ran, with the ways it went on (call.c)
    const ranCount = (await this.take(4)).readUInt32LE(0), list = await this.take(ranCount * 8);
    const ran = Array.from({ length: ranCount }, (_, i) => [list.readUInt32LE(i * 8), list.readUInt32LE(i * 8 + 4)]);
    // each comparison of the function's own, with where its two values came from (call.c), to aim later calls with
    const aimCount = (await this.take(4)).readUInt32LE(0), kept = await this.take(aimCount * AIM_BYTES);
    const comparesIn = (kept, count) => {
      const origin = at => {
        const head = kept.readUInt32LE(at);
        return {
          kind: head & 0xFF, bytes: head >>> 8 & 0xFF, where: kept.readUInt32LE(at + 4),
          steps: Array.from({ length: head >>> 16 }, (_, i) => [kept.readUInt32LE(at + 8 + i * 8), kept.readUInt32LE(at + 12 + i * 8)]),
        };
      };
      return Array.from({ length: count }, (_, i) => ({
        pc: kept.readUInt32LE(i * AIM_BYTES), test: (kept.readUInt32LE(i * AIM_BYTES + 4) & 0xFF) === 1, answered: (kept.readUInt32LE(i * AIM_BYTES + 4) >>> 8 & 0xFF) === 1,
        // which time in the call it was made there, as a loop makes it once each time round (#2399), and 0 for one of a
        // function it called
        nth: kept.readUInt32LE(i * AIM_BYTES + 4) >>> 16,
        a: kept.readUInt32LE(i * AIM_BYTES + 8), b: kept.readUInt32LE(i * AIM_BYTES + 12),
        from: [origin(i * AIM_BYTES + 16), origin(i * AIM_BYTES + 16 + ORIGIN_BYTES)],
        when: kept.readUInt32LE(i * AIM_BYTES + 16 + 2 * ORIGIN_BYTES),
        also: [origin(i * AIM_BYTES + 20 + 2 * ORIGIN_BYTES), origin(i * AIM_BYTES + 20 + 3 * ORIGIN_BYTES)],
      }));
    };
    const compares = comparesIn(kept, aimCount);
    // each store of the function's own whose address came from somewhere, to aim a call through (call.c, #2170)
    const storeCount = (await this.take(4)).readUInt32LE(0), noted = await this.take(storeCount * STORE_BYTES);
    const stores = Array.from({ length: storeCount }, (_, i) => {
      const at = i * STORE_BYTES, head = noted.readUInt32LE(at + 16);
      return {
        pc: noted.readUInt32LE(at), address: noted.readUInt32LE(at + 4), bytes: noted.readUInt32LE(at + 8), when: noted.readUInt32LE(at + 12),
        from: {
          kind: head & 0xFF, bytes: head >>> 8 & 0xFF, where: noted.readUInt32LE(at + 20),
          steps: Array.from({ length: head >>> 16 }, (_, s) => [noted.readUInt32LE(at + 24 + s * 8), noted.readUInt32LE(at + 28 + s * 8)]),
        },
      };
    });
    // each place it read through an address that came from somewhere, for a struct to move with a moved store (#2170)
    const loadCount = (await this.take(4)).readUInt32LE(0), through = await this.take(loadCount * LOAD_BYTES);
    const loads = Array.from({ length: loadCount }, (_, i) => {
      const at = i * LOAD_BYTES, head = through.readUInt32LE(at + 8);
      return { address: through.readUInt32LE(at), bytes: through.readUInt32LE(at + 4), from: { kind: head & 0xFF, bytes: head >>> 8 & 0xFF, where: through.readUInt32LE(at + 12) } };
    });
    // the comparison asked about, when the call made it, and those made in the last call of the function's own before it
    let below = null;
    if ((await this.take(4)).readUInt32LE(0) === 1) {
      const said = await this.take(16), count = said.readUInt32LE(12);
      below = { test: said.readUInt32LE(0) === 1, a: said.readUInt32LE(4), b: said.readUInt32LE(8), compares: comparesIn(await this.take(count * AIM_BYTES), count) };
      // and what that call was given in r0 to r3, with where each came from
      const given = await this.take(4 * (4 + ORIGIN_BYTES));
      below.given = Array.from({ length: 4 }, (_, i) => {
        const at = i * (4 + ORIGIN_BYTES), head = given.readUInt32LE(at + 4);
        return {
          value: given.readUInt32LE(at),
          from: {
            kind: head & 0xFF, bytes: head >>> 8 & 0xFF, where: given.readUInt32LE(at + 8),
            steps: Array.from({ length: head >>> 16 }, (_, s) => [given.readUInt32LE(at + 12 + s * 8), given.readUInt32LE(at + 16 + s * 8)]),
          },
        };
      });
    }
    // whether it read what the link port received (call.c)
    const link = (await this.take(4)).readUInt32LE(0) === 1;
    return { ended, gave, steps, hardware, link, leftFor, reads, tableReads, numbers, pairs, runs, ran, compares, stores, loads, beneath: below };
  }

  close() {
    this.over ??= new Error('The program that calls the original\'s functions was closed.');
    this.child.stdin.end();
    this.child.kill();
  }
}

/** Starts the program that calls the original's functions, with the contributor's copy, at power-on. */
export const openCaller = copy => new Original(copy);

/** Starts the original from the contributor's copy and plays it `frames` frames from power-on. Answers what calls it
 *  and the memory it had then, which every file's check starts from. */
export async function openOriginal(copy, frames) {
  const original = new Original(copy);
  await original.play(frames);
  return { original, start: await original.image(), ...(await original.about()) };
}

// ---------------------------------------------------------------------------------------------------------------
// The twins: a thread that runs the module (twin-worker.mjs), stopped and started again when a twin doesn't come back.

class Twins {
  constructor({ module, copy, seconds, registers = null, stacked = false }) {
    const shared = typeof SharedArrayBuffer === 'function' ? new SharedArrayBuffer(IMAGE) : null;
    Object.assign(this, {
      module, copy, seconds, registers, stacked, worker: null, waiting: null,
      shared,
      sharedBytes: shared ? new Uint8Array(shared) : null,
      sharedBuf: shared ? Buffer.from(shared, 0, IMAGE) : null,
    });
  }

  async start(image) {
    this.stop();
    this.worker = new Worker(WORKER, {
      workerData: { module: this.module, copy: this.copy, noCode: NO_CODE, registers: this.registers, stacked: this.stacked, shared: this.shared },
    });
    this.worker.on('message', message => this.waiting?.(message));
    this.worker.on('error', error => this.waiting?.({ broken: String(error.message ?? error) }));
    const ready = await new Promise(done => { this.waiting = done; });
    if (ready.broken) throw new Error(`The twins' module didn't start: ${ready.broken}`);
    await this.set(image);
  }

  async said(message, seconds = 0) {
    let timer;
    const answer = await new Promise(done => {
      this.waiting = done;
      if (seconds) timer = setTimeout(() => done({ never: true }), seconds * 1000);
      this.worker.postMessage(message);
    });
    clearTimeout(timer);
    this.waiting = null;
    if (answer.broken) throw new Error(`The twins' module stopped: ${answer.broken}`);
    return answer;
  }

  set(image) {
    if (this.sharedBytes) {
      this.sharedBytes.set(image);
      return this.said({ setShared: true });
    }
    return this.said({ set: image });
  }

  /** One call of a twin: { gave, image }, { stopped, unbuilt } or { never: true }, after which the thread has gone
   *  and `start` makes another. */
  async call(name, args, changes, sp = 0, begins = null, stackTop = 0, stackArgs = null) {
    const answer = await this.said({ call: name, args, changes, sp, begins, stackTop, stackArgs }, this.seconds);
    if (answer.never) {
      this.stop();
      return answer;
    }
    if (this.sharedBuf && answer.gave !== undefined && !answer.image) {
      return { gave: answer.gave, image: this.sharedBuf };
    }
    return answer;
  }

  stop() {
    this.worker?.terminate();
    this.worker = null;
  }
}

// ---------------------------------------------------------------------------------------------------------------
// Building the twins.

// a folder's C, as the folders of names and bytes the compiler is given: every folder under it, or only its own files
function treeOf(folder, deep = true) {
  const files = {};
  for (const entry of readdirSync(folder, { withFileTypes: true })) {
    if (entry.isDirectory()) {
      if (deep && !entry.name.startsWith('.') && entry.name !== 'node_modules' && entry.name !== 'proof') files[entry.name] = treeOf(join(folder, entry.name));
    // and a kit's tables, which its C takes in whole with #embed, as the PlayStation Portable's vector unit's
    } else if (/\.(c|h|inc|dat)$/.test(entry.name)) files[entry.name] = readFileSync(join(folder, entry.name));
  }
  return files;
}

// one run of the compiler: { made }, the file it was asked for, or { error }, what it said
async function compile(args, files, out) {
  const { runClang } = await loadClang();
  let said = '', built;
  const stderr = bytes => { if (bytes) said += Buffer.from(bytes).toString('utf8'); };
  try {
    built = await runClang(['clang', ...args, '-o', out], files, { stdout: stderr, stderr });
  } catch (error) {
    return { error: (said.trim() || String(error.message ?? error).trim()).replace(/In file included from __twin_unit\d+\.c:1:\n/g, '') };
  }
  return built?.[out] ? { made: built[out], said } : { error: said.trim() || 'the compiler wrote nothing.' };
}

// How each function of a file of C keeps its stack, by the compiler's own word as it builds it (#3052): [name, slots],
// each slot [how far down from where sp was, how many bytes], or null for one that takes as much as it finds it needs.
const LAYOUT_ASK = '-Rpass-analysis=stack-frame-layout';
function layoutsIn(said) {
  return said.split(/^Function: /m).slice(1).map(each => {
    const slots = [...each.matchAll(/^Offset: \[SP([+-]\d+)[^\]]*\], Type: (\w+), Align: \d+, Size: (.+?)(?: \[-R.*)?$/gm)].map(([, at, type, bytes]) => ({ down: -Number(at), bytes: Number(bytes), type }));
    return [/^\S+/.exec(each)[0], slots.some(({ type, bytes }) => type === 'VariableSized' || !Number.isInteger(bytes)) ? null : slots.map(({ down, bytes }) => [down, bytes])];
  });
}

// Each console's kit, built once for every check this program makes: its folders as the compiler is given them, how
// they're named to it, each of its sources built by itself, and every name those define.
const kits = new Map();
function kitBuilt(id) {
  if (!kits.has(id)) {
    kits.set(id, (async () => {
      const kit = cKit(id), flags = flagsFor(kit);
      const tree = Object.fromEntries(kit.folders.map((folder, i) => [String(i), treeOf(folder, false)]));
      // a folder the kit's own files include from by its path, as the PlayStation's psx_gpu/, inside its folder
      for (const inside of kit.trees ?? []) {
        const i = kit.folders.findIndex(folder => !relative(folder, dirname(inside)));
        if (i >= 0) tree[String(i)][basename(inside)] = treeOf(inside);
      }
      const includes = kit.folders.flatMap((_, i) => ['-I', `${KIT}/${i}`]);
      const objects = {}, defines = new Set();
      for (const source of kit.sources) {
        const name = `${KIT}_${Object.keys(objects).length}.o`;
        // each kept from one run of the check to the next, as a game's build keeps it (../lib/c.mjs)
        const ask = [...flags, ...includes, '-c', `${KIT}/${kit.folders.findIndex(folder => !relative(folder, dirname(source)))}/${basename(source)}`];
        const built = await keptObject({ [KIT]: tree }, ask, () => compile(ask, { [KIT]: tree }, name));
        if (built.error) throw new Error(`The kit didn't build for the function check:\n${built.error}`);
        objects[name] = built.made;
        for (const defined of namesOf(built.made).defines) defines.add(defined);
      }
      return { flags, tree, includes, objects, defines };
    })());
  }
  return kits.get(id);
}

// how many bits a type written with one of C's own names or the usual short ones holds, and whether it has a sign:
// anything else, a pointer among them, is a whole word
function typeOf(text) {
  const type = text.replace(/\b(const|volatile|register|static|inline|extern)\b/g, ' ').replace(/\s+/g, ' ').trim();
  if (type.includes('*') || type.includes('[') || type.includes('(')) return { bits: 32, signed: false, pointer: true };
  if (/^(u8|bool8|uint8_t|unsigned char|char)\b/.test(type)) return { bits: 8, signed: false };
  if (/^(s8|int8_t|signed char)\b/.test(type)) return { bits: 8, signed: true };
  if (/^(u16|uint16_t|unsigned short( int)?)\b/.test(type)) return { bits: 16, signed: false };
  if (/^(s16|int16_t|(signed )?short( int)?)\b/.test(type)) return { bits: 16, signed: true };
  return { bits: 32, signed: false, pointer: !/^(u32|s32|bool32|uint32_t|int32_t|int|long|unsigned|signed|(un)?signed (int|long))\b/.test(type) };
}

/** What a function of a file of C takes and gives back, { params: [{ bits, signed, pointer }], returns: the same or
 *  null for nothing }, or null when the file has no function of that name. */
export function signatureOf(text, name) {
  // with every comment blanked, so nothing in one reads as code
  const code = text.replace(/\/\*[^]*?\*\/|\/\/[^\n]*/g, comment => comment.replace(/[^\n]/g, ' '));
  const found = new RegExp(`(?:^|[;}\\n])([^;{}()=#]*)\\b${name}\\s*\\(((?:[^(){};]|\\([^(){};]*\\))*)\\)\\s*\\{`).exec(code);
  if (!found) return null;
  const params = [];
  let depth = 0, each = '';
  for (const c of `${found[2]},`) {
    if (c === ',' && !depth) {
      if (each.trim() && each.trim() !== 'void') params.push(typeOf(each.trim().replace(/\b[A-Za-z_]\w*\s*$/, m => (/^(char|short|int|long|unsigned|signed|void)\s*$/.test(m) ? m : ''))));
      each = '';
      continue;
    }
    if (c === '(') depth++;
    if (c === ')') depth--;
    each += c;
  }
  const gives = found[1].replace(/\b(static|inline|extern)\b/g, ' ').trim();
  return { params, returns: /^void$/.test(gives) ? null : typeOf(gives) };
}

// Where a module's own values and stack go, how much memory it has, and how the original keeps a function's address,
// on the Game Boy Advance: above everything the console has, as much as the linker says, and odd for Thumb code.
const GBA_LAYOUT = { base: OWN_BASE, memory: null, code: address => address | 1 };

/**
 * A version's C, ready to be built for the check a file at a time, each file once however many checks link it.
 *   root: the folder the C is in, and includes: the folders it includes from, besides the kit's
 *   files: every .c file of the version, where what a file names and doesn't define is looked for
 *   console: whose kit it's built on, and whose names its comments use
 *   layout: { base, memory, code, own }, where the module's own values start, how many bytes of memory it has, or null
 *     for as many as the linker says, how the original keeps a function's address: another console's (../ps1/twin.mjs),
 *     and the address below which a function's address is the module's own, 0x02000000 unless said
 *   signature(text, name): what a twin takes and gives, as signatureOf says it, and wrap(call): the line of C that
 *     calls it from the check, for a console whose calls carry more than whole words (../ps2/twin.mjs), given the
 *     twin as twinsIn finds it, its call's name, and the file as the compiler sees it, for a #line, or whose twins are
 *     a contract's call (../snes/twin.mjs)
 *   shifts: how far the labels' release is from the copy (portmap.mjs)
 *   placed(twin): where this build has a twin, for one whose twins aren't all in one memory: a PlayStation 2 module's
 *     or a vector unit's, named by its key, has its address only in a build of its own program (../ps2/twin.mjs)
 *   kitNames: more of the kit's names for the check to call, beside those every console's has, and more: C of the
 *     check's own to build beside the twins, as what keeps the packets a PlayStation 2 vector unit's program sends
 *   givenOf(file): for a file of a shared library the version takes, where the copy has each of its twins, as
 *     twinsIn takes it, or null (../lib/twins.mjs)
 *   stacked: for a version built with the console's stack, the copy of each file its build takes, with the stack's
 *     calls in (../lib/c.mjs stackedCopies), built in the file's place, so a twin keeps its locals and its pushes where
 *     the console does, or null
 *   called: whether whoever runs the module answers its calls through a pointer, those to an address nothing built is the
 *     twin of, through a function the module takes from outside, __twin_called(address, type) (../ps2/twin-worker.mjs)
 *   bytes: whether a byte the C writes through a pointer it followed lands in the palette, the video memory and the
 *     sprites' list as the console lands it there (twin-bytes.mjs), as on the Game Boy Advance unless said
 * Answers { unit(file), link({ file, only, addressOf }), stacked }, and what link answers has `twins`, the addresses of
 * the twins in the module, and layouts(), how each of the module's functions keeps its stack, as its number and its
 * slots (layoutsIn).
 */
// Flatten a virtual compiler tree into a Map<path, Buffer> and rebuild a minimal subset for a unit's reached includes.
function flattenUnitTree(tree, prefix = '', out = new Map()) {
  for (const [name, value] of Object.entries(tree)) {
    const at = prefix ? `${prefix}/${name}` : name;
    if (Buffer.isBuffer(value)) out.set(at, value);
    else if (value && typeof value === 'object') flattenUnitTree(value, at, out);
  }
  return out;
}

function subsetUnitTree(paths, flat) {
  const tree = {};
  for (const path of paths) {
    const parts = path.split('/');
    let place = tree;
    for (let i = 0; i < parts.length - 1; i++) place = place[parts[i]] ??= {};
    place[parts.at(-1)] = flat.get(path);
  }
  return tree;
}

export function openBuild({ root, includes = [root], files = [], definedIn = null, restWordsOf = null, macroDefFiles = null, console: id = 'gba', shifts = [], givenOf = () => null, layout = GBA_LAYOUT, signature: signatureFor = signatureOf, wrap = null, placed: placedAt = twin => twin.address, kitNames = [], more = '', stacked = null, called = false, bytes = id === 'gba' }) {
  const inRoot = path => relative(root, path).split(sep).join('/') || '.';
  const inside = folder => !inRoot(folder).startsWith('..') && !isAbsolute(inRoot(folder));
  const source = treeOf(root), elsewhere = {}, placed = new Map();
  // a folder outside the version's, as the compiler sees it: a shared library's, or one it includes from
  const elsewhereOf = folder => {
    if (!placed.has(folder)) {
      const n = Object.keys(elsewhere).length;
      elsewhere[n] = treeOf(folder, false);
      placed.set(folder, `${ELSEWHERE}/${n}`);
    }
    return placed.get(folder);
  };
  // a stacked copy is built away from its file, so it includes from the file's own folder too. Copies made as they're
  // asked for aren't known yet, so then it's every file's folder, a shared library's too, before the first file's tree
  const isLazyStack = Boolean(stacked && typeof stacked.ensure === 'function');
  const given = [...new Set([...includes, ...(stacked ? (isLazyStack ? files : [...stacked.keys()]).map(dirname) : [])])].map(folder => (inside(folder) ? inRoot(folder) : elsewhereOf(folder)));
  const placeOf = file => (inside(dirname(file)) ? inRoot(file) : `${elsewhereOf(dirname(file))}/${basename(file)}`);
  const units = new Map();
  let everyOther = null;
  let baseFlatCache = null;
  const noDefiner = new Set();

  // One file, built by itself: the file, then a function for each of its twins the check can call, which takes and
  // gives whole words and leaves the compiler to make of them what the twin takes, and what finds the file's twins by
  // their addresses. Answers { file, n, twins, calls, unknown } with { object, names } or { error }.
  const unit = file => {
    if (!units.has(file)) {
      // Deterministic unit tag independent of file visit order so compiled .o objects cache on disk across runs.
      const n = createHash('sha1').update(placeOf(file)).digest('hex').slice(0, 8);
      units.set(file, (async () => {
        const kit = await kitBuilt(id);
        const stackedPath = isLazyStack ? await stacked.ensure(file) : (stacked?.get(file) ?? file);
        const text = readFileSync(file, 'utf8');
        const twins = twinsIn(text, givenOf(file) ? [] : shifts, givenOf(file), id).map(twin => ({ ...twin, address: placedAt(twin) })), calls = [], unknown = [];
        for (const twin of twins) {
          if (twin.address === null) continue;
          // a hand-written routine's twin that says how it takes and gives in registers is called with the four of
          // them, and gives back what its comment's C works out from them (#1710)
          if (twin.registers && !wrap) {
            calls.push({ ...twin, params: Array.from({ length: twin.registers.takes }, () => ({ bits: 32, signed: false, pointer: true })), returns: twin.registers.gives === null ? null : { bits: 32, signed: false }, call: `${CALL}${n}_${twin.name}` });
            continue;
          }
          const signature = signatureFor(text, twin.name);
          if (signature) calls.push({ ...twin, ...signature, call: `${CALL}${n}_${twin.name}` });
          else unknown.push(twin.name);
        }
        const cases = [];
        for (const { name, address } of twins) if (address !== null && !cases.some(([other]) => other === address)) cases.push([address, name]);
        const name = `__twin_unit${n}.c`;
        let unitAsk = null;
        const build = async () => {
          const lines = [`#include "${placeOf(stackedPath)}"`];
          // each named for its file too, as two files can each have a function of their own with one name
          for (const each of calls) {
            const { name: twin, params, returns, call, registers } = each;
            if (registers && !wrap) {
              // the registers it takes, r0 to r3 or more, and what its C gives back, or nothing (#1728)
              const names = Array.from({ length: registers.takes }, (_, i) => `r${i}`);
              const body = registers.gives === null ? `${registers.expression}; return 0;` : `return (unsigned)(${registers.expression});`;
              lines.push(`unsigned ${call}(${names.map(r => `unsigned ${r}`).join(', ')}) { ${names.map(r => `(void)${r};`).join(' ')} ${body} }`);
              continue;
            }
            if (wrap) {
              lines.push(wrap({ ...each, name: twin, params, returns, call, file: placeOf(file) }));
              continue;
            }
            const taken = params.map((_, i) => `unsigned a${i}`).join(', ') || 'void', passed = params.map((_, i) => `a${i}`).join(', ');
            lines.push(returns ? `unsigned ${call}(${taken}) { return (unsigned)${twin}(${passed}); }` : `unsigned ${call}(${taken}) { ${twin}(${passed}); return 0; }`);
          }
          // left as it's written: made faster, it becomes a list of the functions kept as data, which would be filled in
          // with the original's addresses like any other
          lines.push(`__attribute__((optnone, noinline)) void *${CODE}_${n}(unsigned address) {`, '  switch (address) {', ...cases.map(([address, twin]) => `  case 0x${hex(address)}u: return (void *)${twin};`), '  }', '  return 0;', '}');
          const unitIncludes = [...given];
          const stackedDir = dirname(stackedPath);
          if (isLazyStack && !inside(stackedDir)) {
            const mapped = elsewhereOf(stackedDir);
            if (!unitIncludes.includes(mapped)) unitIncludes.push(mapped);
          }
          const ask = [...kit.flags, ...unitIncludes.flatMap(folder => ['-I', folder]), ...kit.includes], made = `__twin_unit${n}.o`;
          const wrapperBuf = Buffer.from(`${lines.join('\n')}\n`);
          baseFlatCache ??= flattenUnitTree({ ...source, [KIT]: kit.tree, [ELSEWHERE]: elsewhere });
          if (isLazyStack && stackedPath !== file) {
            const relStacked = placeOf(stackedPath);
            if (existsSync(stackedPath)) baseFlatCache.set(relStacked, readFileSync(stackedPath));
          }
          const flat = new Map(baseFlatCache);
          flat.set(name, wrapperBuf);
          const reached = reachedFrom(name, flat);
          const tree = subsetUnitTree(reached, flat);
          const keyFlat = scopeTwinsInTree(reached, flat);
          const keyTree = keyFlat === flat ? tree : subsetUnitTree(reached, keyFlat);
          unitAsk = { includes: unitIncludes, tree, keyTree };
          const cacheAsk = [...ask, bytes ? '--twin-bytes-v1' : '--twin-plain-v1', '-c', name];
          return keptObject(tree, cacheAsk, async () => {
            if (!bytes) return compile([...ask, '-c', name], tree, made);
            // to LLVM's IR unoptimised, every read and write through a pointer kept as written (asWritten), then made faster,
            // its bytes written through a pointer made calls, and from there to the object, with nothing made faster again
            const raw = `__twin_unit${n}.ll`, written = await compile([...ask, '-O0', '-Xclang', '-disable-O0-optnone', '-S', '-emit-llvm', name], tree, raw);
            if (written.error) return written;
            const ir = `__twin_unit${n}.opt.ll`, faster = await compile([...WASM_FLAGS, '-O2', '-fwrapv', '-w', '-S', '-emit-llvm', raw], { [raw]: Buffer.from(asWritten(Buffer.from(written.made).toString('utf8'))) }, ir);
            if (faster.error) return faster;
            return compile([...WASM_FLAGS, '-O2', '-Xclang', '-disable-llvm-passes', '-w', '-c', ir], { [ir]: Buffer.from(byteStores(Buffer.from(faster.made).toString('utf8')).ir) }, made);
          }, keyTree);
        };
        // the same build again, for what the compiler says of its functions' stacks
        const layouts = async () => {
          const ask = [...kit.flags, ...unitAsk.includes.flatMap(folder => ['-I', folder]), ...kit.includes, LAYOUT_ASK, '-c', name];
          const kept = await keptObject(unitAsk.tree, ask, async () => {
            const { error, said } = await compile(ask, unitAsk.tree, `__twin_unit${n}.o`);
            return error ? { error } : { made: Buffer.from(JSON.stringify(layoutsIn(said))) };
          }, unitAsk.keyTree);
          return kept.error ? [] : JSON.parse(Buffer.from(kept.made).toString('utf8'));
        };
        let built = await build();
        // A twin that takes or gives something whole words can't be made into, a struct as it is, can't be called from
        // here: the compiler says so of the line that calls it, and the file is built again without those calls.
        const refused = new Set([...(built.error ?? '').matchAll(new RegExp(`^${name.replace('.', '\\.')}:(\\d+):\\d+: error`, 'gm'))].map(found => calls[found[1] - 2]).filter(Boolean));
        if (refused.size) {
          for (const call of refused) unknown.push(call.name);
          calls.splice(0, calls.length, ...calls.filter(call => !refused.has(call)));
          built = await build();
        }
        return { file, n, twins, calls, unknown, layouts, ...(built.error ? { error: built.error } : { object: built.made, names: namesOf(built.made) }) };
      })());
    }
    return units.get(file);
  };

  // which file of the version defines each name, from every file that builds: found once, only if lexical lookup misses
  const definers = () => {
    everyOther ??= (async () => {
      const by = new Map();
      for (const file of files) {
        const other = await unit(file);
        for (const name of other.names?.defines ?? []) if (!by.has(name)) by.set(name, other);
      }
      return by;
    })();
    return everyOther;
  };

  /**
   * The module for one file's check: the file, the files that define what it names, and those that define what they
   * name, on the kit, with the console's addresses. `only` is the address of the one function to call, or null for
   * every twin of the file, and addressOf(name) where the console keeps a value, or null.
   * Answers { error }, what the compiler said, or { unit, module, missing, imports }, as placeAddresses gives them.
   */
  const link = async ({ file, only = null, addressOf }) => {
    const first = await unit(file);
    if (first.error) return { error: first.error };
    const kit = await kitBuilt(id);
    const linked = [first], defined = new Set(first.names.defines);
    // a value the console has an address for is the console's; anything else is looked for in the version's files
    const wanted = names => [...names.functions, ...names.values.filter(name => addressOf(name) === null)];
    // The files those names can come from, and theirs in turn, all asked for as soon as they're known, so their copies
    // are made at the same time (#2666). The walk after it takes each when it comes to it, so which files the module is
    // made of, and in what order, is as it was.
    const asked = new Set();
    const askAhead = names => {
      for (const name of names) {
        const hinted = asked.has(name) || kit.defines.has(name) ? null : definedIn?.get(name);
        asked.add(name);
        if (!hinted) continue;
        const [file] = typeof hinted === 'string' ? [hinted] : hinted;
        unit(file).then(({ names: its }) => { if (its) askAhead(wanted(its)); }).catch(() => {});
      }
    };
    askAhead(wanted(first.names));
    const queue = wanted(first.names);
    while (queue.length) {
      const name = queue.pop();
      if (defined.has(name) || kit.defines.has(name)) continue;
      // Fast path: compile only the specific file(s) that lexically define `name` instead of compiling every file in the game.
      let other = null;
      const hinted = definedIn?.get(name);
      if (hinted) {
        const candidates = typeof hinted === 'string' ? [hinted] : hinted;
        for (const f of candidates) {
          const cand = await unit(f);
          if (cand.names?.defines?.has(name)) { other = cand; break; }
        }
      }
      if (!other && definedIn) {
        if (!noDefiner.has(name)) {
          for (const f of files) {
            if (!macroDefFiles?.has(f) && !restWordsOf?.get(f)?.has(name)) continue;
            const cand = await unit(f);
            if (cand.names?.defines?.has(name)) { other = cand; break; }
          }
          if (!other) noDefiner.add(name);
        }
      } else if (!other) {
        other = (await definers()).get(name);
      }
      if (!other || linked.includes(other)) continue;
      linked.push(other);
      for (const each of other.names.defines) defined.add(each);
      queue.push(...wanted(other.names));
    }
    const addresses = new Map();
    for (const each of linked) for (const { name, address } of each.twins) if (address !== null && !addresses.has(name)) addresses.set(name, address);
    const code = [
      ...linked.map(each => `void *${CODE}_${each.n}(unsigned address);`),
      `void *${NO_CODE}(unsigned address);`,
      `void *${CODE}(unsigned address) {`,
      '  void *twin;',
      // a function of the module's own, with no address in the original, is kept as the module numbers it
      `  if (address < 0x${(layout.own ?? 0x02000000).toString(16).toUpperCase()}u) return (void *)address;`,
      '  address &= ~1u;',
      ...linked.map(each => `  if ((twin = ${CODE}_${each.n}(address))) return twin;`),
      `  return ${NO_CODE}(address);`,
      '}',
      // with `called`, whoever runs the module is asked first of each call through a pointer, with its address and its
      // type, and answers a number of the table's, or none to go on as above (#3032)
      ...(called ? [`unsigned ${CALLED}(unsigned address, unsigned type);`, `void *${CODE_AS}(unsigned address, unsigned type) {`,
        `  unsigned number = ${CALLED}(address, type);`, `  return number == 0xFFFFFFFFu ? ${CODE}(address) : (void *)number;`, '}'] : []),
      // for C that names a twin by its address itself, with the build's twins.h, when the file with its table isn't here
      `__attribute__((weak)) void *kit_twin(unsigned address) { return ${called ? '(void *)address' : `${CODE}(address)`}; }`, more, bytes ? STORE8_C : '', '',
    ].join('\n');
    const calls = first.calls.filter(call => matchesOnly(only, call.address));
    const objects = Object.fromEntries(linked.map(each => [`__twin_unit${each.n}.o`, each.object]));
    const built = await compile([...kit.flags, '-Wl,--no-entry', '-Wl,--allow-undefined', '-Wl,--emit-relocs', `-Wl,--global-base=${layout.base}`, '-Wl,-z,stack-size=1048576',
      ...(layout.memory ? [`-Wl,--initial-memory=${layout.memory}`] : []),
      ...(called ? ['-Wl,--export-table', '-Wl,--growable-table'] : []),
      ...[CODE, ...(called ? [CODE_AS] : []), '__stack_pointer', ...calls.map(({ call }) => call)].map(name => `-Wl,--export=${name}`), ...[...KIT_NAMES, ...kitNames].map(name => `-Wl,--export-if-defined=${name}`),
      '__twin_code.c', ...Object.keys(objects), ...Object.keys(kit.objects)], { '__twin_code.c': Buffer.from(code), ...objects, ...kit.objects }, 'twins.wasm');
    if (built.error) return { error: built.error };
    // a function's address as the original keeps it, odd for Thumb on the Game Boy Advance
    const codeOf = name => (addresses.has(name) ? layout.code(addresses.get(name)) : null);
    const reachHashes = new Map(calls.map(c => [c.call, wasmReachableHash(built.made, c.call, { addressOf, codeOf, indirectRoot: CODE })]));
    return {
      unit: first, calls, reachHashes, twins: [...addresses.values()],
      // two files' own functions of one name that keep their stacks otherwise can't be told apart
      layouts: async () => {
        const all = new Map();
        for (const [name, slots] of (await Promise.all(linked.map(each => each.layouts()))).flat()) {
          all.set(name, all.has(name) && JSON.stringify(all.get(name)) !== JSON.stringify(slots) ? null : slots);
        }
        return [...functionNames(built.made)].flatMap(([number, name]) => (all.has(name) ? [[number, all.get(name)]] : []));
      },
      ...placeAddresses({
        module: built.made, addressOf, translate: called ? CODE_AS : CODE, typed: called, own: name => name.startsWith(CODE),
        codeOf,
      }),
    };
  };
  return { unit, link, stacked: stacked !== null };
}

// ---------------------------------------------------------------------------------------------------------------
// The calls.

// the numbers that sit at the edges of what a value can hold
const EDGES = [0, 1, 2, 3, 4, 7, 8, 0xF, 0x10, 0x7F, 0x80, 0xFF, 0x100, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF];
const KEPT = 512;

// What makes up arguments and values, the same from the same seed.
function chooser(seed) {
  let state = seed >>> 0;
  const below = n => {
    state = state + 0x6D2B79F5 >>> 0;
    let t = state;
    t = Math.imul(t ^ t >>> 15, t | 1);
    t ^= t + Math.imul(t ^ t >>> 7, t | 61);
    return ((t ^ t >>> 14) >>> 0) % n;
  };
  const from = list => list[below(list.length)];
  // numbers the original compared with or loaded, and addresses of things in the console's memory
  const met = [], known = new Set(), places = [], given = [];
  const keep = (list, value) => {
    if (list.length < KEPT) list.push(value);
    else list[below(KEPT)] = value;
  };
  const number = () => {
    const kind = below(100);
    let value;
    if (kind < 45 && met.length) value = from(met);
    else if (kind < 70) value = below(17);
    else if (kind < 82) value = from(EDGES);
    else value = (below(0x10000) * 0x10000 + below(0x10000)) >>> below(32);
    // never an address of the hardware's registers, which a twin reaches through the kit and not as memory
    return value >>> 24 === 4 ? value & 0xFFFFFF : value >>> 0;
  };
  return {
    below, from, number,
    /** A number the original met, worth giving back to it, with the ones beside it. */
    meet(value) {
      for (const near of [value, value + 1, value - 1]) {
        const v = near >>> 0;
        if (known.has(v) || known.size > 8 * KEPT) continue;
        known.add(v);
        keep(met, v);
      }
    },
    /** An address in the console's memory that something is at. */
    place(address) {
      if (inImage(address) >= 0 && !places.includes(address)) keep(places, address);
    },
    /** What a function gave back, when it's an address in the console's memory: the thing another function is for. */
    gave(address) {
      if (inImage(address) >= 0 && !given.includes(address)) keep(given, address);
    },
    /** A value for something of that type. */
    value(type, code) {
      let value = number();
      if (type.pointer || type.bits === 32) {
        const kind = below(100);
        if (type.pointer && kind < 35 && given.length) value = from(given);
        else if (type.pointer && kind < 55 && places.length) value = from(places);
        else if (kind < (type.pointer ? 70 : 8) && code.length) value = from(code);
        else if (kind < 12 && places.length) value = from(places);
        else if (kind < 16 && given.length) value = from(given);
      }
      if (type.bits === 32) return value >>> 0;
      value &= type.bits === 8 ? 0xFF : 0xFFFF;
      return (type.signed && value >> (type.bits - 1) ? value - (1 << type.bits) : value) >>> 0;
    },
  };
}

// ---------------------------------------------------------------------------------------------------------------
// Aiming a call at a path no call took yet.

// Whether a Thumb branch's condition holds after `a` was compared with `b`, or tested with it: null for a test whose
// condition reads what a test leaves as it was.
function holds(cond, a, b, test) {
  const r = (test ? a & b : a - b) >>> 0, n = r >>> 31, z = r === 0;
  const c = test ? null : a >>> 0 >= b >>> 0, v = test ? null : ((a ^ b) & (a ^ r)) >>> 31;
  if (test && ![0, 1, 4, 5].includes(cond)) return null;
  return [z, !z, c, !c, n === 1, n === 0, v === 1, v === 0, c && !z, !c || z, n === v, n !== v, !z && n === v, z || n !== v][cond] ?? null;
}

// The conditional branches of a function whose calls so far went one way only, each with the way none took.
function branchesLeft(f, bytesOf) {
  const at = f.address & ~1, bytes = bytesOf(at, f.span);
  const branches = [];
  for (const [where, how] of pathsLeft(bytes, at, f.ran, new Map(), f.modes).left) {
    if (how === 'never ran' || f.modes?.findLast(([offset]) => offset <= where - at)?.[1]) continue;
    const op = bytes.readUInt16LE(where - at);
    if ((op & 0xF000) !== 0xD000 || (op >> 8 & 15) >= 14) continue;
    branches.push({ where, cond: op >> 8 & 15, taken: how === 'never taken' });
  }
  return branches;
}

// A value through the steps call.c saw it take since it was read: numbers added, shifts, masks, bits set or turned round,
// and multiplications, in 32 bits as the processor's mul keeps them (#2379).
export function throughSteps(value, steps) {
  let v = value >>> 0;
  for (const [kind, by] of steps) {
    if (kind === 1) v = (v + by) >>> 0;
    else if (kind === 2) v = by >= 32 ? 0 : (v << by) >>> 0;
    else if (kind === 3) v = by >= 32 ? 0 : v >>> by;
    else if (kind === 4) v = ((v | 0) >> Math.min(by, 31)) >>> 0;
    else if (kind === 5) v = (v & by) >>> 0;
    else if (kind === 6) v = (0 - v) >>> 0;
    else if (kind === 7) v = (v | by) >>> 0;
    else if (kind === 8) v = (v ^ by) >>> 0;
    else if (kind === 9) v = Math.imul(v, by) >>> 0;
  }
  return v;
}

// The value a comparison read, as one it came from that comes out as one the branch wants: for a byte or a halfword,
// the nearest to what it held of all it could hold, and for a word, the one that steps of adding and turning round
// give. Null when none does. `wanted(value)` says whether the comparison then goes the branch's other way, and `other` is the value
// it's compared with, the likeliest to want, or one beside it.
export function sourceFor(held, bytes, now, steps, wanted, other, seen = [], another = null) {
  const bits = bytes * 8, mask = bytes === 4 ? 0xFFFFFFFF : (1 << bits) - 1;
  const signed = value => (bytes < 4 && value >> (bits - 1) & 1 ? value - 2 ** bits : value) >>> 0;
  const reads = [value => value >>> 0, signed].filter(as => throughSteps(as(held), steps) === now);
  if (!reads.length) return null;
  // a byte or a halfword that reads the same signed or not, as 0 does, says nothing of which the comparison read:
  // unsigned first, and signed where that finds nothing, as no unsigned value comes out below 0 (#2060)
  if (bytes < 4 && reads.length > 1) {
    for (const way of reads) {
      const found = sourceRead(way, held, bits, mask, steps, wanted, another);
      if (found !== null) return found;
    }
    return null;
  }
  const read = reads[0];
  if (bytes < 4) return sourceRead(read, held, bits, mask, steps, wanted, another);
  // through a mask, a flag among others, as in a byte or a halfword: one bit changed, first, as a word the game kept
  // there in play changes the other flags too, as the one that sent the call that way (#2170)
  if (steps.some(([kind]) => kind === 5 || kind === 7)) {
    for (let bit = 0; bit < 32; bit++) if (wanted(throughSteps(read((held ^ 2 ** bit) >>> 0), steps))) return (held ^ 2 ** bit) >>> 0;
  }
  // a word the game itself kept there in a memory of play, as a pointer to one of its own things, which no number
  // near another is: a pointer compared with 0 is then used (#1709). Not one shifted down before it's compared, as a
  // place kept in 256ths of a pixel is, which is no pointer: one from play can pass the test of one edge of a box and
  // miss the next, as 0, a character's place where they aren't in play, is far above the box, where what's next to the
  // edge passes both (#2391)
  if (!steps.some(([kind]) => kind === 3 || kind === 4)) for (const value of seen) if (value !== held && wanted(throughSteps(read(value), steps))) return value >>> 0;
  // a word through its steps worked backwards from a value the comparison wants: a number added taken away, a turning
  // round turned back, a shift down shifted up and one up shifted down, and a mask's other bits as the word held them,
  // as a position kept in 256ths is compared in whole pixels (#2170), and kept only where the steps give it back
  for (const want of CANDIDATES(now, other)) {
    if (!wanted(want)) continue;
    let values = [want >>> 0];
    for (const [kind, by] of [...steps].reverse()) {
      // a product divided by what it was multiplied by: the quotient, rounded toward 0, and the numbers either side of
      // it, as a product shifted down and compared loses what was below, and what the word held where that was 0, as
      // every value gives 0 then (#2379), the quotients first and a few of them at most
      if (kind === 9) {
        values = [...new Set(values.flatMap(value => {
          if (by === 0) return [held];
          const quotient = Math.trunc((value | 0) / (by | 0));
          return [quotient, quotient + 1, quotient - 1].map(each => each >>> 0);
        }))].slice(0, QUOTIENTS);
        continue;
      }
      values = values.map(value => {
        if (kind === 1) value = (value - by) >>> 0;
        else if (kind === 6) value = (0 - value) >>> 0;
        else if (kind === 2) value = by >= 32 ? held : value >>> by;
        else if (kind === 3 || kind === 4) value = by >= 32 ? held : (value << by) >>> 0;
        else if (kind === 5) value = ((value & by) | (held & ~by)) >>> 0;
        // bits set are there whatever the value held, so it keeps its own, and bits turned round are turned back (#2183)
        else if (kind === 7) value = ((value & ~by) | (held & by)) >>> 0;
        else if (kind === 8) value = (value ^ by) >>> 0;
        return value;
      });
    }
    for (const value of values) if (wanted(throughSteps(read(value), steps))) return value >>> 0;
  }
  return null;
}

// sourceFor for a byte or a halfword read one way, signed or not: the value to put there, or null when none does
function sourceRead(read, held, bits, mask, steps, wanted, another) {
  if (another) {
    // not the nearest again: any other of all it could hold that does it, as the nearest can be the one value that
    // changes the way to the branch, as a count of none ends a function before the branch a count below none takes (#2059)
    const all = [];
    for (let value = 0; value <= mask; value++) if (value !== held && wanted(throughSteps(read(value), steps))) all.push(value);
    return all.length ? all[another(all.length)] >>> 0 : null;
  }
  // through a mask, a flag among others: one bit changed first, as the nearest number can change many (#1570)
  if (steps.some(([kind]) => kind === 5 || kind === 7)) {
    for (let bit = 0; bit < bits; bit++) if (wanted(throughSteps(read((held ^ 1 << bit) & mask), steps))) return ((held ^ 1 << bit) & mask) >>> 0;
  }
  for (let d = 1; d <= mask; d++) {
    for (const value of [(held + d) & mask, (held - d) & mask]) if (wanted(throughSteps(read(value), steps))) return value >>> 0;
  }
  return null;
}
const CANDIDATES = (now, other) => [other, other + 1, other - 1, other + 2, other - 2, other ^ 0x80000000, 0, 1, 0xFFFFFFFF, 0x7FFFFFFF, 0x80000000, now + 1, now - 1, ~now].map(value => value >>> 0);
// how many values a word worked back through multiplications is tried at, as each gives three: four multiplications' worth
const QUOTIENTS = 81;

// The call a witness was, with a byte or a halfword a comparison read set to the value whose result, through the steps it
// took, comes out nearest what it's compared with of all those that send the branch the way `wanted` says: a place on
// the screen tested against an edge lands just inside it, where the value nearest what it held can wrap the sum round
// to the other side, past the next test (#2170). Null for a word, or when none does it.
export function landing(witness, origin, now, wanted, other) {
  if (origin.kind !== 1 || ![1, 2].includes(origin.bytes) || inImage(origin.where) < 0) return null;
  const { where: address, bytes } = origin, bits = bytes * 8, mask = (1 << bits) - 1;
  const set = witness.changed.find(([at, size]) => at === address && size === bytes);
  const held = set ? set[2] : read(witness.start, inImage(address), bytes);
  const signed = value => (value >> (bits - 1) & 1 ? value - 2 ** bits : value) >>> 0;
  const reads = [value => value >>> 0, signed].filter(as => throughSteps(as(held), origin.steps) === now >>> 0);
  let best = null, far = Infinity;
  for (const as of reads) {
    for (let value = 0; value <= mask; value++) {
      const result = throughSteps(as(value), origin.steps);
      if (!wanted(result)) continue;
      const apart = Math.abs((result | 0) - (other | 0));
      if (apart < far) [best, far] = [value, apart];
    }
  }
  return best === null ? null : { args: witness.args, changed: [...witness.changed.filter(([at]) => at !== address), [address, bytes, best >>> 0]] };
}

// The call a witness was, with a byte or a halfword its comparison read set to one that sends the branch the way
// `wanted` says and leaves every earlier comparison the call made of a value from the same place, for a branch of its
// own, going as it went: a place on the screen tested edge by edge, and against the camera's before, is past them all
// only at a few of all it could hold (#2180). The nearest of those to what it held, or with `another`, any of them. Null
// for a word, when no earlier comparison read the place, or when no value does it all.
export function keeping(f, branch, witness, origin, now, wanted, bytesOf, another = null) {
  if (origin.kind !== 1 || ![1, 2].includes(origin.bytes) || inImage(origin.where) < 0) return null;
  const { where: address, bytes } = origin, bits = bytes * 8, mask = (1 << bits) - 1;
  const set = witness.changed.find(([at, size]) => at === address && size === bytes);
  const held = set ? set[2] : read(witness.start, inImage(address), bytes);
  const signed = value => (value >> (bits - 1) & 1 ? value - 2 ** bits : value) >>> 0;
  // the ways a value from the place can have been read, signed or not, that give what a comparison held of it: both when
  // they give the same, as the steps don't say which, and then one that does is enough
  const readsOf = (steps, was) => [value => value >>> 0, signed].filter(as => throughSteps(as(held), steps) === was >>> 0);
  const ofPlace = from => from?.kind === 1 && from.where === address && from.bytes === bytes;
  const earlier = [];
  for (const compare of witness.compares ?? []) {
    if (compare.when >= witness.compare.when) continue;
    const after = branchAfter(f, compare.pc, bytesOf);
    // an `and` before this branch's own `cmp` is no earlier test, but the same test on a loop's earlier pass is (#2399)
    if (!after || (after.where === branch.where && (compare.nth ?? 1) === (witness.compare.nth ?? 1))) continue;
    const sides = [0, 1].map(side => [compare.from[side], compare.also?.[side]].find(ofPlace) ?? null);
    if (!sides[0] && !sides[1]) continue;
    const reads = [0, 1].map(side => (sides[side] ? readsOf(sides[side].steps, side ? compare.b : compare.a) : [() => (side ? compare.b : compare.a)]));
    if (!reads[0].length || !reads[1].length) return null;
    const went = holds(after.cond, compare.a, compare.b, compare.test);
    earlier.push(value => reads[0].some(a => reads[1].some(b => holds(after.cond, sides[0] ? throughSteps(a(value), sides[0].steps) : a(), sides[1] ? throughSteps(b(value), sides[1].steps) : b(), compare.test) === went)));
  }
  if (!earlier.length) return null;
  const reads = readsOf(origin.steps, now), all = [];
  for (let d = 1; d <= mask; d++) {
    const value = (d & 1 ? held + (d + 1 >> 1) : held - (d >> 1)) & mask;
    if (!reads.some(as => wanted(throughSteps(as(value), origin.steps))) || !earlier.every(same => same(value))) continue;
    if (!another) { all.push(value); break; }
    all.push(value);
  }
  if (!all.length) return null;
  const value = all[another ? another(all.length) : 0] >>> 0;
  return { args: witness.args, changed: [...witness.changed.filter(([at]) => at !== address), [address, bytes, value]] };
}

// The call a witness was, with what an earlier test compared the same place with at the end of its range, that test
// still going as it went: a place in the stage tested against the camera's in 32 bits, and against the screen's edges in
// 16, only wraps round onto the screen with the camera's at an end too, which no change to the place itself makes
// (#2180). `places` are the ones the branch's comparison came from. Null when no earlier test compared one of them with a
// byte or a halfword of another place.
export function atTheEnd(f, branch, witness, places, choose, bytesOf) {
  const of = from => from?.kind === 1 && places.some(place => place.where === from.where && place.bytes === from.bytes), ends = [];
  for (const compare of witness.compares ?? []) {
    const after = compare.when < witness.compare.when ? branchAfter(f, compare.pc, bytesOf) : null;
    if (!after || after.where === branch.where) continue;
    for (const side of [0, 1]) {
      const other = compare.from[side], now = side ? compare.b : compare.a;
      const beside = [compare.from[1 - side], compare.also?.[1 - side]].filter(of);
      if (!beside.length || other?.kind !== 1 || beside.some(place => place.where === other.where) || ![1, 2].includes(other.bytes) || inImage(other.where) < 0) continue;
      const bits = other.bytes * 8, set = witness.changed.find(([at, size]) => at === other.where && size === other.bytes);
      const held = set ? set[2] : read(witness.start, inImage(other.where), other.bytes);
      const signed = value => (value >> (bits - 1) & 1 ? value - 2 ** bits : value) >>> 0;
      const went = holds(after.cond, compare.a, compare.b, compare.test);
      for (const as of [signed, value => value >>> 0].filter(as => throughSteps(as(held), other.steps) === now >>> 0)) {
        for (const end of [2 ** (bits - 1) - 1, 2 ** (bits - 1)]) {
          const value = throughSteps(as(end), other.steps);
          if (end !== held && holds(after.cond, side ? compare.a : value, side ? value : compare.b, compare.test) === went) ends.push([other.where, other.bytes, end]);
        }
      }
    }
  }
  if (!ends.length) return null;
  const [where, bytes, end] = choose.from(ends);
  return { args: witness.args, changed: [...witness.changed.filter(([at]) => at !== where), [where, bytes, end]] };
}

// The call a witness was, with one value a comparison read changed so that the branch goes the way `wanted` says:
// an argument, or what came from the image. Null when it can't be had that way.
function withValue(witness, origin, now, wanted, other, seenAt = () => [], another = null) {
  if (origin.kind === 2) {
    if (origin.where >= witness.args.length) return null;
    const value = sourceFor(witness.args[origin.where], 4, now, origin.steps, wanted, other);
    if (value === null) return null;
    const args = [...witness.args];
    args[origin.where] = value;
    return { args, changed: witness.changed };
  }
  if (origin.kind !== 1 || ![1, 2, 4].includes(origin.bytes) || inImage(origin.where) < 0) return null;
  const { where: address, bytes } = origin;
  const set = witness.changed.find(([at, size]) => at === address && size === bytes);
  const value = sourceFor(set ? set[2] : read(witness.start, inImage(address), bytes), bytes, now, origin.steps, wanted, other, bytes === 4 ? seenAt(address) : [], another);
  if (value === null) return null;
  return { args: witness.args, changed: [...witness.changed.filter(([at]) => at !== address), [address, bytes, value]] };
}

// The call a witness was, with a store of its own moved onto the place a comparison after it read, by changing the
// value its address came from: the place an earlier test of the same values left as it was, where a value the call
// starts with can't take the branch the other way, as the first test undoes it, and only what the call itself stores
// there between can (#2170). The value the moved store puts there is then aimed through the store, from this call
// as a witness. Null when no store of the call's own before the comparison can be moved there.
export function ontoPlace(witness, origin, choose, alongside = new Map()) {
  const before = (witness.stores ?? []).filter(store => store.when < witness.compare.when && store.bytes === origin.bytes && store.address !== origin.where
    && store.from.kind && store.from.steps.every(([kind]) => kind === 1));
  if (!before.length) return null;
  const store = choose.from(before);
  const call = withValue(witness, store.from, store.address, value => value >>> 0 === origin.where, origin.where);
  return call && { ...call, changed: movedAlong(witness, store, (origin.where - store.address) >>> 0, call.changed, [origin.where, origin.bytes], alongside) };
}

// For each store of a function's own, the places its calls read through the same value its address came from, each
// as how far from where the store wrote and how many bytes, gathered over all its calls: what a struct moved with the
// store holds, more than one call reads, as a call that goes off the screen never draws its sprite (#2170)
const ALONGSIDE = 512;
export function noteAlongside(alongside, theirs) {
  for (const store of theirs.stores ?? []) {
    let places = alongside.get(store.pc);
    for (const load of theirs.loads ?? []) {
      if (load.from.kind !== store.from.kind || load.from.where !== store.from.where) continue;
      places ??= new Map();
      if (places.size < ALONGSIDE) places.set((load.address - store.address) | 0, load.bytes);
    }
    if (places) alongside.set(store.pc, places);
  }
}

// What a call read through the same value a moved store's address came from, moved `by` with it, as a struct moves with
// the pointer to it, and as the call needs to find its own things where it now looks for them: each place's value as
// the call started with it, at its place moved, but over the place `kept`, anything changed for the call already or
// anything the call read otherwise, which keeps theirs (#2170)
function movedAlong(witness, store, by, changed, kept, alongside) {
  const same = load => load.from.kind === store.from.kind && load.from.where === store.from.where;
  const through = (witness.loads ?? []).filter(same);
  for (const [apart, bytes] of alongside.get(store.pc) ?? []) {
    const address = (store.address + apart) >>> 0;
    if (!through.some(load => load.address === address)) through.push({ address, bytes });
  }
  const otherwise = (witness.reads ?? []).filter(([address]) => !through.some(load => load.address === address));
  const covers = (at, bytes, [other, size]) => at < other + size && other < at + bytes;
  const moved = [...changed];
  for (const load of through) {
    const to = (load.address + by) >>> 0;
    if (inImage(to) < 0 || inImage(to + load.bytes - 1) < 0 || inImage(load.address) < 0) continue;
    if (covers(to, load.bytes, kept) || otherwise.some(read => covers(to, load.bytes, read)) || moved.some(([at, bytes]) => covers(to, load.bytes, [at, bytes]))) continue;
    const set = witness.changed.find(([at, bytes]) => at === load.address && bytes === load.bytes);
    moved.push([to, load.bytes, set ? set[2] : read(witness.start, inImage(load.address), load.bytes)]);
  }
  return moved;
}

// Branches to aim at the other way first, on the way to a comparison that no change to one value takes the way it's
// aimed at (DETOURS): each of `compares` a call made, with the branch it goes by, at most four instructions on, gone
// one way in that call, as `ran` says. Each is aimed at from that call, with the comparison's way still the aim.
const originIn = compare => compare.from.some(origin => origin.kind) || (compare.also ?? []).some(origin => origin.kind);
// the same comparison of two calls: at the same place, the same time in the call it was made there (#2399)
const samePass = (one, other) => one.pc === other.pc && (one.nth ?? 1) === (other.nth ?? 1);

function aroundTarget(f, compares, when, branchWhere, bytesOf) {
  const eligible = compare => originIn(compare) && (!bytesOf || ![undefined, branchWhere].includes(branchAfter(f, compare.pc, bytesOf)?.where));
  const earlier = compares.filter(compare => compare.when < when && eligible(compare)).reverse().slice(0, 2);
  const later = compares.filter(compare => compare.when > when && eligible(compare)).slice(0, 2);
  return [...later, ...earlier];
}

function detours(f, { target, targetCompare, compares, ran, call, madeAt, depth, onto = false, root = null, anyWay = false }, bytesOf) {
  if (depth >= DETOUR_DEPTH) return;
  const ways = new Map(ran);
  for (const compare of compares.toReversed()) {
    const after = branchAfter(f, compare.pc, bytesOf);
    const way = after ? ways.get(after.where) ?? 0 : 0;
    const went = way === 2 ? true : way === 4 ? false : anyWay && way === 6 ? holds(after.cond, compare.a, compare.b, compare.test) : null;
    if (typeof went === 'boolean' && after.where !== target.where) {
      f.aim.detours.push({
        witness: { ...call, madeAt, compare }, branch: { where: after.where, cond: after.cond, taken: !went },
        target, targetCompare, madeAt, depth: depth + 1, onto, root,
      });
      if (f.aim.detours.length > DETOURS) f.aim.detours.shift();
    }
  }
}

// The branch on a condition a comparison is made for: the first at most four instructions after it, or null, as an
// `and` with no such branch after it is a sum, not a test
function branchAfter(f, pc, bytesOf) {
  // a comparison of a function it calls is in that one's code, outside its own (#2185)
  const own = pc >= (f.address & ~1) && pc < (f.address & ~1) + f.span;
  if (!own && pc < CARTRIDGE) return null;
  const at = own ? f.address & ~1 : pc, span = own ? f.span : 12, code = bytesOf(at, span);
  for (let where = pc + 2; where <= pc + 8 && where + 2 <= at + span; where += 2) {
    const op = code.readUInt16LE(where - at);
    if ((op & 0xF000) === 0xD000 && (op >> 8 & 15) < 14) return { where, cond: op >> 8 & 15 };
  }
  return null;
}

// Whether a branch on a condition only skips a few instructions, every branch among them going where it goes, so that
// either way it goes the code goes on the same from there, as a test that clears a flag when it's set does
export function joins(f, where, bytesOf) {
  const at = f.address & ~1, code = bytesOf(at, f.span), op = code.readUInt16LE(where - at);
  const to = where + 4 + ((op & 0xFF) << 24 >> 23);
  if (to <= where || to > at + f.span) return false;
  for (let pc = where + 2; pc < to; pc += 2) {
    const next = code.readUInt16LE(pc - at);
    if ((next & 0xF000) === 0xD000 && (next >> 8 & 15) < 14) {
      if (pc + 4 + ((next & 0xFF) << 24 >> 23) !== to) return false;
    } else if ((next & 0xF800) === 0xE000 || (next & 0xF000) === 0xF000 || (next & 0xFF00) === 0x4700 || (next & 0xFF00) === 0xBD00 || (next & 0xFF87) === 0x4687) return false;
  }
  return true;
}

// What to aim at next after a call asked about the comparisons made in the call before one of its own, `aim.beneath`,
// { pc, nth, went }: the function's answer there is still as it was when first asked, so one of the comparisons the
// called function made, the last most often, as the last one to send it back is likeliest what its answer was chosen by,
// with the ones before it going as they went (#2185)
export function belowOf(f, aim, theirs, call, choose, bytesOf) {
  const ways = new Map(theirs.ran), seen = theirs.beneath;
  if (((ways.get(aim.branch.where) ?? 0) & (aim.branch.taken ? 2 : 4)) || !seen || (aim.depth ?? 0) >= BENEATH_DEPTH) return;
  const after = branchAfter(f, aim.beneath.pc, bytesOf);
  const went = after && holds(after.cond, seen.a, seen.b, seen.test);
  if (typeof went !== 'boolean') return;
  if ((aim.beneath.went ?? went) !== went) {
    // the comparison asked about went the other way: another pass sent back onto a way goes on along it (#2399)
    if (aim.pass) passOn(f, aim, theirs, call, bytesOf);
    return;
  }
  const made = seen.compares.filter(compare => [...compare.from, ...compare.also].some(origin => origin.kind) && branchAfter(f, compare.pc, bytesOf));
  // what the call was given, for an answer no comparison of a value the check can change chose, as a division's
  // and no pointer, as a smaller number in its place has the call leave
  const pointer = each => each.value >>> 24 >= 2 && each.value >>> 24 < 10;
  const given = seen.given.filter(each => each.from.kind && !pointer(each));
  if (!made.length && !given.length) return;
  // and every number it was given, wherever it came from, as a division's answer turns at a multiple of the number it
  // divides by (#2385)
  const numbers = seen.given.filter(each => !pointer(each));
  const order = made.length ? [choose.below(3) ? made.at(-1) : choose.from(made), made.at(-1), ...[...made].reverse()] : [];
  const compares = [...theirs.compares, ...seen.compares].sort((a, b) => a.when - b.when);
  f.aim.detours.push({
    witness: { ...call, stores: theirs.stores, ran: theirs.ran, compares, loads: theirs.loads, reads: theirs.reads, madeAt: aim.madeAt, compare: order[0] ?? aim.compare },
    branch: aim.branch, target: aim.branch, targetCompare: aim.compare, madeAt: aim.madeAt, depth: (aim.depth ?? 0) + 1, first: true,
    beneath: { ...aim.beneath, went }, order: order.filter((compare, i) => order.indexOf(compare) === i), given, numbers, pass: aim.pass,
  });
  if (f.aim.detours.length > DETOURS) f.aim.detours.shift();
}

// The call a witness was, aimed at one of the comparisons a function it called made, `detour.order` those to try, the
// first that some value sends the other way, with those before it as they went where that can be had
export function aimedBelow(f, detour, choose, seenAt, bytesOf) {
  // where nothing it compared came from anywhere, as in a division through the BIOS, what it was given, set to a number
  // an answer is likeliest to turn at: nothing, one, one less, or a small number, or, half the time where the call was
  // given another number, that number, one less than it or it turned round, where a division by it turns, as when
  // a total and the total with a little added are divided by a step to see whether the little passed one (#2385)
  if (detour.given.length && !detour.order.length) {
    const each = choose.from(detour.given);
    const turns = [...new Set((detour.numbers ?? []).filter(other => other !== each).flatMap(other => [other.value, other.value - 1, -other.value]).map(value => value >>> 0))]
      .filter(value => value > 1 && value !== 0xFFFFFFFF);
    const want = (turns.length && choose.below(2) ? choose.from(turns) : choose.from([0, 1, 0xFFFFFFFF, choose.below(32), choose.below(256), 0x80000000])) >>> 0;
    const call = want === each.value >>> 0 ? null : withValue(detour.witness, each.from, each.value, value => value >>> 0 === want, want, seenAt);
    if (call) return call;
  }
  for (const compare of detour.order) {
    const after = branchAfter(f, compare.pc, bytesOf), went = after && holds(after.cond, compare.a, compare.b, compare.test);
    if (typeof went !== 'boolean') continue;
    const branch = { where: after.where, cond: after.cond, taken: !went }, witness = { ...detour.witness, compare };
    for (const side of choose.below(2) ? [0, 1] : [1, 0]) {
      const wanted = value => holds(after.cond, side ? compare.a : value, side ? value : compare.b, compare.test) === branch.taken;
      const now = side ? compare.b : compare.a, other = (side ? compare.a : compare.b) | 0;
      for (const origin of [compare.from[side], compare.also[side]].filter(each => each.kind)) {
        const call = keeping(f, branch, witness, origin, now, wanted, bytesOf, choose.below(2) ? choose.below : null)
          ?? landing(witness, origin, now, wanted, other) ?? withValue(witness, origin, now, wanted, other, seenAt);
        if (call) return call;
      }
    }
  }
  return null;
}

// An aimed call that made its comparison again and still went the old way: the branches on its way there that its
// witness never reached, as one of them undid what was changed
export function detoursOf(f, aim, theirs, call, bytesOf) {
  const ways = new Map(theirs.ran);
  const call_ = { ...call, stores: theirs.stores, ran: theirs.ran, compares: theirs.compares, loads: theirs.loads, reads: theirs.reads };
  if (theirs.ended !== 0) {
    // a call that left, as one with a struct moved under it can, as the right hook rail moved over the player goes
    // off the screen and frees its data, which isn't in the heap then: the branches it went one way after its
    // comparison, or after its start where it never made it, the last first, a few, as one of them led it there
    // the last branch it went one way before it left, but one that only skips a few instructions, after its
    // comparison: the test that sent it where it left, as the rail's test of its place on the screen
    const at = (theirs.compares.find(compare => samePass(compare, aim.compare)) ?? theirs.compares.find(compare => compare.pc === aim.compare.pc))?.when ?? -1;
    const last = theirs.compares.filter(compare => compare.when > at).sort((a, b) => b.when - a.when).filter(compare => {
      const branch = branchAfter(f, compare.pc, bytesOf)?.where;
      return branch !== undefined && (ways.get(branch) === 2 || ways.get(branch) === 4) && !joins(f, branch, bytesOf);
    }).slice(0, 1);
    detours(f, { target: aim.branch, targetCompare: aim.compare, compares: last, ran: theirs.ran, call: call_, madeAt: aim.madeAt, depth: aim.depth ?? 0, onto: aim.onto, root: aim.root ?? aim.witness }, bytesOf);
    return;
  }
  if ((ways.get(aim.branch.where) ?? 0) & (aim.branch.taken ? 2 : 4)) return;
  // another pass of a loop sent back onto the way to the comparison: on along it from where it parted now (#2399)
  if (aim.pass && passOn(f, aim, theirs, call, bytesOf)) return;
  // the comparison aimed at, the same time in the call it was made where a loop's passes are each said
  const reached = (typeof aim.compare.nth === 'number' ? theirs.compares.find(compare => samePass(compare, aim.compare)) : null) ?? (originIn(aim.compare)
    ? theirs.compares.find(compare => compare.pc === aim.compare.pc)
    : theirs.compares.findLast(compare => compare.pc === aim.compare.pc));
  if (aim.back) {
    // a call with what an earlier test compared the place with at the end of its range (atTheEnd): aimed at again from
    // where it is, when it makes the comparison, and brought back to it when it doesn't, at the first test on its way
    // that went another way than its witness's, each with the tests before going as they went (#2180)
    const parted = reached ? null : aim.witness.compares.map(was => {
      const compare = theirs.compares.find(made => samePass(made, was)), after = compare && branchAfter(f, was.pc, bytesOf);
      const went = after && holds(after.cond, was.a, was.b, was.test);
      return after && typeof went === 'boolean' && holds(after.cond, compare.a, compare.b, compare.test) !== went ? { compare, after, went } : null;
    }).find(Boolean);
    const to = reached ? { compare: reached, branch: aim.branch } : parted && { compare: parted.compare, branch: { where: parted.after.where, cond: parted.after.cond, taken: parted.went } };
    if (!to || (aim.depth ?? 0) >= DETOUR_DEPTH) return;
    f.aim.detours.push({ witness: { ...call_, madeAt: aim.madeAt, compare: to.compare }, branch: to.branch, target: aim.branch, targetCompare: aim.compare, madeAt: aim.madeAt, depth: (aim.depth ?? 0) + 1, first: true, back: aim.witness });
    if (f.aim.detours.length > DETOURS) f.aim.detours.shift();
    return;
  }
  if (!reached) return;
  const before = new Set(aim.madeAt ?? []), made = theirs.compares.map(compare => compare.pc);
  if (!originIn(aim.compare)) {
    const compares = aroundTarget(f, theirs.compares, reached.when, aim.branch.where, bytesOf);
    detours(f, { target: aim.branch, targetCompare: aim.compare, compares, ran: theirs.ran, call: call_, madeAt: made, depth: aim.depth ?? 0, onto: aim.onto, root: aim.root ?? aim.witness, anyWay: true }, bytesOf);
    return;
  }
  const compares = theirs.compares.filter(compare => compare.when < reached.when && !before.has(compare.pc));
  detours(f, { target: aim.branch, targetCompare: aim.compare, compares, ran: theirs.ran, call: call_, madeAt: made, depth: aim.depth ?? 0, onto: aim.onto, root: aim.root ?? aim.witness }, bytesOf);
}

// A witness whose comparison no change to one value takes the other way, as the value it read is one an earlier test
// of the same place left as it was: the branches between that test and this one, the nearest first, where what the
// call did there can be what left it so, as the right hook rail lets go of the player at its first test (#2170)
export function detoursFrom(f, branch, witness, bytesOf) {
  if (witness.detoured || !witness.compares) return;
  witness.detoured = true;
  const { compare } = witness, places = compare.from.filter(origin => origin.kind === 1).map(origin => origin.where);
  const anyWay = !originIn(compare);
  // the tests made for a branch of their own, before it: not those made for this one, as an `and` before its `cmp`
  const earlier = witness.compares.filter(other => other.when < compare.when && ![undefined, branch.where].includes(branchAfter(f, other.pc, bytesOf)?.where));
  const same = earlier.filter(other => other.from.some(origin => origin.kind === 1 && places.includes(origin.where))).at(-1);
  const compares = anyWay ? aroundTarget(f, witness.compares, compare.when, branch.where, bytesOf) : earlier.filter(other => !same || other.when > same.when).reverse();
  detours(f, { target: branch, targetCompare: compare, compares, ran: witness.ran, call: witness, madeAt: witness.madeAt, depth: 0, anyWay }, bytesOf);
}

// A loop's passes (#2399). The places of a function's code from which `to` is reached going only forward, as a pass of a
// loop gets there before it goes round again: each instruction goes on to the next, a branch on a condition to either
// way, a `b` to where it goes, a call to after it, and a return nowhere.
function forwardTo(f, to, bytesOf) {
  const at = f.address & ~1, code = bytesOf(at, f.span), reach = new Uint8Array(Math.max(0, (to - at) >> 1));
  const reaches = where => where === to || (where >= at && where < to && reach[(where - at) >> 1] === 1);
  for (let pc = to - 2; pc >= at; pc -= 2) {
    const op = code.readUInt16LE(pc - at);
    const next = (op & 0xF000) === 0xD000 && (op >> 8 & 15) < 14 ? [pc + 2, pc + 4 + ((op & 0xFF) << 24 >> 23)]
      : (op & 0xF800) === 0xE000 ? [pc + 4 + ((op & 0x7FF) << 21 >> 20)]
        : (op & 0xF800) === 0xF000 ? [pc + 4]
          : (op & 0xFF80) === 0x4700 || (op & 0xFF00) === 0xBD00 || (op & 0xFF87) === 0x4687 ? [] : [pc + 2];
    reach[(pc - at) >> 1] = next.some(where => where > pc && reaches(where)) ? 1 : 0;
  }
  return reaches;
}

// Where another pass of the loop `compare` was made in turned off the way to it, an earlier one first: the first test it
// made at a place from which the comparison is reached going forward, whose branch went where it isn't and whose other
// way leads there, with that branch the way to go, the place as how far along it is, and when the pass that made the
// comparison started, after the last test made further on in the code than it, as the loop's end is. A test both of whose
// ways lead there, as of the loop's own count, which picks the player's or the partner's struct and so runs another copy
// of the same tests at other places, or a clamp of a number that only skips a store, isn't one, and an `and` or a shift
// before its branch's own `cmp` doesn't decide the branch. Null when none turned off, or the first did by a value nothing
// a call can change gave.
function partedFrom(f, compares, compare, bytesOf) {
  const reaches = forwardTo(f, compare.pc, bytesOf), at = f.address & ~1, code = bytesOf(at, f.span);
  const made = compares.toSorted((a, b) => a.when - b.when), made_ = made.findIndex(each => each.when === compare.when);
  if (made_ < 0) return null;
  let since = made_;
  while (since > 0 && made[since - 1].pc < compare.pc) since--;
  for (const [i, each] of made.entries()) {
    if ((i >= since && i <= made_) || each.pc === compare.pc || !reaches(each.pc)) continue;
    const after = branchAfter(f, each.pc, bytesOf), next = made[i + 1];
    if (!after || (next && next.pc > each.pc && next.pc < after.where && branchAfter(f, next.pc, bytesOf)?.where === after.where)) continue;
    const went = holds(after.cond, each.a, each.b, each.test);
    if (typeof went !== 'boolean') continue;
    const taken = after.where + 4 + ((code.readUInt16LE(after.where - at) & 0xFF) << 24 >> 23), on = after.where + 2;
    if (reaches(went ? taken : on) || !reaches(went ? on : taken)) continue;
    if (!originIn(each) && !each.answered) return null;
    return { compare: each, branch: { where: after.where, cond: after.cond, taken: !went }, step: each.pc, since: made[since].when };
  }
  return null;
}

// Where the loop `compare` was made in didn't go round again, for a call with no later pass: the first test made after it
// that decides its branch, where the branch's other way leads back up before it, a branch back or the `b` back after a
// branch over it, as a loop's end goes back to its start, with the way that leads back. Null where that test went back,
// or compares nothing a call can change, as a loop's count that's a number in the code does.
function roundAgain(f, compares, compare, bytesOf) {
  const at = f.address & ~1, code = bytesOf(at, f.span);
  const back = where => {
    if (where < at || where + 2 > at + f.span) return false;
    const op = code.readUInt16LE(where - at);
    return (op & 0xF800) === 0xE000 && where + 4 + ((op & 0x7FF) << 21 >> 20) <= compare.pc;
  };
  const made = compares.filter(each => each.when > compare.when).toSorted((a, b) => a.when - b.when);
  for (const [i, each] of made.entries()) {
    const after = branchAfter(f, each.pc, bytesOf), next = made[i + 1];
    if (!after || (next && next.pc > each.pc && next.pc < after.where && branchAfter(f, next.pc, bytesOf)?.where === after.where)) continue;
    const op = code.readUInt16LE(after.where - at), to = after.where + 4 + ((op & 0xFF) << 24 >> 23);
    const taken = to <= compare.pc || back(to) ? true : back(after.where + 2) ? false : null;
    if (taken === null) continue;
    const went = holds(after.cond, each.a, each.b, each.test);
    if (typeof went !== 'boolean' || went === taken || (!originIn(each) && !each.answered)) return null;
    return { compare: each, branch: { where: after.where, cond: after.cond, taken }, step: -1 };
  }
  return null;
}

// The call a witness was, aimed so its comparison sends `branch` the way it says: one of its values changed, leaving the
// call's earlier tests of the same place as they went where that can be had, or, for a value worked out from what a
// called function gave back, the call made again as it was, asked about the comparisons made inside the call before that
// time the comparison was made, as it is too where no change of a value does it. A value from a place the tests of the
// pass that made the comparison read, made from `since` till `before`, or one the call was given, is changed last: that
// pass has to get where it got as it did, as the player's does where the partner's place is tested against the rope's
// own, and the partner's is changed first. Null when it can't be had.
function onTheWay(f, witness, branch, seenAt, bytesOf, another = null, since = -Infinity, before = Infinity) {
  const { compare } = witness;
  const asked = compare.answered ? { args: witness.args, changed: witness.changed, beneath: { pc: compare.pc, nth: compare.nth } } : null;
  if (!originIn(compare)) return asked;
  const read = new Set((witness.compares ?? []).filter(each => each.when >= since && each.when < before)
    .flatMap(each => [...each.from, ...(each.also ?? [])]).filter(origin => origin?.kind === 1).map(origin => origin.where));
  const shared = origin => origin.kind !== 1 || read.has(origin.where);
  const tries = [0, 1].flatMap(side => [compare.from[side], compare.also?.[side]].filter(each => each?.kind).map(origin => ({ side, origin })));
  for (const { side, origin } of [...tries.filter(each => !shared(each.origin)), ...tries.filter(each => shared(each.origin))]) {
    const wanted = value => holds(branch.cond, side ? compare.a : value, side ? value : compare.b, compare.test) === branch.taken;
    const now = side ? compare.b : compare.a, other = side ? compare.a : compare.b;
    const call = keeping(f, branch, witness, origin, now, wanted, bytesOf, another)
      ?? landing(witness, origin, now, wanted, other | 0) ?? withValue(witness, origin, now, wanted, other, seenAt, another);
    if (call) return call;
  }
  return asked;
}

// After a call aimed at another pass, `aim.pass` { step, since, before }: where that pass now turns off the way to the
// comparison, further along it than before, aimed at next from this call, with when the pass that makes the comparison
// started and made it
function passOn(f, aim, theirs, call, bytesOf) {
  if ((aim.depth ?? 0) >= PASS_DEPTH) return false;
  const made = theirs.compares.find(compare => samePass(compare, aim.compare));
  const parting = made && partedFrom(f, theirs.compares, made, bytesOf);
  if (!parting || parting.step <= aim.pass.step) return false;
  const call_ = { ...call, stores: theirs.stores, ran: theirs.ran, compares: theirs.compares, loads: theirs.loads, reads: theirs.reads, madeAt: theirs.compares.map(compare => compare.pc) };
  f.aim.detours.push({
    witness: { ...call_, compare: parting.compare }, branch: parting.branch, target: aim.branch, targetCompare: aim.compare,
    madeAt: aim.madeAt, depth: (aim.depth ?? 0) + 1, first: true, pass: { step: parting.step, since: parting.since, before: made.when },
  });
  if (f.aim.detours.length > DETOURS) f.aim.detours.shift();
  return true;
}

// A call aimed at one of a function's branches its calls haven't taken both ways: a call that made the comparison
// before it, again, with one of the two values it compared changed so that the branch goes the other way, or a store
// of its own moved onto a place one of them was read from. Null when there's none to aim at, or no value found does it.
function aimed(f, choose, seenAt = () => [], bytesOf = null) {
  // the calls that made the comparison just before a branch: at most four instructions before it, the nearest first
  const comparedAt = branch => {
    for (let pc = branch.where - 2; pc >= branch.where - 8; pc -= 2) if (f.aim.witnesses.get(pc)?.length) return pc;
    return -1;
  };
  const witnessesOf = branch => f.aim.witnesses.get(comparedAt(branch)) ?? [];
  const tries = branch => AIM_TRIES + AIM_TRIES_MORE * (f.aim.fresh.get(comparedAt(branch)) ?? 0);
  // first, a branch on an aimed call's way that its witness never reached, while the way it was aimed at is still
  // open: the deepest first, and of those the newest, so one call's way is followed to its end before another's
  const stillOpen = target => f.aim.branches.some(branch => branch.where === target.where && branch.taken === target.taken);
  f.aim.detours = f.aim.detours.filter(detour => stillOpen(detour.target));
  if (f.aim.detours.length) {
    const rank = detour => (detour.first ? 1000 : 0) + detour.depth;
    const deepest = f.aim.detours.reduce((best, detour, i) => (rank(detour) >= rank(f.aim.detours[best]) ? i : best), 0);
    const [detour] = f.aim.detours.splice(deepest, 1), { witness, branch } = detour, { compare } = witness;
    if (detour.beneath) {
      const call = aimedBelow(f, detour, choose, seenAt, bytesOf);
      if (call) return { ...call, witness, branch: detour.target, compare: detour.targetCompare, madeAt: detour.madeAt, depth: detour.depth, beneath: detour.beneath, pass: detour.pass };
    }
    // another pass of a loop, where it parted from the way to the comparison aimed at: sent back onto it (#2399)
    if (detour.pass && !detour.beneath) {
      const call = onTheWay(f, witness, branch, seenAt, bytesOf, null, detour.pass.since, detour.pass.before);
      if (call) return { ...call, witness, onto: false, branch: detour.target, compare: detour.targetCompare, madeAt: detour.madeAt, depth: detour.depth, pass: detour.pass };
    }
    for (const side of detour.beneath || detour.pass ? [] : [0, 1]) {
      const wanted = value => holds(branch.cond, side ? compare.a : value, side ? value : compare.b, compare.test) === branch.taken;
      if (detour.back) {
        // brought back to a comparison: only by a value that leaves the tests before it as they went
        const call = [compare.from[side], compare.also?.[side]].filter(origin => origin?.kind)
          .reduce((found, origin) => found ?? keeping(f, branch, witness, origin, side ? compare.b : compare.a, wanted, bytesOf, choose.below), null);
        if (call) return { ...call, witness: detour.back, back: true, onto: false, branch: detour.target, compare: detour.targetCompare, madeAt: detour.madeAt, depth: detour.depth, root: detour.root };
        continue;
      }
      // where the value came from, or where its second did: the one whose value comes out nearest what it's compared
      // with, as a byte that can only wrap the sum round to the other side of the screen goes past the next test, where
      // a halfword beside it lands just inside
      const other = (side ? compare.a : compare.b) | 0;
      const tries = [compare.from[side], compare.also?.[side]].filter(origin => origin?.kind).map(origin => {
        const now = side ? compare.b : compare.a;
        const call = landing(witness, origin, now, wanted, other) ?? withValue(witness, origin, now, wanted, side ? compare.a : compare.b, seenAt);
        const value = !call ? null : origin.kind === 2 ? call.args[origin.where] : call.changed.findLast(([at, bytes]) => at === origin.where && bytes === origin.bytes)?.[2];
        return { origin, call, far: value === undefined || value === null ? Infinity : Math.abs((throughSteps(value >>> 0, origin.steps) | 0) - other) };
      }).filter(each => each.call).sort((a, b) => a.far - b.far);
      for (const { origin, call } of tries) {
        if (call) return { ...call, witness, onto: detour.onto ?? false, branch: detour.target, compare: detour.targetCompare, madeAt: detour.madeAt, depth: detour.depth, root: detour.root };
      }
    }
  }
  const open = f.aim.branches.filter(branch => witnessesOf(branch).length && (f.aim.tries.get(branch.where) ?? 0) < tries(branch));
  if (!open.length) return null;
  const branch = choose.from(open), witness = choose.from(witnessesOf(branch)), { compare } = witness;
  f.aim.tries.set(branch.where, (f.aim.tries.get(branch.where) ?? 0) + 1);
  // a witness whose call, aimed at the branch by a change to the first value it compared, was gone before the comparison:
  // every other time, the second value changed first, where it came from somewhere, as a hook's place that passes its
  // test of a character's is off the screen, where the hook is gone before the test, and only the character's does (#2394)
  const short = witness.short?.has(branch.where) && compare.from[1].kind && witness.aimed.get(branch.where) % 2 === 1;
  for (const side of short ? [1, 0] : [0, 1]) {
    const origin = compare.from[side];
    if (!origin.kind) continue;
    const now = side ? compare.b : compare.a;
    const wanted = value => holds(branch.cond, side ? compare.a : value, side ? value : compare.b, compare.test) === branch.taken;
    // a witness aimed from before, whose nearest value didn't take the branch or it wouldn't be aimed at still: another,
    // or, half the time, a store of the call's own moved onto the place the value was read from
    const again = (witness.aimed?.get(branch.where) ?? 0) > 0;
    const onto = again && origin.kind === 1 && choose.below(2) ? ontoPlace(witness, origin, choose, f.aim.alongside) : null;
    // the value's second origin, for a sum of two that each came from somewhere, where the first gives nothing that
    // does it, or half the time when the witness is aimed at again
    const second = compare.also?.[side]?.kind ? compare.also[side] : null;
    const first = second && again && !onto && choose.below(2) ? second : origin;
    // first of all a value that leaves the call's earlier tests of the same place as they went, from either origin, and
    // half the time when the witness is aimed at again, any of them (#2180)
    const kept = onto || !bytesOf || !f.span || (again && choose.below(2)) ? null
      : [first, first === second ? origin : second].filter(each => each?.kind).reduce((found, each) => found ?? keeping(f, branch, witness, each, now, wanted, bytesOf, again ? choose.below : null), null);
    // and where none does, half the time when it's aimed at again, what an earlier test compared the place with at the end
    // of its range, from where the call is brought back to this comparison (detoursOf)
    const end = again && !onto && !kept && bytesOf && f.span && choose.below(2)
      ? atTheEnd(f, branch, witness, [origin, second].filter(each => each?.kind === 1), choose, bytesOf) : null;
    const call = onto ?? kept ?? end ?? withValue(witness, first, now, wanted, side ? compare.a : compare.b, seenAt, again ? choose.below : null)
      ?? (second && first !== second ? withValue(witness, second, now, wanted, side ? compare.a : compare.b, seenAt, again ? choose.below : null) : null);
    if (call) {
      witness.aimed ??= new Map();
      witness.aimed.set(branch.where, (witness.aimed.get(branch.where) ?? 0) + 1);
      return { ...call, witness, onto: onto !== null, back: end !== null, branch, compare, madeAt: witness.madeAt, depth: 0, side };
    }
  }
  // a comparison of nothing a call can change, as of a loop's own count, made on one pass of the loop: another pass that
  // turned off the way to it, sent back onto that way, as the partner's pass of a loop over the characters takes the
  // partner's way of a test of whose turn it is only once it gets that far, and the player's the player's, and where the
  // loop didn't go round again, its end sent back to its start first, as a stage played alone has one character (#2399)
  if (bytesOf && f.span && !originIn(compare) && typeof compare.nth === 'number' && (witness.passed ?? 0) < PASS_TRIES) {
    witness.passed = (witness.passed ?? 0) + 1;
    const parting = partedFrom(f, witness.compares ?? [], compare, bytesOf) ?? roundAgain(f, witness.compares ?? [], compare, bytesOf);
    const call = parting && onTheWay(f, { ...witness, compare: parting.compare }, parting.branch, seenAt, bytesOf, witness.passed > 1 ? choose.below : null, parting?.since, compare.when);
    if (call) return { ...call, witness, onto: false, branch, compare, madeAt: witness.madeAt, depth: 0, pass: { step: parting.step, since: parting.since, before: compare.when } };
  }
  // a value from nowhere the check can change, as what a called function gave back, at this comparison or at an earlier
  // one that led here: the call is made again as it was, asked about the comparisons made inside the call before it,
  // that time the comparison was made, as the loop over the characters makes one each time round (#2185, #2399)
  const looks = f.aim.looks.get(branch.where) ?? 0;
  const answers = bytesOf && f.span ? (witness.compares ?? []).filter(each => each.answered && each.when <= compare.when && branchAfter(f, each.pc, bytesOf)) : [];
  if (answers.length && looks < BENEATH_LOOKS + (f.aim.fresh.get(comparedAt(branch)) ?? 0)) {
    f.aim.looks.set(branch.where, looks + 1);
    const about = choose.below(2) && answers.some(each => each.pc === compare.pc) ? compare : choose.from(answers);
    return { args: witness.args, changed: witness.changed, witness, onto: false, branch, compare, madeAt: witness.madeAt, depth: 0, beneath: { pc: about.pc, nth: about.nth || 1 + (about === compare ? 0 : choose.below(3)) } };
  }
  if (bytesOf && f.span) detoursFrom(f, branch, witness, bytesOf);
  return null;
}

const read = (image, where, bytes) => (bytes === 1 ? image[where] : bytes === 2 ? image.readUInt16LE(where) : image.readUInt32LE(where));
const write = (image, where, bytes, value) => {
  if (bytes === 1) image[where] = value & 0xFF;
  else if (bytes === 2) image.writeUInt16LE(value & 0xFFFF, where);
  else image.writeUInt32LE(value >>> 0, where);
};
// a copy of an image with changes made, as [address, bytes, value]
const withChanges = (image, changes) => {
  const changed = Buffer.from(image);
  for (const [address, bytes, value] of changes) if (inImage(address) >= 0) write(changed, inImage(address), bytes, value);
  return changed;
};

// What a twin's call left that the original's didn't: null when the image it left is the one expected and it gave back
// what the original did, `gave`, or else the first byte that differs, as `memory`, and what each gave back when that
// differs, as `gave`.
function difference(f, ours, gave, expected) {
  const image = Buffer.from(ours.image.buffer, ours.image.byteOffset, ours.image.length);
  const mask = !f.returns ? 0 : f.returns.bits === 32 ? 0xFFFFFFFF : (1 << f.returns.bits) - 1;
  const gaveSame = ((ours.gave ^ gave) & mask) === 0;
  if (gaveSame && image.equals(expected)) return null;
  let where = 0;
  while (where < IMAGE && image[where] === expected[where]) where++;
  return {
    ...(gaveSame ? {} : { gave: { ours: (ours.gave & mask) >>> 0, theirs: (gave & mask) >>> 0 } }),
    ...(where < IMAGE ? { memory: { ...addressAt(where), ours: image[where], theirs: expected[where] } } : {}),
  };
}

/**
 * Calls each function of `functions` in the original and its twin until `calls` calls of it were compared, each
 * call from the memory the last one left. A function is { name, address (odd for Thumb), params, returns, call },
 * `call` the name the module gives what calls its twin.
 * Fills each in with `compared`, `tried`, what couldn't be compared and why (`aside`), and `result` when its twin
 * differed, stopped or never came back, with what that call started from, `began`, for replayCall to make it again.
 * With `memories`, of play (twin-memories.mjs), a function's calls start from its own: the console's memory as it was
 * when the function started in a recording, with the arguments and the stack it had, half of them just as it was and
 * half with what it reads changed, and then a few calls on from what each leaves, as a function called every frame
 * is. A function that never started in play starts from power-on memory or from another function's, one or the other.
 * With `stacked`, twins built with the console's stack each start it where the original's call starts (#1740).
 * With `shapes`, as twin-shapes.mjs's shapesOf makes them from the version's types, a call that left through a
 * pointer the C says points to a struct, where the memory has none, is made again at once with one made up there, a
 * few times, each with another.
 */
export async function compareCalls({ original, twins, start, functions, options, choose, memories = null, bytesOf = null, ruledOut = new Map(), status = null, stacked = false, shapes = null }) {
  const { calls, limit, changes: changing } = options;
  let mirror = Buffer.from(start);
  await twins.start(mirror);
  await original.set(mirror);
  // the addresses of the functions the module has twins of, for a value that is a pointer to code
  const code = functions.map(f => f.address);
  for (const f of functions) Object.assign(f, { compared: 0, tried: 0, aside: { never: 0, left: 0, clocked: 0, code: 0, unbuilt: 0, mismatch: 0, impossible: 0 }, fields: new Map(), good: [], result: null, ran: new Map(), aimedCalls: 0, madeUp: 0, aim: { looks: new Map(), branches: [], witnesses: new Map(), tries: new Map(), seen: new Map(), fresh: new Map(), detours: [], alongside: new Map(), sample: chooser(((options.seed ?? 1) * 0x9E3779B1 ^ f.address) >>> 0) }, tables: { witnesses: new Map(), compared: 0, tried: 0, inside: 0 } });
  let since = 0, lost = 0;
  // with memories of play: whose memory the calls are going on from and which it was, the memory this call starts
  // from, if it starts from one, and the stack the original's calls start on, 0 for the game's own
  let owner = null, based = null, from = null, top = 0;
  // a call to make again at once from the memory it started from, with a struct made up for the pointer it left
  // through, the version's C saying it points to one (twin-shapes.mjs), and the same again with another struct
  let again = null, repeat = null;
  // whether the function's own calls are done, and the calls made again with a table of the cartridge made up go on,
  // each function's as many as a quarter of its calls: only then, so they take none of the calls the others would
  // have been, nor change any of them (#1759)
  let later = false;
  const tables = Math.ceil(calls / TABLES), tablesOn = Boolean(shapes && changing && bytesOf);
  // where the original's calls start on the stack, for twins built with the console's stack, which start there too,
  // and where the original's call puts its stack arguments (#2253), plus what the original's call starts with in the
  // registers a function saves for its caller, and where it goes back to, so a twin's first function pushes what the
  // original's pushes (#1896)
  const about = await original.about();
  let stackTop = about.stack;
  let sp = stacked ? stackTop : 0;
  const onTop = async address => {
    await original.top(top = address);
    stackTop = (await original.about()).stack;
    if (stacked) sp = stackTop;
  };
  for (;;) {
    let open = later ? [] : functions.filter(f => !f.result && f.compared < calls && f.tried < calls * TRIES && !(f.tried >= HOPELESS && !f.compared));
    if (!open.length && !later && tablesOn) {
      later = true;
      again = repeat = null;
      for (const f of functions) if (f.span) f.aim.branches = branchesLeft(f, bytesOf);
    }
    if (later) open = functions.filter(f => !f.result && f.compared >= calls && f.tables.witnesses.size && f.tables.compared < tables && f.tables.tried < tables * TRIES);
    if (!open.length) break;
    let f;
    from = null;
    let retry = (again ?? repeat) && open.includes((again ?? repeat).f) ? again ?? repeat : null;
    again = repeat = null;
    // after the function's own calls: one that read a table in the cartridge, or a pointer that could point into a
    // struct it read, again, most times one that reached a branch with a way no call took yet
    const next = !retry && later ? choose.from(open) : null;
    if (next) {
      const all = [...next.tables.witnesses.values()].flat(), waysLeftAt = new Set(next.aim.branches.map(branch => branch.where));
      const towards = all.filter(witness => witness.ran.some(where => waysLeftAt.has(where)));
      const witness = towards.length && choose.below(4) ? choose.from(towards) : choose.from(all), slot = choose.from(witness.through);
      retry = { ...witness, f: next, base: witness.changed.filter(([address]) => address !== slot.address), slot, depth: 1, tries: 0 };
    }
    // a table made up, or the pointer pointed into the struct it's in (#1767)
    const made = !retry ? null : retry.slot.targets ? [[retry.slot.address, 4, choose.from(retry.slot.targets)]]
      : shapes.makeUp(retry.slot, { image: withChanges(retry.start, retry.base), avoid: retry.avoid, choose, code, cartridge: bytesOf });
    if (!made) retry = null;
    if (retry?.tries + 1 < MADE_AGAIN) repeat = { ...retry, tries: retry.tries + 1 };
    if (retry) f = retry.f;
    else if (later) {
      // no room for the table in that memory
      if (next) next.tables.tried++;
      continue;
    } else if (!memories) {
      if (since >= FRESH_EVERY || lost >= FRESH_AFTER) {
        mirror = Buffer.from(start);
        await original.set(mirror);
        await twins.set(mirror);
        since = lost = 0;
      }
      f = choose.from(open);
    } else {
      // a function goes on a few calls from what its last one left, then another has its turn
      f = owner && open.includes(owner) && choose.below(4) ? owner : choose.from(open);
      if (f !== owner || since >= FRESH_EVERY || lost >= FRESH_AFTER || !choose.below(4)) {
        const own = memories.of(f.address & ~1);
        from = own.length ? choose.from(own) : choose.below(2) ? memories.any(choose) : null;
        mirror = Buffer.from(from ? from.image() : start);
        await original.set(mirror);
        await twins.set(mirror);
        if ((from?.top ?? 0) !== top) await onTop(from?.top ?? 0);
        owner = f;
        based = from;
        since = lost = 0;
      }
    }
    if (later) f.tables.tried++;
    else f.tried++;
    since++;
    // now and then a call aimed at a branch way no call took yet, from the memory a call that reached it started from
    // or the call before it again, with a struct made up for it
    const aim = retry ? { args: retry.args, changed: [...retry.base, ...made], witness: retry, forAim: retry.forAim ?? null }
      : changing && options.aim !== false && f.aim.branches.length && !choose.below(3) ? aimed(f, choose, address => memories?.heldAt?.(address) ?? [], bytesOf) : null;
    if (aim) {
      mirror = Buffer.from(aim.witness.start);
      await original.set(mirror);
      await twins.set(mirror);
      if (aim.witness.top !== top) await onTop(aim.witness.top);
      owner = null;
      based = aim.witness.based;
      from = null;
      since = FRESH_EVERY;
      if (retry && !later) f.madeUp++;
      else if (!retry) f.aimedCalls++;
    }
    const spare = aim ? aim.witness.spare : from?.own ? [0, 1, 2, 3].map(i => from.arg(i) >>> 0) : [];
    // what it's given: made up, or what an earlier call that could be compared was given, as it is or with one changed,
    // since a function that takes one of the game's own things can only be called with those
    let args = aim ? [...aim.args] : f.params.map(type => choose.value(type, code));
    // from its own memory of play, what play gave it, and half the time nothing else: the call play made
    const asPlayed = Boolean(from?.own) && !choose.below(2);
    if (aim) {
      // as the witness was, with the one value changed
    } else if (from?.own) {
      const one = args.length ? choose.below(args.length) : 0, fresh = args[one];
      // a hand-written routine's registers above r3 as play had them, and not words of its stack (#1728)
      args = f.params.map((_, i) => (f.registers && i >= 4 ? from.register(i) : from.arg(i)) >>> 0);
      if (!asPlayed && args.length && !choose.below(4)) args[one] = fresh;
    } else if (f.good.length && args.length && choose.below(10) < 3) {
      const one = choose.below(args.length), fresh = args[one];
      args = [...choose.from(f.good)];
      if (!choose.below(4)) args[one] = fresh;
    }
    // what the function reads, changed: a few of the values it's been seen to read, mostly to numbers it's been seen
    // to compare with, now and then to one more or less than they hold, or to what another of them holds
    const changed = aim ? aim.changed.map(change => [...change]) : [], used = [];
    // but those whose changes kept ending in calls that couldn't be compared, tried again only now and then
    // and never what was made up for a call made again after the function's own
    const madeAt = later && made ? new Set(made.flatMap(([address, bytes]) => Array.from({ length: bytes }, (_, i) => address + i))) : null;
    const fields = [...f.fields.values()].filter(field => (field.lost < BLAMED || !choose.below(50)) && !(madeAt && Array.from({ length: field.bytes }, (_, i) => field.address + i).some(at => madeAt.has(at))));
    // and in a call made again after the function's own with a pointer pointed into its struct, half the time too, as a
    // copy through that pointer can need another value it reads just so, as how much it copies (#1767), and in one with a
    // table of the cartridge made up, as a way can need both a number of the table and a value of the game's (#2534)
    const alongside = Boolean(aim && later && retry?.slot) && changing && fields.length > 0 && choose.below(2) === 0;
    if ((!aim && changing && !asPlayed && fields.length && choose.below(4)) || alongside) {
      // half the time one the function was seen to compare with something, set to what it was compared with
      const wanting = fields.filter(field => field.wants.length);
      for (let n = 1 + choose.below(Math.min(4, fields.length)); n; n--) {
        const field = wanting.length && choose.below(2) ? choose.from(wanting) : choose.from(fields);
        const { address, bytes } = field, kind = choose.below(100), now = read(mirror, inImage(address), bytes);
        used.push(field);
        let value;
        if (field.wants.length && choose.below(100) < 55) value = choose.from(field.wants);
        else if (kind < 15) value = now + (choose.below(2) ? 1 : -1);
        else if (kind < 25) {
          const other = choose.from(fields);
          value = read(mirror, inImage(other.address), other.bytes);
        } else value = choose.value({ bits: bytes * 8, signed: false, pointer: false }, code);
        const mask = bytes === 4 ? 0xFFFFFFFF : (1 << bytes * 8) - 1;
        changed.push([address, bytes, (value & mask) >>> 0]);
      }
    }
    // a function that may read whether the display is in the V-blank, as it keeps the status's address beside its
    // code or a call of it used the hardware, now and then started the other way: in a call the display's status stays
    // as it started, the clock a twin doesn't have stopped on both sides (#1569)
    // A function that keeps the line count's address beside its code starts such a call on a line of the picture,
    // as the console's display is outside the V-blank then (#1729)
    if (!aim && changing && !asPlayed && status !== null && (f.status || f.line) && !choose.below(4)) {
      changed.push([DISPSTAT, 2, status ^ DISPSTAT_VBLANK]);
      if (f.line && !((status ^ DISPSTAT_VBLANK) & DISPSTAT_VBLANK)) changed.push([VCOUNT, 2, choose.below(160)]);
    }
    // A function seen to read what the link port received starts half its calls with other values there, one console's
    // or several's: only the hardware writes them, so no change of the memory gives them, and a link's interrupt goes
    // by them, as by the mark that a packet starts (#1815)
    if (!aim && changing && !asPlayed && f.link && choose.below(2)) {
      for (let n = 0; n < LINKED; n++) if (!choose.below(2)) changed.push([LINK + 2 * n, 2, choose.value({ bits: 16, signed: false, pointer: false }, code)]);
    }
    // from its own memory of play the original has every register as play had it, the ones the twin says it takes
    // nothing in too: a twin that takes fewer arguments than the original reads then differs, and isn't left unchecked
    const startedFrom = mirror;
    const theirs = await original.call({ address: f.address, span: f.span ?? 0, args, changes: changed, limit, spare, unaligned: f.unaligned, gives: f.registers?.gives ?? 0, takes: f.registers?.takes ?? 4, beneath: aim?.beneath ?? null });
    if (theirs.hardware) f.status = true;
    if (theirs.link) f.link = true;
    // a call that made a comparison is a witness to aim from at the branch after it: a few of each, kept as they come,
    // more for one before a branch way no call took, all of a call's sharing one copy of the memory it started from.
    // Once those are kept, a call that made one before a branch way no call took takes a witness's place as often as
    // keeps each of them a fair sample of all such calls, by a chooser of its own, so the calls made are the same
    if (theirs.ended === 0 && options.aim !== false) noteAlongside(f.aim.alongside, theirs);
    // a call aimed by a change to the first value a comparison compared, gone before it: its witness changes the second
    // first every other time it's aimed at again (aimed)
    if (aim?.side === 0 && (theirs.ended === 0 || theirs.ended === 2) && !theirs.compares.some(made => made.pc === aim.compare.pc && (made.nth ?? 1) >= (aim.compare.nth ?? 1))) (aim.witness.short ??= new Set()).add(aim.branch.where);
    if (aim?.branch && !aim.beneath && (theirs.ended === 0 || theirs.ended === 2) && bytesOf && f.span) detoursOf(f, aim, theirs, { start: Buffer.from(startedFrom), changed: changed.map(change => [...change]), args: [...args], top, spare, based }, bytesOf);
    if (aim?.forAim && !aim.branch && theirs.ended === 0 && bytesOf && f.span) {
      const ways = new Map(theirs.ran), { target, targetCompare, onto, root } = aim.forAim;
      const reached = !((ways.get(target.where) ?? 0) & (target.taken ? 2 : 4)) && theirs.compares.findLast(compare => compare.pc === targetCompare.pc);
      if (reached) {
        const call_ = { start: Buffer.from(startedFrom), changed: changed.map(change => [...change]), args: [...args], top, spare, based, stores: theirs.stores, ran: theirs.ran, compares: theirs.compares, loads: theirs.loads, reads: theirs.reads };
        const compares = aroundTarget(f, theirs.compares, reached.when, target.where, bytesOf);
        detours(f, { target, targetCompare, compares, ran: theirs.ran, call: call_, madeAt: theirs.compares.map(compare => compare.pc), depth: aim.forAim.depth ?? 0, onto, root: root ?? aim.witness, anyWay: true }, bytesOf);
      }
    }
    if (aim?.beneath && theirs.ended === 0 && bytesOf && f.span) belowOf(f, aim, theirs, { start: Buffer.from(startedFrom), changed: changed.map(change => [...change]), args: [...args], top, spare, based }, choose, bytesOf);
    if (theirs.ended === 0 && changing && options.aim !== false && bytesOf && f.span) {
      let call = null;
      for (const compare of theirs.compares) {
        const kept = f.aim.witnesses.get(compare.pc) ?? [];
        const wanted = f.aim.branches.some(branch => branch.where > compare.pc && branch.where - compare.pc <= 8);
        const room = wanted ? WITNESSES : 2, seen = (f.aim.seen.get(compare.pc) ?? 0) + 1;
        if (wanted) f.aim.seen.set(compare.pc, seen);
        let slot = kept.length < room ? kept.length : -1;
        if (slot < 0 && wanted) {
          // a call whose store was moved onto a place it then compared is always one, as the next aim goes from it
          const at = f.aim.sample.below(aim?.onto ? room : seen);
          if (at < room) slot = at;
        }
        if (slot < 0) continue;
        if (slot < kept.length) f.aim.fresh.set(compare.pc, (f.aim.fresh.get(compare.pc) ?? 0) + 1);
        call ??= { start: Buffer.from(startedFrom), changed: changed.map(change => [...change]), args: [...args], top, spare, based, stores: theirs.stores, madeAt: theirs.compares.map(made => made.pc), compares: theirs.compares, ran: theirs.ran, loads: theirs.loads, reads: theirs.reads };
        kept[slot] = { ...call, compare };
        f.aim.witnesses.set(compare.pc, kept);
        // and the next call is aimed from it, at the way the moved store was for, before anything else
        const open = aim?.onto && f.aim.branches.find(branch => branch.where === aim.branch.where && branch.taken === aim.branch.taken);
        if (open && compare.pc === aim.compare.pc) {
          f.aim.detours.push({ witness: kept[slot], branch: open, target: open, targetCompare: compare, madeAt: call.madeAt, depth: 0, first: true, onto: false });
        }
      }
    }
    const expected = Buffer.from(mirror);
    for (const [address, bytes, value] of changed) if (inImage(address) >= 0) write(expected, inImage(address), bytes, value);
    // each value it read, by what it held: one that was compared with something is worth setting to that, and to
    // the numbers beside it
    const holding = new Map();
    for (const [address, bytes] of theirs.reads) {
      if (f.fields.size < 2048 && !f.fields.has(address * 8 + bytes)) f.fields.set(address * 8 + bytes, { address, bytes, lost: 0, wants: [] });
      const field = f.fields.get(address * 8 + bytes);
      if (!field) continue;
      const value = read(expected, inImage(address), bytes);
      if (!holding.has(value)) holding.set(value, []);
      holding.get(value).push(field);
    }
    // each comparison once, however often a loop made it, and for the first few values that held what it compared
    const seen = new Set();
    for (const [one, other] of theirs.pairs) {
      if (seen.has(one * 0x100000000 + other) || seen.size >= 512) continue;
      seen.add(one * 0x100000000 + other);
      for (const [held, wanted] of [[one, other], [other, one]]) {
        for (const field of (holding.get(held) ?? []).slice(0, 8)) {
          const mask = field.bytes === 4 ? 0xFFFFFFFF : (1 << field.bytes * 8) - 1;
          for (const near of [wanted, wanted + 1, wanted - 1]) {
            const value = (near & mask) >>> 0;
            if (field.wants.includes(value)) continue;
            if (field.wants.length < 24) field.wants.push(value);
            else field.wants[choose.below(24)] = value;
          }
        }
      }
      choose.meet(other);
    }
    const aside = () => {
      for (const field of used) field.lost++;
      lost++;
    };
    for (const value of theirs.numbers) {
      choose.meet(value);
      choose.place(value);
    }
    if (theirs.ended !== 0) {
      // the original didn't come back, or left what a twin can follow: nothing to compare, and it's taken back
      if (theirs.ended === 1) f.aside.never++;
      else if (theirs.ended === 3) f.aside.clocked++;
      else if (theirs.ended === 4) f.aside.code++;
      else {
        f.aside.left++;
        f.leftFor ??= theirs.leftFor;
        // through a pointer the version's C says points to a struct, where the memory has none: at once again, with
        // one made up there, the same for the original and the twin
        const slot = shapes && changing && (retry?.depth ?? 0) < MADE_UP ? shapes.leftThrough({ reads: theirs.reads, image: expected, leftFor: theirs.leftFor }) : null;
        if (slot) {
          again = {
            f, start: startedFrom, args, base: changed.filter(([address]) => address !== slot.address), slot, top, spare, based,
            avoid: new Set(theirs.reads.map(([address]) => address & ~3)), depth: (retry?.depth ?? 0) + 1, tries: 0,
            forAim: retry?.forAim ?? (aim?.branch && !aim.beneath ? { target: aim.branch, targetCompare: aim.compare, madeAt: aim.madeAt, depth: aim.depth ?? 0, onto: aim.onto, root: aim.root ?? aim.witness } : null),
          };
          // what was changed for it led it to where a struct is made up for it now, so it isn't held against those values
          lost++;
          continue;
        }
      }
      aside();
      continue;
    }
    // a call that went a way the game never takes, as its unreachable.json says, started from what the game never has:
    // it's taken back, and isn't compared (#1536)
    if (ruledOut.size && theirs.ran.some(([where, ways]) => (ruledOut.get(where) === TAKEN && ways & WENT_ELSEWHERE) || (ruledOut.get(where) === NOT_TAKEN && ways & WENT_ON))) {
      f.aside.impossible++;
      await original.undo();
      aside();
      continue;
    }
    // the pointers to the game's own structs in the cartridge it read, which no change to the work memory varies: for
    // the same call to be made again with one of them pointing to a struct made up in the work memory, once it's
    // compared; and the pointers to numbers or pointers in the structs it read, for it to be made again with one of
    // them pointing into one of those structs, as a copy through it then writes over one (#1767)
    const through = tablesOn && (retry?.depth ?? 0) < MADE_UP ? [...shapes.readThrough({ reads: theirs.reads, image: expected, tableReads: theirs.tableReads, cartridge: bytesOf, pairs: theirs.pairs }), ...shapes.pointsInto({ reads: theirs.reads, image: expected })] : [];
    for (const run of theirs.runs) run.bytes.copy(expected, run.at);
    // a hand-written routine that takes r4 and up starts with those in them (#1728)
    const begins = stacked && about && { kept: about.kept.map((value, i) => (f.registers && 4 + i < f.params.length ? args[4 + i] ?? 0 : value)), back: about.back };
    const stackArgs = (f.registers?.takes ?? 4) > 4 ? [] : args.slice(4, 20);
    const ours = await twins.call(f.call, args, changed, sp, begins, stackTop, stackArgs);
    const call = { number: f.compared + f.tables.compared + 1, args, changed, hardware: theirs.hardware, ...(based ? { from: { recording: based.recording, frame: based.frame, calls: since - 1 } } : {}) };
    // what this call started from, kept when it's the one the function's calls end at, to be made again by itself (#2069)
    const began = () => ({ start: startedFrom, top, spare, sp, stackTop, begins: begins || null });
    if (ours.never) {
      f.result = { kind: 'never', ...call };
      f.began = began();
      mirror = expected;
      await twins.start(mirror);
      continue;
    }
    if (ours.stopped === 'unbuilt' || ours.stopped === 'mismatch') {
      // nothing to compare: the twin calls what isn't built, or the check gave it a pointer to a function of another kind
      f.aside[ours.stopped]++;
      if (ours.unbuilt) f.unbuilt ??= ours.unbuilt;
      await original.undo();
      await twins.set(mirror);
      aside();
      continue;
    }
    mirror = expected;
    if (ours.stopped) {
      f.result = { kind: 'stopped', why: ours.stopped, ...call };
      f.began = began();
      await twins.set(mirror);
      continue;
    }
    const unlike = difference(f, ours, theirs.gave, expected);
    if (!unlike) {
      if (later) {
        f.tables.compared++;
        if (retry?.slot?.targets) f.tables.inside++;
      } else f.compared++;
      lost = 0;
      for (const field of used) field.lost = 0;
      if (f.good.length < 32) f.good.push(args);
      else f.good[choose.below(32)] = args;
      if (f.returns) choose.gave(theirs.gave);
      // the original's own instructions this call ran, and the ways each went on: only a call compared counts
      for (const [where, ways] of theirs.ran) f.ran.set(where, (f.ran.get(where) ?? 0) | ways);
      // a call that read a table in the cartridge: during the function's own calls kept, a few of each set of the
      // branches with a way no call took yet it reached, to be made again with the table made up after them; and
      // after them, made again at once, through what it read, most times when it reached such a branch, as what it read
      // there may be what the table decides, and now and then otherwise
      const reached = theirs.ran.filter(([where]) => f.aim.branches.some(branch => branch.where === where)).map(([where]) => where);
      if (through.length && !later) {
        const key = reached.join();
        // a set none of whose branches has a way no call took any more gives its place to a new one (#1767)
        if (!f.tables.witnesses.has(key) && f.tables.witnesses.size >= TABLE_SETS && reached.length) {
          const open = new Set(f.aim.branches.map(branch => branch.where));
          const done = [...f.tables.witnesses.keys()].find(set => !set.split(',').some(where => open.has(Number(where))));
          if (done !== undefined) f.tables.witnesses.delete(done);
        }
        const kept = f.tables.witnesses.get(key) ?? [];
        if (kept.length < TABLE_WITNESSES && (kept.length || f.tables.witnesses.size < TABLE_SETS)) {
          kept.push({ start: Buffer.from(startedFrom), args, changed: changed.map(change => [...change]), top, spare, based, through, ran: theirs.ran.map(([where]) => where), avoid: new Set(theirs.reads.map(([address]) => address & ~3)) });
          f.tables.witnesses.set(key, kept);
        }
      } else if (through.length && !again && (reached.length ? choose.below(4) : !choose.below(4))) {
        const slot = choose.from(through);
        again = {
          f, start: startedFrom, args, base: changed.filter(([address]) => address !== slot.address), slot, top, spare, based,
          avoid: new Set(theirs.reads.map(([address]) => address & ~3)), depth: (retry?.depth ?? 0) + 1, tries: 0,
        };
      }
      // now and then, the branch ways no call took yet, to aim calls at
      if (bytesOf && f.span && (aim || f.compared === AIM_AFTER || f.compared % AIM_EVERY === 0)) f.aim.branches = branchesLeft(f, bytesOf);
      continue;
    }
    f.result = { kind: 'differs', ...call, ...unlike };
    f.began = began();
    await twins.set(mirror);
  }
  twins.stop();
  if (top) await original.top(0);
}

/**
 * One call again, by itself: the call a run's calls of `f` ended at, from what it started from, `kept`, as
 * compareCalls leaves it in a function's `result` and `began`: { number, args, changed, from, start, top, spare, sp,
 * begins }. The original and the twin, as it's built now, each make that call from that memory, and what they leave is
 * compared as compareCalls compares it. `limit` and `seconds` are as DEFAULTS has them, and `stacked` whether the
 * twins are built with the console's stack.
 * Answers { kind, line }, as outcome does: 'differs', 'never' or 'stopped' with the line a run says of that call,
 * 'same' when the twin now leaves what the original does, 'unchecked' when the twin calls what isn't built, and
 * 'stale' when the original's call doesn't start or end as it did in the run, so the call kept isn't that call any more.
 */
export async function replayCall({ original, twins, f, kept, limit = DEFAULTS.limit, seconds = DEFAULTS.seconds, stacked = false }) {
  const { args, changed, spare = [], top = 0 } = kept;
  const call = { number: kept.number, args, changed, ...(kept.from ? { from: kept.from } : {}) };
  const said = result => outcome({ ...f, result: { ...call, ...result } }, { calls: 1, seconds });
  await twins.start(kept.start);
  await original.set(kept.start);
  await original.top(top);
  try {
    // the stack the original's call starts on now, which is the one the twin's was started on then
    const nowStack = (await original.about()).stack;
    if ((stacked ? nowStack : 0) !== (kept.sp ?? 0)) return { kind: 'stale', line: 'the original\'s call doesn\'t start on the stack it started on in the run' };
    const theirs = await original.call({ address: f.address, span: f.span ?? 0, args, changes: changed, limit, spare, unaligned: f.unaligned, gives: f.registers?.gives ?? 0, takes: f.registers?.takes ?? 4 });
    if (theirs.ended !== 0) return { kind: 'stale', line: 'the original\'s call doesn\'t come back as it did in the run' };
    const expected = withChanges(kept.start, changed);
    for (const run of theirs.runs) run.bytes.copy(expected, run.at);
    const stackArgs = (f.registers?.takes ?? 4) > 4 ? [] : args.slice(4, 20);
    const ours = await twins.call(f.call, args, changed, kept.sp ?? 0, kept.begins ?? null, kept.stackTop ?? nowStack, stackArgs);
    if (ours.never) return said({ kind: 'never', hardware: theirs.hardware });
    if (ours.stopped === 'unbuilt' || ours.stopped === 'mismatch') {
      return { kind: 'unchecked', line: `${callText(f.name, call)}: ${ours.stopped === 'unbuilt' ? `the twin calls ${ours.unbuilt}, which nothing built is the twin of` : 'a call through a pointer met a function that takes or gives something else, which WebAssembly stops'}.` };
    }
    if (ours.stopped) return said({ kind: 'stopped', why: ours.stopped, hardware: theirs.hardware });
    const unlike = difference(f, ours, theirs.gave, expected);
    if (unlike) return said({ kind: 'differs', hardware: theirs.hardware, ...unlike });
    return { kind: 'same', line: `${callText(f.name, call)}: the twin leaves the same memory as the original${f.returns ? ' and gives back the same' : ''}.` };
  } finally {
    twins.stop();
    if (top) await original.top(0);
  }
}

/**
 * What the calls compared left out of a function of the original: `bytes` are the function's, `address` where it is,
 * `ran` a Map of each of its instructions that ran to the ways it went on, as call.c says them, and `ruledOut` the
 * branch ways the game's unreachable.json says can't happen (../lib/played.mjs). Answers { total, left }: how many
 * instructions and branch ways it has, and each that never ran, as [address, 'never ran', 'never taken' or
 * 'always taken']. Its instructions are found from its start through both ways of every branch, from where it
 * ran, and from each word of it that isn't an instruction and holds an address inside it, as the table of a switch
 * does, so a case no call reached is seen as left out.
 */
export function pathsLeft(bytes, address, ran, ruledOut = new Map(), modes = null) {
  // a twin of a run (#1708) has its pieces each read as the code it is: an ARM one by itself, and Thumb ones next to
  // each other together, as a long jump goes from one to another
  const stretches = [];
  for (const [offset, arm] of modes ?? [[0, null]]) {
    if (stretches.length && !arm && !stretches.at(-1).arm) continue;
    if (stretches.length) stretches.at(-1).end = offset;
    stretches.push({ from: offset, end: bytes.length, arm });
  }
  const found = { instructions: new Set(), branches: new Set() };
  for (const { from, end, arm } of stretches) {
    const got = stretchPaths(bytes.subarray(from, end), address + from, ran, ruledOut, arm);
    for (const offset of got.instructions) found.instructions.add(from + offset);
    for (const offset of got.branches) found.branches.add(from + offset);
  }
  return waysLeft(found, address, ran, ruledOut);
}

// the instructions and branches of one stretch of code, as pathsLeft says, `arm` true or false when its pieces say
// which, and null for code whose bytes have to say it
function stretchPaths(bytes, address, ran, ruledOut, arm) {
  const seeds = new Set([...ran.keys()].map(where => where - address).filter(offset => offset >= 0 && offset < bytes.length));
  // a way the game never takes isn't followed, so what only it reaches isn't asked for (#1536)
  const never = new Map([...ruledOut].filter(([where]) => where >= address && where < address + bytes.length).map(([where, way]) => [where - address, way]));
  const wordAt = offset => (bytes[offset] | bytes[offset + 1] << 8 | bytes[offset + 2] << 16 | bytes[offset + 3] << 24) >>> 0;
  const isArm = arm ?? (bytes.length >= 16 && bytes.length % 4 === 0 && looksLikeArm([0, 4, 8, 12].map(wordAt)));
  let found;
  for (;;) {
    found = instructionsOf(bytes, [...seeds], never, { longJumps: true, arm });
    const poolLoads = new Set();
    if (!isArm) {
      for (const pc of found.instructions) {
        if (pc + 2 > bytes.length) continue;
        const op = bytes[pc] | bytes[pc + 1] << 8;
        if ((op & 0xF800) !== 0x4800) continue;
        const pool = (((address + pc + 4) & ~3) + ((op & 0xFF) << 2)) - address;
        if (pool >= 0 && pool + 4 <= bytes.length) poolLoads.add(pool);
      }
    }
    const before = seeds.size;
    for (let word = (4 - address % 4) % 4; word + 4 <= bytes.length; word += 4) {
      if (found.instructions.has(word) || found.instructions.has(word + 2)) continue;
      const raw = wordAt(word);
      const target = ((raw & ~1) >>> 0) - address;
      if (target <= 0 || target >= bytes.length || found.instructions.has(target)) continue;
      // a literal pool word loaded by pc-relative ldr that points to an aligned word table of in-function addresses
      // is the switch table's base address, not a case entry (#2611)
      if (poolLoads.has(word) && (raw & 1) === 0 && ((address + target) & 3) === 0 && target + 4 <= bytes.length) {
        const entry = (wordAt(target) & ~1) >>> 0;
        if (entry > address && entry < address + bytes.length) continue;
      }
      seeds.add(target);
    }
    if (seeds.size === before) break;
  }
  return found;
}

/** What a call was, in words: its number, what it was given, the memory of play it started from or went on from, if
 *  there was one, and what was changed for it. */
export function callText(name, { number, args, changed, from }) {
  const set = changed.length ? `, after ${changed.map(([address, bytes, value]) => `${at(address)} was set to 0x${value.toString(16).toUpperCase().padStart(bytes * 2, '0')}`).join(' and ')}` : '';
  const played = !from ? '' : `, ${from.calls ? `${count(from.calls)} call${from.calls === 1 ? '' : 's'} on ` : ''}from the memory of ${from.recording} at frame ${count(from.frame)}`;
  return `call ${count(number)}, ${name}(${args.map(at).join(', ')})${played}${set}`;
}

/** What a function's check came to, as { kind, line }: `kind` is 'same', 'differs', 'never', 'stopped', 'few' or
 *  'unchecked', and `line` what to say after its address and name. */
// what the calls made again after a function's own were made again with (#1759, #1767)
const madeAgain = ({ compared, inside }) => (!inside ? 'a table in the cartridge, with it made up in the work memory'
  : inside === compared ? 'a pointer in a struct, with it pointed into that struct'
    : `a table in the cartridge, with it made up in the work memory, or, ${count(inside)} of them, a pointer in a struct, with it pointed into that struct`);

export function outcome(f, { calls, seconds }) {
  const byte = value => `0x${value.toString(16).toUpperCase().padStart(2, '0')}`;
  const hardware = f.result?.hardware ? ` The original used the hardware's register at ${at(f.result.hardware)} in this call, which a twin has to do through the kit.` : '';
  if (f.result?.kind === 'differs') {
    const gave = f.result.gave ? `the twin gave back ${at(f.result.gave.ours)} and the original ${at(f.result.gave.theirs)}${f.registers ? ` in r${f.registers.gives}, as its comment's ${f.registers.text} works it out` : ''}` : null;
    const memory = f.result.memory ? `at ${at(f.result.memory.address)}, in ${f.result.memory.name}, the twin left ${byte(f.result.memory.ours)} and the original ${byte(f.result.memory.theirs)}` : null;
    return { kind: 'differs', line: `${callText(f.name, f.result)}: ${[memory, gave].filter(Boolean).join(', and ')}.${hardware}` };
  }
  if (f.result?.kind === 'gives') return { kind: 'differs', line: `the twin gives back nothing, while the original gives back what its callers use: the call at ${at(f.result.call)} reads r0 after it.` };
  if (f.result?.kind === 'never') return { kind: 'never', line: `${callText(f.name, f.result)}: the original came back and the twin was still going after ${seconds} second${seconds === 1 ? '' : 's'}.` };
  if (f.result?.kind === 'stopped') return { kind: 'stopped', line: `${callText(f.name, f.result)}: the original came back and the twin stopped (${f.result.why}).${hardware}` };
  if (f.compared >= calls) return { kind: 'same', line: `${count(f.compared)} calls${f.aimedCalls ? `, ${count(f.aimedCalls)} of them aimed at a branch way no call had taken` : ''}${f.madeUp ? `, ${count(f.madeUp)} given a struct made up where a pointer led to none` : ''}${f.tables?.compared ? `, and ${count(f.tables.compared)} after them made again from calls that read ${madeAgain(f.tables)}` : ''}` };
  // what kept the rest from being compared, the most common first
  const why = Object.entries({
    unbuilt: `the twin calls ${f.unbuilt}, which nothing built is the twin of`,
    left: `the original left for ${at(f.leftFor ?? 0)}, where a twin can't follow`,
    never: 'the original itself didn\'t come back',
    clocked: 'a DMA the console\'s clock started wrote memory in the middle of the original\'s call, which a twin has no clock for',
    code: 'the original ran code in the work memory that the check had changed a value of, which a twin, having that code as C, can\'t follow',
    mismatch: 'a call through a pointer met a function that takes or gives something else, which WebAssembly stops',
    impossible: 'the original went a way the game never takes, as its unreachable.json says, from what the game never has',
  }).filter(([key]) => f.aside[key]).sort(([a], [b]) => f.aside[b] - f.aside[a]).map(([key, text]) => `${text} (${count(f.aside[key])} calls)`).join(', and ');
  if (!f.compared) return { kind: 'unchecked', line: `no call could be compared: ${why}.` };
  return { kind: 'few', line: `only ${count(f.compared)} of ${count(calls)} calls could be compared, all the same: ${why}.` };
}

// What one Thumb instruction does with r0: reads it, writes it without reading it, ends what can be followed
// (a branch, a call, a return or a swi), or neither. A call to a function its caller reads r0 after, before anything
// writes it, gives back a value: so the console's compiler wrote, which never reads r0 after a function that gives
// back nothing.
function withR0(op) {
  const reg = (n, r) => r === 0 ? n : null;
  const touch = (reads, writes) => (reads.includes(0) ? 'reads' : writes.includes(0) ? 'writes' : null);
  if (op >> 11 === 3) return touch([op >> 3 & 7, ...(op & 0x400 ? [] : [op >> 6 & 7])], [op & 7]);   // add, sub
  if (op >> 13 === 0) return touch([op >> 3 & 7], [op & 7]);                                          // shifts
  if (op >> 13 === 1) {                                                                                 // mov, cmp, add, sub #
    const kind = op >> 11 & 3, rd = op >> 8 & 7;
    return kind === 0 ? touch([], [rd]) : kind === 1 ? touch([rd], []) : touch([rd], [rd]);
  }
  if (op >> 10 === 0x10) {                                                                              // the ALU's
    const kind = op >> 6 & 15, rd = op & 7, rs = op >> 3 & 7;
    return touch([rs, ...(kind === 9 || kind === 15 ? [] : [rd])], [8, 10, 11].includes(kind) ? [] : [rd]);
  }
  if (op >> 10 === 0x11) {                                                                              // high registers, bx
    const kind = op >> 8 & 3, rd = (op & 7) | (op >> 4 & 8), rs = op >> 3 & 15;
    if (kind === 3) return rs === 0 ? 'reads' : 'ends';
    return kind === 0 ? touch([rd, rs], [rd]) : kind === 1 ? touch([rd, rs], []) : touch([rs], [rd]);
  }
  if (op >> 11 === 9) return touch([], [op >> 8 & 7]);                                                 // ldr from the pool
  if (op >> 12 === 5) {                                                                                 // ldr, str by register
    const loads = op & 0x200 ? (op & 0xC00) !== 0 : (op & 0x800) !== 0;
    return touch([op >> 6 & 7, op >> 3 & 7, ...(loads ? [] : [op & 7])], loads ? [op & 7] : []);
  }
  if (op >> 13 === 3 || op >> 12 === 8) {                                                              // ldr, str by a number
    const loads = (op & 0x800) !== 0;
    return touch([op >> 3 & 7, ...(loads ? [] : [op & 7])], loads ? [op & 7] : []);
  }
  if (op >> 12 === 9) return (op & 0x800) ? touch([], [op >> 8 & 7]) : touch([op >> 8 & 7], []);    // ldr, str on the stack
  if (op >> 12 === 10) return touch([], [op >> 8 & 7]);                                                // add pc or sp
  if ((op & 0xFF00) === 0xB000) return null;                                                           // the stack moved
  if ((op & 0xF600) === 0xB400) {                                                                       // push, pop
    if (op & 0x800) return op & 1 ? 'writes' : op & 0x100 ? 'ends' : null;
    return op & 1 ? 'reads' : null;
  }
  if (op >> 12 === 12) return (op & 0x800) ? touch([op >> 8 & 7], op & 1 ? [0] : []) : touch([op >> 8 & 7, ...(op & 1 ? [0] : [])], []);
  return 'ends';
}

/**
 * Whether the original's functions give back what their callers use: `bytes` are the cartridge's and `functions`
 * the code map's Thumb functions, as { address, size }. Answers a function of a function's address: the address of a
 * call to it whose caller reads r0 after it, or null.
 */
export function givesBackUsed(bytes, functions) {
  const u16 = address => bytes[address - CARTRIDGE] | bytes[address - CARTRIDGE + 1] << 8;
  const inside = address => address >= CARTRIDGE && address + 2 <= CARTRIDGE + bytes.length;
  let used = null;
  return target => {
    if (!used) {
      used = new Map();
      for (const { address, size } of functions) {
        const end = address + size;
        for (let pc = address; pc + 4 <= end && inside(pc + 2); pc += 2) {
          const hi = u16(pc), lo = u16(pc + 2);
          if ((hi & 0xF800) !== 0xF000 || (lo & 0xF800) !== 0xF800) continue;
          const offset = ((hi & 0x7FF) << 21 >> 9) | (lo & 0x7FF) << 1;
          const callee = (pc + 4 + offset) >>> 0;
          if (used.has(callee)) continue;
          for (let at = pc + 4, n = 0; n < 16 && at + 2 <= end && inside(at); at += 2, n++) {
            const did = withR0(u16(at));
            if (did === 'reads') used.set(callee, pc);
            if (did) break;
          }
        }
      }
    }
    return used.get(target & ~1) ?? null;
  };
}

/**
 * Checks the twins of one file.
 *   original, start: what calls the original and the memory to start from, as openOriginal gives them
 *   copy: the contributor's copy, whose cartridge the twins read their data from
 *   file: the file, and build: what builds it, as openBuild gives it, or else root, includes, files, console and
 *     shifts, which openBuild takes
 *   only: the address of the one function to check, or null for every twin of the file
 *   addressOf(name): where the console keeps a value, or the original a function, or null
 *   isArm(address): whether the original's function there is ARM code
 *   memories: memories of play for the calls to start from, as openMemories gives them, or none
 *   givesBack(address): the address of a call to the original's function there whose caller uses what it gives back,
 *     as givesBackUsed answers, or null: a twin that gives back nothing differs from such a function
 *   typesOf(file): the file's types as the console's compiler lays them out (twin-shapes.mjs typesOfFile), for calls
 *     that leave through a pointer to a struct the memory has none of to be made again with one made up, or none
 *   options: as DEFAULTS
 *   replay: with `only`, the one call of that function to make again by itself, as a function's `began` gives it,
 *     and nothing else is called (#2069)
 * Answers { error }, when it didn't build, { missing }, the values with no address, or { functions }, each with its
 * `kind` and `line` as outcome gives them, and those with no address as { name, address: null }. A function whose
 * twin differed, stopped or never came back has what that call started from too, `began`: { number, args, changed,
 * from, start, top, spare, sp, begins }, `start` the console's memory as the call began. With `replay`, the one
 * function has the `kind` and `line` replayCall gives, and `replayed`.
 */
const PROVEN_CACHE_V = 1;

function provenCacheKey({ originalSha1, romSlice, reachHash, options, memoriesKey, stacked, ruledOut, address, span, givesBackCall, f }) {
  const h = createHash('sha256');
  h.update(JSON.stringify([
    PROVEN_CACHE_V, originalSha1 ?? null, reachHash ?? null,
    options.calls, options.seed, options.frames, options.limit, options.aim !== false,
    memoriesKey ?? null, Boolean(stacked),
    address, span, givesBackCall ?? null,
    Boolean(f.status), Boolean(f.line), Boolean(f.unaligned), f.modes ?? null, f.run ?? null,
  ]));
  h.update('\0rom\0').update(romSlice);
  if (ruledOut.size && span > 0) {
    const relevant = [...ruledOut].filter(([where]) => where >= address && where < address + span).sort(([a], [b]) => a - b);
    h.update('\0out\0').update(JSON.stringify(relevant));
  }
  return h.digest('hex');
}

function openProvenCache(game) {
  const dir = join(LOCAL, 'twin', 'proven-cache', ...game.split('/'));
  return {
    get(keyHex, digest) {
      const file = join(dir, `${keyHex}.json`);
      if (!existsSync(file)) return null;
      try {
        const entry = JSON.parse(readFileSync(file, 'utf8'));
        if (entry?.v === PROVEN_CACHE_V && entry.digest === digest && entry.result?.whole === true && entry.result?.kind === 'same') {
          return entry.result;
        }
      } catch {}
      return null;
    },
    set(keyHex, digest, result) {
      if (!result || result.kind !== 'same' || !result.whole || result.runs) return;
      try {
        mkdirSync(dir, { recursive: true });
        writeFileSync(join(dir, `${keyHex}.json`), JSON.stringify({ v: PROVEN_CACHE_V, digest, result }));
      } catch {}
    },
  };
}

export async function checkFile({ original, start, copy, file, root = dirname(file), includes = [dirname(file)], files = [], console: id = 'gba', shifts = [], build = openBuild({ root, includes, files, console: id, shifts }), only = null, addressOf, isArm = () => false, memories = null, sizeOf = () => null, runOf = () => null, ruledOut = new Map(), givesBack = () => null, typesOf = null, earlier = () => [], options = {}, seed = options.seed ?? DEFAULTS.seed, replay = null, provenCache = null, originalSha1 = null }) {
  const all = { ...DEFAULTS, ...options };
  const built = await build.link({ file, only, addressOf });
  if (built.error) return { error: built.error };
  if (built.missing.length) return { missing: built.missing };
  const { twins, unknown } = built.unit;
  const functions = built.calls.map(f => {
    // a twin of a run is called with the run as its own code, each piece of it read as the code it is (#1708)
    const run = f.address >= CARTRIDGE ? runOf(f) : null;
    const span = run ? Math.max(sizeOf(f.address) ?? 0, run.at(-1).address + run.at(-1).size - f.address) : (f.address >= CARTRIDGE && sizeOf(f.address)) || 0;
    const modes = run ? run.map(piece => [piece.address - f.address, isArm(piece.address)]) : null;
    return { ...f, address: f.address | (isArm(f.address) ? 0 : 1), span, ...(run ? { run: run.map(piece => piece.address), modes } : {}), unaligned: twins.find(twin => twin.name === f.name)?.unaligned === true };
  });
  let rom = null;
  const cartridge = (address, size) => (rom ??= readFileSync(copy)).subarray(address - CARTRIDGE, address - CARTRIDGE + size);
  const cachedByAddress = new Map();
  const digestByAddress = new Map();
  if (functions.length) {
    const registers = await original.registers();
    // a function whose code keeps the display status's address beside it reads whether the display is in the V-blank
    for (const f of functions) {
      f.status = f.span > 0 && holdsWord(cartridge(f.address & ~1, f.span), DISPSTAT);
      f.line = f.span > 0 && holdsWord(cartridge(f.address & ~1, f.span), VCOUNT);
    }
    const runner = new Twins({ module: built.module, copy, seconds: all.seconds, registers, stacked: build.stacked === true });
    // one call again, and nothing else
    if (replay && only !== null) {
      try {
        const [f] = functions;
        return { functions: [{ name: f.name, address: f.address & ~1, replayed: true, ...(await replayCall({ original, twins: runner, f, kept: replay, limit: all.limit, seconds: all.seconds, stacked: build.stacked === true })) }] };
      } finally {
        runner.stop();
      }
    }
    const useCache = Boolean(provenCache && !replay && all.changes !== false && built.reachHashes && originalSha1);
    const toRun = [];
    for (const f of functions) {
      const addr = f.address & ~1;
      const reachHash = built.reachHashes?.get(f.call) ?? null;
      if (useCache && reachHash) {
        const romSlice = f.span > 0 ? cartridge(addr, f.span) : Buffer.alloc(0);
        const digest = provenCacheKey({
          originalSha1, romSlice, reachHash, options: all, memoriesKey: memories?.key ?? null,
          stacked: build.stacked === true, ruledOut, address: addr, span: f.span,
          givesBackCall: f.returns ? null : givesBack(addr), f,
        });
        digestByAddress.set(addr, digest);
        const hit = provenCache.get(hex(addr), digest);
        if (hit) {
          cachedByAddress.set(addr, hit);
          continue;
        }
      }
      toRun.push(f);
    }
    try {
      if (toRun.length) {
        // the file's types as the console's compiler lays them out, for structs made up where a pointer leads to none
        const types = typesOf ? await typesOf(file) : null;
        const shapes = types && !types.error ? shapesOf(types, addressOf) : null;
        await compareCalls({ original, twins: runner, start, functions: toRun, options: all, choose: chooser(seed), memories, bytesOf: (address, size) => cartridge(address, size), ruledOut, status: registers.readUInt16LE(DISPSTAT - 0x04000000), stacked: build.stacked === true, shapes });
      }
    } finally {
      runner.stop();
    }
  }
  // a twin that gives back nothing, of a function whose callers use what it gives back, differs whatever the memory
  for (const f of functions) {
    if (cachedByAddress.has(f.address & ~1)) continue;
    const call = f.returns ? null : givesBack(f.address & ~1);
    if (call !== null) f.result = { kind: 'gives', call };
  }
  const asked = name => matchesOnly(only, twins.find(twin => twin.name === name).address);
  return {
    functions: [
      ...functions.map(f => {
        const addr = f.address & ~1;
        if (cachedByAddress.has(addr)) {
          return { ...cachedByAddress.get(addr), cached: true };
        }
        const entry = {
          name: f.name, address: addr, line: f.line, compared: f.compared, ...(f.run ? { run: f.run } : {}),
          // the call its twin differed at, stopped at or never came back from, with what it started from (#2069)
          ...(f.began && f.result?.number ? { began: { number: f.result.number, args: f.result.args, changed: f.result.changed, ...(f.result.from ? { from: f.result.from } : {}), ...f.began } } : {}),
          ...whole(f, outcome(f, all), cartridge, ruledOut, earlier(addr), seed),
        };
        if (provenCache && digestByAddress.has(addr) && entry.kind === 'same' && entry.whole && !entry.runs) {
          provenCache.set(hex(addr), digestByAddress.get(addr), {
            name: entry.name, address: entry.address, line: entry.line, compared: entry.compared,
            ...(entry.run ? { run: entry.run } : {}), kind: 'same', whole: true,
          });
        }
        return entry;
      }),
      ...twins.filter(twin => twin.address === null && only === null).map(twin => ({ name: twin.name, address: null, line: twin.line })),
      ...unknown.filter(asked).map(name => ({ name, address: twins.find(twin => twin.name === name).address, kind: 'unchecked', line: 'the check can\'t read what it takes and gives back.' })),
    ],
  };
}

// a function found the same, with whether its calls took every path of the original's, which is what makes it a
// proof: `whole`, and after its line what they left out. With the runs of other seeds before it, of the same twin and
// original, `earlier`, each { seed, calls, ran }, one whose calls alone didn't take every path is whole when theirs
// and its together did, its `runs` each one's [seed, calls]; and one not whole alone gives the ways it took, `ran`, for
// them to be kept (#1768)
function whole(f, found, cartridge, ruledOut, earlier = [], seed = DEFAULTS.seed) {
  if (found.kind !== 'same') return found;
  if (!f.span) return { ...found, whole: false, line: `${found.line}, but the code map has no function there, so which of its paths ran can't be said, and it isn't proven` };
  const bytes = cartridge(f.address & ~1, f.span);
  const { total, left } = pathsLeft(bytes, f.address & ~1, f.ran, ruledOut, f.modes);
  if (!left.length) return { ...found, whole: true, line: `${found.line}, which took every path of the original's` };
  const ran = [...f.ran];
  if (earlier.length) {
    const together = new Map(f.ran);
    for (const run of earlier) for (const [where, ways] of run.ran) together.set(where, (together.get(where) ?? 0) | ways);
    if (!pathsLeft(bytes, f.address & ~1, together, ruledOut, f.modes).left.length) {
      const runs = [...earlier.map(run => [run.seed, run.calls]), [seed, f.compared]].sort(([a], [b]) => a - b);
      const seeds = earlier.map(run => run.seed).sort((a, b) => a - b);
      return { ...found, whole: true, runs, ran, line: `${found.line}, which with the calls of seed${seeds.length === 1 ? '' : 's'} ${seeds.length === 1 ? seeds[0] : `${seeds.slice(0, -1).join(', ')} and ${seeds.at(-1)}`} before it, ${count(runs.reduce((sum, [, calls]) => sum + calls, 0))} in all, each compared the same, took every path of the original's` };
    }
  }
  const first = left.slice(0, 3).map(([where, how]) => `${at(where)} ${how}`).join(', ');
  return { ...found, whole: false, left, ran, line: `${found.line}, but they left out ${count(left.length)} of the original's ${count(total)} instructions and branch ways, such as ${first}: it's the same as far as they went, and isn't proven until calls take those too` };
}

/**
 * Takes the memories of play for a version's twins, unless the ones kept are from the same copy, functions and
 * recordings: plays the game's recordings, or those of `names`, in the original, and keeps the console's memory as
 * it was when each function at `addresses` started (twin-memories.mjs). A recording played for this before, by any
 * check on this computer, isn't played again, and with `others`, the rest of the game's functions, nor is it once one
 * of those is written (#2666). Answers them, as openMemories does.
 */
export async function memoriesOfPlay({ game, original, copy, addresses, others = [], names = [], folder = join(LOCAL, 'twin', game), log = console.log }) {
  const keysLate = original.keysAfterVBlank === true;
  const recordings = readRecordings(game, names);
  // one console plays them: a recording of several on a link isn't one's play
  const alone = recordings.filter(recording => !recording.players);
  if (!alone.length) throw new Error(`games/${versionOf(game).game}/proof/recordings/ has no recording one console plays${names.length ? ' among those named' : ''}, so there's no play to take memories from.`);
  const plays = alone.map(recording => {
    const way = originalPlay(recording, { keysLate });
    const buttons = way.originalHeld.map(list => list.reduce((mask, button) => mask | (KEY[button] ?? 0), 0));
    if (keysLate) buttons.unshift(0);
    return { name: recording.name, buttons, sets: way.sets.map(({ frame, address, bytes, value }) => ({ frame, address, bytes, value })) };
  });
  const key = memoriesKey({ sha1: original.sha1, addresses, plays });
  const where = inRepo(folder);
  if (hasMemories(folder, key)) log(`The memories of play in ${where}/ are from these recordings and this copy already.`);
  else {
    const began = Date.now();
    const playing = ({ plays: some, frames }) => log(`Playing ${plays.length === 1 ? plays[0].name : `${some === plays.length ? '' : `${count(some)} of `}${count(plays.length)} recordings`} in the original, ${count(frames)} frames, for the memory each function starts from…`);
    const taken = await takeMemories({ open: () => openCaller(copy), sha1: original.sha1, addresses, others, plays, folder, key, playing, log: plays.length > 1 && plays.length <= 12 ? log : () => {} });
    log(`${count(taken.memories)} memories of ${count(taken.functions)} of the ${count(addresses.length)} functions kept in ${where}/, ${(taken.bytes / 1048576).toFixed(1)} MB, in ${count(Math.round((Date.now() - began) / 1000))} seconds. They come from your copy of the game: never put them in a commit, an issue or a pull request.`);
  }
  return openMemories(folder);
}

const LABELS = { same: 'The same memory', differs: 'Differs', never: 'Never came back', stopped: 'Stopped', few: 'Too few calls', unchecked: 'Not checked' };

/** What says whether the function at an address of a cartridge, `rom` its bytes, is ARM code: it starts with an
 *  instruction that always runs, as the code map's finder has it (functions.mjs), and the words after it look like
 *  ARM too. A Thumb veneer that goes on into ARM code, as `add r2, pc, #0` and `bx r2`, doesn't, whatever follows it
 *  (#1708). */
export const armIn = rom => address => address >= CARTRIDGE && address % 4 === 0 && address - CARTRIDGE + 16 <= rom.length
  && rom.readUInt32LE(address - CARTRIDGE) >>> 28 === 0xE && looksLikeArm([0, 4, 8, 12].map(offset => rom.readUInt32LE(address - CARTRIDGE + offset)));

/** Whether this console's check makes one call again by itself, with `replay` (../twin.mjs). */
export const REPLAYS = true;
/** Whether this console's check accepts several functions in one run (../twin.mjs, #2088). */
export const MANY = true;

const matchesOnly = (only, address) => only === null || (only instanceof Set ? only.has(address) : address === only);

// The command that makes a run again, from what it was given: the words after `twin <version> <function>`.
function runWords({ calls, seed, frames, memories, addresses }) {
  return [
    ...(calls !== DEFAULTS.calls ? ['--calls', calls] : []), ...(seed !== DEFAULTS.seed ? ['--seed', seed] : []), ...(frames !== DEFAULTS.frames ? ['--frames', frames] : []),
    ...(addresses ? ['--addresses', /\s/.test(addresses) ? `"${addresses}"` : addresses] : []), ...(memories ? ['--memories', ...(Array.isArray(memories) ? memories : [])] : []),
  ].map(word => ` ${word}`).join('');
}

/** The function check of a Game Boy Advance game's version in C: `options.function` names one function, an address
 *  or a name, or every twin is checked; the rest are as DEFAULTS, `addresses` another file of names, and `memories`,
 *  true or a list of recordings, has the calls start from memories of play, taken from those recordings. It prints
 *  what it finds and answers 0, or 3 when a twin differed, stopped or never came back. A run keeps the call each such
 *  twin's calls ended at (../lib/twin-calls.mjs), and with `replay` the one function named has that call alone made
 *  again, from what the run kept, and nothing is kept as proven (#2069). */
export async function twin(game, options = {}) {
  const log = options.log ?? console.log;
  const all = { ...DEFAULTS, ...Object.fromEntries(Object.entries(options).filter(([, value]) => value !== undefined)) };
  const { game: base, language } = versionOf(game);
  const original = readOriginal(game);
  if (writtenIn(language) !== 'c') throw new Error(`twin builds C: name a game's version in C, such as ${base}/c.`);
  const codeMap = readCodeMap(game);
  if (!codeMap) throw new Error(`games/${base}/proof/ has no code map yet: npm run dp -- codemap ${base} makes one.`);
  const copy = copyWith(original.sha1);
  if (!copy) throw new Error(`twin calls the functions of ${original.name}. Show the tools your copy first: npm run dp -- rom <file>.`);
  if (!(await verifyCopySha1(copy, original.sha1, readCopy))) throw new Error(`${copy.path} isn't ${original.name} any more: npm run dp -- rom checks it again.`);

  const starts = new Set(codeMap.functions.filter(f => !f.bytes).map(f => f.address));
  // the code as it is before any of it is read, as a proof is only of code that's still there when it's kept
  const was = codeAsItIs(game);
  // every function the version defines, by name, and every name with an address, as match and the build read them
  const { folder, shifts, files, twinsOf, twins, named, givenOf } = versionTwins(game, all.addresses ?? null);
  const addressOf = addressFinder({ named, twins, shifts, startsFunction: address => starts.has(address) });

  const wanted = all.functions?.length ? all.functions : all.function ? [all.function] : [];
  let chosen = files.filter(file => twinsOf.get(file).some(t => t.address !== null)), only = null;
  if (wanted.length) {
    const addresses = new Set(), picked = new Set();
    for (const name of wanted) {
      const address = twins.get(name)?.size === 1 ? [...twins.get(name)][0] : resolve(game, codeMap, name).address;
      const inFiles = files.filter(file => twinsOf.get(file).some(t => t.address === address));
      if (!inFiles.length) throw new Error(`No function in games/${game}/ says it's the twin of ${name}: the comment above it names the address, as in /** 0x${hex(address)}: what it does */.`);
      addresses.add(address);
      for (const file of inFiles) picked.add(file);
    }
    only = addresses.size === 1 ? [...addresses][0] : addresses;
    chosen = files.filter(file => picked.has(file));
  }
  if (!chosen.length) {
    log(`games/${game}/ has no twins yet.`);
    return 0;
  }
  // one call again: the one a run kept of this function, with how long the original had played before it and how long
  // the run gave a twin, unless this says another
  const keptAt = callsFolder(game);
  if (all.replay && (only === null || only instanceof Set)) throw new Error(`--replay makes one function's call again: name one function, as in npm run dp -- twin ${game} <function> --replay.`);
  const again = all.replay ? readCall(keptAt, hex(only)) : null;
  if (all.replay && !again) throw new Error(`No call of ${at(only)} is kept in ${inRepo(keptAt)}/: a run of twin keeps the call a function's twin differs at, stops at or never comes back from, and --replay makes that one again.`);
  if (again) Object.assign(all, { frames: again.frames ?? all.frames, limit: again.limit ?? all.limit, seconds: options.seconds ?? again.seconds ?? all.seconds });
  ensureCaller(log);
  const rom = readFileSync(copy.path);
  const isArm = armIn(rom);
  // memories of play, for every twin of the version, so one function asked for by itself starts where it does in a
  // check of them all
  const everyAddress = [...new Set(files.flatMap(file => twinsOf.get(file).map(t => t.address)).filter(address => address !== null))].sort((a, b) => a - b);
  const memories = all.memories && !again ? await memoriesOfPlay({ game, original, copy: copy.path, addresses: everyAddress, others: [...starts], names: Array.isArray(all.memories) ? all.memories : [], log }) : null;
  const opened = await openOriginal(copy.path, all.frames);
  // the game's own folders, then the build's twins.h for a game that includes it, on the kit of the game's console
  const header = await twinsFolder(folder);
  // a version built with the console's stack has its twins checked as it builds them, each from its copy with the
  // stack's calls in, so a twin's locals are where the original's are, and what it reads there that it never set is
  // what the original's reads. When checking a subset of files, stack lazily on demand so cold runs stay fast.
  const stacked = original.console === 'gba'
    ? (chosen.length < files.length ? await lazyStackedCopies(folder) : await stackedCopies(folder))
    : null;
  // Build lexical symbol -> file map (twins, non-static functions, and non-extern/non-static globals)
  // so link() compiles only the exact cross-file definer instead of every file in the game.
  const definedIn = new Map();
  const restWordsOf = new Map();
  const macroDefFiles = new Set();
  const addDef = (sym, file) => {
    if (!sym) return;
    let set = definedIn.get(sym);
    if (!set) { set = new Set(); definedIn.set(sym, set); }
    set.add(file);
  };
  const SKIP_DECL = /^(?:extern|static|typedef|inline|_Static_assert)\b/;
  const SKIP_REST = /^(?:extern|typedef|_Static_assert)\b/;
  const PLAIN_PROTO = /^(?:extern\s+)?[A-Za-z_][\w\s*]*\b[A-Za-z_]\w*\s*\([^;{}]*\)\s*;$/;
  for (const file of files) {
    for (const twin of twinsOf.get(file) ?? []) {
      if (!twin.own) addDef(twin.name, file);
    }
    try {
      const text = readFileSync(file, 'utf8');
      const stripped = text.replace(/\/\*[\s\S]*?\*\/|\/\/[^\n]*/g, ' ');
      if (stripped.includes('##') || /^[ \t]*#[ \t]*include[ \t]*["<][^">]*\.c[">]/m.test(stripped)) macroDefFiles.add(file);
      const parsed = piecesIn(text, [], null, original.console);
      for (const fn of parsed.functions) {
        if (!fn.own) addDef(fn.name, file);
      }
      const restWords = new Set();
      for (const item of parsed.rest) {
        if (!item.pre && !SKIP_REST.test(item.text) && !PLAIN_PROTO.test(item.text.trim())) {
          for (const m of item.text.matchAll(/\b([A-Za-z_]\w*)\b/g)) restWords.add(m[1]);
        }
        if (item.pre || SKIP_DECL.test(item.text)) continue;
        const eqAt = item.text.indexOf('=');
        const head = eqAt >= 0 ? item.text.slice(0, eqAt) : item.text;
        if (head.includes('(')) continue;
        for (const m of head.matchAll(/\b([A-Za-z_]\w*)\s*(?:\[[^\]]*\])*\s*(?:$|[,;])/g)) {
          addDef(m[1], file);
        }
      }
      if (restWords.size) restWordsOf.set(file, restWords);
    } catch {}
  }
  const build = openBuild({ root: folder, files, definedIn, restWordsOf, macroDefFiles, shifts, givenOf, console: original.console, includes: [...(existsSync(join(folder, 'src')) ? [join(folder, 'src')] : []), ...(header ? [header.folder] : [])], stacked });
  // each file's types, as the console's compiler lays them out, for a struct made up where a pointer of the C leads to
  // none (twin-shapes.mjs): the file built as match builds it, with agbcc's debugging records, when the game names it
  const compiler = original.compiler ? readCompiler(original, `games/${base}/proof/original.json`) : null;
  const rootTrees = new Map();
  const treeFor = root => {
    if (!rootTrees.has(root)) rootTrees.set(root, filesIn(root));
    return rootTrees.get(root);
  };
  const typesOf = compiler ? file => {
    const inside = !relative(folder, file).startsWith('..');
    const root = inside ? folder : dirname(file);
    const first = twinsOf.get(file)?.find(t => t.address !== null)?.address ?? CARTRIDGE;
    return typesOfFile({
      file, root, files: treeFor(root), includes: inside ? [dirname(file), join(folder, 'src')] : [dirname(file)],
      compiler: compilerAt(compiler, first), work: join(LOCAL, 'twin', 'types', ...game.split('/'), basename(file, '.c')),
    });
  } : null;
  const totals = { same: 0, differs: 0, never: 0, stopped: 0, few: 0, unchecked: 0 }, failed = [], unnamed = new Set();
  // what goes in the version's proofs, when it keeps them (../lib/proofs.mjs), each function's paths with the pieces
  // it goes on into by a BL used as a long jump, which the code map keeps as functions of their own
  const sizes = new Map(codeMap.functions.filter(f => !f.bytes).map(f => [f.address, f.size]));
  for (const [address, size] of withLongJumps(rom, codeMap.functions.filter(f => !f.bytes && f.address >= CARTRIDGE), { isArm })) sizes.set(address, size);
  const givesBack = givesBackUsed(rom, codeMap.functions.filter(f => !f.bytes && f.address >= CARTRIDGE && !isArm(f.address)).map(f => ({ address: f.address, size: f.size })));
  const { ways: ruledOut } = readUnreachable(game);
  const proven = [], differing = [];
  // the runs of other seeds kept on this computer, of functions their calls found the same without taking every path,
  // for a run that keeps its proofs (../lib/twin-runs.mjs, #1768), and the marks they go with: the twin's as
  // the run started and the original's
  const keeping = asksForProofs(game) && !all.addresses && all.calls >= KEPT_FROM && !again;
  let kept = keeping ? readRuns(game) : null;
  const marksNow = keeping ? was.marks : null, markOf = keeping ? originalMarks(game, codeMap) : null;
  const byKey = new Map(codeMap.functions.map(f => [f.key, f]));
  const marksOf = key => ({ twin: marksNow?.get(key)?.mark ?? null, original: byKey.has(key) && markOf ? markOf(byKey.get(key)) : null });
  const earlier = address => (kept ? runsBefore(kept, hex(address), marksOf(hex(address)), all.seed) : []);
  let wholes = 0, replayed = null;
  const unlike = [];
  const provenCache = !again && !all.addresses ? openProvenCache(game) : null;
  // Build work tasks: one per file when checking multiple files, or one per function when checking
  // multiple functions inside a single file, so multi-core machines run them in parallel while low-end
  // machines stay at 1 worker.
  const tasks = [];
  if (chosen.length === 1 && only instanceof Set && only.size > 1) {
    for (const addr of [...only].sort((a, b) => a - b)) tasks.push({ file: chosen[0], only: addr });
  } else {
    for (const file of chosen) {
      if (only instanceof Set) {
        const fileAddrs = (twinsOf.get(file) ?? []).map(t => t.address).filter(a => a !== null && only.has(a));
        tasks.push({ file, only: fileAddrs.length === 1 ? fileAddrs[0] : new Set(fileAddrs) });
      } else {
        tasks.push({ file, only });
      }
    }
  }
  const runWorkers = again ? 1 : hardwareJobs({ wanted: tasks.length, max: 6, coresEach: 1, bytesEach: 220 * 1024 * 1024, bytesKept: 600 * 1024 * 1024 });
  const extraOriginals = [];
  const taskResults = new Array(tasks.length);
  const runTask = async (idx, slot) => {
    const { file, only: taskOnly } = tasks[idx];
    taskResults[idx] = await checkFile({
      original: slot.original, start: slot.start, copy: copy.path, file, build, only: taskOnly, addressOf, isArm, options: all, memories, replay: again,
      sizeOf: address => sizes.get(address) ?? null, ruledOut, givesBack, typesOf, earlier, provenCache, originalSha1: original.sha1,
      runOf: twin => {
        const through = throughOf(twin, namedByAddress(codeMap));
        return through === null ? null : runIn(namedByAddress(codeMap), twin.address, through);
      },
    });
  };
  try {
    if (runWorkers <= 1 || tasks.length <= 1) {
      for (let i = 0; i < tasks.length; i++) await runTask(i, opened);
    } else {
      const slots = [opened];
      for (let w = 1; w < runWorkers; w++) {
        const extra = await openOriginal(copy.path, all.frames);
        extraOriginals.push(extra);
        slots.push(extra);
      }
      let nextIdx = 0;
      await Promise.all(slots.map(async slot => {
        while (nextIdx < tasks.length) {
          const i = nextIdx++;
          await runTask(i, slot);
        }
      }));
    }
    const printedFiles = new Set();
    for (let i = 0; i < tasks.length; i++) {
      const { file } = tasks[i];
      const result = taskResults[i];
      const where = inRepo(file);
      if (result.error) {
        const said = result.error.split('\n');
        if (chosen.length === 1) log(`${where}\n  Didn't build: ${said.join('\n  ')}`);
        failed.push(`${where}: ${said.find(line => /error/.test(line)) ?? said[0]}`);
        continue;
      }
      if (result.missing) {
        log(`${where}\n  Not checked: no address for ${result.missing.join(', ')}`);
        for (const name of result.missing) unnamed.add(name);
        continue;
      }
      if (!result.functions.length) continue;
      if (!printedFiles.has(where)) {
        log(where);
        printedFiles.add(where);
      }
      for (const f of result.functions) {
        if (f.address === null) {
          log(`  No address  ${f.name}${f.line ? `, line ${f.line}` : ''}: the comment above it names the function of the original it's the twin of`);
          continue;
        }
        if (f.replayed) {
          replayed = f;
          if (f.kind !== 'stale') log(`  ${LABELS[f.kind]}  ${at(f.address)} ${f.name}: ${f.line}`);
          continue;
        }
        // the call its calls ended at, kept on this computer to be made again by itself
        if (f.began) {
          keepCall(keptAt, hex(f.address), { ...f.began, name: f.name, frames: all.frames, limit: all.limit, seconds: all.seconds, run: runWords(all) });
          unlike.push(f.address);
        }
        totals[f.kind]++;
        // a twin of a run proves each function of it (#1708)
        if (f.whole) {
          wholes++;
          const calls = f.runs ? f.runs.reduce((sum, [, each]) => sum + each, 0) : f.compared;
          for (const address of f.run ?? [f.address]) proven.push({ key: hex(address), calls, ...(f.runs ? { runs: f.runs } : {}) });
        }
        else if (['differs', 'never', 'stopped'].includes(f.kind)) differing.push(hex(f.address));
        log(`  ${LABELS[f.kind]}  ${at(f.address)} ${f.name}${f.kind === 'same' ? ', ' : ': '}${f.line}`);
      }
      if (kept) {
        kept = keepRuns(game, was, all.seed, result.functions.filter(f => f.address !== null).map(f => ({ key: hex(f.address), marks: marksOf(hex(f.address)), kind: f.kind, whole: f.whole === true && !f.runs, calls: f.compared, ran: f.ran })));
      }
    }
  } finally {
    opened.original.close();
    for (const extra of extraOriginals) extra.original.close();
  }
  if (again) {
    // a call that can't be had again, as the tools or the version's build aren't what made the run
    const whole = `npm run dp -- twin ${game} ${at(only)}${again.run ?? ''}`;
    if (replayed?.kind === 'stale') throw new Error(`The call kept of ${at(only)} can't be made again: ${replayed.line}, so the tools or the version's build aren't as they were. Make the run again: ${whole}.`);
    if (!replayed) return 0;
    log(`That was one call, the one the run kept, from ${inRepo(keptAt)}/. It proves nothing, and nothing was kept as proven: ${replayed.kind === 'same' ? `now make the run again, ${whole}` : `once it's the same, make the run again, ${whole}`}.`);
    return ['differs', 'never', 'stopped'].includes(replayed.kind) ? 3 : 0;
  }
  if (unnamed.size) log(`No address for ${[...unnamed].join(', ')}: give each in games/${game}/proof/addresses/<file>.json, named as the file of C is (tools/README.md, Matching the original's bytes).`);
  if (failed.length && chosen.length > 1) {
    log(`${count(failed.length)} file${failed.length === 1 ? '' : 's'} didn't build as twins. The first is ${failed[0]}. Name a function of a file to see all the compiler said of it.`);
  }
  const checked = Object.values(totals).reduce((sum, n) => sum + n, 0);
  log(`${count(totals.same)} of ${count(checked)} function${checked === 1 ? '' : 's'} left the same memory as the original's and gave back the same, over ${count(all.calls)} calls each, ${memories ? `from ${count(memories.count)} memories of play, which ${count(memories.functions)} of the version's functions have their own of` : `${count(all.frames)} frames in`} (seed ${all.seed}).`);
  if (totals.same) log(`${count(wholes)} of those ${count(totals.same)} took every path of the original's function in their calls, which is what makes the same memory a proof.`);
  // the calls kept, and what makes one again
  if (unlike.length) {
    const replays = `npm run dp -- twin ${game} ${unlike.length === 1 ? at(unlike[0]) : '<function>'}${all.addresses ? runWords({ ...DEFAULTS, addresses: all.addresses }) : ''} --replay`;
    log(`${unlike.length === 1 ? 'That call is' : `The call of each of those ${count(unlike.length)} functions is`} kept in ${inRepo(keptAt)}/, with the memory it started from: ${replays} makes ${unlike.length === 1 ? 'it' : 'one'} again by itself, in the original and in the twin as it's written then, with no other call made, and proves nothing. ${unlike.length === 1 ? 'It comes' : 'They come'} from your copy of the game: never put ${unlike.length === 1 ? 'it' : 'them'} in a commit, an issue or a pull request.`);
  }
  // a proof is found with the game's own names, and over enough calls to be worth the name
  if (!asksForProofs(game)) return totals.differs || totals.never || totals.stopped ? 3 : 0;
  if (all.addresses) log('Nothing was kept as proven: --addresses is for trying a file out, and a proof is found with the game\'s own names.');
  else if (all.calls < KEPT_FROM) log(`Nothing was kept as proven: a proof by the same memory is over ${count(KEPT_FROM)} calls or more.`);
  else for (const line of keptText(game, keepProofs(game, was, { kind: 'memory', proven, failed: differing }), 'memory')) log(line);
  return totals.differs || totals.never || totals.stopped ? 3 : 0;
}

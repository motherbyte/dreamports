// A PlayStation 2 game's original, a function at a time: the program that runs one function of a game's program in
// Play!'s own processor code (call.cpp), built on the contributor's computer once, from the emulator's source the tools
// fetch at the commit tools/consoles.mjs fixes, and kept running while a check asks it for calls. Play!, its code
// generator and its framework are BSD-2-Clause and never in the repository: only call.cpp, the tools' own stand-in for
// the rest of the emulator, is.
//
// It runs one of three processors: the EE, the IOP, or vector unit 1 (call.cpp says what each sees). A call starts from
// the image, the processor's memories as the check gives them, with a few values changed, and from the registers it's
// given. It ends when the function comes back to where ra pointed, or at a microprogram's E bit, and answers what the
// function left in the registers and in the image, what it read, which of its instructions ran and which way each
// branch went, the packets a microprogram sent the GS, or why it didn't come back.

import { spawn, spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { copyFileSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { arch } from 'node:os';
import { basename, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { buildJobs } from '../lib/jobs.mjs';
import { makeOnce } from '../lib/shared.mjs';
import { consoleOf } from '../consoles.mjs';
import { fetchSource } from '../libretro/build.mjs';
import { WINDOWS_BUILD, windowsTools } from '../gba/windows.mjs';

const CALL = fileURLToPath(new URL('./call.cpp', import.meta.url));
const CHUNK = 256;
// how many pairs of words a request says it was given (call.cpp, GIVEN)
const GIVEN = 18;
/** How long a page of an image is, as the starts a call is watched for give them. */
export const PAGE = 4096;

/** Each processor's memories as call.cpp lays them out in its image: their place there, their address as the processor
 *  sees it, their size and their name. The EE's are where a twin's module keeps them too, once folded
 *  (../lib/wasm-fold.mjs), so the image is laid over the module's memory as it is. */
export const KINDS = {
  ee: {
    image: 0x02232000, step: 4,
    regions: [
      { at: 0x00000000, address: 0x00000000, bytes: 0x02000000, name: 'the console\'s memory' },
      { at: 0x02000000, address: 0x1C000000, bytes: 0x00200000, name: 'the IOP\'s memory' },
      { at: 0x02200000, address: 0x70000000, bytes: 0x00004000, name: 'the scratchpad' },
      { at: 0x02210000, address: 0x10000000, bytes: 0x00010000, name: 'the hardware\'s registers' },
      { at: 0x02220000, address: 0x11000000, bytes: 0x00001000, name: 'vector unit 0\'s micro memory' },
      { at: 0x02224000, address: 0x11004000, bytes: 0x00001000, name: 'vector unit 0\'s data memory' },
      { at: 0x02228000, address: 0x11008000, bytes: 0x00004000, name: 'vector unit 1\'s micro memory' },
      { at: 0x0222C000, address: 0x1100C000, bytes: 0x00004000, name: 'vector unit 1\'s data memory' },
      { at: 0x02230000, address: 0x12000000, bytes: 0x00002000, name: 'the GS\'s registers' },
    ],
  },
  iop: {
    // the scratchpad, the hardware and the SPU2 as far apart as the console has them, so one fold of 0x1F000000 serves
    image: 0x00300800, step: 4,
    regions: [
      { at: 0x00000000, address: 0x00000000, bytes: 0x00200000, name: 'the IOP\'s memory' },
      { at: 0x00200000, address: 0x1F800000, bytes: 0x00000400, name: 'its scratchpad' },
      { at: 0x00201000, address: 0x1F801000, bytes: 0x0000F000, name: 'the hardware\'s registers' },
      { at: 0x00300000, address: 0x1F900000, bytes: 0x00000800, name: 'the SPU2\'s registers' },
    ],
  },
  vu1: {
    image: 0x00008000, step: 8,
    regions: [
      { at: 0x0000, address: 0x0000, bytes: 0x4000, name: 'vector unit 1\'s data memory' },
      { at: 0x4000, address: 0x0000, bytes: 0x4000, name: 'vector unit 1\'s micro memory' },
    ],
  },
};

/** Where each register is in the words a call is given and leaves (call.cpp's structs), and how many words there are. */
export const EE_REGISTERS = { gpr: 0, hi: 128, lo: 130, hi1: 132, lo1: 134, sa: 136, fpr: 137, fpuAccumulator: 169, fcsr: 170, vf: 171, acc: 299, vi: 303, q: 319, i: 320, p: 321, r: 322, status: 323, mac: 324, clip: 325, divide: 326, words: 327 };
export const IOP_REGISTERS = { gpr: 0, hi: 32, lo: 33, words: 34 };
export const VU_REGISTERS = { vf: 0, acc: 128, vi: 132, q: 148, i: 149, p: 150, r: 151, status: 152, mac: 153, clip: 154, divide: 155, top: 156, itop: 157, words: 158 };
const WORDS = { ee: EE_REGISTERS.words, iop: IOP_REGISTERS.words, vu1: VU_REGISTERS.words };

/** The registers by the names MIPS code gives them, in the processor's order. */
export const REGISTERS = ['zero', 'at', 'v0', 'v1', 'a0', 'a1', 'a2', 'a3', 't0', 't1', 't2', 't3', 't4', 't5', 't6', 't7',
  's0', 's1', 's2', 's3', 's4', 's5', 's6', 's7', 't8', 't9', 'k0', 'k1', 'gp', 'sp', 'fp', 'ra'];

/** How a call ended, in words. */
export const CAME_BACK = 0, OUT_OF_STEPS = 1, EXCEPTION = 2, ELSEWHERE = 3, KERNEL = 4, MISALIGNED = 5, VU = 6, SYSCALL = 7, REWROTE = 8, SYSTEM = 9, REQUESTS = 10;
const EXCEPTIONS = { 4: 'a return from an exception', 5: 'a breakpoint', 6: 'the TLB' };

export const hex = n => (n >>> 0).toString(16).toUpperCase().padStart(8, '0');

/** What a call that didn't come back met, in words. */
export function endText({ end, detail, pc }) {
  const at = `0x${hex(pc)}`;
  if (end === OUT_OF_STEPS) return `ran out of instructions, at ${at}`;
  if (end === EXCEPTION) return `met ${EXCEPTIONS[detail] ?? `exception ${detail}`} at ${at}`;
  if (end === ELSEWHERE) return `went where the check can't follow, to 0x${hex(detail)}`;
  if (end === KERNEL) return `went into the console's kernel, at 0x${hex(detail)}`;
  if (end === SYSCALL) return `called the console's kernel (syscall ${detail | 0})`;
  if (end === MISALIGNED) return `read or wrote 0x${hex(detail)}, where none of its size starts, which the console stops at`;
  if (end === VU) return `started a microprogram of vector unit 0, at 0x${hex(detail)}`;
  if (end === REWROTE) return `ran code it had written itself, at 0x${hex(detail)}`;
  if (end === SYSTEM) return `ran an instruction of the console's system the check doesn't answer, at ${at}`;
  if (end === REQUESTS) return `asked the console's system for more than ${detail} things`;
  return `ended in a way the tools don't know (${end})`;
}

/** Where an address is in a processor's image, or -1, as call.cpp takes it: the EE's mirrors of its memory and the
 *  IOP's, the scratchpads, the hardware and the vector units' memories. */
export function inImage(address, kind = 'ee') {
  let a = address >>> 0;
  if (kind === 'ee') {
    if (a >= 0x70000000 && a < 0x70004000) return 0x02200000 + a - 0x70000000;
    if (a >= 0x80000000 && a < 0xC0000000) a &= 0x1FFFFFFF;
    else if (a >= 0x20100000 && a < 0x22000000) a -= 0x20000000;
    else if (a >= 0x30100000 && a < 0x32000000) a -= 0x30000000;
    else if (a >= 0x20000000) return -1;
  } else if (kind === 'iop') {
    if (a >= 0x80000000 && a < 0xC0000000) a &= 0x1FFFFFFF;
    if (a < 0x00800000) a &= 0x001FFFFF;
    else if (a >= 0x20000000) return -1;
  }
  const region = KINDS[kind].regions.find(r => a >= r.address && a - r.address < r.bytes && !(kind === 'ee' && r.address === 0x70000000));
  return region ? region.at + a - region.address : -1;
}

/** The address of a place in a processor's image, as its code sees it, and which memory it's in. */
export function addressAt(at, kind = 'ee') {
  const region = KINDS[kind].regions.find(r => at >= r.at && at < r.at + r.bytes);
  return region ? { address: region.address + at - region.at, name: region.name } : { address: at, name: 'nowhere the console has' };
}

// What call.cpp is built from, in the emulator's source: Play!'s processors, and what of its code generator and its
// framework they need, for this computer's processor.
function sourcesOf(source) {
  const play = (...names) => names.map(name => join(source, 'Source', name));
  const host = arch() === 'arm64' ? /AArch64/ : /x86(?!_32)|X86/;
  const codeGen = readdirSync(join(source, 'deps', 'CodeGen', 'src'))
    .filter(name => name.endsWith('.cpp') && (!/AArch|x86|X86|Wasm|Coff|Macho/.test(name) || host.test(name)))
    .map(name => join(source, 'deps', 'CodeGen', 'src', name));
  const framework = ['MemStream.cpp', 'Stream.cpp', 'StdStream.cpp', ...readdirSync(join(source, 'deps', 'Framework', 'src', 'xml')).filter(name => name.endsWith('.cpp')).map(name => join('xml', name))]
    .map(name => join(source, 'deps', 'Framework', 'src', name));
  return [
    ...play('MIPS.cpp', 'MIPSArchitecture.cpp', 'MA_MIPSIV.cpp', 'MA_MIPSIV_Templates.cpp', 'MA_MIPSIV_Reflection.cpp', 'MIPSInstructionFactory.cpp',
      'MIPSReflection.cpp', 'MIPSCoprocessor.cpp', 'COP_SCU.cpp', 'COP_SCU_Reflection.cpp', 'COP_FPU.cpp', 'COP_FPU_Reflection.cpp', 'MemoryMap.cpp',
      'MipsJitter.cpp', 'BasicBlock.cpp', 'FpUtils.cpp', 'MIPSAnalysis.cpp', 'MIPSTags.cpp', 'app_shared/Log.cpp'),
    ...play(...['MA_EE.cpp', 'MA_EE_Reflection.cpp', 'COP_VU.cpp', 'COP_VU_Reflection.cpp', 'VUShared.cpp', 'VUShared_Reflection.cpp', 'dreamports/floats.cpp', 'dreamports/Glue.cpp', 'FpAddTruncate.cpp',
      'FpMulTruncate.cpp', 'EeBasicBlock.cpp', 'MA_VU.cpp', 'MA_VU_Lower.cpp', 'MA_VU_Upper.cpp', 'MA_VU_LowerReflection.cpp', 'MA_VU_UpperReflection.cpp',
      'VuBasicBlock.cpp', 'VuExecutor.cpp', 'VuAnalysis.cpp'].map(name => `ee/${name}`)),
    ...codeGen, ...framework,
  ];
}

// the program, built once for this commit of the emulator and this call.cpp, in a folder of the tools' own that every
// folder of work on this computer shares (../lib/workspace.mjs)
const FOLDER = join(LOCAL, 'twin', 'ps2-caller');

// runs a compiler, answering what it said when it failed
function compileOne(compiler, args, env) {
  return new Promise(resolve => {
    const child = spawn(compiler, args, { stdio: ['ignore', 'ignore', 'pipe'], env });
    let said = '';
    child.stderr.on('data', chunk => { said += chunk; });
    child.on('error', error => resolve(error.code === 'ENOENT' ? `There's no C++ compiler here (${compiler}): tools/README.md says how to get one.` : String(error.message)));
    child.on('exit', code => resolve(code === 0 ? null : said.trim().split('\n').slice(0, 40).join('\n') || `ended with ${code}`));
  });
}

// How the emulator's files are built: as its own build does, and with no float sum joined to a product in one
// rounding, which a compiler for Apple's chip does unless told, as the tools build the emulator itself
// (../libretro/build.mjs), so a function gives the same floats here as in `prove`, on every computer.
const FLAGS = ['-std=c++20', '-O2', '-ffp-contract=off', '-w', '-DNDEBUG', '-DXXH_INLINE_ALL'];

// whether the emulator's source on this computer is at the commit the tools fix
function sourceIsAt(source, commit) {
  if (!existsSync(join(source, 'Source', 'MIPS.cpp'))) return false;
  const found = spawnSync('git', ['rev-parse', 'HEAD'], { cwd: source, encoding: 'utf8' });
  return found.status === 0 && found.stdout.trim() === commit;
}

/** Builds the program that calls the original's functions, if this computer hasn't yet: its file. Of several folders of
 *  work that need it at once, one builds it and the others wait for it. */
export async function buildCaller(log = console.log) {
  const { core } = consoleOf('ps2');
  // the emulator's files are built once for this commit of it, the tools' patch of it and these flags: the patch gives
  // Play!'s processors the console's own rules (../libretro/play.patch), so another patch is another program. Each
  // call.cpp has a program of its own, as two folders of work can have two, and one in use is never replaced
  const patch = core.patch ? createHash('sha1').update(readFileSync(join(REPO, core.patch))).digest('hex').slice(0, 12) : '';
  const text = readFileSync(CALL, 'utf8');
  const emulator = join(FOLDER, `${core.commit.slice(0, 12)}-${createHash('sha1').update(`${FLAGS.join(' ')} ${patch}`).digest('hex').slice(0, 8)}`);
  const folder = `${emulator}-${createHash('sha1').update(text).digest('hex').slice(0, 8)}`;
  const program = join(folder, `call${process.platform === 'win32' ? '.exe' : ''}`), stamp = `${program}.source`;
  const whole = () => existsSync(program) && existsSync(stamp) && readFileSync(stamp, 'utf8') === text;
  return makeOnce(FOLDER, () => (whole() ? program : null), () => build({ core, patch, text, objects: join(emulator, 'objects'), folder, program, stamp, log }),
    { doing: 'building the PlayStation 2\'s processors' });
}

async function build({ core, patch, text, objects, folder, program, stamp, log }) {
  mkdirSync(folder, { recursive: true });
  // On Windows, where most computers have no compiler, with the one the tools fetch for a build, in its folder with
  // a plain name, which goes once the program is made (../gba/windows.mjs): the emulator's source is fetched there,
  // and every file is built there again. $CXX names a compiler the person has instead.
  if (process.platform === 'win32' && !process.env.CXX) {
    rmSync(WINDOWS_BUILD, { recursive: true, force: true });
    try {
      const tools = windowsTools(log), work = join(WINDOWS_BUILD, 'ps2-caller');
      log(`Getting the PlayStation 2's processors from its emulator's source, at ${core.source}…`);
      const source = fetchSource(consoleOf('ps2'));
      mkdirSync(work, { recursive: true });
      // call.cpp from there too, as the compiler can't read a path with some languages' letters in it
      copyFileSync(CALL, join(work, 'call.cpp'));
      const made = await compileCaller({ source, call: join(work, 'call.cpp'), objects: join(work, 'objects'), program: join(work, 'call.exe'), compiler: tools.gxx, env: tools.env, linked: ['-static'], log });
      rmSync(program, { force: true });
      copyFileSync(made, program);
    } finally {
      try { rmSync(WINDOWS_BUILD, { recursive: true, force: true }); } catch {}
    }
    writeFileSync(stamp, text);
    return;
  }
  let source = join(LOCAL, 'libretro', `${core.built}-source`);
  // the source as this patch leaves it, which the stamp beside it says: what builds the emulator patches it too, and
  // doesn't say with which
  const stamped = join(LOCAL, 'libretro', `${core.built}-source.patch`);
  if (!sourceIsAt(source, core.commit) || !existsSync(stamped) || readFileSync(stamped, 'utf8') !== patch) {
    log(`Getting the PlayStation 2's processors from its emulator's source, at ${core.source}…`);
    source = fetchSource(consoleOf('ps2'));
    writeFileSync(stamped, patch);
  }
  rmSync(program, { force: true });
  await compileCaller({ source, call: CALL, objects, program, compiler: process.env.CXX || 'c++', linked: process.platform === 'linux' ? ['-lpthread'] : [], log });
  writeFileSync(stamp, text);
}

// compiles the emulator's files in `source` that aren't built yet into `objects`, and `call` with them into `program`
async function compileCaller({ source, call, objects, program, compiler, env, linked, log }) {
  const files = sourcesOf(source);
  mkdirSync(objects, { recursive: true });
  // the last is the filesystem header Play! takes on a Mac, where it doesn't use the compiler's own: it comes with its source
  const flags = [...FLAGS, ...['Source', 'Source/app_shared', 'deps/Framework/include', 'deps/CodeGen/include', 'deps/Dependencies/xxHash', 'deps/Dependencies/ghc_filesystem/include'].flatMap(folder => ['-I', join(source, folder)])];
  const objectOf = file => join(objects, `${basename(file, '.cpp')}.o`);
  const callObject = join(dirname(program), 'call.o');
  const waiting = [...files.filter(file => !existsSync(objectOf(file))).map(file => [file, objectOf(file)]), [call, callObject]];
  if (waiting.length > 1) log('Building the PlayStation 2\'s processors from Play!\'s source, once…');
  const failed = [];
  await Promise.all(Array.from({ length: buildJobs() }, async () => {
    while (waiting.length && !failed.length) {
      const [file, object] = waiting.shift();
      const said = await compileOne(compiler, [...flags, '-c', file, '-o', `${object}.part`], env);
      if (said) failed.push(`${basename(file)}: ${said}`);
      else writeFileSync(object, readFileSync(`${object}.part`)), rmSync(`${object}.part`);
    }
  }));
  if (failed.length) throw new Error(`The program that calls the PlayStation 2's functions didn't build:\n${failed[0]}`);
  const said = await compileOne(compiler, ['-o', program, callObject, ...files.map(objectOf), ...linked], env);
  if (said) throw new Error(`The program that calls the PlayStation 2's functions didn't link:\n${said}`);
  return program;
}

const words = values => {
  const bytes = Buffer.alloc(values.length * 4);
  values.forEach((value, i) => bytes.writeUInt32LE(value >>> 0, i * 4));
  return bytes;
};

/**
 * The original, kept running for one processor, `kind`: 'ee', 'iop' or 'vu1'. `image(bytes)` sets the memory every
 * call starts from, `call(...)` runs a function, and `close()` ends it. Each answers in turn.
 */
export class Original {
  constructor(program, kind = 'ee') {
    if (!KINDS[kind]) throw new Error(`The original runs the ee, the iop or vu1, not ${kind}.`);
    this.kind = kind;
    this.child = spawn(program, [kind], { stdio: ['pipe', 'pipe', 'pipe'] });
    this.held = [];
    this.bytes = 0;
    this.wake = null;
    this.said = '';
    this.over = null;
    this.child.stdout.on('data', chunk => {
      this.held.push(chunk);
      this.bytes += chunk.length;
      this.wake?.();
    });
    this.child.stderr.on('data', chunk => { this.said += chunk; });
    this.child.on('exit', (code, signal) => {
      this.over = `The program that calls the PlayStation 2's functions ended (${signal ?? code})${this.said ? `: ${this.said.trim()}` : ''}.`;
      this.wake?.();
    });
  }

  // the next `count` bytes it answers
  async take(count) {
    while (this.bytes < count) {
      if (this.over) throw new Error(this.over);
      await new Promise(wake => { this.wake = wake; });
      this.wake = null;
    }
    const all = this.held.length === 1 ? this.held[0] : Buffer.concat(this.held);
    this.held = [all.subarray(count)];
    this.bytes -= count;
    return all.subarray(0, count);
  }

  async words(count) {
    const bytes = await this.take(count * 4);
    return Array.from({ length: count }, (_, i) => bytes.readUInt32LE(i * 4));
  }

  // the 256s of the image it says were written, a count and then each
  async chunks() {
    const [count] = await this.words(1);
    const chunks = [];
    for (let i = 0; i < count; i++) {
      const [index] = await this.words(1);
      chunks.push({ at: index * CHUNK, bytes: Uint8Array.from(await this.take(CHUNK)) });
    }
    return chunks;
  }

  /** Sets the image every call starts from: as many bytes as the processor's image has. */
  async image(bytes) {
    const size = KINDS[this.kind].image;
    if (bytes.length !== size) throw new Error(`An image is ${size} bytes, and this one is ${bytes.length}.`);
    this.child.stdin.write(Buffer.from('I'));
    this.child.stdin.write(bytes);
    const answer = await this.take(1);
    if (answer[0] !== 0x6B) throw new Error('The program that calls the PlayStation 2\'s functions didn\'t take the image.');
  }

  /** Says where the code a call may run is, from `from` to `to`: a call that goes outside it ends as one that went
   *  where the check can't follow. Until it's said, anywhere the processor has code. */
  async code(from, to) {
    this.child.stdin.write(Buffer.concat([Buffer.from('R'), words([from, to])]));
    const answer = await this.take(1);
    if (answer[0] !== 0x6B) throw new Error('The program that calls the PlayStation 2\'s functions didn\'t take where its code is.');
  }

  /** Says which functions the check has twins of, by address: a call through a register to one of them runs it, and to
   *  any other is answered as a request (call.cpp). */
  async twins(addresses) {
    this.child.stdin.write(Buffer.concat([Buffer.from('T'), words([addresses.length, ...addresses])]));
    const answer = await this.take(1);
    if (answer[0] !== 0x6B) throw new Error('The program that calls the PlayStation 2\'s functions didn\'t take which have twins.');
  }

  /**
   * Runs the function at `address`, `span` bytes long, from the image with `changes`, each [address, bytes, value],
   * and with `registers`, the words of its processor's registers (EE_REGISTERS, IOP_REGISTERS, VU_REGISTERS), ra the
   * address it comes back to. `limit` is how many instructions it may run. Answers { end, detail, pc, steps, hardware,
   * vu0, registers, ran, reads, chunks, kicks }: `ran` a byte for each instruction of the function, 1 ran, 2 went to its
   * target, 4 went on; `reads` each place read, { address, bytes, value, fresh }, `fresh` a bit for each of its bytes
   * that's in the call's own stack and nothing had written, when `answers` are given; `chunks` each 256 bytes of the image the
   * function wrote, { at, bytes }; `kicks` each packet a microprogram sent the GS, { at, bytes }. With `watch`, a list
   * of addresses, also `starts`: for each of them its 1st, 3rd, 9th start and so on as the processor reached it,
   * { address, number, steps, registers, pages }, `pages` the image's 4 KB pages written since the start before, each
   * { page, bytes }, and every page that isn't zeros for the first.
   *
   * On the EE, `answers` says how the console's system answers it, { status, numbers, slots, meanwhile }: the Status
   * register as it starts, the system calls that are answered, the answers in turn, each null for what the request was
   * given first or a value, and what changes while a request is made, each [which request, address, bytes, value].
   * Then `requests` is each it made, { kind, number, answer, given, chunks }: `given` two words for each of six
   * arguments, or for a call through a register its sixteen, where it was made and sp (call.cpp), `chunks` what was
   * written since the one before, and `written`, for a call given a place on the function's own stack, each stretch of
   * the stack written by then, [from, to] in the image.
   */
  async call({ address, span, limit = 1000000, registers, changes = [], watch = [], answers = null }) {
    const count = WORDS[this.kind];
    if (registers.length !== count) throw new Error(`A call on the ${this.kind} is given ${count} words of registers, and this one ${registers.length}.`);
    this.child.stdin.write(Buffer.concat([Buffer.from('C'), words([address, span, limit, ...registers, changes.length, ...changes.flat(), watch.length, ...watch,
      answers?.status ?? 0, answers?.numbers.length ?? 0, ...answers?.numbers ?? [], answers?.slots.length ?? 0, ...(answers?.slots ?? []).flatMap(value => (value === null ? [0, 0] : [1, value])),
      answers?.meanwhile.length ?? 0, ...(answers?.meanwhile ?? []).flat()])]));
    const [end, detail, pc, steps, hardware, flags] = await this.words(6);
    const left = await this.words(count);
    const ran = Uint8Array.from(await this.take(Math.floor(span / KINDS[this.kind].step)));
    const [readCount] = await this.words(1);
    const flat = await this.words(readCount * 3);
    const reads = Array.from({ length: readCount }, (_, i) => ({ address: flat[i * 3], bytes: flat[i * 3 + 1] & 0xFF, value: flat[i * 3 + 2], fresh: flat[i * 3 + 1] >>> 8 }));
    const chunks = await this.chunks();
    const [kickCount] = await this.words(1);
    const kicks = [];
    for (let i = 0; i < kickCount; i++) {
      const [at, size] = await this.words(2);
      kicks.push({ at, bytes: Uint8Array.from(await this.take(size)) });
    }
    const [startCount] = await this.words(1);
    const starts = [];
    for (let i = 0; i < startCount; i++) {
      const [at, number, when] = await this.words(3);
      const held = await this.words(count);
      const [pageCount] = await this.words(1);
      const pages = [];
      for (let k = 0; k < pageCount; k++) {
        const [page] = await this.words(1);
        pages.push({ page, bytes: Uint8Array.from(await this.take(PAGE)) });
      }
      starts.push({ address: at, number, steps: when, registers: held, pages });
    }
    const [requestCount] = await this.words(1);
    const requests = [];
    for (let i = 0; i < requestCount; i++) {
      const [kind, number, answer, ...given] = await this.words(3 + 2 * GIVEN);
      const chunks = await this.chunks(), [stretches] = await this.words(1), ends = await this.words(stretches * 2);
      requests.push({ kind, number: number | 0, answer, given, chunks, written: Array.from({ length: stretches }, (_, n) => [ends[n * 2], ends[n * 2 + 1]]) });
    }
    return { end, detail, pc, steps, hardware, vu0: Boolean(flags & 1), registers: left, ran, reads, chunks, kicks, starts, requests };
  }

  close() {
    if (!this.child.killed && this.child.exitCode === null) this.child.stdin.end('Q');
  }
}

/** The image a call starts from with `changes` made in it, and then with what a call left, `chunks`: a new image. */
export function imageAfter(image, changes = [], chunks = [], kind = 'ee') {
  const made = Uint8Array.from(image);
  for (const [address, bytes, value] of changes) {
    const at = inImage(address, kind);
    if (at < 0 || at + bytes > made.length) continue;
    for (let i = 0; i < bytes; i++) made[at + i] = (value >>> (8 * i)) & 0xFF;
  }
  for (const chunk of chunks) made.set(chunk.bytes, chunk.at);
  return made;
}

// npm run test:ps2-twin: tries the PlayStation 2's function check (../ps2/twin.mjs) with the made-up program of
// ps2-twin/program.mjs and its twins in C (ps2-twin/game.c), so it needs nobody's copy of any game. The original's side
// is Play!'s own processor code, built from its makers' source (../ps2/call.cpp); the twins are built to WebAssembly on
// the console's kit, with the console's addresses folded by a table (../lib/wasm-fold.mjs). Every twin has to leave the
// same memory as its original over every path, but those whose original the check can't follow, which say why. Then one
// line of the twins is changed at a time, and the check has to find each: a wrong sum, a byte too many, a value one
// along, a 64-bit sum cut to 32, a product rounded as a computer rounds, one that clamps a float the console takes as a number, a
// quadword copied from where the console doesn't, an argument in t3 left out, one on the stack left out, a switch with a case too many, a GS
// register four bytes off, a twin that never comes back, one that takes a struct as it is, and one that calls what
// nothing built is. And the twins of what asks the console's system for something: a semaphore never given back, given
// back too soon or read past, interrupts left off or turned on when they weren't, a structure's words the wrong way
// round, a refusal missed and a wait that gives up. And the twins of what calls through a pointer: another function of a
// table, an object not moved, an argument left out or another given, a value kept across the call, and a list left early;
// and of what gives such a call a place on its stack: a place that's no local, one left unwritten, filled wrong or too
// short, and an old value of one. Then memories of play: each function's start as the program's own play reaches it, a path only
// play's memory takes, and a slip on it that is found from a memory and not without. Last, the same
// program as a game of its own, through the tool everyone runs, npm run dp -- twin.

import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { availableParallelism } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { LOCAL, REPO, gameFolder, proofFolder } from '../lib/paths.mjs';
import { startingFiles } from '../lib/new-game.mjs';
import { twinsIn } from '../gba/match.mjs';
import { checkFile, gpOf, imageOf, openPs2Build } from '../ps2/twin.mjs';
import { buildCaller, EE_REGISTERS, Original, REWROTE } from '../ps2/original.mjs';
import { memoriesKey, openMemories, takeMemories } from '../ps2/twin-memories.mjs';
import { MODE, madeUpElf } from './ps2-twin/program.mjs';

const GAME = fileURLToPath(new URL('./ps2-twin/game.c', import.meta.url));
const work = join(LOCAL, 'tmp', 'ps2-twin-test');
const CALLS = 300;

const failures = [];
const check = (ok, what) => {
  console.log(`  ${ok ? 'ok' : 'FAILED'}: ${what}`);
  if (!ok) failures.push(what);
};
const tracked = () => spawnSync('git', ['status', '--porcelain', '--untracked-files=no'], { cwd: REPO, encoding: 'utf8' }).stdout;
const before = tracked();

rmSync(work, { recursive: true, force: true });
mkdirSync(work, { recursive: true });
const { elf, labels, functions } = madeUpElf();
const game = readFileSync(GAME, 'utf8');
const sizes = new Map(functions.map(f => [f.address, f.size]));
const named = new Map(['values', 'buffer', 'functions', 'mode', 'lock', 'total'].map(name => [name, labels[name]]));
const TWINS = ['sum', 'fill', 'lookup', 'twice', 'wide', 'scale', 'eight', 'copy16', 'biggest', 'likely', 'pick', 'hardware', 'shine', 'ten', 'moded', 'game_main', 'kernel', 'misaligned', 'vu0', 'highest', 'first', 'run', 'signal', 'waitFor', 'locked', 'quiet', 'maker', 'until', 'told', 'weighed', 'chain', 'handed', 'around', 'measured', 'posted', 'lent', 'lender'];

console.log('The twins name the program\'s functions:');
{
  const twins = twinsIn(game, [], null, 'ps2').filter(twin => twin.address !== null);
  const wrong = twins.filter(twin => labels[twin.name === 'game_main' ? 'main' : twin.name] !== twin.address);
  check(twins.length === TWINS.length && !wrong.length, `each of the ${TWINS.length} names the address of its function in the made-up program${wrong.length ? `, but ${wrong.map(t => t.name).join(', ')}` : ''}`);
}

console.log('The program\'s gp:');
{
  // the made-up program's start, with its first three words changed: where in the file its entry is, from its headers
  const startOf = bytes => {
    const entry = bytes.readUInt32LE(24);
    for (let n = 0; n < bytes.readUInt16LE(44); n++) {
      const o = bytes.readUInt32LE(28) + n * 32, address = bytes.readUInt32LE(o + 8);
      if (bytes.readUInt32LE(o) === 1 && entry >= address && entry < address + bytes.readUInt32LE(o + 16)) return bytes.readUInt32LE(o + 4) + entry - address;
    }
    throw new Error('The made-up program has no segment with its entry.');
  };
  const startWith = words => {
    const changed = Buffer.from(elf), at = startOf(changed);
    words.forEach((word, n) => changed.writeUInt32LE(word >>> 0, at + n * 4));
    return changed;
  };
  const gp = gpOf(elf), high = ((gp + 0x8000) >>> 16) & 0xFFFF, low = gp & 0xFFFF, A0 = 4, GP = 28;
  const lui = rt => (0x0F << 26) | (rt << 16) | high, addiu = rt => (0x09 << 26) | (rt << 21) | (rt << 16) | low;
  const move = (rd, rs, funct) => (rs << 21) | (rd << 11) | funct, load = rt => (0x23 << 26) | (rt << 21) | (rt << 16);
  check(gp === labels.values, `written in gp itself, with LUI and ADDIU, it's found, 0x${gp.toString(16)}`);
  const moved = [0x2D, 0x21, 0x25].map(funct => gpOf(startWith([lui(A0), addiu(A0), move(GP, A0, funct)])));
  check(moved.every(found => found === gp), `made in another register and moved into gp, with DADDU, ADDU or OR, it's found too (${moved.map(found => `0x${found.toString(16)}`).join(', ')})`);
  check(gpOf(startWith([lui(A0), move(GP, A0, 0x2D), addiu(GP)])) === gp, 'its upper half moved into gp and the rest added there, it\'s found');
  check(gpOf(startWith([lui(A0), addiu(A0), load(A0), move(GP, A0, 0x2D)])) === 0, 'a register loaded from memory before it\'s moved into gp isn\'t taken as an address the start made');
  check(gpOf(startWith([lui(A0), move(GP, A0, 0x2D), 0])) === 0, 'an upper half alone isn\'t taken as gp');
}

const caller = await buildCaller(), original = new Original(caller, 'ee');
let tries = 0;
// the twins with `changes` made, each [what's there, what goes there instead], built and checked, or `only` the one of
// that name: every result by name
async function tried(changes = [], { only = null, ...options } = {}, memories = null, on = original) {
  let text = game;
  for (const [from, to] of changes) {
    if (!text.includes(from)) throw new Error(`ps2-twin/game.c has no "${from}" for the test to change.`);
    text = text.replace(from, to);
  }
  const root = join(work, `try-${tries++}`);
  mkdirSync(root, { recursive: true });
  const file = join(root, 'game.c');
  writeFileSync(file, text);
  const build = openPs2Build({ root, files: [file], includes: [root] });
  const result = await checkFile({ elf, build, file, only: only && labels[only], addressOf: name => named.get(name) ?? null, sizeOf: address => sizes.get(address) ?? null, original: on, memories, options: { calls: CALLS, seconds: 1, ...options } });
  if (result.error) throw new Error(result.error);
  return Object.fromEntries(result.functions.map(f => [f.name, f]));
}

try {
  console.log('The twins as they are:');
  const right = await tried();
  const same = TWINS.filter(name => !['kernel', 'misaligned'].includes(name));
  check(same.every(name => right[name]?.kind === 'same' && right[name].compared === CALLS), `${same.join(', ')}: the same memory on all ${CALLS} calls (${same.filter(name => right[name]?.kind !== 'same').map(name => `${name} ${right[name]?.line}`).join('; ')})`);
  // moded's other way needs the mode only play sets
  const whole = same.filter(name => name !== 'moded');
  check(whole.every(name => right[name]?.whole), `each over every instruction and both ways of each branch (${whole.filter(name => !right[name]?.whole).map(name => `${name}: ${right[name]?.left?.map(([at, how]) => `${at.toString(16)} ${how}`).join(', ')}`).join('; ')})`);
  check(right.moded?.kind === 'same' && !right.moded.whole && right.moded.left.some(([, how]) => how === 'always taken'), `but the one whose other way needs what only play sets up: ${right.moded?.left?.map(([at, how]) => `${at.toString(16)} ${how}`).join(', ')}`);
  check(right.kernel?.kind === 'unchecked' && /called the console's kernel \(syscall 60\)/.test(right.kernel.line), `a function whose original asks the console's system for what the check doesn't answer isn't checked, and says so: ${right.kernel?.line}`);
  check(right.misaligned?.kind === 'unchecked' && /where none of its size starts/.test(right.misaligned.line), `nor one whose original reads where no word starts: ${right.misaligned?.line}`);
  check(right.vu0?.kind === 'same' && right.vu0.whole, `one that works on vector unit 0 in macro mode is compared, registers and all: ${right.vu0?.line}`);
  check(right.first?.whole && right.first.dead.join() === [labels.firstLeft, labels.firstLeft + 4].join(), `the jump nothing leads to isn't waited for, and is named: ${right.first?.dead?.map(at => at.toString(16)).join(', ')}`);
  check(same.every(name => name === 'first' || !right[name]?.dead?.length), 'and no other function has any');
  check(right.product?.address === null, 'a function of the C\'s own, with no address, is named as one');

  console.log('A line changed, a twin at a time:');
  // the twins that call each, which a change to it changes too
  const callers = { sum: ['twice', 'game_main'], twice: ['game_main'], fill: ['game_main', 'posted'], lookup: ['game_main'], wide: ['game_main'], likely: ['game_main'], pick: ['game_main'], shine: ['game_main'], told: ['around'], lent: ['lender'] };
  // each is tried on its own, a few at once, and said in the order they're written
  const waiting = [];
  const wrong = (...one) => waiting.push(one);
  const tryAll = async () => {
    const results = [];
    let next = 0;
    await Promise.all(Array.from({ length: Math.min(4, availableParallelism()) }, async () => {
      const own = new Original(caller, 'ee');
      try {
        while (next < waiting.length) {
          const n = next++, [, changes, , , , options = {}] = waiting[n];
          results[n] = await tried(changes, options, null, own);
        }
      } finally {
        own.close();
      }
    }));
    waiting.forEach((one, n) => say(results[n], ...one));
    waiting.length = 0;
  };
  const say = (run, name, changes, kind, what, pattern = null) => {
    const f = run[name], others = Object.values(run).filter(other => other.name !== name && same.includes(other.name) && !callers[name]?.includes(other.name));
    check(f?.kind === kind && (!pattern || pattern.test(f.line)) && others.every(other => other.kind === 'same'), `${what}: ${f?.kind} ${f?.line}${others.some(other => other.kind !== 'same') ? `, and ${others.filter(other => other.kind !== 'same').map(other => other.name).join(', ')} with it` : ''}`);
  };
  wrong('sum', [['return a + b;', 'return a - b;']], 'differs', 'a difference instead of a sum', /the twin gave back .* and the original/);
  wrong('fill', [['while (count != 0) {', 'while (count-- >= 0) {\n    count++;']], 'differs', 'a byte too many', /in the console's memory, the twin left 0x/);
  wrong('vu0', [['vu0_macro(0x4BE108A8);', 'vu_add(vu0_vf(2), vu0_vf(1), vu0_vf(1), VU_XYZW);']], 'differs', 'a sum on vector unit 0 that leaves its flags as they were, where VADD sets them', /in vector unit 0's (status|MAC) flag the twin left/);
  wrong('vu0', [['*at = *vu0_vf(2);', '*at = *vu0_vf(2);\n  *vu0_vf(3) = *at;']], 'differs', 'a register of vector unit 0 the original leaves alone', /in vector unit 0's VF3\.[xyzw] the twin left/);
  wrong('lookup', [['return values[index];', 'return values[index + 1];']], 'differs', 'the value one along');
  wrong('wide', [['return a + b;\n}\n\n// a product', 'return (int)a + b;\n}\n\n// a product']], 'differs', 'a 64-bit sum with one of its numbers cut to 32 bits', /gave back 0x[0-9A-F]{16}/);
  wrong('scale', [['return ee_mul(a, b);', 'return a * b;']], 'differs', 'a product rounded to the nearest, as a computer rounds, where the EE cuts', /as floats' bits/);
  wrong('scale', [['return ee_mul(a, b);', 'unsigned x;\n  __builtin_memcpy(&x, &a, 4);\n  if ((x & 0x7F800000u) == 0x7F800000u) x = (x & 0x80000000u) | 0x7F7FFFFFu;\n  __builtin_memcpy(&a, &x, 4);\n  return ee_mul(a, b);']], 'differs', 'a product of a float clamped first, as a computer would need, where the console takes it as a number');
  wrong('copy16', [['*(unsigned __int128 *)((unsigned)to & ~15u) = *(const unsigned __int128 *)((unsigned)from & ~15u);', '*to = *from;']], 'differs', 'a quadword copied from where the address says, where LQ and SQ leave its low bits out');
  wrong('eight', [['+ g + h;', '+ g;']], 'differs', 'the eighth argument, in t3, left out');
  wrong('ten', [['+ i + j;', '+ i;']], 'differs', 'the tenth argument, the second on the stack, left out');
  wrong('pick', [['case THIRD: return 30;', 'case THIRD: return 30;\n  case 3: return 40;']], 'differs', 'a case too many, which only 3, at the edge of what the original takes, meets', /pick\(0x00000003\)/);
  wrong('hardware', [['0x12000070', '0x12000074']], 'differs', 'a register of the GS four bytes off', /in the GS's registers/);
  wrong('shine', [['  return 1;\n}\n\n/** 0x001001F0', '  for (;;) {}\n  return 1;\n}\n\n/** 0x001001F0']], 'never', 'a twin that never comes back is stopped after its second', /was still going after 1 second/);
  wrong('shine', [['/** 0x001001E8', 'struct pair { int a, b; };\n\n/** 0x001001E8'], ['int shine(int a) {', 'int shine(struct pair a) {']], 'unchecked', 'a twin that takes a struct as it is isn\'t called, and says so', /no register carries/);
  wrong('highest', [['a >>= 1) place++;', 'a >>= 1) place = place < 2 ? place + 1 : place;']], 'differs', 'a loop that ends with a branch likely, its count stopped at 2');
  wrong('first', [['at == 0 ? 7 : *at', 'at == 0 ? 8 : *at']], 'differs', 'a pointer to nothing given another value', /first\(0x00000000\)/);
  wrong('run', [['return to;', 'return (unsigned *)from == to ? to + 1 : to;']], 'differs', 'a run copied onto itself said to end a word later');
  wrong('twice', [['return sum(a, a);', 'extern int nowhere(int);\n  return nowhere(a);']], 'unchecked', 'a twin that calls what nothing built is the twin of', /nowhere, which nothing built is the twin of/);

  await tryAll();

  console.log('Requests of the console\'s system:');
  const asked = (name, changes, what, pattern) => wrong(name, changes, 'differs', what, pattern, { only: name });
  asked('signal', [['return ee_syscall(66, id);', 'return ee_syscall(67, id);']], 'another system call than the original\'s', /request 1 of the console's system was SignalSema\(0x[0-9A-F]{8}\), system call 67, in the twin, and SignalSema/);
  asked('waitFor', [['return ee_syscall(68, id);', 'ee_syscall(68, id);\n  return id;']], 'the answer to one left out, where it isn\'t what was asked for', /the twin gave back .* and the original/);
  asked('locked', [['  signal(lock);\n  return now;', '  return now;']], 'a semaphore never given back', /came back without making request 2 of the original's, SignalSema/);
  asked('locked', [['  now = total += more;\n  signal(lock);', '  signal(lock);\n  now = total += more;']], 'the total written after it\'s given back', /as request 2 was made, .* the twin had left/);
  asked('locked', [['  waitFor(lock);\n  now = total += more;', '  now = total;\n  waitFor(lock);\n  now = total = now + more;']], 'the total read before the semaphore is held, which another thread may change meanwhile', /with 0x[0-9A-F]{8} set to 0x[0-9A-F]+ as request 1 was made/);
  asked('quiet', [['  if (on) ee_ei();\n', '']], 'interrupts never turned on again', /came back without making request \d+ of the original's, interrupts on/);
  asked('quiet', [['if (on) do ee_di(); while (ee_mfc0(12) & EE_STATUS_EIE);', 'if (on) ee_di(), ee_mfc0(12);']], 'interrupts taken to be off without a second try', /in the twin, and interrupts off \(di\), in the original/);
  asked('quiet', [['if (on) ee_ei();', 'ee_ei();']], 'interrupts turned on where they were off to begin with', /a request more than the original's 1, interrupts on/);
  asked('maker', [['asked[1] = most;\n  asked[2] = first;', 'asked[1] = first;\n  asked[2] = most;']], 'a structure on the stack with two of its words the wrong way round', /points at a structure whose word at 4 is/);
  asked('maker', [['if (id >= 0) lock', 'lock']], 'a refusal kept as if it were a semaphore', /answered 0x[89A-F]/);
  asked('until', [['while (of->left == 0) {', 'if (of->left == 0) {']], 'a wait that looks only once', /came back without making request 2/);
  asked('until', [['  while (of->left == 0) {', '  int left = of->left;\n  while (left == 0) {'], ['of->semaphore);\n  }', 'of->semaphore);\n    left = of->waiting;\n  }']], 'a wait that looks at the wrong word after it was woken', /request/);
  await tryAll();

  console.log('Calls through a pointer:');
  asked('told', [['(char *)of + entry->move, number + 1, total)', '(char *)of, number + 1, total)']], 'an object that isn\'t moved as its table says', /request 1 was a call through a pointer to 0x[0-9A-F]{8}, given .*, in the twin, and a call through a pointer/);
  asked('told', [['&of->table[1]', '&of->table[0]']], 'the function before it in the table', /was a call through a pointer/);
  asked('told', [['(int (*)(void *, int, int))entry->code)((char *)of + entry->move, number + 1, total)', '(int (*)(void *, int))entry->code)((char *)of + entry->move, number + 1)']], 'the last of its arguments left out', /the original gives the function it calls at 0x[0-9A-F]{8} at least 3 whole numbers, and the twin gives it 2 whole numbers/);
  asked('told', [['  int gave = (', '  int count = of->count, gave = ('], ['of->count += gave;', 'of->count = count + gave;']], 'a count read before the call, which the function called may change', /set to 0x[0-9A-F]+ as request 1 was made/);
  asked('told', [['  int gave = (', '  of->count++;\n  int gave = ('], ['of->count += gave;', 'of->count += gave - 1;']], 'a count changed before the call and put right after it', /as request 1 was made, .* the twin had left/);
  asked('around', [['  int gave = told(of, number);\n  return gave + of->count;', '  int count = of->count, gave = told(of, number);\n  return gave + count + gave;']], 'a count kept across a function that calls through a pointer itself', /set to 0x[0-9A-F]+ as request 1 was made/);
  asked('weighed', [['(of, ee_mul(a, b))', '(of, ee_mul(a, a))']], 'another float given', /was a call through a pointer/);
  asked('weighed', [['(f32 (*)(struct thing *, f32))of->table[0].code)(of, ee_mul(a, b))', '(f32 (*)(struct thing *))of->table[0].code)(of)']], 'the float left out', /at least 0 whole numbers and 1 float|at least 1 float/);
  asked('weighed', [['return ee_add(gave, gave);', 'return gave;']], 'the float it gives back taken once', /as floats' bits/);
  asked('chain', [['  while (of) {', '  if (of) {']], 'a list left after its first', /came back without making request 2 of the original's, a call through a pointer/);
  asked('chain', [['  while (of) {', '  while (of && many < 3) {']], 'a list never followed past its third', /came back without making request 4/);
  asked('handed', [['(of, &number);', '(of, (int *)number);']], 'a number given for the place it\'s in', /which is no local/);
  asked('handed', [['(of, &number);\n}\n\n/** 0x001004F4', '(of, &(int){ 0 });\n}\n\n/** 0x001004F4']], 'a place with something else in it', /the twin's local/);
  asked('measured', [['size.y < 8', 'size.y < 9']], 'what the call left there told apart one further on', /the twin gave back/);
  asked('measured', [['  struct extent size;', '  int size;'], ['(of, &size);\n  return size.y < 8 ? size.x + size.y : size.x;', '(of, (struct extent *)&size);\n  return size;']], 'a place too short for what the call leaves there', /at least 8 bytes/);
  asked('posted', [['letter.text, 12', 'letter.text, 11']], 'a text there a byte short', /the twin's local/);
  asked('posted', [['u8 text[12]; };', 'u8 text[8]; }; static u8 rest[16];'], ['fill(letter.text, 12, with)', 'fill(rest, 12, with), fill(letter.text, 8, with)']], 'a place too short for the text in it', /at least 20 bytes/);
  asked('posted', [['return letter.read;', 'return 0;']], 'what the call left there taken as it was before', /the twin gave back/);
  asked('posted', [['  letter.read = 0;\n', '']], 'a zero never put there', /the twin's local/);
  asked('lender', [['  int gave = lent(of, &number);\n  return gave', '  int was = number, gave = lent(of, &number);\n  number = was;\n  return gave']], 'a place on the stack kept across a function that gives it on', /the twin gave back/);
  asked('shine', [['int shine(int a) {\n', 'int shine(int a) {\n  if (a == 3) ((void (*)(void))0x00300000)();\n']], 'a call the original doesn\'t make', /a request more than the original's 0, a call through a pointer to 0x00300000/);
  await tryAll();

  console.log('A call that writes over the original\'s code:');
  {
    // run copies the two instructions it ends with over its own loop, so its second round runs those
    const given = (from, end, to) => {
      const registers = new Array(EE_REGISTERS.words).fill(0);
      [[4, from], [5, end], [6, to], [28, gpOf(elf)], [29, 0x01FFFF00], [31, 0x1000]].forEach(([n, value]) => { registers[n * 4] = value; });
      return registers;
    };
    const call = (...words) => original.call({ address: labels.run, span: sizes.get(labels.run), registers: given(...words) });
    const copy = [labels.values, labels.values + 16, labels.buffer], own = [labels.runOut, labels.runOut + 8, labels.runLoop];
    await original.image(imageOf(elf));
    const first = await call(...copy), over = await call(...own), after = await call(...copy);
    const said = answer => JSON.stringify([answer.end, answer.steps, answer.registers, [...answer.ran], answer.chunks.map(({ at, bytes }) => [at, [...bytes]])]);
    check(over.end === REWROTE && over.detail === labels.runLoop && first.end === 0, 'it ends as it runs what it wrote, and says so');
    check(first.registers[2 * 4] === labels.buffer + 16 && said(after) === said(first), `the same call before it and after it comes to the same (${first.steps} instructions and ${after.steps})`);
    const memory = { play: 'made-up play', number: 1, registers: given(...own), image: imageOf(elf), drop() {} };
    const run = (await tried([], {}, { of: address => (address === labels.run ? [memory] : []) })).run;
    check(run?.kind === 'same' && run.whole && run.compared === CALLS, `and a twin isn't held to it: ${run?.kind} ${run?.line}`);
  }

  console.log('From memories of play:');
  // The program's own play, in the check's processor: each function's start as play reaches it, its registers and the
  // memory then. On a real game those come from its recordings, played in the emulator.
  const registers = new Array(EE_REGISTERS.words).fill(0);
  registers[29 * 4] = 0x01FFFF00;
  registers[31 * 4] = 0x1000;
  registers[28 * 4] = gpOf(elf);
  await original.image(imageOf(elf));
  const addresses = functions.map(f => f.address);
  const played = await original.call({ address: labels.play, span: sizes.get(labels.play), registers, watch: addresses });
  const starts = played.starts.map(start => `${functions.find(f => f.address === start.address).name} ${start.number}`);
  check(played.end === 0 && starts.join() === 'play 1,moded 1,main 1,sum 1,fill 1,twice 1,lookup 1,wide 1,likely 1,pick 1,shine 1', `play tells of each function's first start, in order: ${starts.join(', ')}`);
  const folder = join(work, 'memories');
  const taken = await takeMemories({ plays: [{ name: 'made-up play', starts: played.starts }], addresses, folder, key: memoriesKey({ sha1: 'made-up', addresses, plays: ['made-up play'] }) });
  const memories = openMemories(folder);
  check(taken.memories === 11 && memories.of(labels.moded).length === 1 && new DataView(memories.of(labels.moded)[0].image.buffer).getUint32(labels.mode, true) === MODE, `a memory is kept of each, ${taken.memories} in ${taken.bytes} bytes, and moded's has the mode play set`);
  const fromPlay = await tried([], {}, memories);
  check(same.every(name => fromPlay[name]?.kind === 'same' && fromPlay[name].whole), `from them every twin is the same over every path, moded too (${same.filter(name => !fromPlay[name]?.whole).map(name => `${name} ${fromPlay[name]?.kind} ${fromPlay[name]?.line}`).join('; ')})`);
  const slip = [['return mode << 3 == 0x12350000 ? a + 1 : a;', 'return (uint32_t)mode << 3 == 0x12350000 ? a + 2 : a;']];
  const unseen = await tried(slip);
  check(unseen.moded?.kind === 'same' && !unseen.moded.whole, 'a slip on the way only play takes passes unseen from the program as it loads, with its path said to be left out');
  const seen = await tried(slip, {}, memories);
  check(seen.moded?.kind === 'differs' && /as play made it, from the memory of made-up play at its start 1/.test(seen.moded.line), `and is found from a memory of play: ${seen.moded?.line}`);
} finally {
  original.close();
}

// The tool as it's typed: the program as a game in games/, for as long as this takes, with its copy shown to the tools.
{
  console.log('Through npm run dp -- twin:');
  const NAME = 'test-ps2-twin', VERSION = `${NAME}/c`, COPIES = join(LOCAL, 'copies.json');
  const dp = (...args) => {
    const { status, stdout, stderr } = spawnSync(process.execPath, [join(REPO, 'tools', 'dp.mjs'), ...args], { cwd: REPO, encoding: 'utf8', maxBuffer: 2 ** 24 });
    return { status, out: stdout + stderr };
  };
  const tidy = () => rmSync(gameFolder(NAME), { recursive: true, force: true });
  const copies = existsSync(COPIES) ? readFileSync(COPIES) : null;
  tidy();
  try {
    const copy = join(work, 'made-up.elf');
    writeFileSync(copy, elf);
    mkdirSync(proofFolder(NAME), { recursive: true });
    const original = { console: 'ps2', name: 'Test PlayStation 2 Twin (World)', title: 'twins', code: '', sha1: createHash('sha1').update(elf).digest('hex') };
    writeFileSync(join(proofFolder(NAME), 'original.json'), `${JSON.stringify(original, null, 2)}\n`);
    writeFileSync(join(proofFolder(NAME), 'addresses.json'), `${JSON.stringify({ addresses: Object.fromEntries([...named].map(([name, address]) => [name, address.toString(16).toUpperCase().padStart(8, '0')])) }, null, 2)}\n`);
    // a version is known by its page, which is written as `new` writes one
    mkdirSync(join(gameFolder(VERSION), 'src'), { recursive: true });
    writeFileSync(join(gameFolder(VERSION), 'index.html'), startingFiles(NAME, original, { language: 'c' })['index.html']);
    writeFileSync(join(gameFolder(VERSION), 'src', 'game.c'), game);
    let run = dp('rom', copy);
    check(run.status === 0 && run.out.includes(NAME), 'rom knows the program\'s copy');
    run = dp('codemap', NAME);
    check(run.status === 0 && /40 functions/.test(run.out), `its code map is made from the copy: ${run.out.trim().split('\n').at(-1)}`);
    run = dp('twin', VERSION, '--calls', String(CALLS));
    check(run.status === 0 && /35 of 37 functions left the same memory/.test(run.out) && /34 of those 35 took every path/.test(run.out), `every twin of the version is checked, and it ends with 0: ${run.out.trim().split('\n').slice(-2).join(' ')}`);
    check((run.out.match(/The same memory/g) ?? []).length === 35 && (run.out.match(/Not checked/g) ?? []).length === 2, 'a line for each twin');
    run = dp('twin', '--seed', '9', VERSION, 'func_00100158', '--calls', '200');
    check(run.status === 0 && /1 of 1 function left the same memory/.test(run.out), `one function, by its label, with an option before the version: ${run.out.trim().split('\n').at(-1)}`);
    run = dp('twin', NAME, 'lookup', '--calls', '200');
    check(run.status === 0 && /1 of 1 function/.test(run.out), 'the game\'s name alone means its version in C, and a twin is named by its own name');
    // made a function at a time: twin keeps each proof it finds over enough calls, and a proof goes stale with its twin
    run = dp('proofs', VERSION, '--start');
    check(run.status === 0 && /made a function at a time/.test(run.out), `proofs --start makes it a version made a function at a time: ${run.out.trim().split('\n').at(-1)}`);
    run = dp('twin', VERSION, 'sum', '--calls', '200');
    check(run.status === 0 && /Nothing was kept as proven: a proof by the same memory is over 1,000 calls/.test(run.out), 'a proof isn\'t kept over fewer than 1,000 calls');
    run = dp('twin', VERSION, 'sum', '--calls', '1000');
    check(run.status === 0 && /1 function kept as proven by the same memory in games\/test-ps2-twin\/c\/proof\/proofs\//.test(run.out), `over 1,000 calls, a twin proven is kept: ${run.out.trim().split('\n').at(-1)}`);
    run = dp('proofs', VERSION, '--check');
    check(run.status === 0, `and its proof holds, the original's side read from the program twin kept: ${run.out.trim().split('\n').at(-1)}`);
    run = dp('proofs', VERSION);
    check(run.status === 0 && /1 of 40 functions proven, 0 by the same bytes and 1 by the same memory/.test(run.out), `proofs says where the version stands: ${run.out.trim().split('\n')[0]}`);
    writeFileSync(join(gameFolder(VERSION), 'src', 'game.c'), game.replace('return a + b;', 'return a - b;'));
    run = dp('proofs', VERSION, '--check');
    check(run.status !== 0 && /sum/.test(run.out) && /changed/.test(run.out), `a twin changed since its proof makes the check fail: ${run.out.trim().split('\n').find(line => /sum/.test(line))}`);
    run = dp('twin', VERSION, 'sum', '--calls', '200');
    check(run.status === 3 && /Differs  0x00100094 sum: call \d+, sum\(/.test(run.out), `a twin that differs ends it with 3: ${run.out.trim().split('\n').find(line => /Differs/.test(line))}`);
    run = dp('twin', VERSION, '--memories');
    check(run.status === 1 && /has no recording one console plays, so there's no play to take memories from/.test(run.out), 'memories of play are asked of the game\'s recordings, and it says it has none');
  } finally {
    tidy();
    if (copies) writeFileSync(COPIES, copies);
    else rmSync(COPIES, { force: true });
  }
  check(!existsSync(gameFolder(NAME)), 'nothing is left behind');
}

rmSync(work, { recursive: true, force: true });
check(tracked() === before, 'nothing the repository tracks has changed');
if (failures.length) {
  console.log(`\n${failures.length} failed.`);
  process.exit(1);
}
console.log('\nThe PlayStation 2\'s function check does what it says.');

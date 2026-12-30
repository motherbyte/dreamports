// Chance-made PlayStation 2 functions, encoded and run by an R5900 interpreter here, check that decidedAcross
// (tools/ps2/decided-across.mjs) never calls a branch way impossible when a real run takes it.

import test from 'node:test';
import assert from 'node:assert/strict';
import { REGISTERS, encode, decode } from '../ps2/ee.mjs';
import { decidedAcross } from '../ps2/decided-across.mjs';

const MASK64 = (1n << 64n) - 1n;
const u64 = value => BigInt.asUintN(64, value);
const s64 = value => BigInt.asIntN(64, value);
const sign32 = value => BigInt.asUintN(64, BigInt.asIntN(32, value));
const sign16 = value => BigInt.asUintN(64, BigInt.asIntN(16, value));
const sign8 = value => BigInt.asUintN(64, BigInt.asIntN(8, value));
const MASKS = [0n, 0xFFn, 0xFFFFn, 0xFFFFFFn, 0xFFFFFFFFn, 0xFFFFFFFFFFn, 0xFFFFFFFFFFFFn, 0xFFFFFFFFFFFFFFn, MASK64];

function rngFrom(seed) {
  let state = seed >>> 0;
  return () => {
    state = (state + 0x6D2B79F5) >>> 0;
    let t = Math.imul(state ^ (state >>> 15), state | 1);
    t = (t + Math.imul(t ^ (t >>> 7), t | 61)) >>> 0;
    return (t ^ (t >>> 14)) >>> 0;
  };
}

const EDGES = [
  0n, 1n, -1n, 2n, -2n, 3n, 4n, 7n, 8n, 16n, 31n, 32n,
  0x7FFFFFFFn, -0x80000000n, 0x80000000n, 0xFFFFn, 0x10000n,
  0xFFFFFFFFn, 0x100000000n, 0x100000001n,
  0x7FFFFFFFFFFFFFFFn, -0x8000000000000000n,
];
const pickEdge = next => u64(EDGES[next() % EDGES.length]);
const random64 = next => u64((BigInt(next()) << 32n) | BigInt(next()));
const randomValue = next => (next() % 5 === 0 ? random64(next) : pickEdge(next));

const CLOBBERED = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 24, 25, 31];
const DELAYED = new Set(['branch', 'jump', 'call', 'return', 'switch']);
const INTERPRETED = new Set([
  'nop', 'move', 'neg', 'negu', 'dneg', 'dnegu', 'not', 'li',
  'addu', 'subu', 'addiu', 'sll', 'srl', 'sra', 'sllv', 'srlv', 'srav', 'mult', 'lui',
  'daddu', 'dsubu', 'daddiu', 'and', 'or', 'xor', 'nor', 'andi', 'ori', 'xori',
  'slt', 'sltu', 'slti', 'sltiu', 'movz', 'movn',
  'dsll', 'dsrl', 'dsra', 'dsll32', 'dsrl32', 'dsra32', 'dsllv', 'dsrlv', 'dsrav',
  'beq', 'beqz', 'beql', 'beqzl', 'bne', 'bnez', 'bnel', 'bnezl',
  'bltz', 'bgez', 'blez', 'bgtz', 'bltzl', 'bgezl', 'blezl', 'bgtzl',
  'j', 'jal', 'jalr', 'jr', 'syscall',
  'lb', 'lbu', 'lh', 'lhu', 'lw', 'lwu', 'ld', 'ldl', 'ldr', 'lwc1', 'mfc1',
  'sb', 'sh', 'sw', 'sd', 'swc1',
]);

function execute(program, startPc, initialRegs, options = {}) {
  const { address, decoded } = program;
  const regs = Array.from(initialRegs ?? [], value => u64(value));
  while (regs.length < 32) regs.push(0n);
  regs[0] = 0n;
  const next = options.next ?? rngFrom(1);
  const rereads = !!options.rereads;
  const maxSteps = options.maxSteps ?? 260;
  const seen = options.seen ?? new Map();
  const bytes = new Map(options.bytes ?? []);
  const fpr = new Array(32).fill(0n);
  const set = (index, value) => { if (index !== 0) regs[index] = u64(value); };

  // a place is the lowest 32 bits of what the registers make
  const placeOf = d => (regs[d.rs] + BigInt(d.imm)) & 0xFFFFFFFFn;
  const readValue = (addr, size) => {
    const mask = MASKS[size];
    if (!rereads) return randomValue(next) & mask;
    let all = true, any = false;
    for (let i = 0; i < size; i++) {
      if (bytes.has(u64(addr + BigInt(i)))) any = true;
      else all = false;
    }
    if (!all) {
      if (!any) {
        const value = randomValue(next) & mask;
        for (let i = 0; i < size; i++) bytes.set(u64(addr + BigInt(i)), Number((value >> BigInt(8 * i)) & 0xFFn));
      } else {
        for (let i = 0; i < size; i++) {
          const at = u64(addr + BigInt(i));
          if (!bytes.has(at)) bytes.set(at, Number(randomValue(next) & 0xFFn));
        }
      }
    }
    let value = 0n;
    for (let i = 0; i < size; i++) value |= BigInt(bytes.get(u64(addr + BigInt(i)))) << BigInt(8 * i);
    return value;
  };
  const writeValue = (addr, value, size) => {
    if (!rereads) return;
    const bits = u64(value);
    for (let i = 0; i < size; i++) bytes.set(u64(addr + BigInt(i)), Number((bits >> BigInt(8 * i)) & 0xFFn));
  };
  const clobber = () => {
    for (const index of CLOBBERED) regs[index] = randomValue(next);
    if (rereads) bytes.clear();
  };

  let pc = Math.floor((startPc - address) / 4);
  let pending = null;
  let steps = 0;
  while (steps < maxSteps && pc >= 0 && pc < decoded.length) {
    const cur = pc;
    const d = decoded[cur];
    if (!d) throw new Error(`no instruction at 0x${(address + cur * 4).toString(16)}`);
    const word = program.words[cur];
    const wasDelay = pending;
    pending = null;
    let nextPc = cur + 1;
    let newPending = null;
    let branchTaken = null;

    switch (d.name) {
      case 'nop': break;
      case 'move': set(d.rd, regs[d.rs]); break;
      case 'neg': case 'negu': set(d.rd, sign32(-regs[d.rt])); break;
      case 'dneg': case 'dnegu': set(d.rd, u64(-regs[d.rt])); break;
      case 'not': set(d.rd, u64(~regs[d.rs])); break;
      case 'li': set(d.rt, sign32(BigInt(d.imm))); break;
      case 'addu': set(d.rd, sign32(regs[d.rs] + regs[d.rt])); break;
      case 'subu': set(d.rd, sign32(regs[d.rs] - regs[d.rt])); break;
      case 'addiu': set(d.rt, sign32(regs[d.rs] + BigInt(d.imm))); break;
      case 'sll': set(d.rd, sign32(regs[d.rt] << BigInt((word >>> 6) & 31))); break;
      case 'srl': set(d.rd, sign32((regs[d.rt] & 0xFFFFFFFFn) >> BigInt((word >>> 6) & 31))); break;
      case 'sra': set(d.rd, sign32(BigInt.asIntN(32, regs[d.rt]) >> BigInt((word >>> 6) & 31))); break;
      case 'sllv': set(d.rd, sign32(regs[d.rt] << (regs[d.rs] & 31n))); break;
      case 'srlv': set(d.rd, sign32((regs[d.rt] & 0xFFFFFFFFn) >> (regs[d.rs] & 31n))); break;
      case 'srav': set(d.rd, sign32(BigInt.asIntN(32, regs[d.rt]) >> (regs[d.rs] & 31n))); break;
      case 'mult': set(d.rd, sign32(BigInt.asIntN(32, regs[d.rs]) * BigInt.asIntN(32, regs[d.rt]))); break;
      case 'lui': set(d.rt, sign32(BigInt(d.imm) << 16n)); break;
      case 'daddu': set(d.rd, regs[d.rs] + regs[d.rt]); break;
      case 'dsubu': set(d.rd, regs[d.rs] - regs[d.rt]); break;
      case 'daddiu': set(d.rt, regs[d.rs] + BigInt(d.imm)); break;
      case 'and': set(d.rd, regs[d.rs] & regs[d.rt]); break;
      case 'or': set(d.rd, regs[d.rs] | regs[d.rt]); break;
      case 'xor': set(d.rd, regs[d.rs] ^ regs[d.rt]); break;
      case 'nor': set(d.rd, ~(regs[d.rs] | regs[d.rt])); break;
      case 'andi': set(d.rt, regs[d.rs] & BigInt(d.imm)); break;
      case 'ori': set(d.rt, regs[d.rs] | BigInt(d.imm)); break;
      case 'xori': set(d.rt, regs[d.rs] ^ BigInt(d.imm)); break;
      case 'slt': set(d.rd, s64(regs[d.rs]) < s64(regs[d.rt]) ? 1n : 0n); break;
      case 'sltu': set(d.rd, regs[d.rs] < regs[d.rt] ? 1n : 0n); break;
      case 'slti': set(d.rt, s64(regs[d.rs]) < BigInt(d.imm) ? 1n : 0n); break;
      case 'sltiu': set(d.rt, regs[d.rs] < u64(BigInt(d.imm)) ? 1n : 0n); break;
      case 'movz': if (regs[d.rt] === 0n) set(d.rd, regs[d.rs]); break;
      case 'movn': if (regs[d.rt] !== 0n) set(d.rd, regs[d.rs]); break;
      case 'dsll': set(d.rd, regs[d.rt] << BigInt((word >>> 6) & 31)); break;
      case 'dsrl': set(d.rd, regs[d.rt] >> BigInt((word >>> 6) & 31)); break;
      case 'dsra': set(d.rd, s64(regs[d.rt]) >> BigInt((word >>> 6) & 31)); break;
      case 'dsll32': set(d.rd, regs[d.rt] << BigInt(32 + ((word >>> 6) & 31))); break;
      case 'dsrl32': set(d.rd, regs[d.rt] >> BigInt(32 + ((word >>> 6) & 31))); break;
      case 'dsra32': set(d.rd, s64(regs[d.rt]) >> BigInt(32 + ((word >>> 6) & 31))); break;
      case 'dsllv': set(d.rd, regs[d.rt] << (regs[d.rs] & 63n)); break;
      case 'dsrlv': set(d.rd, regs[d.rt] >> (regs[d.rs] & 63n)); break;
      case 'dsrav': set(d.rd, s64(regs[d.rt]) >> (regs[d.rs] & 63n)); break;

      case 'beq': case 'beqz': case 'beql': case 'beqzl':
        branchTaken = regs[d.rs] === regs[d.rt];
        break;
      case 'bne': case 'bnez': case 'bnel': case 'bnezl':
        branchTaken = regs[d.rs] !== regs[d.rt];
        break;
      case 'bltz': case 'bltzl': branchTaken = s64(regs[d.rs]) < 0n; break;
      case 'bgez': case 'bgezl': branchTaken = s64(regs[d.rs]) >= 0n; break;
      case 'blez': case 'blezl': branchTaken = s64(regs[d.rs]) <= 0n; break;
      case 'bgtz': case 'bgtzl': branchTaken = s64(regs[d.rs]) > 0n; break;

      case 'j': {
        const target = Math.floor((d.target - address) / 4);
        newPending = { nextPc: target, call: false, refresh: target <= cur };
        nextPc = cur + 1;
        break;
      }
      case 'jal': case 'jalr': case 'bal': {
        newPending = { nextPc: cur + 2, call: true, refresh: false };
        nextPc = cur + 1;
        break;
      }
      case 'jr': {
        newPending = { nextPc: -1, call: false, refresh: false };
        nextPc = cur + 1;
        break;
      }
      case 'syscall': {
        for (let index = 1; index < 32; index++) regs[index] = randomValue(next);
        regs[29] &= ~7n;
        if (rereads) bytes.clear();
        break;
      }

      case 'lb': case 'lbu': case 'lh': case 'lhu': case 'lw': case 'lwu': case 'ld': {
        const size = d.name === 'lb' || d.name === 'lbu' ? 1 : d.name === 'lh' || d.name === 'lhu' ? 2 : d.name === 'ld' ? 8 : 4;
        const value = readValue(placeOf(d), size);
        if (d.name === 'lb') set(d.rt, sign8(value));
        else if (d.name === 'lh') set(d.rt, sign16(value));
        else if (d.name === 'lw') set(d.rt, sign32(value));
        else set(d.rt, value);
        break;
      }
      case 'ldl': case 'ldr': set(d.rt, randomValue(next)); break;
      case 'lwc1': fpr[d.rt] = readValue(placeOf(d), 4) & 0xFFFFFFFFn; break;
      case 'mfc1': set(d.rt, sign32(fpr[d.rd])); break;
      case 'sb': case 'sh': case 'sw': case 'sd': {
        const size = d.name === 'sb' ? 1 : d.name === 'sh' ? 2 : d.name === 'sw' ? 4 : 8;
        writeValue(placeOf(d), regs[d.rt], size);
        break;
      }
      case 'swc1': writeValue(placeOf(d), fpr[d.rt], 4); break;
      default:
        throw new Error(`the interpreter has no rule for ${d.name} (${d.text})`);
    }

    if (branchTaken !== null) {
      const branchAddress = address + cur * 4;
      seen.set(branchAddress, (seen.get(branchAddress) ?? 0) | (branchTaken ? 1 : 2));
      if (d.likely && !branchTaken) {
        nextPc = cur + 2;
      } else {
        const target = Math.floor((d.target - address) / 4);
        newPending = { nextPc: branchTaken ? target : cur + 2, call: false, refresh: branchTaken && target <= cur };
        nextPc = cur + 1;
      }
    }

    steps++;
    if (wasDelay) {
      if (wasDelay.call) clobber();
      if (wasDelay.refresh && rereads) bytes.clear();
      nextPc = wasDelay.nextPc;
    }
    pending = newPending;
    pc = nextPc;
  }
  return { regs, fpr, bytes, steps, seen, pc };
}

function assemble(lines, base = 0x00100000) {
  const labels = new Map();
  const code = [];
  for (const raw of lines) {
    const line = raw.trim();
    if (!line) continue;
    if (line.endsWith(':')) {
      labels.set(line.slice(0, -1), code.length);
      continue;
    }
    code.push(line);
  }
  const words = new Uint32Array(code.length);
  const decoded = new Array(code.length);
  for (let i = 0; i < code.length; i++) {
    const at = base + i * 4;
    const text = code[i].replace(/[A-Za-z_]\w*/g, token => labels.has(token) ? `0x${(base + labels.get(token) * 4).toString(16)}` : token);
    words[i] = encode(text, at);
    decoded[i] = decode(words[i], at);
    if (!decoded[i]) throw new Error(`the word for "${text}" at 0x${at.toString(16)} does not decode`);
  }
  return { address: base, words, decoded };
}

const rnum = name => {
  const found = REGISTERS.indexOf(name.replace(/^\$/, ''));
  if (found < 0) throw new Error(`no register named ${name}`);
  return found;
};

function initialRegisters(next, restrictInputs) {
  const regs = new Array(32).fill(0n);
  for (let index = 1; index < 32; index++) regs[index] = randomValue(next);
  if (restrictInputs) for (let index = 4; index <= 11; index++) regs[index] = sign32(pickEdge(next));
  const copies = 1 + next() % 3;
  for (let n = 0; n < copies; n++) {
    const src = 1 + next() % 31;
    const dst = 1 + next() % 31;
    if (dst === 29) continue;
    if (restrictInputs && dst >= 4 && dst <= 11 && (src < 4 || src > 11)) continue;
    regs[dst] = regs[src];
  }
  regs[29] = u64(regs[29]) & ~7n;
  regs[0] = 0n;
  return regs;
}

const INPUT_NAMES = ['$a0', '$a1', '$a2', '$a3', '$t0', '$t1', '$t2', '$t3'];
const OTHER_NAMES = ['$t4', '$t5', '$t8', '$t9', '$s0', '$s1', '$v0', '$v1', '$at'];
const MEM_OFFSETS = [0, 8, 16, 24, 32, 48, 64, 96, 128];

function generateFunction(seed) {
  const next = rngFrom(seed);
  const base = 0x00100000 + ((next() & 0x3FF) << 2);
  const shuffled = list => {
    const made = list.slice();
    for (let i = made.length - 1; i > 0; i--) {
      const j = next() % (i + 1);
      const save = made[i];
      made[i] = made[j];
      made[j] = save;
    }
    return made;
  };
  const R = [...shuffled(INPUT_NAMES).slice(0, 3 + next() % 3), ...shuffled(OTHER_NAMES).slice(0, 2 + next() % 2)];
  const pick = list => list[next() % list.length];
  const pickReg = avoid => {
    const allowed = R.filter(name => !avoid.includes(name));
    return pick(allowed.length ? allowed : R);
  };
  const twoRegs = () => {
    const first = pick(R);
    return [first, pickReg([first])];
  };
  const threeRegs = () => {
    const first = pick(R);
    const second = pickReg([first]);
    return [first, second, pickReg([first, second])];
  };
  const fourRegs = () => {
    const [a, b] = twoRegs();
    const c = pickReg([a, b]);
    const d = pickReg([a, b, c]);
    return [a, b, c, d];
  };
  const memField = () => `${pick(MEM_OFFSETS)}(${pick(['$zero', '$sp', '$sp', pick(R)])})`;

  let labelSeq = 0;
  const newLabel = () => `L${labelSeq++}`;

  const smallImm = () => pick([-16, -8, -1, 0, 1, 2, 3, 4, 7, 8, 15, 16, 31, 63]);
  const cmpImm = () => pick([-32768, -1, 0, 1, 2, 3, 4, 7, 8, 15, 16, 31, 0x7FFF]);
  const maskImm = () => pick([0, 1, 3, 7, 15, 0xFF, 0x7FFF, 0x8000, 0xFFFF]);

  const simpleInstruction = (avoid = []) => {
    const pool = R.filter(name => !avoid.includes(name));
    const bag = pool.length >= 2 ? pool : R;
    const rd = pick(bag), rs = pick(bag), rt = pick(bag);
    switch (next() % 14) {
      case 0: return `addu ${rd}, ${rs}, ${rt}`;
      case 1: return `subu ${rd}, ${rs}, ${rt}`;
      case 2: return `addiu ${rt}, ${rs}, ${smallImm()}`;
      case 3: return `daddu ${rd}, ${rs}, ${rt}`;
      case 4: return `dsubu ${rd}, ${rs}, ${rt}`;
      case 5: return `daddiu ${rt}, ${rs}, ${smallImm()}`;
      case 6: return `${pick(['and', 'or', 'xor', 'nor'])} ${rd}, ${rs}, ${rt}`;
      case 7: return `${pick(['andi', 'ori', 'xori'])} ${rt}, ${rs}, ${maskImm()}`;
      case 8: return `${pick(['slt', 'sltu'])} ${rd}, ${rs}, ${rt}`;
      case 9: return `${pick(['slti', 'sltiu'])} ${rt}, ${rs}, ${cmpImm()}`;
      case 10: return `${pick(['sll', 'srl', 'sra'])} ${rd}, ${rt}, ${pick([0, 1, 2, 3, 4, 8, 16, 31])}`;
      case 11: return `${pick(['dsll', 'dsrl', 'dsra'])} ${rd}, ${rt}, ${pick([0, 1, 2, 3, 4, 8, 16, 31])}`;
      case 12: return `${pick(['movz', 'movn'])} ${rd}, ${rs}, ${rt}`;
      default: return pick([
        `sllv ${rd}, ${rt}, ${rs}`, `srlv ${rd}, ${rt}, ${rs}`, `srav ${rd}, ${rt}, ${rs}`,
        `mult ${rd}, ${rs}, ${rt}`, `lui ${rt}, ${pick([0, 1, 2, 0x7FFF, 0x8000, 0xFFFF])}`,
        `move ${rd}, ${rs}`, `dsll32 ${rd}, ${rt}, ${pick([0, 1, 2, 15, 31])}`,
        `dsrl32 ${rd}, ${rt}, ${pick([0, 1, 2, 15, 31])}`, `dsra32 ${rd}, ${rt}, ${pick([0, 1, 2, 15, 31])}`,
        `neg ${rd}, ${rt}`, `negu ${rd}, ${rt}`, `dneg ${rd}, ${rt}`, `dnegu ${rd}, ${rt}`, `not ${rd}, ${rs}`,
      ]);
    }
  };

  const patterns = [];
  const addPattern = (weight, make, decision = true) => patterns.push({ weight, make, decision });
  const callTarget = `0x${(base + 0x400).toString(16)}`;

  addPattern(2, () => {
    const [a, b] = twoRegs();
    const copy = next() % 2 ? `move ${b}, ${a}` : `addu ${b}, ${a}, $zero`;
    const branch = pick(['beq', 'bne', 'beql', 'bnel']);
    const end = newLabel();
    return [copy, `${branch} ${a}, ${b}, ${end}`, simpleInstruction(), simpleInstruction(), `${end}:`];
  });

  addPattern(2, () => {
    const [a, b, t1, t2] = fourRegs();
    const op = pick(['dsubu', 'subu', 'daddiu']);
    const first = op === 'daddiu' ? `${op} ${t1}, ${a}, -1` : `${op} ${t1}, ${a}, ${b}`;
    const second = op === 'daddiu' ? `${op} ${t2}, ${a}, -1` : `${op} ${t2}, ${a}, ${b}`;
    const branch = pick(['beq', 'bne', 'beql', 'bnel']);
    const end = newLabel();
    return [first, second, `${branch} ${t1}, ${t2}, ${end}`, simpleInstruction(), simpleInstruction(), `${end}:`];
  });

  addPattern(2, () => {
    const x = pick(R.filter(name => INPUT_NAMES.includes(name)));
    const tmp = pickReg([x]);
    const end = newLabel();
    return [`blez ${x}, ${end}`, 'nop', `addiu ${x}, ${x}, -1`, `bltz ${x}, ${end}`, simpleInstruction([x]), `addiu ${tmp}, ${tmp}, 1`, `${end}:`];
  });

  addPattern(2, () => {
    const r = pick(R);
    const skip = newLabel();
    const first = pick(['blez', 'bltz']);
    const second = first === 'blez' ? pick(['bgtz', 'bgtzl']) : pick(['bgez', 'bgezl']);
    return [`${first} ${r}, ${skip}`, 'nop', `${second} ${r}, ${skip}`, 'nop', simpleInstruction(), `${skip}:`];
  });

  addPattern(2, () => {
    const [r, t] = twoRegs();
    const mask = pick([1, 3, 7, 15]);
    const branch = pick(['beqz', 'bnez', 'beqzl', 'bnezl']);
    const end = newLabel();
    return [`andi ${t}, ${r}, ${mask}`, `sltiu ${t}, ${t}, ${mask + 1}`, `${branch} ${t}, ${end}`, simpleInstruction(), simpleInstruction(), `${end}:`];
  });

  addPattern(2, () => {
    const [r, t] = twoRegs();
    const op = pick(['slt', 'sltu']);
    const branch = pick(['beqz', 'bnez', 'beqzl', 'bnezl']);
    const end = newLabel();
    return [`${op} ${t}, ${r}, ${r}`, `${branch} ${t}, ${end}`, simpleInstruction(), simpleInstruction(), `${end}:`];
  });

  addPattern(2, () => {
    const [a, b, t] = threeRegs();
    const k1 = next() % 10, k2 = next() % 10;
    const branch = pick(['beqz', 'bnez', 'beqzl', 'bnezl']);
    const end = newLabel();
    return [`addiu ${a}, $zero, ${k1}`, `addiu ${b}, $zero, ${k2}`, `slt ${t}, ${a}, ${b}`, `${branch} ${t}, ${end}`, simpleInstruction(), simpleInstruction(), `${end}:`];
  });

  addPattern(2, () => {
    const c = pick(R);
    const k = 1 + next() % 3;
    const loop = newLabel();
    return [`addiu ${c}, $zero, ${k}`, `${loop}:`, simpleInstruction([c]), `addiu ${c}, ${c}, -1`, `bgtz ${c}, ${loop}`, simpleInstruction([c])];
  });

  addPattern(2, () => {
    const [n, c, t] = threeRegs();
    const loop = newLabel();
    return [`andi ${n}, ${n}, 3`, `addiu ${c}, $zero, 0`, `${loop}:`, `addiu ${c}, ${c}, 1`, `slt ${t}, ${c}, ${n}`, `bne ${t}, $zero, ${loop}`, 'nop'];
  });

  addPattern(1, () => {
    const [i, j] = twoRegs();
    const ki = 2 + next() % 2, kj = 2 + next() % 2;
    const outer = newLabel(), inner = newLabel();
    return [`addiu ${i}, $zero, ${ki}`, `${outer}:`, `addiu ${j}, $zero, ${kj}`, `${inner}:`, `addiu ${j}, ${j}, -1`, `bgtz ${j}, ${inner}`, 'nop', `addiu ${i}, ${i}, -1`, `bgtz ${i}, ${outer}`, 'nop'];
  });

  addPattern(2, () => {
    const [prev, now] = twoRegs();
    const off = memField();
    const loop = newLabel();
    return [`lw ${prev}, ${off}`, `${loop}:`, `lw ${now}, ${off}`, `beq ${now}, ${prev}, ${loop}`, 'nop'];
  });

  addPattern(2, () => {
    const [v1, v2] = twoRegs();
    const off = memField();
    const op = pick(['lw', 'lwu', 'lh', 'lhu', 'lb', 'lbu', 'ld']);
    const branch = pick(['beq', 'bne', 'beql', 'bnel']);
    const end = newLabel();
    return [`${op} ${v1}, ${off}`, `${op} ${v2}, ${off}`, `${branch} ${v1}, ${v2}, ${end}`, simpleInstruction(), simpleInstruction(), `${end}:`];
  });

  // a place read, tested and read again, with something in between that may write there
  addPattern(3, () => {
    const [v1, v2, x, base] = fourRegs();
    const place = `${pick(MEM_OFFSETS)}(${pick([base, '$sp'])})`;
    const between = pick([`sw ${x}, ${place}`, `sb ${x}, ${place}`, `sd ${x}, ${memField()}`, `jal ${callTarget}`, 'syscall', 'nop']);
    const end = newLabel();
    return [`lw ${v1}, ${place}`, `${pick(['beqz', 'bltz', 'blez'])} ${v1}, ${end}`, 'nop', between, 'nop', `lw ${v2}, ${place}`, `${pick(['beqz', 'bltz', 'blez'])} ${v2}, ${end}`, 'nop', simpleInstruction(), `${end}:`];
  });

  addPattern(1, () => {
    const [v1, v2] = twoRegs();
    const off = memField();
    const branch = pick(['beq', 'bne', 'beql', 'bnel']);
    const end = newLabel();
    return [`lwc1 $f0, ${off}`, `mfc1 ${v1}, $f0`, `lwc1 $f1, ${off}`, `mfc1 ${v2}, $f1`, `${branch} ${v1}, ${v2}, ${end}`, simpleInstruction(), simpleInstruction(), `${end}:`];
  });

  addPattern(2, () => {
    const [v] = twoRegs();
    const off = memField();
    const skip = newLabel();
    return [`lw ${v}, ${off}`, `beq ${v}, $zero, ${skip}`, 'nop', `bne ${v}, $zero, ${skip}`, 'nop', simpleInstruction(), `${skip}:`];
  });

  addPattern(2, () => {
    const [v, out] = twoRegs();
    const off = memField();
    const pair = pick([['sb', 'lbu'], ['sb', 'lb'], ['sh', 'lhu'], ['sh', 'lh'], ['sw', 'lw'], ['sd', 'ld']]);
    const value = 1 + next() % 100;
    const branch = pick(['beq', 'bne', 'beql', 'bnel']);
    const end = newLabel();
    return [`addiu ${v}, $zero, ${value}`, `${pair[0]} ${v}, ${off}`, `${pair[1]} ${out}, ${off}`, `${branch} ${out}, ${v}, ${end}`, simpleInstruction(), simpleInstruction(), `${end}:`];
  });

  addPattern(2, () => {
    const a = pick(R);
    const branch = pick(['beq', 'bne', 'beql', 'bnel']);
    const end = newLabel();
    const delay = simpleInstruction(['$s0', '$s1']);
    return [`move $s0, ${a}`, `move $s1, ${a}`, `jal ${callTarget}`, delay, `${branch} $s0, $s1, ${end}`, simpleInstruction(['$s0', '$s1']), simpleInstruction(['$s0', '$s1']), `${end}:`];
  });

  addPattern(2, () => {
    const t = pick(R);
    const branch = pick(['beq', 'bne', 'beql', 'bnel']);
    const end = newLabel();
    return [`addiu $s0, $zero, 5`, `jalr ${pick(R)}`, 'nop', `addiu ${t}, $zero, 5`, `${branch} $s0, ${t}, ${end}`, simpleInstruction(['$s0']), simpleInstruction(['$s0']), `${end}:`];
  });

  addPattern(1, () => {
    const a = pick(R.filter(name => CLOBBERED.includes(rnum(name))));
    const branch = pick(['beq', 'bne', 'beql', 'bnel']);
    const end = newLabel();
    return [`move $s0, ${a}`, `jal ${callTarget}`, 'nop', `${branch} $s0, ${a}, ${end}`, simpleInstruction(['$s0']), simpleInstruction(['$s0']), `${end}:`];
  });

  addPattern(2, () => {
    const [a, b, c] = threeRegs();
    const d = pickReg([a, b, c]);
    const e = pickReg([a, b, c, d]);
    const inner = newLabel(), join = newLabel();
    return [`beq ${a}, ${b}, ${join}`, simpleInstruction(), `bgtz ${c}, ${inner}`, simpleInstruction(), `addiu ${d}, ${d}, 1`, `${inner}:`, `addiu ${e}, ${e}, 1`, `${join}:`];
  });

  addPattern(2, () => {
    const c = pick(R);
    const k = 2 + next() % 2;
    const head = newLabel(), out = newLabel();
    return [`addiu ${c}, $zero, ${k}`, `${head}:`, `addiu ${c}, ${c}, -1`, `blez ${c}, ${out}`, simpleInstruction([c]), `j ${head}`, 'nop', `${out}:`];
  });

  addPattern(2, () => {
    const end = newLabel();
    if (next() % 3 === 0) {
      const a = pick(R), b = pick(R);
      const branch = pick(['beq', 'bne', 'beql', 'bnel']);
      return [`${branch} ${a}, ${b}, ${end}`, simpleInstruction(), simpleInstruction(), `${end}:`];
    }
    const a = pick(R);
    const kind = next() % 2;
    if (kind === 0) {
      const branch = pick(['beqz', 'bnez', 'beqzl', 'bnezl']);
      return [`${branch} ${a}, ${end}`, simpleInstruction(), simpleInstruction(), `${end}:`];
    }
    const branch = pick(['bltz', 'bgez', 'blez', 'bgtz', 'bltzl', 'bgezl', 'blezl', 'bgtzl']);
    return [`${branch} ${a}, ${end}`, simpleInstruction(), simpleInstruction(), `${end}:`];
  }, false);

  addPattern(1, () => {
    const lines = [];
    const count = 2 + next() % 2;
    for (let n = 0; n < count; n++) {
      const reg = pick(R);
      const off = memField();
      if (next() % 2 === 0) {
        const op = pick(['lb', 'lbu', 'lh', 'lhu', 'lw', 'lwu', 'ld', 'ldl', 'ldr']);
        lines.push(`${op} ${reg}, ${off}`);
      } else {
        const op = pick(['sb', 'sh', 'sw', 'sd']);
        lines.push(`${op} ${reg}, ${off}`);
      }
    }
    return lines;
  }, false);

  const choose = list => {
    const total = list.reduce((sum, one) => sum + one.weight, 0);
    let roll = next() % total;
    for (const one of list) {
      if (roll < one.weight) return one;
      roll -= one.weight;
    }
    return list[list.length - 1];
  };

  const targetLength = 8 + next() % 53;
  const decisionPatterns = patterns.filter(one => one.decision);
  const lines = [];
  let made = 0;
  let first = true;
  for (let tries = 0; tries < 80 && made < targetLength; tries++) {
    const chunk = choose(first ? decisionPatterns : patterns).make();
    const count = chunk.filter(line => !line.trim().endsWith(':')).length;
    if (!count) continue;
    if (made + count > 58) {
      if (made >= 6) continue;
      if (count > 58) continue;
    }
    lines.push(...chunk);
    made += count;
    first = false;
  }
  lines.push('jr $ra', 'nop');

  const program = assemble(lines, base);
  const delayed = new Set();
  for (let i = 0; i < program.decoded.length; i++) {
    const d = program.decoded[i];
    if (!INTERPRETED.has(d.name)) throw new Error(`seed ${seed}: the interpreter does not cover ${d.name} (${d.text})`);
    if (DELAYED.has(d.kind)) {
      delayed.add(i + 1);
      const after = program.decoded[i + 1];
      if (!after || DELAYED.has(after.kind)) throw new Error(`seed ${seed}: a branch or jump sits in a delay slot`);
    }
  }

  let entries = [];
  if (program.decoded.length > 10 && next() % 3 === 0) {
    const candidates = [];
    for (let i = 1; i <= program.decoded.length - 3; i++) if (!delayed.has(i)) candidates.push(i);
    if (candidates.length) {
      const count = Math.min(1 + next() % 2, candidates.length);
      const chosen = [];
      for (let n = 0; n < count; n++) chosen.push(candidates.splice(next() % candidates.length, 1)[0]);
      entries = chosen.sort((a, b) => a - b).map(i => base + i * 4);
    }
  }
  return { program, entries };
}

function runCase(lines, values = {}, options = {}) {
  const base = options.base ?? 0x00100000;
  const program = assemble(lines, base);
  const regs = new Array(32).fill(0n);
  for (const [name, value] of Object.entries(values)) regs[rnum(name)] = u64(value);
  const result = execute(program, base, regs, {
    next: rngFrom(options.seed ?? 12345),
    rereads: options.rereads ?? true,
    maxSteps: options.maxSteps ?? 1000,
    bytes: options.bytes,
  });
  return { ...result, program, reg: name => result.regs[rnum(name)] };
}

test('the interpreter does the EE 32-bit arithmetic with sign extension', () => {
  const added = runCase(['daddiu $t0, $a0, 1', 'addiu $t1, $a0, 1'], { a0: 0x7FFFFFFFn });
  assert.equal(added.reg('t0'), 0x80000000n);
  assert.equal(added.reg('t1'), 0xFFFFFFFF80000000n);
  assert.ok(s64(added.reg('t0')) > 0n, 'daddiu of 0x7FFFFFFF and 1 is positive');
  assert.ok(s64(added.reg('t1')) < 0n, 'addiu of 0x7FFFFFFF and 1 is negative');

  const limits = runCase([
    'sltiu $t0, $a0, -1',
    'sltiu $t1, $a1, -1',
    'sltiu $t2, $a2, 0',
    'sltiu $t3, $a3, -32768',
  ], { a0: 0n, a1: -1n, a2: 5n, a3: 0xFFFFFFFFFFFF7FFFn });
  assert.equal(limits.reg('t0'), 1n, 'unsigned compare against sign-extended -1');
  assert.equal(limits.reg('t1'), 0n, 'all ones is not below all ones');
  assert.equal(limits.reg('t2'), 0n, 'nothing is below zero unsigned');
  assert.equal(limits.reg('t3'), 1n, 'a negative immediate is sign-extended before the unsigned compare');

  const shifted = runCase([
    'sll $a0, $a0, 0',
    'srl $t0, $a1, 0',
    'sra $t1, $a2, 4',
  ], { a0: 0x12345678FFFFFFFFn, a1: 0x80000000n, a2: 0x80000000n });
  assert.equal(shifted.reg('a0'), 0xFFFFFFFFFFFFFFFFn);
  assert.equal(shifted.reg('t0'), 0xFFFFFFFF80000000n);
  assert.equal(shifted.reg('t1'), 0xFFFFFFFFF8000000n);

  const wrapped = runCase([
    'addu $t0, $a0, $a1',
    'subu $t1, $a0, $a1',
    'mult $t2, $a2, $a3',
    'sllv $t3, $t6, $t7',
    'srlv $t4, $a2, $t7',
    'srav $t5, $a2, $t7',
  ], { a0: 0x7FFFFFFFn, a1: 1n, a2: -2n, a3: 3n, t6: 1n, t7: 1n });
  assert.equal(wrapped.reg('t0'), 0xFFFFFFFF80000000n);
  assert.equal(wrapped.reg('t1'), 0x7FFFFFFEn);
  assert.equal(wrapped.reg('t2'), 0xFFFFFFFFFFFFFFFAn);
  assert.equal(wrapped.reg('t3'), 2n);
  assert.equal(wrapped.reg('t4'), 0x7FFFFFFFn);
  assert.equal(wrapped.reg('t5'), 0xFFFFFFFFFFFFFFFFn);
});

test('the interpreter keeps 64-bit values and compares them the right way', () => {
  const wide = runCase([
    'daddu $t0, $a0, $a1',
    'dsubu $t1, $a0, $a1',
    'dsll32 $t2, $a1, 31',
    'dsrl32 $t3, $t2, 31',
    'dsra32 $t4, $t2, 31',
    'ori $t5, $a2, 0x7FFF',
    'andi $t6, $a0, 0xFFFF',
    'nor $t7, $zero, $zero',
  ], { a0: -1n, a1: 1n, a2: 0x8000000000000000n });
  assert.equal(wide.reg('t0'), 0n);
  assert.equal(wide.reg('t1'), 0xFFFFFFFFFFFFFFFEn);
  assert.equal(wide.reg('t2'), 0x8000000000000000n);
  assert.equal(wide.reg('t3'), 1n);
  assert.equal(wide.reg('t4'), 0xFFFFFFFFFFFFFFFFn);
  assert.equal(wide.reg('t5'), 0x8000000000007FFFn);
  assert.equal(wide.reg('t6'), 0xFFFFn);
  assert.equal(wide.reg('t7'), 0xFFFFFFFFFFFFFFFFn);

  const compared = runCase([
    'slt $t0, $a0, $a1',
    'sltu $t1, $a0, $a1',
    'slti $t2, $a0, -1',
    'slti $t3, $a0, 0',
    'movz $t4, $a1, $a2',
    'movn $t5, $a1, $a2',
    'movz $t6, $a1, $zero',
    'movn $zero, $a1, $a3',
  ], { a0: -1n, a1: 1n, a2: 1n, a3: 1n });
  assert.equal(compared.reg('t0'), 1n, 'signed compare of -1 and 1');
  assert.equal(compared.reg('t1'), 0n, 'unsigned compare of all ones and 1');
  assert.equal(compared.reg('t2'), 0n);
  assert.equal(compared.reg('t3'), 1n);
  assert.equal(compared.reg('t4'), 0n, 'movz does nothing for a nonzero test');
  assert.equal(compared.reg('t5'), 1n);
  assert.equal(compared.reg('t6'), 1n);
  assert.equal(compared.reg('zero'), 0n);

  const moved = runCase(['addiu $zero, $zero, 5'], {});
  assert.equal(moved.reg('zero'), 0n);
});

test('branches read their condition before the delay slot and likely ones skip it', () => {
  const lines = [
    'beql $a0, $a1, Ltake',
    'addiu $t0, $zero, 1',
    'addiu $t1, $zero, 2',
    'jr $ra',
    'nop',
    'Ltake:',
    'addiu $t1, $zero, 3',
    'jr $ra',
    'nop',
  ];
  const taken = runCase(lines, { a0: 5n, a1: 5n });
  assert.equal(taken.reg('t0'), 1n, 'a taken likely branch runs its delay slot');
  assert.equal(taken.reg('t1'), 3n);
  const skipped = runCase(lines, { a0: 5n, a1: 6n });
  assert.equal(skipped.reg('t0'), 0n, 'a not taken likely branch skips its delay slot');
  assert.equal(skipped.reg('t1'), 2n);

  const normal = runCase([
    'beq $a0, $a1, Lskip',
    'addiu $t0, $zero, 7',
    'addiu $t1, $zero, 9',
    'jr $ra',
    'nop',
    'Lskip:',
    'addiu $t1, $zero, 11',
    'jr $ra',
    'nop',
  ], { a0: 1n, a1: 2n });
  assert.equal(normal.reg('t0'), 7n, 'a normal branch runs its delay slot even when not taken');
  assert.equal(normal.reg('t1'), 9n);

  const before = runCase([
    'beq $a0, $a1, Lgo',
    'addiu $a0, $a0, 1',
    'addiu $t0, $zero, 1',
    'jr $ra',
    'nop',
    'Lgo:',
    'addiu $t0, $zero, 2',
    'jr $ra',
    'nop',
  ], { a0: 5n, a1: 5n });
  assert.equal(before.reg('t0'), 2n, 'the condition was read before the delay slot changed it');
});

test('loads and stores move the right bytes little endian', () => {
  const r = runCase([
    'sd $a0, 16($zero)',
    'lw $t0, 16($zero)',
    'lwu $t1, 20($zero)',
    'lw $t2, 20($zero)',
    'lb $t3, 23($zero)',
    'lbu $t4, 23($zero)',
    'lh $t5, 22($zero)',
    'lhu $t6, 22($zero)',
    'ld $t7, 16($zero)',
  ], { a0: 0x8877665544332211n }, { rereads: true });
  assert.equal(r.reg('t0'), 0x0000000044332211n);
  assert.equal(r.reg('t1'), 0x0000000088776655n);
  assert.equal(r.reg('t2'), 0xFFFFFFFF88776655n);
  assert.equal(r.reg('t3'), 0xFFFFFFFFFFFFFF88n);
  assert.equal(r.reg('t4'), 0x88n);
  assert.equal(r.reg('t5'), 0xFFFFFFFFFFFF8877n);
  assert.equal(r.reg('t6'), 0x8877n);
  assert.equal(r.reg('t7'), 0x8877665544332211n);

  const packed = runCase([
    'sw $a0, 32($zero)',
    'lwc1 $f0, 32($zero)',
    'mfc1 $t0, $f0',
  ], { a0: 0x80000001n }, { rereads: true });
  assert.equal(packed.reg('t0'), 0xFFFFFFFF80000001n);
});

test('a call runs its delay slot, clobbers volatile registers and keeps saved ones', () => {
  const lines = [
    'addiu $s0, $zero, 7',
    'addiu $s1, $zero, 9',
    'addiu $a0, $zero, 7',
    'addiu $t0, $zero, 9',
    'jal 0x00100400',
    'addiu $s2, $zero, 3',
    'addiu $s3, $zero, 4',
    'jr $ra',
    'nop',
  ];
  let clobbered = false;
  for (let seed = 1; seed <= 30; seed++) {
    const r = runCase(lines, {}, { seed });
    assert.equal(r.reg('s0'), 7n);
    assert.equal(r.reg('s1'), 9n);
    assert.equal(r.reg('s2'), 3n, 'the call delay slot ran before the call');
    assert.equal(r.reg('s3'), 4n, 'execution went on after the call');
    assert.equal(r.reg('zero'), 0n);
    if (r.reg('t0') !== 9n) clobbered = true;
  }
  assert.ok(clobbered, 'a call should leave something else in a volatile register');
});

test('a syscall leaves anything in the registers and carries on', () => {
  const lines = [
    'addiu $s0, $zero, 7',
    'addiu $s2, $zero, 11',
    'syscall',
    'addiu $s1, $zero, 3',
    'jr $ra',
    'nop',
  ];
  let changed = false;
  for (let seed = 1; seed <= 30; seed++) {
    const r = runCase(lines, {}, { seed });
    assert.equal(r.reg('s1'), 3n);
    assert.equal(r.reg('zero'), 0n);
    if (r.reg('s0') !== 7n || r.reg('s2') !== 11n) changed = true;
  }
  assert.ok(changed, 'a syscall should be able to change a saved register');
});

test('rereads decides whether two loads of one place can differ', () => {
  const lines = [
    'lw $t0, 16($zero)',
    'lw $t1, 16($zero)',
    'beq $t0, $t1, Lsame',
    'nop',
    'addiu $a0, $zero, 1',
    'jr $ra',
    'nop',
    'Lsame:',
    'addiu $a0, $zero, 2',
    'jr $ra',
    'nop',
  ];
  for (let seed = 1; seed <= 20; seed++) {
    const stable = runCase(lines, {}, { seed, rereads: true });
    assert.equal(stable.reg('a0'), 2n, 'the same place reads the same with rereads');
  }
  let differed = false;
  for (let seed = 1; seed <= 40; seed++) {
    const loose = runCase(lines, {}, { seed, rereads: false });
    if (loose.reg('a0') === 1n) differed = true;
  }
  assert.ok(differed, 'without rereads the same place may read differently');
});

test('ldl and ldr give back 64-bit values that may differ', () => {
  let seen = null, differed = false;
  for (let seed = 1; seed <= 6; seed++) {
    const r = runCase(['ldl $t0, 16($zero)', 'ldr $t1, 24($zero)'], {}, { seed, rereads: true });
    assert.ok(r.reg('t0') <= MASK64 && r.reg('t1') <= MASK64);
    if (seen !== null && (r.reg('t0') !== seen.t0 || r.reg('t1') !== seen.t1)) differed = true;
    seen = { t0: r.reg('t0'), t1: r.reg('t1') };
  }
  assert.ok(differed, 'ldl and ldr may be random');
});

test('decidedAcross never rules out a way a chance-made function took', t => {
  const functions = Number.parseInt(process.env.CHANCE_FUNCTIONS ?? '1500', 10);
  const baseSeed = Number.parseInt(process.env.CHANCE_SEED ?? '1592590886', 10) >>> 0;
  let runs = 0;
  let decidedWays = 0;
  for (let index = 0; index < functions; index++) {
    const seed = (baseSeed + Math.imul(index + 1, 0x9E3779B1)) >>> 0;
    const { program, entries } = generateFunction(seed);
    // how many ways a place keeps apart, few of them now and then, so what's kept when they're made one is tried too
    const most = [1, 2, 4, undefined][index % 4];
    for (const inputs of [false, true]) {
      for (const rereads of [false, true]) {
        const seen = new Map();
        const rng = rngFrom((seed ^ (inputs ? 0xA5A5A5A5 : 0) ^ (rereads ? 0x5A5A5A5A : 0)) >>> 0);
        for (let run = 0; run < 8; run++) {
          let startPc = program.address;
          if (entries.length && run > 0 && run % 3 === 0) startPc = entries[(Math.floor(run / 3) - 1) % entries.length];
          const regs = initialRegisters(rng, inputs && startPc === program.address);
          execute(program, startPc, regs, { rereads, next: rng, maxSteps: 240, seen });
          runs++;
        }
        const decided = decidedAcross({ address: program.address, words: program.words, entries }, { inputs, rereads, most });
        decidedWays += decided.length;
        const listing = program.decoded.map((d, k) => `${(program.address + k * 4).toString(16).padStart(8, '0')}: ${d.text}`).join('\n');
        for (const answer of decided) {
          const bit = answer.way === 'taken' ? 1 : answer.way === 'not taken' ? 2 : 0;
          assert.ok(bit, `seed ${seed}: decidedAcross gave the way ${answer.way} at 0x${Number(answer.address).toString(16)}\n${listing}`);
          if ((seen.get(answer.address) ?? 0) & bit) {
            assert.fail(`seed ${seed} (base ${baseSeed}, function ${index}) says ${answer.way} at 0x${Number(answer.address).toString(16)} is impossible, but a run took it (inputs ${inputs}, rereads ${rereads})\n${listing}`);
          }
        }
      }
    }
  }
  t.diagnostic(`${functions} functions, ${runs} runs, ${decidedWays} decided ways`);
  assert.ok(decidedWays >= 40, `decidedAcross decided only ${decidedWays} ways, so the check could be silent`);
});

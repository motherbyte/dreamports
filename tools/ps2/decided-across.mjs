// Branch ways the code of one PlayStation 2 function rules out, read across all of it (#2982), as lib/decided-across.mjs
// does a Game Boy Advance's: a way nothing can take because of the numbers in the code, or because the branches before it
// have already said so, as a count gone past `if (n > 0)` can't have n - 1 below zero. An EE function is read from its
// start, and from every place in it something else can arrive at, along every way its code allows, and a branch that
// every one of them sends the same way can only go that way. decided.mjs reads a whole program's functions with it.
//
// A register holds an expression: a number, something not known, or an operation on others. The same operation on the
// same expressions is the same expression, so a difference worked out twice is one value. Beside them each way keeps
// what its branches have said, as the least and the most an expression can be. Registers are the 64 bits a branch of the
// EE compares, not the 32 most of its instructions work on.
//
// A loop is read once, and not a turn at a time: where it starts, every register anything in it writes holds something
// not known, and memory anything, which is so on every turn. A loop that something can come into other than by its start
// starts with nothing known at all. So the reading always ends, and what it doesn't follow it says nothing of. Where
// more than MOST ways meet, they're made one that knows only what they all do.
//
// What it takes as given: a call gives back $s0 to $s7, $gp, $sp and $fp as they were, as the console's compilers have
// it. Two more things only when it's asked to, so whoever asks can say which answers need them:
//   `inputs`, that a register the function is given its arguments in ($a0 to $a3 and $t0 to $t3) came in as a 32-bit
//   number with its sign where the function's own instruction reads it as one, as the EE asks of whoever writes one
//   `rereads`, that a place read twice, with nothing stored, called or gone round in between, holds the same both times.
//   A place named by the code's own numbers or from $gp is never taken so, as it can be a register of the console's or
//   a value something else sets while the function waits for it

import { decode, goesAway } from './ee.mjs';
import { branchKind } from './ledger.mjs';

// how many ways a place keeps apart, how many instructions one function's reading goes through, and how much of an
// expression is kept before it's only something not known
const MOST = 48, STEPS = 400000, SIZE = 40;

const I64 = [-(1n << 63n), (1n << 63n) - 1n], I32 = [-(1n << 31n), (1n << 31n) - 1n], BIT = [0n, 1n];
const word = n => BigInt.asIntN(32, n), long = n => BigInt.asIntN(64, n), unsigned = n => BigInt.asUintN(64, n);
const isWord = ([lo, hi]) => lo >= I32[0] && hi <= I32[1];
const least = (...n) => n.reduce((a, b) => (b < a ? b : a)), most = (...n) => n.reduce((a, b) => (b > a ? b : a));
const within = ([lo, hi], [a, b]) => lo >= a && hi <= b;
// the least 2^n - 1 that's `n` or more
const filled = n => (1n << BigInt(n.toString(2).length)) - 1n;

const LOADS = { lb: [-128n, 127n], lbu: [0n, 255n], lh: [-32768n, 32767n], lhu: [0n, 65535n], lw: I32, lwu: [0n, (1n << 32n) - 1n], ld: I64 };
const GP = 28, SAVED = [0, 16, 17, 18, 19, 20, 21, 22, 23, GP, 29, 30], INPUTS = [4, 5, 6, 7, 8, 9, 10, 11];
const LOST = Array.from({ length: 32 }, (_, i) => i).filter(i => !SAVED.includes(i));
// what may let something else change memory, or waits for it
const WAITS = /^(sync|cache|ei$|di$|eret|tlb|mtc0)/;

// ---------------------------------------------------------------------------------------------------------------
// Expressions, each kept once for a function's reading: { op, args, n, range, leaves, size }, by their place in `all`.
// `n` is a number's value or what else an operation needs, `range` what it can be whatever the way, `leaves` the
// things not known it's made of.

class Expressions {
  constructor() {
    this.all = [];
    this.ids = new Map();
    this.zero = this.number(0n);
    this.one = this.number(1n);
  }

  /** Something not known, unlike any other, within `range`. */
  unknown(range = I64, more = {}) {
    this.all.push({ op: 'unknown', args: [], n: null, range, size: 1, leaves: [this.all.length], ...more });
    return this.all.length - 1;
  }

  number(n) { return this.make('number', [], n, [n, n]); }

  value(id) { const e = this.all[id]; return e.op === 'number' ? e.n : null; }

  key(op, args, n) { return `${op}:${args.join(',')}:${n ?? ''}`; }

  /** The expression already made of `op` over `args`, or undefined. */
  find(op, args, n = null) { return this.ids.get(this.key(op, args, n)); }

  make(op, args, n = null, range = I64) {
    const key = this.key(op, args, n), had = this.ids.get(key);
    if (had !== undefined) return had;
    const size = 1 + args.reduce((sum, a) => sum + this.all[a].size, 0);
    // too much to keep: something not known, the same one each time
    const id = this.all.length;
    if (size > SIZE) this.all.push({ op: 'unknown', args: [], n: null, range, size: 1, leaves: [id] });
    else this.all.push({ op, args, n, range, size, leaves: args.length === 1 ? this.all[args[0]].leaves : [...new Set(args.flatMap(a => this.all[a].leaves))] });
    this.ids.set(key, id);
    return id;
  }
}

// ---------------------------------------------------------------------------------------------------------------
// A way through the function: `r` the expression each register holds, or null for something not known that nothing has
// read yet, which only becomes an expression of its own once something does (`held`), `facts` the least and the most its branches left
// each expression, and `memory` the memory as it is there, a thing not known that a store or a call makes another.

const copyOf = s => ({ r: [...s.r], facts: new Map(s.facts), memory: s.memory });

class Reading {
  constructor({ inputs, rereads, most }) {
    this.x = new Expressions();
    this.inputs = inputs;
    this.rereads = rereads;
    this.most = most;
  }

  start(asCalled) {
    const r = new Array(32).fill(null);
    r[0] = this.x.zero;
    r[GP] = this.x.unknown(I64, { global: true });
    if (asCalled) for (const i of INPUTS) r[i] = this.x.unknown(I64, { given: i });
    return { r, facts: new Map(), memory: this.x.unknown() };
  }

  held(s, i) { return s.r[i] ??= this.x.unknown(); }

  // ----- what an expression can be, on a way

  range(s, id, seen = new Map()) {
    const had = seen.get(id);
    if (had) return had;
    const e = this.x.all[id];
    let range = e.range;
    if (e.op !== 'number' && e.op !== 'unknown') {
      const worked = this.worked(s, id, e, a => this.range(s, a, seen));
      range = [most(range[0], worked[0]), least(range[1], worked[1])];
    }
    const fact = s.facts.get(id);
    if (fact) range = [most(range[0], fact[0]), least(range[1], fact[1])];
    seen.set(id, range);
    return range;
  }

  worked(s, id, e, of) {
    const [a, b] = e.args.map(of), n = e.n;
    const said = (op, args) => { const at = this.x.find(op, args); const f = at === undefined ? null : s.facts.get(at); return f && f[0] === f[1] ? f[0] === 1n : null; };
    const both = (one, other) => [least(...one.flatMap(p => other.map(q => p * q))), most(...one.flatMap(p => other.map(q => p * q)))];
    switch (e.op) {
      case 'add32': { const sum = [a[0] + b[0], a[1] + b[1]]; return isWord(a) && isWord(b) && isWord(sum) ? sum : I32; }
      case 'sub32': { const left = [a[0] - b[1], a[1] - b[0]]; return isWord(a) && isWord(b) && isWord(left) ? left : I32; }
      case 'mul32': { const made = both(a, b); return isWord(a) && isWord(b) && isWord(made) ? made : I32; }
      case 'add64': { const sum = [a[0] + b[0], a[1] + b[1]]; return within(sum, I64) ? sum : I64; }
      case 'sub64': { const left = [a[0] - b[1], a[1] - b[0]]; return within(left, I64) ? left : I64; }
      case 'low32': return isWord(a) ? a : I32;
      case 'sll32': { const made = [a[0] << n, a[1] << n]; return isWord(a) && isWord(made) ? made : I32; }
      case 'sra32': return isWord(a) ? [a[0] >> n, a[1] >> n] : [I32[0] >> n, I32[1] >> n];
      case 'srl32': return isWord(a) && a[0] >= 0n ? [a[0] >> n, a[1] >> n] : [0n, ((1n << 32n) - 1n) >> n];
      case 'sll64': { const made = [a[0] << n, a[1] << n]; return within(made, I64) ? made : I64; }
      case 'sra64': return [a[0] >> n, a[1] >> n];
      case 'srl64': return a[0] >= 0n ? [a[0] >> n, a[1] >> n] : [0n, ((1n << 64n) - 1n) >> n];
      case 'and': {
        const above = [a, b].filter(v => v[0] >= 0n).map(v => v[1]);
        return above.length ? [0n, least(...above)] : isWord(a) && isWord(b) ? I32 : I64;
      }
      case 'or':
        if (a[0] >= 0n && b[0] >= 0n) return [most(a[0], b[0]), filled(most(a[1], b[1]))];
        if (a[1] < 0n || b[1] < 0n) return [isWord(a) && isWord(b) ? I32[0] : I64[0], -1n];
        return isWord(a) && isWord(b) ? I32 : I64;
      case 'xor':
        if (a[0] >= 0n && b[0] >= 0n) return [0n, filled(most(a[1], b[1]))];
        return isWord(a) && isWord(b) ? I32 : I64;
      case 'not': return [-1n - a[1], -1n - a[0]];
      case 'no': return [1n - a[1], 1n - a[0]];
      case 'same': {
        if (a[1] < b[0] || b[1] < a[0]) return [0n, 0n];
        if (a[0] === a[1] && b[0] === b[1]) return a[0] === b[0] ? [1n, 1n] : [0n, 0n];
        for (const op of ['less', 'below']) if (said(op, [e.args[0], e.args[1]]) || said(op, [e.args[1], e.args[0]])) return [0n, 0n];
        return BIT;
      }
      case 'less': {
        if (a[1] < b[0]) return [1n, 1n];
        if (a[0] >= b[1]) return [0n, 0n];
        return this.orders(said, 'less', e.args);
      }
      case 'below': {
        const u = this.unsignedRange(a), v = this.unsignedRange(b);
        if (u && v && u[1] < v[0]) return [1n, 1n];
        if (u && v && u[0] >= v[1]) return [0n, 0n];
        return this.orders(said, 'below', e.args);
      }
      default: return I64;
    }
  }

  // what an order the way has already been told says of the other one
  orders(said, op, [a, b]) {
    const same = said('same', [a, b]) ?? said('same', [b, a]), turned = said(op, [b, a]);
    if (same || turned) return [0n, 0n];
    return same === false && turned === false ? [1n, 1n] : BIT;
  }

  unsignedRange([lo, hi]) { return (lo < 0n) === (hi < 0n) ? [unsigned(lo), unsigned(hi)] : null; }

  // ----- what a branch says

  /** Leaves an expression at least `lo` and at most `hi` on a way. False when it can't be. */
  bound(s, id, lo, hi) {
    const had = this.range(s, id), now = [most(lo, had[0]), least(hi, had[1])];
    if (now[0] > now[1]) return false;
    if (now[0] === had[0] && now[1] === had[1]) return true;
    s.facts.set(id, now);
    const e = this.x.all[id], by = e.op === 'add32' || e.op === 'add64' ? this.x.value(e.args[1]) : null;
    if (by === null) return true;
    // a sum with a number, where it can't have gone round: what it's a sum of moves with it
    const from = this.range(s, e.args[0]), limits = e.op === 'add32' ? I32 : I64;
    if (!within(from, limits) || !within([from[0] + by, from[1] + by], limits)) return true;
    return this.bound(s, e.args[0], now[0] - by, now[1] - by);
  }

  /** Takes a yes or no, an expression that's 1 or 0, to be `yes` on a way. False when it can't be. */
  take(s, id, yes) {
    const e = this.x.all[id];
    if (e.op === 'no') return this.take(s, e.args[0], !yes);
    if (!this.bound(s, id, yes ? 1n : 0n, yes ? 1n : 0n)) return false;
    const [a, b] = e.args;
    if (e.op === 'same') {
      if (yes) return this.bound(s, a, ...this.range(s, b)) && this.bound(s, b, ...this.range(s, a));
      return this.unlike(s, a, b) && this.unlike(s, b, a);
    }
    if (e.op === 'less') return this.ordered(s, a, b, yes);
    if (e.op === 'below') {
      const u = this.range(s, a), v = this.range(s, b);
      // below a number that isn't negative, or not above one, is not negative either
      if (yes && v[0] >= 0n) return this.bound(s, a, 0n, v[1] - 1n) && this.ordered(s, a, b, yes);
      if (!yes && u[0] >= 0n) return this.bound(s, b, 0n, u[1]) && this.ordered(s, a, b, yes);
    }
    return true;
  }

  ordered(s, a, b, yes) {
    if (yes) return this.bound(s, a, I64[0], this.range(s, b)[1] - 1n) && this.bound(s, b, this.range(s, a)[0] + 1n, I64[1]);
    return this.bound(s, a, this.range(s, b)[0], I64[1]) && this.bound(s, b, I64[0], this.range(s, a)[1]);
  }

  // an expression that isn't what another is: not its least or its most, when that's the one number the other can be
  unlike(s, a, b) {
    const [lo, hi] = this.range(s, a), [n, last] = this.range(s, b);
    if (n !== last) return true;
    return this.bound(s, a, lo === n ? lo + 1n : lo, hi === n ? hi - 1n : hi);
  }

  // ----- the operations, each made as plain as it can be

  /** The expression of a sum, or of anything else the EE works out, on a way. */
  is(s, op, args, n = null) {
    const { x } = this, [a, b] = args, [p, q] = args.map(id => x.value(id));
    const known = args.every(id => x.value(id) !== null), num = v => x.number(v);
    const wordy = id => isWord(this.range(s, id));
    const yesNo = id => ['same', 'less', 'below', 'no'].includes(x.all[id].op);
    const sorted = [...args].sort((i, j) => (x.value(i) !== null) - (x.value(j) !== null) || i - j);
    switch (op) {
      case 'add32': case 'add64': {
        const fit = op === 'add32' ? word : long;
        if (known) return num(fit(p + q));
        const [from, by] = sorted, e = x.all[from], k = x.value(by);
        if (k !== null && e.op === op && x.value(e.args[1]) !== null) return this.is(s, op, [e.args[0], num(fit(x.value(e.args[1]) + k))]);
        if (k === 0n && op === 'add64') return from;
        if (k !== null && fit(k) === 0n) return this.is(s, 'low32', [from]);
        return x.make(op, [from, k === null ? by : num(fit(k))]);
      }
      case 'sub32': case 'sub64': {
        const fit = op === 'sub32' ? word : long;
        if (known) return num(fit(p - q));
        if (a === b) return x.zero;
        return q !== null ? this.is(s, op === 'sub32' ? 'add32' : 'add64', [a, num(fit(-q))]) : x.make(op, [a, b]);
      }
      case 'mul32': return known ? num(word(p * q)) : x.make(op, sorted);
      case 'low32': return known ? num(word(p)) : wordy(a) ? a : x.make(op, [a]);
      case 'sll32': return known ? num(word(p << n)) : n === 0n ? this.is(s, 'low32', [a]) : x.make(op, [a], n);
      case 'sra32': return known ? num(word(p) >> n) : n === 0n ? this.is(s, 'low32', [a]) : x.make(op, [a], n);
      case 'srl32': return known ? num(word(BigInt.asUintN(32, p) >> n)) : n === 0n ? this.is(s, 'low32', [a]) : x.make(op, [a], n);
      case 'sll64': return known ? num(long(p << n)) : n === 0n ? a : x.make(op, [a], n);
      case 'sra64':
        if (known) return num(p >> n);
        if (n === 32n && x.all[a].op === 'sll64' && x.all[a].n === 32n) return this.is(s, 'low32', [x.all[a].args[0]]);
        return n === 0n ? a : x.make(op, [a], n);
      case 'srl64': return known ? num(long(unsigned(p) >> n)) : n === 0n ? a : x.make(op, [a], n);
      case 'and':
        if (known) return num(p & q);
        if (a === b) return a;
        return sorted.some(id => x.value(id) === 0n) ? x.zero : x.make(op, sorted);
      case 'or':
        if (known) return num(p | q);
        return a === b || x.value(sorted[1]) === 0n ? sorted[0] : x.make(op, sorted);
      case 'xor':
        if (known) return num(p ^ q);
        if (a === b) return x.zero;
        if (x.value(sorted[1]) === 0n) return sorted[0];
        return x.value(sorted[1]) === 1n && yesNo(sorted[0]) ? this.is(s, 'no', [sorted[0]]) : x.make(op, sorted);
      case 'nor': return this.is(s, 'not', [this.is(s, 'or', args)]);
      case 'not': return known ? num(-1n - p) : x.all[a].op === 'not' ? x.all[a].args[0] : x.make(op, [a]);
      case 'no': return known ? num(1n - p) : x.all[a].op === 'no' ? x.all[a].args[0] : x.make(op, [a], null, BIT);
      case 'same': {
        if (a === b) return x.one;
        if (known) return p === q ? x.one : x.zero;
        const [one, other] = sorted, e = x.all[one], k = x.value(other);
        if (k === 0n && yesNo(one)) return this.is(s, 'no', [one]);
        if (k === 1n && yesNo(one)) return one;
        if (k === 0n && (e.op === 'xor' || e.op === 'sub64')) return this.is(s, 'same', e.args);
        return x.make(op, [one, other], null, BIT);
      }
      case 'less': return a === b ? x.zero : known ? (p < q ? x.one : x.zero) : x.make(op, [a, b], null, BIT);
      case 'below':
        if (a === b || q === 0n) return x.zero;
        if (known) return unsigned(p) < unsigned(q) ? x.one : x.zero;
        if (q === 1n) return this.is(s, 'same', [a, x.zero]);
        if (p === 0n) return this.is(s, 'no', [this.is(s, 'same', [b, x.zero])]);
        return x.make(op, [a, b], null, BIT);
      default: throw new Error(`No such operation: ${op}`);
    }
  }

  // an operation of the EE's on 32-bit numbers: one the function was given is one
  asWord(s, id) {
    const { given = null } = this.x.all[id];
    if (given !== null && (this.inputs === true || this.inputs?.has?.(given))) this.bound(s, id, ...I32);
  }

  // what a load leaves: the same as the last one of the same place, if nothing can have changed it, or not known
  loaded(s, i) {
    const range = LOADS[i.name], { x } = this;
    if (!range) return x.unknown();
    let base = this.held(s, i.rs), offset = BigInt(i.imm);
    if (x.all[base].op === 'add32' && x.value(x.all[base].args[1]) !== null) [base, offset] = [x.all[base].args[0], offset + x.value(x.all[base].args[1])];
    const own = x.value(base) !== null || x.all[base].leaves.some(leaf => x.all[leaf].global) || offset >= 0x10000n || offset < -0x10000n || this.named(base);
    return this.rereads && !own ? x.make(`load ${i.name}`, [base, s.memory], offset, range) : x.unknown(range);
  }

  // whether a place is worked out from a number as big as an address, as an entry of a table of the game's is
  named(id) {
    const e = this.x.all[id];
    if (e.op === 'number') return e.n >= 0x10000n || e.n < -0x10000n;
    return !e.op.startsWith('load') && e.args.some(a => this.named(a));
  }

  /** The ways one instruction that goes nowhere leads to: one, or two for a move that depends. */
  step(s, i) {
    const { x } = this, set = id => { if (i.writes) s.r[i.writes] = id; return [s]; };
    const rs = this.held(s, i.rs), rt = this.held(s, i.rt), imm = () => x.number(BigInt(i.imm)), sa = n => BigInt(n);
    const words = (op, args, n) => { args.forEach(id => this.asWord(s, id)); return set(this.is(s, op, args, n)); };
    if (i.kind === 'store') { s.memory = x.unknown(); return [s]; }
    if (i.kind === 'load') return i.writes ? set(this.loaded(s, i)) : [s];
    if (i.name === 'syscall' || i.name === 'break') { this.forget(s, LOST.concat(SAVED.slice(1))); return [s]; }
    if (WAITS.test(i.name)) { s.memory = x.unknown(); return [s]; }
    if (!i.writes) return [s];
    switch (i.name) {
      case 'move': return set(rs);
      case 'li': return set(imm());
      case 'lui': return set(x.number(word(BigInt(i.imm) << 16n)));
      case 'add': case 'addu': return words('add32', [rs, rt]);
      case 'addi': case 'addiu': return words('add32', [rs, imm()]);
      case 'sub': case 'subu': case 'neg': case 'negu': return words('sub32', [i.name.startsWith('neg') ? x.zero : rs, rt]);
      case 'mult': case 'multu': case 'mult1': case 'multu1': return words('mul32', [rs, rt]);
      case 'dadd': case 'daddu': return set(this.is(s, 'add64', [rs, rt]));
      case 'daddi': case 'daddiu': return set(this.is(s, 'add64', [rs, imm()]));
      case 'dsub': case 'dsubu': case 'dneg': case 'dnegu': return set(this.is(s, 'sub64', [i.name.startsWith('dneg') ? x.zero : rs, rt]));
      case 'and': case 'or': case 'xor': case 'nor': return set(this.is(s, i.name, [rs, rt]));
      case 'not': return set(this.is(s, 'not', [rs]));
      case 'andi': case 'ori': case 'xori': return set(this.is(s, i.name.slice(0, -1), [rs, imm()]));
      case 'slt': return set(this.is(s, 'less', [rs, rt]));
      case 'slti': return set(this.is(s, 'less', [rs, imm()]));
      case 'sltu': return set(this.is(s, 'below', [rs, rt]));
      case 'sltiu': return set(this.is(s, 'below', [rs, imm()]));
      // a shift by none is how a 64-bit number is made a 32-bit one, so sll says nothing of what came in
      case 'sll': return set(this.is(s, 'sll32', [rt], sa(i.sa)));
      case 'srl': return words('srl32', [rt], sa(i.sa));
      case 'sra': return words('sra32', [rt], sa(i.sa));
      case 'dsll': case 'dsll32': return set(this.is(s, 'sll64', [rt], sa(i.sa + (i.name === 'dsll32' ? 32 : 0))));
      case 'dsrl': case 'dsrl32': return set(this.is(s, 'srl64', [rt], sa(i.sa + (i.name === 'dsrl32' ? 32 : 0))));
      case 'dsra': case 'dsra32': return set(this.is(s, 'sra64', [rt], sa(i.sa + (i.name === 'dsra32' ? 32 : 0))));
      case 'sllv': case 'srlv': case 'srav': {
        const by = x.value(rs);
        return set(by === null ? x.unknown(I32) : this.is(s, `${i.name.slice(0, 3)}32`, [rt], by & 31n));
      }
      case 'movz': case 'movn': {
        const none = this.is(s, 'same', [rt, x.zero]), other = copyOf(s), out = [];
        if (this.take(s, none, i.name === 'movz')) { s.r[i.writes] = rs; out.push(s); }
        if (this.take(other, none, i.name !== 'movz')) out.push(other);
        return out;
      }
      case 'mfc1': return set(x.unknown(I32));
      default: return set(x.unknown());
    }
  }

  forget(s, registers) {
    for (const i of registers) if (i) s.r[i] = null;
    s.memory = this.x.unknown();
  }

  /** The yes or no a conditional branch goes by, or null when it's another coprocessor's. */
  condition(s, i) {
    const a = this.held(s, i.rs), b = this.held(s, i.rt), { zero } = this.x, name = i.name.replace(/l$/, '');
    const no = id => this.is(s, 'no', [id]);
    switch (name) {
      case 'beq': return this.is(s, 'same', [a, b]);
      case 'bne': return no(this.is(s, 'same', [a, b]));
      case 'beqz': return this.is(s, 'same', [a, zero]);
      case 'bnez': return no(this.is(s, 'same', [a, zero]));
      case 'bltz': return this.is(s, 'less', [a, zero]);
      case 'bgez': return no(this.is(s, 'less', [a, zero]));
      case 'bgtz': return this.is(s, 'less', [zero, a]);
      case 'blez': return no(this.is(s, 'less', [zero, a]));
      default: return null;
    }
  }

  // ----- where ways meet

  /** A way with only the registers in `live`, a mask, and the facts about what they're made of. */
  trim(s, live) {
    const leaves = new Set([s.memory]);
    s.r.forEach((id, i) => { if (id !== null && live >>> i & 1) for (const leaf of this.x.all[id].leaves) leaves.add(leaf); });
    s.r = s.r.map((id, i) => (!i || live >>> i & 1 ? id : null));
    s.facts = new Map([...s.facts].filter(([id]) => this.x.all[id].leaves.every(leaf => leaves.has(leaf))).sort((a, b) => a[0] - b[0]));
    return s;
  }

  /** One way that knows only what all of `ways` do. */
  join(ways) {
    if (ways.length === 1) return ways[0];
    const made = new Map(), hull = id => (Array.isArray(id) ? id : ways.map(() => id)).map((each, n) => this.range(ways[n], each)).reduce((a, b) => [least(a[0], b[0]), most(a[1], b[1])]);
    // the same registers holding the same things on each way go on holding the same thing
    const meet = ids => {
      if (ids.every(id => id === ids[0])) return ids[0];
      if (ids.includes(null)) return null;
      const key = ids.join(',');
      if (!made.has(key)) made.set(key, this.x.unknown(hull(ids)));
      return made.get(key);
    };
    const facts = new Map();
    for (const id of new Set(ways.flatMap(s => [...s.facts.keys()]))) {
      const range = hull(id);
      if (range[0] !== I64[0] || range[1] !== I64[1]) facts.set(id, range);
    }
    return { r: ways[0].r.map((id, i) => meet(ways.map(s => s.r[i]))), facts, memory: ways.every(s => s.memory === ways[0].memory) ? ways[0].memory : this.x.unknown() };
  }

  /** The ways that meet at a place, the same ones once, and no more than MOST. */
  meet(ways, live) {
    const key = s => `${s.r.join(',')}/${s.memory}`, grouped = f => {
      const groups = new Map();
      for (const s of ways) { const k = f(s); if (!groups.has(k)) groups.set(k, []); groups.get(k).push(s); }
      return [...groups.values()];
    };
    ways.forEach(s => this.trim(s, live));
    ways = grouped(s => `${key(s)}/${[...s.facts].join(';')}`).map(group => group[0]);
    if (ways.length > this.most) ways = grouped(key).map(group => this.join(group));
    if (ways.length > this.most) ways = [this.join(ways)];
    return ways;
  }
}

// ---------------------------------------------------------------------------------------------------------------
// The shape of a function: where each instruction goes, the order that has every place after those that lead to it but
// a loop's way back, and each loop.

// what an instruction reads that a branch may go by, as a mask, and what it writes
const bit = i => (i ? (1 << i) >>> 0 : 0);
function reading(i) {
  if (i.kind === 'branch') return bit(i.rs) | (/^b(eq|ne)l?$/.test(i.name) ? bit(i.rt) : 0);
  if (i.kind === 'load' || ['li', 'lui'].includes(i.name)) return i.kind === 'load' ? bit(i.rs) : 0;
  return bit(i.rs) | bit(i.rt) | (/^mov[zn]$/.test(i.name) ? bit(i.rd) : 0);
}
const written = i => (i.name === 'syscall' || i.name === 'break' ? ~1 : i.kind === 'call' ? LOST.reduce((m, r) => m | bit(r), bit(i.writes ?? 0)) : i.writes ? bit(i.writes) : 0);

/**
 * The places of a function, by their offset: { i, delay, next }, its instruction, the one in its delay slot, and the
 * offsets it goes on to. Null when it has something this doesn't read, such as a branch in a delay slot.
 */
function placesOf(address, words, starts) {
  const places = new Map(), work = [...starts], size = words.length * 4;
  while (work.length) {
    const at = work.pop();
    if (places.has(at) || at < 0 || at >= size) continue;
    const i = decode(words[at >>> 2], address + at);
    if (!i) return null;
    i.sa = words[at >>> 2] >>> 6 & 31;
    const place = { i, delay: null, next: [] };
    if (i.kind === 'branch' || i.kind === 'call' || (goesAway(i.kind) && i.name !== 'eret')) {
      const delay = at + 4 < size ? decode(words[(at >>> 2) + 1], address + at + 4) : null;
      if (!delay || ['branch', 'call'].includes(delay.kind) || goesAway(delay.kind)) return null;
      delay.sa = words[(at >>> 2) + 1] >>> 6 & 31;
      place.delay = delay;
      // a call that may not be made, with a delay slot that then doesn't run
      if (i.kind === 'call' && i.likely) return null;
      if (i.kind === 'branch' || i.kind === 'jump') place.next.push(i.target - address);
      if (i.kind === 'branch' || i.kind === 'call') place.next.push(at + 8);
    } else if (i.name !== 'eret') place.next.push(at + 4);
    place.inside = place.next.filter(to => to >= 0 && to < size);
    places.set(at, place);
    work.push(...place.inside);
  }
  return places;
}

function shapeOf(places, starts) {
  // the order, from a start that leads to every other
  const order = [], seen = new Set();
  for (const start of starts) {
    if (seen.has(start)) continue;
    seen.add(start);
    const stack = [[start, 0]];
    while (stack.length) {
      const top = stack.at(-1), { inside } = places.get(top[0]);
      if (top[1] === inside.length) { order.push(top[0]); stack.pop(); continue; }
      const to = inside[top[1]++];
      if (!seen.has(to)) { seen.add(to); stack.push([to, 0]); }
    }
  }
  order.reverse();
  const rank = new Map(order.map((at, n) => [at, n])), from = new Map(order.map(at => [at, []]));
  for (const at of order) for (const to of places.get(at).inside) from.get(to).push(at);
  // the last place every way to each one goes through, -1 for the start that leads to every start
  const over = new Map(starts.map(at => [at, -1]));
  const common = (a, b) => {
    while (a !== b) {
      if (a === -1 || b === -1) return -1;
      if (rank.get(a) > rank.get(b)) a = over.get(a); else b = over.get(b);
    }
    return a;
  };
  for (let changed = true; changed;) {
    changed = false;
    for (const at of order) {
      if (starts.includes(at)) continue;
      const now = from.get(at).filter(p => over.has(p)).reduce((a, b) => (a === null ? b : common(a, b)), null);
      if (now !== over.get(at)) { over.set(at, now); changed = true; }
    }
  }
  const isOver = (a, b) => { for (let p = b; p !== -1; p = over.get(p)) if (p === a) return true; return false; };
  // each loop's start, with what's written on the ways from it back to it, or null when it can be come into elsewhere
  const loops = new Map();
  for (const at of order) {
    for (const to of places.get(at).inside) {
      if (rank.get(to) > rank.get(at)) continue;
      if (loops.get(to) === null) continue;
      if (!isOver(to, at)) { loops.set(to, null); continue; }
      const loop = loops.get(to) ?? new Set([to]), work = [at];
      while (work.length) {
        const p = work.pop();
        if (loop.has(p)) continue;
        loop.add(p);
        work.push(...from.get(p));
      }
      loops.set(to, loop);
    }
  }
  const writes = new Map([...loops].map(([at, loop]) => [at, loop && [...loop].reduce((m, p) => m | written(places.get(p).i) | (places.get(p).delay ? written(places.get(p).delay) : 0), 0)]));
  // the registers something a branch goes by may be worked out from, before each place
  const live = new Map(order.map(at => [at, 0]));
  const before = (i, out) => (i.kind === 'branch' ? out | reading(i) : written(i) & out ? (out & ~written(i)) | (i.kind === 'call' ? 0 : reading(i)) : out);
  for (let changed = true; changed;) {
    changed = false;
    for (const at of [...order].reverse()) {
      const { i, delay, inside } = places.get(at);
      let out = inside.reduce((m, to) => m | live.get(to), 0);
      // a likely branch's delay slot runs only one way, so what it writes may still be read as it was
      if (delay) out = i.likely ? out | before(delay, out) : before(delay, out);
      const now = before(i, out) >>> 0;
      if (now !== live.get(at)) { live.set(at, now); changed = true; }
    }
  }
  return { order, rank, writes, live };
}

/**
 * The ways of a function's conditional branches its code rules out, each { address, way }, `way` the one that never
 * happens. `words` are its instructions, a Uint32Array, from `address`, and `entries` the places past its start that
 * something else can arrive at, as addresses. `inputs`, true or a Set of registers, and `rereads` are as the top of
 * this file says. Nothing when it can't read the function, or not within `budget` instructions. `most` is how many ways a
 * place keeps apart.
 */
export function decidedAcross({ address, words, entries = [] }, { inputs = false, rereads = false, budget = STEPS, most = MOST } = {}) {
  const size = words.length * 4, inside = at => at > 0 && at < size && at % 4 === 0;
  let starts = [0, ...new Set(entries.map(at => at - address).filter(inside))], places = placesOf(address, words, starts);
  if (!places) return [];
  // a call of the function's own middle is a way in as well
  for (;;) {
    const called = [...places.values()].filter(p => p.i.kind === 'call' && p.i.target !== undefined).map(p => p.i.target - address).filter(at => inside(at) && !starts.includes(at));
    if (!called.length) break;
    starts = [...new Set([...starts, ...called])];
    places = placesOf(address, words, starts);
    if (!places) return [];
  }
  // a jump through a register with nothing that says where to
  if (starts.length === 1 && [...places.values()].some(p => p.i.kind === 'switch')) return [];
  const { order, rank, writes, live } = shapeOf(places, starts), reader = new Reading({ inputs, rereads, most });
  const arrived = new Map(order.map(at => [at, []])), went = new Map();
  for (const at of starts) arrived.get(at).push(reader.start(at === 0));
  let steps = 0;
  for (const at of order) {
    const loop = writes.get(at), { i, delay } = places.get(at);
    let ways = arrived.get(at);
    arrived.delete(at);
    if (loop === null) ways = [reader.start(false)];
    if (!ways.length) continue;
    ways = ways.length > 1 || loop ? reader.meet(ways, live.get(at)) : ways;
    if (loop !== undefined && loop !== null) for (const s of ways) reader.forget(s, Array.from({ length: 31 }, (_, n) => n + 1).filter(n => loop >>> n & 1));
    const go = (to, s) => { if (rank.has(to) && rank.get(to) > rank.get(at)) arrived.get(to).push(s); };
    for (const s of ways) {
      if (++steps > budget) return [];
      if (i.kind === 'branch') {
        const seen = went.get(at) ?? { taken: false, 'not taken': false }, test = reader.condition(s, i);
        went.set(at, seen);
        for (const [way, to] of [['taken', i.target - address], ['not taken', at + 8]]) {
          const next = copyOf(s);
          if (test !== null && !reader.take(next, test, way === 'taken')) continue;
          seen[way] = true;
          for (const out of i.likely && way === 'not taken' ? [next] : reader.step(next, delay)) go(to, out);
        }
      } else if (i.kind === 'call') {
        // where to come back is written before the delay slot runs, and is lost after the call with the rest
        s.r[31] = null;
        if (i.writes) s.r[i.writes] = null;
        for (const out of reader.step(s, delay)) { reader.forget(out, [...LOST, i.writes ?? 0]); go(at + 8, out); }
      } else if (i.kind === 'jump') for (const out of reader.step(s, delay)) go(i.target - address, out);
      else if (!goesAway(i.kind)) for (const out of reader.step(s, i)) go(at + 4, out);
    }
  }
  return [...went].filter(([at, seen]) => seen.taken !== seen['not taken'] && branchKind(words[at >>> 2]))
    .map(([at, seen]) => ({ address: address + at, way: seen.taken ? 'not taken' : 'taken' })).sort((a, b) => a.address - b.address);
}

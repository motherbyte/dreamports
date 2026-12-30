// The numbers a Nintendo DS function's ARM or Thumb code compares or works with, as 32 bits, for its function check
// (tools/lib/call-variations.mjs): immediates and their negatives, inverted MVN values, literals loaded from beside the
// instruction, and values foldable or undone across a few instructions in a straight line. Only the offsets named as
// code are decoded, so data among the bytes is never taken for instructions. It decodes by hand and leaves out any
// number for which `points` says it is one of the console's addresses.

const U = value => value >>> 0;
const C = value => ({ t: 'c', v: U(value) });
const A = (s, k) => ({ t: 'a', s, k: U(k) });

function rotateRight(value, amount) {
  const shift = amount & 31;
  return shift ? U((value >>> shift) | (value << (32 - shift))) : U(value);
}

function shiftValue(value, type, amount) {
  value = U(value);
  if (!amount) return value;
  if (type === 0) return amount >= 32 ? 0 : U(value << amount);
  if (type === 1) return amount >= 32 ? 0 : value >>> amount;
  if (type === 2) return amount >= 32 ? (value & 0x80000000 ? 0xFFFFFFFF : 0) : U((value | 0) >> amount);
  const shift = amount & 31;
  return shift ? U((value >>> shift) | (value << (32 - shift))) : value;
}

export function numbersIn(bytes, thumb, instructions, points) {
  if (typeof points !== 'function') points = () => false;
  const len = bytes.length, numbers = new Set(), state = new Array(16).fill(null);
  const add = value => numbers.add(U(value));
  const forget = register => { if (register >= 0 && register < 16) state[register] = null; };
  const put = (register, value) => { if (register !== 13 && register !== 15) state[register] = value; };
  const forgetCall = () => { for (const register of [0, 1, 2, 3, 12, 14]) forget(register); };
  const usable = register => register !== 13 && register !== 15;

  const addConst = (value, delta) => {
    if (!value) return A(1, delta);
    return value.t === 'c' ? C(value.v + delta) : A(value.s, value.k + delta);
  };
  const subConst = (value, delta) => {
    if (!value) return A(1, -delta);
    return value.t === 'c' ? C(value.v - delta) : A(value.s, value.k - delta);
  };
  const rsbConst = (value, immediate) => {
    if (!value) return A(-1, immediate);
    return value.t === 'c' ? C(immediate - value.v) : A(-value.s, immediate - value.k);
  };
  const addStates = (a, b) => {
    if (!a || !b) return null;
    if (a.t === 'c' && b.t === 'c') return C(a.v + b.v);
    if (a.t === 'c' && b.t === 'a') return A(b.s, b.k + a.v);
    if (b.t === 'c' && a.t === 'a') return A(a.s, a.k + b.v);
    return null;
  };
  const subStates = (a, b) => {
    if (!a || !b) return null;
    if (a.t === 'c' && b.t === 'c') return C(a.v - b.v);
    if (a.t === 'c' && b.t === 'a') return A(-b.s, a.v - b.k);
    if (b.t === 'c' && a.t === 'a') return A(a.s, a.k - b.v);
    return null;
  };
  const derive = (value, target) => {
    if (!value || value.t !== 'a') return;
    add(value.s === 1 ? target - value.k : value.k - target);
  };
  const compareStates = (a, b, negated) => {
    if (!a || !b) return;
    if (a.t === 'a' && b.t === 'c') derive(a, negated ? -b.v : b.v);
    if (b.t === 'a' && a.t === 'c') derive(b, negated ? -a.v : a.v);
  };

  const read32 = at => U(bytes[at] | (bytes[at + 1] << 8) | (bytes[at + 2] << 16) | (bytes[at + 3] << 24));

  const armShifted = word => {
    const rm = word & 15;
    if (!usable(rm)) return undefined;
    const value = state[rm];
    let type, amount;
    if (word & 0x10) {
      type = (word >>> 5) & 3;
      const rs = (word >>> 8) & 15;
      if (!usable(rs)) return null;
      const count = state[rs];
      if (!count || count.t !== 'c') return null;
      amount = count.v & 0xFF;
    } else {
      type = (word >>> 5) & 3;
      const raw = (word >>> 7) & 31;
      if (type === 3 && raw === 0) return null;
      amount = raw === 0 && type !== 0 ? 32 : raw;
    }
    if (value && value.t === 'c') return C(shiftValue(value.v, type, amount));
    if (value && value.t === 'a') return type === 0 && amount === 0 ? value : null;
    return null;
  };

  const armDataRegister = word => {
    const cond = word >>> 28, op = (word >>> 21) & 15;
    const rn = (word >>> 16) & 15, rd = (word >>> 12) & 15;
    const writes = op < 8 || op >= 12, usesRn = op !== 13 && op !== 15;
    if (writes && !usable(rd)) return;
    if (usesRn && !usable(rn)) {
      if (writes) forget(rd);
      return;
    }
    const operand = armShifted(word);
    if (operand === undefined) {
      if (writes) forget(rd);
      return;
    }
    const rnState = usesRn ? state[rn] : null;
    if (op === 10 || op === 11) compareStates(rnState, operand, op === 11);
    if (cond !== 0xE) {
      if (writes) forget(rd);
      return;
    }
    if (!writes) return;
    let result = null;
    if (op === 13) result = operand;
    else if (op === 15) result = operand && operand.t === 'c' ? C(~operand.v) : null;
    else {
      const a = rnState || null, b = operand || null;
      if (op === 4) result = addStates(a, b);
      else if (op === 2) result = subStates(a, b);
      else if (op === 3) result = subStates(b, a);
      else if (op === 0 && a && b && a.t === 'c' && b.t === 'c') result = C(a.v & b.v);
      else if (op === 1 && a && b && a.t === 'c' && b.t === 'c') result = C(a.v ^ b.v);
      else if (op === 12 && a && b && a.t === 'c' && b.t === 'c') result = C(a.v | b.v);
      else if (op === 14 && a && b && a.t === 'c' && b.t === 'c') result = C(a.v & ~b.v);
    }
    put(rd, result);
    if (result && result.t === 'c') add(result.v);
  };

  const armDataImmediate = word => {
    const cond = word >>> 28, op = (word >>> 21) & 15, s = (word >>> 20) & 1;
    const rn = (word >>> 16) & 15, rd = (word >>> 12) & 15;
    const writes = op < 8 || op >= 12, usesRn = op !== 13 && op !== 15;
    if (writes && !usable(rd)) return;
    if (usesRn && !usable(rn)) {
      if (writes) forget(rd);
      return;
    }
    const imm = rotateRight(word & 0xFF, ((word >>> 8) & 15) * 2);
    if (op === 15) add(~imm);
    else {
      add(imm);
      if ((op >= 2 && op <= 7) || op === 10 || op === 11) add(-imm);
    }
    const rnState = usesRn ? state[rn] || null : null;
    if (op === 10 || op === 11) derive(rnState, op === 11 ? U(-imm) : imm);
    if (cond !== 0xE) {
      if (writes) forget(rd);
      return;
    }
    if (!writes) return;
    if (s && (op === 2 || op === 3 || op === 4)) derive(rnState, op === 4 ? U(-imm) : imm);
    let result = null;
    if (op === 13) result = C(imm);
    else if (op === 15) result = C(~imm);
    else if (op === 0) result = rnState && rnState.t === 'c' ? C(rnState.v & imm) : null;
    else if (op === 1) result = rnState && rnState.t === 'c' ? C(rnState.v ^ imm) : null;
    else if (op === 2) result = subConst(rnState, imm);
    else if (op === 3) result = rsbConst(rnState, imm);
    else if (op === 4) result = addConst(rnState, imm);
    else if (op === 12) result = rnState && rnState.t === 'c' ? C(rnState.v | imm) : null;
    else if (op === 14) result = rnState && rnState.t === 'c' ? C(rnState.v & ~imm) : null;
    put(rd, result);
    if (result && result.t === 'c') add(result.v);
  };

  const arm = offset => {
    const word = read32(offset);
    if ((word & 0x0FB0F000) === 0x0320F000) return; // MSR immediate, not a data-processing constant
    if ((word & 0x0E000000) === 0x02000000) return armDataImmediate(word);
    if ((word & 0x0E000000) === 0x0A000000) { // B, BL, BLX immediate
      if ((word & 0xFE000000) === 0xFA000000 || (word & 0x01000000)) forgetCall();
      return;
    }
    if ((word & 0x0C000000) === 0x04000000) { // LDR/STR word or byte
      const i = (word >>> 25) & 1, p = (word >>> 24) & 1, u = (word >>> 23) & 1;
      const b = (word >>> 22) & 1, w = (word >>> 21) & 1, l = (word >>> 20) & 1;
      const rn = (word >>> 16) & 15, rd = (word >>> 12) & 15;
      if (l && !b && rn === 15 && !i && p && !w) {
        const at = offset + 8 + (u ? (word & 0xFFF) : -(word & 0xFFF));
        if (at >= 0 && at + 4 <= len) add(read32(at));
      }
      if (l) forget(rd);
      if (!p || w) forget(rn);
      return;
    }
    if ((word & 0x0E000000) === 0x08000000) { // LDM/STM
      const w = (word >>> 21) & 1, l = (word >>> 20) & 1, rn = (word >>> 16) & 15, list = word & 0xFFFF;
      if (l) for (let register = 0; register < 16; register++) if (list & (1 << register)) forget(register);
      if (w) forget(rn);
      return;
    }
    if ((word & 0x0E000000) === 0x0C000000) return; // coprocessor
    if ((word & 0x0F000000) === 0x0F000000) return; // SWI and coprocessor
    if ((word & 0x0E000000) !== 0) return;
    if ((word & 0x0FFFFFD0) === 0x012FFF10) { // BX or BLX register
      if (word & 0x20) forgetCall();
      return;
    }
    if ((word & 0x0FBF0FFF) === 0x010F0000) { // MRS writes Rd
      forget((word >>> 12) & 15);
      return;
    }
    if ((word & 0x0FB0FFF0) === 0x0120F000) return; // MSR register
    if ((word & 0x0FFF0FF0) === 0x016F0F10) { // CLZ writes Rd
      forget((word >>> 12) & 15);
      return;
    }
    if ((word & 0x0FC000F0) === 0x00000090) { // MUL/MLA writes Rd
      forget((word >>> 16) & 15);
      return;
    }
    if ((word & 0x0F8000F0) === 0x00800090) { // long multiply writes RdHi and RdLo
      forget((word >>> 16) & 15);
      forget((word >>> 12) & 15);
      return;
    }
    if ((word & 0x0FB00FF0) === 0x01000090) { // SWP/SWPB writes Rd
      forget((word >>> 12) & 15);
      return;
    }
    if ((word & 0x90) === 0x90) { // halfword and signed loads/stores, doubleword
      const p = (word >>> 24) & 1, w = (word >>> 21) & 1, l = (word >>> 20) & 1;
      const rn = (word >>> 16) & 15, rd = (word >>> 12) & 15, kind = (word >>> 4) & 15;
      if (l) forget(rd);
      else if (kind === 0xD) { forget(rd); forget((rd + 1) & 15); }
      if (!p || w) forget(rn);
      return;
    }
    armDataRegister(word);
  };

  const thumbShiftStates = (value, amount, type) => {
    if (!amount || amount.t !== 'c') return null;
    const count = amount.v & 0xFF;
    if (value && value.t === 'c') return C(shiftValue(value.v, type, count));
    if (value && value.t === 'a' && count === 0) return value;
    return null;
  };

  const thumbAt = (h, offset) => {
    if (h < 0x1800) { // LSL/LSR/ASR immediate
      const type = (h >>> 11) & 3, raw = (h >>> 6) & 31, rs = (h >>> 3) & 7, rd = h & 7;
      const amount = type === 0 ? raw : raw === 0 ? 32 : raw;
      const value = state[rs];
      let result = null;
      if (value && value.t === 'c') result = C(shiftValue(value.v, type, amount));
      else if (value && value.t === 'a' && type === 0 && amount === 0) result = value;
      put(rd, result);
      if (result && result.t === 'c') add(result.v);
      return;
    }
    if ((h & 0xF800) === 0x1800) { // ADD/SUB register or 3-bit immediate
      const immediate = (h >>> 10) & 1, sub = (h >>> 9) & 1;
      const other = (h >>> 6) & 7, rs = (h >>> 3) & 7, rd = h & 7;
      if (immediate) {
        add(other); add(-other);
        const before = state[rs];
        if (before && before.t === 'a') derive(before, sub ? other : U(-other));
        const result = sub ? subConst(before, other) : addConst(before, other);
        put(rd, result);
        if (result && result.t === 'c') add(result.v);
      } else {
        const a = state[rs] || null, b = state[other] || null;
        const result = sub ? subStates(a, b) : addStates(a, b);
        put(rd, result);
        if (result && result.t === 'c') add(result.v);
      }
      return;
    }
    if ((h & 0xE000) === 0x2000) { // MOV/CMP/ADD/SUB immediate 8 bits
      const op = (h >>> 11) & 3, rd = (h >>> 8) & 7, imm = h & 0xFF;
      if (op === 0) {
        add(imm);
        put(rd, C(imm));
      } else {
        add(imm); add(-imm);
        const before = state[rd] || null;
        if (op === 1) derive(before, imm);
        else {
          if (before && before.t === 'a') derive(before, op === 2 ? U(-imm) : imm);
          const result = op === 2 ? addConst(before, imm) : subConst(before, imm);
          put(rd, result);
          if (result && result.t === 'c') add(result.v);
        }
      }
      return;
    }
    if ((h & 0xFC00) === 0x4000) { // ALU operations
      const op = (h >>> 6) & 15, rs = (h >>> 3) & 7, rd = h & 7;
      const a = state[rd] || null, b = state[rs] || null;
      if (op === 8) return; // TST
      if (op === 10) { compareStates(a, b, false); return; }
      if (op === 11) { compareStates(a, b, true); return; }
      let result = null;
      if (op === 9) { // NEG (RSBS #0)
        if (b && b.t === 'a') derive(b, 0);
        result = b ? subStates(C(0), b) : A(-1, 0);
      } else if (op === 15) result = b && b.t === 'c' ? C(~b.v) : null;
      else if (op === 2 || op === 3 || op === 4 || op === 7) {
        const type = op === 2 ? 0 : op === 3 ? 1 : op === 4 ? 2 : 3;
        result = thumbShiftStates(a, b, type);
      } else if (op === 0 || op === 1 || op === 12 || op === 14) {
        if (a && b && a.t === 'c' && b.t === 'c') {
          result = op === 0 ? C(a.v & b.v) : op === 1 ? C(a.v ^ b.v) : op === 12 ? C(a.v | b.v) : C(a.v & ~b.v);
        }
      }
      put(rd, result);
      if (result && result.t === 'c') add(result.v);
      return;
    }
    if ((h & 0xFC00) === 0x4400) { // high register operations and branch exchange
      const op = (h >>> 8) & 3;
      if (op === 3) {
        if (h & 0x80) forgetCall(); // BLX
        return;
      }
      const rs = (((h >>> 6) & 1) << 3) | ((h >>> 3) & 7);
      const rd = (((h >>> 7) & 1) << 3) | (h & 7);
      if (!usable(rd)) return;
      if (!usable(rs)) { if (op === 0 || op === 2) put(rd, null); return; }
      if (op === 0) {
        const result = addStates(state[rd] || null, state[rs] || null);
        put(rd, result);
        if (result && result.t === 'c') add(result.v);
      } else if (op === 1) compareStates(state[rd] || null, state[rs] || null, false);
      else {
        const value = state[rs] || null;
        put(rd, value);
        if (value && value.t === 'c') add(value.v);
      }
      return;
    }
    if ((h & 0xF800) === 0x4800) { // LDR literal
      const rd = (h >>> 8) & 7, at = ((offset + 4) & ~3) + ((h & 0xFF) << 2);
      if (at >= 0 && at + 4 <= len) add(read32(at));
      forget(rd);
      return;
    }
    if ((h & 0xF000) === 0x5000) { // load/store register offset
      const rd = h & 7;
      if (h & 0x0200) {
        if (h & 0x0C00) forget(rd);
      } else if (h & 0x0800) forget(rd);
      return;
    }
    if ((h & 0xF000) === 0x6000 || (h & 0xF000) === 0x8000 || (h & 0xF000) === 0x9000) {
      if (h & 0x0800) forget((h & 0xF000) === 0x9000 ? (h >>> 8) & 7 : h & 7);
      return;
    }
    if ((h & 0xF000) === 0xA000) { // ADR or ADD Rd, sp, #imm
      put((h >>> 8) & 7, null);
      return;
    }
    if ((h & 0xFF00) === 0xB000) return; // ADD/SUB sp, #imm
    if ((h & 0xFE00) === 0xB400 || (h & 0xFE00) === 0xBC00) { // PUSH/POP
      if ((h & 0xFE00) === 0xBC00) {
        const list = h & 0xFF;
        for (let register = 0; register < 8; register++) if (list & (1 << register)) forget(register);
      }
      return;
    }
    if ((h & 0xF000) === 0xC000) { // LDMIA/STMIA
      const load = (h >>> 11) & 1, rb = (h >>> 8) & 7, list = h & 0xFF;
      if (load) for (let register = 0; register < 8; register++) if (list & (1 << register)) forget(register);
      forget(rb);
      return;
    }
    if ((h & 0xF000) === 0xF000) forgetCall(); // BL/BLX long branch pair
  };

  const ordered = [];
  for (const offset of instructions || []) {
    if (Number.isInteger(offset) && offset >= 0 && offset < len) ordered.push(offset);
  }
  ordered.sort((a, b) => a - b);
  let previous = -1;
  for (const offset of ordered) {
    if (offset === previous) continue;
    previous = offset;
    if (thumb) {
      if (offset + 2 > len) continue;
      thumbAt(bytes[offset] | (bytes[offset + 1] << 8), offset);
    } else {
      if (offset + 4 > len) continue;
      arm(offset);
    }
  }
  const result = [];
  for (const value of numbers) if (!points(value)) result.push(value);
  return result;
}

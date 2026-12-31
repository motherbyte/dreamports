// The numbers a GameCube function's own code has in it, to compare or work with, as 32 bits
// (../lib/call-variations.mjs): each immediate, the mask of a rlwinm, those made of two instructions,
// and the value an unknown register must have to equal what a compare tests after an add. Every
// instruction is read as PowerPC by its bits alone, and anything unclear forgets what was known.

// opcode 31's instructions that take an OE bit above their low nine bits
const OE31 = new Set([8, 10, 40, 104, 136, 138, 200, 202, 232, 234, 235, 266, 459, 491]);
// opcode 31's where the register written is the one the assembler writes first, rA from rS
const A31 = new Set([24, 26, 28, 60, 124, 284, 316, 412, 444, 476, 536, 792, 824, 922, 954]);
// opcode 31's where it writes rD, the arithmetic, loads, moves from special registers and such
const D31 = new Set([8, 10, 11, 19, 20, 23, 40, 55, 75, 83, 87, 104, 119, 136, 138, 200, 202, 232, 234, 235, 266,
  279, 310, 311, 339, 343, 371, 375, 438, 459, 491, 533, 534, 595, 597, 659, 790]);
// opcode 31's update forms, which also put the address back into rA
const U31 = new Set([55, 119, 183, 247, 311, 375, 439, 567, 631, 695, 759]);
// opcode 31's that write no whole register
const NOW31 = new Set([0, 4, 32, 54, 86, 144, 146, 150, 151, 210, 215, 242, 246, 278, 306, 407, 467, 470,
  512, 535, 566, 598, 599, 661, 662, 663, 725, 727, 854, 918, 982, 983, 1014]);

/**
 * The numbers a function's own code has in it, to compare or work with, as unsigned 32 bits.
 * `wordAt(address)` gives the instruction there or null, f is { address, size }, and `points(value)`
 * says whether a number is one of the console's addresses, which are left out.
 */
export function numbersIn(wordAt, f, points = () => false) {
  const numbers = new Set(), known = new Map();
  const add = value => { const v = value >>> 0; if (!points(v)) numbers.add(v); };
  const forget = r => { known.delete(r); };
  const forgetRange = (from, count) => { for (let r = from; r < 32 && r < from + count; r++) known.delete(r); };
  const copy = (to, from) => {
    const state = known.get(from);
    if (state) known.set(to, { ...state }); else known.delete(to);
  };
  const asOffset = (k, sign = 1) => ({ type: 'offset', k: k >>> 0, sign });
  const compareOffset = (state, c) => add(state.sign === 1 ? (c - state.k) >>> 0 : (state.k - c) >>> 0);
  const compareZero = state => add(state.sign === 1 ? (-state.k) >>> 0 : state.k);
  const clearCaller = () => { known.delete(0); for (let r = 3; r <= 12; r++) known.delete(r); };

  for (let at = 0; at < f.size; at += 4) {
    const raw = wordAt(f.address + at);
    if (raw === null || raw === undefined) continue;
    const word = raw >>> 0;
    const op = word >>> 26, d = (word >>> 21) & 31, a = (word >>> 16) & 31, b = (word >>> 11) & 31;
    const low = word & 0xFFFF, signed = (low << 16) >> 16;

    switch (op) {
      case 3: case 4: case 17: case 59: case 63:
        break;
      case 7: // mulli
        add(signed);
        forget(d);
        break;
      case 8: { // subfic, k minus the unknown
        add(signed); add(-signed);
        const src = known.get(a);
        if (src?.type === 'offset') known.set(d, asOffset((signed - src.k) >>> 0, -src.sign));
        else if (!src) known.set(d, asOffset(signed, -1));
        else forget(d);
        break;
      }
      case 10: case 11: { // cmplwi, cmpwi
        const c = op === 11 ? signed : low;
        add(c); add(-c);
        const src = known.get(a);
        if (src?.type === 'offset') compareOffset(src, c);
        break;
      }
      case 12: case 13: { // addic, addic.
        if (a === 1 || a === 2 || a === 13) { forget(d); break; }
        add(signed); add(-signed);
        const src = known.get(a);
        let state = null;
        if (src?.type === 'high') {
          const value = (src.value + signed) >>> 0;
          add(value);
          known.set(d, { type: 'value', value });
        } else if (src?.type === 'offset') {
          state = asOffset((src.k + signed) >>> 0, src.sign);
          known.set(d, state);
        } else if (!src) {
          state = asOffset(signed);
          known.set(d, state);
        } else forget(d);
        if (op === 13 && state) compareZero(state);
        break;
      }
      case 14: { // addi, or li when rA is 0
        if (a === 1 || a === 2 || a === 13) { forget(d); break; }
        add(signed); add(-signed);
        if (a === 0) { known.set(d, { type: 'low', value: signed >>> 0 }); break; }
        const src = known.get(a);
        if (src?.type === 'high') {
          const value = (src.value + signed) >>> 0;
          add(value);
          known.set(d, { type: 'value', value });
        } else if (src?.type === 'offset') known.set(d, asOffset((src.k + signed) >>> 0, src.sign));
        else if (!src) known.set(d, asOffset(signed));
        else forget(d);
        break;
      }
      case 15: { // addis, or lis when rA is 0
        if (a === 1 || a === 2 || a === 13) { forget(d); break; }
        const high = (low << 16) >>> 0;
        add(high); add(-high);
        if (a === 0) { known.set(d, { type: 'high', value: high }); break; }
        const src = known.get(a);
        if (src?.type === 'low') {
          const value = (src.value + high) >>> 0;
          add(value);
          known.set(d, { type: 'value', value });
        } else if (src?.type === 'offset') known.set(d, asOffset((src.k + high) >>> 0, src.sign));
        else if (!src) known.set(d, asOffset(high));
        else forget(d);
        break;
      }
      case 16: case 18:
        if (word & 1) clearCaller();
        break;
      case 19: {
        const xo = (word >>> 1) & 0x3FF;
        if ((xo === 16 || xo === 528) && (word & 1)) clearCaller();
        break;
      }
      case 20: case 23: // rlwimi, rlwnm
        forget(a);
        break;
      case 21: { // rlwinm
        const sh = b, mb = (word >>> 6) & 31, me = (word >>> 1) & 31;
        const kept = mb <= me
          ? (((0xFFFFFFFF << (31 - me)) & (0xFFFFFFFF >>> mb)) >>> 0)
          : (((0xFFFFFFFF << (31 - me)) | (0xFFFFFFFF >>> mb)) >>> 0);
        const sourceMask = sh ? (((kept >>> sh) | (kept << (32 - sh))) >>> 0) : kept;
        if (sourceMask !== 0xFFFFFFFF) add(sourceMask);
        const src = known.get(d);
        const left = mb === 0 && me === 31 - sh;
        const right = mb !== 0 && me === 31 && sh === (32 - mb) % 32;
        if (src && (src.type === 'low' || src.type === 'high') && (left || right)) {
          const value = left ? (src.value << sh) >>> 0 : (src.value >>> mb) >>> 0;
          add(value);
          known.set(a, { type: 'value', value });
        } else forget(a);
        break;
      }
      case 24: case 25: case 26: case 27: case 28: case 29: { // ori, oris, xori, xoris, andi., andis.
        if (op === 24 && word === 0x60000000) break; // ori r0,r0,0 is a nop
        const highBits = op === 25 || op === 27 || op === 29;
        const value = highBits ? (low << 16) >>> 0 : low;
        add(value);
        const src = known.get(d);
        let joined = null;
        if (src?.type === 'high' && (op === 24 || op === 26)) joined = (op === 24 ? (src.value | low) : (src.value ^ low)) >>> 0;
        else if (src?.type === 'low' && (op === 25 || op === 27)) joined = (op === 25 ? (src.value | (low << 16)) : (src.value ^ (low << 16))) >>> 0;
        if (joined === null) forget(a);
        else { add(joined); known.set(a, { type: 'value', value: joined }); }
        break;
      }
      case 31: {
        const rawXo = (word >>> 1) & 0x3FF;
        const xo = rawXo >= 512 && OE31.has(rawXo & 0x1FF) ? rawXo & 0x1FF : rawXo;
        if (xo === 444 && d === b) { // mr, or rA,rS,rS
          copy(a, d);
          if (word & 1) {
            const state = known.get(a);
            if (state?.type === 'offset') compareZero(state);
          }
          break;
        }
        if (A31.has(xo)) forget(a);
        if (D31.has(xo)) {
          if (xo === 597) forgetRange(d, Math.ceil((b || 32) / 4));
          else if (xo === 533) forgetRange(d, 32 - d);
          else forget(d);
        }
        if (U31.has(xo)) forget(a);
        if (!A31.has(xo) && !D31.has(xo) && !U31.has(xo) && !NOW31.has(xo)) known.clear();
        break;
      }
      case 32: case 34: case 40: case 42:
        forget(d);
        break;
      case 33: case 35: case 41: case 43:
        forget(d); forget(a);
        break;
      case 36: case 38: case 44: case 47: case 48: case 50: case 52: case 54: case 56: case 60:
        break;
      case 37: case 39: case 45: case 49: case 51: case 53: case 55: case 57: case 61:
        forget(a);
        break;
      case 46: // lmw
        forgetRange(d, 32 - d);
        break;
      default:
        known.clear();
        break;
    }
  }
  return [...numbers];
}

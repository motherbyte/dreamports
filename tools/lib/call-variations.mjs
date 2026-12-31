// What a function check goes on from (../ps2/twin.mjs): a call for each way through the function that any took, and
// small changes to them. A call made up from nothing gets pointers to places no other call used, so
// what it reads there is all 0, and a way that takes two things at once, such as one exact number in an argument and
// another in memory, is met only by chance. From a call that already had one of them, the other is one change away.
// It knows nothing of any console: a call is its arguments and the values put in memory for it.

// floats at the edges of what a processor's floating point holds, as their bits: zeros, ones, the smallest and largest
// ordinary ones, one tinier than those, and ones whose exponent is all ones, which a processor takes as its largest
export const FLOAT_EDGES = [0, 0x80000000, 0x3F800000, 0xBF800000, 0x3F000000, 0x40000000, 0x00800000, 0x80800000, 0x7F7FFFFF, 0xFF7FFFFF, 0x00000001, 0x7F800000, 0xFF800000, 0x7FC00000];

// how many ways through a function a call is kept for, the newest ones, how many of the places a call read are kept,
// and how many values a call may have put in memory for it
const MOST_WAYS = 64, MOST_READS = 256, MOST_CHANGES = 128;

/** The calls to go on from, chosen by `below(n)`, a number under n. */
export function variations(below) {
  let kept = new Map(), newest = null, last = null;
  return {
    /** Forgets them all, as when calls start from another memory. */
    clear() { kept = new Map(); newest = last = null; },
    /** Keeps a call, { args, changes, reads }, each read [address, bytes, value], for the way it took, `way` naming all
     *  that ran in it. The first call of a way isn't always one to go on from, as when it was given the same pointer
     *  twice, so now and then another that took the same way has its place. */
    keep(call, way) {
      // one that's given nothing and reads nothing has nothing to change
      if (!call.args.length && !call.reads.length) return;
      last = { ...call, reads: call.reads.slice(0, MOST_READS) };
      if (!kept.has(way)) {
        if (kept.size === MOST_WAYS) kept.delete(kept.keys().next().value);
        newest = way;
      } else if (below(4)) return;
      kept.set(way, last);
    },
    /** A call to go on from, half the time, and null when the next is to be made up from nothing: one of the way found
     *  last, of any way kept, or the last one made. */
    next() {
      if (!last || below(2)) return null;
      const from = below(4);
      return from === 0 ? last : from === 1 ? kept.get(newest) ?? last : [...kept.values()][below(kept.size)];
    },
    /** `call` with a little of it changed, as { args, changes }: one argument, `argument(k, args)` giving its new
     *  value, a few of the places it read, `value(bytes, call, was)` giving theirs, `was` what's there in the call, or
     *  both. */
    vary(call, { argument, value }) {
      const args = [...call.args], changes = new Map(call.changes.map(change => [change[0], change]));
      const way = !args.length ? 1 : !call.reads.length ? 0 : below(3);
      if (way !== 1) {
        const k = below(args.length);
        args[k] = argument(k, args);
      }
      if (way !== 0) {
        // mostly one to three places, and now and then about half of them, as a sum of many values takes
        const few = Array.from({ length: 1 + below(3) }, () => call.reads[below(call.reads.length)]);
        for (const [address, bytes, was] of below(4) ? few : [few[0], ...call.reads.filter(() => below(2))]) {
          // the newest last, so it's the one that holds where two are of the same bytes
          const change = [address, bytes, value(bytes, call, was)];
          changes.delete(address);
          changes.set(address, change);
        }
      }
      return { args, changes: [...changes.values()].slice(-MOST_CHANGES) };
    },
  };
}

/** A value of so many bytes a function is likely to tell from others: one of `numbers`, those of its own code, or of
 *  `seen`, what a call read, or one beside it, or a float; or any, as `sized` gives. */
export function likely(choose, floats, bytes, pointers, numbers, seen) {
  const from = [numbers, seen, bytes === 4 ? floats : [], []][choose.below(4)];
  if (!from.length) return choose.sized(bytes, pointers);
  const value = from[choose.below(from.length)] + (from === floats ? 0 : [0, 0, 0, 0, 1, -1][choose.below(6)]);
  return bytes === 4 ? value >>> 0 : value & (2 ** (bytes * 8) - 1);
}

/** The numbers a function's own code has in it, to compare or work with, as 32 bits: each instruction's own, and
 *  the same below 0 for those it adds, as a compiler adds -5 to tell a 5, and those made of two halves. Not where it
 *  loads from or stores to, and not the console's addresses. */
export function numbersIn(wordAt, f, points) {
  const numbers = new Set(), halves = new Map();
  // one made of a half and nothing, or of two, unless it's a place
  const made = value => { if (!points(value >>> 0)) numbers.add(value >>> 0); };
  for (let offset = 0; offset < f.size; offset += 4) {
    const word = wordAt(f.address + offset);
    if (word === null) continue;
    const op = word >>> 26, rs = (word >>> 21) & 31, rt = (word >>> 16) & 31, low = word & 0xFFFF, signed = (low << 16) >> 16;
    // ADDI, ADDIU, SLTI, SLTIU, DADDI and DADDIU take theirs with its sign, and ANDI, ORI and XORI without
    const adds = [0x08, 0x09, 0x18, 0x19].includes(op), tests = op === 0x0A || op === 0x0B, logic = op >= 0x0C && op <= 0x0E;
    if (op === 0x0F) {
      halves.set(rt, low * 0x10000);
      made(low * 0x10000);
    } else if ((adds || logic || tests) && rs !== 28 && rs !== 29) {
      if (halves.has(rs) && (adds || op === 0x0D)) made(halves.get(rs) + (adds ? signed : low));
      else {
        numbers.add((logic ? low : signed) >>> 0);
        if (adds) numbers.add(-signed >>> 0);
      }
    }
  }
  return [...numbers];
}

/** An argument of a type from the numbers of the function's own code, or one beside it, and a double from its high
 *  word, as a compiler makes one. */
export function ownNumber(type, numbers, choose) {
  const value = (numbers[choose.below(numbers.length)] + (type.float ? 0 : [0, 0, 0, 0, 1, -1][choose.below(6)])) >>> 0;
  if (type.bits === 64 && type.float) return BigInt(value) << 32n;
  if (type.bits === 64) return BigInt.asUintN(64, type.signed ? BigInt(value | 0) : BigInt(value));
  if (type.bits === 32) return value;
  return (type.signed ? (value << (32 - type.bits)) >> (32 - type.bits) : value & (2 ** type.bits - 1)) >>> 0;
}

/** An argument of a type for a call that goes on from `call`: any, as `choose.value` gives, half the time, and
 *  otherwise a number of the function's own code, or one that call read, as a function often asks whether what it's
 *  given is what it finds in memory. A pointer is always a place, and what's true or false one of the two. */
export function likelyArgument(choose, type, pointers, numbers, call) {
  if (type.pointer || type.boolean || choose.below(2)) return choose.value(type, pointers);
  const seen = call.reads.length && !choose.below(3) ? [call.reads[choose.below(call.reads.length)][2]] : numbers;
  return ownNumber(type, seen, choose);
}

/** `value` put in a word that holds `was`: in all of it, or where it fits, with its sign or without, in one half or in
 *  one byte, as a function that reads a byte of a word is only told to have read the word. */
export function withinWord(choose, was, value) {
  const fits = bits => value < 2 ** bits || value >= 2 ** 32 - 2 ** (bits - 1);
  const bits = (fits(8) ? [32, 16, 8, 8] : fits(16) ? [32, 32, 16, 16] : [32, 32, 32, 32])[choose.below(4)];
  if (bits === 32) return value;
  const at = choose.below(32 / bits) * bits, mask = (2 ** bits - 1) * 2 ** at;
  return ((was & ~mask) | ((value * 2 ** at) & mask)) >>> 0;
}

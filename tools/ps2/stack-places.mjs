// How a function of a PlayStation 2's program keeps its stack, read from its code (#3052): how much it takes, where the
// registers it keeps for its caller start, which places it takes the address of, and what it reads and writes there
// itself. When the function check follows a call through a pointer that's given a place on the function's own stack, the
// twin's C says how long the thing there is, and this says the least the original keeps there, so one declared too
// short is found (twin-worker.mjs).

import { decode } from './ee.mjs';

// the registers a function keeps for its caller: s0 to s7, fp and ra, and f20 to f31
const SP = 29, KEPT = /^\$(s\d|fp|ra|f2\d|f3[01])$/;
/** What the EE's compiler starts anything longer than a register's worth on: a quadword. */
export const LINE = 16;
// how many bytes each load and store reaches, those of a doubleword's two halves the whole of it
const REACHES = { sb: 1, sh: 2, sw: 4, swc1: 4, sd: 8, sq: 16, sqc2: 16, lb: 1, lbu: 1, lh: 2, lhu: 2, lw: 4, lwu: 4, lwc1: 4, ld: 8, lq: 16, lqc2: 16 };
const HALVES = /^([sl])([wd])([lr])$/;

/**
 * The stack of the function `f`, { address, size }, `wordAt(address)` a word of its program or null: { size, kept,
 * taken, read, wrote }, all as bytes up from sp once it's moved: how much it takes, where the registers it keeps start,
 * the places it takes the address of, in order, and Sets of the bytes it reads and writes itself. null for a function
 * that takes none, or that moves sp by anything but one number.
 */
export function stackOf(wordAt, f) {
  let size = 0, kept = null;
  const taken = new Set(), read = new Set(), wrote = new Set(), saves = new Map(), written = new Set(), bases = new Set(['$sp']);
  for (let address = f.address; address < f.address + f.size; address += 4) {
    const word = wordAt(address), made = word === null ? null : decode(word, address);
    if (!made) continue;
    const [first, second, third] = made.text.slice(made.name.length).split(',').map(text => text.trim());
    const place = /^(-?\w+)\((\$\w+)\)$/.exec(second ?? '');
    if (made.writes === SP) {
      if (!/^d?addiu$/.test(made.name) || second !== '$sp') return null;
      const by = Number(third.replace(/^-(0x.*)$/, (_, hex) => String(-hex)));
      if (by > 0) continue;
      if (size) return null;
      size = -by;
    } else if (place && bases.has(place[2])) {
      const at = Number(place[1]), half = HALVES.exec(made.name), stores = made.name.startsWith('s');
      // the registers it keeps, stored before anything else is put in them and read back into the same
      if (KEPT.test(first)) {
        if (stores && !written.has(first) && !saves.has(first)) {
          saves.set(first, at);
          continue;
        }
        if (saves.get(first) === at) continue;
      }
      const bytes = half ? (half[2] === 'w' ? 4 : 8) : REACHES[made.name] ?? 4, from = half ? at - (at % bytes) : at;
      for (let n = from; n < from + bytes; n++) (stores ? wrote : read).add(n);
    } else if (/^(move|d?addiu|ori|d?addu|or)$/.test(made.name) && bases.has(second)) {
      const by = third === undefined || third === '$zero' ? 0 : Number(third);
      // the frame's own register, which a function made with nothing optimised reaches its stack through
      if (first === '$fp' && by === 0) bases.add(first);
      else if (by >= 0) taken.add(by);
    }
    // sp itself kept somewhere, as setjmp keeps it
    if (first === '$sp' && place) taken.add(0);
    if (!/^(s[bhwdq]|swc1|sqc2|s[wd][lr])$/.test(made.name)) written.add(first);
  }
  if (!size) return null;
  for (const at of saves.values()) kept = Math.min(kept ?? size, at);
  return { size, kept: kept ?? size, taken: [...taken].sort((a, b) => a - b), read, wrote };
}

/**
 * How long what a function keeps at `at` on its stack surely is, at the least, `stack` as stackOf has it: up to the
 * last byte that can only be of the thing there. Those are the bytes it writes and never reads itself, past the first
 * quadword only when nothing before them is left untouched, as another thing may start after a gap; those it never
 * touches that are `written`, by a function it calls, and those `unwritten` that were read all the same, as only a
 * function called through a pointer left them, each a test of a byte. It goes up to the next place whose address the
 * function takes. That one is another thing's when it starts a quadword, and otherwise only when nothing runs on from it
 * into the next one, as the compiler starts anything long on a quadword. 0 when nothing says.
 */
export function leastAt(stack, at, { written = () => false, unwritten = () => false } = {}) {
  const { kept, taken, read, wrote } = stack;
  const given = n => unwritten(n) || (!read.has(n) && !wrote.has(n) && written(n)), after = place => taken.find(other => other > place) ?? kept;
  let end = Math.min(kept, after(at));
  while (end < kept && end % LINE) {
    const next = Math.min(kept, after(end)), line = end - (end % LINE) + LINE;
    if (!Array.from({ length: Math.max(0, next - line) }, (_, n) => line + n).some(given)) break;
    end = next;
  }
  let least = 0, whole = true;
  for (let line = at - (at % LINE); line < end; line += LINE) {
    const bytes = Array.from({ length: LINE }, (_, n) => line + n).filter(n => n >= at && n < end);
    // past its first quadword, one the function reads itself may be another thing's, and so may all after it
    if (line > at && bytes.some(n => read.has(n) && !unwritten(n))) break;
    for (const n of bytes) {
      whole &&= given(n) || wrote.has(n) || read.has(n);
      if (given(n) || (wrote.has(n) && !read.has(n) && (whole || line <= at))) least = n + 1 - at;
    }
  }
  return least;
}

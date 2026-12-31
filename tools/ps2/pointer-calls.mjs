// The calls a function of a PlayStation 2's program makes through a register, JALR, as a C++ class's own functions are
// called, and what it gives each, read from its code (#3032). The function check has a made-up function answer such a
// call (twin.mjs), and nothing about a made-up function says how many arguments it takes, so a twin that left one out
// would only be told by this.
//
// An argument is surely given where the code writes one of the registers arguments go in, and the only thing any way
// on from there does with it is make the call: a compiler writes nothing that isn't used. One the function was given
// itself and passes on as it is, or one another way may use, isn't said to be given, as it may only be left there.

import { decode, REGISTERS } from './ee.mjs';

/** The registers a call's arguments go in: eight whole numbers from a0, and eight floats from f12. */
export const INTEGERS = 8, FLOATS = 8;
const A0 = 4, F12 = 12;

// what writes the float it names first, and not only reads those it names
const FLOAT_READERS = /^(swc1|mfc1|c\.|adda\.s|suba\.s|mula\.s|madda\.s|msuba\.s)/;

/** What an instruction reads and writes of the registers, { reads, writes, floatsRead, floatWritten }: numbers, with
 *  null for no register written. */
function touches(made) {
  const operands = made.text.slice(made.name.length).split(',').map(text => text.trim());
  const numbers = [], floats = [];
  for (const text of operands) {
    const general = /\$(\w+)\)?$/.exec(text), n = general ? REGISTERS.indexOf(general[1]) : -1;
    if (n >= 0) numbers.push(n);
    const float = /^\$f(\d+)$/.exec(text);
    if (float) floats.push(Number(float[1]));
  }
  // the register written is named first, and read too when it's named again or the write may not be made
  const partly = /^(movz|movn|[ls][wd][lr])$/.test(made.name);
  const reads = made.writes !== null && numbers[0] === made.writes && !partly ? numbers.slice(1) : numbers;
  const floatWritten = made.name === 'mtc1' ? floats[0] ?? null : FLOAT_READERS.test(made.name) ? null : floats[0] ?? null;
  return { reads, floatsRead: floatWritten === null ? floats : made.name === 'mtc1' ? [] : floats.slice(1), floatWritten };
}

const GOES = ['branch', 'jump', 'call', 'return', 'switch'];
const most = places => Math.max(0, ...places.map(place => place + 1));

/**
 * The calls through a register of the function `f`, { address, size }, `wordAt(address)` a word of its program or null:
 * a Map of each one's address to { integers, floats }, how many arguments of each kind it's surely given, up to the last
 * of them.
 */
export function pointerCalls(wordAt, f) {
  const count = f.size >>> 2, made = Array.from({ length: count }, (_, i) => {
    const word = wordAt(f.address + i * 4);
    return word === null ? null : decode(word, f.address + i * 4);
  });
  const calls = made.flatMap((each, i) => (each?.name === 'jalr' ? [i] : []));
  if (!calls.length) return new Map();
  const touched = made.map(each => (each ? touches(each) : { reads: [], floatsRead: [], floatWritten: null }));
  // a vector unit's program started from here is no call of the EE's
  const goes = i => made[i] && GOES.includes(made[i].kind) && !made[i].name.startsWith('v');
  // The ways on from `i`, each { slot, call, to }: whether the instruction after it runs first, whether a call is made
  // then, and where the code goes, null for out of the function or for where nothing tells.
  const ways = i => {
    const { kind, target, likely, name } = made[i];
    const place = target === undefined ? null : (target - f.address) / 4, to = place !== null && place >= 0 && place < count ? place : null;
    if (kind === 'call') return [{ slot: true, call: true, to: i + 2 }, ...(name.startsWith('b') && name !== 'bal' ? [{ slot: !likely, call: false, to: i + 2 }] : [])];
    if (kind === 'branch') return [{ slot: true, call: false, to }, { slot: !likely, call: false, to: i + 2 }];
    return [{ slot: true, call: false, to: kind === 'jump' ? to : null, lost: kind === 'switch' || (kind === 'jump' && to === null) }];
  };

  // What's done with what the instruction at `from` left in a register, along every way on from it until it's written
  // over: the calls that could take it, and whether anything else could. `reads` and `writes` say of an instruction.
  const usesOf = (from, reads, writes) => {
    const seen = new Set(), taken = new Set(), work = [];
    let other = false;
    const on = way => {
      if (way.call) taken.add(way.at);
      else if (way.lost) other = true;
      else if (way.to !== null) work.push(way.to);
    };
    const before = from > 0 && goes(from - 1) ? from - 1 : null;
    if (before === null) work.push(from + 1);
    else for (const way of ways(before)) if (way.slot) on({ ...way, at: before });
    while (work.length && !other) {
      const i = work.pop();
      if (i >= count || seen.has(i)) continue;
      seen.add(i);
      if (reads(i)) other = true;
      else if (writes(i)) continue;
      else if (!goes(i)) work.push(i + 1);
      else {
        for (const way of ways(i)) {
          if (way.slot && i + 1 < count) {
            if (reads(i + 1)) other = true;
            if (writes(i + 1)) continue;
          }
          on({ ...way, at: i });
        }
      }
    }
    return { taken, other };
  };
  const given = new Map(calls.map(i => [i, { integers: [], floats: [] }]));
  const look = (i, kind, place, reads, writes) => {
    const { taken, other } = usesOf(i, reads, writes), [only] = taken;
    if (!other && taken.size === 1 && given.has(only)) given.get(only)[kind].push(place);
  };
  for (let i = 0; i < count; i++) {
    const n = made[i]?.writes ?? null, float = touched[i].floatWritten;
    if (n >= A0 && n < A0 + INTEGERS) look(i, 'integers', n - A0, k => touched[k].reads.includes(n), k => made[k]?.writes === n);
    if (float >= F12 && float < F12 + FLOATS) look(i, 'floats', float - F12, k => touched[k].floatsRead.includes(float), k => touched[k].floatWritten === float);
  }

  return new Map(calls.map(i => [f.address + i * 4, { integers: most(given.get(i).integers), floats: most(given.get(i).floats) }]));
}

// What of a function of a PlayStation 2 program's own can run at all, for the function check (twin.mjs, #2824). A
// compiler that optimises nothing leaves code nothing leads to, such as the jump to a function's end it writes after
// another, which no call ever runs, so a proof that waited for it would never come.
//
// The function's code is followed from its start, both ways of each conditional branch, past each call to where it
// comes back, and from every other place of the function anything in the program could lead to:
//   - where a branch or a jump of any word outside the function goes, a word of data read as one too
//   - every place whose address is kept in any word of the program, as a switch's table keeps its cases
//   - every place whose address the code makes, a LUI and what's added to it
// Of what none of those reaches, only what does nothing is left out: a nop, and a jump to somewhere else in the
// function with a nop in its delay slot. Anything more counts as before, as it's likely a function of its own that
// the code map hasn't told from the one before it, such as one of a class nothing calls. When the function jumps
// through a register and nothing tells where to, nothing is left out.

const RA = 31;
const low = word => word << 16 >> 16;

/**
 * What an instruction of the EE does to where the code goes next, at `address`: null when it goes on, or { to, on,
 * through }, `to` the address it can go to or null, `on` whether what comes after its delay slot can run too, and
 * `through` that it goes wherever a register says, other than back from the call.
 */
export function leapOf(word, address) {
  const op = word >>> 26, rs = (word >>> 21) & 31, rt = (word >>> 16) & 31, there = (address + 4 + low(word) * 4) >>> 0;
  const branch = (goes, stays, call = false) => ({ to: goes ? there : null, on: stays || call, through: false });
  if (op === 0x00) {
    const what = word & 0x3F;
    if (what === 0x08) return { to: null, on: false, through: rs !== RA };
    return null;                          // JALR comes back after it, as everything else goes on
  }
  if (op === 0x02) return { to: (((address + 4) & 0xF0000000) | ((word & 0x3FFFFFF) << 2)) >>> 0, on: false, through: false };
  if (op === 0x03) return { to: (((address + 4) & 0xF0000000) | ((word & 0x3FFFFFF) << 2)) >>> 0, on: true, through: false };
  // BLTZ, BGEZ, their likely kinds and those that keep where to come back: r0 is never below zero
  if (op === 0x01 && [0x00, 0x01, 0x02, 0x03, 0x10, 0x11, 0x12, 0x13].includes(rt)) return branch(rs !== 0 || (rt & 1) === 1, rs !== 0 || (rt & 1) === 0, rt >= 0x10);
  if (op === 0x04 || op === 0x14) return branch(true, rs !== rt);
  if (op === 0x05 || op === 0x15) return branch(rs !== rt, true);
  if (op === 0x06 || op === 0x16) return branch(true, rs !== 0);
  if (op === 0x07 || op === 0x17) return branch(rs !== 0, true);
  if (op >= 0x10 && op <= 0x12 && rs === 8 && rt <= 3) return branch(true, true);
  return null;
}

/**
 * Every place the words of a program could lead to: { leaps, kept }, `leaps` a Map of each address a branch or a jump
 * goes to and the places it's from, and `kept` a Set of the addresses kept in a word or made by the code. `stretches`
 * is the program's own words, each { address, words }, a Uint32Array from where it loads.
 */
export function leadsOf(stretches) {
  const leaps = new Map(), kept = new Set();
  const inside = address => address % 4 === 0 && stretches.some(s => address >= s.address && address < s.address + s.words.length * 4);
  for (const { address: first, words } of stretches) {
    // the last LUI into each register, however far back
    const high = new Array(32).fill(null);
    for (let n = 0; n < words.length; n++) {
      const word = words[n], address = first + n * 4;
      if (inside(word)) kept.add(word);
      const to = leapOf(word, address)?.to ?? null;
      if (to !== null && inside(to)) {
        if (!leaps.has(to)) leaps.set(to, []);
        leaps.get(to).push(address);
      }
      const op = word >>> 26, rs = (word >>> 21) & 31, rt = (word >>> 16) & 31;
      if (op === 0x0F) high[rt] = (word << 16) >>> 0;
      else if ([0x08, 0x09, 0x0D, 0x18, 0x19].includes(op) && high[rs] !== null) {
        const made = (op === 0x0D ? high[rs] | (word & 0xFFFF) : high[rs] + low(word)) >>> 0;
        if (inside(made)) kept.add(made);
      }
    }
  }
  return { leaps, kept };
}

/**
 * The offsets of a function's instructions the function check counts, a Set: all but those nothing leads to that do
 * nothing, or null when where its code goes can't be told. `f` is its { address, size }, `wordAt(address)` a word of the program or null, and `leads` what leadsOf gives of it all.
 */
export function reachedIn(wordAt, f, leads) {
  const end = f.address + f.size, reached = new Set(), work = [0];
  let entered = false, through = false;
  for (let offset = 4; offset < f.size; offset += 4) {
    const address = f.address + offset;
    const kept = leads.kept.has(address);
    if (kept) entered = true;
    if (kept || leads.leaps.get(address)?.some(from => from < f.address || from >= end)) work.push(offset);
  }
  while (work.length) {
    let offset = work.pop();
    while (offset >= 0 && offset < f.size && !reached.has(offset)) {
      const word = wordAt(f.address + offset);
      if (word === null) break;
      reached.add(offset);
      const leap = leapOf(word, f.address + offset);
      if (leap) {
        // the delay slot, which a branch that isn't likely runs whichever way it goes
        if (offset + 4 < f.size) reached.add(offset + 4);
        through ||= leap.through;
        if (leap.to !== null && leap.to >= f.address && leap.to < end) work.push(leap.to - f.address);
        if (!leap.on) break;
        offset += 8;
      } else offset += 4;
    }
  }
  // a jump through a register with no case kept anywhere: it could go to any of the function's code
  if (through && !entered) return null;
  // of each stretch nothing reaches, whether it's only nops and jumps inside the function
  for (let offset = 0; offset < f.size; offset += 4) {
    if (reached.has(offset)) continue;
    const from = offset;
    let idle = true;
    for (; offset < f.size && !reached.has(offset); offset += 4) {
      const word = wordAt(f.address + offset);
      if (word === 0) continue;
      const leap = word === null ? null : leapOf(word, f.address + offset);
      const jump = leap && !leap.on && leap.to !== null && leap.to >= f.address && leap.to < end;
      if (!jump || offset + 4 >= f.size || reached.has(offset + 4) || wordAt(f.address + offset + 4) !== 0) idle = false;
    }
    if (!idle) for (let each = from; each < offset; each += 4) reached.add(each);
  }
  return reached;
}

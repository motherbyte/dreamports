// The numbers a function of a Super Nintendo game has in its own code, to compare or work with, which its function check
// (twin.mjs) gives it now and then: a value it tells from every other one is rarely met by chance (#3013). An
// instruction's own number is of 8 bits or 16, as the processor's mode where it runs says, which following the code
// tells (functions.mjs, follow), and the 65816 has no wider one.

import { INSTRUCTIONS } from './65816.mjs';

// what leaves A, X or Y another value than the one before with a number added, so a compare after it tells nothing of
// that one: loads, logic, shifts, moves between registers, and pulls
const CHANGES = {
  A: new Set(['LDA', 'AND', 'ORA', 'EOR', 'ASL', 'LSR', 'ROL', 'ROR', 'TXA', 'TYA', 'TDC', 'TSC', 'PLA', 'XBA', 'MVN', 'MVP']),
  X: new Set(['LDX', 'TAX', 'TYX', 'TSX', 'PLX', 'MVN', 'MVP']),
  Y: new Set(['LDY', 'TAY', 'TXY', 'PLY', 'MVN', 'MVP']),
};
const COMPARES = { CMP: 'A', CPX: 'X', CPY: 'Y' }, STEPS = { INX: ['X', 1], DEX: ['X', -1], INY: ['Y', 1], DEY: ['Y', -1] };
const ENDS = new Set(['RTS', 'RTL', 'RTI', 'BRA', 'BRL', 'JMP', 'JML', 'JSR', 'JSL']);

/**
 * The numbers in the code from `offset` of `rom`, `size` bytes, `code` its instructions as follow gives them: each
 * instruction's own, the same below 0 for one added or taken away, and, where a register had numbers added since it was
 * loaded, what it held before for a compare to find it equal. Each once, of 16 bits or 8.
 */
export function numbersIn({ code, rom, offset, size }) {
  const numbers = new Set();
  let added = { A: 0, X: 0, Y: 0 };
  for (const at of [...code.keys()].filter(place => place >= offset && place < offset + size).sort((a, b) => a - b)) {
    const { op, length } = code.get(at), { name, mode } = INSTRUCTIONS[op], own = mode === 'imm' || mode === 'immx';
    const mask = own && length === 2 ? 0xFF : 0xFFFF, value = own ? rom[at + 1] | (length > 2 ? rom[at + 2] << 8 : 0) : null;
    if (own) numbers.add(value);
    if (name === 'ADC' || name === 'SBC') {
      if (own) numbers.add(-value & mask);
      added.A = own && added.A !== null ? added.A + (name === 'ADC' ? value : -value) : null;
    } else if (STEPS[name]) {
      const [register, by] = STEPS[name];
      if (added[register] !== null) added[register] += by;
    } else if ((name === 'INC' || name === 'DEC') && mode === 'acc') {
      if (added.A !== null) added.A += name === 'INC' ? 1 : -1;
    } else if (COMPARES[name] && own && added[COMPARES[name]]) numbers.add((value - added[COMPARES[name]]) & mask);
    for (const [register, changes] of Object.entries(CHANGES)) if (changes.has(name)) added[register] = 0;
    if (ENDS.has(name)) added = { A: 0, X: 0, Y: 0 };
  }
  return [...numbers];
}

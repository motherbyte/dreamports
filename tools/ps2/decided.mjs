// Branch ways a PlayStation 2 game's code itself rules out (docs/STANDARD.md#done), as lib/decided.mjs finds a Game Boy
// Advance's: worked out from the program the disc boots, with nothing played. Each EE function is read across all its
// branches (decided-across.mjs), from its start and from every place in it that anything in the program could lead to: a
// branch, a jump or a call from outside it, a word that holds an address in it, or an address the code makes
// (reached.mjs). A way that something has to be taken as given for says what.

import { decidedAcross } from './decided-across.mjs';
import { REGISTERS } from './ee.mjs';
import { branchKind } from './ledger.mjs';
import { leadsOf } from './reached.mjs';

// the registers a function is given its arguments in, $a0 to $a3 and $t0 to $t3
const INPUTS = [4, 5, 6, 7, 8, 9, 10, 11];
// what may be taken as given for a way, the least first: nothing, one register that comes in as a 32-bit number, places
// read twice, every register, or all of it
const GIVEN = [
  { inputs: [], rereads: false }, ...INPUTS.map(n => ({ inputs: [n], rereads: false })), { inputs: [], rereads: true },
  { inputs: INPUTS, rereads: false }, { inputs: INPUTS, rereads: true },
];

/**
 * The branch ways the EE's code rules out in the code map's functions of the program the disc boots, each { address,
 * way, from, inputs, rereads }: `way` the one it never goes, `from` its function's address, `inputs` the registers taken
 * to come in as 32-bit numbers and `rereads` whether a place read twice was taken to hold the same, each only where
 * nothing less will do. `read(address, count)` gives the program's bytes where they run, and `stretches` are its words,
 * as leadsOf takes them. With `addresses`, only the functions those are in are read.
 */
export function decidedMipsBranches(functions, read, stretches, { addresses = null } = {}) {
  const leads = leadsOf(stretches), found = [];
  for (const f of functions) {
    const end = f.address + f.size;
    if (f.program || f.vu || (addresses && !addresses.some(at => at >= f.address && at < end))) continue;
    const bytes = read(f.address, f.size), entries = [];
    const words = Uint32Array.from({ length: bytes.length >>> 2 }, (_, n) => bytes[n * 4] | bytes[n * 4 + 1] << 8 | bytes[n * 4 + 2] << 16 | bytes[n * 4 + 3] << 24);
    if (!words.some(branchKind)) continue;
    for (let at = f.address + 4; at < end; at += 4) {
      if (leads.kept.has(at) || leads.leaps.get(at)?.some(from => from < f.address || from >= end)) entries.push(at);
    }
    const reading = given => decidedAcross({ address: f.address, words, entries }, given);
    const left = new Set(reading({ inputs: true, rereads: true }).map(d => d.address));
    for (const { inputs, rereads } of GIVEN) {
      if (!left.size) break;
      for (const d of reading({ inputs: new Set(inputs), rereads })) {
        if (left.delete(d.address)) found.push({ ...d, from: f.address, inputs: inputs.map(n => REGISTERS[n]), rereads });
      }
    }
  }
  return found.sort((a, b) => a.address - b.address);
}

/** Why a branch the code decides can't go its other way, for the game's unreachable.json. */
export function decidedMipsWhy({ address, way, from, inputs = [], rereads = false }) {
  const hex = n => n.toString(16).toUpperCase().padStart(8, '0'), given = [];
  if (inputs.length === 1) given.push(`$${inputs[0]} comes in as a 32-bit number, as the function's own instructions read it`);
  else if (inputs.length) given.push(`${inputs.map(name => `$${name}`).join(', ')} come in as 32-bit numbers where the function's own instructions read them so`);
  if (rereads) given.push('a place the function reads twice, with nothing stored, called or gone round in between, holds the same both times');
  return `The branch at ${hex(address)} compares what, on every way into it the code allows, worked out across the function from ${hex(from)}, can only send it one way, so it's never ${way}.${given.length ? ` That takes as given that ${given.join(', and that ')}.` : ''}`;
}

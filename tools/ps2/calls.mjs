// Which functions each function of the program a PlayStation 2 disc boots calls, for games/<game>/proof/calls.json
// (../lib/calls.mjs): each place its calls, jumps and branches go to outside it, by the code map, and what keeps it
// from being proven yet. It's read an instruction at a time, as written, so a call on a path play never takes counts
// too, as a function's proof takes every path of it.

import { functionKey, inBootProgram } from '../lib/proof-files.mjs';
import { decode } from './ee.mjs';
import { INTEGERS, pointerCalls } from './pointer-calls.mjs';
import { requestOf, systemCall } from './requests.mjs';

// v1, which has a system call's number, and the ways it's given one outright: ADDIU and ORI of nothing
const V1 = 3, GIVES = [0x09, 0x0D];
// what goes somewhere after the instruction that follows it
const BRANCHES = ['branch', 'jump', 'call', 'jr', 'switch'];

/**
 * What the function `f` of a code map calls, from its `bytes`: { calls, why }, `calls` the keys of those functions in
 * the code map's order and `why` as lib/calls.mjs has it, or null. `starts` is a Map of the address each function of
 * its program starts at to its key.
 */
export function callsOf(f, bytes, starts) {
  const goes = new Set();
  let why = null, bounded = false, through = false, v1 = null, branched = false;
  const because = reason => { why ??= reason; };
  for (let at = 0; at + 3 < bytes.length; at += 4) {
    const word = bytes.readUInt32LE(at), made = decode(word, f.address + at);
    if (!made) continue;
    const name = made.text.split(' ')[0], opcode = word >>> 26;
    // a request of the console's system the check doesn't answer (requests.mjs), or one just after a branch, which it
    // doesn't see. A system call's number is what v1 was last given, when that's a number
    const asks = requestOf(word);
    if (asks && (branched || asks.kind === null || (name === 'syscall' && (v1 === null || !systemCall(v1))))) because('kernel');
    if (GIVES.includes(opcode) && ((word >>> 21) & 31) === 0 && ((word >>> 16) & 31) === V1) v1 = (word << 16) >> 16;
    else if (made.writes === V1) v1 = null;
    branched = BRANCHES.includes(made.kind);
    if (name === 'sltiu') bounded = true;
    if (made.kind === 'switch') through = true;
    if (made.target === undefined || (made.target >= f.address && made.target < f.address + f.size)) continue;
    if (starts.has(made.target)) goes.add(made.target);
    else because('outside');
  }
  // a call through a register that the check can't compare: one given an address of the function's own stack, or as many
  // arguments as the registers hold, as more would be on the stack
  const wordAt = address => (address >= f.address && address + 4 <= f.address + bytes.length ? bytes.readUInt32LE(address - f.address) : null);
  if ([...pointerCalls(wordAt, { address: f.address, size: bytes.length }).values()].some(({ integers, stack }) => stack || integers === INTEGERS)) because('pointer');
  // a jump through a register is a switch's where the function first checks how far into its table it goes, and
  // otherwise it's a call through a pointer that comes back to this function's caller
  if (through && !bounded) because('pointer');
  return { calls: [...goes].sort((a, b) => a - b).map(address => starts.get(address)), why };
}

/** The calls of every function of a code map that's in the program the disc boots, by key, `read(address, count)`
 *  giving that program's bytes as it loads. */
export function programCalls(codeMap, read) {
  const functions = codeMap.functions.filter(f => inBootProgram(f) && !f.bytes);
  const starts = new Map(functions.map(f => [f.address, functionKey(f)]));
  return new Map(functions.map(f => [functionKey(f), callsOf(f, read(f.address, f.size), starts)]));
}

// Functions made up as a WebAssembly module runs, for the calls it makes through a pointer to an address nothing in it
// is the twin of (#3032). A call through a pointer only reaches a function of its own type, and a float handed to
// JavaScript may come back with other bits when it isn't a number, so each made-up function is a small module of its
// own: it has the call's type, and hands every argument on as whole numbers, a float as its bits, and what it gives
// back the same way.

import { leb, parseTypeSlices, sectionsOf, TYPE } from './wasm-addresses.mjs';

/** WebAssembly's kinds of value. */
export const I32 = 0x7F, I64 = 0x7E, F32 = 0x7D, F64 = 0x7C;

/** Each function type of a module, by its number: { params, results }, each a list of kinds of value. */
export function typesOf(module) {
  const bytes = Uint8Array.from(module);
  return parseTypeSlices(bytes, sectionsOf(bytes).find(s => s.id === TYPE)).map(slice => {
    // the type's opcode, how many parameters and their kinds, a byte each, and the same for what it gives back
    const params = [...slice.subarray(2, 2 + slice[1])], at = 2 + params.length;
    if (slice[1] & 0x80) throw new Error('A function of the module takes more than this can read.');
    return { params, results: [...slice.subarray(at + 1, at + 1 + slice[at])] };
  });
}

const text = name => [...leb(name.length), ...Buffer.from(name)];
const section = (id, content) => [id, ...leb(content.length), ...content];

/**
 * A function of `type` that asks `answer(...args)`: each argument a number for 32 bits or a BigInt for 64, a float as
 * its bits, and `answer` gives back a BigInt whose low bits are what the function gives.
 */
export function madeUpFunction({ params, results }, answer) {
  if (results.length > 1 || [...params, ...results].some(kind => ![I32, I64, F32, F64].includes(kind))) throw new Error('A call through a pointer has a type this can\'t answer.');
  const whole = kind => (kind === F32 ? I32 : kind === F64 ? I64 : kind);
  const body = [0, ...params.flatMap((kind, n) => [0x20, ...leb(n), ...(kind === F32 ? [0xBC] : kind === F64 ? [0xBD] : [])]), 0x10, 0,
    // what it gives: nothing, the low 32 bits, or all 64, and a float from its bits
    ...(!results.length ? [0x1A] : [...(whole(results[0]) === I32 ? [0xA7] : []), ...(results[0] === F32 ? [0xBE] : results[0] === F64 ? [0xBF] : [])]), 0x0B];
  const module = Uint8Array.from([
    0x00, 0x61, 0x73, 0x6D, 1, 0, 0, 0,
    ...section(1, [2, 0x60, ...leb(params.length), ...params, ...leb(results.length), ...results, 0x60, ...leb(params.length), ...params.map(whole), 1, I64]),
    ...section(2, [1, ...text('to'), ...text('answer'), 0, 1]),
    ...section(3, [1, 0]),
    ...section(7, [1, ...text('made'), 0, 1]),
    ...section(10, [1, ...leb(body.length), ...body]),
  ]);
  return new WebAssembly.Instance(new WebAssembly.Module(module), { to: { answer: (...args) => BigInt.asIntN(64, answer(...args)) } }).exports.made;
}

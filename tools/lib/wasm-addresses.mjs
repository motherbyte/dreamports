// Gives a WebAssembly module built from a twin's C the console's own addresses, the way a linker would if
// WebAssembly's had the option: every value the C names and doesn't define sits at its address in the console's
// memory, a function's address kept as a value is its address in the original, and a call through such a value
// finds the twin. So the same C the console's compiler builds needs nothing added to keep the console's memory byte
// for byte: no macro around a value, a function's name or a call through a pointer.
//
// It works on what wasm-ld writes with --emit-relocs and --allow-undefined: the module still says each place an
// address was filled in (its "reloc." sections) and which name it was for (its "linking" section), which are the
// places this fills in again. A call through a pointer is `call_indirect`, which takes a number in the module's own
// table of functions, so before each one this adds a call to the module's function that turns an address of the
// original into that number. It reads only what clang writes for C, and stops with what it met on anything else,
// never a guess.

import { createHash } from 'node:crypto';

const utf8 = new TextDecoder();

/** A reader over `bytes` from `at`: unsigned and signed LEB128 numbers, bytes and names. */
export function reader(bytes, at = 0) {
  const r = {
    at,
    byte: () => bytes[r.at++],
    u32() {
      let value = 0, shift = 0, byte;
      do {
        byte = bytes[r.at++];
        value += (byte & 0x7F) * 2 ** shift;
        shift += 7;
      } while (byte & 0x80);
      return value;
    },
    s32() {
      let value = 0, shift = 0, byte;
      do {
        byte = bytes[r.at++];
        value += (byte & 0x7F) * 2 ** shift;
        shift += 7;
      } while (byte & 0x80);
      return byte & 0x40 ? value - 2 ** shift : value;
    },
    // a number of any length, passed over
    skip() {
      while (bytes[r.at++] & 0x80);
    },
    name() {
      const length = r.u32();
      r.at += length;
      return utf8.decode(bytes.subarray(r.at - length, r.at));
    },
  };
  return r;
}

/** `value` as an unsigned LEB128 number, in as few bytes as it takes. */
export function leb(value) {
  const out = [];
  do {
    const byte = value % 128;
    value = Math.floor(value / 128);
    out.push(value ? byte | 0x80 : byte);
  } while (value);
  return out;
}

// a number in the five bytes a linker leaves for one, unsigned or signed
function writePadded(bytes, at, value, signed) {
  let v = signed ? value | 0 : value >>> 0;
  for (let i = 0; i < 5; i++) {
    bytes[at + i] = (v & 0x7F) | (i < 4 ? 0x80 : 0);
    v = signed ? v >> 7 : v >>> 7;
  }
  if (signed) bytes[at + 4] &= 0x7F;
}

/** A module's sections, each { id, name (a custom section's), start, from, to }: it starts at `start` and its content is bytes[from..to]. */
export function sectionsOf(bytes) {
  if (bytes.length < 8 || bytes[0] !== 0 || bytes[1] !== 0x61 || bytes[2] !== 0x73 || bytes[3] !== 0x6D) throw new Error('That isn\'t a WebAssembly module.');
  const sections = [];
  const r = reader(bytes, 8);
  while (r.at < bytes.length) {
    const start = r.at, id = r.byte(), size = r.u32(), from = r.at;
    const section = { id, start, from, to: from + size };
    if (id === 0) {
      section.name = r.name();
      section.content = r.at;
    }
    sections.push(section);
    r.at = from + size;
  }
  return sections;
}

/** A section's kind, by its number. */
export const CUSTOM = 0, TYPE = 1, IMPORT = 2, FUNCTION_SEC = 3, MEMORY = 5, GLOBAL = 6, EXPORT = 7, ELEMENT = 9, CODE = 10, DATA = 11;
const SYMBOL_TABLE = 8, LOCAL = 0x02, UNDEFINED = 0x10, EXPLICIT_NAME = 0x40;
/** What a name of the "linking" section is of. */
export const FUNCTION = 0, DATA_SYMBOL = 1, GLOBAL_SYMBOL = 2, SECTION_SYMBOL = 3;
/** The kinds of place a linker fills in: a function's number in the table, as a signed number or as four bytes, and an
 *  address in memory, as an unsigned or a signed number or as four bytes. */
export const FUNCTION_INDEX_LEB = 0, TABLE_INDEX_SLEB = 1, TABLE_INDEX_I32 = 2, MEMORY_ADDR_LEB = 3, MEMORY_ADDR_SLEB = 4, MEMORY_ADDR_I32 = 5, TYPE_INDEX_LEB = 6, GLOBAL_INDEX_LEB = 7;
/** The kinds that carry a number to add. */
export const WITH_ADDEND = new Set([3, 4, 5, 8, 9, 11, 14, 15, 16, 17, 21, 22, 23, 25]);

/** The functions a module takes from outside, in order, and the functions it gives out by name, with how many globals it takes from outside. */
export function importsAndExports(bytes, sections) {
  const imported = [], exported = new Map();
  let globals = 0;
  const imports = sections.find(s => s.id === IMPORT);
  if (imports) {
    const r = reader(bytes, imports.from);
    for (let n = r.u32(); n; n--) {
      r.name();
      const name = r.name(), kind = r.byte();
      if (kind === 0) {
        r.skip();
        imported.push(name);
      } else if (kind === 1) {
        r.byte();
        if (r.byte() & 1) r.skip();
        r.skip();
      } else if (kind === 2) {
        if (r.byte() & 1) r.skip();
        r.skip();
      } else if (kind === 3) {
        r.at += 2;
        globals++;
      } else throw new Error(`The module takes something from outside this can't read (kind ${kind}).`);
    }
  }
  const exports = sections.find(s => s.id === EXPORT);
  if (exports) {
    const r = reader(bytes, exports.from);
    for (let n = r.u32(); n; n--) {
      const name = r.name(), kind = r.byte(), index = r.u32();
      if (kind === 0) exported.set(name, index);
    }
  }
  return { imported, exported, globals };
}

/** The names a module's places are filled in for, as its "linking" section lists them. */
export function symbolsOf(bytes, sections, imported) {
  const linking = sections.find(s => s.id === CUSTOM && s.name === 'linking');
  if (!linking) throw new Error('The module doesn\'t say which names its addresses are for: it has to be linked with --emit-relocs.');
  const r = reader(bytes, linking.content);
  r.u32();
  while (r.at < linking.to) {
    const type = r.byte(), size = r.u32(), end = r.at + size;
    if (type !== SYMBOL_TABLE) {
      r.at = end;
      continue;
    }
    const symbols = [];
    for (let n = r.u32(); n; n--) {
      const kind = r.byte(), flags = r.u32(), undefined_ = (flags & UNDEFINED) !== 0;
      if (kind === DATA_SYMBOL) {
        const name = r.name();
        let segment = null, offset = 0, size = 0;
        if (!undefined_) {
          segment = r.u32();
          offset = r.u32();
          size = r.u32();
        }
        symbols.push({ kind, name, undefined: undefined_, local: (flags & LOCAL) !== 0, segment, offset, size });
      } else if (kind === SECTION_SYMBOL) {
        const section = r.u32();
        symbols.push({ kind, section });
      } else {
        const index = r.u32();
        const name = !undefined_ || flags & EXPLICIT_NAME ? r.name() : kind === FUNCTION ? imported[index] : null;
        symbols.push({ kind, name, index, undefined: undefined_, local: (flags & LOCAL) !== 0, asked: (flags & EXPLICIT_NAME) !== 0 });
      }
    }
    return symbols;
  }
  return [];
}

// Walks every instruction of a function's body from `from` to `to`, collecting byte offsets of `call_indirect`
// instructions, direct `call` and `ref.func` targets, and whether any indirect call appears.
function scanBody(bytes, from, to) {
  const r = reader(bytes, from), indirectOffsets = [], calls = [];
  for (let groups = r.u32(); groups; groups--) {
    r.skip();
    r.byte();
  }
  while (r.at < to) {
    const at = r.at, op = r.byte();
    if (op === 0x11) {
      indirectOffsets.push(at);
      r.skip();
      r.skip();
    } else if (op === 0x10 || op === 0xD2) {
      calls.push(r.u32());
    } else if (op === 0x02 || op === 0x03 || op === 0x04 || op === 0x0C || op === 0x0D || (op >= 0x20 && op <= 0x26) || op === 0x41 || op === 0x42 || op === 0x3F || op === 0x40) r.skip();
    else if (op === 0x0E) for (let targets = r.u32() + 1; targets; targets--) r.skip();
    else if (op >= 0x28 && op <= 0x3E) {
      r.skip();
      r.skip();
    } else if (op === 0x43) r.at += 4;
    else if (op === 0x44) r.at += 8;
    else if (op === 0x1C) r.at += r.u32();
    else if (op === 0xD0) r.byte();
    else if (op === 0xFC) {
      const sub = r.u32();
      if (sub <= 7) continue;
      if (sub === 8 || sub === 10 || sub === 12 || sub === 14) {
        r.skip();
        r.skip();
      } else if (sub <= 17) r.skip();
      else throw new Error(`The module has an instruction this can't read (0xFC ${sub}).`);
    } else if (!(op <= 0x01 || op === 0x05 || op === 0x0B || op === 0x0F || op === 0x1A || op === 0x1B || (op >= 0x45 && op <= 0xC4) || op === 0xD1)) {
      throw new Error(`The module has an instruction this can't read (0x${op.toString(16)}).`);
    }
  }
  if (r.at !== to) throw new Error('A function of the module doesn\'t end where it says.');
  return { indirectOffsets, calls };
}

function callsThroughPointers(bytes, from, to) {
  return scanBody(bytes, from, to).indirectOffsets;
}

// a 32-bit constant put on the stack, as i32.const takes it
function constant(value) {
  const out = [0x41];
  for (let v = value | 0; ;) {
    const byte = v & 0x7F;
    v >>= 7;
    if ((v === 0 && !(byte & 0x40)) || (v === -1 && byte & 0x40)) return [...out, byte];
    out.push(byte | 0x80);
  }
}

/** Each function type of a module, as its bytes. */
export function parseTypeSlices(bytes, section) {
  const out = [];
  if (!section) return out;
  const r = reader(bytes, section.from);
  for (let n = r.u32(); n; n--) {
    const start = r.at;
    r.byte(); // 0x60
    for (let p = r.u32(); p; p--) r.byte();
    for (let res = r.u32(); res; res--) r.byte();
    out.push(bytes.subarray(start, r.at));
  }
  return out;
}

/** Which type each function with code has. */
export function parseFunctionTypes(bytes, section) {
  const out = [];
  if (!section) return out;
  const r = reader(bytes, section.from);
  for (let n = r.u32(); n; n--) out.push(r.u32());
  return out;
}

function skipInitExpr(r) {
  for (;;) {
    const op = r.byte();
    if (op === 0x0B) return;
    if (op === 0x41 || op === 0x42 || op === 0x23 || op === 0xD2) r.skip();
    else if (op === 0x43) r.at += 4;
    else if (op === 0x44) r.at += 8;
    else if (op === 0xD0) r.byte();
    else if (op === 0x6A || op === 0x6B || op === 0x6C || op === 0x7C || op === 0x7D || op === 0x7E) continue;
    else throw new Error(`Unsupported init expr opcode 0x${op.toString(16)}`);
  }
}

/** What each of a module's data segments holds. */
export function parseDataSegments(bytes, section) {
  const out = [];
  if (!section) return out;
  const r = reader(bytes, section.from);
  for (let n = r.u32(); n; n--) {
    const flags = r.u32();
    if (flags === 0) skipInitExpr(r);
    else if (flags === 2) {
      r.skip();
      skipInitExpr(r);
    } else if (flags !== 1) throw new Error(`Unsupported data segment flags ${flags}`);
    const len = r.u32();
    out.push(bytes.subarray(r.at, r.at + len));
    r.at += len;
  }
  return out;
}

function parseGlobalSlices(bytes, section) {
  const out = [];
  if (!section) return out;
  const r = reader(bytes, section.from);
  for (let n = r.u32(); n; n--) {
    const start = r.at;
    r.byte(); // valtype
    r.byte(); // mutability
    skipInitExpr(r);
    out.push(bytes.subarray(start, r.at));
  }
  return out;
}

function parseElementFunctions(bytes, section) {
  const out = [];
  if (!section) return out;
  const r = reader(bytes, section.from);
  for (let n = r.u32(); n; n--) {
    const flags = r.u32();
    if (flags === 0 || flags === 2) {
      if (flags === 2) r.skip();
      skipInitExpr(r);
    }
    if (flags === 1 || flags === 2 || flags === 3) r.byte(); // elemkind
    if (flags <= 3) {
      for (let m = r.u32(); m; m--) out.push(r.u32());
    } else {
      if (flags === 4 || flags === 6) {
        if (flags === 6) r.skip();
        skipInitExpr(r);
      }
      if (flags === 5 || flags === 6 || flags === 7) r.byte();
      for (let m = r.u32(); m; m--) skipInitExpr(r);
    }
  }
  return out;
}

/**
 * Computes a relocation-normalized SHA-256 hash of `exportName` and everything it can transitively reach
 * inside a WebAssembly module linked with `--emit-relocs`. Editing an unrelated sibling function or adding
 * unrelated data/globals leaves the hash unchanged while changing any callee, referenced data, type signature,
 * resolved external address, or indirect-call target changes it.
 */
export function wasmReachableHash(module, exportName, { addressOf = () => null, codeOf = () => null, indirectRoot = null } = {}) {
  const bytes = Uint8Array.from(module);
  const fullFallback = () => createHash('sha256').update('full:').update(exportName).update('\0').update(bytes).digest('hex');
  let sections, imported, exported, symbols;
  try {
    sections = sectionsOf(bytes);
    ({ imported, exported } = importsAndExports(bytes, sections));
    symbols = symbolsOf(bytes, sections, imported);
  } catch {
    return fullFallback();
  }
  const relocCode = sections.find(s => s.id === CUSTOM && s.name === 'reloc.CODE');
  const code = sections.find(s => s.id === CODE);
  const rootFn = exported.get(exportName);
  if (!relocCode || !code || rootFn === undefined || rootFn < imported.length) return fullFallback();

  let typeSlices, fnTypes, dataSegments, globalSlices, elemFuncs;
  try {
    typeSlices = parseTypeSlices(bytes, sections.find(s => s.id === TYPE));
    fnTypes = parseFunctionTypes(bytes, sections.find(s => s.id === FUNCTION_SEC));
    dataSegments = parseDataSegments(bytes, sections.find(s => s.id === DATA));
    globalSlices = parseGlobalSlices(bytes, sections.find(s => s.id === GLOBAL));
    elemFuncs = parseElementFunctions(bytes, sections.find(s => s.id === ELEMENT));
  } catch {
    return fullFallback();
  }

  const bodies = [];
  const rCode = reader(bytes, code.from);
  for (let n = rCode.u32(); n; n--) {
    const size = rCode.u32();
    bodies.push({ from: rCode.at, to: rCode.at + size });
    rCode.at += size;
  }
  const bodyByDef = idx => bodies[idx];
  const findDefAt = at => {
    let lo = 0, hi = bodies.length - 1;
    while (lo <= hi) {
      const mid = (lo + hi) >> 1;
      if (at < bodies[mid].from) hi = mid - 1;
      else if (at >= bodies[mid].to) lo = mid + 1;
      else return mid;
    }
    return -1;
  };

  const relocsByDef = Array.from({ length: bodies.length }, () => []);
  const rRel = reader(bytes, relocCode.content);
  const targetSec = sections[rRel.u32()];
  if (!targetSec || targetSec.id !== CODE) return fullFallback();
  for (let n = rRel.u32(); n; n--) {
    const type = rRel.byte(), at = targetSec.from + rRel.u32(), index = rRel.u32();
    const addend = WITH_ADDEND.has(type) ? rRel.s32() : 0;
    const def = findDefAt(at);
    if (def < 0) return fullFallback();
    relocsByDef[def].push({ relAt: at - bodies[def].from, type, index, addend });
  }

  const indirectRootIdx = indirectRoot ? exported.get(indirectRoot) : undefined;
  const hash = createHash('sha256').update('reach-v1\0').update(exportName).update('\0');
  const assigned = new Map();
  const order = [];
  const visitDef = defIdx => {
    if (defIdx < 0 || defIdx >= bodies.length) return;
    if (assigned.has(defIdx)) return;
    const id = order.length;
    assigned.set(defIdx, id);
    order.push(defIdx);
  };
  visitDef(rootFn - imported.length);

  let expandedIndirect = false;
  const enqueueIndirect = () => {
    if (expandedIndirect) return;
    expandedIndirect = true;
    for (const fnIdx of elemFuncs) {
      if (fnIdx >= imported.length) visitDef(fnIdx - imported.length);
    }
    if (indirectRootIdx !== undefined && indirectRootIdx >= imported.length) {
      visitDef(indirectRootIdx - imported.length);
    }
    for (const sym of symbols) {
      if (sym.kind === FUNCTION && !sym.undefined && sym.index >= imported.length) {
        if (codeOf(sym.name) !== null) visitDef(sym.index - imported.length);
      }
    }
  };

  for (let i = 0; i < order.length; i++) {
    const defIdx = order[i];
    const body = bodyByDef(defIdx);
    const sigIdx = fnTypes[defIdx];
    const sig = typeSlices[sigIdx] ?? new Uint8Array();
    hash.update(`fn:${i}:sig:`).update(sig).update('\0');

    let scanned;
    try {
      scanned = scanBody(bytes, body.from, body.to);
    } catch {
      return fullFallback();
    }
    for (const callee of scanned.calls) {
      if (callee >= imported.length) visitDef(callee - imported.length);
      else hash.update(`imp:${imported[callee] ?? callee}\0`);
    }
    if (scanned.indirectOffsets.length > 0) {
      hash.update('hasIndirect\0');
      enqueueIndirect();
    }

    const masked = Uint8Array.from(bytes.subarray(body.from, body.to));
    const rels = relocsByDef[defIdx].slice().sort((a, b) => a.relAt - b.relAt);
    for (const rel of rels) {
      const width = rel.type === MEMORY_ADDR_I32 || rel.type === TABLE_INDEX_I32 ? 4 : 5;
      if (rel.relAt < 0 || rel.relAt + width > masked.length) return fullFallback();
      masked.fill(0, rel.relAt, rel.relAt + width);
      if (rel.type === TYPE_INDEX_LEB) {
        hash.update(`t@${rel.relAt}:`).update(typeSlices[rel.index] ?? new Uint8Array()).update('\0');
        continue;
      }
      const sym = symbols[rel.index];
      if (!sym) return fullFallback();
      if (rel.type === FUNCTION_INDEX_LEB) {
        if (sym.undefined) hash.update(`fimp@${rel.relAt}:${sym.name ?? ''}\0`);
        else {
          const targetDef = sym.index - imported.length;
          visitDef(targetDef);
          hash.update(`fdef@${rel.relAt}:${assigned.get(targetDef) ?? '?'}\0`);
        }
      } else if (rel.type === TABLE_INDEX_SLEB || rel.type === TABLE_INDEX_I32) {
        if (sym.kind !== FUNCTION) return fullFallback();
        const addr = sym.name === null ? null : codeOf(sym.name);
        if (addr !== null) hash.update(`tbl@${rel.relAt}:code:${addr}\0`);
        else if (!sym.undefined && sym.index >= imported.length) {
          const targetDef = sym.index - imported.length;
          visitDef(targetDef);
          hash.update(`tbl@${rel.relAt}:def:${assigned.get(targetDef)}\0`);
        } else {
          hash.update(`tbl@${rel.relAt}:ext:${sym.name ?? ''}\0`);
        }
      } else if (rel.type === MEMORY_ADDR_LEB || rel.type === MEMORY_ADDR_SLEB || rel.type === MEMORY_ADDR_I32) {
        if (sym.kind === DATA_SYMBOL && sym.undefined) {
          hash.update(`mext@${rel.relAt}:${sym.name}:${addressOf(sym.name)}:${rel.addend}\0`);
        } else if (sym.kind === DATA_SYMBOL && sym.segment !== null) {
          const seg = dataSegments[sym.segment];
          if (seg && sym.offset + sym.size <= seg.length) {
            hash.update(`mdat@${rel.relAt}:${sym.name}:${sym.size}:${rel.addend}:`).update(seg.subarray(sym.offset, sym.offset + sym.size)).update('\0');
          } else {
            hash.update(`mbss@${rel.relAt}:${sym.name}:${sym.segment}:${sym.offset}:${sym.size}:${rel.addend}\0`);
          }
        } else if (sym.kind === SECTION_SYMBOL) {
          const sec = sections.find(s => s.id === DATA);
          if (sec) hash.update(`msec@${rel.relAt}:${rel.addend}:`).update(bytes.subarray(sec.from, sec.to)).update('\0');
          else hash.update(`msec@${rel.relAt}:${rel.addend}:empty\0`);
        } else {
          return fullFallback();
        }
      } else if (rel.type === GLOBAL_INDEX_LEB) {
        if (sym.kind !== GLOBAL_SYMBOL) return fullFallback();
        if (sym.undefined) hash.update(`gimp@${rel.relAt}:${sym.name ?? ''}\0`);
        else hash.update(`gdef@${rel.relAt}:`).update(globalSlices[sym.index] ?? new Uint8Array()).update('\0');
      } else {
        return fullFallback();
      }
    }
    hash.update('body:').update(masked).update('\0');
  }
  return hash.digest('hex');
}

/**
 * What a file of C built by itself, an object as the compiler writes one, gives the files it's linked with and asks
 * of them, by name: the functions and the values it `defines`, but its own static ones, and the `functions` and
 * `values` it names and doesn't define. A function the C itself says comes from outside, as the kit's page does, isn't
 * asked of anyone.
 */
export function namesOf(object) {
  const bytes = Uint8Array.from(object);
  const sections = sectionsOf(bytes);
  const { imported } = importsAndExports(bytes, sections);
  const defines = new Set(), functions = new Set(), values = new Set();
  for (const symbol of symbolsOf(bytes, sections, imported)) {
    if ((symbol.kind !== FUNCTION && symbol.kind !== DATA_SYMBOL) || symbol.name === null) continue;
    if (!symbol.undefined) {
      if (!symbol.local) defines.add(symbol.name);
    } else if (symbol.kind === DATA_SYMBOL) values.add(symbol.name);
    else if (!symbol.asked) functions.add(symbol.name);
  }
  return { defines, functions: [...functions].filter(name => !defines.has(name)), values: [...values].filter(name => !defines.has(name)) };
}

/** The name of each function of a module wasm-ld wrote with --emit-relocs, by its number, which it keeps once the
 *  module is filled in with addresses. */
export function functionNames(module) {
  const bytes = Uint8Array.from(module), sections = sectionsOf(bytes), { imported } = importsAndExports(bytes, sections);
  return new Map(symbolsOf(bytes, sections, imported).filter(symbol => symbol.kind === FUNCTION && !symbol.undefined).map(symbol => [symbol.index, symbol.name]));
}

/**
 * Fills a module in with the console's addresses.
 *   module: what wasm-ld wrote, with --emit-relocs and --allow-undefined
 *   addressOf(name): where the console keeps the value of that name, or null
 *   codeOf(name): the address in the original of the function a function of the module is the twin of, as code keeps
 *     it (odd for Thumb), or null for one that's the module's own
 *   translate: the name of the module's exported function that turns an address of the original into the function's
 *     number in the module's table, which every call through a pointer then goes through
 *   own(name): whether a function keeps the table's numbers as they are, as the one that does the turning has to
 *   typed: whether that function also takes which of the module's types the call is of, by its number, so whoever runs
 *     the module can answer a call to an address nothing in it is the twin of
 * Answers { module, missing, imports }: the module as a browser or Node.js runs it, the names of values with no
 * address, which were left at 0, and the functions the module takes from outside.
 */
export function placeAddresses({ module, addressOf, codeOf = () => null, translate = null, typed = false, own = () => false }) {
  const bytes = Uint8Array.from(module);
  const sections = sectionsOf(bytes);
  const { imported, exported } = importsAndExports(bytes, sections);
  const symbols = symbolsOf(bytes, sections, imported);
  const code = sections.find(s => s.id === CODE);

  // each function's body: where it is and whose it is
  const bodies = [];
  if (code) {
    const r = reader(bytes, code.from);
    for (let n = r.u32(); n; n--) {
      const size = r.u32();
      bodies.push({ from: r.at, to: r.at + size });
      r.at += size;
    }
    for (const symbol of symbols) {
      if (symbol.kind === FUNCTION && !symbol.undefined && bodies[symbol.index - imported.length]) bodies[symbol.index - imported.length].name ??= symbol.name;
    }
  }
  const kept = at => {
    const body = bodies.find(b => at >= b.from && at < b.to);
    return body ? own(body.name ?? '') : false;
  };

  const missing = new Set();
  for (const section of sections) {
    if (section.id !== CUSTOM || !section.name.startsWith('reloc.')) continue;
    const r = reader(bytes, section.content);
    const target = sections[r.u32()];
    if (!target || (target.id !== CODE && target.id !== DATA)) continue;
    for (let n = r.u32(); n; n--) {
      const type = r.byte(), at = target.from + r.u32(), index = r.u32();
      const addend = WITH_ADDEND.has(type) ? r.s32() : 0;
      // a function type's place, as a call through a pointer names it, is a type and not a symbol
      if (type === TYPE_INDEX_LEB) continue;
      const symbol = symbols[index];
      if (!symbol) throw new Error('The module names a place for something it doesn\'t list.');
      if (symbol.kind === DATA_SYMBOL && symbol.undefined) {
        const address = addressOf(symbol.name);
        if (address === null) {
          missing.add(symbol.name);
          continue;
        }
        if (type === MEMORY_ADDR_LEB) writePadded(bytes, at, address + addend, false);
        else if (type === MEMORY_ADDR_SLEB) writePadded(bytes, at, address + addend, true);
        else if (type === MEMORY_ADDR_I32) new DataView(bytes.buffer).setUint32(at, address + addend, true);
        else throw new Error(`The module keeps the address of ${symbol.name} in a way this can't fill in (kind ${type}).`);
      } else if (symbol.kind === FUNCTION && (type === TABLE_INDEX_SLEB || type === TABLE_INDEX_I32)) {
        const address = symbol.name === null ? null : codeOf(symbol.name);
        if (address === null || kept(at)) continue;
        if (type === TABLE_INDEX_SLEB) writePadded(bytes, at, address, true);
        else new DataView(bytes.buffer).setUint32(at, address, true);
      }
    }
  }

  // the module again, without what only a linker reads, and with each call through a pointer turned first
  const turn = translate === null ? null : exported.get(translate);
  if (translate !== null && turn === undefined) throw new Error(`The module has no function called ${translate} to turn the original's addresses into its own functions.`);
  const out = [bytes.subarray(0, 8)];
  for (const section of sections) {
    if (section.id === CUSTOM) continue;
    if (section.id !== CODE || turn === undefined || turn === null) {
      out.push(bytes.subarray(section.start, section.to));
      continue;
    }
    const parts = [Uint8Array.from(leb(bodies.length))];
    const call = Uint8Array.from([0x10, ...leb(turn)]);
    for (const body of bodies) {
      const calls = own(body.name ?? '') ? [] : callsThroughPointers(bytes, body.from, body.to);
      // a call through a pointer names its type just after its opcode
      const turns = calls.map(where => (typed ? Uint8Array.from([...constant(reader(bytes, where + 1).u32()), ...call]) : call));
      parts.push(Uint8Array.from(leb(body.to - body.from + turns.reduce((sum, turned) => sum + turned.length, 0))));
      let at = body.from;
      calls.forEach((where, n) => {
        parts.push(bytes.subarray(at, where), turns[n]);
        at = where;
      });
      parts.push(bytes.subarray(at, body.to));
    }
    const size = parts.reduce((sum, part) => sum + part.length, 0);
    out.push(Uint8Array.from([CODE, ...leb(size)]), ...parts);
  }
  const made = new Uint8Array(out.reduce((sum, part) => sum + part.length, 0));
  let at = 0;
  for (const part of out) {
    made.set(part, at);
    at += part.length;
  }
  return { module: made, missing: [...missing], imports: imported };
}

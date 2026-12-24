// The stack map: what each function in agbcc's assembly of our own C puts on the console's stack (gba/stack.mjs uses
// it). It reads the assembly the console's compiler writes with -g: the code, which the tools' own assembler
// (thumb.mjs) places byte by byte, and the DWARF 2 records beside it, written as .byte and .ascii lines, which say
// where each parameter and local lives and which line of the source each instruction comes from.
//
// The same records give the types the file's C has, as the console's compiler lays them out (typesOf), which the
// function check makes a struct up from where a pointer leads to none (twin-shapes.mjs).
//
// A value is only what the C gives as compiled: a number, a name's address, a parameter as it arrived, an address in
// the function's own frame, or simple arithmetic of those. Anything else, such as a load from memory or two paths that
// bring different values, is unknown, with the reason, and never guessed.

import { assemble, valueOf } from './thumb.mjs';

const REGISTERS = { r0: 0, r1: 1, r2: 2, r3: 3, r4: 4, r5: 5, r6: 6, r7: 7, r8: 8, r9: 9, r10: 10, r11: 11, r12: 12, r13: 13, r14: 14, r15: 15, sl: 10, fp: 11, ip: 12, sp: 13, lr: 14, pc: 15 };
const SP = 13, LR = 14, PC = 15;
const nameOf = n => (n === SP ? 'sp' : n === LR ? 'lr' : n === PC ? 'pc' : `r${n}`);
const CONDITIONAL = /^b(eq|ne|cs|hs|cc|lo|mi|pl|vs|vc|hi|ls|ge|lt|gt|le)$/;
// A load's size and whether it extends the sign, and a store's size.
const LOADS = { ldr: [4, false], ldrh: [2, false], ldrb: [1, false], ldrsh: [2, true], ldsh: [2, true], ldrsb: [1, true], ldsb: [1, true] };
const STORES = { str: 4, strh: 2, strb: 1 };
// DWARF 2's numbers for the records and fields read here.
const TAG = { array: 0x01, enumeration: 0x04, formal: 0x05, block: 0x0b, member: 0x0d, pointer: 0x0f, structure: 0x13, subroutineType: 0x15, typedef: 0x16, union: 0x17, subrange: 0x21, base: 0x24, constType: 0x26, subprogram: 0x2e, variable: 0x34, volatileType: 0x35 };
const AT = { location: 0x02, name: 0x03, byteSize: 0x0b, bitSize: 0x0d, lowPc: 0x11, lowerBound: 0x22, upperBound: 0x2f, dataMemberLocation: 0x38, declaration: 0x3c, encoding: 0x3e, frameBase: 0x40, type: 0x49 };

/**
 * The stack map of `assemblyText`, agbcc's assembly of a C file built with -g:
 * { functions: { [name]: { pushes, frame, frameBase, params, locals, calls, stores, notes? } }, lines, globals }.
 * - pushes: [{ reg, slot }], what the prologue saves, in the order it stores them, with each slot's offset from the sp
 *   at entry (lr at -4). A high register saved through a low one (mov r7, r8 then push {r7}) is named as itself.
 * - frame: the bytes the prologue takes from sp after the pushes. frameBase: where DWARF's frame base is, from the sp
 *   at entry (normally the sp after the prologue).
 * - params: [{ name, location, entry, bytes, fields? }], location as DWARF gives it ({ reg } or { fbreg }), entry where
 *   it arrives ('r0' to 'r3', or { stack: offset from the sp at entry }).
 * - locals: [{ name, fbreg, bytes }], the locals DWARF keeps in the frame, bytes null where the type's size is unknown.
 * - registers: [{ name, reg, bytes, fields? }], the locals DWARF keeps in a register. agbcc gives none for a local of
 *   one or two bytes, which it holds widened to a word, as its debugging records take it for one optimized out.
 * - fields, of a parameter or a local in a register that is a struct or a union or points to one, and of each such
 *   value the file defines or declares (`globals`, a Map by name): { arrow, fields }, arrow true for a pointer, and
 *   each field { name, offset, bytes, signed, bits? } as the console's compiler lays it out (#2218).
 * - start: { bytes, loads }, how many bytes the prologue is, from the function's first, and whether it loads a word
 *   kept beside the function, as one with a frame too big for an instruction's own number does.
 * - calls: [{ offset, returnOffset, line, file, callee, regs, args, sp }], each bl that calls, offset from the
 *   function's start. callee is null for a call through a register (bl _call_via_rN), with `through` and `target`
 *   saying which register and what it holds. regs are r4 to r11 at the call, only those the function changed on some
 *   path to it, and writers, for each of those, the lines of the instructions that can have written it last ([{ line,
 *   file }], with { entry: true } for a path on which nothing has); args are r0 to r3; sp is the sp at the call from
 *   the frame base. loads has, for each of r4 to r11 the arithmetic can't follow whose last writer on every path is
 *   one load from a register's address with a number added, or a copy of a register that load wrote, as agbcc keeps
 *   what it loads in r8 to r11 (#2241), that load: { bytes, signed, offset, line, file, base }, with `plus` where a
 *   number was added to what it loaded since (#2445),
 *   base the register it read through as it was then, { reg, value, writers, loaded? }, loaded where one load of a
 *   word from a name's own address, { symbol, add }, wrote it last on every path, as a pointer kept in memory is read
 *   (#2218). sets has, for each of r4 to r11 the paths to the call disagree about, where each instruction that can
 *   have written it last left a number in it and runs exactly when its line's statement does, those numbers by their
 *   lines: [{ line, file, value }]. handed has, for each of r4 to r11 the arithmetic can't follow that the code copied
 *   into r0 to r3 on its way straight into the call and changed neither since, the number of that argument's register
 *   (#2734).
 * - stores: [{ offset, line, file, bytes, fbreg, slot, value }], every store to the stack after the prologue, fbreg
 *   from the frame base and slot from the sp at entry (both null where the address in the frame isn't known).
 * - lines: [{ section, at, line, file }], the rows of .debug_line, by their place in the code.
 * A value is { const }, { symbol, add }, { param } (as it arrived), { sp } (an address in the frame, from the frame
 * base) or { unknown: why }; an unknown that is a register the function's caller left gives `caller` too.
 */
export function stackMap(assemblyText, { keeps = new Map() } = {}) {
  const { code, codeLines, debugLines } = splitSections(assemblyText);
  const made = assemble(code.join('\n'));
  // Where each line of the code went: its section and the offset of its first byte.
  const where = new Map();
  for (const [name, { lines }] of Object.entries(made.sections)) lines.forEach((n, at) => { if (!where.has(n)) where.set(n, { section: name, at }); });
  const debug = new Map([...debugLines].map(([name, lines]) => [name, sectionBytes(lines)]));
  const place = named => {
    if (!named) return null;
    if (made.sections[named.name] && !made.symbols.has(named.name)) return { section: named.name, at: named.addend };
    const symbol = made.symbols.get(named.name);
    return symbol ? { section: symbol.section, at: symbol.at + named.addend } : null;
  };
  const rows = readLines(debug.get('.debug_line'), place);
  const bySection = new Map();
  for (const row of rows) {
    if (!bySection.has(row.section)) bySection.set(row.section, []);
    bySection.get(row.section).push(row);
  }
  for (const list of bySection.values()) list.sort((a, b) => a.at - b.at);
  // The row a place in the code is under: the last at or before it.
  const rowAt = (name, at) => {
    let found = null;
    for (const row of bySection.get(name) ?? []) {
      if (row.at > at) break;
      found = row;
    }
    return found;
  };
  const described = readInfo(debug);
  const words = new Map(made.relocations.filter(r => r.kind === 'word').map(r => [`${r.section}:${r.at}`, r]));
  const functions = {};
  for (const fn of readFunctions(codeLines, made, where)) functions[fn.name] = mapFunction(fn, made, words, described.functions.get(fn.name), rowAt, keeps);
  return { functions, lines: rows, globals: described.globals };
}

// The assembly's lines apart: the code's, for the tools' assembler, with each line of the debugging sections left
// empty, so the code keeps its line numbers, and the debugging sections' own, by section, read here as bytes, as they
// would be assembled.
function splitSections(assemblyText) {
  const code = [], codeLines = [], debugLines = new Map();
  let section = '.text';
  // with \r\n at each line's end from agbcc built for Windows, as the tools' assembler reads it
  assemblyText.split(/\r?\n/).forEach((raw, k) => {
    const { labels, rest } = labelsOf(uncomment(raw));
    const directive = /^(\.\w+)\s*(.*)$/.exec(rest);
    const name = directive?.[1].toLowerCase();
    if (name === '.text' || name === '.data' || name === '.bss') section = name;
    else if (name === '.section') section = operands(directive[2])[0];
    if (section.startsWith('.debug')) {
      code.push('');
      if (!debugLines.has(section)) debugLines.set(section, []);
      debugLines.get(section).push({ labels, rest });
    } else {
      code.push(raw);
      codeLines.push({ n: k + 1, labels, rest });
    }
  });
  return { code, codeLines, debugLines };
}

/**
 * The types of agbcc's assembly of a C file built with -g, as the console's compiler lays them out, from its DWARF 2
 * records: { values, structs }. `values` has each value the file defines or declares, by its name, with its type, and
 * `structs` each struct or union the file has whole, by its name. A type is { kind: 'base', size, signed }, { kind:
 * 'enum', size }, { kind: 'pointer', to } (`to` null for void), { kind: 'struct' or 'union', name, size, fields },
 * each field { name, offset, type, bits } (`bits` for a bit-field, whose storage alone is said), { kind: 'array', of,
 * count } (`count` null where the C doesn't say) or { kind: 'function' }. Typedefs, const and volatile are seen
 * through, and a struct the file only names has its size null.
 */
export function typesOf(assemblyText) {
  const debug = new Map([...splitSections(assemblyText).debugLines].map(([name, lines]) => [name, sectionBytes(lines)]));
  const info = debug.get('.debug_info');
  const values = new Map(), structs = new Map();
  for (const { dies, root } of readUnits(debug)) {
    const made = new Map();
    const typeOf = die => {
      if (!die) return null;
      if (made.has(die.at)) return made.get(die.at);
      const named = () => dies.get(die.attrs.get(AT.type)?.ref);
      const size = die.attrs.get(AT.byteSize);
      let type = null;
      if (die.tag === TAG.typedef || die.tag === TAG.constType || die.tag === TAG.volatileType) {
        made.set(die.at, null);
        type = typeOf(named());
      } else if (die.tag === TAG.base) {
        const encoding = die.attrs.get(AT.encoding);
        type = { kind: 'base', size, signed: encoding === 5 || encoding === 6 };
      } else if (die.tag === TAG.enumeration) type = { kind: 'enum', size };
      else if (die.tag === TAG.subroutineType) type = { kind: 'function' };
      else if (die.tag === TAG.pointer) {
        // made before what it points to, which can point back
        type = { kind: 'pointer', to: null };
        made.set(die.at, type);
        type.to = typeOf(named());
      } else if (die.tag === TAG.structure || die.tag === TAG.union) {
        const name = die.attrs.get(AT.name);
        type = { kind: die.tag === TAG.union ? 'union' : 'struct', name: typeof name === 'string' ? name : null, size: typeof size === 'number' && !die.attrs.get(AT.declaration) ? size : null, fields: [] };
        made.set(die.at, type);
        for (const member of die.children.filter(child => child.tag === TAG.member)) {
          const offset = memberOffset(info, member.attrs.get(AT.dataMemberLocation));
          if (offset === null) continue;
          type.fields.push({ name: member.attrs.get(AT.name) ?? null, offset, type: typeOf(dies.get(member.attrs.get(AT.type)?.ref)), ...(member.attrs.has(AT.bitSize) ? { bits: member.attrs.get(AT.bitSize), size: member.attrs.get(AT.byteSize) ?? null } : {}) });
        }
        if (type.name && type.size !== null) structs.set(type.name, type);
      } else if (die.tag === TAG.array) {
        let count = 1;
        for (const sub of die.children.filter(child => child.tag === TAG.subrange)) {
          const upper = sub.attrs.get(AT.upperBound), lower = sub.attrs.get(AT.lowerBound) ?? 0;
          count = count !== null && typeof upper === 'number' && upper < 0x7FFFFFFF ? count * (upper - lower + 1) : null;
        }
        type = { kind: 'array', of: null, count };
        made.set(die.at, type);
        type.of = typeOf(named());
      }
      made.set(die.at, type);
      return type;
    };
    for (const unit of root.children) {
      for (const die of unit.children) {
        const name = die.attrs.get(AT.name);
        if (die.tag !== TAG.variable || typeof name !== 'string') continue;
        let type = typeOf(dies.get(die.attrs.get(AT.type)?.ref));
        // agbcc writes a declared array of no length, `[]`, as one of one: it holds as many as the C doesn't say
        if (type?.kind === 'array' && type.count === 1 && die.attrs.get(AT.declaration)) type = { ...type, count: null };
        // a definition says more than a declaration, as of how many an array holds
        if (type && (!values.has(name) || (type.kind === 'array' && type.count !== null))) values.set(name, type);
      }
    }
  }
  return { values, structs };
}

// Where a member of a struct is, from its location: DWARF 2's DW_OP_plus_uconst, or a number.
function memberOffset(section, value) {
  if (typeof value === 'number') return value;
  if (!value || value.block === undefined || !value.size) return null;
  const r = reader(section, value.block);
  return r.u8() === 0x23 ? r.uleb() : null;
}

// --- reading the assembly's text

const uncomment = raw => raw.replace(/^((?:[^"@]|"(?:[^"\\]|\\.)*")*)@.*$/, '$1').trim();

function labelsOf(line) {
  const labels = [];
  for (let m; (m = /^([A-Za-z_.$][\w.$]*):\s*/.exec(line));) {
    labels.push(m[1]);
    line = line.slice(m[0].length);
  }
  return { labels, rest: line };
}

// A line's operands, split at the commas outside [] and {}.
function operands(rest) {
  const parts = [];
  let depth = 0, from = 0;
  for (let i = 0; i < rest.length; i++) {
    if ('[{'.includes(rest[i])) depth++;
    else if (']}'.includes(rest[i])) depth--;
    else if (rest[i] === ',' && !depth) {
      parts.push(rest.slice(from, i).trim());
      from = i + 1;
    }
  }
  if (rest.trim()) parts.push(rest.slice(from).trim());
  return parts;
}

const number = text => {
  const m = /^([-+]?)(0x[0-9a-f]+|\d+)$/i.exec(text.trim());
  return m ? (m[1] === '-' ? -1 : 1) * Number(m[2]) : null;
};
const isImmediate = text => text.trim().startsWith('#');
const immediate = text => number(text.trim().slice(1));

// A number, or a name with a number added ({ name, addend }), or one name less another ({ name, addend, less }).
function expression(text) {
  text = text.trim();
  const plain = number(text);
  if (plain !== null) return plain;
  let m = /^([A-Za-z_.$][\w.$]*)\s*-\s*([A-Za-z_.$][\w.$]*)$/.exec(text);
  if (m) return { name: m[1], addend: 0, less: m[2] };
  m = /^([A-Za-z_.$][\w.$]*)\s*(?:([-+])\s*([-+]?)\s*(0x[0-9a-f]+|\d+))?$/i.exec(text);
  if (!m) return null;
  const sign = (m[2] === '-' ? -1 : 1) * (m[3] === '-' ? -1 : 1);
  return { name: m[1], addend: m[2] ? sign * Number(m[4]) : 0 };
}

// The bytes of a quoted string, with its escapes.
function quoted(text) {
  const bytes = [];
  for (const [, inside] of text.matchAll(/"((?:[^"\\]|\\.)*)"/g)) {
    const escapes = { n: 10, t: 9, r: 13, b: 8, f: 12, '"': 34, '\\': 92 };
    for (let i = 0; i < inside.length; i++) {
      if (inside[i] !== '\\') {
        bytes.push(inside.charCodeAt(i) & 255);
        continue;
      }
      const octal = /^[0-7]{1,3}/.exec(inside.slice(i + 1));
      if (octal) {
        bytes.push(parseInt(octal[0], 8) & 255);
        i += octal[0].length;
      } else bytes.push(escapes[inside[++i]] ?? inside.charCodeAt(i));
    }
  }
  return bytes;
}

// A debugging section's bytes, as its lines write them, with each name a .4byte holds, by its offset (`names`), and
// each label in the section (`labels`).
function sectionBytes(lines) {
  const bytes = [], names = new Map(), labels = new Map();
  const put = (value, size) => { for (let k = 0; k < size; k++) bytes.push((value >> (8 * k)) & 255); };
  const data = (args, size) => {
    for (const part of operands(args)) {
      const value = expression(part);
      if (value !== null && typeof value === 'object') names.set(bytes.length, value);
      put(typeof value === 'number' ? value : 0, size);
    }
  };
  const leb = (value, signed) => {
    for (;;) {
      const low = value & 127;
      value = signed ? value >> 7 : value >>> 7;
      const done = signed ? (value === 0 && !(low & 64)) || (value === -1 && low & 64) : value === 0;
      bytes.push(done ? low : low | 128);
      if (done) return;
    }
  };
  for (const { labels: here, rest } of lines) {
    for (const label of here) labels.set(label, bytes.length);
    const m = /^(\.\w+)\s*(.*)$/.exec(rest);
    if (!m) continue;
    const args = m[2];
    switch (m[1].toLowerCase()) {
      case '.byte': data(args, 1); break;
      case '.2byte': case '.short': case '.hword': data(args, 2); break;
      case '.4byte': case '.word': case '.long': data(args, 4); break;
      case '.uleb128': for (const part of operands(args)) leb(number(part) ?? 0, false); break;
      case '.sleb128': for (const part of operands(args)) leb(number(part) ?? 0, true); break;
      case '.ascii': bytes.push(...quoted(args)); break;
      case '.asciz': case '.string': bytes.push(...quoted(args), 0); break;
      case '.align': for (const to = 1 << Number(operands(args)[0] ?? 0); bytes.length % to;) bytes.push(0); break;
      case '.space': case '.skip': for (let k = number(operands(args)[0]) ?? 0; k > 0; k--) bytes.push(0); break;
      default: break;
    }
  }
  return { bytes, names, labels };
}

function reader(section, at = 0) {
  const { bytes, names } = section;
  const r = {
    at,
    u8: () => bytes[r.at++] ?? 0,
    u16: () => r.u8() | r.u8() << 8,
    u32: () => (r.u16() | r.u16() << 16) >>> 0,
    // The name a .4byte here holds, if it holds one.
    name: () => names.get(r.at) ?? null,
    uleb: () => {
      let value = 0, shift = 0, b;
      do {
        b = r.u8();
        value += (b & 127) * 2 ** shift;
        shift += 7;
      } while (b & 128 && r.at < bytes.length);
      return value;
    },
    sleb: () => {
      let value = 0, shift = 0, b;
      do {
        b = r.u8();
        value += (b & 127) * 2 ** shift;
        shift += 7;
      } while (b & 128 && r.at < bytes.length);
      return b & 64 ? value - 2 ** shift : value;
    },
    text: () => {
      let s = '';
      while (r.at < bytes.length && bytes[r.at]) s += String.fromCharCode(bytes[r.at++]);
      r.at++;
      return s;
    },
  };
  return r;
}

// --- DWARF 2

// The rows of .debug_line's line programs, each with its place in the code ({ section, at }), as `place` finds the
// names its addresses are written as.
function readLines(section, place) {
  const rows = [];
  if (!section) return rows;
  const r = reader(section);
  while (r.at + 4 <= section.bytes.length) {
    const length = r.u32();
    if (!length) break;
    const end = r.at + length;
    r.u16();
    const headerLength = r.u32(), program = r.at + headerLength;
    const step = r.u8();
    r.u8();
    const lineBase = (r.u8() << 24) >> 24, lineRange = r.u8(), opcodeBase = r.u8();
    const operandCounts = [0];
    for (let k = 1; k < opcodeBase; k++) operandCounts.push(r.u8());
    while (r.at < program && r.text());
    const files = [null];
    for (let name; r.at < program && (name = r.text());) {
      r.uleb();
      r.uleb();
      r.uleb();
      files.push(name);
    }
    r.at = program;
    let address = null, line = 1, file = 1;
    const row = () => { if (address) rows.push({ section: address.section, at: address.at, line, file: files[file] ?? null }); };
    const advance = by => { if (address) address = { ...address, at: address.at + by }; };
    while (r.at < end) {
      const op = r.u8();
      if (op >= opcodeBase) {
        const adjusted = op - opcodeBase;
        advance(Math.floor(adjusted / lineRange) * step);
        line += lineBase + (adjusted % lineRange);
        row();
        continue;
      }
      switch (op) {
        case 0: {
          const size = r.uleb(), after = r.at + size, sub = r.u8();
          if (sub === 1) {
            address = null;
            line = 1;
            file = 1;
          } else if (sub === 2) address = place(r.name());
          r.at = after;
          break;
        }
        case 1: row(); break;
        case 2: advance(r.uleb() * step); break;
        case 3: line += r.sleb(); break;
        case 4: file = r.uleb(); break;
        case 8: advance(Math.floor((255 - opcodeBase) / lineRange) * step); break;
        case 9: advance(r.u16()); break;
        default: for (let k = 0; k < (operandCounts[op] ?? 0); k++) r.uleb();
      }
    }
    r.at = end;
  }
  return rows;
}

function readAbbrevs(section, at) {
  const kinds = new Map(), r = reader(section, at);
  for (let code; r.at < section.bytes.length && (code = r.uleb());) {
    const tag = r.uleb(), children = r.u8() === 1, attrs = [];
    for (;;) {
      const name = r.uleb(), form = r.uleb();
      if (!name && !form) break;
      attrs.push([name, form]);
    }
    kinds.set(code, { tag, children, attrs });
  }
  return kinds;
}

// One field's value: a number, a string, a name ({ name, addend }), a reference ({ ref }, from the section's start)
// or a block ({ block, size }, where its bytes start).
function readForm(r, form, unit) {
  const block = size => {
    const start = r.at;
    r.at += size;
    return { block: start, size };
  };
  switch (form) {
    case 0x01: case 0x06: {
      const name = r.name(), value = r.u32();
      return name ?? value;
    }
    case 0x03: return block(r.u16());
    case 0x04: return block(r.u32());
    case 0x05: return r.u16();
    case 0x07: {
      const low = r.u32();
      return low + r.u32() * 2 ** 32;
    }
    case 0x08: return r.text();
    case 0x09: return block(r.uleb());
    case 0x0a: return block(r.u8());
    case 0x0b: case 0x0c: return r.u8();
    case 0x0d: return r.sleb();
    case 0x0e: return r.u32();
    case 0x0f: return r.uleb();
    case 0x10: return { ref: r.u32() };
    case 0x11: return { ref: unit + r.u8() };
    case 0x12: return { ref: unit + r.u16() };
    case 0x13: return { ref: unit + r.u32() };
    case 0x14: {
      const low = r.u32();
      r.u32();
      return { ref: unit + low };
    }
    case 0x15: return { ref: unit + r.uleb() };
    case 0x16: return readForm(r, r.uleb(), unit);
    default: throw new Error(`The stack map doesn't read DWARF form 0x${form.toString(16)}.`);
  }
}

// A location's first operation: { reg }, { fbreg }, { breg, offset }, { addr }, or { expression } for anything else.
function locationOf(section, value) {
  if (!value || value.block === undefined || !value.size) return null;
  const r = reader(section, value.block), op = r.u8();
  if (op >= 0x50 && op <= 0x6f) return { reg: nameOf(op - 0x50) };
  if (op === 0x91) return { fbreg: r.sleb() };
  if (op >= 0x70 && op <= 0x8f) return { breg: nameOf(op - 0x70), offset: r.sleb() };
  if (op === 0x03) {
    const name = r.name(), at = r.u32();
    return { addr: name ? name.name : at };
  }
  return { expression: section.bytes.slice(value.block, value.block + value.size) };
}

// Each unit of .debug_info as a tree of its records: { dies, root }, `dies` each record by where it starts, as a
// reference names it, and `root` the records at the unit's top, each { at, tag, attrs, children }.
function readUnits(debug) {
  const units = [];
  const info = debug.get('.debug_info'), abbrevs = debug.get('.debug_abbrev');
  if (!info || !abbrevs) return units;
  const r = reader(info);
  while (r.at + 11 <= info.bytes.length) {
    const unit = r.at, length = r.u32();
    if (!length) break;
    const end = r.at + length;
    r.u16();
    const abbrevName = r.name();
    let abbrevAt = r.u32();
    if (abbrevName) abbrevAt = (abbrevs.labels.get(abbrevName.name) ?? 0) + abbrevName.addend;
    r.u8();
    const kinds = readAbbrevs(abbrevs, abbrevAt);
    const dies = new Map(), root = { children: [] }, open = [root];
    while (r.at < end) {
      const at = r.at, code = r.uleb();
      if (!code) {
        if (open.length > 1) open.pop();
        continue;
      }
      const kind = kinds.get(code);
      if (!kind) break;
      const die = { at, tag: kind.tag, attrs: new Map(), children: [] };
      for (const [name, form] of kind.attrs) die.attrs.set(name, readForm(r, form, unit));
      open.at(-1).children.push(die);
      dies.set(at, die);
      if (kind.children) open.push(die);
    }
    r.at = end;
    units.push({ dies, root });
  }
  return units;
}

// Each function DWARF describes, by name: its parameters, its locals in the frame, its frame base and whether it
// returns a struct through memory; and the fields of each value the file defines or declares that is a struct or
// points to one: { functions, globals }.
function readInfo(debug) {
  const functions = new Map(), globals = new Map();
  const info = debug.get('.debug_info');
  for (const { dies, root } of readUnits(debug)) {
    const typeOf = die => {
      const ref = die?.attrs.get(AT.type)?.ref;
      return ref === undefined ? null : dies.get(ref) ?? null;
    };
    const bare = die => {
      while (die && (die.tag === TAG.typedef || die.tag === TAG.constType || die.tag === TAG.volatileType)) die = typeOf(die);
      return die;
    };
    const sizeOf = die => {
      die = bare(die);
      if (!die) return null;
      if (typeof die.attrs.get(AT.byteSize) === 'number') return die.attrs.get(AT.byteSize);
      if (die.tag === TAG.pointer) return 4;
      if (die.tag !== TAG.array) return null;
      let count = 1;
      for (const sub of die.children.filter(c => c.tag === TAG.subrange)) {
        const upper = sub.attrs.get(AT.upperBound), lower = sub.attrs.get(AT.lowerBound) ?? 0;
        if (typeof upper !== 'number') return null;
        count *= upper - lower + 1;
      }
      const each = sizeOf(typeOf(die));
      return each === null ? null : each * count;
    };
    // true for a signed base type, false for an unsigned one or a pointer, null for anything else
    const signedOf = die => {
      die = bare(die);
      if (die?.tag === TAG.pointer) return false;
      if (die?.tag !== TAG.base) return null;
      const encoding = die.attrs.get(AT.encoding);
      return encoding === 5 || encoding === 6 ? true : encoding === 2 || encoding === 7 || encoding === 8 ? false : null;
    };
    // The fields of the struct or union a value of a type is, or points to, as the console's compiler lays them out,
    // { arrow, fields }, or nothing for any other type: what a read of a field through the value's name finds (#2218)
    const withFields = die => {
      let type = bare(die);
      const arrow = type?.tag === TAG.pointer;
      if (arrow) type = bare(typeOf(type));
      if (type?.tag !== TAG.structure && type?.tag !== TAG.union) return {};
      const fields = type.children.filter(c => c.tag === TAG.member).map(m => ({
        name: m.attrs.get(AT.name) ?? null,
        offset: memberOffset(info, m.attrs.get(AT.dataMemberLocation)),
        bytes: sizeOf(typeOf(m)),
        signed: signedOf(typeOf(m)),
        ...(m.attrs.has(AT.bitSize) ? { bits: m.attrs.get(AT.bitSize) } : {}),
      }));
      return { fields: { arrow, fields } };
    };
    for (const unit of root.children) {
      for (const die of unit.children) {
        const name = die.attrs.get(AT.name);
        if (die.tag !== TAG.variable || typeof name !== 'string' || globals.has(name)) continue;
        const { fields } = withFields(typeOf(die));
        if (fields) globals.set(name, fields);
      }
    }
    const visit = die => {
      const low = die.attrs?.get(AT.lowPc);
      if (die.tag === TAG.subprogram && low?.name && typeof die.attrs.get(AT.name) === 'string') {
        const params = die.children.filter(c => c.tag === TAG.formal).map(p => ({
          name: p.attrs.get(AT.name) ?? null,
          location: locationOf(info, p.attrs.get(AT.location)),
          bytes: sizeOf(typeOf(p)),
          signed: signedOf(typeOf(p)),
          ...withFields(typeOf(p)),
        }));
        const frameBase = locationOf(info, die.attrs.get(AT.frameBase));
        const locals = [], registers = [];
        const walk = scope => {
          for (const child of scope.children) {
            if (child.tag === TAG.block) walk(child);
            if (child.tag !== TAG.variable) continue;
            const where = locationOf(info, child.attrs.get(AT.location));
            const fbreg = where?.fbreg ?? (where?.breg && where.breg === frameBase?.reg ? where.offset : undefined);
            if (fbreg !== undefined) locals.push({ name: child.attrs.get(AT.name) ?? null, fbreg, bytes: sizeOf(typeOf(child)) });
            else if (where?.reg) registers.push({ name: child.attrs.get(AT.name) ?? null, reg: where.reg, bytes: sizeOf(typeOf(child)), ...withFields(typeOf(child)) });
          }
        };
        walk(die);
        // A struct or union that doesn't fit a register as a whole is returned through memory, at an address the
        // caller passes in r0.
        const returned = bare(typeOf(die)), size = returned ? sizeOf(returned) : null;
        const returnsInMemory = !!returned && [TAG.structure, TAG.union, TAG.array].includes(returned.tag) && ![1, 2, 4].includes(size);
        functions.set(die.attrs.get(AT.name), { params, locals, registers, frameBase, returnsInMemory });
      }
      for (const child of die.children) visit(child);
    };
    visit(root);
  }
  return { functions, globals };
}

// --- the code

// Each function's instructions, in order, from its label to its .size line, with each one's offset in its section.
function readFunctions(lines, made, where) {
  const functions = [];
  let fn = null;
  for (const { n, labels, rest } of lines) {
    for (const label of labels) {
      const symbol = made.symbols.get(label);
      if (symbol?.function) {
        fn = { name: label, section: symbol.section, start: symbol.at, instrs: [] };
        functions.push(fn);
      }
    }
    if (!fn || !rest) continue;
    if (rest.startsWith('.')) {
      const m = /^\.size\s+([\w.$]+)/i.exec(rest);
      if (m?.[1] === fn.name) fn = null;
      continue;
    }
    const m = /^(\S+)\s*(.*)$/.exec(rest);
    fn.instrs.push({ n, op: m[1].toLowerCase(), args: operands(m[2]), at: where.get(n).at });
  }
  return functions;
}

// --- values

const unknown = why => ({ unknown: why });
const constant = n => ({ const: n >>> 0 });
const symbol = (name, add = 0) => ({ symbol: name, add: add | 0 });
// A parameter as it arrived with `add` added, kept to its low `bits` bits and extended with zeros or its sign, then
// shifted left by `shl`: the compiler narrows a u8 or an s16 that arrives in a register this way.
const param = (name, add = 0, shl = 0, bits = 32, signed = false) => ({ param: name, add: add | 0, shl, bits, signed: bits < 32 && signed });
const isWhole = v => 'param' in v && !v.shl && v.bits === 32;
// An address in the frame, as an offset from the sp at entry. It's given from the frame base only in the map.
const frame = at => ({ sp: at | 0 });
// A register as the caller left it, such as r4 before the function changes it.
const caller = reg => ({ caller: reg });
const isKnown = v => !('unknown' in v);
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
const hex = n => `${n < 0 ? '-' : ''}0x${Math.abs(n).toString(16)}`;

function describe(v) {
  if ('const' in v) return hex(v.const);
  if ('symbol' in v) return `the address of ${v.symbol}${v.add ? ` with ${hex(v.add)} added` : ''}`;
  if ('param' in v) {
    const sum = `the parameter ${v.param}${v.add ? ` with ${hex(v.add)} added` : ''}`;
    const low = v.bits < 32 ? `the low ${v.bits} bits of ${sum}, ${v.signed ? 'sign' : 'zero'} extended` : sum;
    return v.shl ? `${low}, shifted left by ${v.shl}` : low;
  }
  if ('sp' in v) return 'an address in the frame';
  if ('caller' in v) return `the caller's ${v.caller}`;
  if ('read' in v) return `a ${v.bytes}-byte read from ${v.read.symbol}${v.read.add ? ` with ${hex(v.read.add)} added` : ''}`;
  if ('shift' in v) return `${v.shift} of ${describe(v.value)} by ${describe(v.by)}`;
  return v.unknown;
}

// Two paths' values meet: the value stays only when both agree.
function join(a, b) {
  if (same(a, b)) return a;
  if (!isKnown(a)) return a;
  if (!isKnown(b)) return b;
  return unknown('the paths to here disagree');
}

// A value the map can't name, after an instruction made another of it: a new one, so the instruction is the one that
// wrote its register last, and a load before it is no longer what the register holds (#2445).
const changed = v => unknown(`${v.unknown}, then changed`);

function offset(v, by) {
  // Adding 0 is how the compiler moves one low register to another.
  if (!(by | 0)) return v;
  if ('const' in v) return constant(v.const + by);
  if ('symbol' in v) return symbol(v.symbol, v.add + by);
  if (isWhole(v)) return param(v.param, v.add + by);
  if ('sp' in v) return frame(v.sp + by);
  return isKnown(v) ? unknown(`${describe(v)} with a number added`) : changed(v);
}

// The low `bits` bits of `v`, extended with zeros or the sign, where the stack map can still say what that is.
function narrow(v, bits, signed) {
  if (!isKnown(v) || bits >= 32) return v;
  if ('const' in v) {
    const low = v.const & (2 ** bits - 1);
    return constant(signed && low >= 2 ** (bits - 1) ? low - 2 ** bits : low);
  }
  if ('param' in v && !v.shl) {
    if (bits <= v.bits) return param(v.param, v.add, 0, bits, signed);
    // Bits above a narrower value are already its extension: zeros stay zeros, and a sign extended again is the same.
    if (!v.signed || signed) return v;
  }
  if ('read' in v && ((!v.signed && bits >= 8 * v.bytes) || (v.signed && signed && bits >= 8 * v.bytes))) return v;
  return unknown(`the low ${bits} bits of ${describe(v)}`);
}

function sum(a, b) {
  // Adding 0 is still the same value.
  if (!isKnown(a)) return 'const' in b && !(b.const | 0) ? a : changed(a);
  if (!isKnown(b)) return 'const' in a && !(a.const | 0) ? b : changed(b);
  if ('const' in b) return offset(a, b.const | 0);
  if ('const' in a) return offset(b, a.const | 0);
  return unknown(`${describe(a)} added to ${describe(b)}`);
}

function difference(a, b) {
  if (!isKnown(a)) return 'const' in b && !(b.const | 0) ? a : changed(a);
  if (!isKnown(b)) return changed(b);
  if ('const' in b) return offset(a, -(b.const | 0));
  if ('symbol' in a && 'symbol' in b && a.symbol === b.symbol) return constant(a.add - b.add);
  if ('sp' in a && 'sp' in b) return constant(a.sp - b.sp);
  if (isWhole(a) && isWhole(b) && a.param === b.param) return constant(a.add - b.add);
  return unknown(`${describe(b)} taken from ${describe(a)}`);
}

function shift(op, v, by, byRegister) {
  if (!isKnown(by)) return by;
  if ('read' in by && byRegister && isKnown(v) && ['lsl', 'lsr', 'asr'].includes(op)) return { shift: op, value: v, by };
  if (!('const' in by)) return unknown(`a shift by ${describe(by)}`);
  let k = byRegister ? by.const & 255 : by.const;
  // In the instruction, a shift right by 0 means by 32.
  if (!byRegister && k === 0 && (op === 'lsr' || op === 'asr')) k = 32;
  if (!isKnown(v)) return v;
  if (k === 0 || (op === 'ror' && k % 32 === 0)) return v;
  if ('const' in v) {
    const x = v.const;
    if (op === 'lsl') return constant(k >= 32 ? 0 : x << k);
    if (op === 'lsr') return constant(k >= 32 ? 0 : x >>> k);
    if (op === 'asr') return constant((x | 0) >> Math.min(k, 31));
    k %= 32;
    return constant((x >>> k) | (x << (32 - k)));
  }
  // A parameter shifted up and back down by the same bits is its low bits, extended with zeros (lsr) or its sign (asr),
  // and down by fewer, those low bits shifted up by the rest, as the compiler makes a u16 << 8 with lsl 16 and lsr 8.
  if ('param' in v) {
    if (op === 'lsl' && v.shl + k < 32) return param(v.param, v.add, v.shl + k, v.bits, v.signed);
    if ((op === 'lsr' || op === 'asr') && k <= v.shl) {
      const low = narrow({ ...v, shl: 0 }, 32 - v.shl, op === 'asr');
      return k < v.shl && 'param' in low ? param(low.param, low.add, v.shl - k, low.bits, low.signed) : low;
    }
  }
  return unknown(`${op} of ${describe(v)}`);
}

function logic(op, a, b) {
  if (op === 'adc' || op === 'sbc') return unknown(`${op}, which depends on the carry flag`);
  if (!isKnown(a)) return a;
  if (!isKnown(b)) return b;
  if ('const' in a && 'const' in b) {
    const x = a.const, y = b.const;
    return constant(op === 'and' ? x & y : op === 'orr' ? x | y : op === 'eor' ? x ^ y : op === 'bic' ? x & ~y : Math.imul(x, y));
  }
  // A parameter masked by a run of low bits is its low bits.
  if (op === 'and') {
    for (const [p, mask] of [[a, b], [b, a]]) {
      const bits = 'const' in mask ? Math.log2(mask.const + 1) : NaN;
      if ('param' in p && !p.shl && Number.isInteger(bits) && bits > 0) return narrow(p, bits, false);
    }
  }
  return unknown(`${op} of ${describe(a)} and ${describe(b)}`);
}

// Whether a parameter's low bits are the parameter's own value in C, for one of `info`'s type, or in the low `bytes`
// a store writes. A parameter arrives as a whole word, the value extended to it by its caller.
function isOwnValue(v, info, bytes = 4) {
  if (v.add || v.shl) return false;
  if (v.bits === 32 || v.bits >= 8 * bytes) return true;
  const size = 8 * (info?.bytes ?? 4);
  if (v.bits > size) return info.signed === false || v.signed;
  return v.bits === size && v.signed === info.signed;
}

// A value as the map gives it, with an address in the frame counted from the frame base `base` (from the sp at entry).
// `bytes` is the size of the store it goes to, if it's stored.
function exported(v, base, params, bytes = 4) {
  if ('const' in v) return { const: v.const };
  if ('symbol' in v) return { symbol: v.symbol, add: v.add };
  if ('param' in v) {
    if (isOwnValue(v, params.get(v.param), bytes)) return { param: v.param };
    // a whole word's parameter with a number added, as a pointer to one of a struct's fields is, written whole (#2117)
    if (v.add && !v.shl && v.bits === 32 && bytes === 4 && (params.get(v.param)?.bytes ?? 4) === 4) return { param: v.param, add: v.add };
    // a parameter's own value shifted left by a number, as the compiler keeps a u16 << 8 or an s16 << 16 in a register:
    // the C's value shifted the same, whole in a word's store
    if (v.shl && !v.add && bytes === 4 && isOwnValue({ ...v, shl: 0 }, params.get(v.param))) return { param: v.param, shl: v.shl };
    return unknown(describe(v));
  }
  if ('sp' in v) return base === null ? unknown('an address in the frame, whose base is unknown') : { sp: v.sp - base };
  if ('caller' in v) return { unknown: `the caller's ${v.caller}, as it was on entry`, caller: v.caller };
  if ('read' in v) return { read: v.read, bytes: v.bytes, signed: v.signed };
  if ('shift' in v) {
    const val = exported(v.value, base, params), by = exported(v.by, base, params);
    return !('unknown' in val) && !('unknown' in by) ? { shift: v.shift, value: val, by } : unknown(describe(v));
  }
  return { unknown: v.unknown };
}

const registerList = text => {
  const list = [];
  for (const part of text.replace(/[{}]/g, '').split(',').map(p => p.trim()).filter(Boolean)) {
    const range = part.split('-').map(name => REGISTERS[name.trim().toLowerCase()]);
    for (let n = range[0]; n <= range.at(-1); n++) list.push(n);
  }
  return list;
};

// --- following the values through a function

// What instruction `i` does to `state` ({ r: the sixteen registers, d: for each, the instructions that can have written
// it last, -1 for none since entry, slots: the words of the arguments the caller left on the stack, by their offset
// from the sp at entry, flags: what the last instruction to set the flags compared, when it was a cmp of a register
// with a known number }): { state, next, edges }, the instructions that can come after it and, for those a branch
// reaches only when the two were equal, the register and the number it holds there.
// `record`, when given, hears of each store to the stack and each call.
function transfer(ctx, i, state, record) {
  const { op, args } = ctx.instrs[i];
  const r = state.r.slice();
  let slots = state.slots;
  const next = [], edges = new Map();
  // Every Thumb instruction but a branch, a store, a push or a call may set the flags as agbcc writes them, so only a
  // cmp's are followed, up to the next instruction (#2119).
  let flags = null;
  const done = () => ({ state: { r, d: state.d.map((list, n) => (r[n] !== state.r[n] ? [i] : list)), slots, flags }, next, edges });
  const fall = () => { if (i + 1 < ctx.instrs.length) next.push(i + 1); };
  const reg = text => REGISTERS[text.trim().replace(/!$/, '').toLowerCase()];
  // a number: #n, or in a routine written the newer way any sum of numbers and names given one
  const bare = text => ctx.routine && reg(text) === undefined && !/^[[{=]/.test(text.trim());
  const numberOf = text => (isImmediate(text) ? immediate(text) ?? valueOf(text.trim().slice(1), ctx.routine?.constants) : valueOf(text, ctx.routine?.constants));
  const read = text => {
    if (isImmediate(text) || bare(text)) {
      const n = numberOf(text);
      return n === null ? unknown(`"${text}", which isn't a number`) : constant(n);
    }
    return r[reg(text)] ?? unknown(`"${text}", which isn't a register`);
  };
  const set = (text, value) => {
    const n = reg(text);
    if (n !== undefined) r[n] = value;
    return n;
  };
  const jumpTo = name => {
    const target = ctx.target(name);
    if (target === undefined) ctx.note(`${op} ${name} goes outside the function, so the map doesn't follow it`);
    else next.push(target);
  };
  const indirect = () => {
    const table = ctx.table();
    if (!table.length) ctx.note(`a jump through a register at offset ${ctx.instrs[i].at - ctx.start}, with no table of labels to follow`);
    next.push(...table);
    return done();
  };
  // The base register's value and the address of a place in [ ].
  const placeOf = text => {
    const inside = operands(/^\[(.*)\]$/.exec(text.trim())?.[1] ?? '');
    const base = read(inside[0] ?? '');
    return { base, address: sum(base, inside[1] ? read(inside[1]) : constant(0)) };
  };
  const store = (bytes, address, base, value, from, push = false) => {
    if (record && ('sp' in address || 'sp' in base)) record({ kind: push ? 'push' : 'store', i, bytes, slot: 'sp' in address ? address.sp : null, value, from });
    if (!('sp' in address)) {
      slots = {};
      return;
    }
    // A store into the arguments the caller left changes the words it touches; a whole word is known again.
    slots = Object.fromEntries(Object.entries(slots).filter(([at]) => +at >= address.sp + bytes || +at + 4 <= address.sp));
    // in a routine, its own frame too, which nothing else reaches as no address in it is ever taken
    if (bytes === 4 && (address.sp >= 0 || ctx.routine?.ownFrame)) slots[address.sp] = value;
  };
  const load = (address, bytes, signed) => {
    // Only the words of the arguments the caller left are followed: anything else in memory is unknown.
    const v = 'sp' in address ? slots[address.sp] : undefined;
    if (v) return narrow(v, 8 * bytes, signed);
    // a word the routines never write while they run, which holds its value whenever it's read
    if (ctx.routine?.fixed.has(address.const) && bytes === 4) return { load: address.const, bytes };
    if ('symbol' in address && bytes < 4) return { read: { symbol: address.symbol, add: address.add }, bytes, signed };
    return unknown('a load from memory');
  };

  switch (op) {
    case 'mov':
      if (set(args[0], read(args[1])) === PC) return indirect();
      break;
    case 'add': case 'sub': {
      const [d, x, y] = args.length === 2 ? [args[0], args[0], args[1]] : args;
      const a = reg(x) === PC ? unknown('an address in the code') : read(x);
      const b = read(y);
      let v = op === 'add' ? sum(a, b) : difference(a, b);
      // A number added to a value the map can't name, or taken from it: still what the one instruction that wrote the
      // register last left there, and that number more, so a load it came from can be read again at a call (#2445).
      const [held, number, n] = a.unknown && 'const' in b ? [a, op === 'add' ? b.const | 0 : -(b.const | 0), reg(x)]
        : op === 'add' && b.unknown && 'const' in a ? [b, a.const | 0, reg(y)] : [null, 0, undefined];
      if (held && number && n !== undefined && n !== PC) {
        const from = held.added ?? (state.d[n].length === 1 && state.d[n][0] >= 0 ? { from: state.d[n][0], by: 0 } : null);
        if (from) v = { unknown: v.unknown, added: { from: from.from, by: (from.by + number) | 0 } };
      }
      if (set(d, v) === PC) return indirect();
      break;
    }
    case 'neg': case 'mvn': {
      const v = read(args.at(-1));
      set(args[0], 'const' in v ? constant(op === 'neg' ? -v.const : ~v.const) : isKnown(v) ? unknown(`${op} of ${describe(v)}`) : changed(v));
      break;
    }
    case 'lsl': case 'lsr': case 'asr': case 'ror': {
      const [d, from, by] = args.length === 3 ? args : [args[0], args[0], args[1]];
      set(d, shift(op, read(from), read(by), !isImmediate(by) && !bare(by)));
      break;
    }
    case 'and': case 'orr': case 'eor': case 'bic': case 'mul': case 'adc': case 'sbc': {
      const [d, x, y] = args.length === 3 ? args : [args[0], args[0], args[1]];
      set(d, logic(op, read(x), read(y)));
      break;
    }
    case 'cmp': {
      const n = reg(args[0]), with_ = read(args[1]);
      if (n !== undefined && n < 8 && 'const' in with_) flags = { reg: n, equal: with_.const };
      break;
    }
    case 'cmn': case 'tst':
      break;
    case 'ldr': case 'ldrh': case 'ldrb': case 'ldrsh': case 'ldsh': case 'ldrsb': case 'ldsb': {
      if (args[1].trim().startsWith('=')) {
        // a value kept at the next pool
        const written = args[1].trim().slice(1), n = valueOf(written, ctx.routine?.constants), e = n === null ? expression(written) : null;
        set(args[0], n !== null ? constant(n) : e && typeof e === 'object' && !e.less ? symbol(e.name, e.addend) : unknown(`a load of ${written}`));
        break;
      }
      if (!args[1].startsWith('[')) {
        // a word kept beside the function
        const e = expression(args[1]);
        set(args[0], e && typeof e === 'object' && !e.less ? ctx.word(e) : unknown(`a load from ${args[1]}`));
        break;
      }
      const [bytes, signed] = LOADS[op];
      set(args[0], load(placeOf(args[1]).address, bytes, signed));
      break;
    }
    case 'str': case 'strh': case 'strb': {
      const bytes = STORES[op], { base, address } = placeOf(args[1]);
      let value = read(args[0]);
      if ('const' in value && bytes < 4) value = constant(value.const & (2 ** (8 * bytes) - 1));
      store(bytes, address, base, value, reg(args[0]));
      break;
    }
    case 'stmia': case 'ldmia': {
      const b = reg(args[0]), base = r[b], list = registerList(args.slice(1).join(','));
      list.forEach((n, k) => {
        if (op === 'stmia') store(4, offset(base, 4 * k), base, r[n], n);
        else r[n] = unknown('a load from memory');
      });
      if (op === 'stmia' || !list.includes(b)) r[b] = offset(base, 4 * list.length);
      break;
    }
    case 'push': {
      const list = registerList(args.join(',')), top = offset(r[SP], -4 * list.length);
      list.forEach((n, k) => store(4, offset(top, 4 * k), r[SP], r[n], n, true));
      r[SP] = top;
      break;
    }
    case 'pop': {
      const list = registerList(args.join(','));
      list.forEach((n, k) => {
        if (n !== PC) r[n] = ctx.routine?.ownFrame && 'sp' in r[SP] ? load(offset(r[SP], 4 * k), 4, false) : unknown('a load from memory');
      });
      r[SP] = offset(r[SP], 4 * list.length);
      if (list.includes(PC)) return done();
      break;
    }
    case 'bl': {
      const e = expression(args[0]), name = e && typeof e === 'object' ? e.name : args[0];
      // A bl to a label of this function is a far jump, not a call, unless the table says it's one.
      if (!ctx.isFunction(name) && ctx.target(name) !== undefined && !ctx.routine?.calls.has(i)) {
        r[LR] = unknown('changed by a far jump');
        jumpTo(name);
        return done();
      }
      const via = /^_call_via_(\w+)$/.exec(name), through = via && REGISTERS[via[1]] !== undefined ? via[1] : null;
      if (record) record({ kind: 'call', i, callee: through ? null : name, through, target: through ? r[REGISTERS[through]] : undefined, r: r.slice(), d: state.d });
      const what = through ? `the function in ${through}` : name;
      r[0] = unknown(`what ${what} returns`);
      const kept = through ? [] : ctx.keeps?.(name) ?? [];
      for (const n of [1, 2, 3, 12, LR]) if (!kept.includes(n)) r[n] = unknown(`changed by the call to ${what}`);
      // what the call can't reach: in a routine, its own frame above where the call starts
      slots = ctx.routine?.ownFrame && 'sp' in r[SP] ? Object.fromEntries(Object.entries(slots).filter(([at]) => +at < 0 && +at >= r[SP].sp)) : {};
      break;
    }
    case 'b':
      jumpTo(args[0]);
      return done();
    case 'bx':
      return done();
    case 'swi':
      // mGBA's BIOS pushes r2 as a swi starts and pops it as it ends (hle-bios.s), and its routines give back in r0, r1
      // and r3 (#2120)
      for (const n of [0, 1, 3, 12]) r[n] = unknown('changed by the BIOS');
      break;
    default:
      if (CONDITIONAL.test(op)) {
        jumpTo(args[0]);
        flags = state.flags ?? null;
        // After cmp rN, #k, a beq goes to its label and a bne falls through only when rN is k, all 32 bits of it,
        // as a switch's case is reached (#2119). Where both ways lead to the same instruction, neither says it.
        const target = next[0], equal = op === 'beq' ? target : op === 'bne' ? i + 1 : undefined;
        if (flags && target !== undefined && target !== i + 1 && equal !== undefined && equal < ctx.instrs.length) edges.set(equal, flags);
        break;
      }
      ctx.note(`${op}, which the map doesn't read`);
      if (args[0]) set(args[0], unknown(`${op}, which the map doesn't read`));
  }
  fall();
  return done();
}

function joinStates(a, b) {
  const slots = {};
  for (const [at, v] of Object.entries(a.slots)) if (b.slots[at] && same(v, b.slots[at])) slots[at] = v;
  return { r: a.r.map((v, n) => join(v, b.r[n])), d: a.d.map((list, n) => [...new Set([...list, ...b.d[n]])].sort((x, y) => x - y)), slots, flags: same(a.flags ?? null, b.flags ?? null) ? a.flags ?? null : null };
}

// The state a branch hands to `to`: on the way the compared register equals the number, it holds that number. The
// instructions that can have written it last stay as they were, as the branch writes nothing.
function along(state, edges, to) {
  const known = edges?.get(to);
  if (!known) return state;
  const r = state.r.slice();
  r[known.reg] = constant(known.equal);
  return { ...state, r };
}

function mapFunction(fn, made, words, info, rowAt, keeps = new Map()) {
  const notes = [];
  const index = new Map(fn.instrs.map((ins, i) => [ins.at, i]));
  const size = made.sizes.get(fn.name), end = size === undefined ? Infinity : fn.start + size;
  const params = new Map((info?.params ?? []).map(p => [p.name, p]));
  const ctx = {
    instrs: fn.instrs,
    start: fn.start,
    note: text => { if (!notes.includes(text)) notes.push(text); },
    isFunction: name => !!made.symbols.get(name)?.function,
    // the registers of r1 to r3 a function of another file leaves as they were, as a shared library's map says (#2120)
    keeps: name => keeps.get(name) ?? [],
    target: name => {
      const symbol = made.symbols.get(name);
      return symbol && symbol.section === fn.section ? index.get(symbol.at) : undefined;
    },
    // The labels of this function a table of words in it names, as a jump through a register may go to any of them.
    table: () => [...new Set(made.relocations.filter(x => x.kind === 'word' && x.section === fn.section && x.at >= fn.start && x.at < end).map(x => ctx.target(x.name)).filter(t => t !== undefined))],
    word: e => {
      const at = made.symbols.get(e.name);
      if (!at) return unknown(`a load from ${e.name}, which isn't in the file`);
      const named = words.get(`${at.section}:${at.at + e.addend}`);
      if (named) return named.name ? symbol(named.name, named.addend) : constant(named.addend);
      const bytes = made.sections[at.section].bytes;
      return at.at + e.addend + 4 <= bytes.length ? constant(bytes.readUInt32LE(at.at + e.addend)) : unknown(`a load from past the end of ${at.section}`);
    },
  };

  // On entry: the parameters in r0 to r3 and then on the stack, a word each, and the registers the function must keep
  // as its caller left them.
  const r = Array.from({ length: 16 }, (_, n) => (n >= 4 && n <= 11 ? caller(nameOf(n)) : unknown(`${nameOf(n)} on entry, which carries no parameter`)));
  r[SP] = frame(0);
  r[LR] = caller('lr');
  r[PC] = unknown('an address in the code');
  r[12] = unknown('ip on entry, which carries nothing from the C');
  if (!info) for (let n = 0; n < 4; n++) r[n] = unknown(`${nameOf(n)} on entry, a parameter the debugging records don't name`);
  const slots = {};
  let word = 0;
  if (info?.returnsInMemory) r[word++] = unknown('the address the returned struct goes to');
  const paramList = (info?.params ?? []).map(p => {
    const count = Math.max(1, Math.ceil((p.bytes ?? 4) / 4)), entry = word < 4 ? nameOf(word) : { stack: (word - 4) * 4 };
    for (let k = 0; k < count; k++, word++) {
      const v = count === 1 ? param(p.name) : unknown(`word ${k + 1} of the parameter ${p.name}`);
      if (word < 4) r[word] = v;
      else slots[(word - 4) * 4] = v;
    }
    return { name: p.name, location: p.location, entry, bytes: p.bytes, ...(p.fields ? { fields: p.fields } : {}) };
  });

  // Forward through the code until nothing changes, in the order of the code.
  const states = new Array(fn.instrs.length);
  if (fn.instrs.length) states[0] = { r, d: r.map(() => [-1]), slots };
  const waiting = new Set(fn.instrs.length ? [0] : []);
  while (waiting.size) {
    const i = Math.min(...waiting);
    waiting.delete(i);
    const { state, next, edges } = transfer(ctx, i, states[i], null);
    for (const to of next) {
      const given = along(state, edges, to);
      const merged = states[to] ? joinStates(states[to], given) : given;
      if (!states[to] || !same(merged, states[to])) {
        states[to] = merged;
        waiting.add(to);
      }
    }
  }

  // The prologue: the pushes, the high registers saved through low ones, and what's taken from sp for the frame.
  let last = -1;
  for (let i = 0; i < fn.instrs.length; i++) {
    const { op, args } = fn.instrs[i], regs = args.map(a => REGISTERS[a.trim().toLowerCase()]);
    const after = fn.instrs[i + 1];
    if (op === 'push' || ((op === 'add' || op === 'sub') && regs[0] === SP)) last = i;
    else if (op === 'mov' && regs[0] < 8 && regs[1] >= 8 && regs[1] <= 11) continue;
    else if (op === 'ldr' && !args[1].startsWith('[') && after?.op === 'add' && REGISTERS[after.args[0].toLowerCase()] === SP && after.args.at(-1) === args[0]) continue;
    else break;
  }
  const spAfter = last < 0 ? frame(0) : transfer(ctx, last, states[last], null).state.r[SP];
  let pushed = 0;
  for (let i = 0; i <= last; i++) if (fn.instrs[i].op === 'push') pushed += 4 * registerList(fn.instrs[i].args.join(',')).length;
  const frameBytes = 'sp' in spAfter ? -spAfter.sp - pushed : null;
  let base = 'sp' in spAfter ? spAfter.sp : null;
  if (info?.frameBase?.reg && info.frameBase.reg !== 'sp') {
    const held = last < 0 ? null : transfer(ctx, last, states[last], null).state.r[REGISTERS[info.frameBase.reg]];
    base = held && 'sp' in held ? held.sp : null;
  }
  // Instructions in the straight-line entry block after the prologue, before any branch, call, or jump target.
  const targets = new Set();
  states.forEach((state, i) => {
    if (!state) return;
    for (const to of transfer(ctx, i, state, null).next) if (to !== i + 1) targets.add(to);
  });
  let entryEnd = last + 1;
  while (entryEnd < fn.instrs.length && states[entryEnd] && !targets.has(entryEnd)) {
    const { op, args } = fn.instrs[entryEnd];
    if (op === 'bl' || op === 'b' || op === 'bx' || op === 'swi' || CONDITIONAL.test(op)) break;
    if (op === 'pop' && registerList(args.join(',')).includes(PC)) break;
    const { next } = transfer(ctx, entryEnd, states[entryEnd], null);
    if (next.length !== 1 || next[0] !== entryEnd + 1) break;
    entryEnd++;
  }

  const pushes = [], stores = [], calls = [];
  const placeOf = i => {
    const row = rowAt(fn.section, fn.instrs[i].at);
    return { offset: fn.instrs[i].at - fn.start, line: row?.line ?? null, file: row?.file ?? null };
  };
  const lineOf = i => (({ line, file }) => ({ line, file }))(placeOf(i));
  // What load `i` reads, as the state before it has it: its size, whether it extends the sign, the register it reads
  // through and the number added to it, from the instruction or from a register that holds a known one; or null for
  // anything else, such as a load of a word kept beside the function.
  const loadAt = i => {
    const { op, args } = fn.instrs[i], kind = LOADS[op], state = states[i];
    const inside = /^\[(.*)\]$/.exec(args[1]?.trim() ?? '')?.[1];
    if (!kind || !state || inside === undefined) return null;
    const [through, by] = operands(inside).map(part => part.trim());
    const b = REGISTERS[through?.toLowerCase()];
    if (b === undefined || b === PC) return null;
    const added = by === undefined ? 0 : isImmediate(by) ? immediate(by) : state.r[REGISTERS[by.toLowerCase()]]?.const;
    return typeof added === 'number' ? { bytes: kind[0], signed: kind[1], b, added: added | 0, state } : null;
  };
  // The one load that wrote a register last on every path to a call, as the C may say what it read (#2218): what it
  // reads, its line, and the register it read through as it was then: its value, the lines of the instructions that can
  // have written it last, and, where that was one load of a word from a name's own address, as a pointer kept in memory
  // is read, that name.
  // The register instruction k only copies into its first, as `mov r10, r1` or `add r4, r1, #0` does, or null.
  const copiedFrom = k => {
    const { op, args } = fn.instrs[k], from = REGISTERS[args[1]?.trim().toLowerCase()];
    if (from === undefined || from > 12) return null;
    if (op === 'mov' && args.length === 2) return from;
    return op === 'add' && args.length === 3 && isImmediate(args[2]) && immediate(args[2]) === 0 ? from : null;
  };
  // The instruction that wrote what instruction k leaves in its first register: k, or where k only copies a register,
  // the one instruction that wrote that register last on every path to k, as agbcc keeps what it loads in r8 to r11
  // through a move, which no load writes (#2241); or -1 where more than one did.
  const sourceOf = k => {
    for (let copies = 0; copies < 8; copies++) {
      const from = copiedFrom(k), writers = from === null ? null : states[k]?.d[from];
      if (from === null) return k;
      if (writers?.length !== 1 || writers[0] < 0) return -1;
      k = writers[0];
    }
    return -1;
  };
  const loadOf = k => {
    const at = k < 0 ? null : loadAt(k);
    if (!at) return null;
    const writers = at.state.d[at.b];
    const load = { bytes: at.bytes, signed: at.signed, offset: at.added, ...lineOf(k), base: { reg: nameOf(at.b), value: exported(at.state.r[at.b], base, params), writers: writers.map(j => (j < 0 ? { entry: true } : lineOf(j))) } };
    const from = writers.length === 1 && writers[0] >= 0 ? loadAt(writers[0]) : null;
    const address = from?.bytes === 4 ? offset(from.state.r[from.b], from.added) : null;
    if (address && 'symbol' in address) load.base.loaded = { symbol: address.symbol, add: address.add };
    return load;
  };
  // Where the paths to a call disagree about a register and each instruction that can have written it last left a
  // number in it, those numbers by their writers' lines, for the C to say which line ran last; or null. Each writer has
  // to run exactly when its line's statement does, which the code shows only where it's certain: every instruction of
  // the line is in one run, in one block with the writer, the block is entered one way only, so it's no tail two ways
  // share, and nothing leads from it back to itself, so it's in no loop.
  const flow = states.map((state, i) => (state ? transfer(ctx, i, state, null).next : []));
  const into = states.map(() => []);
  flow.forEach((next, i) => { for (const to of next) into[to]?.push(i); });
  const leads = i => i === 0 || into[i].length !== 1 || into[i][0] !== i - 1 || flow[i - 1].length !== 1;
  const leaderOf = i => { while (!leads(i)) i--; return i; };
  const loops = k => {
    const seen = new Set(), todo = [...flow[k]];
    while (todo.length) {
      const i = todo.pop();
      if (i === k) return true;
      if (seen.has(i)) continue;
      seen.add(i);
      todo.push(...flow[i]);
    }
    return false;
  };
  const sameLine = (a, b) => a.line === b.line && a.file === b.file;
  const pathSets = (n, writers, callLine) => {
    if (writers.length < 2 || writers.some(k => k < 0)) return null;
    const sets = [];
    for (const k of writers) {
      const v = transfer(ctx, k, states[k], null).state.r[n], at = lineOf(k);
      if (!('const' in v) || at.line === null || sameLine(at, callLine)) return null;
      const leader = leaderOf(k);
      if (into[leader].length > 1 || loops(k)) return null;
      const on = fn.instrs.map((_, j) => j).filter(j => states[j] && sameLine(lineOf(j), at));
      if (on.at(-1) - on[0] + 1 !== on.length || on.some(j => leaderOf(j) !== leader)) return null;
      const set = { ...at, value: { const: v.const } };
      const other = sets.find(o => sameLine(o, at));
      if (other && !same(other.value, set.value)) return null;
      if (!other) sets.push(set);
    }
    return sets.length > 1 ? sets : null;
  };
  // Which of r0 to r3 the code copied register n into for call i, as `mov r1, r8` does, where that copy wrote it last on
  // every path, runs straight on into the call and nothing between them writes n: n then holds what the call is given
  // there. Or null (#2734).
  const handedAs = (n, i, d) => {
    for (let a = 0; a < 4; a++) {
      const [k] = d[a];
      if (d[a].length !== 1 || k < 0 || k >= i || copiedFrom(k) !== n) continue;
      if (leaderOf(k) === leaderOf(i) && !d[n].some(j => j > k && j < i)) return a;
    }
    return null;
  };
  const record = event => {
    if (event.kind === 'push' && event.i <= last) {
      const push = { reg: 'caller' in event.value ? event.value.caller : nameOf(event.from), slot: event.slot };
      if (!('caller' in event.value)) push.value = exported(event.value, base, params);
      pushes.push(push);
    } else if (event.kind === 'call') {
      const at = placeOf(event.i), regs = {}, args = {}, writers = {}, loads = {}, sets = {}, handed = {};
      for (let n = 4; n <= 11; n++) {
        if (same(event.r[n], caller(nameOf(n)))) continue;
        regs[nameOf(n)] = exported(event.r[n], base, params);
        writers[nameOf(n)] = event.d[n].map(k => (k < 0 ? { entry: true } : lineOf(k)));
        const load = event.d[n].length === 1 && event.d[n][0] >= 0 && (!isKnown(event.r[n]) || 'read' in event.r[n]) && !('caller' in event.r[n]) ? loadOf(sourceOf(event.r[n].added?.from ?? event.d[n][0])) : null;
        if (load && event.r[n].added) load.plus = event.r[n].added.by;
        if (load) loads[nameOf(n)] = load;
        const set = event.r[n].unknown === 'the paths to here disagree' ? pathSets(n, event.d[n], lineOf(event.i)) : null;
        if (set) sets[nameOf(n)] = set;
        const as = isKnown(event.r[n]) && !('read' in event.r[n]) ? null : handedAs(n, event.i, event.d);
        if (as !== null) handed[nameOf(n)] = as;
      }
      for (let n = 0; n < 4; n++) args[nameOf(n)] = exported(event.r[n], base, params);
      const call = { offset: at.offset, returnOffset: at.offset + 4, line: at.line, file: at.file, callee: event.callee };
      if (event.through) Object.assign(call, { through: event.through, target: exported(event.target, base, params) });
      calls.push(Object.assign(call, { regs, writers, loads, sets, handed, args, sp: 'sp' in event.r[SP] && base !== null ? event.r[SP].sp - base : null }));
    } else if (event.kind === 'store' || event.kind === 'push') {
      const at = placeOf(event.i);
      stores.push({ offset: at.offset, line: at.line, file: at.file, bytes: event.bytes, fbreg: event.slot !== null && base !== null ? event.slot - base : null, slot: event.slot, value: exported(event.value, base, params, event.bytes), ...(event.i > last && event.i < entryEnd ? { entry: true } : {}) });
    }
  };
  states.forEach((state, i) => { if (state) transfer(ctx, i, state, record); });

  const start = { bytes: last < 0 ? 0 : fn.instrs[last].at + 2 - fn.start, loads: fn.instrs.slice(0, last + 1).some(ins => ins.op === 'ldr') };
  // which of r1 to r3 it leaves as they were: none of its instructions writes one before any of its returns (#2120)
  const returns = fn.instrs.map((ins, i) => (states[i] && (ins.op === 'bx' || (ins.op === 'pop' && registerList(ins.args.join(',')).includes(PC))) ? states[i] : null)).filter(Boolean);
  const leaves = returns.length ? [1, 2, 3].filter(n => returns.every(s => s.d[n].length === 1 && s.d[n][0] === -1)) : [];
  const map = { pushes, frame: frameBytes, frameBase: base, params: paramList, locals: info?.locals ?? [], registers: info?.registers ?? [], start, calls, stores, leaves };
  if (notes.length) map.notes = notes;
  return map;
}

// --- routines written in assembly

// The instructions the newer way writes with an s, as the older way writes them, and stm and ldm as stmia and ldmia.
const FLAGGED = new Set(['add', 'sub', 'mov', 'lsl', 'lsr', 'asr', 'ror', 'and', 'orr', 'eor', 'bic', 'mvn', 'neg', 'mul', 'adc', 'sbc']);
const older = op => (op === 'stm' || op === 'ldm' ? `${op}ia` : op.endsWith('s') && FLAGGED.has(op.slice(0, -1)) ? op.slice(0, -1) : op);

/**
 * The frames of routines a game's original has in hand-written assembly, from a table that keeps their assembly, as a
 * library's does (tools/README.md, The console's stack): `text` is Thumb as tools/gba/thumb.mjs reads it, with what
 * pairs the routine with its twin in C written in comments that start `@ dp:`:
 *   @ dp:args r0=name ...   before a routine's label: the parameters of its twin each register holds as it starts
 *   @ dp:alias name         before its label: another name a twin's timed runs call it by, as its copy in RAM
 *   @ dp:fixed expression   anywhere: a word no routine writes while they run, so a load of it holds its value
 *   @ dp:call callee [#n]   on a bl: the twin's call it is, by the text of what it calls, the nth if more than one
 *   @ dp:jump callee [#n]   on a branch, or the last instruction before another routine: the twin's call of a routine
 *                           that goes on with this one's frame, as the original jumps there
 *   @ dp:return [n]         on an exit: the twin's return statements, or only its nth
 *   @ dp:end                on an exit: the end of the twin's body
 *   @ dp:value [rN=]C       on a store or a push: what the register it stores holds, as the twin's C has it, and on
 *                           a call or a jump, what register rN holds as it's made
 *   @ dp:pointer [rN=]C     the same for a value that is a pointer in the C
 * Gives { routines: { [name]: { start, size, aliases, instrs, notes } } }, each instruction { offset, bytes, op, next,
 * sp, writes, call, anchor, regs }: `next` the instructions that can follow it, `sp` where the stack pointer is from
 * where it was as the routine started, `writes` its stores to the stack, [{ slot, bytes, value }], `call` for a bl
 * that calls, `anchor` what the table pairs it with, and `regs` r0 to r11 as it starts, for a call or a jump. A value
 * is as stackMap's, with { sp } from the routine's start, { load, bytes } for a word kept at a fixed address, and
 * { c, pointer } for one the table gives as the twin's C.
 */
export function routineMap(text) {
  const lines = text.split(/\r?\n/), said = new Map(), fixedText = [];
  let routineSays = [];
  const before = new Map();
  lines.forEach((raw, k) => {
    const notes = [...raw.matchAll(/@\s*dp:(\w+)[ \t]*([^@]*)/g)].map(([, word, rest]) => ({ word, rest: rest.trim() }));
    const code = uncomment(raw);
    for (const note of notes) {
      if (note.word === 'fixed') fixedText.push(note.rest);
      else if (!code && (note.word === 'args' || note.word === 'alias')) routineSays.push(note);
      else if (code) {
        if (!said.has(k + 1)) said.set(k + 1, []);
        said.get(k + 1).push(note);
      }
    }
    const { labels } = labelsOf(code);
    if (labels.length && routineSays.length) {
      for (const label of labels) before.set(label, routineSays);
      routineSays = [];
    }
  });
  const made = assemble(text);
  const constants = made.constants;
  const fixed = new Set(fixedText.map(t => valueOf(t, constants)).filter(n => n !== null).map(n => n >>> 0));
  const where = new Map();
  for (const [name, { lines: byLine }] of Object.entries(made.sections)) byLine.forEach((n, at) => { if (!where.has(n)) where.set(n, { section: name, at }); });
  const arm = new Set(made.unassembled.flatMap(u => Array.from({ length: u.bytes }, (_, i) => `${u.section}:${u.at + i}`)));
  // each routine's instructions, in the older way's names, ARM code as one opaque instruction for each of its
  const routines = [];
  let fn = null;
  lines.forEach((raw, k) => {
    const n = k + 1, { labels, rest } = labelsOf(uncomment(raw));
    for (const label of labels) {
      const symbol = made.symbols.get(label);
      if (symbol?.function) routines.push(fn = { name: label, section: symbol.section, start: symbol.at, instrs: [], says: before.get(label) ?? [] });
    }
    if (!fn || !rest || rest.startsWith('.')) return;
    const m = /^(\S+)\s*(.*)$/.exec(rest), at = where.get(n)?.at;
    if (at === undefined || at < fn.start) return;
    const op = arm.has(`${fn.section}:${at}`) ? 'arm' : older(m[1].toLowerCase());
    fn.instrs.push({ n, op, args: op === 'arm' ? [] : operands(m[2]), at, said: said.get(n) ?? [] });
  });
  const words = new Map(made.relocations.filter(r => r.kind === 'word').map(r => [`${r.section}:${r.at}`, r]));
  const out = {};
  for (const routine of routines) out[routine.name] = mapRoutine(routine, made, words, fixed, constants);
  return { routines: out };
}

// One routine's map, from its instructions and the notes on them, followed through its paths as mapFunction follows
// agbcc's, but from what the table says it starts with.
function mapRoutine(fn, made, words, fixed, constants) {
  const notes = [];
  const index = new Map(fn.instrs.map((ins, i) => [ins.at, i]));
  const size = made.sizes.get(fn.name) ?? null;
  const args = {}, aliases = [];
  for (const { word, rest } of fn.says) {
    if (word === 'alias') aliases.push(...rest.split(/\s+/).filter(Boolean));
    else for (const pair of rest.split(/\s+/).filter(Boolean)) {
      const [reg, name] = pair.split('=');
      if (REGISTERS[reg] === undefined || REGISTERS[reg] > 3 || !name) throw new Error(`${fn.name}: "@ dp:args ${rest}" names each parameter as rN=name, r0 to r3.`);
      args[reg] = name;
    }
  }
  const calls = new Map();
  fn.instrs.forEach((ins, i) => {
    const said = ins.said.find(s => s.word === 'call');
    if (said) calls.set(i, said);
  });
  const ctx = {
    instrs: fn.instrs,
    start: fn.start,
    routine: { calls, fixed, constants, ownFrame: true },
    note: text => { if (!notes.includes(text)) notes.push(text); },
    isFunction: name => !!made.symbols.get(name)?.function,
    target: name => {
      const symbol = made.symbols.get(name);
      return symbol && symbol.section === fn.section ? index.get(symbol.at) : undefined;
    },
    table: () => [],
    word: e => {
      const at = made.symbols.get(e.name);
      if (!at) return unknown(`a load from ${e.name}, which isn't in the file`);
      const named = words.get(`${at.section}:${at.at + e.addend}`);
      if (named) return named.name ? symbol(named.name, named.addend) : constant(named.addend);
      const bytes = made.sections[at.section].bytes;
      return at.at + e.addend + 4 <= bytes.length ? constant(bytes.readUInt32LE(at.at + e.addend)) : unknown(`a load from past the end of ${at.section}`);
    },
  };
  // as it starts: the parameters the table names, and every other register as its caller left it
  const r = Array.from({ length: 16 }, (_, n) => (n <= 12 ? caller(nameOf(n)) : unknown(`${nameOf(n)}`)));
  for (const [reg, name] of Object.entries(args)) r[REGISTERS[reg]] = param(name);
  r[SP] = frame(0);
  r[LR] = caller('lr');
  r[PC] = unknown('an address in the code');
  const states = new Array(fn.instrs.length);
  if (fn.instrs.length) states[0] = { r, d: r.map(() => [-1]), slots: {} };
  // an ARM instruction ends a path: the stack map doesn't read ARM
  const step = (i, state, record) => (fn.instrs[i].op === 'arm' ? { state, next: [] } : transfer(ctx, i, state, record));
  const waiting = new Set(fn.instrs.length ? [0] : []);
  while (waiting.size) {
    const i = Math.min(...waiting);
    waiting.delete(i);
    const { state, next, edges } = step(i, states[i], null);
    for (const to of next) {
      const given = along(state, edges, to);
      const merged = states[to] ? joinStates(states[to], given) : given;
      if (!states[to] || !same(merged, states[to])) {
        states[to] = merged;
        waiting.add(to);
      }
    }
  }
  const params = new Map(Object.values(args).map(name => [name, { bytes: 4 }]));
  const value = (v, bytes = 4) => ('load' in v ? { load: v.load, bytes: v.bytes } : exported(v, 0, params, bytes));
  const instrs = fn.instrs.map((ins, i) => {
    const out = { offset: ins.at - fn.start, bytes: ins.op === 'bl' || ins.op === 'arm' ? 4 : 2, op: ins.op, next: [], sp: null, writes: [], call: null, anchor: null, regs: null };
    const anchor = ins.said.find(s => ['call', 'jump', 'return', 'end'].includes(s.word));
    if (anchor) {
      const m = /^(.*?)(?:\s+#(\d+))?$/.exec(anchor.rest);
      out.anchor = { kind: anchor.word, text: anchor.word === 'call' || anchor.word === 'jump' ? m[1].trim() : null, n: anchor.word === 'return' ? (anchor.rest ? Number(anchor.rest) : null) : m[2] ? Number(m[2]) : null };
    }
    const state = states[i];
    if (!state) return out;
    out.sp = 'sp' in state.r[SP] ? state.r[SP].sp : null;
    out.next = step(i, state, null).next;
    const told = new Map();
    for (const s of ins.said.filter(s => s.word === 'value' || s.word === 'pointer')) {
      const m = /^(r\d+)\s*=\s*(.+)$/.exec(s.rest);
      told.set(m ? REGISTERS[m[1]] : null, { c: m ? m[2] : s.rest, pointer: s.word === 'pointer' });
    }
    if (out.anchor && (out.anchor.kind === 'call' || out.anchor.kind === 'jump')) out.regs = Object.fromEntries(state.r.slice(0, 12).map((v, n) => [nameOf(n), value(v)]));
    step(i, state, event => {
      if (event.kind === 'call') {
        out.call = { callee: event.callee, through: event.through, returnOffset: out.offset + 4 };
        out.regs = Object.fromEntries(event.r.slice(0, 12).map((v, n) => [nameOf(n), value(v)]));
      } else if (event.slot !== null) {
        const c = told.get(event.from) ?? told.get(null);
        out.writes.push({ slot: event.slot, bytes: event.bytes, value: c ?? value(event.value, event.bytes) });
      } else {
        out.writes.push({ slot: null, bytes: event.bytes, value: { unknown: 'a store to the stack at a place the stack map can\'t follow' } });
      }
    });
    // at a call or a jump, what the table says a register holds, as the twin's C has it
    if (out.regs) for (const [reg, c] of told) if (reg !== null && reg < 12) out.regs[nameOf(reg)] = c;
    return out;
  });
  const map = { start: fn.start, size, aliases, args, instrs };
  if (notes.length) map.notes = notes;
  return map;
}
